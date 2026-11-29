/* checks.inc (included by gta6fg.c) - the safety checks a build for other consoles needs (HANDOFF item 57).
 *  one_verify_game: called by m2inj (M2INJ_VERIFY) the moment the game is linked, BEFORE it writes anything: the
 *    game's code must hash to the build these addresses were made for (fingerprint.h from
 *    native/tools/eboot_fingerprint.py) and the code cave must still be empty. Read-only (mdbg), except for one
 *    known difference it repairs: a copy whose PSSR check is not stubbed gets the stub (see VA_PSSR_STUB).
 *  tester_dll_ok (ONE_TESTER builds, which carry no Lossless.dll): the player's own Lossless.dll must be in
 *    /data/gta6-lsfg and be the version this was built and tested with. */
#include "fingerprint.h"

/* The import behind the PLT stub at VA_PSSR_STUB ("the PSSR availability check"; libkernel, 56 callers). The game
 * asks it once and keeps the answer (VA_PRO_FLAG); the upscaler choice and the render presets read that byte. The
 * build these addresses were made for has the stub replaced by "xor eax,eax; ret" (its backport), so the game runs
 * the fallback upscaler - the one whose apply the world wait and the module's motion-vector hook sit on - and its
 * start-up allocations leave ~1.1 GiB of direct memory after its 6.2 GiB block. A copy with the import live (measured
 * on a PS5 Pro, 01.002.002, no backport stub) runs PSSR, never calls the fallback's apply, and holds ~1080 MiB more at
 * its registration: with our four display buffers in, 24 MiB stay free after the big block and the game dies in its
 * start-up. For such a copy the check accepts the live import as the one known difference and writes the same three
 * bytes - early enough that the game has not asked yet (one_early). */
#define VA_PSSR_STUB 0x8f67550u
#define VA_PRO_FLAG 0xe0e7650u  /* the kept answer (eboot 0x62e5f34..0x62e5f42: call, test, setne) */
#define VA_PRO_GUARD 0xe0e7658u /* its guard: first byte 1 = initialised */
static const uint8_t PSSR_OFF[16] = {0x31, 0xc0, 0xc3, 0x33, 0x48, 0x01, 0x68, 0x06,
                                     0x01, 0x00, 0x00, 0xe9, 0x80, 0xef, 0xff, 0xff};
static const uint8_t PSSR_LIVE[3] = {0xff, 0x25, 0x0a}; /* jmp [rip + 0x0148330a]: the bytes after it are the same */
static int g_pssr_stubbed_here = 0; /* 1 = this run wrote the stub */

