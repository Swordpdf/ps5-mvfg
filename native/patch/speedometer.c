/* speedometer.c - resident speedometer: finds the player vehicle's velocity vector and
 * displays the speed as PS5 notifications while driving.
 *
 * Finding the velocity: takes two quick snapshots of the game heap (driving vs braking),
 * diffs to find the velocity vector. Then reads it in a loop.
 *
 * Display: PS5 toast notifications every ~2 seconds with speed in km/h and mph.
 * The notification appears in the top-left corner of the screen.
 *
 * Usage: get in a vehicle, drive, send this payload. It will auto-detect the velocity.
 * When you stop, it shows 0. When you switch vehicles, it re-scans.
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
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>

#define TITLE_ID "PPSA38500"
#define AUTHID_DEBUGGER UINT64_C(0x4800000000010003)
#define LOG_PATH "/data/ps5-speedometer.txt"
#define LOCK_PORT 47994

#define CHUNK_SIZE (16 * 1024 * 1024)
#define READ_BLOCK 4096

/* Notification interval in ms */
#define NOTIFY_INTERVAL_MS 1500

/* UDP port to send speed data to (for external display) */
#define UDP_PORT 47995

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

/* Quick velocity finder: takes two snapshots (driving vs stopped) of one chunk,
 * returns the address of the velocity vector. Returns 0 on failure. */
