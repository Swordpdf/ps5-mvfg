/* ps5fg_auto.c - the resident auto-launcher for the one payload (native/one). Send it once (or put it in the payload
 * manager's autoload): it stays running and arms frame generation for every game launch, so there is no
 * "send, then launch within 2 minutes" any more. Idea and loop shape from LPZ Framegen's auto launcher (Lilpez,
 * GPL-3.0); written for this project.
 *
 * Each cycle, with the game closed:
 *   1. the crash fallback: if the last session loaded frame generation but ended before it ran properly (the marker
 *      GUARD is still there), this launch is left alone - the game starts without it - and the next one tries again;
 *   2. otherwise it writes AUTOARM_FLAG and sends the embedded payload to the local ELF loader (127.0.0.1:9021). The
 *      payload sees the flag and waits for the launch with no time limit (m2inj), hooks it, and loads the module once
 *      the game is in the world;
 *   3. while the game runs: when the payload reports the module loaded, GUARD is created; when the module's run log
 *      (/data/ps5-lsfg-run.txt, rewritten by both the 120 and the 30 -> 60 module) shows HEALTHY_GEN generated
 *      frames, GUARD is removed again;
 *   4. when the game closes, the next cycle starts.
 * One launcher at a time (AUTO_LOCK); one armed payload at a time (the payload's own lock, ps5fg.c ARMED_LOCK). */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>

#define TITLE_ID "PPSA38500"
#define AUTHID_DEBUGGER UINT64_C(0x4800000000010003)
#define LOG_PATH "/data/ps5-fg-auto.txt"
#define AUTO_LOCK "/data/ps5-fg-auto.pid"
#define AUTOARM_FLAG "/data/ps5-fg-autoarm"   /* read and removed by the payload (ps5fg.c) */
#define LOADER_LOG "/data/ps5-fg-loader.txt"  /* the payload's report */
#define LOADER_PREV "/data/ps5-fg-loader-prev.txt" /* the last session's report, kept when the launcher arms again */
#define RUN_LOG "/data/ps5-lsfg-run.txt"      /* the module's counters: "flips=N gen=N ..." on the first line */
#define GUARD "/data/ps5-fg-guard"            /* frame generation loaded, not yet seen running properly */
#define AUTO_STOP "/data/ps5-fg-auto-stop"     /* a newer launcher asks this one to exit */
#define ARMED_LOCK "/data/ps5-fg-armed.pid"   /* the payload that waits for the launch (ps5fg.c) */
#define HEALTHY_GEN 300                       /* generated frames that count as "running properly" (5-10 s) */

/* the payload, embedded at build time (build.sh copies it to a path without spaces) */
#ifndef PAYLOAD_ELF
#error "build with -DPAYLOAD_ELF=\"<path to ps5-fg.elf>\" (native/auto/build.sh)"
#endif
__asm__(".section .rodata\n.balign 16\n.global g_payload\ng_payload:\n.incbin \"" PAYLOAD_ELF "\"\n"
        ".global g_payload_end\ng_payload_end:\n.previous\n");
extern const unsigned char g_payload[], g_payload_end[];

typedef struct {
    uint32_t app_id;
    uint64_t unknown1;
    uint32_t app_type;
    char title_id[10];
    char unknown2[0x3c];
} app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);

