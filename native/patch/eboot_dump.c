/* eboot_dump.c - dump the game's decrypted eboot from process memory to /data/eboot.elf.
 * Send while the game is running. It reads ~243 MB from the game process via mdbg_copyout
 * and writes it to /data/eboot.elf. One-shot: exits after the dump.
 */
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
#define VA_EBOOT_END 0xe7c8000u
#define DUMP_PATH "/data/eboot.elf"
#define CHUNK (64 * 1024)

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
static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void out(const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fputs(line, stdout);
    fflush(stdout);
    klog_printf("eboot_dump: %s", line);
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

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    raise_rights();
    out("eboot_dump: looking for the game (PPSA38500)...\n");

    pid_t pid = find_game();
    if (pid <= 0) {
        out("game not running, waiting up to 30 s...\n");
        notify("eboot dump: start the game now");
        for (int i = 0; i < 6000 && pid <= 0; i++) {
            sleep_ms(5);
            pid = find_game();
        }
    }
    if (pid <= 0) {
        out("game not found\n");
        notify("eboot dump: game not found");
        return 1;
    }
    out("game pid %d\n", (int)pid);

    uintptr_t base = 0;
    for (int i = 0; i < 2000 && !base; i++) {
        base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
        if (!base)
            sleep_ms(5);
    }
    if (!base) {
        out("could not find eboot base\n");
        notify("eboot dump: failed (no base)");
        return 1;
    }
    out("eboot base %#lx, dumping %#x bytes (%u MiB) to %s\n",
        (unsigned long)base, VA_EBOOT_END, VA_EBOOT_END >> 20, DUMP_PATH);
    notify("eboot dump: started (%u MiB)", VA_EBOOT_END >> 20);

    const int fd = open(DUMP_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd < 0) {
        out("cannot open %s for writing\n", DUMP_PATH);
        notify("eboot dump: cannot write to /data");
        return 1;
    }

    uint8_t *chunk = malloc(CHUNK);
    if (!chunk) {
        close(fd);
        return 1;
    }

    size_t total = 0, errors = 0;
    for (uintptr_t off = 0; off < VA_EBOOT_END; off += CHUNK) {
        size_t n = CHUNK;
        if (off + n > VA_EBOOT_END)
            n = VA_EBOOT_END - off;
        if (rd(pid, base + off, chunk, n) != 0) {
            memset(chunk, 0, n);
            errors++;
        }
        write(fd, chunk, n);
        total += n;
        if ((off & 0xFFFFF) == 0)
            out("  %zu / %u MiB\n", total >> 20, VA_EBOOT_END >> 20);
    }
    close(fd);
    free(chunk);

    out("done: %zu bytes written, %zu chunk errors\n", total, errors);
    notify("eboot dump: done (%zu MiB, %zu errors)", total >> 20, errors);
    return 0;
}
