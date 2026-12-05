/* speedscan2.c - streamlined speed scanner: two snapshots of a focused heap region.
 *
 * Approach: take two 16MB snapshots of the same region (where vehicle objects likely live),
 * diff them to find floats that changed from speed-like to near-zero.
 *
 * Usage: drive steadily, send this, then STOP when notified. Results in /data/ps5-speedscan.txt
 */
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>

#define TITLE_ID "PPSA38500"
#define AUTHID_DEBUGGER UINT64_C(0x4800000000010003)
#define LOG_PATH "/data/ps5-speedscan.txt"

#define CHUNK_SIZE (16 * 1024 * 1024)  /* 16 MB per snapshot */
#define READ_BLOCK 4096

typedef struct app_info {
    uint32_t app_id; uint64_t unknown1; uint32_t app_type;
    char title_id[10]; char unknown2[0x3c];
} app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);
typedef struct notify_request { char useless1[45]; char message[3075]; } notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
static void notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void notify(const char *fmt, ...) {
    notify_request_t req; memset(&req, 0, sizeof(req));
    va_list ap; va_start(ap, fmt);
    vsnprintf(req.message, sizeof(req.message), fmt, ap); va_end(ap);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}
static int log_fd = -1;
static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void out(const char *fmt, ...) {
    char line[512]; va_list ap; va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap); va_end(ap);
    fputs(line, stdout); fflush(stdout);
    klog_printf("speedscan: %s", line);
    if (log_fd >= 0) write(log_fd, line, strlen(line));
}
static void sleep_ms(long ms) {
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&ts, NULL);
}
static void raise_rights(void) {
    static const uint8_t caps[16] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
                                     0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff};
    pid_t self = getpid();
    if (kernel_get_ucred_authid(self) != AUTHID_DEBUGGER) {
        kernel_set_ucred_authid(self, AUTHID_DEBUGGER);
        kernel_set_ucred_caps(self, caps);
    }
}
static pid_t find_game(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0) return -1;
    len += len / 4;
    uint8_t *buf = malloc(len);
    if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0) { free(buf); return -1; }
    pid_t found = 0;
    for (uint8_t *p = buf; p + sizeof(int) <= buf + len;) {
        const struct kinfo_proc *ki = (const struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0) break;
        app_info_t ai; memset(&ai, 0, sizeof(ai));
        if (sceKernelGetAppInfo(ki->ki_pid, &ai) == 0 && strstr(ki->ki_comm, "eboot"))
            for (size_t o = 0; o + 9 <= sizeof(ai); o++)
                if (memcmp((const char *)&ai + o, TITLE_ID, 9) == 0) found = ki->ki_pid;
        p += ki->ki_structsize;
    }
    free(buf); return found;
}
static int rd(pid_t pid, uintptr_t addr, void *dst, size_t n) {
    memset(dst, 0, n); return mdbg_copyout(pid, (intptr_t)addr, dst, n);
}

