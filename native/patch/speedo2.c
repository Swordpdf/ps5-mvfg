/* speedo2.c - speedometer v2: finds the player vehicle by vtable + non-zero velocity.
 *
 * Uses the known vtable pointer and velocity offset to find the active player vehicle
 * every few seconds. No pointer chain needed - just scan for the vtable.
 *
 * Known from ptrchain analysis:
 *   vtable pointer in eboot: 0x8e98d45 (relative to base, so base+0x8e98d45 is too high...
 *     actually the raw value read was 0x8e98d45, but base is 0x400000, so the vtable
 *     is at absolute address 0x8e98d45 which is within the eboot at base+0x8A98D45)
 *   velocity offset from object base: 0x78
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
#define LOG_PATH "/data/ps5-speedometer.txt"
#define READ_BLOCK 4096

/* From ptrchain: the vtable value stored at the object base, and the velocity offset */
#define VEL_OFFSET 0x78

/* How often to re-find the vehicle (ms). The vehicle object can change when
 * entering/exiting vehicles. */
#define REFIND_INTERVAL_MS 3000
#define NOTIFY_INTERVAL_MS 1200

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
    klog_printf("speedo: %s", line);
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

/* Find the active player vehicle: scan heap for objects with the known vtable
 * and non-zero velocity. Returns object base address, or 0. */
