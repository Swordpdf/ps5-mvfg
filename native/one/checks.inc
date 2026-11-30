/* checks.inc (included by ps5fg.c) - build verification, early pre-init patching (PSSR-off with readback + cached
 * flag clearing, optional Base PS5 arena shrink / FPS / close-fix while stopped), and tester Lossless.dll gating. */
#include "fingerprint.h"
#ifdef ONE_DIAG
#include "fingerprint_bytes.h" /* raw game bytes, git-ignored (eboot_fingerprint.py); diagnostic build only */
#endif

#define VA_PSSR_STUB 0x8f67550u
#define VA_PRO_FLAG 0xe0e7650u
#define VA_PRO_GUARD 0xe0e7658u
#define VA_UPSCALER_ACTIVE 0xb3d2138u
#define ORIG_POOL_SIZE UINT64_C(0x185c00000)
#define CLOSE_FIX_RVA 0x65742c0u

static const uint8_t PSSR_LIVE[16] = {
    0xff, 0x25, 0x0a, 0x33, 0x48, 0x01, 0x68, 0x06,
    0x01, 0x00, 0x00, 0xe9, 0x80, 0xef, 0xff, 0xff,
};
static const uint8_t PSSR_OFF[3] = {0x31, 0xc0, 0xc3};

static const uint32_t POOL_RVAS[10] = {
    0x0c7a3e1u, 0x0c7a627u, 0x148f3b7u, 0x64a230eu, 0x67a2cf2u,
    0x8480de4u, 0x84811d7u, 0x85443a4u, 0x8b032ecu, 0x8b03968u,
};

/* Strict read-only fingerprint check: never fakes PSSR_OFF before hashing. */
int one_verify_game(int pid, uintptr_t base);
int one_verify_game(int pid, uintptr_t base) {
    static uint8_t buf[0x1000];
    const size_t NREG = sizeof(FP_REGIONS) / sizeof(FP_REGIONS[0]);
    uint64_t h = 0xcbf29ce484222325ull;
    int mismatch = 0;
#ifdef ONE_DIAG
    uint32_t cum = 0; /* offset into FP_BYTES */
#endif
    for (size_t r = 0; r < NREG; r++) {
        const uint32_t n = FP_REGIONS[r].len;
        if (n > sizeof(buf) || rd((pid_t)pid, base + FP_REGIONS[r].va, buf, n) != 0) {
            out("game check: could not read the game's code at %#x\n", FP_REGIONS[r].va);
            return 0;
        }
        uint64_t rh = 0xcbf29ce484222325ull;
        for (uint32_t i = 0; i < n; i++) {
            rh = (rh ^ buf[i]) * 0x100000001b3ull;
            h = (h ^ buf[i]) * 0x100000001b3ull;
        }
        if (rh != FP_REGION_FNV[r]) {
            mismatch++;
            out("game check: region %u at %#x (+%#x) differs\n", (unsigned)r, FP_REGIONS[r].va, n);
#ifdef ONE_DIAG
            uint32_t d = 0;
            while (d < n && buf[d] == FP_BYTES[cum + d])
                d++;
            char exp[49], act[49];
            for (int k = 0; k < 16 && d + (uint32_t)k < n; k++) {
                snprintf(exp + k * 3, 4, "%02x ", FP_BYTES[cum + d + k]);
                snprintf(act + k * 3, 4, "%02x ", buf[d + k]);
            }
            out("  first differs at +%#x: expected %s| got %s\n", d, exp, act);
#endif
        }
#ifdef ONE_DIAG
        cum += n;
#endif
    }
    int cave_ok = 1, first = -1;
    for (uint32_t off = 0; off < FP_CAVE_LEN && cave_ok; off += (uint32_t)sizeof(buf)) {
        if (rd((pid_t)pid, base + FP_CAVE_VA + off, buf, sizeof(buf)) != 0) {
            cave_ok = 0;
            break;
        }
        if (first < 0)
            first = buf[0];
        for (size_t i = 0; i < sizeof(buf) && cave_ok; i++)
            cave_ok = buf[i] == (uint8_t)first;
    }
    const int fp_ok = h == FP_HASH && mismatch == 0;
    out("game check: code fingerprint %016lx (expected %016lx), %d region(s) differ, code cave %s\n",
        (unsigned long)h, (unsigned long)FP_HASH, mismatch, cave_ok ? "empty" : "NOT EMPTY");
#ifdef ONE_DIAG
    if (!cave_ok) {
        out("game check: a module is already resident (cave not empty) -> refusing even in diagnostic mode\n");
        return 0;
    }
    if (!fp_ok)
        out("game check: DIAGNOSTIC BUILD - the code differs from the build this was made for, but continuing anyway.\n"
            "  The per-site guards still protect each write; the game may still crash on an unvalidated build.\n");
    else
        out("game check: the build this was made for\n");
    return 1;
#else
    const int ok = fp_ok && cave_ok;
    out("game check: %s\n", ok ? "the build this was made for" : "A DIFFERENT BUILD: not touching it");
    return ok;
#endif
}

