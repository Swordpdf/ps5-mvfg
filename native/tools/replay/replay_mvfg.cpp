// replay_mvfg.cpp - run the console's MOTION frame generation (native/m3b3/mvfg.comp, one SPIR-V module per pass) on
// the PC, on a captured A/B pair (the replay capture, /data/ps5-fg/switches/replay - the same set replay.cpp reads), with Mesa's
// CPU Vulkan driver (lavapipe). Same source, same pass order, descriptor sets and push constants as mvfg.inc's
// mvfg_record for one generated frame (gens 1):
//   pass 0 for frame A, then for frame B (the game's motion + depth into the 3-slot ring, tagged)
//   block B: 1 prep, 2 + 3 scatter, the pyramid (4 down x 9, 5 up x 9), 10 hole check, 7 HUD check (bit 0), 6 resolve
// Left out: the UI masks' passes (7 half 2, 11) and UI motion (12) - the game's UI layer is not in the capture - and
// the Guard (8). With hud_mask bit 9 the masks are given as EMPTY and valid (their tags set here): the resolve takes
// its "exact masks" paths as on a console with the masks on, and the HUD is warped like the world. Ignore the HUD.
//
// usage: replay_mvfg <in-dir> <spv-dir> <out.raw> <hud_mask-or (hex)> [<hud_mask-and-not (hex)> [<t>]]
//   in-dir: A.words B.words (3840x2160 uint32), A.mv B.mv (rw x rh half2), A.depth B.depth (rw x rh float),
//           params.txt "rwA rhA rwB rhB seqA hdr" (replay.py prepare writes all of these)
//   spv-dir: mvfg0.spv .. mvfg7.spv, mvfg10.spv
//   out.raw: the generated frame, 3840x2160 uint32 (same format as the inputs)
// The base hud_mask is what the console sends with its defaults and the UI masks on: 1 (HUD rules) | 512 (exact masks)
// | 65536 (the shadow's edge, on by default since TEST 5J) | 2 for 10-bit frames (mvfg.comp unpacks the 2:10:10:10 words
// itself, as on the console). The other shadow and exit-band bits are opt-outs: 0 is the console's default.
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>

#define CK(x)                                                                         \
    do                                                                                \
    {                                                                                 \
        VkResult r_ = (x);                                                            \
        if (r_ != VK_SUCCESS)                                                         \
        {                                                                             \
            fprintf(stderr, "%s:%d: %s -> %d\n", __FILE__, __LINE__, #x, (int)r_);    \
            exit(1);                                                                  \
        }                                                                             \
    } while (0)


/* mvfg.comp's ring and images (FG_RW x FG_RH: the largest render), the output, the pyramid, the buffers */
static const uint32_t W4 = 3840, H4 = 2160, RW = 2560, RH = 1440, RN = RW * RH, LEVELS = 9, TAGS = 256;
static const uint32_t UIM_TAG = 16, HUD_GROUPS = 128; /* mvfg.comp UIM_TAG, mvfg.inc FG_HUD_GROUPS */

struct Push /* mvfg.inc fg_push */
{
    uint32_t seq, ntimes;
    float t0, t1, t;
    uint32_t half_, hud_mask, stale;
    uint32_t rw, rh;
    float s;
    float vib, con;
};
static VkDevice dev;
static VkPhysicalDevice pd;
static VkQueue queue;
static uint32_t qfam;
static VkCommandPool pool;

static std::vector<char> read_file(const std::string &p, size_t want = 0)
{
    FILE *f = fopen(p.c_str(), "rb");
    if (!f)
    {
        fprintf(stderr, "cannot open %s\n", p.c_str());
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<char> d(n);
    if (n && fread(d.data(), 1, n, f) != n)
    {
        fprintf(stderr, "short read %s\n", p.c_str());
        exit(1);
    }
    fclose(f);
    if (want && n != want)
    {
        fprintf(stderr, "%s: %zu bytes, expected %zu\n", p.c_str(), n, want);
        exit(1);
    }
    return d;
}

static uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags want)
{
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want)
            return i;
    fprintf(stderr, "no memory type\n");
    exit(1);
}