/* on-screen notification (ps5-payload-sdk samples/hello_world, as native/m2r/fwprobe.c) */
typedef struct notify_request {
    char useless1[45];
    char message[3075];
} notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
static void notify(const char *msg) {
    notify_request_t req;
    memset(&req, 0, sizeof(req));
    snprintf(req.message, sizeof(req.message), "%s", msg);
    (void)sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    klog_printf("ps5-fg-auto: %s", line);
    const int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (fd >= 0) {
        char stamp[32];
        const time_t t = time(NULL);
        struct tm tm;
        localtime_r(&t, &tm);
        const int n = (int)strftime(stamp, sizeof(stamp), "%H:%M:%S ", &tm);
        (void)!write(fd, stamp, (size_t)n);
        (void)!write(fd, line, strlen(line));
        close(fd);
    }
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

/* the game's eboot process (title PPSA38500), or 0 */
static pid_t find_game(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0)
        return 0;
    len += len / 4;
    uint8_t *buf = malloc(len);
    if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0) {
        free(buf);
        return 0;
    }
    pid_t found = 0;
    for (uint8_t *p = buf; p + sizeof(int) <= buf + len;) {
        const struct kinfo_proc *ki = (const struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0)
            break;
        app_info_t ai;
        memset(&ai, 0, sizeof(ai));
        /* as native/one/ps5fg.c: the title ID's offset in the app-info record is not fixed, so search all of it */
        if (sceKernelGetAppInfo(ki->ki_pid, &ai) == 0 && strstr(ki->ki_comm, "eboot") != NULL)
            for (size_t o = 0; o + 9 <= sizeof(ai); o++)
                if (memcmp((const char *)&ai + o, TITLE_ID, 9) == 0)
                    found = ki->ki_pid;
        p += ki->ki_structsize;
    }
    free(buf);
    return found;
}

static int exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}
static void touch(const char *path) {
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0)
        close(fd);
}
/* the first `cap` bytes of a small text file, NUL-terminated; 0 = not readable */
static int read_text(const char *path, char *buf, size_t cap) {
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    const ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0;
}
static int file_has(const char *path, const char *needle) {
    static char buf[65536];
    return read_text(path, buf, sizeof(buf)) && strstr(buf, needle) != NULL;
}
/* real frames the module handled so far ("flips=N" starts the run log's first line); -1 = not there yet */
static long run_flips(void) {
    char buf[1024];
    if (!read_text(RUN_LOG, buf, sizeof(buf)) || strncmp(buf, "flips=", 6) != 0)
        return -1;
    return strtol(buf + 6, NULL, 10);
}
/* generated frames so far, from the module's run log ("... gen=N ..." on its first line); -1 = not there yet */
static long run_generated(void) {
    char buf[1024];
    if (!read_text(RUN_LOG, buf, sizeof(buf)))
        return -1;
    const char *g = strstr(buf, " gen=");
    return g ? strtol(g + 5, NULL, 10) : -1;
}

/* ---- the PS5 keyboard for the menu's Rename preset (ime-relay's layout, run in this resident payload) ---- */
#define IME_REQ "/data/ps5-fg-ime-request.txt"
#define IME_RESULT "/data/ps5-fg-ime-result.txt"
#define IME_STARTED "/data/ps5-fg-ime-started"
typedef struct {
    int32_t user_id;
    uint32_t type;
    uint64_t supported_languages;
    uint32_t enter_label;
    uint32_t input_method;
    void *filter;
    uint32_t option;
    uint32_t max_text_length;
    uint16_t *input_text_buffer;
    float posx, posy;
    uint32_t horizontal_alignment, vertical_alignment;
    const uint16_t *placeholder;
    const uint16_t *title;
    int8_t reserved[16];
} ImeParam;
typedef struct {
    uint32_t end_status;
    int32_t reserved[16];
} ImeResult;
int sceImeDialogInit(ImeParam *param, void *extended);
int sceImeDialogGetStatus(void);
int sceImeDialogGetResult(ImeResult *result);
int sceImeDialogTerm(void);
int sceKernelLoadStartModule(const char *path, size_t args, const void *argp, unsigned flags, void *opt, int *res);
int sceKernelDlsym(int handle, const char *symbol, void **addrp);

