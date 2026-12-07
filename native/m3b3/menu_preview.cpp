/* menu_preview.cpp - run the in-game menu's console code (menu_draw.h) on a PC: one frame in the display buffers'
 * layout (3840 x 2176, 64KB_R_X tiles) through md_render + md_convert + md_copy_frame, as show() does on the console.
 * menu_preview.py builds and drives it (PNG in, PNG out, SDR and HDR).
 *   menu_preview <sel> <hdr 0|1> <values, one digit an item in IT_* order> <frame-in.raw> <frame-out.raw> [page 0-11]
 *                [output the game runs at: 0 1440p, 1 4K; default: the Output row's value]
 *                [the render the game launched with: 0 1440p, 1 1080p, -1 no Render resolution row; default 0]
 *                [style: 0 Riviera, 1 Retro]
 * Pages: 0 main, 1 tuning, 2 game patches, 3 your XML patches, 4 upscaling, 5 Menu settings, 6 Colours,
 * 7 Font size, 8 Layout and Size, 9 Manage themes, 10 Banner, 11 Selector. The Preset row lists the built-in presets and
 * a sample of the players' own; its digit past them shows CUSTOM.
 * The raw frames are linear (row-major) 3840 x 2176 texels of 4 bytes, in the display format. */
#include <chrono>
#include <stdlib.h>

#include "menu_draw.h"

#define FW 3840u
#define FH 2176u

/* page 3's rows as menu.inc's mx_build_rows makes them, from a sample list */
static void xml_samples(bool empty)
{
    static const char *const ONOFF[4] = {"OFF", "ON", "", ""};
    static const char *const NA[4] = {"UNAVAILABLE", "", "", ""};
    static const char *const NONE[4] = {"", "", "", ""};
    int r = 0;
    auto row = [&](const char *icon, int icon_id, const char *label, int n, const char *const *vals, const char *help,
                   bool info) {
        md_item &it = g_md_xitems[r++];
        it.icon = icon, it.label = label, it.icon_id = icon_id, it.nvals = n, it.help = help, it.info = info;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = j < 4 ? vals[j] : "";
    };
    if (empty)
        row("◈", MDI_FILE_CODE, "No XML patches found", 0, NONE,
            "Put .xml files in /data/ps5-fg-patches/ (or use the PS\nPatch System's file), then launch the game again.",
            true);
    else
    {
        row("◈", MDI_FILE_CODE, "AP8 - Native 60 - PSSR 35% - 432p output target", 2, ONOFF,
            "From xml_prospero/PPSA38500.xml.\nApplied at this launch.", false);
        row("◈", MDI_FILE_CODE, "Full refresh (60 Hz: 60 cap, 120 Hz: uncapped)", 2, ONOFF,
            "Untested. Flip rate 0 instead of 1: caps at the screen...\nSwitched on: applies at the next launch.", false);
        row("◈", MDI_FILE_CODE, "PSSR off", 2, ONOFF,
            "From xml_prospero/PPSA38500.xml.\nNot applied at this launch: line 1 (0x9367550) would ...", false);
        row("◈", MDI_FILE_CODE, "Old camera distance", 1, NA,
            "From ps5-fg-patches/camera.xml.\nCannot be used: made for version 01.000.000 (this is ...", false);
        row("◈", MDI_FILE_CODE, "Brighter nights", 2, ONOFF, "Lifts the night ambient a little.\nOff. ON applies it at the next launch.",
            false);
        row("◈", MDI_FILE_CODE, "Motion blur off", 2, ONOFF,
            "From xml_prospero/PPSA38500.xml.\nNot applied at this launch: line 1 (0x4467792) overlaps...", false);
        row("↻", MDI_ARROW_RIGHT, "More patches", 0, NONE, "The next patches in the list.\nCircle goes back.", false);
    }
    g_md_xcount = r;
}
/* pages 0-2 as menu.inc's menu_refresh builds them, with sample presets */
static void page_samples(const int *v, bool hdr, int out_now, int render_top)
{
    md_state s = {};
    for (int id = 0; id < IT_COUNT; id++)
        s.v[id] = v[id];
    s.hdr = hdr;
    static const char *const NAMES[] = {"AUTO", "QUALITY", "PERFORMANCE", "NIGHT DRIVE", "CUSTOM"};
    s.npresets = 4;
    for (int k = 0; k < 5; k++)
        s.preset_names[k] = NAMES[k];
    static const char *const HELP[] = {
        "Recommended for this PS5 Pro and its 120 Hz screen:\nSets 40→120 · MOTION · sharp LOW · blur OFF",
        "The best picture: MOTION, sharper, the cinema grade:\nSets 40→120 · MOTION · sharp MED · color CINEMA · blur OFF",
        "The most GPU headroom: FSR3, no sharpening:\nSets 40→120 · FSR3 · sharp OFF · blur OFF",
        "Yours, from /data/ps5-fg-presets/night-drive.txt:\nSets FSR3 · sharp MED · color CINEMA",
        "Your own mix. Left / right picks a preset (presets\nleave the overlay, skip intro and XML patches alone)."};
    const int p = v[IT_PRESET] >= 0 && v[IT_PRESET] <= 4 ? v[IT_PRESET] : 4;
    s.preset_help = HELP[p];
    s.save_help = "Saves these settings as a .txt file in /data/ps5-fg-\npresets/: it joins the Preset row. Share it with others.";
    s.out_now = out_now >= 0 ? out_now : v[IT_OUTPUT];
    s.render_top = render_top;
    s.pro = getenv("MD_PRO") != nullptr;         /* MD_PRO=1: a PS5 Pro (the Upscaling page's first row) */
    s.pro_taa = getenv("MD_PRO_TAA") != nullptr; /* MD_PRO_TAA=1: launched in the Pro's TAA mode */
    s.render_off = v[IT_UPSCALER] != UPS_TAA; /* the Render resolution row greyed while the Upscaler is OFF */
    s.out_off = v[IT_UPSCALER] != UPS_TAA; /* the Output row greyed while the Upscaler is OFF */
    s.ups_stuck = false;
    /* the Upscaling rows' live help (menu.inc menu_ups_helps builds it from the sizes running now): samples */
    if (v[IT_UPSCALER] == UPS_TAA)
    {
        /* "Now:" follows the Render and Output rows' values */
        static const char *const RENDER[3] = {"2560x1440", "1920x1080", "1280x720"};
        static char ups[128], ren[128];
        const char *r = RENDER[v[IT_RENDER] >= 0 && v[IT_RENDER] <= 2 ? v[IT_RENDER] : 1];
        const char *o = v[IT_OUTPUT] == 1 ? "3840x2160" : "2560x1440";
        snprintf(ups, sizeof(ups), "The game’s own TAA upscales from the render below.\nNow: %s → %s.", r, o);
        snprintf(ren, sizeof(ren), "Below the output: more fps, a softer picture.\nNow: %s → %s.", r, o);
        s.ups_help = ups;
        s.render_help = ren;
    }
    else if (v[IT_UPSCALER] == UPS_OFF)
    {
        s.ups_help = "The game’s upscaler as shipped, nothing changed in it.\nNow: 2560x1440, no upscaling.";
        s.render_help = "Below the output: more fps, a softer picture.\nNow: 2560x1440, no upscaling.";
    }
    md_build_pages(s);
}


