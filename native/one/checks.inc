/* checks.inc (included by ps5fg.c) - the safety checks a build for other consoles needs (HANDOFF item 57).
 *  one_verify_game: called by m2inj (M2INJ_VERIFY) the moment the game is linked, BEFORE it writes anything: the
 *    game's code must hash to the build these addresses were made for (fingerprint.h from
 *    native/tools/eboot_fingerprint.py) and the code cave must still be empty. Read-only (mdbg). It reports which
 *    of the regions differs, so a mismatch says where. ONE_DIAG (build.sh DIAG=1, item 58) downgrades a fingerprint
 *    mismatch to a WARNING and also prints the differing bytes - to learn what a tester's build differs in. It does
 *    NOT loosen the per-write guards (m2inj's stub/GOT checks, m3b3c's SetFlip check, the world-wait apply-original
 *    and cave-empty checks, mvview's apply-original check); those stay hard, so nothing is written to a wrong site.
 *    The code cave must still be empty even under ONE_DIAG (a non-empty cave = a module already resident).
 *    One known difference is repaired, on 13.60 only: a copy whose PSSR check is live (its backport does not stub
 *    it) is hashed as stubbed, then gets the 3-byte stub, which must read back before the check passes (VA_PSSR_STUB).
 *  tester_dll_ok (ONE_TESTER builds, which carry no Lossless.dll): the player's own Lossless.dll must be in
 *    /data/ps5-lsfg and be the version this was built and tested with. */
#include <sys/stat.h>
#include "fingerprint.h"
#if ONE_DIAG
#include "fingerprint_bytes.h" /* raw game bytes, git-ignored (eboot_fingerprint.py); diagnostic build only */
#endif

/* The import behind the PLT stub at VA_PSSR_STUB ("the PSSR availability check"; libkernel, 56 callers). The game
 * asks it once and keeps the answer (VA_PRO_FLAG); the upscaler choice and the render presets read that byte. The
 * build these addresses were made for has the stub replaced by "xor eax,eax; ret" (its backport), so the game runs
 * the fallback upscaler - the one whose apply the world wait and the module's motion-vector hook sit on. A PS5 Pro on
 * 13.60 with a backport that leaves the import live runs PSSR, never calls the fallback's apply, and holds ~1080 MiB
 * more at its registration: with our four display buffers in, 24 MiB stay free after the big block and the game dies
 * in its start-up (the crash PR #7 fixed by stubbing it). On 13.60 only (PSSR_LIVE_FW), such a copy is accepted
 * as the one known difference and gets the same three bytes - early, before the game has asked (one_early) - and
 * the check passes only once they read back. Every other firmware keeps the strict check: a live import there is a
 * differing region, as before. */
#define VA_PSSR_STUB 0x8f67550u
#define VA_PRO_FLAG 0xe0e7650u  /* the kept answer (eboot 0x62e5f34..0x62e5f42: call, test, setne) */
#define VA_PRO_GUARD 0xe0e7658u /* its guard: first byte 1 = initialised */
#define PSSR_LIVE_FW 0x13600000u
static const uint8_t PSSR_OFF[16] = {0x31, 0xc0, 0xc3, 0x33, 0x48, 0x01, 0x68, 0x06,
                                     0x01, 0x00, 0x00, 0xe9, 0x80, 0xef, 0xff, 0xff};
static const uint8_t PSSR_LIVE[3] = {0xff, 0x25, 0x0a}; /* jmp [rip + 0x0148330a]: the bytes after it are the same */
static int g_pssr_stubbed_here = 0; /* 1 = this run wrote the stub */

static int pssr_live_fw(void) {
    return (kernel_get_fw_version() & 0xffff0000u) == PSSR_LIVE_FW;
}
/* /data/ps5-fg-keep-pssr (v0.5, experimental: PSSR stays on, patches.inc): then the guarded stub stays out too */
static int pssr_keep_wanted(void) {
    struct stat st;
    return stat("/data/ps5-fg-keep-pssr", &st) == 0;
}

/* a few code bytes, written with the game stopped (as set_ptr) */
__attribute__((unused)) static int wr_stopped(pid_t pid, uintptr_t at, const void *src, size_t n) {
    const int stopped = (kill(pid, SIGSTOP) == 0);
    if (stopped)
        for (int i = 0; i < 50 && proc_stopped(pid) != 1; i++)
            sleep_ms(2);
    const int r = wr(pid, at, src, n);
    if (stopped)
        for (int i = 0; i < 10; i++) {
            kill(pid, SIGCONT);
            sleep_ms(3);
            if (proc_stopped(pid) == 0)
                break;
        }
    return r;
}

