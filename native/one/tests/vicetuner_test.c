/* Host test for vicetuner.h: ViceTuner's config.txt read by its own rules, and what clashes with our frame generation.
 *   bash native/one/tests/run_vicetuner_test.sh */
#include <stdio.h>
#include <string.h>

#include "../vicetuner.h"

static int g_fail;
#define CHECK(c, ...)                                                                                                   \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            g_fail++;                                                                                                  \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
        }                                                                                                              \
    } while (0)

static struct vt_conf parse(const char *txt) {
    struct vt_conf c;
    vt_conf_parse(txt, strlen(txt), &c);
    return c;
}

int main(void) {
    char msg[200];
    struct vt_conf c;

    /* no file (or an empty one): ViceTuner's defaults - fg=0, lfc=0, blur on, no weather fix - and no clash */
    c = parse("");
    CHECK(c.fg == 0 && c.lfc == 0 && c.motion_blur == 1 && c.weather_fix == 0, "defaults");
    CHECK(!vt_clash(&c, msg, sizeof(msg)), "defaults: no clash");

    /* a file as ViceTuner saves it (its SETTINGS.md base PS5 preset): frame generation on */
    c = parse("fps=30\nres_pct=50\nrefresh_hz=auto\nmotion_blur=0\nclose_fix=1\nweather_fix=0\nfg=1\natw=1\nlfc=0\n");
    CHECK(c.fg == 1 && c.lfc == 0 && c.motion_blur == 0, "saved file: fg %u lfc %u blur %u", c.fg, c.lfc, c.motion_blur);
    CHECK(vt_clash(&c, msg, sizeof(msg)) && strstr(msg, "frame generation is on (fg=1"), "fg=1 clashes: %s", msg);

    /* LFC alone clashes too, and says so */
    c = parse("lfc=1\n");
    CHECK(vt_clash(&c, msg, sizeof(msg)) && strstr(msg, "LFC is on (lfc=1"), "lfc=1 clashes: %s", msg);
    c = parse("fg=1\nlfc=1\n");
    CHECK(vt_clash(&c, msg, sizeof(msg)) && strstr(msg, "fg=1, lfc=1"), "both: %s", msg);
    CHECK(strstr(msg, VT_CONFIG) != NULL, "the message names the file: %s", msg);

    /* its older forms: fg=2 was LFC (v2.0.0), fg_probe is fg */
    c = parse("fg=2\n");
    CHECK(c.fg == 0 && c.lfc == 1, "fg=2 is lfc=1 (fg %u lfc %u)", c.fg, c.lfc);
    c = parse("fg_probe=1\n");
    CHECK(c.fg == 1, "fg_probe=1 is fg=1");

    /* '#' comments, spaces around, Windows line ends, the last line without one, the last value wins */
    c = parse("# fg=1\n  fg = 0  # was 1\r\nlfc=1\r\nlfc=0");
    CHECK(c.fg == 0 && c.lfc == 0, "comments and spacing (fg %u lfc %u)", c.fg, c.lfc);
    CHECK(!vt_clash(&c, msg, sizeof(msg)), "turned off: no clash");
    c = parse("weather_fix = 3\r\nmotion_blur=0\r\n");
    CHECK(c.weather_fix == 3 && c.motion_blur == 0, "weather %u blur %u", c.weather_fix, c.motion_blur);

    /* a key that only starts the same, an empty value, a line without '=': all ignored */
    c = parse("fgx=1\nlfc=\n=1\nfg\n");
    CHECK(c.fg == 0 && c.lfc == 0, "near misses ignored (fg %u lfc %u)", c.fg, c.lfc);

    /* a line longer than the buffer is cut, not overrun, and the next line is still read */
    {
        static char big[2000];
        memset(big, 'x', 600);
        strcpy(big + 600, "\nfg=1\n");
        c = parse(big);
        CHECK(c.fg == 1, "after a long line: fg %u", c.fg);
    }

    /* the message fits a small buffer without overrunning it */
    c = parse("fg=1\nlfc=1\n");
    char small[16];
    CHECK(vt_clash(&c, small, sizeof(small)) && strlen(small) == sizeof(small) - 1, "small buffer cut");

    printf("%s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