/* pages 4-5: sample Menu settings / Colours rows for the preview */
static void theme_samples(bool retro)
{
    auto row = [](int page, int i, int id, int n, const char *const *vals, const char *help) {
        md_item it = MD_IT[id];
        it.nvals = n;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < n ? vals[j] : "";
        it.help = help ? help : "";
        g_md_rows[page][i] = it;
        g_md_rowid[page][i] = id;
    };
    static const char *const THEMES[] = {"RIVIERA", "NIGHT DRIVE", "CUSTOM"};
    row(5, 0, IT_THEME, 3, THEMES, "RIVIERA: the blue palm look, Priceup title and blue gradient selection.\nForged by oko.");
    if (retro)
    {
        row(5, 1, IT_COLOURS, 0, nullptr, MD_IT[IT_COLOURS].help);
        row(5, 2, IT_FONT_SIZE, 0, nullptr, MD_IT[IT_FONT_SIZE].help);
        row(5, 3, IT_THEME_SETTINGS, 0, nullptr, MD_IT[IT_THEME_SETTINGS].help);
        row(5, 4, IT_RESET_THEME, 0, nullptr, "Restore the built-in Retro look.");
        g_md_rows[5][4].label = "Reset to Retro";
        g_md_rcount[5] = 5;
    }
    else
    {
        row(5, 1, IT_LAYOUT, 0, nullptr, MD_IT[IT_LAYOUT].help);
        row(5, 2, IT_ICONS, 2, MD_IT[IT_ICONS].vals, MD_IT[IT_ICONS].help);
        row(5, 3, IT_BANNER_SETTINGS, 0, nullptr, MD_IT[IT_BANNER_SETTINGS].help);
        row(5, 4, IT_SELECTION, 0, nullptr, MD_IT[IT_SELECTION].help);
        row(5, 5, IT_COLOURS, 0, nullptr, MD_IT[IT_COLOURS].help);
        row(5, 6, IT_FONT_SIZE, 0, nullptr, MD_IT[IT_FONT_SIZE].help);
        row(5, 7, IT_THEME_SETTINGS, 0, nullptr, MD_IT[IT_THEME_SETTINGS].help);
        row(5, 8, IT_RESET_THEME, 0, nullptr, "Restore the built-in Riviera look.");
        g_md_rows[5][8].label = "Reset to Riviera";
        g_md_rcount[5] = 9;
    }

    static const char *CN[MD_MAX_VALS] = {};
    for (int k = 0; k < MD_COLOR_COUNT; k++)
        CN[k] = MD_COLORS[k].name;
    static const int ACOLS[] = {IT_ACCENT, IT_NAV, IT_BODYCOL, IT_FOOTCOL, IT_TEXTCOL, IT_DESCCOL};
    static const int RCOLS[] = {IT_R_BORDER1, IT_R_BORDER2, IT_R_BORDER3, IT_R_BODY0,
                                IT_R_BODY1, IT_R_GLOW, IT_R_TEXT};
    const int *cols = retro ? RCOLS : ACOLS;
    const int ncols = retro ? 5 : 6;
    for (int i = 0; i < ncols; i++)
        row(6, i, cols[i], MD_COLOR_COUNT, CN, MD_IT[cols[i]].help);
    g_md_rcount[6] = ncols;

    static const char *const SIZES[4] = {"DEFAULT", "SMALL", "MEDIUM", "LARGE"};
    static const char *const SIZES5[5] = {"DEFAULT", "SMALL", "MEDIUM", "LARGE", "CUSTOM"};
    row(7, 0, IT_SIZE_PRESET, 4, SIZES5, MD_IT[IT_SIZE_PRESET].help);
    g_md_rows[7][0].vals[4] = "CUSTOM";
    row(7, 1, IT_OPT_SIZE, 4, SIZES, MD_IT[IT_OPT_SIZE].help);
    row(7, 2, IT_FOOT_SIZE, 4, SIZES, MD_IT[IT_FOOT_SIZE].help);
    row(7, 3, IT_HEAD_SIZE, 4, SIZES, MD_IT[IT_HEAD_SIZE].help);
    row(7, 4, IT_DESC_SIZE, 4, SIZES, MD_IT[IT_DESC_SIZE].help);
    g_md_rcount[7] = 5;
}