/* Verify all FP_REGIONS match (allowing PSSR_LIVE at VA_PSSR_STUB only), returning:
 *  -1 = read error (caller should retry on next poll), 0 = different build, 1 = PSSR already off, 2 = PSSR live. */
static int probe_early_build(pid_t pid, uintptr_t base) {
    static uint8_t buf[0x1000];
    const size_t NREG = sizeof(FP_REGIONS) / sizeof(FP_REGIONS[0]);
    int pssr_live = 0;
    for (size_t r = 0; r < NREG; r++) {
        const uint32_t n = FP_REGIONS[r].len;
        if (n > sizeof(buf) || rd(pid, base + FP_REGIONS[r].va, buf, n) != 0)
            return -1;
        if (FP_REGIONS[r].va == VA_PSSR_STUB && n == 16 && memcmp(buf, PSSR_LIVE, 16) == 0) {
            pssr_live = 1;
            memcpy(buf, PSSR_OFF, sizeof(PSSR_OFF));
        }
        uint64_t rh = 0xcbf29ce484222325ull;
        for (uint32_t i = 0; i < n; i++)
            rh = (rh ^ buf[i]) * 0x100000001b3ull;
        if (rh != FP_REGION_FNV[r])
            return 0;
    }
    return pssr_live ? 2 : 1;
}

/* Patch live PSSR stub -> 31 c0 c3, verify readback, and clear cached VA_PRO_FLAG / VA_PRO_GUARD (as in PR #7). */
static int apply_pssr_off_stopped(pid_t pid, uintptr_t base) {
    uint8_t cur[16];
    if (rd(pid, base + VA_PSSR_STUB, cur, sizeof(cur)) != 0 || memcmp(cur, PSSR_LIVE, sizeof(PSSR_LIVE)) != 0)
        return 0;
    if (wr(pid, base + VA_PSSR_STUB, PSSR_OFF, sizeof(PSSR_OFF)) != 0) {
        out("early: ERROR failed to write PSSR stub at %#x\n", VA_PSSR_STUB);
        return 0;
    }
    uint8_t verify[3] = {0, 0, 0};
    if (rd(pid, base + VA_PSSR_STUB, verify, sizeof(verify)) != 0 || memcmp(verify, PSSR_OFF, sizeof(PSSR_OFF)) != 0) {
        out("early: ERROR PSSR stub readback mismatch at %#x\n", VA_PSSR_STUB);
        return 0;
    }
    const uint64_t zero = 0;
    if (wr(pid, base + VA_PRO_FLAG, &zero, 8) != 0 || wr(pid, base + VA_PRO_GUARD, &zero, 8) != 0) {
        out("early: ERROR failed to clear cached VA_PRO_FLAG / VA_PRO_GUARD\n");
        return 0;
    }
    out("early: patched PSSR stub at %#x -> 31 c0 c3 and cleared VA_PRO_FLAG / VA_PRO_GUARD\n", VA_PSSR_STUB);
    return 1;
}