struct Buf
{
    VkBuffer b;
    VkDeviceMemory m;
    void *p;
    size_t n;
};
static Buf make_buf(size_t n)
{
    Buf r{};
    r.n = n;
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = n;
    ci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    CK(vkCreateBuffer(dev, &ci, nullptr, &r.b));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev, r.b, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    CK(vkAllocateMemory(dev, &ai, nullptr, &r.m));
    CK(vkBindBufferMemory(dev, r.b, r.m, 0));
    CK(vkMapMemory(dev, r.m, 0, VK_WHOLE_SIZE, 0, &r.p));
    memset(r.p, 0, n);
    return r;
}

struct Img
{
    VkImage i;
    VkDeviceMemory m;
    VkImageView v;
    uint32_t w, h, bpp;
};
static Img make_img(VkFormat f, uint32_t w, uint32_t h, uint32_t bpp)
{
    Img r{};
    r.w = w;
    r.h = h;
    r.bpp = bpp;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = f;
    ci.extent = {w, h, 1};
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    CK(vkCreateImage(dev, &ci, nullptr, &r.i));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(dev, r.i, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, 0);
    CK(vkAllocateMemory(dev, &ai, nullptr, &r.m));
    CK(vkBindImageMemory(dev, r.i, r.m, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = r.i;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = f;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    CK(vkCreateImageView(dev, &vi, nullptr, &r.v));
    return r;
}

static VkCommandBuffer begin()
{
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    CK(vkAllocateCommandBuffers(dev, &ai, &cb));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CK(vkBeginCommandBuffer(cb, &bi));
    return cb;
}
static void submit(VkCommandBuffer cb)
{
    CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    CK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
    CK(vkQueueWaitIdle(queue));
    vkFreeCommandBuffers(dev, pool, 1, &cb);
}
static void barrier(VkCommandBuffer cb)
{
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr,
                         0, nullptr);
}
/* every image to GENERAL (zeroed), then the given data uploaded */
static void to_general(Img &im)
{
    VkCommandBuffer cb = begin();
    VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ib.image = im.i;
    ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &ib);
    VkClearColorValue z{};
    VkImageSubresourceRange rr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, im.i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
    submit(cb);
}
static void upload(Img &im, const void *data)
{
    const size_t n = (size_t)im.w * im.h * im.bpp;
    Buf s = make_buf(n);
    memcpy(s.p, data, n);
    VkCommandBuffer cb = begin();
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {im.w, im.h, 1};
    vkCmdCopyBufferToImage(cb, s.b, im.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    submit(cb);
    vkDestroyBuffer(dev, s.b, nullptr);
    vkFreeMemory(dev, s.m, nullptr);
}
static std::vector<char> download(Img &im)
{
    const size_t n = (size_t)im.w * im.h * im.bpp;
    Buf s = make_buf(n);
    VkCommandBuffer cb = begin();
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {im.w, im.h, 1};
    vkCmdCopyImageToBuffer(cb, im.i, VK_IMAGE_LAYOUT_GENERAL, s.b, 1, &c);
    submit(cb);
    std::vector<char> d(n);
    memcpy(d.data(), s.p, n);
    return d;
}

struct Pass
{
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline p;
    std::vector<VkDescriptorType> types;
};
static Pass make_pass(const std::string &spv, std::vector<VkDescriptorType> types)
{
    Pass r{};
    r.types = types;
    std::vector<VkDescriptorSetLayoutBinding> b(types.size());
    for (size_t i = 0; i < types.size(); i++)
        b[i] = {(uint32_t)i, types[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = (uint32_t)b.size();
    dci.pBindings = b.data();
    CK(vkCreateDescriptorSetLayout(dev, &dci, nullptr, &r.dsl));
    VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pci.setLayoutCount = 1;
    pci.pSetLayouts = &r.dsl;
    pci.pushConstantRangeCount = 1;
    pci.pPushConstantRanges = &pr;
    CK(vkCreatePipelineLayout(dev, &pci, nullptr, &r.pl));
    std::vector<char> code = read_file(spv);
    VkShaderModuleCreateInfo sci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    sci.codeSize = code.size();
    sci.pCode = (const uint32_t *)code.data();
    VkShaderModule sm;
    CK(vkCreateShaderModule(dev, &sci, nullptr, &sm));
    VkComputePipelineCreateInfo cci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = sm;
    cci.stage.pName = "main";
    cci.layout = r.pl;
    CK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cci, nullptr, &r.p));
    return r;
}

static VkDescriptorPool dpool;
static VkSampler sampler;
/* one binding: an image view (SI / ST / CS) or a buffer (SB) */
struct Bind
{
    Img *img;
    Buf *buf;
};
static VkDescriptorSet make_set(Pass &ps, std::vector<Bind> bs)
{
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &ps.dsl;
    VkDescriptorSet s;
    CK(vkAllocateDescriptorSets(dev, &ai, &s));
    std::vector<VkDescriptorImageInfo> ii(bs.size());
    std::vector<VkDescriptorBufferInfo> bi(bs.size());
    std::vector<VkWriteDescriptorSet> w(bs.size());
    for (size_t i = 0; i < bs.size(); i++)
    {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = s;
        w[i].dstBinding = (uint32_t)i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = ps.types[i];
        if (ps.types[i] == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER)
        {
            bi[i] = {bs[i].buf->b, 0, VK_WHOLE_SIZE};
            w[i].pBufferInfo = &bi[i];
        }
        else
        {
            ii[i] = {ps.types[i] == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ? sampler : VK_NULL_HANDLE, bs[i].img->v,
                     VK_IMAGE_LAYOUT_GENERAL};
            w[i].pImageInfo = &ii[i];
        }
    }
    vkUpdateDescriptorSets(dev, (uint32_t)w.size(), w.data(), 0, nullptr);
    return s;
}
static void run(VkCommandBuffer cb, Pass &ps, VkDescriptorSet s, const Push &pc, uint32_t gx, uint32_t gy)
{
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, ps.p);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, ps.pl, 0, 1, &s, 0, nullptr);
    vkCmdPushConstants(cb, ps.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cb, gx, gy, 1);
    barrier(cb);
}