/* page 8: sample Layout and Size rows */
static void layout_samples()
{
    auto row = [](int i, int id, int n, const char *const *vals) {
        md_item it = MD_IT[id];
        it.nvals = n;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < n ? vals[j] : "";
        g_md_rows[8][i] = it;
        g_md_rowid[8][i] = id;
    };
    static const char *const ANCHORS[3] = {"LEFT", "CENTER", "RIGHT"};
    static const char *const SIZES[3] = {"SMALL", "MEDIUM", "LARGE"};
    row(0, IT_LAY_ANCHOR, 3, ANCHORS);
    row(4, IT_LAY_SIZE, 3, SIZES);
    static const int IDS[10] = {IT_LAY_X,       IT_LAY_Y,        IT_LAY_W,       IT_LAY_ROWS,  IT_LAY_ROW_H,
                                IT_LAY_HEAD_H, IT_LAY_STRIP_H,  IT_LAY_PAD,     IT_LAY_RESET_POS,
                                IT_LAY_RESET_SIZE};
    for (int i = 1; i < 12; i++)
    {
        if (i == 4)
            continue;
        const int k = i < 4 ? i - 1 : i - 2;
        row(i, IDS[k], 0, nullptr);
    }
    g_md_rcount[8] = 12;
}

/* page 9: sample Manage themes rows */
static void theme_manage_samples()
{
    auto row = [](int i, int id, int n, const char *const *vals, const char *help) {
        md_item it = MD_IT[id];
        it.nvals = n;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < n ? vals[j] : "";
        it.help = help ? help : "";
        g_md_rows[9][i] = it;
        g_md_rowid[9][i] = id;
    };
    static const char *const NAMES[3] = {"RIVIERA", "RETRO", "MY THEME 1"};
    row(0, IT_THEME, 3, NAMES, "Yours, from /data/ps5-fg-menu-themes/: MY THEME 1.");
    row(1, IT_SAVE_THEME, 0, nullptr, "Writes these settings as MY THEME N in /data/ps5-fg-menu-themes/.");
    row(2, IT_DELETE_THEME, 0, nullptr, "Deletes MY THEME 1 from /data/ps5-fg-menu-themes/.");
    g_md_rows[9][1].label = "Save current as theme";
    g_md_rcount[9] = 3;
}

