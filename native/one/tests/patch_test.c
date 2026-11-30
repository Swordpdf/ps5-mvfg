/* patch_test.c - host test of native/one/patches.inc, the game patches the one payload applies at launch
 * (the PS Patch System's PPSA38500.xml, written by the payload itself). No PS5 and no SDK: a fake eboot image at a
 * base that is not 0x400000, stubbed kernel calls, and the flags in a temporary directory (GP_FLAG_DIR).
 *
 * What it pins down, because these writes land in a stranger's game:
 *   - a patch is written only when EVERY one of its sites holds the original bytes; one different byte skips the
 *     whole patch, with nothing written;
 *   - two frame-rate patches switched on at once: the first in GP_PATCHES order wins, the other is skipped;
 *   - a patch that is already in place is left alone, and a half-applied one is completed;
 *   - a site that cannot be read stops the call (0 = the game is not readable yet) and writes nothing;
 *   - the addresses are eboot-relative: they land at base + (addr - 0x400000), not at the raw XML address.
 * Build and run: bash native/one/tests/run_patch_test.sh */
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define IMG_BASE 0x400000u
#define IMG_END 0x0b000000u /* past the last site (0x0afab4a0 + 8) */
#define IMG_BYTES ((size_t)(IMG_END - IMG_BASE))

static uint8_t *g_img;
static uintptr_t g_base;      /* what the fake kernel returns: not 0x400000, so the offset is exercised */
static uintptr_t g_rd_fail;   /* this address cannot be read (0 = none) */
static int g_fails;
static char g_flags[256];

static void fail(const char *what, int line) {
    fprintf(stderr, "FAIL line %d: %s\n", line, what);
    g_fails++;
}
#define CHECK(c) do { if (!(c)) fail(#c, __LINE__); } while (0)

/* ---- the kernel calls patches.inc uses ---- */
static void out(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("  ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}
uintptr_t kernel_dynlib_mapbase_addr(int pid, int handle) {
    (void)pid;
    (void)handle;
    return g_base;
}
static int in_img(uintptr_t a, size_t n) {
    return a >= (uintptr_t)g_img && n <= (size_t)((uintptr_t)g_img + IMG_BYTES - a);
}
static int rd(int pid, uintptr_t addr, void *dst, size_t n) {
    (void)pid;
    if (addr == g_rd_fail || !in_img(addr, n))
        return -1;
    memcpy(dst, (const void *)addr, n);
    return 0;
}
static int wr(int pid, uintptr_t addr, const void *src, size_t n) {
    (void)pid;
    if (!in_img(addr, n))
        return -1;
    memcpy((void *)addr, src, n);
    return 0;
}
static int proc_stopped(int pid) { (void)pid; return -1; } /* not stopped: the SIGCONT loop is skipped */
static void sleep_ms(long ms) { (void)ms; }

#include "../patches.inc"

/* ---- the fake eboot ---- */
static uint8_t *at(uint32_t va) { return g_img + (va - IMG_BASE); }

static void img_reset(void) {
    memset(g_img, 0xcc, IMG_BYTES);
    for (int p = 0; p < GP_COUNT; p++)
        for (uint32_t l = 0; l < GP_PATCHES[p].nlines; l++) {
            const struct gp_line *ln = &GP_PATCHES[p].lines[l];
            memcpy(at(ln->addr), ln->orig, ln->len);
        }
    g_rd_fail = 0;
}
static int site_is(const char *id, uint32_t line, int patched) {
    const struct gp_patch *p = 0;
    for (int i = 0; i < GP_COUNT; i++)
        if (strcmp(GP_PATCHES[i].id, id) == 0)
            p = &GP_PATCHES[i];
    if (!p || line >= p->nlines)
        return 0;
    const struct gp_line *ln = &p->lines[line];
    return memcmp(at(ln->addr), patched ? ln->patch : ln->orig, ln->len) == 0;
}
/* all sites hold the original bytes, except `skip` (a corrupted or already-patched site) */
static int patch_orig_except(const char *id, uint32_t skip) {
    for (int i = 0; i < GP_COUNT; i++)
        if (strcmp(GP_PATCHES[i].id, id) == 0)
            for (uint32_t l = 0; l < GP_PATCHES[i].nlines; l++)
                if (l != skip && !site_is(id, l, 0))
                    return 0;
    return 1;
}
static int patch_is(const char *id, int patched) {
    for (int i = 0; i < GP_COUNT; i++)
        if (strcmp(GP_PATCHES[i].id, id) == 0)
            for (uint32_t l = 0; l < GP_PATCHES[i].nlines; l++)
                if (!site_is(id, l, patched))
                    return 0;
    return 1;
}
static uint64_t img_hash(void) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < IMG_BYTES; i++)
        h = (h ^ g_img[i]) * 0x100000001b3ull;
    return h;
}
static void flag(const char *id, int on) {
    char p[300];
    snprintf(p, sizeof(p), "%s/ps5-fg-patch-%s", g_flags, id);
    if (on)
        (void)mkdir(p, 0777);
    else
        (void)rmdir(p);
}

