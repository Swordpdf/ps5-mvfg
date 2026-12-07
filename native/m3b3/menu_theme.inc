/* menu_theme.inc - the Menu settings theme editor: RIVIERA / RETRO / saved themes, persistence and the
 * style-specific pages. Included by menu.inc after the menu item definitions and menu_read_file. */
#pragma once

/* ---- menu themes (Menu settings page) ---- */
#define MT_USER_MAX 10
#define MT_LAY_VERSION 2 /* 1: canvas-relative positions; 2: screen-relative positions */
#define MT_DIR "/data/ps5-fg-menu-themes"
#define MT_ACTIVE "/data/ps5-fg-menu-theme.txt"
#define MT_LIST "/data/ps5-fg-menu-themes/list.txt"
struct mt_preset
{
    char name[20];
    char file[48];
    int16_t v[IT_COUNT]; /* -1: not set */
    int style;          /* 0 Riviera, 1 Retro neon */
};
static mt_preset g_mt[2 + MT_USER_MAX];
static volatile int g_mt_n = 2;     /* RIVIERA + RETRO + the players' own */
static volatile int g_mt_pick = 0;  /* the preset applied last (-1: custom) */
static volatile bool g_mt_custom = false;
static volatile int g_mt_style = 0; /* 0 Riviera, 1 Retro; stays Retro while its own colours are edited */
static volatile uint32_t g_mt_values = 0; /* bump on a theme change: the worker writes the active file */
static uint32_t g_mt_values_applied = 0;
static volatile uint32_t g_mt_save_req = 0, g_mt_save_done = 0;
static volatile uint32_t g_mt_delete_req = 0, g_mt_delete_done = 0;
static char g_mt_help[2][420];
static char g_mt_delete_help[240];
static int g_mt_help_i = 0;
static char g_mt_save_help[240] =
    "Writes these settings as MY THEME N in /data/ps5-fg-menu-themes/ and adds it to the Theme row.";

struct mt_key
{
    const char *key;
    int id;
};
static const mt_key MT_KEYS[] = {
    {"accent", IT_ACCENT},   {"nav", IT_NAV},       {"sel_l", IT_SEL_L},     {"sel_r", IT_SEL_R},
    {"foot_col", IT_FOOTCOL},
    {"body", IT_BODYCOL},    {"text", IT_TEXTCOL},  {"desc", IT_DESCCOL},    {"icons", IT_ICONS},
    {"header", IT_HEADER},   {"gradient", IT_GRADIENT}, {"r_border1", IT_R_BORDER1},
    {"r_border2", IT_R_BORDER2}, {"r_border3", IT_R_BORDER3}, {"r_body0", IT_R_BODY0},
    {"r_body1", IT_R_BODY1}, {"r_glow", IT_R_GLOW}, {"r_text", IT_R_TEXT},
    {"opt_size", IT_OPT_SIZE}, {"foot_size", IT_FOOT_SIZE}, {"head_size", IT_HEAD_SIZE}, {"desc_size", IT_DESC_SIZE},
    {"lay_anchor", IT_LAY_ANCHOR}, {"lay_x", IT_LAY_X}, {"lay_y", IT_LAY_Y}, {"lay_w", IT_LAY_W},
    {"lay_size", IT_LAY_SIZE}, {"lay_rows", IT_LAY_ROWS}, {"lay_row_h", IT_LAY_ROW_H}, {"lay_head_h", IT_LAY_HEAD_H},
    {"lay_strip_h", IT_LAY_STRIP_H}, {"lay_pad", IT_LAY_PAD},
    {"banner_title_align", IT_BANNER_TITLE_ALIGN}, {"banner_sub_align", IT_BANNER_SUB_ALIGN},
    {"banner_sub", IT_BANNER_SUB}, {"banner_design", IT_BANNER_DESIGN},
    {"banner_glow", IT_BANNER_GLOW}, {"banner_glow_col", IT_BANNER_GLOWCOL},
    {"banner_anim_title", IT_BANNER_ANIM_TITLE}, {"banner_anim_sub", IT_BANNER_ANIM_SUB},
    {"banner_anim_speed", IT_BANNER_ANIM_SPEED},
    {"banner_accent_anim", IT_BANNER_ACCENT_ANIM}, {"banner_accent_col", IT_BANNER_ACCENT_COLOUR},
    {"banner_tint", IT_BANNER_TINT}, {"banner_darken", IT_BANNER_DARKEN},
    {"sel_opacity", IT_SEL_OPACITY}, {"sel_glow", IT_SEL_GLOW}, {"sel_col", IT_SEL_COLOUR},
    {"sel_dir", IT_SEL_DIR}, {"sel_width", IT_SEL_WIDTH}, {"sel_bracket", IT_SEL_BRACKET},
    {"sel_corners", IT_SEL_CORNERS}, {"sel_anim", IT_SEL_ANIM}, {"sel_anim_speed", IT_SEL_ANIM_SPEED},
    {"sel_anim_strength", IT_SEL_ANIM_STRENGTH}, {"sel_glow_col", IT_SEL_GLOWCOL},
    {"sel_anim_col", IT_SEL_ANIM_COLOUR},
};
#define MT_NIDS ((int)(sizeof(MT_KEYS) / sizeof(MT_KEYS[0])))
static bool mt_color_id(int id)
{
    return (id >= IT_ACCENT && id <= IT_DESCCOL) || (id >= IT_R_BORDER1 && id <= IT_R_TEXT);
}