/* 13.60, a live PSSR import. The game asks that import once and keeps the answer (a function-local static: value
 * byte at VA_PRO_FLAG, its guard at VA_PRO_GUARD; 65 places read the byte, among them the upscaler choice and the
 * render presets, and the game sizes its early memory from it). With the game stopped, the guard is read first: if
 * the game has already asked, the stub is too late (clearing the kept answer then frees only ~125 of the ~1080 MiB:
 * #7's start-up crash), so the copy is refused and nothing is written. Otherwise the 3 bytes go in and must read
 * back 31 c0 c3. 1 = the stub is in, 0 = refuse the game, -1 = could not write or read it back (one_early retries). */
static int pssr_stub_in(pid_t pid, uintptr_t base) {
    if (pssr_keep_wanted()) {
        static int said;
        if (!said++)
            out("game check: 13.60, the PSSR check is live and /data/ps5-fg-keep-pssr is there - PSSR stays on (no stub)\n");
        return 1;
    }
    const int stopped = (kill(pid, SIGSTOP) == 0);
    if (stopped)
        for (int i = 0; i < 50 && proc_stopped(pid) != 1; i++)
            sleep_ms(2);
    uint8_t guard = 0xff, back[sizeof(PSSR_LIVE)] = {0};
    const int gr = rd(pid, base + VA_PRO_GUARD, &guard, 1);
    int w = -1, r = -1;
    if (gr == 0 && guard == 0) {
        w = wr(pid, base + VA_PSSR_STUB, PSSR_OFF, sizeof(PSSR_LIVE));
        r = rd(pid, base + VA_PSSR_STUB, back, sizeof(back));
    }
    if (stopped)
        for (int i = 0; i < 10; i++) {
            kill(pid, SIGCONT);
            sleep_ms(3);
            if (proc_stopped(pid) == 0)
                break;
        }
    if (gr != 0) {
        out("game check: 13.60, the PSSR check is live and its kept answer could not be read: not yet\n");
        return -1;
    }
    if (guard != 0) {
        out("game check: 13.60, the PSSR check is live and the game has ALREADY asked it (guard %u): the stub would come "
            "too late (start-up crash, #7). Not touching it - close the game, send the payload first, then launch\n",
            guard);
        return 0;
    }
    if (w != 0 || r != 0 || memcmp(back, PSSR_OFF, sizeof(back)) != 0) {
        out("game check: 13.60, the PSSR stub did not read back (write %d, read %d, got %02x %02x %02x): retrying\n", w,
            r, back[0], back[1], back[2]);
        return -1;
    }
    g_pssr_stubbed_here = 1;
    out("game check: 13.60, the PSSR check was live (its backport does not stub it); stubbed it before the game asked "
        "(3 bytes at %#x, read back 31 c0 c3), so the game takes the fallback upscaler this build hooks\n", VA_PSSR_STUB);
    return 1;
}

/* 1 = the build these addresses are for (and, 13.60, the PSSR stub in), 0 = refuse, -1 = not readable yet */
static int verify_core(int pid, uintptr_t base);
int one_verify_game(int pid, uintptr_t base);
int one_verify_game(int pid, uintptr_t base) {
    return verify_core(pid, base) > 0;
}

