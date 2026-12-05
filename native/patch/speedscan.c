/* speedscan.c - two-phase memory scanner to find the vehicle speed value at runtime.
 *
 * Phase 1: player is DRIVING - scans game memory, saves all floats in a speed-like range.
 * Phase 2: player has STOPPED - rescans those candidates, reports which ones dropped to ~0.
 *
 * Usage:
 *   1. Start the game, get in a vehicle, drive at a steady speed.
 *   2. Send this payload. It snapshots floats that look like speed values.
 *   3. Stop the vehicle completely (brake to 0).
 *   4. The payload detects the speed drop and reports candidates.
 *
 * Output: /data/ps5-speedscan.txt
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
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>

#define TITLE_ID "PPSA38500"
#define AUTHID_DEBUGGER UINT64_C(0x4800000000010003)
#define LOG_PATH "/data/ps5-speedscan.txt"
#define PHASE2_MARKER "/data/ps5-speedscan-stop"

/* Scan the eboot data/BSS section and follow pointers into the heap. */
#define DATA_START 0x8f00000u
#define DATA_END   0xe7c8000u

/* Also scan a heap region: game objects live here.
 * From logs: game allocs start around virtual 0x1000000000+. We scan a window. */
#define HEAP_START 0x1050000000ull
#define HEAP_END   0x1060000000ull
#define HEAP_STEP  0x10000000ull  /* 256MB chunks */

/* Speed range: 5-100 m/s (18-360 km/h). We also capture the velocity components. */
#define SPEED_MIN 5.0f
#define SPEED_MAX 80.0f
#define STOPPED_THRESH 0.5f

/* Max candidates to track */
#define MAX_CAND 200000

typedef struct {
    uint64_t addr;
    float val;
} candidate_t;

typedef struct app_info {
    uint32_t app_id;
    uint64_t unknown1;
    uint32_t app_type;
    char title_id[10];
    char unknown2[0x3c];
} app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);

typedef struct notify_request {
    char useless1[45];
    char message[3075];
} notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
static void notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void notify(const char *fmt, ...) {
    notify_request_t req;
    memset(&req, 0, sizeof(req));
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(req.message, sizeof(req.message), fmt, ap);
    va_end(ap);
    (void)sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

static int log_fd = -1;
static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void out(const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fputs(line, stdout);
    fflush(stdout);
    klog_printf("speedscan: %s", line);
    if (log_fd >= 0)
        (void)write(log_fd, line, strlen(line));
}
static void sleep_ms(long ms) {
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}
static void raise_rights(void) {
    static const uint8_t caps[16] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                     0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const pid_t self = getpid();
    if (kernel_get_ucred_authid(self) != AUTHID_DEBUGGER) {
        (void)kernel_set_ucred_authid(self, AUTHID_DEBUGGER);
        (void)kernel_set_ucred_caps(self, caps);
    }
}
static pid_t find_game(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0)
        return -1;
    len += len / 4;
    uint8_t *buf = malloc(len);
    if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0) {
        free(buf);
        return -1;
    }
    pid_t found = 0;
    for (uint8_t *p = buf; p + sizeof(int) <= buf + len;) {
        const struct kinfo_proc *ki = (const struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0)
            break;
        app_info_t ai;
        memset(&ai, 0, sizeof(ai));
        if (sceKernelGetAppInfo(ki->ki_pid, &ai) == 0 && strstr(ki->ki_comm, "eboot") != NULL)
            for (size_t o = 0; o + 9 <= sizeof(ai); o++)
                if (memcmp((const char *)&ai + o, TITLE_ID, 9) == 0)
                    found = ki->ki_pid;
        p += ki->ki_structsize;
    }
    free(buf);
    return found;
}
static int rd(pid_t pid, uintptr_t addr, void *dst, size_t n) {
    memset(dst, 0, n);
    return mdbg_copyout(pid, (intptr_t)addr, dst, n);
}

static int is_speed_float(float v) {
    if (v != v || v == 1.0f/0.0f || v == -1.0f/0.0f) return 0; /* NaN/Inf */
    float a = fabsf(v);
    return a >= SPEED_MIN && a <= SPEED_MAX;
}

/* Scan a memory region for floats in speed range. Returns number of candidates added. */
static int scan_region(pid_t pid, uintptr_t base, uint64_t start, uint64_t end,
                       candidate_t *cands, int *ncand, int max_cand) {
    uint8_t buf[4096];
    int found = 0;
    for (uint64_t addr = start; addr < end && *ncand < max_cand; addr += sizeof(buf)) {
        uint64_t n = sizeof(buf);
        if (addr + n > end) n = end - addr;
        if (rd(pid, base + addr, buf, (size_t)n) != 0)
            continue;
        for (uint64_t off = 0; off + 4 <= n && *ncand < max_cand; off += 4) {
            float v;
            memcpy(&v, buf + off, 4);
            if (is_speed_float(v)) {
                cands[*ncand].addr = base + addr + off;
                cands[*ncand].val = v;
                (*ncand)++;
                found++;
            }
        }
    }
    return found;
}