static uint64_t find_vehicle(pid_t pid, uint64_t vtable_val) {
    uint8_t buf[READ_BLOCK];
    uint64_t ranges[][2] = {
        {0x200000000ull, 0x220000000ull},
    };
    int nr = sizeof(ranges)/sizeof(ranges[0]);

    for (int r = 0; r < nr; r++) {
        for (uint64_t addr = ranges[r][0]; addr < ranges[r][1]; addr += READ_BLOCK) {
            if (rd(pid, addr, buf, READ_BLOCK) != 0) continue;
            for (size_t off = 0; off + 8 <= READ_BLOCK; off += 8) {
                uint64_t val;
                memcpy(&val, buf + off, 8);
                if (val == vtable_val) {
                    /* Found vtable match - check velocity at +0x78 */
                    uint64_t obj = addr + off;
                    float vel[3];
                    if (rd(pid, obj + VEL_OFFSET, vel, 12) == 0) {
                        float mag = sqrtf(vel[0]*vel[0] + vel[1]*vel[1] + vel[2]*vel[2]);
                        if (mag > 0.1f) {
                            return obj;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    raise_rights();
    unlink(LOG_PATH);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);

    out("speedo2: vtable-based vehicle speedometer\n");

    pid_t pid = find_game();
    if (pid <= 0) { out("game not running\n"); notify("Speedometer: game not running!"); return 1; }
    uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    out("game pid %d, eboot base %#lx\n", (int)pid, (unsigned long)base);

    /* The vtable value from ptrchain: 0x8e98d45 was the raw 8-byte value at obj_base */
    uint64_t vtable_val = 0x8e98d45;
    out("looking for objects with vtable %#llx, vel at +%#x\n",
        (unsigned long long)vtable_val, VEL_OFFSET);

    /* Calibrate: same two-snapshot approach as the proven speedometer.c.
     * Scan each 16MB chunk: snapshot while driving, then snapshot while stopped, diff. */
    notify("Speedometer: DRIVE FAST NOW!");
    sleep_ms(2000);
    notify("Keep driving fast... 8s left");
    sleep_ms(3000);
    notify("Still driving? 5s left...");
    sleep_ms(5000);

    uint8_t *snap1 = malloc(16*1024*1024);
    uint8_t *snap2 = malloc(16*1024*1024);
    if (!snap1 || !snap2) { out("malloc\n"); return 1; }

    uint64_t cal_vel = 0;
    uint64_t ranges[][2] = {
        {0x200000000ull, 0x220000000ull},
        {0x400000000ull, 0x500000000ull},
    };
    int nranges = sizeof(ranges)/sizeof(ranges[0]);
    int asked_stop = 0;

    for (int r = 0; r < nranges && !cal_vel; r++) {
        for (uint64_t addr = ranges[r][0]; addr < ranges[r][1] && !cal_vel; addr += 16*1024*1024) {
            uint8_t probe[16];
            if (rd(pid, addr, probe, sizeof(probe)) != 0) continue;

            /* Phase 1: snapshot while driving */
            size_t ok = 0;
            for (size_t off = 0; off < 16*1024*1024; off += READ_BLOCK) {
                if (rd(pid, addr+off, snap1+off, READ_BLOCK) == 0) ok += READ_BLOCK;
                else memset(snap1+off, 0xFF, READ_BLOCK);
            }
            if (ok == 0) continue;

            if (!asked_stop) {
                notify("Speedometer: BRAKE! Stop completely for 8s!");
                out("BRAKE! 8s...\n");
                sleep_ms(8000);
                asked_stop = 1;
            }

            /* Phase 2: snapshot while stopped */
            for (size_t off = 0; off < 16*1024*1024; off += READ_BLOCK) {
                if (rd(pid, addr+off, snap2+off, READ_BLOCK) != 0)
                    memset(snap2+off, 0xFF, READ_BLOCK);
            }

            /* Diff */
            for (size_t off = 0; off + 12 <= 16*1024*1024; off += 4) {
                float vx1,vy1,vz1, vx2,vy2,vz2;
                memcpy(&vx1, snap1+off, 4); memcpy(&vy1, snap1+off+4, 4); memcpy(&vz1, snap1+off+8, 4);
                memcpy(&vx2, snap2+off, 4); memcpy(&vy2, snap2+off+4, 4); memcpy(&vz2, snap2+off+8, 4);
                if (vx1!=vx1||vy1!=vy1||vz1!=vz1||vx2!=vx2||vy2!=vy2||vz2!=vz2) continue;
                float m1 = sqrtf(vx1*vx1+vy1*vy1+vz1*vz1);
                float m2 = sqrtf(vx2*vx2+vy2*vy2+vz2*vz2);
                if (m1 >= 2.0f && m1 <= 150.0f && m2 < 1.0f) {
                    cal_vel = addr + off;
                    out("velocity at %#llx mag %.2f -> %.4f\n",
                        (unsigned long long)cal_vel, m1, m2);
                    break;
                }
            }
        }
    }
    free(snap1); free(snap2);

    if (!cal_vel) {
        out("calibration failed\n");
        notify("Speedometer: calibration failed!");
        return 1;
    }

    /* Read the vtable from the found object */
    uint64_t obj_base = cal_vel - VEL_OFFSET;
    uint64_t real_vtable = 0;
    rd(pid, obj_base, &real_vtable, 8);
    out("calibrated: vel %#llx, obj %#llx, vtable %#llx\n",
        (unsigned long long)cal_vel, (unsigned long long)obj_base, (unsigned long long)real_vtable);

    if (real_vtable < (uint64_t)base || real_vtable > (uint64_t)base + 0x9000000ull) {
        out("vtable %#llx doesn't look like an eboot address, using raw\n", (unsigned long long)real_vtable);
    }
    vtable_val = real_vtable;
    out("using vtable %#llx for vehicle detection\n", (unsigned long long)vtable_val);

    notify("Speedometer: ACTIVE!");

    /* Detach from socket */
    fclose(stdout); fclose(stderr); fclose(stdin);
    if (log_fd >= 0) close(log_fd);
    sleep_ms(100);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);

    /* Main loop */
    uint64_t cur_obj = obj_base;
    float last_kmh = -1;
    int ticks_since_refind = 0;
    int not_found_count = 0;

    for (;;) {
        if (find_game() != pid) {
            notify("Speedometer: game closed");
            break;
        }

        /* Read velocity */
        float vel[3] = {0,0,0};
        int ok = (rd(pid, cur_obj + VEL_OFFSET, vel, 12) == 0);
        float speed_ms = ok ? sqrtf(vel[0]*vel[0] + vel[1]*vel[1] + vel[2]*vel[2]) : 0;
        float kmh = speed_ms * 3.6f;
        float mph = speed_ms * 2.23694f;

        /* Sanity check: if speed is insane, the object moved */
        if (kmh > 500.0f || !ok) {
            /* Re-find vehicle by vtable scan */
            uint64_t new_obj = find_vehicle(pid, vtable_val);
            if (new_obj && new_obj != cur_obj) {
                cur_obj = new_obj;
                out("re-found vehicle at %#llx\n", (unsigned long long)cur_obj);
                continue;
            }
            if (!new_obj) {
                not_found_count++;
                if (not_found_count > 5) {
                    /* Not in a vehicle */
                    if (last_kmh > 0) {
                        notify("On foot");
                        last_kmh = 0;
                    }
                }
                sleep_ms(2000);
                continue;
            }
        }
        not_found_count = 0;

        /* Periodically re-verify the object (vtable check) */
        ticks_since_refind++;
        if (ticks_since_refind > (REFIND_INTERVAL_MS / NOTIFY_INTERVAL_MS)) {
            uint64_t vt;
            if (rd(pid, cur_obj, &vt, 8) == 0 && vt != vtable_val) {
                /* Object changed type - re-find */
                uint64_t new_obj = find_vehicle(pid, vtable_val);
                if (new_obj) {
                    cur_obj = new_obj;
                    out("vehicle changed, now at %#llx\n", (unsigned long long)cur_obj);
                }
            }
            ticks_since_refind = 0;
        }

        /* Notify */
        float diff = fabsf(kmh - last_kmh);
        if (diff >= 3.0f || (last_kmh > 2.0f && kmh < 2.0f)) {
            if (kmh < 2.0f)
                notify("0 km/h");
            else
                notify("%.0f km/h | %.0f mph", kmh, mph);
            last_kmh = kmh;
        }

        sleep_ms(NOTIFY_INTERVAL_MS);
    }

    if (log_fd >= 0) close(log_fd);
    return 0;
}