static void mt_defaults(int16_t *v)
{
    for (int i = 0; i < IT_COUNT; i++)
        v[i] = -1;
    v[IT_ACCENT] = 1;  /* cyan */
    v[IT_NAV] = 13;    /* black */
    v[IT_SEL_L] = 0;   /* blue */
    v[IT_SEL_R] = 15;  /* dark blue */
    v[IT_BODYCOL] = 13;
    v[IT_FOOTCOL] = 13; /* black */
    v[IT_TEXTCOL] = 11;
    v[IT_DESCCOL] = 13;
    v[IT_ICONS] = 0;   /* ON */
    v[IT_HEADER] = 0;  /* IMAGE */
    v[IT_GRADIENT] = MD_SEL_GRADIENT;
    v[IT_SEL_OPACITY] = 100;
    v[IT_SEL_GLOW] = 0;
    v[IT_SEL_GLOWCOL] = 0; /* ACCENT */
    v[IT_SEL_COLOUR] = 0; /* BLUE */
    v[IT_SEL_DIR] = MD_SEL_DIR_LR;
    v[IT_SEL_WIDTH] = 2;
    v[IT_SEL_BRACKET] = 35;
    v[IT_SEL_CORNERS] = MD_SEL_SQUARE;
    v[IT_SEL_ANIM] = MD_SEL_ANIM_RAINBOW;
    v[IT_SEL_ANIM_SPEED] = 50;
    v[IT_SEL_ANIM_STRENGTH] = 50;
    v[IT_SEL_ANIM_COLOUR] = 11; /* WHITE */
    v[IT_R_BORDER1] = 9;  /* magenta */
    v[IT_R_BORDER2] = 10; /* violet */
    v[IT_R_BORDER3] = 16; /* neon cyan */
    v[IT_R_BODY0] = 17;
    v[IT_R_BODY1] = 18;
    v[IT_R_GLOW] = 9;
    v[IT_R_TEXT] = 11;
    v[IT_OPT_SIZE] = 0;
    v[IT_FOOT_SIZE] = 0;
    v[IT_HEAD_SIZE] = 0;
    v[IT_DESC_SIZE] = 0;
    v[IT_LAY_ANCHOR] = MD_LAY_DEF_ANCHOR;
    v[IT_LAY_X] = MD_LAY_DEF_X;
    v[IT_LAY_Y] = MD_LAY_DEF_Y;
    v[IT_LAY_W] = MD_LAY_DEF_W;
    v[IT_LAY_SIZE] = MD_LAY_DEF_SIZE;
    v[IT_LAY_ROWS] = MD_LAY_DEF_ROWS;
    v[IT_LAY_ROW_H] = MD_LAY_DEF_ROW_H;
    v[IT_LAY_HEAD_H] = MD_LAY_DEF_HEAD_H;
    v[IT_LAY_STRIP_H] = MD_LAY_DEF_STRIP_H;
    v[IT_LAY_PAD] = MD_LAY_DEF_PAD;
    v[IT_BANNER_DESIGN] = MD_BANNER_PALM;
    v[IT_BANNER_TITLE_ALIGN] = 1; /* CENTER */
    v[IT_BANNER_SUB_ALIGN] = 1;   /* CENTER */
    v[IT_BANNER_SUB] = 0;         /* ON */
    v[IT_BANNER_GLOW] = 0;
    v[IT_BANNER_GLOWCOL] = 0;     /* ACCENT */
    v[IT_BANNER_ANIM_TITLE] = MD_ANIM_OFF;
    v[IT_BANNER_ANIM_SUB] = MD_ANIM_OFF;
    v[IT_BANNER_ANIM_SPEED] = 50;
    v[IT_BANNER_ACCENT_ANIM] = MD_ACCENT_OFF;
    v[IT_BANNER_ACCENT_COLOUR] = 0; /* ACCENT */
    v[IT_BANNER_TINT] = 0;        /* OFF */
    v[IT_BANNER_DARKEN] = 0;
}
static void mt_set_name(char *dst, size_t cap, const char *src, size_t len)
{
    size_t o = 0;
    bool space = true;
    for (size_t i = 0; i < len && src[i] && o + 1 < cap; i++)
    {
        char c = src[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.'))
            c = ' ';
        if (c == ' ' && space)
            continue;
        space = c == ' ';
        dst[o++] = c;
    }
    while (o && dst[o - 1] == ' ')
        o--;
    dst[o] = 0;
}
static void mt_apply_values(const int16_t *v)
{
    for (int i = 0; i < MT_NIDS; i++)
        if (v[MT_KEYS[i].id] >= 0)
            g_ival[MT_KEYS[i].id] = v[MT_KEYS[i].id];
}
static void mt_capture(int16_t *v)
{
    for (int i = 0; i < IT_COUNT; i++)
        v[i] = -1;
    for (int i = 0; i < MT_NIDS; i++)
        v[MT_KEYS[i].id] = (int16_t)g_ival[MT_KEYS[i].id];
}
static int mt_key_id(const char *k)
{
    for (int i = 0; i < MT_NIDS; i++)
        if (strcmp(k, MT_KEYS[i].key) == 0)
            return MT_KEYS[i].id;
    return -1;
}
/* parse a key=value file: theme settings, a name, and the active file's theme/custom/style keys */
static void mt_parse(const char *buf, int16_t *v, char *name, size_t ncap, int *custom, int *theme, int *style,
                     int *lay_version, bool *has_layout)
{
    char line[256];
    const char *p = buf;
    while (p && *p)
    {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n >= sizeof(line))
            n = sizeof(line) - 1;
        memcpy(line, p, n);
        line[n] = 0;
        p = e ? e + 1 : p + n;
        char *t = line;
        while (*t == ' ' || *t == '\t' || *t == '\r')
            t++;
        char *hash = strchr(t, '#');
        if (hash)
            *hash = 0;
        char *eq = strchr(t, '=');
        if (!*t || !eq)
            continue;
        *eq = 0;
        char *key = t, *val = eq + 1;
        while (*key && *key != ' ' && *key != '\t')
            key++;
        *key = 0;
        key = t;
        while (*val == ' ' || *val == '\t')
            val++;
        size_t vn = strlen(val);
        while (vn && (val[vn - 1] == ' ' || val[vn - 1] == '\t' || val[vn - 1] == '\r'))
            val[--vn] = 0;
        if (strcmp(key, "name") == 0)
        {
            if (name && ncap)
                mt_set_name(name, ncap, val, vn);
            continue;
        }
        if (strcmp(key, "custom") == 0)
        {
            if (custom)
                *custom = atoi(val) != 0;
            continue;
        }
        if (strcmp(key, "theme") == 0)
        {
            if (theme)
                *theme = atoi(val);
            continue;
        }
        if (strcmp(key, "style") == 0)
        {
            if (style)
                *style = atoi(val) != 0;
            continue;
        }
        if (strcmp(key, "lay_version") == 0)
        {
            if (lay_version)
                *lay_version = atoi(val);
            continue;
        }
        const int id = mt_key_id(key);
        if (id < 0)
            continue;
        if (id >= IT_LAY_ANCHOR && id <= IT_LAY_PAD && has_layout)
            *has_layout = true;
        int x = atoi(val);
        if (mt_color_id(id))
        {
            if (x < 0 || x >= MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_ICONS || id == IT_HEADER)
            x = x != 0;
        else if (id == IT_LAY_ANCHOR)
        {
            if (x < MD_ANCHOR_LEFT || x > MD_ANCHOR_RIGHT)
                continue;
        }
        else if (id == IT_LAY_ROWS)
        {
            if (x < MD_LAY_ROWS_MIN || x > MD_LAY_ROWS_MAX)
                continue;
        }
        else if (id == IT_LAY_SIZE)
        {
            if (x < MD_LAY_SIZE_SMALL || x > MD_LAY_SIZE_LARGE)
                continue;
        }
        else if (id >= IT_LAY_X && id <= IT_LAY_PAD)
        {
            int lo = 0, hi = MD_LAY_DIV;
            if (id == IT_LAY_X || id == IT_LAY_Y)
                lo = MD_LAY_POS_MIN, hi = MD_LAY_POS_MAX;
            else if (id == IT_LAY_W)
                lo = 200, hi = MD_LAY_W_MAX;
            else if (id == IT_LAY_ROW_H)
                lo = 20, hi = 100;
            else if (id == IT_LAY_HEAD_H)
                lo = 50, hi = 300;
            else if (id == IT_LAY_STRIP_H)
                lo = 15, hi = 120;
            else if (id == IT_LAY_PAD)
                lo = 5, hi = 100;
            if (x < lo || x > hi)
                continue;
        }
        else if (id == IT_BANNER_TITLE_ALIGN || id == IT_BANNER_SUB_ALIGN)
        {
            if (x < 0 || x > 2)
                continue;
        }
        else if (id == IT_BANNER_SUB)
        {
            if (x < 0 || x > 1)
                continue;
        }
        else if (id == IT_BANNER_GLOW || id == IT_BANNER_DARKEN || id == IT_BANNER_ANIM_SPEED)
        {
            if (x < 0 || x > 100)
                continue;
        }
        else if (id == IT_BANNER_TINT)
        {
            if (x < 0 || x > MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_BANNER_GLOWCOL)
        {
            if (x < 0 || x > MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_BANNER_ANIM_TITLE || id == IT_BANNER_ANIM_SUB)
        {
            if (x < 0 || x >= MD_ANIM_COUNT)
                continue;
        }
        else if (id == IT_BANNER_DESIGN)
        {
            if (x < 0 || x >= MD_BANNER_DESIGN_COUNT)
                continue;
        }
        else if (id == IT_BANNER_ACCENT_ANIM)
        {
            if (x < 0 || x >= MD_ACCENT_COUNT)
                continue;
        }
        else if (id == IT_BANNER_ACCENT_COLOUR)
        {
            if (x < 0 || x > MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_GRADIENT)
        {
            if (x < 0 || x >= MD_SEL_COUNT)
                continue;
        }
        else if (id == IT_SEL_DIR)
        {
            if (x < 0 || x >= MD_SEL_DIR_COUNT)
                continue;
        }
        else if (id == IT_SEL_CORNERS)
        {
            if (x < 0 || x >= MD_SEL_CORNER_COUNT)
                continue;
        }
        else if (id == IT_SEL_ANIM)
        {
            if (x < 0 || x >= MD_SEL_ANIM_COUNT)
                continue;
        }
        else if (id == IT_SEL_OPACITY || id == IT_SEL_GLOW || id == IT_SEL_ANIM_SPEED || id == IT_SEL_ANIM_STRENGTH)
        {
            if (x < 0 || x > 100)
                continue;
        }
        else if (id == IT_SEL_WIDTH)
        {
            if (x < 1 || x > 6)
                continue;
        }
        else if (id == IT_SEL_BRACKET)
        {
            if (x < 10 || x > 100)
                continue;
        }
        else if (id == IT_SEL_COLOUR)
        {
            if (x < 0 || x >= MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_SEL_GLOWCOL)
        {
            if (x < 0 || x > MD_COLOR_COUNT)
                continue;
        }
        else if (id == IT_SEL_ANIM_COLOUR)
        {
            if (x < 0 || x >= MD_COLOR_COUNT)
                continue;
        }
        else if (x < 0 || x > 3)
            continue;
        v[id] = (int16_t)x;
    }
}
static void mt_build_pages(void);

/* theme files from before screen-relative positions: convert the old canvas position once */
static void mt_migrate_layout(int16_t *v)
{
    const int a = v[IT_LAY_ANCHOR];
    const float w = (float)v[IT_LAY_W] / MD_LAY_DIV * MD_W;
    float x0 = (float)v[IT_LAY_X] / MD_LAY_DIV * MD_W;
    if (a == MD_ANCHOR_CENTER)
        x0 -= w * 0.5f;
    else if (a == MD_ANCHOR_RIGHT)
        x0 -= w;
    if (x0 < 0.f)
        x0 = 0.f;
    if (x0 > MD_W - w)
        x0 = MD_W - w;
    const float left = (float)MD_TX0 * MD_TILE + x0;
    const float top = (float)MD_TY0 * MD_TILE + (float)v[IT_LAY_Y] / MD_LAY_DIV * MD_LAY_H;
    int nx;
    if (a == MD_ANCHOR_LEFT)
        nx = (int)(left / MD_SCREEN_W * MD_LAY_DIV + 0.5f);
    else if (a == MD_ANCHOR_CENTER)
        nx = (int)((left + w * 0.5f) / MD_SCREEN_W * MD_LAY_DIV + 0.5f);
    else
        nx = (int)((left + w) / MD_SCREEN_W * MD_LAY_DIV + 0.5f);
    int ny = (int)(top / MD_SCREEN_H * MD_LAY_DIV + 0.5f);
    if (nx < MD_LAY_POS_MIN)
        nx = MD_LAY_POS_MIN;
    if (nx > MD_LAY_POS_MAX)
        nx = MD_LAY_POS_MAX;
    if (ny < MD_LAY_POS_MIN)
        ny = MD_LAY_POS_MIN;
    if (ny > MD_LAY_POS_MAX)
        ny = MD_LAY_POS_MAX;
    v[IT_LAY_X] = (int16_t)nx;
    v[IT_LAY_Y] = (int16_t)ny;
}

static void mt_load(void)
{
    g_mt_n = 2;
    memset(&g_mt[0], 0, sizeof(g_mt[0]));
    snprintf(g_mt[0].name, sizeof(g_mt[0].name), "RIVIERA");
    mt_defaults(g_mt[0].v);
    g_mt[0].style = 0;
    memset(&g_mt[1], 0, sizeof(g_mt[1]));
    snprintf(g_mt[1].name, sizeof(g_mt[1].name), "RETRO");
    mt_defaults(g_mt[1].v);
    g_mt[1].style = 1;

    /* the player's themes, from the manifest the save writes (the module cannot list a folder) */
    char list[2048];
    const ssize_t got = menu_read_file(MT_LIST, list, sizeof(list));
    char *next = nullptr;
    for (char *line = list; got > 0 && line && *line && g_mt_n < 2 + MT_USER_MAX; line = next)
    {
        next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        char *f = line;
        while (*f == ' ' || *f == '\t' || *f == '\r')
            f++;
        char *fe = f + strlen(f);
        while (fe > f && (fe[-1] == '\r' || fe[-1] == ' ' || fe[-1] == '\t'))
            *--fe = 0;
        if (!*f || *f == '#' || strchr(f, '/'))
            continue;
        char path[128], buf[4096];
        snprintf(path, sizeof(path), MT_DIR "/%s", f);
        if (menu_read_file(path, buf, sizeof(buf)) < 0)
            continue;
        mt_preset &p = g_mt[g_mt_n];
        memset(&p, 0, sizeof(p));
        snprintf(p.file, sizeof(p.file), "%s", f);
        mt_defaults(p.v);
        int custom = 0, theme = -1;
        int style = 0, lay_version = 0;
        bool has_layout = false;
        mt_parse(buf, p.v, p.name, sizeof(p.name), &custom, &theme, &style, &lay_version, &has_layout);
        if (has_layout && lay_version < MT_LAY_VERSION)
            mt_migrate_layout(p.v);
        p.style = style;
        if (!p.name[0])
            mt_set_name(p.name, sizeof(p.name), f, strlen(f));
        g_mt_n++;
    }

    /* the active settings */
    char abuf[4096];
    int16_t av[IT_COUNT];
    mt_defaults(av);
    char an[20] = "";
    int custom = 0, theme = -1, style = 0, lay_version = 0;
    bool has_layout = false;
    const ssize_t agot = menu_read_file(MT_ACTIVE, abuf, sizeof(abuf));
    if (agot >= 0)
        mt_parse(abuf, av, an, sizeof(an), &custom, &theme, &style, &lay_version, &has_layout);
    if (has_layout && lay_version < MT_LAY_VERSION)
        mt_migrate_layout(av);
    if (agot >= 0 && custom)
    {
        mt_apply_values(av);
        g_mt_pick = -1;
        g_mt_custom = true;
        g_mt_style = style;
    }
    else if (agot >= 0 && theme >= 0 && theme < g_mt_n)
    {
        mt_apply_values(g_mt[theme].v);
        g_mt_pick = theme;
        g_mt_custom = false;
        g_mt_style = g_mt[theme].style;
    }
    else if (agot >= 0)
    {
        mt_apply_values(av);
        g_mt_pick = -1;
        g_mt_custom = true;
        g_mt_style = style;
    }
    else
    {
        mt_apply_values(g_mt[0].v);
        g_mt_pick = 0;
        g_mt_custom = false;
        g_mt_style = 0;
    }
    g_ival[IT_THEME] = g_mt_custom ? g_mt_n : (g_mt_pick >= 0 ? g_mt_pick : 0);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "menu: theme %s, %d of yours from %s\n",
         g_mt_custom ? "CUSTOM" : g_mt_pick >= 0 && g_mt_pick < g_mt_n ? g_mt[g_mt_pick].name : "RIVIERA",
         g_mt_n - 2, got >= 0 ? MT_LIST : "nowhere (no themes yet)");
}
static void mt_write_active(void)
{
    char text[2048];
    int o = snprintf(text, sizeof(text),
                     "# ps5-mvfg menu theme - written by the menu\nname=%s\ntheme=%d\ncustom=%d\nstyle=%d\nlay_version=%d\n",
                     g_mt_custom ? "CUSTOM" : "PRESET", g_mt_custom ? -1 : g_mt_pick, g_mt_custom ? 1 : 0,
                     g_mt_style, MT_LAY_VERSION);
    for (int i = 0; i < MT_NIDS && o < (int)sizeof(text); i++)
        o += snprintf(text + o, sizeof(text) - (size_t)o, "%s=%d\n", MT_KEYS[i].key, g_ival[MT_KEYS[i].id]);
    const int fd = open(MT_ACTIVE, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0)
    {
        (void)!write(fd, text, (size_t)o);
        close(fd);
    }
}
static void mt_save(void)
{
    if (g_mt_n >= 2 + MT_USER_MAX)
    {
        snprintf(g_mt_save_help, sizeof(g_mt_save_help), "The Theme row is full (%d of yours): remove one from\n"
                                                        "/data/ps5-fg-menu-themes/ first.", MT_USER_MAX);
        return;
    }
    (void)mkdir(MT_DIR, 0777);
    int num = 0;
    char file[48], path[128];
    for (int k = 1; k < 100 && !num; k++)
    {
        snprintf(path, sizeof(path), MT_DIR "/my-theme-%d.txt", k);
        struct stat st;
        if (stat(path, &st) != 0)
            num = k;
    }
    snprintf(file, sizeof(file), "my-theme-%d.txt", num);
    snprintf(path, sizeof(path), MT_DIR "/%s", file);
    char text[2048];
    int o = snprintf(text, sizeof(text), "name=MY THEME %d\nstyle=%d\nlay_version=%d\n", num, g_mt_style, MT_LAY_VERSION);
    for (int i = 0; i < MT_NIDS && o < (int)sizeof(text); i++)
        o += snprintf(text + o, sizeof(text) - (size_t)o, "%s=%d\n", MT_KEYS[i].key, g_ival[MT_KEYS[i].id]);
    const int fd = num ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777) : -1;
    const bool ok = fd >= 0 && write(fd, text, (size_t)o) == (ssize_t)o;
    if (fd >= 0)
        close(fd);
    if (!ok)
    {
        snprintf(g_mt_save_help, sizeof(g_mt_save_help), "Could not write %s.\nIs /data writable?", path);
        return;
    }
    const int lf = open(MT_LIST, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (lf >= 0)
    {
        (void)!write(lf, file, strlen(file));
        (void)!write(lf, "\n", 1);
        close(lf);
    }
    mt_preset &p = g_mt[g_mt_n];
    memset(&p, 0, sizeof(p));
    snprintf(p.file, sizeof(p.file), "%s", file);
    snprintf(p.name, sizeof(p.name), "MY THEME %d", num);
    mt_capture(p.v);
    p.style = g_mt_style;
    g_mt_pick = g_mt_n;
    g_mt_custom = false;
    g_ival[IT_THEME] = g_mt_n;
    g_mt_n = g_mt_n + 1;
    g_mt_values++;
    snprintf(g_mt_save_help, sizeof(g_mt_save_help), "Saved as /data/ps5-fg-menu-themes/%s:\nthe Theme row has it as %s.",
             file, p.name);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "menu: theme saved %s (%s)\n", path, p.name);
}
static void mt_delete(void)
{
    if (g_mt_custom || g_mt_pick < 2 || g_mt_pick >= g_mt_n)
        return;

    const int k = g_mt_pick;
    char path[128];
    snprintf(path, sizeof(path), MT_DIR "/%s", g_mt[k].file);
    unlink(path);

    for (int i = k; i + 1 < g_mt_n; i++)
        g_mt[i] = g_mt[i + 1];
    g_mt_n = g_mt_n - 1;

    /* rewrite the manifest from the remaining user themes */
    const int fd = open(MT_LIST, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0)
    {
        for (int i = 2; i < g_mt_n; i++)
        {
            (void)!write(fd, g_mt[i].file, strlen(g_mt[i].file));
            (void)!write(fd, "\n", 1);
        }
        close(fd);
    }

    const int fallback = g_mt_style == 1 ? 1 : 0; /* RETRO or RIVIERA */
    mt_apply_values(g_mt[fallback].v);
    g_mt_pick = fallback;
    g_mt_custom = false;
    g_mt_style = g_mt[fallback].style;
    g_ival[IT_THEME] = fallback;
    g_mt_values++;
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "menu: theme deleted %s\n", path);
}

static md_theme mt_theme(void)
{
    md_theme t = md_theme_default();
    t.col[MD_ACCENT] = g_ival[IT_ACCENT];
    t.col[MD_NAV] = g_ival[IT_NAV];
    t.col[MD_FOOTCOL] = g_ival[IT_FOOTCOL];
    t.col[MD_SEL_L] = g_ival[IT_SEL_L];
    t.col[MD_SEL_R] = g_ival[IT_SEL_R];
    t.col[MD_BODY] = g_ival[IT_BODYCOL];
    t.col[MD_TEXT] = g_ival[IT_TEXTCOL];
    t.col[MD_DESC] = g_ival[IT_DESCCOL];
    t.retro[MD_R_BORDER1] = g_ival[IT_R_BORDER1];
    t.retro[MD_R_BORDER2] = g_ival[IT_R_BORDER2];
    t.retro[MD_R_BORDER3] = g_ival[IT_R_BORDER3];
    t.retro[MD_R_BODY0] = g_ival[IT_R_BODY0];
    t.retro[MD_R_BODY1] = g_ival[IT_R_BODY1];
    t.retro[MD_R_GLOW] = g_ival[IT_R_GLOW];
    t.retro[MD_R_TEXT] = g_ival[IT_R_TEXT];
    t.sel_style = g_ival[IT_GRADIENT];
    t.icons = g_ival[IT_ICONS] != 1;
    t.header = g_ival[IT_HEADER] == 0;
    t.style = g_mt_style;
    t.opt_scale = MD_TEXT_SCALES[g_ival[IT_OPT_SIZE] & 3];
    t.foot_scale = MD_FOOT_SCALES[g_ival[IT_FOOT_SIZE] & 3];
    t.head_scale = MD_TEXT_SCALES[g_ival[IT_HEAD_SIZE] & 3];
    t.desc_scale = MD_DESC_SCALES[g_ival[IT_DESC_SIZE] & 3];
    t.layout.anchor = g_ival[IT_LAY_ANCHOR];
    t.layout.x = (float)g_ival[IT_LAY_X] / MD_LAY_DIV;
    t.layout.y = (float)g_ival[IT_LAY_Y] / MD_LAY_DIV;
    t.layout.width = (float)g_ival[IT_LAY_W] / MD_LAY_DIV;
    t.layout.size = g_ival[IT_LAY_SIZE];
    t.layout.rows = g_ival[IT_LAY_ROWS];
    t.layout.row_h = (float)g_ival[IT_LAY_ROW_H] / MD_LAY_DIV;
    t.layout.header_h = (float)g_ival[IT_LAY_HEAD_H] / MD_LAY_DIV;
    t.layout.strip_h = (float)g_ival[IT_LAY_STRIP_H] / MD_LAY_DIV;
    t.layout.pad = (float)g_ival[IT_LAY_PAD] / MD_LAY_DIV;
    t.banner_design = g_ival[IT_BANNER_DESIGN];
    t.banner_title_align = g_ival[IT_BANNER_TITLE_ALIGN];
    t.banner_sub_align = g_ival[IT_BANNER_SUB_ALIGN];
    t.banner_subtitle = g_ival[IT_BANNER_SUB] == 0;
    t.banner_glow = g_ival[IT_BANNER_GLOW];
    t.banner_glow_col = g_ival[IT_BANNER_GLOWCOL];
    t.banner_anim_title = g_ival[IT_BANNER_ANIM_TITLE];
    t.banner_anim_sub = g_ival[IT_BANNER_ANIM_SUB];
    t.banner_anim_speed = g_ival[IT_BANNER_ANIM_SPEED];
    t.banner_accent_anim = g_ival[IT_BANNER_ACCENT_ANIM];
    t.banner_accent_col = g_ival[IT_BANNER_ACCENT_COLOUR];
    t.banner_tint = g_ival[IT_BANNER_TINT];
    t.banner_darken = g_ival[IT_BANNER_DARKEN];
    t.sel_opacity = g_ival[IT_SEL_OPACITY];
    t.sel_glow = g_ival[IT_SEL_GLOW];
    t.sel_glow_col = g_ival[IT_SEL_GLOWCOL];
    t.sel_col = g_ival[IT_SEL_COLOUR];
    t.sel_dir = g_ival[IT_SEL_DIR];
    t.sel_width = g_ival[IT_SEL_WIDTH];
    t.sel_bracket = g_ival[IT_SEL_BRACKET];
    t.sel_corners = g_ival[IT_SEL_CORNERS];
    t.sel_anim = g_ival[IT_SEL_ANIM];
    t.sel_anim_speed = g_ival[IT_SEL_ANIM_SPEED];
    t.sel_anim_strength = g_ival[IT_SEL_ANIM_STRENGTH];
    t.sel_anim_col = g_ival[IT_SEL_ANIM_COLOUR];
    return t;
}
static void mt_apply(int idx)
{
    if (idx < 0 || idx >= g_mt_n)
        return;
    mt_apply_values(g_mt[idx].v);
    g_mt_pick = idx;
    g_mt_custom = false;
    g_mt_style = g_mt[idx].style;
    g_ival[IT_THEME] = idx;
    g_mt_values++;
}
static void mt_mark_custom(void)
{
    if (!g_mt_custom)
        g_mt_custom = true;
    g_ival[IT_THEME] = g_mt_n;
    g_mt_values++;
}
/* the rows the layout page shows at once (Retro keeps its original fixed panel) */
static int mt_visible_rows(void)
{
    if (g_mt_style == 1)
        return 9;
    int rows = g_ival[IT_LAY_ROWS];
    if (rows < MD_LAY_ROWS_MIN)
        rows = MD_LAY_ROWS_MIN;
    if (rows > MD_LAY_ROWS_MAX)
        rows = MD_LAY_ROWS_MAX;
    return rows;
}
static void mt_layout_reset_positions(void)
{
    g_ival[IT_LAY_ANCHOR] = MD_LAY_DEF_ANCHOR;
    g_ival[IT_LAY_X] = MD_LAY_DEF_X;
    g_ival[IT_LAY_Y] = MD_LAY_DEF_Y;
    mt_mark_custom();
}
static void mt_layout_reset_sizes(void)
{
    g_ival[IT_LAY_W] = MD_LAY_DEF_W;
    g_ival[IT_LAY_SIZE] = MD_LAY_DEF_SIZE;
    g_ival[IT_LAY_ROWS] = MD_LAY_DEF_ROWS;
    g_ival[IT_LAY_ROW_H] = MD_LAY_DEF_ROW_H;
    g_ival[IT_LAY_HEAD_H] = MD_LAY_DEF_HEAD_H;
    g_ival[IT_LAY_STRIP_H] = MD_LAY_DEF_STRIP_H;
    g_ival[IT_LAY_PAD] = MD_LAY_DEF_PAD;
    mt_mark_custom();
}
static void mt_banner_reset(void)
{
    g_ival[IT_HEADER] = 0;
    g_ival[IT_BANNER_DESIGN] = MD_BANNER_PALM;
    g_ival[IT_BANNER_TITLE_ALIGN] = 1;
    g_ival[IT_BANNER_SUB_ALIGN] = 1;
    g_ival[IT_BANNER_SUB] = 0;
    g_ival[IT_BANNER_GLOW] = 0;
    g_ival[IT_BANNER_GLOWCOL] = 0;
    g_ival[IT_BANNER_ANIM_TITLE] = MD_ANIM_OFF;
    g_ival[IT_BANNER_ANIM_SUB] = MD_ANIM_OFF;
    g_ival[IT_BANNER_ANIM_SPEED] = 50;
    g_ival[IT_BANNER_ACCENT_ANIM] = MD_ACCENT_OFF;
    g_ival[IT_BANNER_ACCENT_COLOUR] = 0;
    g_ival[IT_BANNER_TINT] = 0;
    g_ival[IT_BANNER_DARKEN] = 0;
    mt_mark_custom();
}
static void mt_selector_reset(void)
{
    g_ival[IT_GRADIENT] = MD_SEL_GRADIENT;
    g_ival[IT_SEL_L] = 0;
    g_ival[IT_SEL_R] = 15;
    g_ival[IT_SEL_DIR] = MD_SEL_DIR_LR;
    g_ival[IT_SEL_WIDTH] = 2;
    g_ival[IT_SEL_BRACKET] = 35;
    g_ival[IT_SEL_CORNERS] = MD_SEL_SQUARE;
    g_ival[IT_SEL_ANIM] = MD_SEL_ANIM_RAINBOW;
    g_ival[IT_SEL_ANIM_SPEED] = 50;
    g_ival[IT_SEL_ANIM_STRENGTH] = 50;
    g_ival[IT_SEL_ANIM_COLOUR] = 11; /* WHITE */
    g_ival[IT_SEL_OPACITY] = 100;
    g_ival[IT_SEL_GLOW] = 0;
    g_ival[IT_SEL_GLOWCOL] = 0; /* ACCENT */
    g_ival[IT_SEL_COLOUR] = 0;  /* BLUE */
    mt_mark_custom();
}
static const char *mt_help(void)
{
    g_mt_help_i ^= 1;
    char *h = g_mt_help[g_mt_help_i];
    if (g_mt_custom)
        snprintf(h, sizeof(g_mt_help[0]),
                 "CUSTOM: your changes. Save as theme to keep them; Reset to Riviera goes back.");
    else if (g_mt_pick == 0)
        snprintf(h, sizeof(g_mt_help[0]),
                 "RIVIERA: the blue palm look, Priceup title and blue gradient selection.\nForged by oko.");
    else if (g_mt_pick == 1)
        snprintf(h, sizeof(g_mt_help[0]), "RETRO: the original v0.8 neon panel and DejaVu text.");
    else if (g_mt_pick > 1 && g_mt_pick < g_mt_n)
        snprintf(h, sizeof(g_mt_help[0]), "Yours, from /data/ps5-fg-menu-themes/%s.", g_mt[g_mt_pick].file);
    else
        snprintf(h, sizeof(g_mt_help[0]), "Left / right picks a theme.");
    return h;
}
static void mt_build_pages(void)
{
    const int tn = g_mt_n + (g_mt_custom ? 1 : 0);
    g_ival[IT_THEME] = g_mt_custom ? g_mt_n : (g_mt_pick >= 0 ? g_mt_pick : 0);
    const char *names[MD_MAX_VALS] = {};
    for (int k = 0; k < g_mt_n && k < MD_MAX_VALS - 1; k++)
        names[k] = g_mt[k].name;
    if (g_mt_custom && g_mt_n < MD_MAX_VALS)
        names[g_mt_n] = "CUSTOM";

    auto row = [](int page, int i, int id, int nvals, const char *const *vals, const char *help) {
        md_item it = MD_IT[id];
        it.nvals = nvals;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < nvals ? vals[j] : "";
        it.help = help ? help : "";
        g_md_rows[page][i] = it;
        g_md_rowid[page][i] = id;
    };
    const bool can_delete = !g_mt_custom && g_mt_pick >= 2 && g_mt_pick < g_mt_n;
    if (can_delete)
        snprintf(g_mt_delete_help, sizeof(g_mt_delete_help),
                 "Deletes %s from /data/ps5-fg-menu-themes/.\nThe Theme row falls back to %s.",
                 g_mt[g_mt_pick].name, g_mt_style == 1 ? "RETRO" : "RIVIERA");

    int r = 0;
    row(5, r++, IT_THEME, tn, names, mt_help());
    if (g_mt_style != 1)
        row(5, r++, IT_LAYOUT, 0, nullptr, MD_IT[IT_LAYOUT].help);
    if (g_mt_style == 1) /* Retro has no header image, selection gradient or icon toggle of its own */
    {
        row(5, r++, IT_COLOURS, 0, nullptr, MD_IT[IT_COLOURS].help);
        row(5, r++, IT_FONT_SIZE, 0, nullptr, MD_IT[IT_FONT_SIZE].help);
        row(5, r++, IT_THEME_SETTINGS, 0, nullptr, MD_IT[IT_THEME_SETTINGS].help);
        row(5, r, IT_RESET_THEME, 0, nullptr, "Restore the built-in Retro look.");
        g_md_rows[5][r].label = "Reset to Retro";
        g_md_rcount[5] = r + 1;
    }
    else
    {
        row(5, r++, IT_ICONS, 2, MD_IT[IT_ICONS].vals, MD_IT[IT_ICONS].help);
        row(5, r++, IT_BANNER_SETTINGS, 0, nullptr, MD_IT[IT_BANNER_SETTINGS].help);
        row(5, r++, IT_SELECTION, 0, nullptr, MD_IT[IT_SELECTION].help);
        row(5, r++, IT_COLOURS, 0, nullptr, MD_IT[IT_COLOURS].help);
        row(5, r++, IT_FONT_SIZE, 0, nullptr, MD_IT[IT_FONT_SIZE].help);
        row(5, r++, IT_THEME_SETTINGS, 0, nullptr, MD_IT[IT_THEME_SETTINGS].help);
        row(5, r, IT_RESET_THEME, 0, nullptr, "Restore the built-in Riviera look.");
        g_md_rows[5][r].label = "Reset to Riviera";
        g_md_rcount[5] = r + 1;
    }

    const char *cn[MD_MAX_VALS] = {};
    for (int k = 0; k < MD_COLOR_COUNT; k++)
        cn[k] = MD_COLORS[k].name;
    static const int ACOLS[] = {IT_ACCENT, IT_NAV, IT_BODYCOL, IT_FOOTCOL, IT_TEXTCOL, IT_DESCCOL};
    static const int RCOLS[] = {IT_R_BORDER1, IT_R_BORDER2, IT_R_BORDER3, IT_R_BODY0,
                                IT_R_BODY1,   IT_R_GLOW,    IT_R_TEXT};
    const int *cols = g_mt_style == 1 ? RCOLS : ACOLS;
    const int ncols = g_mt_style == 1 ? 5 : 6;
    for (int i = 0; i < ncols; i++)
        row(6, i, cols[i], MD_COLOR_COUNT, cn, MD_IT[cols[i]].help);
    g_md_rcount[6] = ncols;

    static const char *const SIZES[4] = {"DEFAULT", "SMALL", "MEDIUM", "LARGE"};
    static const char *const SIZES5[5] = {"DEFAULT", "SMALL", "MEDIUM", "LARGE", "CUSTOM"};
    int all_size = g_ival[IT_OPT_SIZE];
    if (g_ival[IT_FOOT_SIZE] != all_size || g_ival[IT_HEAD_SIZE] != all_size || g_ival[IT_DESC_SIZE] != all_size)
        all_size = 4;
    g_ival[IT_SIZE_PRESET] = all_size;
    row(7, 0, IT_SIZE_PRESET, 4, SIZES5, MD_IT[IT_SIZE_PRESET].help);
    g_md_rows[7][0].vals[4] = "CUSTOM";
    row(7, 1, IT_OPT_SIZE, 4, SIZES, MD_IT[IT_OPT_SIZE].help);
    row(7, 2, IT_FOOT_SIZE, 4, SIZES, MD_IT[IT_FOOT_SIZE].help);
    row(7, 3, IT_HEAD_SIZE, 4, SIZES, MD_IT[IT_HEAD_SIZE].help);
    row(7, 4, IT_DESC_SIZE, 4, SIZES, MD_IT[IT_DESC_SIZE].help);
    g_md_rcount[7] = 5;

    static const char *const ANCHORS[3] = {"LEFT", "CENTER", "RIGHT"};
    static const char *const MENU_SIZES[3] = {"SMALL", "MEDIUM", "LARGE"};
    row(8, 0, IT_LAY_ANCHOR, 3, ANCHORS, MD_IT[IT_LAY_ANCHOR].help);
    row(8, 1, IT_LAY_X, 0, nullptr, MD_IT[IT_LAY_X].help);
    row(8, 2, IT_LAY_Y, 0, nullptr, MD_IT[IT_LAY_Y].help);
    row(8, 3, IT_LAY_W, 0, nullptr, MD_IT[IT_LAY_W].help);
    row(8, 4, IT_LAY_SIZE, 3, MENU_SIZES, MD_IT[IT_LAY_SIZE].help);
    row(8, 5, IT_LAY_ROWS, 0, nullptr, MD_IT[IT_LAY_ROWS].help);
    row(8, 6, IT_LAY_ROW_H, 0, nullptr, MD_IT[IT_LAY_ROW_H].help);
    row(8, 7, IT_LAY_HEAD_H, 0, nullptr, MD_IT[IT_LAY_HEAD_H].help);
    row(8, 8, IT_LAY_STRIP_H, 0, nullptr, MD_IT[IT_LAY_STRIP_H].help);
    row(8, 9, IT_LAY_PAD, 0, nullptr, MD_IT[IT_LAY_PAD].help);
    row(8, 10, IT_LAY_RESET_POS, 0, nullptr, MD_IT[IT_LAY_RESET_POS].help);
    row(8, 11, IT_LAY_RESET_SIZE, 0, nullptr, MD_IT[IT_LAY_RESET_SIZE].help);
    g_md_rcount[8] = 12;

    /* page 8: save and delete the player's menu themes */
    g_md_rows[9][0] = g_md_rows[5][0];
    g_md_rowid[9][0] = IT_THEME;
    row(9, 1, IT_SAVE_THEME, 0, nullptr, g_mt_save_help);
    g_md_rows[9][1].label = "Save current as theme";
    if (can_delete)
        row(9, 2, IT_DELETE_THEME, 0, nullptr, g_mt_delete_help);
    else
    {
        row(9, 2, IT_DELETE_THEME, 0, nullptr, "Select one of your saved themes on the Theme row first.");
        g_md_rows[9][2].info = true;
    }
    g_md_rcount[9] = 3;

    /* page 10: the banner's own look */
    static const char *const ALIGN[3] = {"LEFT", "CENTER", "RIGHT"};
    static const char *const ONOFF[2] = {"ON", "OFF"};
    const char *tint_names[MD_MAX_VALS] = {};
    tint_names[0] = "OFF";
    for (int k = 0; k < MD_COLOR_COUNT && k + 1 < MD_MAX_VALS; k++)
        tint_names[k + 1] = MD_COLORS[k].name;
    const char *glow_names[MD_MAX_VALS] = {};
    glow_names[0] = "ACCENT";
    for (int k = 0; k < MD_COLOR_COUNT && k + 1 < MD_MAX_VALS; k++)
        glow_names[k + 1] = MD_COLORS[k].name;
    static const char *const ACCENT_DIRS[MD_ACCENT_COUNT] = {"LEFT→RIGHT", "RIGHT→LEFT", "OFF"};
    static const char *const DESIGNS[MD_BANNER_DESIGN_COUNT] = {"PALM", "VICE"};
    int bq = 0;
    row(10, bq++, IT_HEADER, 2, MD_IT[IT_HEADER].vals, MD_IT[IT_HEADER].help);
    if (g_ival[IT_HEADER] == 0)
        row(10, bq++, IT_BANNER_DESIGN, MD_BANNER_DESIGN_COUNT, DESIGNS, MD_IT[IT_BANNER_DESIGN].help);
    row(10, bq++, IT_BANNER_TITLE_ALIGN, 3, ALIGN, MD_IT[IT_BANNER_TITLE_ALIGN].help);
    row(10, bq++, IT_BANNER_SUB_ALIGN, 3, ALIGN, MD_IT[IT_BANNER_SUB_ALIGN].help);
    row(10, bq++, IT_BANNER_SUB, 2, ONOFF, MD_IT[IT_BANNER_SUB].help);
    row(10, bq++, IT_BANNER_GLOW, 0, nullptr, MD_IT[IT_BANNER_GLOW].help);
    row(10, bq++, IT_BANNER_GLOWCOL, MD_COLOR_COUNT + 1, glow_names, MD_IT[IT_BANNER_GLOWCOL].help);
    row(10, bq++, IT_BANNER_ANIM_TITLE, MD_ANIM_COUNT, MD_IT[IT_BANNER_ANIM_TITLE].vals,
        MD_IT[IT_BANNER_ANIM_TITLE].help);
    row(10, bq++, IT_BANNER_ANIM_SUB, MD_ANIM_COUNT, MD_IT[IT_BANNER_ANIM_SUB].vals,
        MD_IT[IT_BANNER_ANIM_SUB].help);
    if (g_ival[IT_BANNER_ANIM_TITLE] != MD_ANIM_OFF || g_ival[IT_BANNER_ANIM_SUB] != MD_ANIM_OFF)
        row(10, bq++, IT_BANNER_ANIM_SPEED, 0, nullptr, MD_IT[IT_BANNER_ANIM_SPEED].help);
    row(10, bq++, IT_BANNER_ACCENT_ANIM, MD_ACCENT_COUNT, ACCENT_DIRS, MD_IT[IT_BANNER_ACCENT_ANIM].help);
    if (g_ival[IT_BANNER_ACCENT_ANIM] != MD_ACCENT_OFF)
        row(10, bq++, IT_BANNER_ACCENT_COLOUR, MD_COLOR_COUNT + 1, glow_names,
            MD_IT[IT_BANNER_ACCENT_COLOUR].help);
    row(10, bq++, IT_BANNER_TINT, MD_COLOR_COUNT + 1, tint_names, MD_IT[IT_BANNER_TINT].help);
    row(10, bq++, IT_BANNER_DARKEN, 0, nullptr, MD_IT[IT_BANNER_DARKEN].help);
    row(10, bq++, IT_BANNER_RESET, 0, nullptr, MD_IT[IT_BANNER_RESET].help);
    g_md_rcount[10] = bq;

    /* page 11: the selector's fill, edges, border or animation */
    static const char *const STYLES[MD_SEL_COUNT] = {"GRADIENT", "SOLID", "EDGES", "BORDER", "ANIMATED"};
    static const char *const DIRS[MD_SEL_DIR_COUNT] = {"LEFT→RIGHT", "RIGHT→LEFT", "TOP→BOTTOM"};
    static const char *const ANIMS[MD_SEL_ANIM_COUNT] = {"RAINBOW", "SWEEP", "FLOW", "WAVE", "SPARKLE", "LAVA LAMP"};
    static const char *const CORNERS[MD_SEL_CORNER_COUNT] = {"SQUARE", "ROUNDED"};
    const int style = g_ival[IT_GRADIENT] >= 0 && g_ival[IT_GRADIENT] < MD_SEL_COUNT ? g_ival[IT_GRADIENT]
                                                                                    : MD_SEL_GRADIENT;
    const int anim = g_ival[IT_SEL_ANIM] >= 0 && g_ival[IT_SEL_ANIM] < MD_SEL_ANIM_COUNT ? g_ival[IT_SEL_ANIM]
                                                                                        : MD_SEL_ANIM_RAINBOW;
    int q = 0;
    row(11, q++, IT_GRADIENT, MD_SEL_COUNT, STYLES, MD_IT[IT_GRADIENT].help);
    if (style == MD_SEL_GRADIENT)
    {
        row(11, q++, IT_SEL_L, MD_COLOR_COUNT, cn, MD_IT[IT_SEL_L].help);
        row(11, q++, IT_SEL_R, MD_COLOR_COUNT, cn, MD_IT[IT_SEL_R].help);
        row(11, q++, IT_SEL_DIR, MD_SEL_DIR_COUNT, DIRS, MD_IT[IT_SEL_DIR].help);
    }
    else if (style == MD_SEL_EDGES)
    {
        row(11, q++, IT_SEL_WIDTH, 0, nullptr, MD_IT[IT_SEL_WIDTH].help);
        row(11, q++, IT_SEL_BRACKET, 0, nullptr, MD_IT[IT_SEL_BRACKET].help);
    }
    else if (style == MD_SEL_BORDER)
    {
        row(11, q++, IT_SEL_WIDTH, 0, nullptr, MD_IT[IT_SEL_WIDTH].help);
        row(11, q++, IT_SEL_CORNERS, MD_SEL_CORNER_COUNT, CORNERS, MD_IT[IT_SEL_CORNERS].help);
    }
    else if (style == MD_SEL_ANIMATED)
    {
        row(11, q++, IT_SEL_ANIM, MD_SEL_ANIM_COUNT, ANIMS, MD_IT[IT_SEL_ANIM].help);
        row(11, q++, IT_SEL_ANIM_SPEED, 0, nullptr, MD_IT[IT_SEL_ANIM_SPEED].help);
        if (anim != MD_SEL_ANIM_RAINBOW)
        {
            row(11, q++, IT_SEL_ANIM_STRENGTH, 0, nullptr, MD_IT[IT_SEL_ANIM_STRENGTH].help);
            row(11, q++, IT_SEL_ANIM_COLOUR, MD_COLOR_COUNT, cn, MD_IT[IT_SEL_ANIM_COLOUR].help);
        }
    }
    row(11, q++, IT_SEL_OPACITY, 0, nullptr, MD_IT[IT_SEL_OPACITY].help);
    row(11, q++, IT_SEL_GLOW, 0, nullptr, MD_IT[IT_SEL_GLOW].help);
    row(11, q++, IT_SEL_GLOWCOL, MD_COLOR_COUNT + 1, glow_names, MD_IT[IT_SEL_GLOWCOL].help);
    if (style != MD_SEL_GRADIENT && !(style == MD_SEL_ANIMATED && anim == MD_SEL_ANIM_RAINBOW))
        row(11, q++, IT_SEL_COLOUR, MD_COLOR_COUNT, cn, MD_IT[IT_SEL_COLOUR].help);
    row(11, q++, IT_SEL_RESET, 0, nullptr, MD_IT[IT_SEL_RESET].help);
    g_md_rcount[11] = q;
}