int main(void) {
    snprintf(g_flags, sizeof(g_flags), "%s", GP_FLAG_DIR);
    g_img = mmap(NULL, IMG_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (g_img == MAP_FAILED) {
        perror("mmap");
        return 2;
    }
    g_base = (uintptr_t)g_img; /* the image starts at the eboot base: base + addr - GP_BASE == g_img + addr - IMG_BASE */

    /* 1. nothing switched on: nothing written, and the call says it is done */
    img_reset();
    uint64_t h0 = img_hash();
    CHECK(one_patch_game(999999) == 1);
    CHECK(img_hash() == h0);

    /* 2. one patch: exactly its sites, at base + (addr - 0x400000) */
    img_reset();
    flag("fps-40", 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_is("fps-40", 1)); /* fps-unlock shares 3 sites and must not have written its own value */
    CHECK(site_is("fps-40", 0, 1)); /* 0x045ec831: the first byte of the patched site, through the base offset */
    CHECK(*at(0x045ec831) == GP_PATCHES[6].lines[0].patch[0]);
    flag("fps-40", 0);

    /* 3. two frame-rate patches: the first in GP_PATCHES order wins, the other is skipped */
    img_reset();
    flag("fps-unlock", 1);
    flag("fps-40", 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_is("fps-unlock", 1));
    flag("fps-unlock", 0);
    flag("fps-40", 0);

    /* 4. one different byte: the whole patch is skipped, nothing of it written */
    img_reset();
    *at(0x08922321) ^= 0xff; /* the last site of fps-40 */
    flag("fps-40", 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_orig_except("fps-40", 5)); /* the other 5 sites untouched: no partial write */
    CHECK(*at(0x08922321) == (uint8_t)(GP_PATCHES[6].lines[5].orig[0] ^ 0xff));
    flag("fps-40", 0);

    /* 5. ... and it does not stop the other patches */
    img_reset();
    *at(0x08922321) ^= 0xff;
    flag("fps-40", 1);
    flag("pssr-off", 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_orig_except("fps-40", 5));
    CHECK(patch_is("pssr-off", 1));
    flag("fps-40", 0);
    flag("pssr-off", 0);

    /* 6. already in place: left alone (the PS Patch System loaded too) */
    img_reset();
    flag("gpumem", 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_is("gpumem", 1));
    h0 = img_hash();
    CHECK(one_patch_game(999999) == 1);
    CHECK(img_hash() == h0);
    flag("gpumem", 0);

    /* 7. half applied (a crash mid-write): the rest is completed */
    img_reset();
    flag("gpumem", 1);
    for (uint32_t l = 0; l < 4; l++) {
        const struct gp_line *ln = &GP_PATCHES[3].lines[l];
        memcpy(at(ln->addr), ln->patch, ln->len);
    }
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_is("gpumem", 1));
    flag("gpumem", 0);

    /* 8. a site that cannot be read: stop (0 = call again), write nothing */
    img_reset();
    flag("fps-40", 1);
    g_rd_fail = (uintptr_t)at(0x045ec831);
    h0 = img_hash();
    CHECK(one_patch_game(999999) == 0);
    CHECK(img_hash() == h0);
    g_rd_fail = 0;
    flag("fps-40", 0);

    /* 9. the GPU memory patch changes exactly one byte per site: 6236 MiB -> 5204 MiB (-1 GiB) */
    img_reset();
    flag("gpumem", 1);
    CHECK(one_patch_game(999999) == 1);
    {
        const uint64_t after = 0x145c00000ull; /* 6236 MiB - 1 GiB, little-endian at the first gpumem site */
        uint64_t v = 0;
        memcpy(&v, at(0x0107a3e1), sizeof(v));
        CHECK(v == after);
    }
    flag("gpumem", 0);

    /* 10. every switch on: the three frame-rate patches still apply one, and all the others apply */
    img_reset();
    for (int i = 0; i < GP_COUNT; i++)
        flag(GP_PATCHES[i].id, 1);
    CHECK(one_patch_game(999999) == 1);
    CHECK(patch_is("fps-unlock", 1));
    CHECK(!site_is("fps-40", 3, 1) && !site_is("fps-full", 3, 1)); /* neither wrote its own value (0 / 2) */
    for (int i = 2; i < GP_COUNT; i++)
        if (strcmp(GP_PATCHES[i].id, "fps-40") != 0 && strcmp(GP_PATCHES[i].id, "fps-full") != 0)
            CHECK(patch_is(GP_PATCHES[i].id, 1));
    for (int i = 0; i < GP_COUNT; i++)
        flag(GP_PATCHES[i].id, 0);

    if (g_fails) {
        fprintf(stderr, "%d check(s) FAILED\n", g_fails);
        return 1;
    }
    int sites = 0;
    for (int i = 0; i < GP_COUNT; i++)
        sites += (int)GP_PATCHES[i].nlines;
    printf("all checks passed (%d patches, %d sites)\n", GP_COUNT, sites);
    return 0;
}