static int verify_core(int pid, uintptr_t base) {
    static uint8_t buf[0x1000];
    const size_t NREG = sizeof(FP_REGIONS) / sizeof(FP_REGIONS[0]);
    uint64_t h = 0xcbf29ce484222325ull;
    int mismatch = 0, pssr_live = 0;
#if ONE_DIAG
    uint32_t cum = 0; /* offset into FP_BYTES */
#endif
    for (size_t r = 0; r < NREG; r++) {
        const uint32_t n = FP_REGIONS[r].len; /* every region fits in one buf (<= 0xe00) */
        if (n > sizeof(buf) || rd((pid_t)pid, base + FP_REGIONS[r].va, buf, n) != 0) {
            out("game check: could not read the game's code at %#x\n", FP_REGIONS[r].va);
            return -1;
        }
        if (FP_REGIONS[r].va == VA_PSSR_STUB && n >= sizeof(PSSR_OFF) && pssr_live_fw() &&
            memcmp(buf, PSSR_LIVE, sizeof(PSSR_LIVE)) == 0 &&
            memcmp(buf + sizeof(PSSR_LIVE), PSSR_OFF + sizeof(PSSR_LIVE), sizeof(PSSR_OFF) - sizeof(PSSR_LIVE)) == 0) {
            pssr_live = 1; /* hashed as the stubbed form: everything else must still match */
            memcpy(buf, PSSR_OFF, sizeof(PSSR_LIVE));
        }
        uint64_t rh = 0xcbf29ce484222325ull;
        for (uint32_t i = 0; i < n; i++) {
            rh = (rh ^ buf[i]) * 0x100000001b3ull;
            h = (h ^ buf[i]) * 0x100000001b3ull;
        }
        if (rh != FP_REGION_FNV[r]) {
            mismatch++;
            out("game check: region %u at %#x (+%#x) differs\n", (unsigned)r, FP_REGIONS[r].va, n);
#if ONE_DIAG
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
#if ONE_DIAG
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
    out("game check: code fingerprint %016lx (expected %016lx)%s, %d region(s) differ, code cave %s\n",
        (unsigned long)h, (unsigned long)FP_HASH, pssr_live ? " with the live PSSR check counted as stubbed (13.60)" : "",
        mismatch, cave_ok ? "empty" : "NOT EMPTY");
    /* The fingerprint is a REPORT now, not a gate (2026-11-30): a backport patches bytes in place, so every address we
     * write stays valid while the fingerprints differ. What must hold is (a) the code cave is empty (no module already
     * resident) and (b) every individual write site still has its expected original bytes - m2inj's stub/GOT checks,
     * m3b3c's SetFlip check, mvview's apply-original and the world-wait stub all refuse on their own. Anything at a
     * site we do not recognise is skipped, so a foreign build gets "nothing done", not a half-patched game.
     * 13.60 with the PSSR check live: the guarded stub (pssr_stub_in) still decides - it must read back, or the copy is
     * refused, whatever the fingerprint says. */
    if (!cave_ok) {
        out("game check: a module is already resident (code cave not empty) -> refusing\n");
        return 0;
    }
#if !ONE_DIAG
    if (!fp_ok)
        out("game check: a different build or backport (the fingerprint differs). Continuing: every write is checked\n"
            "  against its own original bytes first; unrecognised sites are skipped.\n");
    else
        out("game check: the build this was made for\n");
    return pssr_live ? pssr_stub_in((pid_t)pid, base) : 1;
#else
    if (!fp_ok)
        out("game check: DIAGNOSTIC BUILD - the code differs, continuing anyway (per-site guards still apply).\n");
    else
        out("game check: the build this was made for\n");
    return pssr_live ? pssr_stub_in((pid_t)pid, base) : 1;
#endif
}

/* Called by m2inj on every poll (M2INJ_EARLY) once the game process exists. On 13.60 the game asks the PSSR import
 * during its own start-up code, right after its imports are linked, and sizes its early memory from the answer (at
 * the launch hook, which waits for the linked GOT, the answer was already kept: clearing it then switched the
 * upscaler but freed only ~125 MiB of the ~1080). The stub needs only the mapped code, so on 13.60 the check runs
 * here, while the system is still loading the game's libraries. Returns 1 when nothing more is needed for this
 * process (a final answer, or not 13.60), 0 while its code is not mapped or the stub did not read back yet (m2inj then
 * polls that pid fast and this retries). */
int one_early(int pid);
int one_early(int pid) {
    static int done_pid = 0;
    if (pid == done_pid)
        return 1;
    if (!pssr_live_fw()) {
        done_pid = pid;
        return 1;
    }
    const uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr((pid_t)pid, 0);
    uint8_t b[sizeof(PSSR_OFF)];
    if (!base || rd((pid_t)pid, base + VA_PSSR_STUB, b, sizeof(b)) != 0 || (b[0] == 0 && b[1] == 0 && b[2] == 0))
        return 0; /* not mapped yet: next poll */
    static int logged_pid = 0;
    if (logged_pid != pid) {
        logged_pid = pid;
        out("game check (early, before the game's start-up code): pid %d base %#lx\n", pid, (unsigned long)base);
    }
    if (verify_core(pid, base) < 0)
        return 0; /* not readable, or the stub did not read back: next poll */
    done_pid = pid; /* a final answer: the stub is in, or the copy is refused (the launch hook's check refuses it too) */
    return 1;
}

#if ONE_TESTER
#define DLL_PATH "/data/ps5-lsfg/Lossless.dll"
#define DLL_SIZE 7521280ull
#define DLL_FNV 0xf472bfac9b8e3813ull /* Lossless Scaling 3.2.2.0's Lossless.dll */
static int tester_dll_ok(void) {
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
