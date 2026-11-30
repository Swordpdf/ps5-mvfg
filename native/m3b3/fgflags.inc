/* fgflags.inc (included by lsfg_test.cpp) - the /data/ps5-fg-* switches as the module sees them.
 * On firmware where the game's sandbox hides /data (13.60, fw_profiles.h unjail_for_data), the loader lends the game
 * the real root only until module_start returns, then gives the game its own root back so its saves work. From then
 * on stat() of /data/... fails inside the game, which would read as "every switch removed" (mvfg would fall back to
 * LSFG). So module_start takes a snapshot of every switch first, and fg_stat() answers from the live file system while
 * the DLL folder is visible and from that snapshot once it is not: the switches stay as they were at load (live
 * changes need /data visible). Everywhere /data stays visible, fg_stat() is plain stat(). The list holds every
 * /data/ps5-* switch the module reads (the FG_OFF_FLAG and LH_RAWCHECK_FLAG macros included) and every switch the
 * in-game menu shows (menu.inc: stats and the game patches' patch-*). fg_set() is the menu's write: the file system
 * while /data is visible, and the snapshot always, so a toggle after the restore still takes effect in this session
 * (it is kept on /data only while /data is visible; the game patches apply at the next launch, from /data). */
#include <sys/stat.h>
#include <unistd.h>
static const char *const k_fg_switches[] = {
    "/data/ps5-fg-capture",
    "/data/ps5-fg-flow100",
    "/data/ps5-fg-flow50",
    "/data/ps5-fg-flow75",
    "/data/ps5-fg-gate",
    "/data/ps5-fg-gens0",
    "/data/ps5-fg-gens1",
    "/data/ps5-fg-hdr",
    "/data/ps5-fg-hidegens",
    "/data/ps5-fg-hudalways",
    "/data/ps5-fg-lsfg",
    "/data/ps5-fg-lsfg-hdr",
    "/data/ps5-fg-lsfg-rawcheck",
    "/data/ps5-fg-nobarrier",
    "/data/ps5-fg-nocut",
    "/data/ps5-fg-nohudextra",
    "/data/ps5-fg-nohudmask",
    "/data/ps5-fg-nostale",
    "/data/ps5-fg-nosuspend",
    "/data/ps5-fg-off",
    "/data/ps5-fg-onecmd",
    "/data/ps5-fg-patch-120hz",
    "/data/ps5-fg-patch-closefix",
    "/data/ps5-fg-patch-fps-40",
    "/data/ps5-fg-patch-fps-full",
    "/data/ps5-fg-patch-fps-unlock",
    "/data/ps5-fg-patch-fpscounter",
    "/data/ps5-fg-patch-gpumem",
    "/data/ps5-fg-patch-noblur",
    "/data/ps5-fg-patch-pssr-off",
    "/data/ps5-fg-patch-skipintro",
    "/data/ps5-fg-sdr",
    "/data/ps5-fg-stats",
    "/data/ps5-fg-test-copy",
    "/data/ps5-fg-test-noresolve",
    "/data/ps5-fg-testpad",
    "/data/ps5-fg-x2",
    "/data/ps5-mv-calib",
    "/data/ps5-mv-capture",
};
static bool g_fgsw_snap[sizeof(k_fg_switches) / sizeof(k_fg_switches[0])];
static bool g_fgsw_snapped = false;

static void fg_switches_snapshot(void)
{
    struct stat st;
    for (size_t i = 0; i < sizeof(k_fg_switches) / sizeof(k_fg_switches[0]); i++)
        g_fgsw_snap[i] = stat(k_fg_switches[i], &st) == 0;
    g_fgsw_snapped = true;
}

static int fg_stat(const char *path, struct stat *st)
{
    if (!g_fgsw_snapped || stat(LSFG_FOLDER, st) == 0)
        return stat(path, st); /* /data visible: live */
    for (size_t i = 0; i < sizeof(k_fg_switches) / sizeof(k_fg_switches[0]); i++)
        if (strcmp(path, k_fg_switches[i]) == 0)
            return g_fgsw_snap[i] ? 0 : -1;
    return -1;
}

/* the menu's write: kept on /data while it is visible (as before), and in the snapshot either way */
static void fg_set(const char *path, bool on)
{
    struct stat st;
    if (!g_fgsw_snapped || stat(LSFG_FOLDER, &st) == 0) {
        if (on)
            (void)mkdir(path, 0777);
        else if (rmdir(path) != 0)
            (void)unlink(path); /* a file switch */
    }
    for (size_t i = 0; i < sizeof(k_fg_switches) / sizeof(k_fg_switches[0]); i++)
        if (strcmp(path, k_fg_switches[i]) == 0)
            g_fgsw_snap[i] = on;
}
