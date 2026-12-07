/* gfx_readout.inc (included by mvview.inc) - the game's live shadow and volumetrics settings, one log line when they
 * change (2026-12, AI-assisted). It settles which shadow tier, atlas size and cascade count a base PS5 and a Pro really
 * run, before any shadow switch is built.
 *
 * READ ONLY: nothing is written to the game. Every read is checked first with sceKernelQueryMemoryProtection (mapped
 * and CPU-readable); a value that can't be read is logged as "-".
 *
 * The addresses come from a static read of the eboot (the shadow RE notes, 2026-12-07; eboot vaddr + GAME_BASE). None
 * was checked on a console:
 *  - the settings manager obj = *(*(0xe76f510) + 8); shadow tier obj+0xc64; graphics block G = obj+0xc18 (G+0x134,
 *    +0x148 as u32, G+0x14c, +0x155 as bytes); volumetrics settings obj+0xda8 (raymarch), obj+0xda4 (light);
 *  - the renderer's globals: volumetrics tiers in use 0xbe44d68 / 0xbe44d6c, cascade max 0xbe86ba0, active cascades
 *    0xbe86b94 (changes from frame to frame, so it isn't part of the change test), bytes 0xbe869c0 and 0xbe869c1
 *    (which atlas is used: 0 main, 1 half-size);
 *  - the atlas textures 0xbe85ba8 (main) and 0xbe85bb0 (half-size): w / h as u16 at [[tex + 8] + 0x38 / 0x3a].
 * The worker checks every 2 s once the upscaler hook is ready (g_ul_ready), at most GR_MAX_LINES lines a session. */

#define GR_LOG "/data/ps5-fg/logs/ps5-worker.txt"
#define GR_SETTINGS_ROOT (GAME_BASE + 0xe76f510ull)
#define GR_EVERY_NS 2000000000ull
#define GR_MAX_LINES 16u
#define GR_NONE (~0ull) /* not readable */

/* [p, p + n) mapped and CPU-readable (one mapping); no cache, since heap mappings can change */
static bool gr_readable(uint64_t p, uint64_t n)
{
    if (!sceKernelQueryMemoryProtection || p < 0x10000ull || p + n > 0x0000800000000000ull || (p & (n - 1u)) != 0)
        return false;
    void *start = nullptr, *end = nullptr;
    uint32_t prot = 0;
    if (sceKernelQueryMemoryProtection((void *)(uintptr_t)p, &start, &end, &prot) != 0)
        return false;
    return (prot & 1u) != 0 && (uint64_t)(uintptr_t)start <= p && p + n <= (uint64_t)(uintptr_t)end;
}

/* an aligned n-byte read (1, 2, 4 or 8), or GR_NONE */
static uint64_t gr_rd(uint64_t p, uint64_t n)
{
    if (p == GR_NONE || !gr_readable(p, n))
        return GR_NONE;
    switch (n)
    {
    case 1: return *(const volatile uint8_t *)(uintptr_t)p;
    case 2: return *(const volatile uint16_t *)(uintptr_t)p;
    case 4: return *(const volatile uint32_t *)(uintptr_t)p;
    default: return *(const volatile uint64_t *)(uintptr_t)p;
    }
}

/* the field at off of the object at the pointer p, or GR_NONE */
static uint64_t gr_at(uint64_t p, uint64_t off, uint64_t n)
{
    return p == GR_NONE || !mv_plausible(p) ? GR_NONE : gr_rd(p + off, n);
}

enum
{
    GR_TIER, GR_G134, GR_G148, GR_G14C, GR_G155, GR_FOG_RM_SET, GR_FOG_LT_SET, GR_FOG_RM, GR_FOG_LT, GR_CASC_MAX,
    GR_B9C0, GR_ATLAS_SW, GR_MAIN_W, GR_MAIN_H, GR_HALF_W, GR_HALF_H,
    GR_KEYS,      /* the change test covers the values above */
    GR_CASC_NOW = GR_KEYS,
    GR_N
};

static uint64_t g_gr_seen[GR_KEYS];
static uint32_t g_gr_lines = 0;
static uint64_t g_gr_last = 0;

static const char *gr_s(char (&b)[24], uint64_t v, bool hex)
{
    if (v == GR_NONE)
        snprintf(b, sizeof(b), "-");
    else
        snprintf(b, sizeof(b), hex ? "%#llx" : "%llu", (unsigned long long)v);
    return b;
}

