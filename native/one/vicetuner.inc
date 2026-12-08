/* vicetuner.inc (included by ps5fg.c after locks.inc) - ViceTuner next to us: is it running, how is it set, and does
 * that clash with our frame generation (the rules and the reasons: vicetuner.h). */
#include "vicetuner.h"

static int gp_on(const char *id); /* patches.inc */

/* ViceTuner's pid while it runs, else 0. It names itself the way we do (locks.inc, proc_set_name). */
static pid_t vt_pid(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0)
        return 0;
    len += len / 4;
    unsigned char *buf = (unsigned char *)malloc(len);
    if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0) {
        free(buf);
        return 0;
    }
    pid_t found = 0;
    for (unsigned char *p = buf; !found && p + sizeof(int) <= buf + len;) {
        const struct kinfo_proc *ki = (const struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0)
            break;
        if (strncmp(ki->ki_comm, VT_PROC_NAME, PROC_NAME_CMP) == 0)
            found = ki->ki_pid;
        p += ki->ki_structsize;
    }
    free(buf);
    return found;
}

/* its settings (its own defaults when the file is missing) */
static void vt_read(struct vt_conf *c) {
    static char txt[8192];
    size_t n = 0;
    const int fd = open(VT_CONFIG, O_RDONLY);
    if (fd >= 0) {
        ssize_t r;
        while (n < sizeof(txt) && (r = read(fd, txt + n, sizeof(txt) - n)) > 0)
            n += (size_t)r;
        close(fd);
    }
    vt_conf_parse(txt, n, c);
}

/* 1 = ViceTuner runs set to something our frame generation must not run next to; msg says what */
static int vicetuner_clash(char *msg, size_t n) {
    if (vt_pid() <= 0)
        return 0;
    struct vt_conf c;
    vt_read(&c);
    return vt_clash(&c, msg, n);
}

/* at the start, in the log: is it running, how it is set, and the game patches both of us would make */
static void vicetuner_report(void) {
    const pid_t pid = vt_pid();
    if (pid <= 0)
        return;
    struct vt_conf c;
    vt_read(&c);
    out("ViceTuner is running (pid %d): fg=%u lfc=%u motion_blur=%u weather_fix=%u. Its caves in the game's code "
        "padding are kept clear of ours where there is room (the \"code area\" lines).\n",
        (int)pid, c.fg, c.lfc, c.motion_blur, c.weather_fix);
    if (!c.motion_blur && gp_on("noblur"))
        out("  ViceTuner (motion_blur=0) and our game patch \"Motion blur off\" turn the blur off at the same two "
            "places: whichever writes second finds them changed and skips (no harm). One of the two is enough.\n");
    if (c.weather_fix && (gp_on("weather") || gp_on("weather-story")))
        out("  ViceTuner (weather_fix=%u) and our game patch \"%s\" hook the weather at the same place: whichever "
            "writes second finds it changed and skips (no harm). One of the two is enough.\n",
            c.weather_fix, gp_on("weather") ? "Dynamic weather" : "Story Mode Weather Fix");
}