static void ime_field(const char *req, const char *key, char *out, size_t room) {
    out[0] = 0;
    const size_t kl = strlen(key);
    for (const char *p = req; *p;) {
        const char *e = strchr(p, '\n');
        const size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > kl && strncmp(p, key, kl) == 0 && p[kl] == '=') {
            size_t m = n - kl - 1;
            if (m >= room)
                m = room - 1;
            memcpy(out, p + kl + 1, m);
            out[m] = 0;
            while (m && (out[m - 1] == '\r' || out[m - 1] == ' ' || out[m - 1] == '\t'))
                out[--m] = 0;
            return;
        }
        p = e ? e + 1 : p + n;
    }
}
static size_t ime_utf8_to_16(const char *s, uint16_t *out, size_t room) {
    size_t n = 0;
    while (*s && n + 2 < room) {
        const unsigned char c = (unsigned char)*s;
        uint32_t cp = c;
        int len = 1;
        if (c >= 0xF0 && s[1] && s[2] && s[3])
            cp = ((c & 0x07u) << 18) | ((s[1] & 0x3Fu) << 12) | ((s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu), len = 4;
        else if (c >= 0xE0 && s[1] && s[2])
            cp = ((c & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu), len = 3;
        else if (c >= 0xC0 && s[1])
            cp = ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu), len = 2;
        s += len;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out[n++] = (uint16_t)(0xD800 + (cp >> 10));
            out[n++] = (uint16_t)(0xDC00 + (cp & 0x3FF));
        } else
            out[n++] = (uint16_t)cp;
    }
    out[n] = 0;
    return n;
}
static void ime_utf16_to_8(const uint16_t *s, char *out, size_t room) {
    size_t n = 0;
    for (size_t i = 0; s[i]; i++) {
        uint32_t cp = s[i];
        if (cp >= 0xD800 && cp < 0xDC00 && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (s[++i] - 0xDC00);
        char tmp[4];
        int len;
        if (cp < 0x80)
            tmp[0] = (char)cp, len = 1;
        else if (cp < 0x800)
            tmp[0] = (char)(0xC0 | (cp >> 6)), tmp[1] = (char)(0x80 | (cp & 0x3F)), len = 2;
        else if (cp < 0x10000)
            tmp[0] = (char)(0xE0 | (cp >> 12)), tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F)),
            tmp[2] = (char)(0x80 | (cp & 0x3F)), len = 3;
        else
            tmp[0] = (char)(0xF0 | (cp >> 18)), tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F)),
            tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F)), tmp[3] = (char)(0x80 | (cp & 0x3F)), len = 4;
        if (n + (size_t)len + 1 > room)
            break;
        memcpy(out + n, tmp, (size_t)len);
        n += (size_t)len;
    }
    out[n] = 0;
}
static void ime_write_file(const char *path, const char *text) {
    char tmp[640];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    fputs(text, f);
    fclose(f);
    if (rename(tmp, path) != 0)
        unlink(tmp);
}
static void ime_common_dialog(void) {
    static int state = 0;
    if (state)
        return;
    state = -1;
    int res = 0;
    const int mod = sceKernelLoadStartModule("/system/common/lib/libSceCommonDialog.sprx", 0, NULL, 0, NULL, &res);
    if (mod >= 0) {
        int (*init)(void) = NULL;
        if (sceKernelDlsym(mod, "sceCommonDialogInitialize", (void **)&init) == 0 && init) {
            (void)init();
            state = 1;
        }
    }
    logf_("ime: libSceCommonDialog %s (%#x)\n", state == 1 ? "ready" : "not ready", (unsigned)mod);
}
static void *ime_thread(void *arg) {
    (void)arg;
    for (;;) {
        if (!exists(IME_REQ)) {
            usleep(200000);
            continue;
        }
        char req[2048];
        if (!read_text(IME_REQ, req, sizeof(req))) {
            usleep(200000);
            continue;
        }
        unlink(IME_REQ);
        char title[200] = "Rename preset", text[600] = "", maxs[24] = "24";
        ime_field(req, "title", title, sizeof(title));
        ime_field(req, "text", text, sizeof(text));
        ime_field(req, "max", maxs, sizeof(maxs));
        unlink(IME_RESULT);
        unlink(IME_STARTED);
        logf_("ime: keyboard title=\"%s\" text=\"%s\"\n", title, text);
        ime_common_dialog();
        static uint16_t buffer[520], title16[128];
        memset(buffer, 0, sizeof(buffer));
        memset(title16, 0, sizeof(title16));
        ime_utf8_to_16(text, buffer, 513);
        ime_utf8_to_16(title, title16, 128);
        ImeParam p;
        memset(&p, 0, sizeof(p));
        p.option = 0x2 | 0x20;
        const int mx = atoi(maxs);
        p.max_text_length = (uint32_t)(mx > 0 && mx <= 512 ? mx : 24);
        p.input_text_buffer = buffer;
        p.posx = 960.0f;
        p.posy = 300.0f;
        p.horizontal_alignment = 1;
        p.vertical_alignment = 1;
        p.title = title16;
        const int rc = sceImeDialogInit(&p, NULL);
        logf_("ime: sceImeDialogInit %#x\n", (unsigned)rc);
        if (rc < 0) {
            char out[128];
            snprintf(out, sizeof(out), "status=error\nrc=%x\n", (unsigned)rc);
            ime_write_file(IME_RESULT, out);
            continue;
        }
        touch(IME_STARTED);
        int status = 1;
        const time_t t0 = time(NULL);
        while (status == 1 && time(NULL) - t0 < 600) {
            usleep(100000);
            status = sceImeDialogGetStatus();
        }
        ImeResult r;
        memset(&r, 0, sizeof(r));
        int rrc = -1;
        if (status == 2)
            rrc = sceImeDialogGetResult(&r);
        sceImeDialogTerm();
        char out[2400];
        if (status == 2 && rrc == 0 && r.end_status == 0) {
            char typed[2200];
            ime_utf16_to_8(buffer, typed, sizeof(typed));
            snprintf(out, sizeof(out), "status=ok\ntext=%s\n", typed);
        } else if (r.end_status == 1)
            snprintf(out, sizeof(out), "status=cancel\n");
        else
            snprintf(out, sizeof(out), "status=error\nrc=%x\n", (unsigned)rrc);
        ime_write_file(IME_RESULT, out);
        unlink(IME_STARTED);
        logf_("ime: result %s (status %d, end %u)\n", out, status, (unsigned)r.end_status);
        usleep(200000);
    }
    return NULL;
}