/* the worker (mvview_poll) */
static void gfx_readout_poll(void)
{
    if (!g_ul_ready || g_gr_lines >= GR_MAX_LINES)
        return;
    const uint64_t now = tsc();
    if (g_gr_last != 0 && TSC_NS(g_gr_last, now) < GR_EVERY_NS)
        return;
    g_gr_last = now;

    uint64_t v[GR_N];
    const uint64_t obj = gr_at(gr_rd(GR_SETTINGS_ROOT, 8), 8, 8);
    v[GR_TIER] = gr_at(obj, 0xc64, 4);
    v[GR_G134] = gr_at(obj, 0xc18 + 0x134, 4);
    v[GR_G148] = gr_at(obj, 0xc18 + 0x148, 4);
    v[GR_G14C] = gr_at(obj, 0xc18 + 0x14c, 1);
    v[GR_G155] = gr_at(obj, 0xc18 + 0x155, 1);
    v[GR_FOG_RM_SET] = gr_at(obj, 0xda8, 4);
    v[GR_FOG_LT_SET] = gr_at(obj, 0xda4, 4);
    v[GR_FOG_RM] = gr_rd(GAME_BASE + 0xbe44d68ull, 4);
    v[GR_FOG_LT] = gr_rd(GAME_BASE + 0xbe44d6cull, 4);
    v[GR_CASC_MAX] = gr_rd(GAME_BASE + 0xbe86ba0ull, 4);
    v[GR_CASC_NOW] = gr_rd(GAME_BASE + 0xbe86b94ull, 4);
    v[GR_B9C0] = gr_rd(GAME_BASE + 0xbe869c0ull, 1);
    v[GR_ATLAS_SW] = gr_rd(GAME_BASE + 0xbe869c1ull, 1);
    const uint64_t main_d = gr_at(gr_rd(GAME_BASE + 0xbe85ba8ull, 8), 8, 8);
    const uint64_t half_d = gr_at(gr_rd(GAME_BASE + 0xbe85bb0ull, 8), 8, 8);
    v[GR_MAIN_W] = gr_at(main_d, 0x38, 2);
    v[GR_MAIN_H] = gr_at(main_d, 0x3a, 2);
    v[GR_HALF_W] = gr_at(half_d, 0x38, 2);
    v[GR_HALF_H] = gr_at(half_d, 0x3a, 2);

    if (g_gr_lines != 0 && memcmp(v, g_gr_seen, sizeof(g_gr_seen)) == 0)
        return;
    memcpy(g_gr_seen, v, sizeof(g_gr_seen));

    char s[GR_N][24];
    flog(GR_LOG,
         "gfx readout (read only): shadow tier %s | atlas %sx%s, half-size %sx%s, in use %s (0 main, 1 half) | cascades "
         "%s now, max %s | 0xbe869c0 %s | G+0x134 %s +0x148 %s +0x14c %s +0x155 %s | volumetrics set %s / %s, in use %s / "
         "%s (raymarch / light)\n",
         gr_s(s[GR_TIER], v[GR_TIER], false), gr_s(s[GR_MAIN_W], v[GR_MAIN_W], false),
         gr_s(s[GR_MAIN_H], v[GR_MAIN_H], false), gr_s(s[GR_HALF_W], v[GR_HALF_W], false),
         gr_s(s[GR_HALF_H], v[GR_HALF_H], false), gr_s(s[GR_ATLAS_SW], v[GR_ATLAS_SW], false),
         gr_s(s[GR_CASC_NOW], v[GR_CASC_NOW], false), gr_s(s[GR_CASC_MAX], v[GR_CASC_MAX], false),
         gr_s(s[GR_B9C0], v[GR_B9C0], false), gr_s(s[GR_G134], v[GR_G134], true), gr_s(s[GR_G148], v[GR_G148], false),
         gr_s(s[GR_G14C], v[GR_G14C], false), gr_s(s[GR_G155], v[GR_G155], false),
         gr_s(s[GR_FOG_RM_SET], v[GR_FOG_RM_SET], false), gr_s(s[GR_FOG_LT_SET], v[GR_FOG_LT_SET], false),
         gr_s(s[GR_FOG_RM], v[GR_FOG_RM], false), gr_s(s[GR_FOG_LT], v[GR_FOG_LT], false));
    if (++g_gr_lines == GR_MAX_LINES)
        flog(GR_LOG, "gfx readout: %u lines, no more this session\n", GR_MAX_LINES);
}
