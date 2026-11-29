/* allocprobe -- READ-ONLY: where does GTA VI's second direct-memory allocator import point on this console?
 *
 * m2inj (native/m2r) hooks the game's import slot at eboot+0xa3eb400 (the allocator the game's 6.2 GiB startup
 * allocation goes through) and forwards every call to s.fn_alloc2: the slot's live value, or - while the slot is still
 * lazy at hook time - 0x800299610, the address that implementation had on the developer's 13.00 console. On another
 * firmware that address can be different code. This probe never writes to the game: send it, then start the game
 * WITHOUT the frame-generation payload. It samples the slot every 250 ms for up to 3 minutes after the game starts,
 * logs every change (lazy -> resolved), then names the resolved address by looking up candidate allocator symbols in
 * the system libraries, and reads 16 bytes at 0x800299610. Output: /data/mvfg-allocprobe.txt.
 * Build: prospero-clang -Wall -Wextra -O2 -o allocprobe.elf allocprobe.c
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <ps5/kernel.h>

#define TITLE "PPSA38500"
#define OUT_PATH "/data/mvfg-allocprobe.txt"
#define GOT2_RVA 0xa3eb400u          /* m2inj.c: s.got2 = base + 0xa3eb400 */
#define LAZY_RVA 0x8f68c96u          /* m2inj.c: the slot's lazy value (its PLT push sequence) */
#define ALLOC2_1300 UINT64_C(0x800299610) /* m2inj.c: the 13.00 fallback */

typedef struct { char pad[45]; char msg[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
int sceKernelGetAppInfo(pid_t pid, void *info);
static void notify(const char *fmt, ...) {
    notify_t n; va_list ap; memset(&n, 0, sizeof n);
    strcpy(n.msg, "allocprobe: ");
    va_start(ap, fmt); vsnprintf(n.msg + strlen(n.msg), 2000, fmt, ap); va_end(ap);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}

/* ------------------------------------------------------------ game process (as fpdump.c) */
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

static void hex16(FILE *f, uint64_t va) {
    uint8_t b[16];
    if (phys_read(va, b, sizeof b)) { fprintf(f, "  %#llx: not mapped in the game\n", (unsigned long long)va); return; }
    fprintf(f, "  %#llx:", (unsigned long long)va);
    for (int i = 0; i < 16; i++) fprintf(f, " %02x", b[i]);
    fprintf(f, "\n");
}

int main(void) {
    notify("waiting for GTA VI (up to 10 minutes). Start it WITHOUT gta6-fg. Read-only");
    pid_t pid = -1;
    for (int i = 0; i < 2400 && pid < 0; i++) { pid = find_gta(); if (pid < 0) usleep(250000); }
    if (pid < 0) { notify("GTA VI was not started in 10 minutes"); return 1; }
    uint64_t base = 0;
    for (int i = 0; i < 400 && !(base = eboot_base(pid)); i++) usleep(25000);
    for (int i = 0; i < 400 && !(g_cr3 = proc_cr3(pid)); i++) usleep(25000);
    if (!base || !g_cr3) { notify("could not reach the game"); return 2; }

    FILE *f = fopen(OUT_PATH, "w");
    if (!f) { notify("could not write " OUT_PATH); return 3; }
    fprintf(f, "allocprobe: PPSA38500 pid %d, eboot base %#llx, firmware %08x\n", pid, (unsigned long long)base,
            kernel_get_fw_version());
    fprintf(f, "slot eboot+%#x = %#llx; lazy value (PLT push) = %#llx; 13.00 fallback = %#llx\n\n", GOT2_RVA,
            (unsigned long long)(base + GOT2_RVA), (unsigned long long)(base + LAZY_RVA),
            (unsigned long long)ALLOC2_1300);
    fflush(f);

    /* sample the slot: every change, with the time since the game was found */
    uint64_t last = 0, v = 0;
    struct timespec t0, t;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int changes = 0;
    for (int i = 0; i < 720; i++) {                     /* 3 minutes */
        if (find_gta() != pid) { fprintf(f, "the game closed after %d s\n", i / 4); break; }
        if (phys_read(base + GOT2_RVA, &v, 8) == 0 && v != last) {
            clock_gettime(CLOCK_MONOTONIC, &t);
            fprintf(f, "t+%5.2f s  slot = %#llx%s\n", (double)(t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9,
                    (unsigned long long)v, v == base + LAZY_RVA ? "  (lazy: not resolved yet)" : "");
            fflush(f);
            last = v;
            changes++;
        }
        usleep(250000);
    }
    fprintf(f, "\nfinal slot value %#llx (%d changes)\n\n", (unsigned long long)last, changes);

    /* name it: candidate allocator symbols in the system libraries */
    static const char *const libs[] = {"libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx"};
    static const char *const syms[] = {
        "sceKernelAllocateDirectMemory", "sceKernelAllocateMainDirectMemory",
        "sceKernelAllocateDirectMemoryForMiniApp", "sceKernelAllocateTraceDirectMemory",
        "sceKernelMapDirectMemory", "sceKernelMapDirectMemory2", "sceKernelReserveVirtualRange",
    };
    int named = 0;
    for (size_t l = 0; l < sizeof libs / sizeof libs[0]; l++) {
        uint32_t h = 0;
        if (kernel_dynlib_handle(pid, libs[l], &h)) { fprintf(f, "%s: not loaded\n", libs[l]); continue; }
        fprintf(f, "%s: handle %u, base %#llx\n", libs[l], h, (unsigned long long)kernel_dynlib_mapbase_addr(pid, h));
        for (size_t s = 0; s < sizeof syms / sizeof syms[0]; s++) {
            intptr_t a = kernel_dynlib_dlsym(pid, h, syms[s]);
            if (!a) continue;
            int hit = (uint64_t)a == last, old = (uint64_t)a == ALLOC2_1300;
            fprintf(f, "  %-42s %#llx%s%s\n", syms[s], (unsigned long long)a, hit ? "   <== the slot points here" : "",
                    old ? "   (= the 13.00 fallback)" : "");
            named |= hit;
        }
    }
    fprintf(f, "\nbytes at the resolved slot value and at the 13.00 fallback:\n");
    if (last) hex16(f, last);
    hex16(f, ALLOC2_1300);
    fprintf(f, "\nresult: slot %s; 13.00 fallback %s\n", named ? "named above" : "NOT one of the candidates",
            last == ALLOC2_1300 ? "IS the same address here" : "is a DIFFERENT address here");
    fclose(f);
    notify("done: " OUT_PATH);
    return 0;
}