/* page 10: sample Banner rows */
static void banner_samples(int header, int anim_title, int anim_sub, int accent_anim)
{
    auto row = [](int i, int id, int n, const char *const *vals) {
        md_item it = MD_IT[id];
        it.nvals = n;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < n ? vals[j] : "";
        g_md_rows[10][i] = it;
        g_md_rowid[10][i] = id;
    };
    static const char *const ALIGN[3] = {"LEFT", "CENTER", "RIGHT"};
    static const char *const ONOFF[2] = {"ON", "OFF"};
    static const char *TINT[MD_MAX_VALS] = {};
    TINT[0] = "OFF";
    for (int k = 0; k < MD_COLOR_COUNT && k + 1 < MD_MAX_VALS; k++)
        TINT[k + 1] = MD_COLORS[k].name;
    static const char *GLOWCOL[MD_MAX_VALS] = {};
    GLOWCOL[0] = "ACCENT";
    for (int k = 0; k < MD_COLOR_COUNT && k + 1 < MD_MAX_VALS; k++)
        GLOWCOL[k + 1] = MD_COLORS[k].name;
    static const char *const DESIGNS[MD_BANNER_DESIGN_COUNT] = {"PALM", "VICE"};
    int q = 0;
    row(q++, IT_HEADER, 2, MD_IT[IT_HEADER].vals);
    if (header == 0)
        row(q++, IT_BANNER_DESIGN, MD_BANNER_DESIGN_COUNT, DESIGNS);
    row(q++, IT_BANNER_TITLE_ALIGN, 3, ALIGN);
    row(q++, IT_BANNER_SUB_ALIGN, 3, ALIGN);
    row(q++, IT_BANNER_SUB, 2, ONOFF);
    row(q++, IT_BANNER_GLOW, 0, nullptr);
    row(q++, IT_BANNER_GLOWCOL, MD_COLOR_COUNT + 1, GLOWCOL);
    row(q++, IT_BANNER_ANIM_TITLE, MD_ANIM_COUNT, MD_IT[IT_BANNER_ANIM_TITLE].vals);
    row(q++, IT_BANNER_ANIM_SUB, MD_ANIM_COUNT, MD_IT[IT_BANNER_ANIM_SUB].vals);
    if (anim_title != MD_ANIM_OFF || anim_sub != MD_ANIM_OFF)
        row(q++, IT_BANNER_ANIM_SPEED, 0, nullptr);
    static const char *const ACCENT_DIRS[MD_ACCENT_COUNT] = {"LEFT→RIGHT", "RIGHT→LEFT", "OFF"};
    row(q++, IT_BANNER_ACCENT_ANIM, MD_ACCENT_COUNT, ACCENT_DIRS);
    if (accent_anim != MD_ACCENT_OFF)
        row(q++, IT_BANNER_ACCENT_COLOUR, MD_COLOR_COUNT + 1, GLOWCOL);
    row(q++, IT_BANNER_TINT, MD_COLOR_COUNT + 1, TINT);
    row(q++, IT_BANNER_DARKEN, 0, nullptr);
    row(q++, IT_BANNER_RESET, 0, nullptr);
    g_md_rcount[10] = q;
}

