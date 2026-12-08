/* vicetuner.h - what ViceTuner (github.com/HSgod/ps5-fpsunlocker-gta6, "ViceTuner.elf") is set to do, read from its
 * /data/vicetuner/config.txt, and whether that clashes with our frame generation. Pure logic (host test:
 * tests/vicetuner_test.c); vicetuner.inc does the console side (is it running, read the file, say it).
 *
 * The clash: ViceTuner's own frame generation (fg=1) hooks the same two imports of the game we do - the display
 * buffers' registration (sceVideoOutRegisterBuffers2) and the flip (sceVideoOutSubmitFlip) - and its LFC (lfc=1) sets
 * the game's flip rate, which our module sets too while it holds 30 -> 60. Neither side expects two of either in one
 * game (ViceTuner hooks each slot only if it still holds the library's function, so second it ends up hooked at one
 * and not the other; we would chain through its hook). So with either on, ours does not start and says which key to
 * change. Everything else of ViceTuner runs next to ours: its caves in the text padding are kept clear (cave.inc), and
 * the patches both can make (motion blur off, the weather fix) are named once, as only the first one written takes. */
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VT_PROC_NAME "ViceTuner.elf"
#define VT_CONFIG "/data/vicetuner/config.txt"

struct vt_conf {
    unsigned fg, lfc, motion_blur, weather_fix;
};

/* ViceTuner's own rules (src/vt/vt_config.c): its defaults, "key=value" lines, '#' starts a comment, values in decimal,
 * "fg_probe" is an older name of "fg", and fg=2 (its v2.0.0 LFC) is lfc=1 now */
static void vt_conf_parse(const char *txt, size_t n, struct vt_conf *c) {
    c->fg = 0, c->lfc = 0, c->motion_blur = 1, c->weather_fix = 0;
    for (size_t i = 0; i < n;) {
        char line[256];
        size_t m = 0;
        while (i < n && txt[i] != '\n') {
            if (m + 1 < sizeof(line))
                line[m++] = txt[i];
            i++;
        }
        i++;
        line[m] = 0;
        char *hash = strchr(line, '#'), *eq;
        if (hash)
            *hash = 0;
        if (!(eq = strchr(line, '=')))
            continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        while (*k == ' ' || *k == '\t')
            k++;
        for (char *e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r');)
            *--e = 0;
        while (*v == ' ' || *v == '\t')
            v++;
        if (!*k || !*v)
            continue;
        const unsigned val = (unsigned)strtoul(v, NULL, 10);
        if (!strcmp(k, "fg") || !strcmp(k, "fg_probe"))
            c->fg = val;
        else if (!strcmp(k, "lfc"))
            c->lfc = val;
        else if (!strcmp(k, "motion_blur"))
            c->motion_blur = val;
        else if (!strcmp(k, "weather_fix"))
            c->weather_fix = val;
    }
    if (c->fg > 1)
        c->fg = 0, c->lfc = 1;
}

/* 1 = ViceTuner, set like this, must not run next to our frame generation; msg says which key to change */
static int vt_clash(const struct vt_conf *c, char *msg, size_t n) {
    if (!c->fg && !c->lfc)
        return 0;
    const int both = c->fg && c->lfc;
    snprintf(msg, n, "ViceTuner's %s on (%s in %s)",
             both ? "frame generation and LFC are" : c->fg ? "frame generation is" : "LFC is",
             both ? "fg=1, lfc=1" : c->fg ? "fg=1" : "lfc=1", VT_CONFIG);
    return 1;
}
