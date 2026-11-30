/* config.inc (included by ps5fg.c) - opt-in runtime configuration from /data/ps5-fg/config.ini.
 *
 * Non-destructive by design:
 *  - Creates a commented-out sample /data/ps5-fg/config.ini on first run if absent.
 *  - Only modifies /data/ps5-fg-* flag directories for keys explicitly uncommented in config.ini,
 *    so manually created user flags always survive unless overridden.
 *  - Only overrides fw_profiles.h / -D knobs (nbuf, mod_mem_type) when explicitly set in config.ini.
 *  - Never guesses Base PS5 vs PS5 Pro from payload-side dms.
 */
#include <ctype.h>
#include <sys/stat.h>

#define CFG_DIR "/data/ps5-fg"
#define CFG_PATH "/data/ps5-fg/config.ini"

enum {
    CFG_ENG_UNSET = 0,
    CFG_ENG_MVFG_ONLY = 1,
    CFG_ENG_MVFG = 2,
    CFG_ENG_LSFG = 3,
};

enum {
    CFG_FPS_NONE = 0,
    CFG_FPS_40 = 1,
    CFG_FPS_FULL = 2,
};

struct fg_config {
    int engine;
    int pssr_off;             /* 1 = patch live PSSR stub early (default), 0 = disabled */
    int game_arena_shrink_mb; /* 0 = off (default), or 1..2048 MiB */
    int fps_patch;            /* CFG_FPS_* */
    int close_fix;            /* 0/1 */
    int gens;                 /* -1 unset, 0, 1, 2 */
    int x2;                   /* 0/1 */
    int hdr;                  /* -1 auto, 0 sdr, 1 hdr */
    int hud_mask;             /* 1/0 */
    int stale_detect;         /* 1/0 */
    int cut_detect;           /* 1/0 */
    int nosuspend;            /* 0/1 */
    int nobarrier;            /* 0/1 */
    int flow_scale;           /* 50, 75, 100 */
    int gate;                 /* 0/1 */
    int onecmd;               /* 0/1 */
    int hide_gens;            /* 0/1 */
    int fg_off;               /* 0/1 */
    int nbuf;                 /* -1 unset (use fw row / -DNBUF), or 0..4 */
    int mod_mem_type;         /* -1 unset (use fw row / -DMOD_MEM_TYPE), or 0..15 */
    int control_mode;         /* 0/1 */

    /* bitmask of keys explicitly present in config.ini */
    int set_engine, set_gens, set_x2, set_hdr, set_hud_mask, set_stale, set_cut;
    int set_nosuspend, set_nobarrier, set_flow, set_gate, set_onecmd, set_hide_gens, set_fg_off;
};

static struct fg_config g_cfg;

static void cfg_defaults(struct fg_config *c) {
    memset(c, 0, sizeof(*c));
    c->engine = CFG_ENG_UNSET;
    c->pssr_off = 1;
    c->game_arena_shrink_mb = 0;
    c->fps_patch = CFG_FPS_NONE;
    c->gens = -1;
    c->hdr = -1;
    c->hud_mask = 1;
    c->stale_detect = 1;
    c->cut_detect = 1;
    c->flow_scale = 50;
    c->nbuf = -1;
    c->mod_mem_type = -1;
}

static char *cfg_trim(char *s) {
    while (*s && isspace((unsigned char)*s))
        s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1]))
        s[--n] = '\0';
    return s;
}

static int cfg_ieq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int cfg_parse_bool(const char *v, int def) {
    if (cfg_ieq(v, "1") || cfg_ieq(v, "true") || cfg_ieq(v, "yes") || cfg_ieq(v, "on"))
        return 1;
    if (cfg_ieq(v, "0") || cfg_ieq(v, "false") || cfg_ieq(v, "no") || cfg_ieq(v, "off"))
        return 0;
    return def;
}

static int cfg_parse_int(const char *v, int def) {
    char *end = NULL;
    long x = strtol(v, &end, 10);
    if (!v[0] || !end || *end != '\0')
        return def;
    return (int)x;
}

