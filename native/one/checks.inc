/* checks.inc (included by ps5fg.c) - build verification, early 13.60 PSSR-off + Base PS5 arena-shrink + optional
 * FPS/close-fix patches (while stopped, before game init), and tester Lossless.dll / MVFG-only gating. */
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

int one_verify_game(int pid, uintptr_t base);
int one_verify_game(int pid, uintptr_t base) {
    static uint8_t buf[0x1000];
    const size_t NREG = sizeof(FP_REGIONS) / sizeof(FP_REGIONS[0]);
    uint64_t h = 0xcbf29ce484222325ull;
    int mismatch = 0;
    int pssr_live = 0;
#ifdef ONE_DIAG
    uint32_t cum = 0; /* offset into FP_BYTES */
#endif
    for (size_t r = 0; r < NREG; r++) {
        const uint32_t n = FP_REGIONS[r].len; /* every region fits in one buf (<= 0xe00) */
        if (n > sizeof(buf) || rd((pid_t)pid, base + FP_REGIONS[r].va, buf, n) != 0) {
            out("game check: could not read the game's code at %#x\n", FP_REGIONS[r].va);
            return 0;
        }
        /* Accept unstubbed backports (e.g. 13.60 / 11.60) where VA_PSSR_STUB still holds PSSR_LIVE. */
        if (FP_REGIONS[r].va == VA_PSSR_STUB && n == 16 && memcmp(buf, PSSR_LIVE, 16) == 0) {
            pssr_live = 1;
            memcpy(buf, PSSR_OFF, sizeof(PSSR_OFF));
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
    if (pssr_live)
        out("game check: PSSR stub at %#x is live (will patch to ret 0 early)\n", VA_PSSR_STUB);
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

static void apply_pssr_off_stopped(pid_t pid, uintptr_t base) {
    uint8_t cur[16];
    if (rd(pid, base + VA_PSSR_STUB, cur, sizeof(cur)) != 0) {
        out("early: could not read PSSR stub at %#x\n", VA_PSSR_STUB);
        return;
    }
    if (memcmp(cur, PSSR_OFF, sizeof(PSSR_OFF)) == 0 && memcmp(cur + 3, PSSR_LIVE + 3, 13) == 0) {
        out("early: PSSR stub at %#x already patched (31 c0 c3)\n", VA_PSSR_STUB);
    } else if (memcmp(cur, PSSR_LIVE, sizeof(PSSR_LIVE)) == 0) {
        if (wr(pid, base + VA_PSSR_STUB, PSSR_OFF, sizeof(PSSR_OFF)) == 0)
            out("early: patched PSSR stub at %#x -> xor eax, eax; ret (31 c0 c3)\n", VA_PSSR_STUB);
        else
            out("early: WARNING failed to write PSSR stub at %#x\n", VA_PSSR_STUB);
    } else {
        out("early: PSSR stub at %#x has unexpected bytes (%02x %02x %02x): untouched\n",
            VA_PSSR_STUB, cur[0], cur[1], cur[2]);
    }
    uint64_t pro_flag = 0, pro_guard = 0;
    if (rd(pid, base + VA_PRO_FLAG, &pro_flag, 8) == 0 && rd(pid, base + VA_PRO_GUARD, &pro_guard, 8) == 0)
        out("early: VA_PRO_FLAG=%#lx VA_PRO_GUARD=%#lx\n", (unsigned long)pro_flag, (unsigned long)pro_guard);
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
    int need = 0;
    for (int i = 0; i < 6; i++) {
        if (rd(pid, base + sites[i].rva, cur[i], sites[i].len) != 0) {
            out("early: fps_patch read failed at %#x -> aborted\n", sites[i].rva);
            return;
        }
        if (memcmp(cur[i], sites[i].orig, sites[i].len) == 0) {
            need++;
        } else if (memcmp(cur[i], sites[i].patch, sites[i].len) != 0) {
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
    out("early: fps_patch (%s, flip_rate=%u): %d written, %d total sites ready\n",
        mode == CFG_FPS_40 ? "40fps" : (mode == CFG_FPS_60 ? "60fps" : "120fps"),
        (unsigned)flip_rate, written, need ? written : 6);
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
    uint8_t probe = 0;
    if (rd((pid_t)pid, base + FP_REGIONS[0].va, &probe, 1) != 0)
        return; /* text segment not yet mapped cleanly; retry on next poll */

    const int stopped = (kill((pid_t)pid, SIGSTOP) == 0);
    if (stopped)
        for (int i = 0; i < 50 && proc_stopped((pid_t)pid) != 1; i++)
            sleep_ms(2);

    if (one_verify_game(pid, base)) {
        if (g_cfg.pssr_off != 0)
            apply_pssr_off_stopped((pid_t)pid, base);
        apply_arena_shrink_stopped((pid_t)pid, base, g_cfg.eff_shrink_mb);
        if (g_cfg.fps_patch != CFG_FPS_NONE)
            apply_fps_patch_stopped((pid_t)pid, base, g_cfg.fps_patch);
        if (g_cfg.close_fix)
            apply_close_fix_stopped((pid_t)pid, base);
    }
    early_pid = (pid_t)pid;

    if (stopped)
        for (int i = 0; i < 10; i++) {
            kill((pid_t)pid, SIGCONT);
            sleep_ms(3);
            if (proc_stopped((pid_t)pid) == 0)
                break;
        }
}

#if ONE_TESTER
static int tester_dll_ok(void) {
    if (g_cfg.use_mvfg_only) {
        if (g_cfg.dll_present && !g_cfg.dll_valid)
            out("Lossless.dll (%lu bytes, id %016lx) is NOT 3.2.2.0 -> ignored; running standalone MVFG-only (no DLL needed)\n",
                (unsigned long)g_cfg.dll_size, (unsigned long)g_cfg.dll_fnv);
        else
            out("Engine: standalone MVFG-only active (no Lossless.dll required, ~500 MiB RAM saved)\n");
        return 1;
    }
    if (!g_cfg.dll_present) {
        out("No Lossless.dll in /data/ps5-lsfg while hybrid/LSFG mode is requested. Use engine=mvfg_only/auto in "
            "%s or copy Lossless Scaling 3.2.2.0 DLL there. Nothing done.\n", CFG_PATH);
        return 0;
    }
    if (!g_cfg.dll_valid) {
        out("This Lossless.dll (%lu bytes, id %016lx) is not Lossless Scaling 3.2.2.0 (%lu bytes, id %016lx). "
            "Use engine=auto/mvfg_only in %s or replace the DLL. Nothing done.\n",
            (unsigned long)g_cfg.dll_size, (unsigned long)g_cfg.dll_fnv,
            (unsigned long)CFG_DLL_SIZE, (unsigned long)CFG_DLL_FNV, CFG_PATH);
        return 0;
    }
    out("Lossless.dll: Lossless Scaling 3.2.2.0, OK\n");
    return 1;
}
#endif