/* mvfg.inc fg_dispatch: w x h invocations in 8 x 8 groups */
static void disp(VkCommandBuffer cb, Pass &ps, VkDescriptorSet s, const Push &pc, uint32_t w, uint32_t h)
{
    run(cb, ps, s, pc, (w + 7u) / 8u, (h + 7u) / 8u);
}

int main(int argc, char **argv)
{
    if (argc < 5)
    {
        fprintf(stderr, "usage: replay_mvfg <in-dir> <spv-dir> <out.raw> <hud_mask-or hex> [<hud_mask-and-not hex> [<t>]]\n");
        return 2;
    }
    const std::string in = argv[1], spv = argv[2], outp = argv[3];
    const uint32_t f_or = (uint32_t)strtoul(argv[4], nullptr, 16);
    const uint32_t f_not = argc > 5 ? (uint32_t)strtoul(argv[5], nullptr, 16) : 0u;
    const float t = argc > 6 ? (float)atof(argv[6]) : 0.5f;

    uint32_t rwA, rhA, rwB, rhB, hdr;
    unsigned long long seqA;
    {
        std::vector<char> p = read_file(in + "/params.txt");
        p.push_back(0);
        if (sscanf(p.data(), "%u %u %u %u %llu %u", &rwA, &rhA, &rwB, &rhB, &seqA, &hdr) != 6)
        {
            fprintf(stderr, "params.txt: rwA rhA rwB rhB seqA hdr\n");
            return 1;
        }
    }
    /* mvfg.inc fg_render_size / fg_gen_size: a size outside 256x144 .. 2560x1440 is not generated, and neither is a
     * pair whose two frames differ in size (the console shows real frames then) */
    if (rwB < 256u || rhB < 144u || rwB > RW || rhB > RH || rwA != rwB || rhA != rhB)
    {
        fprintf(stderr, "render sizes %ux%u (A), %ux%u (B): MOTION generates only when both are the same, within "
                        "256x144 .. %ux%u\n", rwA, rhA, rwB, rhB, RW, RH);
        return 1;
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VkInstance inst;
    CK(vkCreateInstance(&ici, nullptr, &inst));
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(inst, &n, nullptr);
    if (!n)
    {
        fprintf(stderr, "no Vulkan device (lavapipe: VK_ICD_FILENAMES / VK_DRIVER_FILES)\n");
        return 1;
    }
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(inst, &n, pds.data());
    /* the first device, or with REPLAY_DEVICE=<part of its name> that one (a PC with a GPU driver and lavapipe) */
    pd = pds[0];
    VkPhysicalDeviceProperties props;
    if (const char *want = getenv("REPLAY_DEVICE"))
        for (VkPhysicalDevice d : pds)
        {
            vkGetPhysicalDeviceProperties(d, &props);
            if (strstr(props.deviceName, want))
                pd = d;
        }
    vkGetPhysicalDeviceProperties(pd, &props);
    fprintf(stderr, "device: %s\n", props.deviceName);
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qf(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, qf.data());
    for (qfam = 0; qfam < qn && !(qf[qfam].queueFlags & VK_QUEUE_COMPUTE_BIT); qfam++)
        ;
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = qfam;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    VkPhysicalDeviceFeatures feats{};
    feats.shaderStorageImageWriteWithoutFormat = VK_TRUE;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.pEnabledFeatures = &feats;
    CK(vkCreateDevice(pd, &dci, nullptr, &dev));
    vkGetDeviceQueue(dev, qfam, 0, &queue);
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex = qfam;
    CK(vkCreateCommandPool(dev, &cpi, nullptr, &pool));
    VkDescriptorPoolSize ps[4] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 16},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 128},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 64},
                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 64;
    dpi.poolSizeCount = 4;
    dpi.pPoolSizes = ps;
    CK(vkCreateDescriptorPool(dev, &dpi, nullptr, &dpool));
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR; /* mvfg.inc g_fg_sampler: linear, clamped */
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    CK(vkCreateSampler(dev, &sci, nullptr, &sampler));

    /* the passes, with mvfg.inc's descriptor types (t0 .. t8) */
    const VkDescriptorType SI = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, ST = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                           SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    Pass p0 = make_pass(spv + "/mvfg0.spv", {SI, SI, SB, SB});
    Pass p1 = make_pass(spv + "/mvfg1.spv", {SB, ST, SB, ST, ST});
    Pass p2 = make_pass(spv + "/mvfg2.spv", {ST, SB});
    Pass p3 = make_pass(spv + "/mvfg3.spv", {ST, SB, ST, ST});
    Pass p4 = make_pass(spv + "/mvfg4.spv", {ST, ST});
    Pass p5 = make_pass(spv + "/mvfg5.spv", {ST, ST});
    Pass p6 = make_pass(spv + "/mvfg6.spv", {CS, CS, ST, SB, SB, SB, ST, SB});
    Pass p7 = make_pass(spv + "/mvfg7.spv", {CS, CS, ST, SB, SB, SB, ST, SB});
    Pass p10 = make_pass(spv + "/mvfg10.spv", {ST, SB, SB, SB});

    /* the resources, sized as mvfg.inc's (the ring and the pyramid at 2560x1440 whatever the live render size) */
    Img mvA = make_img(VK_FORMAT_R16G16_SFLOAT, rwA, rhA, 4), dpA = make_img(VK_FORMAT_R32_SFLOAT, rwA, rhA, 4);
    Img mvB = make_img(VK_FORMAT_R16G16_SFLOAT, rwB, rhB, 4), dpB = make_img(VK_FORMAT_R32_SFLOAT, rwB, rhB, 4);
    Img dil = make_img(VK_FORMAT_R16G16B16A16_SFLOAT, RW, RH, 8);
    Img lvl[2][LEVELS + 1];
    uint32_t aw[LEVELS + 1], ah[LEVELS + 1];
    for (uint32_t l = 0; l <= LEVELS; l++)
    {
        aw[l] = l == 0 ? RW : (aw[l - 1] + 1u) / 2u;
        ah[l] = l == 0 ? RH : (ah[l - 1] + 1u) / 2u;
        lvl[0][l] = make_img(VK_FORMAT_R16G16B16A16_SFLOAT, aw[l], ah[l], 8);
        if (l == 0) /* the second generated frame's level 0: passes 1 and 3 are bound to it, gens 1 never reads it */
            lvl[1][0] = make_img(VK_FORMAT_R16G16B16A16_SFLOAT, aw[0], ah[0], 8);
    }
    Img frA = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4), frB = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4);
    Img out = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4);
    for (Img *im : {&mvA, &dpA, &mvB, &dpB, &dil, &lvl[1][0], &frA, &frB, &out})
        to_general(*im);
    for (uint32_t l = 0; l <= LEVELS; l++)
        to_general(lvl[0][l]);
    upload(mvA, read_file(in + "/A.mv", (size_t)rwA * rhA * 4).data());
    upload(dpA, read_file(in + "/A.depth", (size_t)rwA * rhA * 4).data());
    upload(mvB, read_file(in + "/B.mv", (size_t)rwB * rhB * 4).data());
    upload(dpB, read_file(in + "/B.depth", (size_t)rwB * rhB * 4).data());
    upload(frA, read_file(in + "/A.words", (size_t)W4 * H4 * 4).data());
    upload(frB, read_file(in + "/B.words", (size_t)W4 * H4 * 4).data());
    Buf snap = make_buf((size_t)RN * 8 * 3), keys = make_buf((size_t)RN * 4 * 2), tags = make_buf(TAGS * 4),
        masks = make_buf((size_t)8 << 20); /* FG_MASK_BYTES is ~7.1 MB */

    VkDescriptorSet sSnapA = make_set(p0, {{&mvA}, {&dpA}, {nullptr, &snap}, {nullptr, &tags}});
    VkDescriptorSet sSnapB = make_set(p0, {{&mvB}, {&dpB}, {nullptr, &snap}, {nullptr, &tags}});
    VkDescriptorSet sPrep = make_set(p1, {{nullptr, &snap}, {&dil}, {nullptr, &keys}, {&lvl[0][0]}, {&lvl[1][0]}});
    VkDescriptorSet sScat = make_set(p2, {{&dil}, {nullptr, &keys}});
    VkDescriptorSet sScat2 = make_set(p3, {{&dil}, {nullptr, &keys}, {&lvl[0][0]}, {&lvl[1][0]}});
    VkDescriptorSet sDown[LEVELS], sUp[LEVELS];
    for (uint32_t l = 0; l < LEVELS; l++)
    {
        sDown[l] = make_set(p4, {{&lvl[0][l]}, {&lvl[0][l + 1]}});
        sUp[l] = make_set(p5, {{&lvl[0][l]}, {&lvl[0][l + 1]}});
    }
    VkDescriptorSet sHole = make_set(p10, {{&lvl[0][0]}, {nullptr, &keys}, {nullptr, &snap}, {nullptr, &tags}});
    std::vector<Bind> res = {{&frA}, {&frB}, {&lvl[0][0]}, {nullptr, &keys}, {nullptr, &snap}, {nullptr, &tags},
                             {&out}, {nullptr, &masks}};
    VkDescriptorSet sRes = make_set(p6, res), sHud = make_set(p7, res);

    const uint32_t a = (uint32_t)seqA, b = a + 1u;
    const uint32_t hud_mask = ((1u | 512u | 65536u | (hdr ? 2u : 0u)) | f_or) & ~f_not;
    /* the exact UI masks, empty: both frames' mask slots hold their frames (mvfg.comp masks_for), no pixel is UI */
    uint32_t *tg = (uint32_t *)tags.p;
    if (hud_mask & 512u)
    {
        tg[UIM_TAG + a % 3u] = a;
        tg[UIM_TAG + b % 3u] = b;
    }

    Push pc{};
    pc.ntimes = 1;
    pc.t0 = t;
    pc.t1 = 2.0f / 3.0f;
    pc.hud_mask = hud_mask;
    VkCommandBuffer cb = begin();
    /* block a - 1 snapshots frame a's motion + depth into slot a (tag a); block a, frame b's (mvfg.inc fg_snap) */
    pc.seq = a - 1u, pc.rw = rwA, pc.rh = rhA, pc.s = (float)W4 / (float)rwA;
    disp(cb, p0, sSnapA, pc, rwA, rhA);
    pc.seq = a, pc.rw = rwB, pc.rh = rhB, pc.s = (float)W4 / (float)rwB;
    disp(cb, p0, sSnapB, pc, rwB, rhB);
    /* block b (mvfg_record after its own snapshot, which is frame b + 1's and is not read here) */
    pc.seq = b;
    disp(cb, p1, sPrep, pc, pc.rw, pc.rh);
    disp(cb, p2, sScat, pc, pc.rw, pc.rh);
    disp(cb, p3, sScat2, pc, pc.rw, pc.rh);
    uint32_t lw[LEVELS + 1], lh[LEVELS + 1];
    lw[0] = pc.rw, lh[0] = pc.rh;
    for (uint32_t l = 1; l <= LEVELS; l++)
        lw[l] = (lw[l - 1] + 1u) / 2u, lh[l] = (lh[l - 1] + 1u) / 2u;
    Push pl = pc;
    for (uint32_t l = 0; l < LEVELS; l++)
    {
        pl.rw = lw[l], pl.rh = lh[l];
        disp(cb, p4, sDown[l], pl, lw[l + 1], lh[l + 1]);
    }
    for (int l = (int)LEVELS - 1; l >= 0; l--)
    {
        pl.rw = lw[l], pl.rh = lh[l];
        disp(cb, p5, sUp[l], pl, lw[l], lh[l]);
    }
    pc.t = pc.t0, pc.half_ = 0;
    disp(cb, p10, sHole, pc, pc.rw, pc.rh);
    if (pc.hud_mask & 1u)
    {
        pc.half_ = 0;
        disp(cb, p7, sHud, pc, 1, 1);
        pc.half_ = 1;
        disp(cb, p7, sHud, pc, HUD_GROUPS * 8u, 8u);
    }
    pc.t = pc.t0, pc.half_ = 0;
    disp(cb, p6, sRes, pc, W4, H4);
    submit(cb);

    std::vector<char> o = download(out);
    FILE *f = fopen(outp.c_str(), "wb");
    if (!f || fwrite(o.data(), 1, o.size(), f) != o.size())
    {
        fprintf(stderr, "cannot write %s\n", outp.c_str());
        return 1;
    }
    fclose(f);
    fprintf(stderr, "hud_mask 0x%x, t %.3f, render %ux%u | tags: slot %u = %u (frame A %u), slot %u = %u (frame B %u), "
                    "HUD check 0x%x, NaN/Inf vectors %u, too long %u\n",
            hud_mask, t, rwB, rhB, a % 3u, tg[a % 3u], a, b % 3u, tg[b % 3u], b, tg[3], tg[9], tg[11]);
    return 0;
}
