// mreplay.cpp - run MOTION (native/m3b3/mvfg.comp passes 1, 2, 3, 4, 5, 10, 6) on the PC with lavapipe, on frames
// captured from the console (the calibration capture, /data/ps5-mv-calib). Same SPIR-V, same pass order, same push
// constants and bindings as mvfg.inc's MOTION block for one generated frame; no HUD rules, no UI masks, no Guard (the
// world is what this measures).
//
// usage: mreplay <in-dir> <spv-dir> <out.raw> <t> [<hud_mask>]
//   in-dir: A.words B.words (3840x2160 uint32 RGBA8, linear), A.snap B.snap (rw x rh uvec2: half2 motion, float depth -
//           the shader's own snapshot format; B's motion points from B to A), params.txt "rw rh"
//   out.raw: the generated frame at time t (0 = A, 1 = B), 3840x2160 uint32
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>

#define CK(x)                                                                                                          \
    do                                                                                                                 \
    {                                                                                                                  \
        VkResult r_ = (x);                                                                                             \
        if (r_ != VK_SUCCESS)                                                                                          \
        {                                                                                                              \
            fprintf(stderr, "%s:%d: %s -> %d\n", __FILE__, __LINE__, #x, (int)r_);                                     \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

static const uint32_t W4 = 3840, H4 = 2160, RW = 2560, RH = 1440, RN = RW * RH, LEVELS = 9;

struct Push /* mvfg.inc fg_push */
{
    uint32_t seq, ntimes;
    float t0, t1, t;
    uint32_t half_, hud_mask, stale;
    uint32_t rw, rh;
    float s, vib, con;
};

static VkDevice dev;
static VkPhysicalDevice pd;
static VkQueue queue;
static uint32_t qfam;
static VkCommandPool pool;
static VkDescriptorPool dpool;
static VkSampler sampler;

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
        exit(1);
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
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr, 0,
                         nullptr);
}
static Img make_img(VkFormat f, uint32_t w, uint32_t h, uint32_t bpp)
{
    Img r{};
    r.w = w, r.h = h, r.bpp = bpp;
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
    VkCommandBuffer cb = begin();
    VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ib.image = r.i;
    ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
    VkClearColorValue z{};
    VkImageSubresourceRange rr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, r.i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
    submit(cb);
    return r;
}
static void xfer(Img &im, void *data, bool up)
{
    const size_t n = (size_t)im.w * im.h * im.bpp;
    Buf s = make_buf(n);
    if (up)
        memcpy(s.p, data, n);
    VkCommandBuffer cb = begin();
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {im.w, im.h, 1};
    if (up)
        vkCmdCopyBufferToImage(cb, s.b, im.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    else
        vkCmdCopyImageToBuffer(cb, im.i, VK_IMAGE_LAYOUT_GENERAL, s.b, 1, &c);
    submit(cb);
    if (!up)
        memcpy(data, s.p, n);
    vkDestroyBuffer(dev, s.b, nullptr);
    vkFreeMemory(dev, s.m, nullptr);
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
static void run(VkCommandBuffer cb, Pass &ps, VkDescriptorSet s, const Push &pc, uint32_t w, uint32_t h)
{
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, ps.p);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, ps.pl, 0, 1, &s, 0, nullptr);
    vkCmdPushConstants(cb, ps.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cb, (w + 7) / 8, (h + 7) / 8, 1); /* mvfg.inc fg_dispatch */
    barrier(cb);
}

int main(int argc, char **argv)
{
    if (argc < 5)
    {
        fprintf(stderr, "usage: mreplay <in-dir> <spv-dir> <out.raw> <t> [<hud_mask>] [<ids.raw>]\n");
        return 2;
    }
    const std::string in = argv[1], spv = argv[2], outp = argv[3];
    const float t = (float)atof(argv[4]);
    const uint32_t hud = argc > 5 ? (uint32_t)strtoul(argv[5], nullptr, 0) : 0u;
    uint32_t rw, rh;
    {
        std::vector<char> p = read_file(in + "/params.txt");
        p.push_back(0);
        if (sscanf(p.data(), "%u %u", &rw, &rh) != 2)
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
        return 1;
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(inst, &n, pds.data());
    pd = pds[0];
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
    VkDescriptorPoolSize ps[4] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 64},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 128},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128},
                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 64;
    dpi.poolSizeCount = 4;
    dpi.pPoolSizes = ps;
    CK(vkCreateDescriptorPool(dev, &dpi, nullptr, &dpool));
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    CK(vkCreateSampler(dev, &sci, nullptr, &sampler));

    const VkDescriptorType ST = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                           CS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    Pass p1 = make_pass(spv + "/mvfg1.spv", {SB, ST, SB, ST, ST});
    Pass p2 = make_pass(spv + "/mvfg2.spv", {ST, SB});
    Pass p3 = make_pass(spv + "/mvfg3.spv", {ST, SB, ST, ST});
    Pass p4 = make_pass(spv + "/mvfg4.spv", {ST, ST});
    Pass p5 = make_pass(spv + "/mvfg5.spv", {ST, ST});
    Pass p10 = make_pass(spv + "/mvfg10.spv", {ST, SB, SB, SB});
    Pass p6 = make_pass(spv + "/mvfg6.spv", {CS, CS, ST, SB, SB, SB, ST, SB});

    const VkFormat F16 = VK_FORMAT_R16G16B16A16_SFLOAT;
    Img dil = make_img(F16, RW, RH, 8);
    Img lvl[2][LEVELS + 1];
    uint32_t lw[LEVELS + 1], lh[LEVELS + 1];
    for (uint32_t l = 0; l <= LEVELS; l++)
    {
        lw[l] = l == 0 ? RW : (lw[l - 1] + 1) / 2;
        lh[l] = l == 0 ? RH : (lh[l - 1] + 1) / 2;
        for (int h = 0; h < 2; h++)
            lvl[h][l] = make_img(F16, lw[l], lh[l], 8);
    }
    Img frA = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4), frB = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4);
    Img out = make_img(VK_FORMAT_R8G8B8A8_UNORM, W4, H4, 4);
    xfer(frA, read_file(in + "/A.words", (size_t)W4 * H4 * 4).data(), true);
    xfer(frB, read_file(in + "/B.words", (size_t)W4 * H4 * 4).data(), true);
    Buf snap = make_buf((size_t)RN * 8 * 3), keys = make_buf((size_t)RN * 4 * 2), tags = make_buf(256 * 4),
        masks = make_buf((size_t)16 << 20);

    /* frames: A = seq - 1, B = seq; slot = frame % 3 */
    const uint32_t seq = 1000;
    const uint32_t sA = (seq - 1) % 3, sB = seq % 3;
    memset(tags.p, 0xff, tags.n);
    uint32_t *tg = (uint32_t *)tags.p;
    tg[sA] = seq - 1;
    tg[sB] = seq;
    {
        std::vector<char> a = read_file(in + "/A.snap", (size_t)rw * rh * 8), b = read_file(in + "/B.snap", (size_t)rw * rh * 8);
        char *s = (char *)snap.p;
        for (uint32_t y = 0; y < rh; y++)
        {
            memcpy(s + ((size_t)sA * RN + (size_t)y * RW) * 8, a.data() + (size_t)y * rw * 8, (size_t)rw * 8);
            memcpy(s + ((size_t)sB * RN + (size_t)y * RW) * 8, b.data() + (size_t)y * rw * 8, (size_t)rw * 8);
        }
    }

    VkDescriptorSet s1 = make_set(p1, {{nullptr, &snap}, {&dil}, {nullptr, &keys}, {&lvl[0][0]}, {&lvl[1][0]}});
    VkDescriptorSet s2 = make_set(p2, {{&dil}, {nullptr, &keys}});
    VkDescriptorSet s3 = make_set(p3, {{&dil}, {nullptr, &keys}, {&lvl[0][0]}, {&lvl[1][0]}});
    std::vector<VkDescriptorSet> sdown(LEVELS), sup(LEVELS);
    for (uint32_t l = 0; l < LEVELS; l++)
    {
        sdown[l] = make_set(p4, {{&lvl[0][l]}, {&lvl[0][l + 1]}});
        sup[l] = make_set(p5, {{&lvl[0][l]}, {&lvl[0][l + 1]}});
    }
    VkDescriptorSet s10 = make_set(p10, {{&lvl[0][0]}, {nullptr, &keys}, {nullptr, &snap}, {nullptr, &tags}});
    VkDescriptorSet s6 = make_set(p6, {{&frA}, {&frB}, {&lvl[0][0]}, {nullptr, &keys}, {nullptr, &snap}, {nullptr, &tags},
                                       {&out}, {nullptr, &masks}});

    Push pc{};
    pc.seq = seq;
    pc.ntimes = 1;
    pc.t0 = pc.t1 = pc.t = t;
    pc.half_ = 0;
    pc.hud_mask = hud;
    pc.rw = rw, pc.rh = rh;
    pc.s = (float)W4 / (float)rw;
    VkCommandBuffer cb = begin();
    run(cb, p1, s1, pc, rw, rh);
    run(cb, p2, s2, pc, rw, rh);
    run(cb, p3, s3, pc, rw, rh);
    uint32_t vw[LEVELS + 1], vh[LEVELS + 1];
    vw[0] = rw, vh[0] = rh;
    for (uint32_t l = 1; l <= LEVELS; l++)
        vw[l] = (vw[l - 1] + 1) / 2, vh[l] = (vh[l - 1] + 1) / 2;
    Push pl = pc;
    for (uint32_t l = 0; l < LEVELS; l++)
    {
        pl.rw = vw[l], pl.rh = vh[l];
        run(cb, p4, sdown[l], pl, vw[l + 1], vh[l + 1]);
    }
    for (int l = (int)LEVELS - 1; l >= 0; l--)
    {
        pl.rw = vw[l], pl.rh = vh[l];
        run(cb, p5, sup[l], pl, vw[l], vh[l]);
    }
    if (!getenv("MR_NOP10"))
        run(cb, p10, s10, pc, rw, rh);
    run(cb, p6, s6, pc, W4, H4);
    submit(cb);

    std::vector<char> o((size_t)W4 * H4 * 4);
    xfer(out, o.data(), false);
    FILE *f = fopen(outp.c_str(), "wb");
    if (!f || fwrite(o.data(), 1, o.size(), f) != o.size())
        return 1;
    fclose(f);
    /* the motion field at time t (level 0), for the scorer: rw x rh rgba16f, plus the hole map (keys == 0) */
    if (getenv("MR_DUMP"))
    {
        std::vector<char> m((size_t)RW * RH * 8);
        xfer(lvl[0][0], m.data(), false);
        FILE *g = fopen((outp + ".lvl0").c_str(), "wb");
        for (uint32_t y = 0; y < rh; y++)
            fwrite(m.data() + (size_t)y * RW * 8, 1, (size_t)rw * 8, g);
        fclose(g);
        FILE *k = fopen((outp + ".keys").c_str(), "wb");
        for (uint32_t y = 0; y < rh; y++)
            fwrite((char *)keys.p + (size_t)y * RW * 4, 1, (size_t)rw * 4, k);
        fclose(k);
    }
    fprintf(stderr, "mreplay: %ux%u t=%.3f hud=0x%x -> %s\n", rw, rh, t, hud, outp.c_str());
    return 0;
}
