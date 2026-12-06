/* ptrchain.c - find the pointer chain from eboot globals to the vehicle velocity.
 *
 * Step 1: Find velocity via two-snapshot scan (drive then stop).
 * Step 2: Read memory around the velocity to find the object base (look for vtable pointer).
 * Step 3: Scan eboot data section for pointers into the vehicle object.
 * Step 4: Report the chain.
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
#define LOG_PATH "/data/ps5-ptrchain.txt"
#define CHUNK_SIZE (16 * 1024 * 1024)
#define READ_BLOCK 4096

#define DATA_START 0x8f00000u
#define DATA_END   0xe7c8000u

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
    klog_printf("ptrchain: %s", line);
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

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    raise_rights();
    unlink(LOG_PATH);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);

    out("ptrchain: find pointer chain to vehicle velocity\n");

    pid_t pid = find_game();
    if (pid <= 0) { out("game not running\n"); return 1; }
    uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    out("game pid %d, eboot base %#lx\n", (int)pid, (unsigned long)base);

    uint8_t *snap1 = malloc(CHUNK_SIZE);
    uint8_t *snap2 = malloc(CHUNK_SIZE);
    if (!snap1 || !snap2) { out("malloc failed\n"); return 1; }

    /* Find velocity via two-snapshot scan */
    notify("Ptr chain: DRIVE FAST! Scanning in 5s...");
    sleep_ms(5000);

    uint64_t vel_addr = 0;
    uint64_t ranges[][2] = {
        {0x200000000ull, 0x220000000ull},
        {0x400000000ull, 0x500000000ull},
    };
    int nr = sizeof(ranges)/sizeof(ranges[0]);
    int asked_stop = 0;

    for (int r = 0; r < nr && !vel_addr; r++) {
        for (uint64_t addr = ranges[r][0]; addr < ranges[r][1] && !vel_addr; addr += CHUNK_SIZE) {
            uint8_t probe[16];
            if (rd(pid, addr, probe, sizeof(probe)) != 0) continue;

            /* Phase 1 snapshot */
            for (size_t off = 0; off < CHUNK_SIZE; off += READ_BLOCK) {
                if (rd(pid, addr + off, snap1 + off, READ_BLOCK) != 0)
                    memset(snap1 + off, 0xFF, READ_BLOCK);
            }

            if (!asked_stop) {
                notify("Ptr chain: BRAKE! Stop for 8s!");
                out("BRAKE NOW! Waiting 8s...\n");
                sleep_ms(8000);
                asked_stop = 1;
            }

            /* Phase 2 snapshot */
            for (size_t off = 0; off < CHUNK_SIZE; off += READ_BLOCK) {
                if (rd(pid, addr + off, snap2 + off, READ_BLOCK) != 0)
                    memset(snap2 + off, 0xFF, READ_BLOCK);
            }

            /* Diff for velocity vectors */
            for (size_t off = 0; off + 12 <= CHUNK_SIZE; off += 4) {
                float vx1, vy1, vz1, vx2, vy2, vz2;
                memcpy(&vx1, snap1+off, 4); memcpy(&vy1, snap1+off+4, 4); memcpy(&vz1, snap1+off+8, 4);
                memcpy(&vx2, snap2+off, 4); memcpy(&vy2, snap2+off+4, 4); memcpy(&vz2, snap2+off+8, 4);
                if (vx1!=vx1 || vy1!=vy1 || vz1!=vz1) continue;
                if (vx2!=vx2 || vy2!=vy2 || vz2!=vz2) continue;
                float mag1 = sqrtf(vx1*vx1 + vy1*vy1 + vz1*vz1);
                float mag2 = sqrtf(vx2*vx2 + vy2*vy2 + vz2*vz2);
                if (mag1 >= 5.0f && mag1 <= 100.0f && mag2 < 0.5f) {
                    vel_addr = addr + off;
                    out("velocity at %#llx  mag %.2f -> %.4f\n",
                        (unsigned long long)vel_addr, mag1, mag2);
                    break;
                }
            }
        }
    }
    free(snap1); free(snap2);

    if (!vel_addr) { out("velocity not found\n"); return 1; }

    /* Step 2: Read 2048 bytes before the velocity to find the object start.
     * RAGE objects start with a vtable pointer (8 bytes pointing into eboot code).
     * The eboot code range is roughly [base, base + 0x9000000). */
    out("\n=== Object analysis around velocity %#llx ===\n", (unsigned long long)vel_addr);

    uint64_t scan_start = (vel_addr > 4096) ? vel_addr - 4096 : 0;
    uint8_t region[8192];
    if (rd(pid, scan_start, region, sizeof(region)) != 0) {
        out("cannot read around velocity\n");
        return 1;
    }

    uint64_t obj_base = 0;
    uint64_t vel_offset = 0;

    /* Look backwards from velocity for a vtable pointer (pointing into eboot) */
    size_t vel_in_region = (size_t)(vel_addr - scan_start);
    for (size_t off = vel_in_region; off >= 8; off -= 8) {
        uint64_t val;
        memcpy(&val, region + off - 8, 8);
        /* vtable pointer: should point into eboot text section */
        if (val >= (uint64_t)base && val < (uint64_t)base + 0x9000000ull) {
            obj_base = scan_start + off - 8;
            vel_offset = vel_addr - obj_base;
            out("possible object base: %#llx (vtable %#llx, vel offset %#llx = %llu)\n",
                (unsigned long long)obj_base, (unsigned long long)val,
                (unsigned long long)vel_offset, (unsigned long long)vel_offset);
            /* Only report if offset is reasonable (< 4096) */
            if (vel_offset < 4096) break;
            obj_base = 0; /* too far, keep looking */
        }
    }

    if (!obj_base) {
        out("could not find object base (no vtable pointer found)\n");
    }

    /* Step 3: Scan eboot data section for pointers to the velocity region
     * or to the object base. Look for any pointer within 4096 bytes of vel_addr. */
    out("\n=== Scanning eboot data [%#x - %#x] for pointers ===\n", DATA_START, DATA_END);

    uint8_t *data = malloc(READ_BLOCK);
    if (!data) return 1;

    int ptr_hits = 0;
    uint64_t search_lo = vel_addr - 4096;
    uint64_t search_hi = vel_addr + 4096;

    for (uint64_t addr = base + DATA_START; addr < base + DATA_END; addr += READ_BLOCK) {
        if (rd(pid, addr, data, READ_BLOCK) != 0) continue;
        for (size_t off = 0; off + 8 <= READ_BLOCK; off += 8) {
            uint64_t val;
            memcpy(&val, data + off, 8);
            if (val >= search_lo && val <= search_hi) {
                uint64_t eboot_off = (addr + off) - base;
                out("  eboot+%#llx -> %#llx (vel_addr%+lld)\n",
                    (unsigned long long)eboot_off,
                    (unsigned long long)val,
                    (long long)(val - vel_addr));
                ptr_hits++;
            }
            /* Also check if it points to the object base */
            if (obj_base && val >= obj_base && val <= obj_base + 8) {
                uint64_t eboot_off = (addr + off) - base;
                out("  eboot+%#llx -> %#llx (OBJECT BASE%+lld)\n",
                    (unsigned long long)eboot_off,
                    (unsigned long long)val,
                    (long long)(val - obj_base));
                ptr_hits++;
            }
        }
    }
    out("direct pointer hits: %d\n", ptr_hits);

    /* Step 4: If no direct pointers, look one level of indirection:
     * find heap pointers in eboot data, follow them, check if they point near vel_addr */
    if (ptr_hits == 0 && obj_base) {
        out("\n=== Indirect: scanning for pointers to pointers ===\n");
        int indirect_hits = 0;

        for (uint64_t addr = base + DATA_START; addr < base + DATA_END; addr += READ_BLOCK) {
            if (rd(pid, addr, data, READ_BLOCK) != 0) continue;
            for (size_t off = 0; off + 8 <= READ_BLOCK; off += 8) {
                uint64_t val;
                memcpy(&val, data + off, 8);
                /* Is this a heap pointer? */
                if (val < 0x100000000ull || val > 0x800000000ull) continue;
                /* Follow it: read 4096 bytes at that location, look for obj_base pointer */
                uint8_t follow[256];
                if (rd(pid, val, follow, sizeof(follow)) != 0) continue;
                for (size_t f = 0; f + 8 <= sizeof(follow); f += 8) {
                    uint64_t val2;
                    memcpy(&val2, follow + f, 8);
                    if (val2 >= obj_base && val2 <= obj_base + 8) {
                        uint64_t eboot_off = (addr + off) - base;
                        out("  eboot+%#llx -> %#llx +%zu -> %#llx (OBJECT)\n",
                            (unsigned long long)eboot_off,
                            (unsigned long long)val, f,
                            (unsigned long long)val2);
                        indirect_hits++;
                        if (indirect_hits >= 20) goto done_indirect;
                    }
                    /* Or points to vehicle directly? */
                    if (val2 >= search_lo && val2 <= search_hi) {
                        uint64_t eboot_off = (addr + off) - base;
                        out("  eboot+%#llx -> %#llx +%zu -> %#llx (near VELOCITY)\n",
                            (unsigned long long)eboot_off,
                            (unsigned long long)val, f,
                            (unsigned long long)val2);
                        indirect_hits++;
                        if (indirect_hits >= 20) goto done_indirect;
                    }
                }
            }
        }
        done_indirect:
        out("indirect pointer hits: %d\n", indirect_hits);
    }

    free(data);
    out("\nptrchain: done\n");
    notify("Ptr chain: done! Check /data/ps5-ptrchain.txt");
    if (log_fd >= 0) close(log_fd);
    return 0;
}