static uint64_t find_velocity(pid_t pid, uint8_t *snap1, uint8_t *snap2) {
    /* Probe heap ranges to find mapped regions */
    uint64_t ranges[][2] = {
        {0x200000000ull, 0x220000000ull},
        {0x400000000ull, 0x500000000ull},
    };
    int nr = sizeof(ranges)/sizeof(ranges[0]);

    out("scanning for velocity vector...\n");
    notify("Speedometer: DRIVE FAST! Scanning in 5s...");
    sleep_ms(5000);

    for (int r = 0; r < nr; r++) {
        for (uint64_t addr = ranges[r][0]; addr < ranges[r][1]; addr += CHUNK_SIZE) {
            uint8_t probe[16];
            if (rd(pid, addr, probe, sizeof(probe)) != 0) continue;

            /* Phase 1: snapshot while driving */
            size_t ok = 0;
            for (size_t off = 0; off < CHUNK_SIZE; off += READ_BLOCK) {
                if (rd(pid, addr + off, snap1 + off, READ_BLOCK) == 0) ok += READ_BLOCK;
                else memset(snap1 + off, 0xFF, READ_BLOCK);
            }
            if (ok == 0) continue;

            /* Wait for stop - only on first readable chunk */
            static int asked = 0;
            if (!asked) {
                notify("Speedometer: BRAKE! Stop completely for 8s!");
                out("BRAKE NOW! Waiting 8s...\n");
                sleep_ms(8000);
                asked = 1;
            }

            /* Phase 2: snapshot while stopped */
            for (size_t off = 0; off < CHUNK_SIZE; off += READ_BLOCK) {
                if (rd(pid, addr + off, snap2 + off, READ_BLOCK) != 0)
                    memset(snap2 + off, 0xFF, READ_BLOCK);
            }

            /* Diff: find velocity vectors */
            for (size_t off = 0; off + 12 <= CHUNK_SIZE; off += 4) {
                float vx1, vy1, vz1, vx2, vy2, vz2;
                memcpy(&vx1, snap1+off, 4); memcpy(&vy1, snap1+off+4, 4); memcpy(&vz1, snap1+off+8, 4);
                memcpy(&vx2, snap2+off, 4); memcpy(&vy2, snap2+off+4, 4); memcpy(&vz2, snap2+off+8, 4);
                if (vx1!=vx1 || vy1!=vy1 || vz1!=vz1) continue;
                if (vx2!=vx2 || vy2!=vy2 || vz2!=vz2) continue;
                float mag1 = sqrtf(vx1*vx1 + vy1*vy1 + vz1*vz1);
                float mag2 = sqrtf(vx2*vx2 + vy2*vy2 + vz2*vz2);
                if (mag1 >= 5.0f && mag1 <= 80.0f && mag2 < 0.5f) {
                    uint64_t va = addr + off;
                    out("velocity at %#llx  mag %.2f -> %.4f\n",
                        (unsigned long long)va, mag1, mag2);
                    return va;
                }
            }
        }
    }
    return 0;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);

    /* No lock - allow multiple sends (previous instance likely stuck or exited) */

    raise_rights();
    unlink(LOG_PATH);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    out("speedometer: resident vehicle speed display\n");

    pid_t pid = find_game();
    if (pid <= 0) {
        out("waiting for game...\n");
        notify("Speedometer: start the game first!");
        for (int i = 0; i < 12000 && pid <= 0; i++) { sleep_ms(5); pid = find_game(); }
    }
    if (pid <= 0) { out("game not found\n"); return 1; }
    out("game pid %d\n", (int)pid);

    uint8_t *snap1 = malloc(CHUNK_SIZE);
    uint8_t *snap2 = malloc(CHUNK_SIZE);
    if (!snap1 || !snap2) { out("malloc failed\n"); return 1; }

    /* Find the velocity vector */
    uint64_t vel_addr = find_velocity(pid, snap1, snap2);
    free(snap1); free(snap2);

    if (!vel_addr) {
        out("velocity not found\n");
        notify("Speedometer: could not find velocity!");
        return 1;
    }

    out("locked onto velocity at %#llx\n", (unsigned long long)vel_addr);
    notify("Speedometer: ACTIVE! Speed display on.");

    /* Detach: close stdio so elfldr releases us, reopen log for the loop */
    fclose(stdout);
    fclose(stderr);
    fclose(stdin);
    if (log_fd >= 0) close(log_fd);
    sleep_ms(100);
    log_fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);

    /* Read vtable from the object base (velocity - 0x78) for re-validation */
    uint64_t obj_base = vel_addr - 0x78;
    uint64_t vtable_val = 0;
    rd(pid, obj_base, &vtable_val, 8);
    out("object base %#llx, vtable %#llx\n", (unsigned long long)obj_base, (unsigned long long)vtable_val);

    /* Main loop: read velocity and display speed */
    float last_speed_kmh = -1;
    int stale_count = 0;

    for (;;) {
        /* Check game still running */
        pid_t cur = find_game();
        if (cur <= 0 || cur != pid) {
            notify("Speedometer: game closed");
            break;
        }

        /* Read velocity vector */
        float vel[3];
        if (rd(pid, vel_addr, vel, 12) != 0) {
            stale_count++;
            if (stale_count > 10) {
                notify("Speedometer: lost velocity, re-scan needed");
                break;
            }
            sleep_ms(500);
            continue;
        }
        stale_count = 0;

        float speed_ms = sqrtf(vel[0]*vel[0] + vel[1]*vel[1] + vel[2]*vel[2]);
        float speed_kmh = speed_ms * 3.6f;
        float speed_mph = speed_ms * 2.23694f;

        /* Sanity check: if reading garbage, try to re-find via vtable scan */
        if (speed_kmh > 500.0f && vtable_val != 0) {
            /* Scan heap for objects with same vtable that have reasonable velocity */
            uint8_t buf[READ_BLOCK];
            uint64_t new_obj = 0;
            for (uint64_t a = 0x200000000ull; a < 0x220000000ull && !new_obj; a += READ_BLOCK) {
                if (rd(pid, a, buf, READ_BLOCK) != 0) continue;
                for (size_t o = 0; o + 8 <= READ_BLOCK; o += 8) {
                    uint64_t v; memcpy(&v, buf+o, 8);
                    if (v == vtable_val) {
                        float tv[3];
                        if (rd(pid, a+o+0x78, tv, 12) == 0) {
                            float tm = sqrtf(tv[0]*tv[0]+tv[1]*tv[1]+tv[2]*tv[2]);
                            if (tm > 0.1f && tm < 150.0f) {
                                new_obj = a + o;
                                break;
                            }
                        }
                    }
                }
            }
            if (new_obj && new_obj != obj_base) {
                obj_base = new_obj;
                vel_addr = new_obj + 0x78;
                notify("Vehicle changed!");
                continue;
            }
            /* If can't find, skip this tick */
            sleep_ms(NOTIFY_INTERVAL_MS);
            continue;
        }

        /* Periodically verify vtable still matches (every ~5 ticks) */
        static int vtick = 0;
        if (++vtick >= 5 && vtable_val != 0) {
            vtick = 0;
            uint64_t cur_vt = 0;
            rd(pid, obj_base, &cur_vt, 8);
            if (cur_vt != vtable_val) {
                notify("Vehicle lost, re-finding...");
                /* Quick vtable scan */
                uint8_t buf[READ_BLOCK];
                uint64_t new_obj = 0;
                for (uint64_t a = 0x200000000ull; a < 0x220000000ull && !new_obj; a += READ_BLOCK) {
                    if (rd(pid, a, buf, READ_BLOCK) != 0) continue;
                    for (size_t o = 0; o + 8 <= READ_BLOCK; o += 8) {
                        uint64_t v; memcpy(&v, buf+o, 8);
                        if (v == vtable_val) {
                            float tv[3];
                            if (rd(pid, a+o+0x78, tv, 12) == 0) {
                                float tm = sqrtf(tv[0]*tv[0]+tv[1]*tv[1]+tv[2]*tv[2]);
                                if (tm >= 0.0f && tm < 150.0f) {
                                    new_obj = a + o;
                                    break;
                                }
                            }
                        }
                    }
                }
                if (new_obj) {
                    obj_base = new_obj;
                    vel_addr = new_obj + 0x78;
                    notify("Re-locked vehicle!");
                    continue;
                }
            }
        }

        /* Only notify when speed changed significantly (avoid spam) */
        float diff = fabsf(speed_kmh - last_speed_kmh);
        if (diff >= 3.0f || (last_speed_kmh > 2.0f && speed_kmh < 2.0f) ||
            (last_speed_kmh < 2.0f && speed_kmh > 2.0f)) {

            if (speed_kmh < 2.0f) {
                notify("0 km/h");
            } else {
                notify("%.0f km/h | %.0f mph", speed_kmh, speed_mph);
            }
            last_speed_kmh = speed_kmh;
        }

        sleep_ms(NOTIFY_INTERVAL_MS);
    }

    if (log_fd >= 0) close(log_fd);
    return 0;
}