/* Also scan for velocity vectors: 3 consecutive floats where magnitude is in speed range */
static int scan_vectors(pid_t pid, uintptr_t base, uint64_t start, uint64_t end,
                        candidate_t *cands, int *ncand, int max_cand) {
    uint8_t buf[4096];
    int found = 0;
    for (uint64_t addr = start; addr < end && *ncand < max_cand; addr += sizeof(buf)) {
        uint64_t n = sizeof(buf);
        if (addr + n > end) n = end - addr;
        if (rd(pid, base + addr, buf, (size_t)n) != 0)
            continue;
        for (uint64_t off = 0; off + 12 <= n && *ncand < max_cand; off += 4) {
            float vx, vy, vz;
            memcpy(&vx, buf + off, 4);
            memcpy(&vy, buf + off + 4, 4);
            memcpy(&vz, buf + off + 8, 4);
            if (vx != vx || vy != vy || vz != vz) continue; /* NaN check */
            float mag = sqrtf(vx*vx + vy*vy + vz*vz);
            if (mag >= SPEED_MIN && mag <= SPEED_MAX &&
                fabsf(vx) < SPEED_MAX && fabsf(vy) < SPEED_MAX && fabsf(vz) < SPEED_MAX) {
                /* Store the magnitude as the candidate, with addr of vx */
                cands[*ncand].addr = base + addr + off;
                cands[*ncand].val = -mag; /* negative = vector marker */
                (*ncand)++;
                found++;
            }
        }
    }
    return found;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    raise_rights();
    (void)unlink(LOG_PATH);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);

    out("speedscan: vehicle speed memory scanner\n");

    pid_t pid = find_game();
    if (pid <= 0) {
        out("game not running\n");
        notify("Speed scan: game not running!");
        return 1;
    }

    uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    if (!base) {
        out("cannot find eboot base\n");
        return 1;
    }
    out("game pid %d, eboot base %#lx\n", (int)pid, (unsigned long)base);

    candidate_t *cands = malloc(MAX_CAND * sizeof(candidate_t));
    if (!cands) return 1;
    int ncand = 0;

    /* === PHASE 1: Scan while driving === */
    notify("Speed scan: DRIVE NOW! Scanning in 3s...");
    out("phase 1: waiting 3s for you to be driving...\n");
    sleep_ms(3000);

    /* Skip eboot data section (too many false positives). Scan heap where vehicle objects live.
     * Probe wide address ranges in 256MB chunks to find mapped regions. */
    uint64_t ranges[][2] = {
        {0x100000000ull,  0x120000000ull},   /* low heap */
        {0x200000000ull,  0x220000000ull},   /* mid heap */
        {0x400000000ull,  0x500000000ull},   /* upper heap / game world objects */
        {0x800000000ull,  0xa00000000ull},   /* high heap */
        {0x1000000000ull, 0x1100000000ull},  /* very high - display buffers area */
    };
    int nranges = sizeof(ranges) / sizeof(ranges[0]);
    for (int r = 0; r < nranges && ncand < MAX_CAND; r++) {
        for (uint64_t h = ranges[r][0]; h < ranges[r][1] && ncand < MAX_CAND; h += HEAP_STEP) {
            uint8_t probe[16];
            if (rd(pid, h, probe, sizeof(probe)) != 0)
                continue; /* not mapped */
            uint64_t chunk_end = h + HEAP_STEP;
            if (chunk_end > ranges[r][1]) chunk_end = ranges[r][1];
            int before = ncand;
            int nh = scan_region(pid, 0, h, chunk_end, cands, &ncand, MAX_CAND);
            int nhv = scan_vectors(pid, 0, h, chunk_end, cands, &ncand, MAX_CAND);
            if (nh + nhv > 0)
                out("  heap [%#llx-%#llx]: %d scalar, %d vector\n",
                    (unsigned long long)h, (unsigned long long)chunk_end, nh, nhv);
        }
    }

    out("phase 1 total: %d candidates\n", ncand);
    if (ncand == 0) {
        out("no candidates found!\n");
        notify("Speed scan: no candidates");
        free(cands);
        return 1;
    }

    notify("Speed scan: %d candidates. STOP the vehicle now!", ncand);
    out("phase 2: STOP the vehicle! Waiting 8 seconds...\n");
    sleep_ms(8000);

    /* === PHASE 2: Rescan while stopped === */
    out("phase 2: rescanning %d candidates...\n", ncand);
    int survived = 0;
    for (int i = 0; i < ncand; i++) {
        if (cands[i].val < 0) {
            /* Vector candidate: re-read 12 bytes and check magnitude */
            float vec[3];
            if (rd(pid, cands[i].addr, vec, 12) != 0) continue;
            float mag = sqrtf(vec[0]*vec[0] + vec[1]*vec[1] + vec[2]*vec[2]);
            if (mag < STOPPED_THRESH) {
                out("  VECTOR HIT: addr %#llx  was %.2f m/s  now %.4f m/s  (%.2f, %.2f, %.2f)\n",
                    (unsigned long long)cands[i].addr, -cands[i].val, mag,
                    vec[0], vec[1], vec[2]);
                survived++;
            }
        } else {
            /* Scalar candidate: re-read 4 bytes */
            float now;
            if (rd(pid, cands[i].addr, &now, 4) != 0) continue;
            if (now == now && fabsf(now) < STOPPED_THRESH) {
                out("  SCALAR HIT: addr %#llx  was %.2f  now %.4f\n",
                    (unsigned long long)cands[i].addr, cands[i].val, now);
                survived++;
            }
        }
    }

    out("\nphase 2 done: %d candidates survived (were speed-like while driving, near-zero when stopped)\n", survived);
    notify("Speed scan done: %d hits! See %s", survived, LOG_PATH);

    free(cands);
    if (log_fd >= 0) close(log_fd);
    return 0;
}