static void apply_arena_shrink_stopped(pid_t pid, uintptr_t base, uint64_t shrink_mb) {
    if (shrink_mb == 0)
        return;
    const uint64_t shrink_bytes = shrink_mb << 20;
    if (shrink_bytes >= ORIG_POOL_SIZE - (UINT64_C(2048) << 20))
        return;
    const uint64_t new_size = ORIG_POOL_SIZE - shrink_bytes;
    uint64_t vals[10];
    int need = 0;
    for (size_t i = 0; i < 10; i++) {
        if (rd(pid, base + POOL_RVAS[i], &vals[i], 8) != 0) {
            out("early: arena_shrink read failed at RVA %#x -> aborted\n", POOL_RVAS[i]);
            return;
        }
        if (vals[i] == ORIG_POOL_SIZE) {
            need++;
        } else if (vals[i] != new_size) {
            out("early: arena_shrink mismatch at RVA %#x (got %#lx, expected %#lx) -> aborted all 10 writes\n",
                POOL_RVAS[i], (unsigned long)vals[i], (unsigned long)ORIG_POOL_SIZE);
            return;
        }
    }
    if (need == 0) {
        out("early: game arena already shrunk to %lu MiB (%#lx)\n",
            (unsigned long)(new_size >> 20), (unsigned long)new_size);
        return;
    }
    int written = 0;
    for (size_t i = 0; i < 10; i++) {
        if (vals[i] == ORIG_POOL_SIZE && wr(pid, base + POOL_RVAS[i], &new_size, 8) == 0)
            written++;
    }
    out("early: game arena shrunk %lu -> %lu MiB (-%lu MiB across %d/10 sites)\n",
        (unsigned long)(ORIG_POOL_SIZE >> 20), (unsigned long)(new_size >> 20), (unsigned long)shrink_mb, written);
}

static void apply_fps_patch_stopped(pid_t pid, uintptr_t base, int mode) {
    if (mode == CFG_FPS_NONE)
        return;
    const uint32_t flip_rate = (mode == CFG_FPS_40) ? 2u : 0u;
    struct fps_site {
        uint32_t rva;
        uint8_t len;
        uint8_t orig[13];
        uint8_t patch[13];
    };
    struct fps_site sites[6] = {
        {0x41ec831u, 8, {0xc5, 0xfa, 0x11, 0x05, 0x67, 0xec, 0x9b, 0x06}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90}},
        {0x3f73ef3u, 8, {0xc5, 0xfa, 0x11, 0x05, 0xa5, 0x75, 0xc3, 0x06}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90}},
        {0xabab4a0u, 4, {0x89, 0x88, 0x08, 0x3d}, {0x3e, 0xc3, 0xae, 0x39}},
        {0x44a3300u, 12, {0x89, 0xde, 0x45, 0x31, 0xf6, 0x83, 0xee, 0x01, 0x41, 0x0f, 0x42, 0xf6},
                         {0xbe, 0, 0, 0, 0, 0x45, 0x31, 0xf6, 0x90, 0x90, 0x90, 0x90}},
        {0x851c8a8u, 12, {0x89, 0xde, 0x45, 0x31, 0xf6, 0x83, 0xee, 0x01, 0x41, 0x0f, 0x42, 0xf6},
                         {0xbe, 0, 0, 0, 0, 0x45, 0x31, 0xf6, 0x90, 0x90, 0x90, 0x90}},
        {0x8522321u, 13, {0x44, 0x89, 0xf6, 0x45, 0x31, 0xff, 0x83, 0xee, 0x01, 0x41, 0x0f, 0x42, 0xf7},
                         {0xbe, 0, 0, 0, 0, 0x45, 0x31, 0xff, 0x90, 0x90, 0x90, 0x90, 0x90}},
    };
    for (int i = 3; i < 6; i++)
        memcpy(&sites[i].patch[1], &flip_rate, 4);

    uint8_t cur[6][13];
    for (int i = 0; i < 6; i++) {
        if (rd(pid, base + sites[i].rva, cur[i], sites[i].len) != 0) {
            out("early: fps_patch read failed at %#x -> aborted\n", sites[i].rva);
            return;
        }
        if (memcmp(cur[i], sites[i].orig, sites[i].len) != 0 &&
            memcmp(cur[i], sites[i].patch, sites[i].len) != 0) {
            out("early: fps_patch site %d (%#x) unexpected bytes -> aborted all 6 writes\n", i, sites[i].rva);
            return;
        }
    }
    int written = 0;
    for (int i = 0; i < 6; i++) {
        if (memcmp(cur[i], sites[i].orig, sites[i].len) == 0 &&
            wr(pid, base + sites[i].rva, sites[i].patch, sites[i].len) == 0)
            written++;
    }
    out("early: fps_patch (%s, flip_rate=%u): %d written\n",
        mode == CFG_FPS_40 ? "40" : "full", (unsigned)flip_rate, written);
}