/* a few code bytes, written with the game stopped (as set_ptr) */
static int wr_stopped(pid_t pid, uintptr_t at, const void *src, size_t n) {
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

int one_verify_game(int pid, uintptr_t base);
int one_verify_game(int pid, uintptr_t base) {
    static uint8_t buf[0x1000];
    uint64_t h = 0xcbf29ce484222325ull;
    int pssr_live = 0;
    for (size_t r = 0; r < sizeof(FP_REGIONS) / sizeof(FP_REGIONS[0]); r++)
        for (uint32_t off = 0; off < FP_REGIONS[r].len; off += (uint32_t)sizeof(buf)) {
            const uint32_t left = FP_REGIONS[r].len - off;
            const uint32_t n = left < sizeof(buf) ? left : (uint32_t)sizeof(buf);
            if (rd((pid_t)pid, base + FP_REGIONS[r].va + off, buf, n) != 0) {
                out("game check: could not read the game's code at %#x\n", FP_REGIONS[r].va + off);
                return 0;
            }
            if (FP_REGIONS[r].va == VA_PSSR_STUB && off == 0 && n >= sizeof(PSSR_OFF) &&
                memcmp(buf, PSSR_LIVE, sizeof(PSSR_LIVE)) == 0 &&
                memcmp(buf + sizeof(PSSR_LIVE), PSSR_OFF + sizeof(PSSR_LIVE), sizeof(PSSR_OFF) - sizeof(PSSR_LIVE)) == 0) {
                pssr_live = 1; /* hash it as the stubbed form: everything else must still match */
                memcpy(buf, PSSR_OFF, sizeof(PSSR_LIVE));
            }
            for (uint32_t i = 0; i < n; i++)
                h = (h ^ buf[i]) * 0x100000001b3ull;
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
    int ok = h == FP_HASH && cave_ok;
    out("game check: code fingerprint %016lx (expected %016lx)%s, code cave %s -> %s\n", (unsigned long)h,
        (unsigned long)FP_HASH, pssr_live ? " with the PSSR check counted as stubbed" : "",
        cave_ok ? "empty" : "NOT EMPTY", ok ? "the build this was made for" : "A DIFFERENT BUILD: not touching it");
    if (ok && pssr_live) {
        /* the one write before the launch hook's own: three bytes, checked above to be the live import */
        if (wr_stopped((pid_t)pid, base + VA_PSSR_STUB, PSSR_OFF, sizeof(PSSR_LIVE)) != 0) {
            out("game check: this copy has the PSSR check live and it could not be stubbed: not touching it\n");
            return 0;
        }
        g_pssr_stubbed_here = 1;
        out("game check: this copy has the PSSR check live (its backport does not stub it); stubbed it now (3 bytes at "
            "%#x), so the game takes the fallback upscaler this build hooks\n", VA_PSSR_STUB);
    }
    if (ok) {
        /* The game asks that import once and keeps the answer: a function-local static, value byte at VA_PRO_FLAG
         * (set to "returned non-zero"), its guard at VA_PRO_GUARD; 65 places read the byte, among them the upscaler
         * choice and the render presets (the community "PS5 preset on PS5 Pro" patches redirect those reads to a zero
         * byte). If it was asked before this hook the stub comes too late, so the kept answer is cleared as well. */
        uint8_t guard = 0xff, flag = 0xff;
        (void)rd((pid_t)pid, base + VA_PRO_GUARD, &guard, 1);
        (void)rd((pid_t)pid, base + VA_PRO_FLAG, &flag, 1);
        out("game check: the kept answer of that check: guard %u (%s), value %u\n", guard,
            guard ? "already asked before this hook" : "not asked yet", flag);
        if (flag == 1) {
            const uint8_t zero = 0;
            const int w = wr_stopped((pid_t)pid, base + VA_PRO_FLAG, &zero, 1);
            out("game check: cleared the kept answer (write %s): whatever the game set up from it before now stays as "
                "it was\n", w == 0 ? "ok" : "FAILED");
        }
    }
    return ok;
}

/* Called by m2inj on every poll (M2INJ_EARLY), from the first moment the game process exists: the game asks the
 * console-mode import during its own start-up code, right after its imports are linked, and sizes its early memory
 * from the answer (at the launch hook, which waits for the linked GOT, the answer was already kept as 1: clearing
 * it then switched the upscaler but freed only ~125 MiB of the ~1080). The stub needs only the mapped code, so it goes in
 * here, while the system is still loading the game's libraries. Once per process. */
void one_early(int pid);
void one_early(int pid) {
    static int done_pid = 0;
    if (pid == done_pid)
        return;
    const uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr((pid_t)pid, 0);
    uint8_t b[sizeof(PSSR_OFF)];
    if (!base || rd((pid_t)pid, base + VA_PSSR_STUB, b, sizeof(b)) != 0 || (b[0] == 0 && b[1] == 0 && b[2] == 0))
        return; /* not mapped yet: next poll */
    done_pid = pid;
    out("game check (early, before the game's start-up code): pid %d base %#lx\n", pid, (unsigned long)base);
    (void)one_verify_game(pid, base);
}

#if ONE_TESTER
#define DLL_PATH "/data/gta6-lsfg/Lossless.dll"
#define DLL_SIZE 7521280ull
#define DLL_FNV 0xf472bfac9b8e3813ull /* Lossless Scaling 3.2.2.0's Lossless.dll */
static int tester_dll_ok(void) {
    const int fd = open(DLL_PATH, O_RDONLY);
    if (fd < 0) {
        out("No Lossless.dll in /data/gta6-lsfg. Copy your own (Lossless Scaling 3.2.2.0, from its Steam folder) there "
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