/* page 11: sample Selector rows */
static void selection_samples(int style, int anim)
{
    auto row = [](int i, int id, int n, const char *const *vals, const char *help) {
        md_item it = MD_IT[id];
        it.nvals = n;
        for (int j = 0; j < MD_MAX_VALS; j++)
            it.vals[j] = vals && j < n ? vals[j] : "";
        it.help = help ? help : "";
        g_md_rows[11][i] = it;
        g_md_rowid[11][i] = id;
    };
    static const char *const STYLES[MD_SEL_COUNT] = {"GRADIENT", "SOLID", "EDGES", "BORDER", "ANIMATED"};
    static const char *const DIRS[MD_SEL_DIR_COUNT] = {"LEFT→RIGHT", "RIGHT→LEFT", "TOP→BOTTOM"};
    static const char *const ANIMS[MD_SEL_ANIM_COUNT] = {"RAINBOW", "SWEEP", "FLOW", "WAVE", "SPARKLE", "LAVA LAMP"};
    static const char *const CORNERS[MD_SEL_CORNER_COUNT] = {"SQUARE", "ROUNDED"};
    static const char *CN[MD_MAX_VALS] = {};
    for (int k = 0; k < MD_COLOR_COUNT; k++)
        CN[k] = MD_COLORS[k].name;
    static const char *GLOW_NAMES[MD_MAX_VALS] = {};
    GLOW_NAMES[0] = "ACCENT";
    for (int k = 0; k < MD_COLOR_COUNT && k + 1 < MD_MAX_VALS; k++)
        GLOW_NAMES[k + 1] = MD_COLORS[k].name;
    int q = 0;
    row(q++, IT_GRADIENT, MD_SEL_COUNT, STYLES, MD_IT[IT_GRADIENT].help);
    if (style == MD_SEL_GRADIENT)
    {
        row(q++, IT_SEL_L, MD_COLOR_COUNT, CN, MD_IT[IT_SEL_L].help);
        row(q++, IT_SEL_R, MD_COLOR_COUNT, CN, MD_IT[IT_SEL_R].help);
        row(q++, IT_SEL_DIR, MD_SEL_DIR_COUNT, DIRS, MD_IT[IT_SEL_DIR].help);
    }
    else if (style == MD_SEL_EDGES)
    {
        row(q++, IT_SEL_WIDTH, 0, nullptr, MD_IT[IT_SEL_WIDTH].help);
        row(q++, IT_SEL_BRACKET, 0, nullptr, MD_IT[IT_SEL_BRACKET].help);
    }
    else if (style == MD_SEL_BORDER)
    {
        row(q++, IT_SEL_WIDTH, 0, nullptr, MD_IT[IT_SEL_WIDTH].help);
        row(q++, IT_SEL_CORNERS, MD_SEL_CORNER_COUNT, CORNERS, MD_IT[IT_SEL_CORNERS].help);
    }
    else if (style == MD_SEL_ANIMATED)
    {
        row(q++, IT_SEL_ANIM, MD_SEL_ANIM_COUNT, ANIMS, MD_IT[IT_SEL_ANIM].help);
        row(q++, IT_SEL_ANIM_SPEED, 0, nullptr, MD_IT[IT_SEL_ANIM_SPEED].help);
        if (anim != MD_SEL_ANIM_RAINBOW)
        {
            row(q++, IT_SEL_ANIM_STRENGTH, 0, nullptr, MD_IT[IT_SEL_ANIM_STRENGTH].help);
            row(q++, IT_SEL_ANIM_COLOUR, MD_COLOR_COUNT, CN, MD_IT[IT_SEL_ANIM_COLOUR].help);
        }
    }
    row(q++, IT_SEL_OPACITY, 0, nullptr, MD_IT[IT_SEL_OPACITY].help);
    row(q++, IT_SEL_GLOW, 0, nullptr, MD_IT[IT_SEL_GLOW].help);
    row(q++, IT_SEL_GLOWCOL, MD_COLOR_COUNT + 1, GLOW_NAMES, MD_IT[IT_SEL_GLOWCOL].help);
    if (style != MD_SEL_GRADIENT && !(style == MD_SEL_ANIMATED && anim == MD_SEL_ANIM_RAINBOW))
        row(q++, IT_SEL_COLOUR, MD_COLOR_COUNT, CN, MD_IT[IT_SEL_COLOUR].help);
    row(q++, IT_SEL_RESET, 0, nullptr, MD_IT[IT_SEL_RESET].help);
    g_md_rcount[11] = q;
}