static void apply_close_fix_stopped(pid_t pid, uintptr_t base) {
    static const uint8_t orig[7] = {0x48, 0x8d, 0x9d, 0x54, 0xfe, 0xff, 0xff};
    static const uint8_t patch[7] = {0x31, 0xdb, 0xe9, 0x49, 0x04, 0x00, 0x00};
    uint8_t cur[7];
    if (rd(pid, base + CLOSE_FIX_RVA, cur, sizeof(cur)) != 0)
        return;
    if (memcmp(cur, patch, sizeof(patch)) == 0) {
        out("early: close_fix at %#x already applied\n", CLOSE_FIX_RVA);
        return;
    }
    if (memcmp(cur, orig, sizeof(orig)) != 0) {
        out("early: close_fix at %#x unexpected bytes -> skipped\n", CLOSE_FIX_RVA);
        return;
    }
    if (wr(pid, base + CLOSE_FIX_RVA, patch, sizeof(patch)) == 0)
        out("early: close_fix applied at %#x\n", CLOSE_FIX_RVA);
}

void one_early(int pid);
void one_early(int pid) {
    static pid_t early_pid = 0;
    if (pid <= 0 || pid == early_pid)
        return;
    const uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    if (!base)
        return;

    const int stopped = (kill((pid_t)pid, SIGSTOP) == 0);
    if (stopped)
        for (int i = 0; i < 50 && proc_stopped((pid_t)pid) != 1; i++)
            sleep_ms(2);

    const int status = probe_early_build((pid_t)pid, base);
    if (status < 0) {
        /* Transient read error (text segment still mapping): do NOT latch early_pid, retry next poll */
    } else if (status == 0) {
        early_pid = (pid_t)pid;
    } else {
        int pssr_ok = 1;
        if (status == 2) {
            if (!g_cfg.pssr_off) {
                out("early: PSSR stub is live at %#x and pssr_off=0 -> leaving untouched (game check will refuse)\n",
                    VA_PSSR_STUB);
                pssr_ok = 0;
            } else {
                pssr_ok = apply_pssr_off_stopped((pid_t)pid, base);
            }
        }
        if (pssr_ok) {
            if (g_cfg.game_arena_shrink_mb > 0)
                apply_arena_shrink_stopped((pid_t)pid, base, (uint64_t)g_cfg.game_arena_shrink_mb);
            if (g_cfg.fps_patch != CFG_FPS_NONE)
                apply_fps_patch_stopped((pid_t)pid, base, g_cfg.fps_patch);
            if (g_cfg.close_fix)
                apply_close_fix_stopped((pid_t)pid, base);
        }
        early_pid = (pid_t)pid;
    }

    if (stopped)
        for (int i = 0; i < 10; i++) {
            kill((pid_t)pid, SIGCONT);
            sleep_ms(3);
            if (proc_stopped((pid_t)pid) == 0)
                break;
        }
}

#if ONE_TESTER
#define DLL_PATH "/data/ps5-lsfg/Lossless.dll"
#define DLL_SIZE 7521280ull
#define DLL_FNV 0xf472bfac9b8e3813ull /* Lossless Scaling 3.2.2.0's Lossless.dll */
static int tester_dll_ok(void) {
#if !ONE_60
    {
        struct stat st;
        if (g_cfg.engine == CFG_ENG_MVFG_ONLY || stat("/data/ps5-fg-mvfgonly", &st) == 0) {
            out("Engine: standalone MVFG-only requested -> skipping Lossless.dll requirement\n");
            return 1;
        }
    }
#endif
    const int fd = open(DLL_PATH, O_RDONLY);
    if (fd < 0) {
        out("No Lossless.dll in /data/ps5-lsfg. Copy your own (Lossless Scaling 3.2.2.0, from its Steam folder) there "
            "over FTP, then send this again. Nothing done.\n");
        return 0;
    }
    static uint8_t buf[1 << 16];
    uint64_t h = 0xcbf29ce484222325ull, size = 0;
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        size += (uint64_t)n;
        for (ssize_t i = 0; i < n; i++)
            h = (h ^ buf[i]) * 0x100000001b3ull;
    }
    close(fd);
    if (size != DLL_SIZE || h != DLL_FNV) {
        out("This Lossless.dll (%lu bytes, id %016lx) is not the version this build was tested with (Lossless Scaling "
            "3.2.2.0: %lu bytes, id %016lx). Nothing done.\n",
            (unsigned long)size, (unsigned long)h, (unsigned long)DLL_SIZE, (unsigned long)DLL_FNV);
        return 0;
    }
    out("Lossless.dll: Lossless Scaling 3.2.2.0, OK\n");
    return 1;
}
#endif
