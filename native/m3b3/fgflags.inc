/* fgflags.inc (included by lsfg_test.cpp) - the /data/ps5-fg-* switches as the module sees them.
 * On firmware where the game's sandbox hides /data (13.60, fw_profiles.h unjail_for_data), the loader lends the game
 * the real root only until module_start returns, then gives the game its own root back so its saves work. From then
 * on stat() of /data/... fails inside the game, which would read as "every switch removed" (mvfg would fall back to
 * LSFG). So module_start takes a snapshot of every switch first, and fg_stat() answers from the live file system while
 * the DLL folder is visible and from that snapshot once it is not: the switches stay as they were at load (live
 * changes need /data visible). Everywhere /data stays visible, fg_stat() is plain stat(). The list holds every
 * /data/ps5-* switch the module reads (the FG_OFF_FLAG and LH_RAWCHECK_FLAG macros included). */
#include <sys/stat.h>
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
    "/data/ps5-fg-sdr",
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