static void cfg_write_default_ini(void) {
    (void)mkdir(CFG_DIR, 0777);
    struct stat st;
    if (stat(CFG_PATH, &st) == 0)
        return;
    static const char k_default_ini[] =
        "# ps5-fg optional configuration (/data/ps5-fg/config.ini)\n"
        "# Uncomment only the options you want to override. Commented options leave existing\n"
        "# /data/ps5-fg-* flag directories and firmware profile defaults untouched.\n"
        "\n"
        "# engine = mvfg_only | mvfg | lsfg\n"
        "# pssr_off = 1                  # 1 = patch live PSSR stub early (+0x8f67550), 0 = refuse live stub\n"
        "# game_arena_shrink_mb = 1024   # Base PS5: shrink 6236 MiB GPU pool at launch (0..2048)\n"
        "# fps_patch = none              # none | 40 | full (in-memory PPSA38500 01.002.001 FPS patch)\n"
        "# close_fix = 0                 # 1 = apply clean-close patch at +0x65742c0\n"
        "# gens = 1                      # 0 | 1 | 2\n"
        "# x2 = 0                        # 1 = force 1 gen at 120 Hz\n"
        "# hdr = auto                    # auto | on | off\n"
        "# hud_mask = 1                  # 0 = disable HUD mask\n"
        "# stale_detect = 1              # 0 = disable menu/stale detection\n"
        "# cut_detect = 1                # 0 = disable camera cut detection\n"
        "# nosuspend = 0\n"
        "# nobarrier = 0\n"
        "# flow_scale = 50               # 50 | 75 | 100\n"
        "# gate = 0\n"
        "# onecmd = 0\n"
        "# hide_gens = 0\n"
        "# fg_off = 0\n"
        "# nbuf = 4                      # 0..4 (overrides firmware row / -DNBUF)\n"
        "# mod_mem_type = 12             # 0..15 (overrides firmware row / -DMOD_MEM_TYPE)\n"
        "# control_mode = 0              # 1 = hook & log allocations only, do not load module\n";
    const int fd = open(CFG_PATH, O_WRONLY | O_CREAT | O_EXCL, 0777);
    if (fd >= 0) {
        (void)write(fd, k_default_ini, sizeof(k_default_ini) - 1);
        close(fd);
        out("config: created sample %s (all options commented out)\n", CFG_PATH);
    }
}

static void cfg_parse_file(struct fg_config *c) {
    const int fd = open(CFG_PATH, O_RDONLY);
    if (fd < 0)
        return;
    char raw[8192];
    ssize_t total = 0, r;
    while (total < (ssize_t)sizeof(raw) - 1 &&
           (r = read(fd, raw + total, sizeof(raw) - 1 - (size_t)total)) > 0)
        total += r;
    close(fd);
    raw[total] = '\0';

    char *p = raw;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl)
            *nl = '\0';
        char *hash = strchr(p, '#');
        if (hash)
            *hash = '\0';
        char *semi = strchr(p, ';');
        if (semi)
            *semi = '\0';
        char *eq = strchr(p, '=');
        if (eq) {
            *eq = '\0';
            char *k = cfg_trim(p);
            char *v = cfg_trim(eq + 1);
            if (cfg_ieq(k, "engine")) {
                if (cfg_ieq(v, "mvfg_only") || cfg_ieq(v, "mvfg-only")) { c->engine = CFG_ENG_MVFG_ONLY; c->set_engine = 1; }
                else if (cfg_ieq(v, "mvfg")) { c->engine = CFG_ENG_MVFG; c->set_engine = 1; }
                else if (cfg_ieq(v, "lsfg")) { c->engine = CFG_ENG_LSFG; c->set_engine = 1; }
            } else if (cfg_ieq(k, "pssr_off")) {
                c->pssr_off = cfg_parse_bool(v, 1);
            } else if (cfg_ieq(k, "game_arena_shrink_mb")) {
                int s = cfg_parse_int(v, 0);
                if (s < 0) s = 0;
                if (s > 2048) s = 2048;
                c->game_arena_shrink_mb = s;
            } else if (cfg_ieq(k, "fps_patch")) {
                if (cfg_ieq(v, "40")) c->fps_patch = CFG_FPS_40;
                else if (cfg_ieq(v, "full")) c->fps_patch = CFG_FPS_FULL;
                else c->fps_patch = CFG_FPS_NONE;
            } else if (cfg_ieq(k, "close_fix")) {
                c->close_fix = cfg_parse_bool(v, 0);
            } else if (cfg_ieq(k, "gens")) {
                const int g = cfg_parse_int(v, -1);
                if (g >= 0 && g <= 2) { c->gens = g; c->set_gens = 1; }
            } else if (cfg_ieq(k, "x2")) {
                c->x2 = cfg_parse_bool(v, 0); c->set_x2 = 1;
            } else if (cfg_ieq(k, "hdr")) {
                c->hdr = cfg_ieq(v, "auto") ? -1 : cfg_parse_bool(v, -1); c->set_hdr = 1;
            } else if (cfg_ieq(k, "hud_mask")) {
                c->hud_mask = cfg_parse_bool(v, 1); c->set_hud_mask = 1;
            } else if (cfg_ieq(k, "stale_detect")) {
                c->stale_detect = cfg_parse_bool(v, 1); c->set_stale = 1;
            } else if (cfg_ieq(k, "cut_detect")) {
                c->cut_detect = cfg_parse_bool(v, 1); c->set_cut = 1;
            } else if (cfg_ieq(k, "nosuspend")) {
                c->nosuspend = cfg_parse_bool(v, 0); c->set_nosuspend = 1;
            } else if (cfg_ieq(k, "nobarrier")) {
                c->nobarrier = cfg_parse_bool(v, 0); c->set_nobarrier = 1;
            } else if (cfg_ieq(k, "flow_scale")) {
                const int fs = cfg_parse_int(v, 50);
                c->flow_scale = (fs == 100 || fs == 75) ? fs : 50; c->set_flow = 1;
            } else if (cfg_ieq(k, "gate")) {
                c->gate = cfg_parse_bool(v, 0); c->set_gate = 1;
            } else if (cfg_ieq(k, "onecmd")) {
                c->onecmd = cfg_parse_bool(v, 0); c->set_onecmd = 1;
            } else if (cfg_ieq(k, "hide_gens")) {
                c->hide_gens = cfg_parse_bool(v, 0); c->set_hide_gens = 1;
            } else if (cfg_ieq(k, "fg_off")) {
                c->fg_off = cfg_parse_bool(v, 0); c->set_fg_off = 1;
            } else if (cfg_ieq(k, "nbuf")) {
                const int nb = cfg_parse_int(v, -1);
                if (nb >= 0 && nb <= 4) c->nbuf = nb;
            } else if (cfg_ieq(k, "mod_mem_type")) {
                const int mt = cfg_parse_int(v, -1);
                if (mt >= 0 && mt <= 15) c->mod_mem_type = mt;
            } else if (cfg_ieq(k, "control_mode")) {
                c->control_mode = cfg_parse_bool(v, 0);
            }
        }
        if (!nl)
            break;
        p = nl + 1;
    }
}