/* send the embedded payload to the local ELF loader */
static int send_payload(void) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return -errno;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(9021);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
        const int e = errno;
        close(s);
        return -e;
    }
    int rc = 0;
    for (const unsigned char *p = g_payload; p < g_payload_end;) {
        const size_t n = (size_t)(g_payload_end - p) > 65536 ? 65536 : (size_t)(g_payload_end - p);
        const ssize_t w = write(s, p, n);
        if (w <= 0) {
            rc = -EIO;
            break;
        }
        p += w;
    }
    close(s);
    return rc;
}

#include "../one/locks.inc" /* the lock files, with the owner's start time (shared with the one payload) */

static int alive(pid_t p) {
    return p > 0 && p != getpid() && (kill(p, 0) == 0 || errno == EPERM);
}
static pid_t pid_in(const char *path) {
    char b[16] = {0};
    return read_text(path, b, sizeof(b)) ? (pid_t)atoi(b) : 0;
}
/* one launcher at a time: a newer one replaces the running one (asks it to exit; one that does not is ended after
 * 6 s - only when its lock's start time proves the pid is still that launcher) */
static void take_auto_lock(void) {
    int verified = 0;
    pid_t p = lock_owner(AUTO_LOCK, &verified);
    if (p == getpid())
        p = 0;
    /* the lock names this launcher first: the old one exits when it sees AUTO_STOP and a lock that is not its own */
    lock_write(AUTO_LOCK);
    if (p > 0) {
        touch(AUTO_STOP);
        for (int i = 0; i < 12 && alive(p); i++)
            usleep(500000);
        if (alive(p)) {
            if (verified) {
                (void)kill(p, SIGKILL);
                usleep(300000);
            } else
                logf_("the old launcher (pid %d, an older build's lock) did not exit; not forced\n", (int)p);
        }
        logf_("replaced the running launcher (pid %d)\n", (int)p);
    }
    /* any other launcher by name: one whose lock was overwritten or could not be verified */
    if (kill_named(AUTO_PROC_NAME) > 0) {
        usleep(300000);
        logf_("ended an older launcher found by name\n");
    }
    {
        /* a payload an older launcher armed carries the old build: with the game closed it is only waiting - end it,
         * so this launcher arms its own (with the game running it may be loading: leave it). By a verified lock, or
         * by name. */
        int armed_verified = 0;
        const pid_t armed = lock_owner(ARMED_LOCK, &armed_verified);
        if (armed > 0 && armed_verified && find_game() <= 0) {
            (void)kill(armed, SIGKILL);
            usleep(300000);
            (void)unlink(ARMED_LOCK);
            (void)unlink(AUTOARM_FLAG);
            logf_("stopped the payload the old launcher had armed (pid %d)\n", (int)armed);
        }
        /* an armed payload found by name, with the game closed: it carries an older build */
        if (find_game() <= 0 && kill_named(ONE_PROC_NAME) > 0) {
            usleep(300000);
            (void)unlink(ARMED_LOCK);
            (void)unlink(AUTOARM_FLAG);
            logf_("stopped an armed payload found by name\n");
        }
    }
    (void)unlink(AUTO_STOP);
}
/* a newer launcher took over: exit (checked in every wait) */
static void check_stop(void) {
    if (exists(AUTO_STOP) && pid_in(AUTO_LOCK) != getpid()) {
        logf_("a newer launcher took over - exiting\n");
        exit(0);
    }
}
static void nap(unsigned s) {
    sleep(s);
    check_stop();
}

