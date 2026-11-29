/* fpdump -- READ-ONLY: dump the code regions the one payload fingerprints (native/one/fingerprint.h) from the
 * running game, with an FNV-1a 64 hash per region and the combined hash computed exactly like checks.inc, so a
 * console the game check refuses ("A DIFFERENT BUILD") can be compared region by region with fingerprint.h.
 * If only a region nothing hooks differs (e.g. a backport's PSSR check), add its bytes to eboot_fingerprint.py's
 * VARIANTS.
 *
 * Build: prospero-clang -Wall -Wextra -O2 -o fpdump.elf fpdump.c   (any ps5-payload-sdk with kernel offsets for the
 * console's firmware). Send it, then start the game (or send it while the game runs). It waits up to 10 minutes,
 * reads the regions, writes /data/mvfg-fpdump.txt, shows a notification and exits. It never writes to the game.
 * The page-table walk is the one VI-Patch's payload uses (github.com/ZiZc3/VI-Patch, src/vipatch.c).
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <ps5/kernel.h>

#include "../../one/fingerprint.h"

#define TITLE "PPSA38500"
#define OUT_PATH "/data/mvfg-fpdump.txt"
#define NREG (sizeof FP_REGIONS / sizeof FP_REGIONS[0])
#define NHASH (sizeof FP_HASHES / sizeof FP_HASHES[0])

typedef struct { char pad[45]; char msg[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
int sceKernelGetAppInfo(pid_t pid, void *info);
static void notify(const char *fmt, ...) {
    notify_t n; va_list ap; memset(&n, 0, sizeof n);
    strcpy(n.msg, "fpdump: ");
    va_start(ap, fmt); vsnprintf(n.msg + strlen(n.msg), 2000, fmt, ap); va_end(ap);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}

/* ------------------------------------------------------------ game process (from vipatch.c, as in VI-Mini) */
static int title_of(pid_t pid, char out[16]) {
    uint8_t info[0x100]; size_t i, k;
    memset(info, 0, sizeof info);
    if (sceKernelGetAppInfo(pid, info)) return -1;
    for (i = 0; i + 9 <= sizeof info; i++) {
        for (k = 0; k < 9; k++) {
            uint8_t c = info[i + k];
            if (k < 4 ? (c < 'A' || c > 'Z') : (c < '0' || c > '9')) break;
        }
        if (k == 9) { memcpy(out, info + i, 9); out[9] = 0; return 0; }
    }
    return -1;
}
static pid_t find_gta(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0; uint8_t *buf, *p; pid_t found = -1; char tid[16];
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) || !(buf = malloc(sz))) return -1;
    if (sysctl(mib, 4, buf, &sz, NULL, 0)) { free(buf); return -1; }
    for (p = buf; p < buf + sz;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0) break;
        p += ki->ki_structsize;
        if (ki->ki_pid <= 0 || strncmp(ki->ki_comm, "eboot.bin", 9)) continue;
        if (!title_of(ki->ki_pid, tid) && !strcmp(tid, TITLE)) { found = ki->ki_pid; break; }
    }
    free(buf);
    return found;
}
static uint64_t eboot_base(pid_t pid) {
    uint32_t h;
    if (kernel_dynlib_handle(pid, "eboot.bin", &h)) return 0;
    intptr_t b = kernel_dynlib_mapbase_addr(pid, h);
    return b > 0 ? (uint64_t)b : 0;
}
static uint64_t g_dmap, g_cr3;
static uint64_t proc_cr3(pid_t pid) {
    intptr_t proc = kernel_get_proc(pid);
    if (!proc || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return 0;
    uint64_t vms = (uint64_t)kernel_getlong(proc + KERNEL_OFFSET_PROC_P_VMSPACE);
    uint64_t d[2];
    if (!vms || kernel_copyout((intptr_t)(vms + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32), d, sizeof d)) return 0;
    g_dmap = d[0] - d[1];
    return d[1];
}
static uint64_t v2p(uint64_t va, uint64_t *lim) {
    uint64_t e = g_cr3 & 0x000ffffffffff000ull;
    for (int sh = 39; sh >= 12; sh -= 9) {
        e = (uint64_t)kernel_getlong((intptr_t)(g_dmap + e + ((va >> sh) & 0x1ff) * 8));
        if (!(e & 1)) return (uint64_t)-1;
        if ((e & 0x80) || sh == 12) {
            e &= (1ull << 52) - (1ull << sh);
            e |= va & ((1ull << sh) - 1);
            if (lim) *lim = (e | ((1ull << sh) - 1)) + 1;
            return e;
        }
        e &= 0x000ffffffffff000ull;
    }
    return (uint64_t)-1;
}
static int phys_read(uint64_t va, void *buf, size_t len) {      /* read only: no write path in this payload */
    uint8_t *p = buf;
    while (len) {
        uint64_t lim = 0, pa = v2p(va, &lim);
        if (pa == (uint64_t)-1) return -1;
        size_t c = (size_t)(lim - pa); if (c > len) c = len;
        if (kernel_copyout((intptr_t)(g_dmap + pa), p, c)) return -1;
        va += c; p += c; len -= c;
    }
    return 0;
}

int main(void) {
    notify("waiting for GTA VI (up to 10 minutes). Read-only");
    pid_t pid = -1;
    for (int i = 0; i < 600 && pid < 0; i++) { pid = find_gta(); if (pid < 0) sleep(1); }
    if (pid < 0) { notify("GTA VI was not started in 10 minutes"); return 1; }
    uint64_t base = 0;
    for (int i = 0; i < 400 && !(base = eboot_base(pid)); i++) usleep(50000);
    for (int i = 0; i < 400 && !(g_cr3 = proc_cr3(pid)); i++) usleep(50000);
    if (!base || !g_cr3) { notify("could not reach the game"); return 2; }
    sleep(5);                                     /* let the code pages come in */

    FILE *f = fopen(OUT_PATH, "w");
    if (!f) { notify("could not write " OUT_PATH); return 3; }
    fprintf(f, "fpdump: PPSA38500 pid %d, eboot base 0x%llx, firmware %08x\n", pid, (unsigned long long)base,
            kernel_get_fw_version());
    static uint8_t buf[0x1000];
    uint64_t all = 0xcbf29ce484222325ull;
    int bad = 0;
    for (size_t r = 0; r < NREG; r++) {
        uint64_t h = 0xcbf29ce484222325ull;
        if (FP_REGIONS[r].len > sizeof buf || phys_read(base + FP_REGIONS[r].va, buf, FP_REGIONS[r].len)) {
            fprintf(f, "\nregion %zu: READ FAILED\n", r); bad++; continue;
        }
        for (uint32_t i = 0; i < FP_REGIONS[r].len; i++) {
            h = (h ^ buf[i]) * 0x100000001b3ull;
            all = (all ^ buf[i]) * 0x100000001b3ull;
        }
        fprintf(f, "\nregion %zu: va 0x%x len 0x%x fnv %016llx\n", r, FP_REGIONS[r].va, FP_REGIONS[r].len,
                (unsigned long long)h);
        for (uint32_t i = 0; i < FP_REGIONS[r].len; i++)
            fprintf(f, "%02x%s", buf[i], (i % 32 == 31 || i + 1 == FP_REGIONS[r].len) ? "\n" : "");
    }
    int first = -1, cave_ok = 1;
    for (uint32_t off = 0; off < FP_CAVE_LEN && cave_ok; off += sizeof buf) {
        if (phys_read(base + FP_CAVE_VA + off, buf, sizeof buf)) { cave_ok = 0; break; }
        if (first < 0) first = buf[0];
        for (size_t i = 0; i < sizeof buf && cave_ok; i++) cave_ok = buf[i] == (uint8_t)first;
    }
    const char *match = "none (a different build or an unknown backport)";
    for (size_t i = 0; i < NHASH; i++) if (all == FP_HASHES[i].hash) match = FP_HASHES[i].name;
    fprintf(f, "\ncombined fnv %016llx, known fingerprint: %s; cave %s (byte %02x)\n", (unsigned long long)all, match,
            cave_ok ? "empty" : "NOT EMPTY", first & 0xff);
    fclose(f);
    notify("done%s: " OUT_PATH, bad ? " (some reads failed)" : "");
    return 0;
}