static void sync_flag_dir(const char *path, int enable) {
    if (enable) {
        (void)mkdir(path, 0777);
    } else {
        (void)rmdir(path);
        (void)unlink(path);
    }
}

static void config_load_and_apply(void) {
    cfg_defaults(&g_cfg);
    cfg_write_default_ini();
    cfg_parse_file(&g_cfg);

    /* Only sync flag directories for keys explicitly present in config.ini */
    if (g_cfg.set_engine) {
#if !ONE_60
        sync_flag_dir("/data/ps5-fg-mvfgonly", g_cfg.engine == CFG_ENG_MVFG_ONLY);
        sync_flag_dir("/data/ps5-fg-force-lsfg", g_cfg.engine == CFG_ENG_LSFG);
        sync_flag_dir("/data/ps5-fg-mvfg", g_cfg.engine == CFG_ENG_MVFG_ONLY || g_cfg.engine == CFG_ENG_MVFG);
#endif
    }
    if (g_cfg.set_gens) {
        sync_flag_dir("/data/ps5-fg-gens0", g_cfg.gens == 0);
        sync_flag_dir("/data/ps5-fg-gens1", g_cfg.gens == 1);
    }
    if (g_cfg.set_x2) sync_flag_dir("/data/ps5-fg-x2", g_cfg.x2 != 0);
    if (g_cfg.set_hdr) {
        sync_flag_dir("/data/ps5-fg-hdr", g_cfg.hdr == 1);
        sync_flag_dir("/data/ps5-fg-sdr", g_cfg.hdr == 0);
    }
    if (g_cfg.set_hud_mask) sync_flag_dir("/data/ps5-fg-nohudmask", g_cfg.hud_mask == 0);
    if (g_cfg.set_stale) sync_flag_dir("/data/ps5-fg-nostale", g_cfg.stale_detect == 0);
    if (g_cfg.set_cut) sync_flag_dir("/data/ps5-fg-nocut", g_cfg.cut_detect == 0);
    if (g_cfg.set_nosuspend) sync_flag_dir("/data/ps5-fg-nosuspend", g_cfg.nosuspend != 0);
    if (g_cfg.set_nobarrier) sync_flag_dir("/data/ps5-fg-nobarrier", g_cfg.nobarrier != 0);
    if (g_cfg.set_flow) {
        sync_flag_dir("/data/ps5-fg-flow50", g_cfg.flow_scale == 50);
        sync_flag_dir("/data/ps5-fg-flow75", g_cfg.flow_scale == 75);
        sync_flag_dir("/data/ps5-fg-flow100", g_cfg.flow_scale == 100);
    }
    if (g_cfg.set_gate) sync_flag_dir("/data/ps5-fg-gate", g_cfg.gate != 0);
    if (g_cfg.set_onecmd) sync_flag_dir("/data/ps5-fg-onecmd", g_cfg.onecmd != 0);
    if (g_cfg.set_hide_gens) sync_flag_dir("/data/ps5-fg-hidegens", g_cfg.hide_gens != 0);
    if (g_cfg.set_fg_off) sync_flag_dir("/data/ps5-fg-off", g_cfg.fg_off != 0);

    out("config: pssr_off=%d, arena_shrink=%d MiB, fps_patch=%s, close_fix=%d, control_mode=%d\n",
        g_cfg.pssr_off, g_cfg.game_arena_shrink_mb,
        g_cfg.fps_patch == CFG_FPS_40 ? "40" : (g_cfg.fps_patch == CFG_FPS_FULL ? "full" : "none"),
        g_cfg.close_fix, g_cfg.control_mode);
}

/* M2INJ_CONFIG getters referenced by part_m2inj.c; return sentinel when unset so fw row / -D knobs win. */
int m2inj_cfg_nbuf(void) { return g_cfg.control_mode ? 0 : g_cfg.nbuf; }
int m2inj_cfg_mod_mem_type(void) { return g_cfg.mod_mem_type; }
int m2inj_cfg_no_late_alloc(void) { return g_cfg.control_mode ? 1 : 0; }