#include "../one/sensors.inc" /* the stats overlay's readings (shared with the one payload, ps5fg.c) */

/* the readings, once a second while the overlay is on and the game runs */
static void *sensors_thread(void *arg) {
    (void)arg;
    sensors_resolve();
    int logged = 0;
    for (;;) {
        sleep(1);
        if (!sensors_wanted() || find_game() <= 0) {
            sensors_reset();
            continue;
        }
        char diag[384];
        sensors_sample(diag, sizeof(diag));
        if (logged++ == 2) /* once, with the CPU use known */
            logf_("sensors: %s", diag);
    }
    return NULL;
}

int main(void) {
    proc_set_name(AUTO_PROC_NAME); /* listed (and endable) in a payload manager; how a newer launcher finds this one */
    signal(SIGPIPE, SIG_IGN); /* the sender of this payload may disconnect at any time */
    raise_rights();
    (void)unlink(IME_REQ); /* stale requests from a previous launcher run */
    (void)unlink(IME_RESULT);
    (void)unlink(IME_STARTED);
    (void)unlink(LOG_PATH);
    take_auto_lock();
    {
        pthread_t th;
        if (pthread_create(&th, NULL, sensors_thread, NULL) == 0) /* the stats overlay's readings */
            pthread_detach(th);
    }
    ime_common_dialog(); /* libSceCommonDialog first, from the launcher's main thread */
    {
        pthread_t th;
        if (pthread_create(&th, NULL, ime_thread, NULL) == 0) /* the menu's Rename preset keyboard */
            pthread_detach(th);
    }
    logf_("resident (payload %zu bytes embedded)\n", (size_t)(g_payload_end - g_payload));
    printf("ps5-fg-auto: resident. Launch the game whenever you like; frame generation comes on by itself.\n"
           "Log: %s\n", LOG_PATH);
    fflush(stdout);
    notify("Frame generation: automatic mode on.\nLaunch the game whenever you like.");
    for (unsigned cycle = 1;; cycle++) {
        if (find_game() > 0) {
            logf_("cycle %u: the game is running - waiting for it to close (frame generation arms with the game closed)\n",
                  cycle);
            while (find_game() > 0)
                nap(2);
            nap(2);
        }
        if (exists(GUARD)) {
            (void)unlink(GUARD);
            logf_("cycle %u: the last session loaded frame generation but ended before it ran properly - this launch "
                  "runs without it, the next one tries again\n", cycle);
            notify("Frame generation did not start properly last time.\nThis launch runs without it; the next one "
                   "tries again.");
            pid_t pid = 0;
            while ((pid = find_game()) <= 0)
                nap(2);
            while (find_game() == pid)
                nap(2);
            continue;
        }
        (void)unlink(RUN_LOG); /* this session's counters only */
        const pid_t armed = lock_owner(ARMED_LOCK, NULL);
        if (armed > 0 && armed != getpid()) {
            logf_("cycle %u: a payload is already armed (pid %d) - waiting for the game launch\n", cycle, (int)armed);
        } else {
            /* the payload writes a new report; never read the last session's - but keep it: a game that crashed before
             * frame generation loaded has only those lines (where our code went, what was refused) */
            if (rename(LOADER_LOG, LOADER_PREV) == 0)
                logf_("cycle %u: the last session's loader report is kept as %s\n", cycle, LOADER_PREV);
            touch(AUTOARM_FLAG);
            const int rc = send_payload();
            if (rc != 0) {
                (void)unlink(AUTOARM_FLAG);
                logf_("cycle %u: could not reach the ELF loader on 127.0.0.1:9021 (%d) - retrying in 10 s\n", cycle, rc);
                nap(10);
                continue;
            }
            logf_("cycle %u: frame generation armed - waiting for the game launch\n", cycle);
        }
        pid_t pid = 0;
        int reported = 0;
        while ((pid = find_game()) <= 0) {
            /* the payload stopped before the game started (e.g. no Lossless.dll for a tester build): say so once */
            if (!reported && file_has(LOADER_LOG, "has no profile in fw_profiles.h")) { /* m2inj's line */
                /* no row for this firmware: re-arming at every launch can never work (the payload already showed
                 * a notification saying so) - stop instead of failing again each time */
                logf_("cycle %u: this firmware has no profile in this build - the launcher stops (see %s)\n", cycle,
                      LOADER_LOG);
                exit(0);
            }
            if (!reported && file_has(LOADER_LOG, "ps5-fg: done")) {
                reported = 1;
                logf_("cycle %u: the payload stopped before the launch - see %s\n", cycle, LOADER_LOG);
                notify("Frame generation could not arm.\nSee /data/ps5-fg-loader.txt.");
            }
            nap(1);
        }
        logf_("cycle %u: the game started (pid %d)\n", cycle, (int)pid);
        int loaded = 0, healthy = 0, off = 0;
        while (find_game() == pid) {
            if (!loaded && file_has(LOADER_LOG, "module loader returned 0")) {
                loaded = 1;
                touch(GUARD);
                logf_("cycle %u: frame generation loaded\n", cycle);
            }
            if (loaded && !healthy) {
                /* generation switched off in the menu (gens0): no generated frames is expected, so judge the session
                 * by real frames - the module still counts them, and a bring-up crash still leaves the guard */
                const int gen_off = exists("/data/ps5-fg-gens0");
                const long n = gen_off ? run_flips() : run_generated();
                if (n >= HEALTHY_GEN) {
                    healthy = 1;
                    off = gen_off;
                    (void)unlink(GUARD);
                    logf_("cycle %u: frame generation running (%ld %s)\n", cycle, n,
                          gen_off ? "real frames, generation switched off" : "generated frames");
                }
            }
            nap(2);
        }
        logf_("cycle %u: the game closed (frame generation %s)\n", cycle,
              healthy ? (off ? "ran, generation switched off" : "ran")
              : loaded ? "loaded but never ran properly - the next launch runs without it"
                       : "not loaded - its loader report stays as " LOADER_PREV " after the next arming");
        nap(2);
    }
    return 0;
}