/* Snapshot a region into buf. Returns bytes actually read. */
static size_t snapshot(pid_t pid, uint64_t start, uint8_t *buf, size_t total) {
    size_t done = 0;
    for (size_t off = 0; off < total; off += READ_BLOCK) {
        size_t n = READ_BLOCK;
        if (off + n > total) n = total - off;
        if (rd(pid, start + off, buf + off, n) == 0)
            done += n;
        else
            memset(buf + off, 0xFF, n); /* mark unreadable with NaN pattern */
    }
    return done;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    raise_rights();
    unlink(LOG_PATH);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);

    out("speedscan2: two-snapshot vehicle speed scanner\n");

    pid_t pid = find_game();
    if (pid <= 0) { out("game not running\n"); notify("Speed scan: game not running!"); return 1; }
    uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    out("game pid %d, eboot base %#lx\n", (int)pid, (unsigned long)base);

    /* Probe to find which heap ranges are mapped */
    uint64_t probe_ranges[][2] = {
        {0x200000000ull, 0x220000000ull},
        {0x400000000ull, 0x500000000ull},
        {0x800000000ull, 0x900000000ull},
        {0x1000000000ull,0x1100000000ull},
    };
    int nr = sizeof(probe_ranges)/sizeof(probe_ranges[0]);

    /* Find mapped 16MB-aligned chunks */
    #define MAX_CHUNKS 256
    uint64_t chunks[MAX_CHUNKS];
    int nchunks = 0;

    for (int r = 0; r < nr; r++) {
        for (uint64_t a = probe_ranges[r][0]; a < probe_ranges[r][1] && nchunks < MAX_CHUNKS; a += CHUNK_SIZE) {
            uint8_t probe[16];
            if (rd(pid, a, probe, sizeof(probe)) == 0) {
                chunks[nchunks++] = a;
            }
        }
    }
    out("found %d mapped 16MB chunks to scan\n", nchunks);
    if (nchunks == 0) { out("no heap found\n"); return 1; }

    /* Allocate two snapshot buffers */
    uint8_t *snap1 = malloc(CHUNK_SIZE);
    uint8_t *snap2 = malloc(CHUNK_SIZE);
    if (!snap1 || !snap2) { out("malloc failed\n"); return 1; }

    notify("Speed scan: DRIVE at a steady speed! Scanning in 3s...");
    out("waiting 3s - keep driving...\n");
    sleep_ms(3000);

    int total_hits = 0;

    for (int c = 0; c < nchunks; c++) {
        uint64_t addr = chunks[c];

        /* Phase 1: snapshot while driving */
        size_t r1 = snapshot(pid, addr, snap1, CHUNK_SIZE);
        if (r1 == 0) continue;

        if (c == 0) {
            notify("Speed scan: STOP the vehicle NOW! Hold brake!");
            out("=== STOP THE VEHICLE NOW! Waiting 6s... ===\n");
            sleep_ms(6000);
        }

        /* Phase 2: snapshot while stopped */
        size_t r2 = snapshot(pid, addr, snap2, CHUNK_SIZE);
        if (r2 == 0) continue;

        /* Diff: find floats that were speed-like in snap1 and near-zero in snap2 */
        for (size_t off = 0; off + 4 <= CHUNK_SIZE; off += 4) {
            float v1, v2;
            memcpy(&v1, snap1 + off, 4);
            memcpy(&v2, snap2 + off, 4);
            /* v1 was speed-like (5-80 m/s), v2 is near zero */
            if (v1 != v1 || v2 != v2) continue; /* NaN */
            float a1 = fabsf(v1), a2 = fabsf(v2);
            if (a1 >= 5.0f && a1 <= 80.0f && a2 < 0.5f) {
                out("  SCALAR HIT: %#llx  was %.3f  now %.4f\n",
                    (unsigned long long)(addr + off), v1, v2);
                total_hits++;
            }
        }

        /* Also check velocity vectors (3 consecutive floats) */
        for (size_t off = 0; off + 12 <= CHUNK_SIZE; off += 4) {
            float vx1, vy1, vz1, vx2, vy2, vz2;
            memcpy(&vx1, snap1 + off, 4); memcpy(&vy1, snap1 + off+4, 4); memcpy(&vz1, snap1 + off+8, 4);
            memcpy(&vx2, snap2 + off, 4); memcpy(&vy2, snap2 + off+4, 4); memcpy(&vz2, snap2 + off+8, 4);
            if (vx1!=vx1 || vy1!=vy1 || vz1!=vz1) continue;
            if (vx2!=vx2 || vy2!=vy2 || vz2!=vz2) continue;
            float mag1 = sqrtf(vx1*vx1 + vy1*vy1 + vz1*vz1);
            float mag2 = sqrtf(vx2*vx2 + vy2*vy2 + vz2*vz2);
            if (mag1 >= 5.0f && mag1 <= 80.0f && mag2 < 0.5f) {
                out("  VECTOR HIT: %#llx  mag was %.3f now %.4f  (%.2f,%.2f,%.2f)->(%.2f,%.2f,%.2f)\n",
                    (unsigned long long)(addr + off), mag1, mag2,
                    vx1, vy1, vz1, vx2, vy2, vz2);
                total_hits++;
            }
        }

        if (c % 10 == 0)
            out("  chunk %d/%d done\n", c+1, nchunks);
    }

    out("\ndone: %d hits across %d chunks\n", total_hits, nchunks);
    notify("Speed scan: %d hits! Check /data/ps5-speedscan.txt", total_hits);

    free(snap1); free(snap2);
    if (log_fd >= 0) close(log_fd);
    return 0;
}