static double ms_since(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
static size_t buf_offset(uint32_t x, uint32_t y)
{
    return ((size_t)(y >> 7) * MD_BUF_TPR + (x >> 7)) * 65536u + (g_md_dx[x & 127] ^ g_md_dy[y & 127]);
}

int main(int argc, char **argv)
{
    if (argc < 6)
    {
        fprintf(stderr, "usage: %s <sel> <hdr> <values> <in.raw> <out.raw>\n", argv[0]);
        return 2;
    }
    md_init_tiling();
    md_view v = {};
    v.theme = md_theme_default();
    v.sel = atoi(argv[1]);
    v.hdr = atoi(argv[2]) != 0;
    v.page = argc > 6 ? atoi(argv[6]) : 0;
    xml_samples(false);
    int ival[IT_COUNT] = {};
    ival[IT_ACCENT] = 1, ival[IT_NAV] = 13, ival[IT_SEL_L] = 0, ival[IT_SEL_R] = 15;
    ival[IT_BODYCOL] = 13, ival[IT_FOOTCOL] = 13, ival[IT_TEXTCOL] = 11, ival[IT_DESCCOL] = 13;
    ival[IT_ICONS] = 0, ival[IT_HEADER] = 0, ival[IT_GRADIENT] = MD_SEL_GRADIENT;
    ival[IT_SEL_OPACITY] = 100, ival[IT_SEL_GLOW] = 0, ival[IT_SEL_GLOWCOL] = 0, ival[IT_SEL_COLOUR] = 0;
    ival[IT_SEL_DIR] = MD_SEL_DIR_LR, ival[IT_SEL_WIDTH] = 2, ival[IT_SEL_BRACKET] = 35;
    ival[IT_SEL_CORNERS] = MD_SEL_SQUARE, ival[IT_SEL_ANIM] = MD_SEL_ANIM_RAINBOW;
    ival[IT_SEL_ANIM_SPEED] = 50, ival[IT_SEL_ANIM_STRENGTH] = 50, ival[IT_SEL_ANIM_COLOUR] = 11;
    ival[IT_R_BORDER1] = 9, ival[IT_R_BORDER2] = 10, ival[IT_R_BORDER3] = 16;
    ival[IT_R_BODY0] = 17, ival[IT_R_BODY1] = 18, ival[IT_R_GLOW] = 9, ival[IT_R_TEXT] = 11;
    ival[IT_LAY_ANCHOR] = MD_LAY_DEF_ANCHOR;
    ival[IT_LAY_X] = MD_LAY_DEF_X, ival[IT_LAY_Y] = MD_LAY_DEF_Y, ival[IT_LAY_W] = MD_LAY_DEF_W;
    ival[IT_LAY_SIZE] = MD_LAY_DEF_SIZE;
    ival[IT_LAY_ROWS] = MD_LAY_DEF_ROWS, ival[IT_LAY_ROW_H] = MD_LAY_DEF_ROW_H;
    ival[IT_LAY_HEAD_H] = MD_LAY_DEF_HEAD_H, ival[IT_LAY_STRIP_H] = MD_LAY_DEF_STRIP_H;
    ival[IT_LAY_PAD] = MD_LAY_DEF_PAD;
    ival[IT_BANNER_TITLE_ALIGN] = 1, ival[IT_BANNER_SUB_ALIGN] = 1, ival[IT_BANNER_SUB] = 0;
    ival[IT_BANNER_DESIGN] = MD_BANNER_PALM;
    ival[IT_BANNER_GLOW] = 0, ival[IT_BANNER_GLOWCOL] = 0;
    ival[IT_BANNER_ANIM_TITLE] = MD_ANIM_OFF, ival[IT_BANNER_ANIM_SUB] = MD_ANIM_OFF;
    ival[IT_BANNER_ANIM_SPEED] = 50;
    ival[IT_BANNER_ACCENT_ANIM] = MD_ACCENT_OFF, ival[IT_BANNER_ACCENT_COLOUR] = 0;
    ival[IT_BANNER_TINT] = 0, ival[IT_BANNER_DARKEN] = 0;
    for (int i = 0; i < IT_COUNT && argv[3][i]; i++)
        if (argv[3][i] >= '0' && argv[3][i] <= '9')
            ival[i] = argv[3][i] - '0';
    md_theme th = md_theme_default();
    th.col[MD_ACCENT] = ival[IT_ACCENT], th.col[MD_NAV] = ival[IT_NAV];
    th.col[MD_SEL_L] = ival[IT_SEL_L], th.col[MD_SEL_R] = ival[IT_SEL_R];
    th.col[MD_BODY] = ival[IT_BODYCOL], th.col[MD_FOOTCOL] = ival[IT_FOOTCOL];
    th.col[MD_TEXT] = ival[IT_TEXTCOL], th.col[MD_DESC] = ival[IT_DESCCOL];
    th.sel_style = ival[IT_GRADIENT];
    th.icons = ival[IT_ICONS] != 1, th.header = ival[IT_HEADER] == 0;
    th.sel_opacity = ival[IT_SEL_OPACITY], th.sel_glow = ival[IT_SEL_GLOW], th.sel_glow_col = ival[IT_SEL_GLOWCOL];
    th.sel_col = ival[IT_SEL_COLOUR];
    th.sel_dir = ival[IT_SEL_DIR], th.sel_width = ival[IT_SEL_WIDTH], th.sel_bracket = ival[IT_SEL_BRACKET];
    th.sel_corners = ival[IT_SEL_CORNERS], th.sel_anim = ival[IT_SEL_ANIM];
    th.sel_anim_speed = ival[IT_SEL_ANIM_SPEED], th.sel_anim_strength = ival[IT_SEL_ANIM_STRENGTH];
    th.sel_anim_col = ival[IT_SEL_ANIM_COLOUR];
    th.opt_scale = MD_TEXT_SCALES[ival[IT_OPT_SIZE] & 3];
    th.foot_scale = MD_TEXT_SCALES[ival[IT_FOOT_SIZE] & 3];
    th.head_scale = MD_TEXT_SCALES[ival[IT_HEAD_SIZE] & 3];
    th.desc_scale = MD_TEXT_SCALES[ival[IT_DESC_SIZE] & 3];
    th.layout.anchor = ival[IT_LAY_ANCHOR];
    th.layout.x = (float)ival[IT_LAY_X] / MD_LAY_DIV;
    th.layout.y = (float)ival[IT_LAY_Y] / MD_LAY_DIV;
    th.layout.width = (float)ival[IT_LAY_W] / MD_LAY_DIV;
    th.layout.size = ival[IT_LAY_SIZE];
    th.layout.rows = ival[IT_LAY_ROWS];
    th.layout.row_h = (float)ival[IT_LAY_ROW_H] / MD_LAY_DIV;
    th.layout.header_h = (float)ival[IT_LAY_HEAD_H] / MD_LAY_DIV;
    th.layout.strip_h = (float)ival[IT_LAY_STRIP_H] / MD_LAY_DIV;
    th.layout.pad = (float)ival[IT_LAY_PAD] / MD_LAY_DIV;
    th.banner_title_align = ival[IT_BANNER_TITLE_ALIGN];
    th.banner_sub_align = ival[IT_BANNER_SUB_ALIGN];
    th.banner_subtitle = ival[IT_BANNER_SUB] == 0;
    th.banner_glow = ival[IT_BANNER_GLOW];
    th.banner_glow_col = ival[IT_BANNER_GLOWCOL];
    th.banner_design = ival[IT_BANNER_DESIGN];
    th.banner_anim_title = ival[IT_BANNER_ANIM_TITLE];
    th.banner_anim_sub = ival[IT_BANNER_ANIM_SUB];
    th.banner_anim_speed = ival[IT_BANNER_ANIM_SPEED];
    th.banner_accent_anim = ival[IT_BANNER_ACCENT_ANIM];
    th.banner_accent_col = ival[IT_BANNER_ACCENT_COLOUR];
    th.banner_tint = ival[IT_BANNER_TINT];
    th.banner_darken = ival[IT_BANNER_DARKEN];
    th.style = argc > 9 ? atoi(argv[9]) : 0;
    v.theme = th;
    {
        int vis = th.style == 1 ? 9
                  : th.layout.rows < MD_LAY_ROWS_MIN ? MD_LAY_ROWS_MIN
                  : th.layout.rows > MD_LAY_ROWS_MAX ? MD_LAY_ROWS_MAX
                                                     : th.layout.rows;
        v.scroll = v.sel >= vis ? v.sel - vis + 1 : 0;
    }
    theme_samples(v.theme.style == 1);
    layout_samples();
    theme_manage_samples();
    banner_samples(ival[IT_HEADER], ival[IT_BANNER_ANIM_TITLE], ival[IT_BANNER_ANIM_SUB],
                   ival[IT_BANNER_ACCENT_ANIM]);
    selection_samples(ival[IT_GRADIENT], ival[IT_SEL_ANIM]);
    page_samples(ival, v.hdr, argc > 7 ? atoi(argv[7]) : -1, argc > 8 ? atoi(argv[8]) : 0);
    int count = 0;
    (void)md_page_items(v.page, &count);
    for (int i = 0; i < count; i++)
        v.vals[i] = v.page == 3 ? (i == 0 || i == 4) : ival[g_md_rowid[v.page][i]];
    v.real_fps = 40, v.gen_fps = 80;
    v.anim = getenv("MD_ANIM_T") ? (float)atof(getenv("MD_ANIM_T")) : 0.35f;

    /* the help lines must fit between the panel's margins: every item's, every value's */
    auto check = [](const char *what, int i, const char *h) {
        while (h && *h)
        {
            const float w = md_text_w(MF_HELP, h, 0.f);
            if (w > MD_W - 2 * MD_L)
                printf("WARN: %s %d help line is %.0f px wide (room: %d): %.40s...\n", what, i, w, MD_W - 2 * MD_L, h);
            while (*h && *h != '\n')
                h++;
            if (*h)
                h++;
        }
    };
    for (int i = 0; i < IT_COUNT; i++)
        check("item", i, MD_IT[i].help);
    for (int i = 0; i < 6; i++)
        check("mode", i, MD_MODE_HELP[i]);
    for (int i = 0; i < 4; i++)
    {
        if (i < 3) /* MOTION / LSFG / FSR3 (the hybrid is gone) */
            check("generator", i, MD_GEN_HELP[i]);
        check("hud", i, MD_HUD_HELP[i]), check("output", i, MD_OUT_HELP[i / 2][i % 2]);
    }
    for (int i = 0; i < UPS_COUNT; i++)
        check("upscaler", i, MD_UPS_HELP[i]);
    check("upscaler stuck", 0, MD_UPS_STUCK_HELP);
    check("render off", 0, MD_RENDER_OFF_HELP);
    check("output off", 0, MD_OUT_OFF_HELP);
    for (int page = 0; page < MD_PAGES; page++)
    {
        int n = 0;
        const md_item *items = md_page_items(page, &n);
        for (int i = 0; i < n; i++)
            check(page == 3 ? "xml row" : "row", i, items[i].help);
    }

    const size_t bytes = (size_t)FW * FH * 4u;
    uint8_t *lin = (uint8_t *)malloc(bytes);
    uint8_t *src = (uint8_t *)aligned_alloc(64, bytes), *dst = (uint8_t *)aligned_alloc(64, bytes);
    uint16_t *cv = (uint16_t *)aligned_alloc(64, (size_t)MD_W * MD_H * 8u);
    uint32_t *col = (uint32_t *)aligned_alloc(64, (size_t)MD_TILES * MD_TILE_TEXELS * 4u);
    uint8_t *alpha = (uint8_t *)aligned_alloc(64, (size_t)MD_TILES * MD_TILE_TEXELS);
    FILE *f = fopen(argv[4], "rb");
    if (!f || fread(lin, 1, bytes, f) != bytes)
    {
        fprintf(stderr, "cannot read %s\n", argv[4]);
        return 1;
    }
    fclose(f);
    for (uint32_t y = 0; y < FH; y++)
        for (uint32_t x = 0; x < FW; x++)
            memcpy(src + buf_offset(x, y), lin + ((size_t)y * FW + x) * 4u, 4);

    auto t0 = std::chrono::steady_clock::now();
    md_render(cv, v);
    const double t_render = ms_since(t0);
    t0 = std::chrono::steady_clock::now();
    md_convert(cv, col, alpha, v.hdr);
    const double t_convert = ms_since(t0);
    /* the stats overlay, with sample readings */
    uint16_t *scv = (uint16_t *)aligned_alloc(64, (size_t)MS_W * MS_H * 8u);
    uint32_t *scol = (uint32_t *)aligned_alloc(64, (size_t)MS_TW * MS_TH * MD_TILE_TEXELS * 4u);
    uint8_t *salpha = (uint8_t *)aligned_alloc(64, (size_t)MS_TW * MS_TH * MD_TILE_TEXELS);
    const md_stats_view sv = {40, 120, 63, 71, 47, 2230, 38, 186};
    t0 = std::chrono::steady_clock::now();
    md_render_stats(scv, sv);
    md_convert(scv, scol, salpha, v.hdr, MS_W, MS_H);
    printf("stats overlay: render + convert %.1f ms\n", ms_since(t0));
    const md_layer ly[2] = {{g_md_region_tx, g_md_region_ty, MD_TW, g_md_region_th, col, alpha, v.hdr},
                            {MS_TX0, MS_TY0, MS_TW, MS_TH, scol, salpha, v.hdr}};
    md_copy_frame(dst, src, bytes, nullptr, 0); /* warm-up: the buffers' first touch */
    double t_copy = 1e9, t_plain = 1e9;
    for (int rep = 0; rep < 5; rep++)
    {
        t0 = std::chrono::steady_clock::now();
        md_copy_frame(dst, src, bytes, nullptr, 0); /* without the menu: every tile copied */
        const double p = ms_since(t0);
        t0 = std::chrono::steady_clock::now();
        md_copy_frame(dst, src, bytes, ly, 2);
        const double m = ms_since(t0);
        t_plain = p < t_plain ? p : t_plain;
        t_copy = m < t_copy ? m : t_copy;
    }
    printf("render %.1f ms, convert %.1f ms, frame copy with the menu %.2f ms (plain copy %.2f ms)\n", t_render,
           t_convert, t_copy, t_plain);

    for (uint32_t y = 0; y < FH; y++)
        for (uint32_t x = 0; x < FW; x++)
            memcpy(lin + ((size_t)y * FW + x) * 4u, dst + buf_offset(x, y), 4);
    f = fopen(argv[5], "wb");
    if (!f || fwrite(lin, 1, bytes, f) != bytes)
    {
        fprintf(stderr, "cannot write %s\n", argv[5]);
        return 1;
    }
    fclose(f);
    return 0;
}
