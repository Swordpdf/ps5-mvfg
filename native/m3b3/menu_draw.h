/* menu_draw.h - the in-game menu's look and its compositing, with no console dependencies: menu.inc runs it on the
 * console, menu_preview.cpp on a PC (the same code, so a preview shows what the TV will).
 *
 * The menu owns an 8 x 13 tile canvas (1024 x 1664) that follows the panel; the compositor blends its window wherever
 * the panel is. Retro keeps the original 8 x 9 (1024 x 1152) window. Each tile is a 64KB_R_X tile
 * (128 x 128 texels, 64 KiB contiguous; a texel's byte offset in its tile is dx(x) ^ dy(y)).
 *   md_render:     draws the menu into a canvas (premultiplied RGBA, 16 bits a channel).
 *   md_convert:    the canvas -> the region in tile order, premultiplied, in the display format: RGBA8 (alpha in the
 *                  top byte) for SDR; packed 2:10:10:10 PQ BT.2020 (1.0 = 203 cd/m2) plus an alpha byte a texel for HDR.
 *   md_copy_frame: a whole frame copied into a display buffer (streaming stores), the region's tiles blended with the
 *                  menu on the way (dst = menu + frame * (1 - alpha)); the display buffer itself is never read.
 * The look is the Aera palette: an original blue palm banner, blue navbar and selection, black translucent rows.
 * Text: DejaVu Sans (menu_font.h, gen_menu_font.py; license third_party/dejavu-fonts/LICENSE). */
#pragma once
#include <immintrin.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "menu_font.h"
#include "menu_header.h"

struct mf_atlas
{
    const mf_font *fonts;
    const mf_glyph *glyphs;
    const uint8_t *bits;
    const mf_image *glow, *xlogo;
};
static const mf_atlas g_atlas_aera = {g_mf_fonts, g_mf_glyphs, g_mf_bits, &g_mf_glow, &g_mf_xlogo};
#include "menu_font_retro.h"
static const mf_atlas g_atlas_retro = {g_mf_r_fonts, g_mf_r_glyphs, g_mf_r_bits, &g_mf_glow, &g_mf_xlogo};
static const mf_atlas *g_mf_atlas = &g_atlas_aera;

#define MD_W 1024
#define MD_H 1664 /* the Aera canvas: 13 tiles, enough for 12 larger rows and a four-line help */
#define MD_LAY_H 1152 /* the height the layout values are normalised to */
#define MD_INSET 34
#define MD_RAD 46
#define MD_L (MD_INSET + 54)
#define MD_ROW_H 98
#define MD_Y0 (MD_INSET + 272)
#define MD_TX0 20u /* the legacy right-side region: first tile column (x 2560) */
#define MD_TY0 4u  /* its first tile row (y 512: the panel centred on the 2160 lines) */
#define MD_TW 8u
#define MD_TH 13u       /* the Aera canvas and layer: 13 tiles high */
#define MD_RETRO_TH 9u  /* the Retro window keeps its original 9 tiles */
#define MD_TILES (MD_TW * MD_TH)
#define MD_TILE_TEXELS 16384u
#define MD_BUF_TPR 30u /* tiles in a display-buffer row (3840 / 128) */
#define MD_TILE 128u
#define MD_SCREEN_W 3840
#define MD_SCREEN_H 2160
#define MD_BUF_H 2176 /* the display buffer, including its hidden bottom 16 lines */
#ifndef MD_VERSION
#define MD_VERSION "V0.9"
#endif
#ifndef G6_FSR3
#define G6_FSR3 1 /* PC menu_preview.cpp builds without g6_build_config.h */
#endif

/* ---- the items: each one maps to /data/ps5-fg-* switches (menu.inc). Four pages of them - the main page, Tuning,
 * Game patches and Upscaling, each showing only the rows that apply now (md_build_pages) - and one with the players'
 * own XML patches (built at run time, menu.inc). Circle goes back a page, or closes the menu on the main page. ---- */
enum
{
    IT_PRESET, /* the main page */
    IT_MODE,
    IT_GEN,
    IT_RCAS,
    IT_COLOR,
    IT_TUNING,  /* -> the tuning page */
    IT_PATCHES, /* -> the game patches page */
    IT_HUD,     /* tuning */
    IT_UIMASK,  /* the exact UI masks (mvfg.inc): /data/ps5-fg-nouimask, /data/ps5-fg-uimaskdebug */
    IT_SCENE,
    IT_GUARD,
    IT_FLOW,
    IT_LSFGHDR,
    IT_SAVE,    /* "Save as preset" */
    IT_OVERLAY, /* game patches */
    IT_BLUR,
    IT_SKIPINTRO,
    IT_WEATHER, /* "Dynamic weather" (HSgod's weather_fix, next launch) */
    IT_RES,     /* the game's launch render resolution: no row since 2026-12-04 (RENDER RESOLUTION, live) */
    IT_AUTO,    /* the auto-launcher arms the launches (native/auto, #124) */
    IT_XML,     /* -> the players' own XML patches */
    IT_OUTPUT,  /* upscaling: the output resolution (live, GAME TAA) */
    IT_RENDER,  /* upscaling: the render resolution, live */
    IT_UPSCALE, /* the main page: -> the upscaling page */
    IT_UPSCALER, /* upscaling: the upscaler the game uses (MD_UPS_*) */
    IT_ANTILAG,  /* tuning: Anti-Lag 2-style pre-input pacer (/data/ps5-fg-antilag) */
    IT_TAAMODE,  /* game patches: PS5 Pro, PSSR at 35 % or the game's TAA (/data/ps5-fg-patch-ps5-preset-taa, next launch) */
    IT_ULKEEP,   /* upscaling: the Upscaling picks kept across launches (/data/ps5-fg-upscale-keep, upscale_live.inc) */
    IT_LODBIAS,  /* upscaling: the game's texture LOD bias (lod_bias.inc, /data/ps5-fg-lodbias-auto) */
    IT_FOV,      /* game patches: Field of view (/data/ps5-fg-patch-fov-110 .. -140, next launch) */
    IT_SETTINGS, /* -> the menu settings page */
    IT_THEME,
    IT_ICONS,
    IT_HEADER,
    IT_BANNER_DESIGN,
    IT_GRADIENT,
    IT_COLOURS, /* -> the colours page */
    IT_FONT_SIZE, /* -> the font size page */
    IT_THEME_SETTINGS, /* -> the manage themes page */
    IT_SAVE_THEME,
    IT_DELETE_THEME,
    IT_RESET_THEME,
    IT_ACCENT,
    IT_NAV,
    IT_SEL_L,
    IT_SEL_R,
    IT_BODYCOL,
    IT_FOOTCOL,
    IT_TEXTCOL,
    IT_DESCCOL,
    IT_R_BORDER1,
    IT_R_BORDER2,
    IT_R_BORDER3,
    IT_R_BODY0,
    IT_R_BODY1,
    IT_R_GLOW,
    IT_R_TEXT,
    IT_SIZE_PRESET,
    IT_OPT_SIZE,
    IT_FOOT_SIZE,
    IT_HEAD_SIZE,
    IT_DESC_SIZE,
    IT_LAYOUT, /* -> the layout and size page */
    IT_LAY_ANCHOR,
    IT_LAY_X,
    IT_LAY_Y,
    IT_LAY_W,
    IT_LAY_SIZE,
    IT_LAY_ROWS,
    IT_LAY_ROW_H,
    IT_LAY_HEAD_H,
    IT_LAY_STRIP_H,
    IT_LAY_PAD,
    IT_LAY_RESET_POS,
    IT_LAY_RESET_SIZE,
    IT_BANNER_SETTINGS,
    IT_BANNER_TITLE_ALIGN,
    IT_BANNER_SUB_ALIGN,
    IT_BANNER_SUB,
    IT_BANNER_GLOW,
    IT_BANNER_GLOWCOL,
    IT_BANNER_ANIM_TITLE,
    IT_BANNER_ANIM_SUB,
    IT_BANNER_ANIM_SPEED,
    IT_BANNER_ACCENT_ANIM,
    IT_BANNER_ACCENT_COLOUR,
    IT_BANNER_TINT,
    IT_BANNER_DARKEN,
    IT_BANNER_RESET,
    IT_SELECTION, /* -> the selection style page */
    IT_SEL_OPACITY,
    IT_SEL_GLOW,
    IT_SEL_COLOUR,
    IT_SEL_DIR,
    IT_SEL_WIDTH,
    IT_SEL_BRACKET,
    IT_SEL_CORNERS,
    IT_SEL_ANIM,
    IT_SEL_ANIM_SPEED,
    IT_SEL_ANIM_STRENGTH,
    IT_SEL_GLOWCOL,
    IT_SEL_ANIM_COLOUR,
    IT_SEL_RESET,
    IT_COUNT
};
/* the rows' values (a row's last name, past the ones a press steps through, is shown only: switches set by hand that
 * no value stands for - the menu leaves those switches alone until the row is changed) */
enum
{
    MODE_40_120,
    MODE_60_120,
    MODE_30_60,
    MODE_UNLOCKED,
    MODE_OFF,
    MODE_OTHER
};
enum
{
    GEN_MOTION,
    GEN_LSFG,
    GEN_FSR3
};
enum
{
    HUD_DETECT,
    HUD_ALWAYS,
    HUD_SOFT,
    HUD_OTHER
};
enum
{
    UIM_ON,
    UIM_OFF,
    UIM_SHOW
};
enum
{
    SCENE_REAL,
    SCENE_BLEND,
    SCENE_MIXED
};
enum
{
    GUARD_ON,
    GUARD_OFF
};
enum
{
    BLUR_ON,
    BLUR_OFF
};
enum
{
    OVL_OFF,
    OVL_STATS, /* bit 0: the stats overlay (at once) */
    OVL_GAME,  /* bit 1: the game's own FPS counter (next launch) */
    OVL_BOTH
};
enum
{
    OUT_1440,
    OUT_4K
};
/* the Upscaler row: the upscalers it can show. The first MD_UPS_PICK are the ones a press steps through (each with its
 * switches in menu.inc); the rest are shown only, when the game runs them. */
enum
{
    UPS_OFF,  /* the game's upscaler as shipped: no hook in it (the default) */
    UPS_TAA,  /* the game's own TAA upscaler, with the live render resolution (/data/ps5-fg-upscaler-taa) */
    UPS_PSSR, /* PSSR, kept on a PS5 Pro (/data/ps5-fg-keep-pssr): shown only */
    UPS_COUNT
};
#define MD_UPS_PICK 2
static const char *const MD_UPS_NAMES[UPS_COUNT] = {"OFF", "GAME TAA", "PSSR"};
static const char *const MD_UPS_HELP[UPS_COUNT] = {
    "The game’s upscaler as shipped, nothing changed in it.\nEach launch starts here unless Keep after restart is ON.",
    "The game’s own TAA upscales from the render resolution\nbelow, until the game closes. OFF: native at once.",
    "PSSR, kept on this PS5 Pro (/data/ps5-fg-keep-pssr).\nShown only: it cannot be changed here."};
static const char *const MD_UPS_PRO_NEXT_HELP[2] = {
    "PSSR 35% at the next launch: restart the game to apply.\nGAME TAA runs until then.",
    "GAME TAA at the next launch: restart the game to apply.\nPSSR 35% runs until then."};
static const char *const MD_RENDER_PSSR_PRO_HELP =
    "PSSR 35% renders at its own 1344x756. Pick GAME TAA\nabove (next launch) to change the render resolution.";
static const char *const MD_UPS_STUCK_HELP =
    "OFF at the next launch: the render could not go back\nwhile the game runs. Restart the game to apply.";
static const char *const MD_RENDER_OFF_HELP =
    "Upscaler OFF: the game renders as it launched. Pick\nGAME TAA above to change the render resolution.";
#define MD_PAGES 12    /* 0 main, 1 tuning, 2 patches, 3 XML, 4 upscaling, 5 settings, 6 colours, 7 font, 8 layout, 9 themes, 10 banner, 11 selection */
#define MD_MAX_ITEMS 20 /* rows a page can hold; the layout page is the longest */
#define MD_MAX_VALS 32

/* the layout values are stored as thousandths so a theme file stays plain integers */
#define MD_LAY_DIV 1000
#define MD_LAY_ROWS_MIN 3
#define MD_LAY_ROWS_MAX 12
#define MD_LAY_POS_MIN (-MD_LAY_DIV)
#define MD_LAY_POS_MAX (2 * MD_LAY_DIV)
#define MD_LAY_W_MAX 875 /* 896 px: the tile window keeps 128 px of slack for smooth placement */
#define MD_ANCHOR_LEFT 0
#define MD_ANCHOR_CENTER 1
#define MD_ANCHOR_RIGHT 2
#define MD_LAY_DEF_ANCHOR MD_ANCHOR_RIGHT
#define MD_LAY_DEF_X 924 /* the old panel's right edge, as a fraction of the screen: 3550 / 3840 */
#define MD_LAY_ANCHOR_LEFT_X 75
#define MD_LAY_ANCHOR_CENTER_X (MD_LAY_DIV / 2)
#define MD_LAY_ANCHOR_RIGHT_X MD_LAY_DEF_X
#define MD_LAY_DEF_Y 250 /* the old panel's top, as a fraction of the screen: 540 / 2160 */
#define MD_LAY_DEF_W 801 /* 820 px of the 1024-pixel menu canvas */
#define MD_LAY_SIZE_SMALL 0
#define MD_LAY_SIZE_MEDIUM 1
#define MD_LAY_SIZE_LARGE 2
#define MD_LAY_DEF_SIZE MD_LAY_SIZE_MEDIUM
#define MD_LAY_DEF_ROWS 12
#define MD_LAY_DEF_ROW_H 52   /* 60 px of 1152 */
#define MD_LAY_DEF_HEAD_H 178 /* 205 px of 1152 */
#define MD_LAY_DEF_STRIP_H 49 /* 56 px of 1152 */
#define MD_LAY_DEF_PAD 25      /* 26 px of 1024 */
struct md_item
{
    const char *icon, *label;
    int icon_id;
    int nvals;                     /* the values a press steps through; 0: an action row */
    const char *vals[MD_MAX_VALS]; /* vals[nvals], when set: shown only (see above) */
    const char *help;              /* one or two lines ('\n') */
    bool info = false;             /* an action row that only tells something: no chevron */
    bool number = false;           /* a numeric row (vals[] unused) */
    int nmin = 0, nmax = 0, nstep = 1, ndiv = 1;
    bool greyed = false;           /* shown, not changeable now (help says why) */
};
static const char *const MD_GEN_NAMES[3] = {"MOTION", "LSFG", "FSR3"};
enum
{
    MD_ANIM_OFF = 0,
    MD_ANIM_WAVE,
    MD_ANIM_PULSE,
    MD_ANIM_RAINBOW,
    MD_ANIM_TWO_TONE,
    MD_ANIM_NEON,
    MD_ANIM_COUNT
};
static inline bool md_anim_moving(int a)
{
    return a == MD_ANIM_WAVE || a == MD_ANIM_PULSE || a == MD_ANIM_RAINBOW || a == MD_ANIM_NEON;
}
static inline bool md_anim_swapping(int a)
{
    return a == MD_ANIM_TWO_TONE;
}
/* TWO TONE swaps white and the Glow colour every second */
static inline bool md_anim_swap_on(float t)
{
    return ((int)t & 1) != 0;
}
/* the Banner page's text animation speed: 32 is neutral (the old speed) */
static inline float md_banner_speed(int v)
{
    if (v < 0)
        v = 0;
    if (v > 100)
        v = 100;
    if (v <= 32)
        return 0.40f + 0.60f * (float)v / 32.f;
    return 1.f + 1.50f * (float)(v - 32) / 68.f;
}
enum
{
    MD_SEL_GRADIENT = 0,
    MD_SEL_SOLID,
    MD_SEL_EDGES,
    MD_SEL_BORDER,
    MD_SEL_ANIMATED,
    MD_SEL_COUNT
};
enum
{
    MD_SEL_ANIM_RAINBOW = 0,
    MD_SEL_ANIM_SWEEP,
    MD_SEL_ANIM_FLOW,
    MD_SEL_ANIM_WAVE,
    MD_SEL_ANIM_SPARKLE,
    MD_SEL_ANIM_LAVA_LAMP,
    MD_SEL_ANIM_COUNT
};
enum
{
    MD_SEL_DIR_LR = 0,
    MD_SEL_DIR_RL,
    MD_SEL_DIR_TB,
    MD_SEL_DIR_COUNT
};
enum
{
    MD_SEL_SQUARE = 0,
    MD_SEL_ROUNDED,
    MD_SEL_CORNER_COUNT
};
enum
{
    MD_ACCENT_LR = 0,
    MD_ACCENT_RL,
    MD_ACCENT_OFF,
    MD_ACCENT_COUNT
};
enum
{
    MD_BANNER_PALM = 0,
    MD_BANNER_VICE,
    MD_BANNER_DESIGN_COUNT
};
/* Font Awesome 7 Free Solid glyphs for the Aera icon column (Retro keeps the v0.8 icons). */
enum
{
    MDI_ALIGN_CENTER,
    MDI_ALIGN_LEFT,
    MDI_ALIGN_RIGHT,
    MDI_ANCHOR,
    MDI_ARROW_LEFT,
    MDI_ARROW_RIGHT,
    MDI_ARROW_ROTATE_LEFT,
    MDI_ARROWS_LEFT_RIGHT,
    MDI_ARROWS_UP_DOWN,
    MDI_BARS_STAGGERED,
    MDI_BOLT,
    MDI_BORDER_ALL,
    MDI_BORDER_NONE,
    MDI_BORDER_TOP_LEFT,
    MDI_CARET_DOWN,
    MDI_CARET_UP,
    MDI_CLAPPERBOARD,
    MDI_CLOSED_CAPTIONING,
    MDI_CLOUD_SUN_RAIN,
    MDI_COMPRESS,
    MDI_DIAMOND,
    MDI_DISPLAY,
    MDI_DROPLET,
    MDI_EXPAND,
    MDI_EYE,
    MDI_EYE_DROPPER,
    MDI_FILE_CODE,
    MDI_FLOPPY_DISK,
    MDI_FOLDER_OPEN,
    MDI_FONT,
    MDI_FORWARD_FAST,
    MDI_GAUGE_SIMPLE_HIGH,
    MDI_GEAR,
    MDI_GRIP_LINES,
    MDI_HEADING,
    MDI_HIGHLIGHTER,
    MDI_ICONS,
    MDI_IMAGE,
    MDI_INDENT,
    MDI_LAYER_GROUP,
    MDI_LIGHTBULB,
    MDI_LIST,
    MDI_MAGNIFYING_GLASS_PLUS,
    MDI_MOON,
    MDI_PALETTE,
    MDI_PEN_NIB,
    MDI_RECTANGLE_AD,
    MDI_ROCKET,
    MDI_ROTATE_RIGHT,
    MDI_RULER_COMBINED,
    MDI_RULER_HORIZONTAL,
    MDI_RULER_VERTICAL,
    MDI_SCREWDRIVER_WRENCH,
    MDI_SLIDERS,
    MDI_STAR,
    MDI_SUN,
    MDI_SWATCHBOOK,
    MDI_TABLE_CELLS_LARGE,
    MDI_TEXT_HEIGHT,
    MDI_TEXT_WIDTH,
    MDI_TRASH_CAN,
    MDI_TV,
    MDI_USER_SHIELD,
    MDI_WAND_MAGIC_SPARKLES,
    MDI_WAND_SPARKLES,
    MDI_WAVE_SQUARE,
    MDI_WIND,
    MDI_WINDOW_MAXIMIZE,
    MDI_COUNT
};
static const uint32_t MDI_CP[MDI_COUNT] = {
    0xF037, 0xF036, 0xF038, 0xF13D, 0xF060, 0xF061,
    0xF0E2, 0xF07E, 0xF07D, 0xF550, 0xF0E7, 0xF84C,
    0xF850, 0xF853, 0xF0D7, 0xF0D8, 0xE131, 0xF20A,
    0x1F326, 0xF066, 0xF219, 0xE163, 0x1F4A7, 0xF065,
    0x1F441, 0xF1FB, 0xF1C9, 0x1F5AA, 0x1F5C1, 0xF031,
    0xF050, 0xF62A, 0xF013, 0xF7A4, 0xF1DC, 0xF591,
    0xF86D, 0xF03E, 0xF03C, 0xF5FD, 0x1F4A1, 0xF03A,
    0xF00E, 0x1F319, 0x1F3A8, 0xF5AD, 0xF641, 0xF135,
    0xF2F9, 0xF546, 0xF547, 0xF548, 0xF7D9, 0xF1DE,
    0xF006, 0xF185, 0xF5C3, 0xF009, 0xF034, 0xF035,
    0xF2ED, 0xF8E5, 0xF505, 0xE2CA, 0xF72B, 0xF83E,
    0xF72E, 0x1F5D6,
};
static const md_item MD_IT[IT_COUNT] = {
    {"★", "Preset", MDI_STAR, 0, {}, ""}, /* values and help from md_state: the built-in presets and the players' own */
    {"⚡", "Mode", MDI_GAUGE_SIMPLE_HIGH, 5, {"40→120", "60→120", "30→60", "UNLOCKED", "OFF", "OTHER"}, ""}, /* help: MD_MODE_HELP */
    {"✦", "Generator", MDI_WAND_MAGIC_SPARKLES, G6_FSR3 ? 3 : 2, {"MOTION", "LSFG", "FSR3"}, ""},  /* help: MD_GEN_HELP */
    {"◈", "Sharpness", MDI_DIAMOND, 4, {"OFF", "LOW", "MED", "HIGH"},
     "FidelityFX RCAS sharpening on real & generated frames.\nSkips HUD elements. Applies at once (SDR + HDR)."},
    {"☀", "Color & contrast", MDI_PALETTE, 4, {"OFF", "SUBTLE", "VIVID", "CINEMA"},
     "Vibrance & highlight-safe contrast in the RCAS pass.\nApplies at once (SDR + HDR; free when RCAS is on)."},
    {"☰", "Tuning", MDI_SLIDERS, 0, {}, "The HUD, Anti-Lag, scene changes, character guard, LSFG\nsettings - and saving your own preset."},
    {"⚙", "Game patches", MDI_SCREWDRIVER_WRENCH, 0, {}, "Overlay, blur, intro, weather, view, auto-launch and\nyour own XML patches: no PS Patch System needed."},
    {"▣", "HUD", MDI_BARS_STAGGERED, 3, {"DETECT", "ALWAYS", "SOFT", "OTHER"}, ""}, /* help: MD_HUD_HELP */
    {"▦", "UI masks", MDI_LAYER_GROUP, 3, {"ON", "OFF", "SHOW"},
     "ON: the game’s own UI layer keeps all HUD and subtitles\nsharp. OFF: the HUD setting above. SHOW tints it."},
    {"✂", "Scene changes", MDI_CLAPPERBOARD, 2, {"REAL", "BLEND", "MIXED"},
     "Menus, pauses and camera cuts: REAL shows the real\nframe, BLEND generates frames across them anyway."},
    {"◉", "Character guard", MDI_USER_SHIELD, 2, {"ON", "OFF"},
     "The player from the real frame inside their outline:\nno ghosting around them. MOTION (SDR) and LSFG."},
    {"≋", "LSFG flow scale", MDI_WAVE_SQUARE, 4, {"AUTO", "50%", "75%", "100%"},
     "LSFG’s optical-flow resolution: lower is faster.\nApplies at the next launch."},
    {"☀", "LSFG in HDR", MDI_SUN, 2, {"OFF", "ON"}, "Lets LSFG run with HDR output.\nExperimental: tested on a base PS5 only."},
    {"✚", "Save as preset", MDI_FLOPPY_DISK, 0, {}, ""}, /* help from md_state */
    {"▤", "Overlay", MDI_DISPLAY, 4, {"OFF", "STATS", "GAME FPS", "BOTH"},
     "STATS: fps, temperatures, clocks, fan, APU watts (at once).\nGAME FPS: the game’s own counter (next launch)."},
    {"≈", "Motion blur", MDI_WIND, 2, {"ON", "OFF"}, "OFF: no blur smearing the generated frames.\nApplies at the next launch."},
    {"⇥", "Skip intro logos", MDI_FORWARD_FAST, 2, {"OFF", "ON"},
     "Skips the logo movie at startup (ZiZc3’s patch).\nApplies at the next launch."},
    {"☀", "Dynamic weather", MDI_CLOUD_SUN_RAIN, 2, {"OFF", "ON"},
     "Rain, clouds & storms instead of always sunny.\nHSgod’s fix (experimental). At the next launch."},
    {"▦", "Launch res.", MDI_TV, 4, {"QUALITY 1440P", "BALANCED 1260P", "FAST 1188P", "PERF 1116P"},
     "The game’s launch render resolution, upscaled to 4K:\nlower is faster (GPU headroom). At the next launch."},
    {"⚡", "Auto-launch", MDI_ROCKET, 2, {"ON", "OFF"},
     "With the auto-launcher ELF. OFF: launches run without\nframe generation until it is started again."},
    {"◈", "Your XML patches", MDI_FILE_CODE, 0, {},
     "Your own patches in the PS Patch System's XML format,\nfrom /data/ps5-fg-patches/ or its xml_prospero folder."},
    {"▦", "Output", MDI_DISPLAY, 2, {"1440P", "4K"}, ""}, /* help: MD_OUT_HELP */
    {"◷", "Render resolution", MDI_COMPRESS, 3, {"1440P", "1080P", "720P"}, /* from the launch render down (md_page_set) */
     "Below the output, the game’s TAA upscales: more fps, a\nsofter picture. Applies at once (a short hitch)."},
    {"▦", "Upscaling", MDI_EXPAND, 0, {}, "The game’s upscaler, its output (1440p / 4K) and the\nresolution it renders at."},
    {"✦", "Upscaler", MDI_ARROWS_UP_DOWN, MD_UPS_PICK, {}, ""}, /* values and help: MD_UPS_NAMES / MD_UPS_HELP (md_page_set) */
    {"⚡", "Anti-Lag", MDI_BOLT, 2, {"OFF", "ON"},
     "Paces controller input just before GPU/frame deadlines\n(-11 to -20 ms latency, no FPS drop). Applies at once."},
    {"✦", "Upscaler", MDI_ARROWS_UP_DOWN, 2, {"PSSR 35%", "GAME TAA"}, /* a Pro's Upscaler row (md_build_pages) */
     "PSSR 35%: sharpest; small dots can flicker on foliage\nagainst bright sky. GAME TAA: none, softer. Next launch."},
    {"↻", "Keep after restart", MDI_ROTATE_RIGHT, 2, {"OFF", "ON"},
     "ON: these picks come back each launch (one short hitch\nonce loaded)."},
    {"◈", "Texture detail", MDI_MAGNIFYING_GLASS_PLUS, 2, {"OFF", "AUTO"},
     "The game’s own texture LOD bias. AUTO: textures as\nsharp as the render size allows. Applies at once."},
    {"◉", "Field of view", MDI_EYE, 5, {"OFF", "110 %", "120 %", "130 %", "140 %"},
     "Wider third-person view (ZiZc3’s VI-Patch FOV);\nfirst person as shipped. Applies at the next launch."},
    {"▦", "Menu settings", MDI_GEAR, 0, {}, "The menu's theme, layout, colours, icons, header and saved themes."},
    {"✦", "Theme", MDI_SWATCHBOOK, 0, {}, ""}, /* values and help from the theme list */
    {"◈", "Icons", MDI_ICONS, 2, {"ON", "OFF"}, "Show the icon column on the left of each row."},
    {"▤", "Header", MDI_IMAGE, 2, {"IMAGE", "TEXT"}, "The banner art, or a plain gradient header."},
    {"▤", "Banner design", MDI_PALETTE, MD_BANNER_DESIGN_COUNT, {"PALM", "VICE"}, "The banner artwork."},
    {"", "Selector style", MDI_HIGHLIGHTER, 5, {"GRADIENT", "SOLID", "EDGES", "BORDER", "ANIMATED"}, "How the selector looks."},
    {"☀", "Colours", MDI_PALETTE, 0, {}, "Accent, navbar, selection, body, text and description colours."},
    {"✚", "Font size", MDI_TEXT_HEIGHT, 0, {}, "Option, footer, header and description text sizes."},
    {"▦", "Manage themes", MDI_FOLDER_OPEN, 0, {}, "Save or delete your menu themes."},
    {"✚", "Save as theme", MDI_FLOPPY_DISK, 0, {}, ""}, /* help from the theme state */
    {"✕", "Delete theme", MDI_TRASH_CAN, 0, {}, ""}, /* help from the theme state */
    {"↻", "Reset to Luxury", MDI_ARROW_ROTATE_LEFT, 0, {}, "Restore the built-in Luxury look."},
    {"☀", "Accent", MDI_PEN_NIB, 0, {}, "The accent line and the header title."},
    {"▣", "Navbar", MDI_WINDOW_MAXIMIZE, 0, {}, "The page bar between the banner and the rows."},
    {"", "Gradient left", MDI_ARROW_LEFT, 0, {}, "The left end of the gradient."},
    {"", "Gradient right", MDI_ARROW_RIGHT, 0, {}, "The right end of the gradient."},
    {"▤", "Row body", MDI_TABLE_CELLS_LARGE, 0, {}, "The translucent background behind the rows."},
    {"▤", "Footer bar", MDI_RECTANGLE_AD, 0, {}, "The bar behind MADE BY SWORDPDF."},
    {"★", "Text", MDI_FONT, 0, {}, "The row, navbar and footer text."},
    {"☰", "Description", MDI_ALIGN_LEFT, 0, {}, "The help box behind the description."},
    {"◈", "Border 1", MDI_BORDER_ALL, 0, {}, "The first colour of the neon border gradient."},
    {"◈", "Border 2", MDI_BORDER_TOP_LEFT, 0, {}, "The middle colour of the neon border gradient."},
    {"◈", "Border 3", MDI_BORDER_NONE, 0, {}, "The last colour of the neon border gradient."},
    {"▤", "Body top", MDI_CARET_UP, 0, {}, "The top of the Retro panel body."},
    {"▤", "Body bottom", MDI_CARET_DOWN, 0, {}, "The bottom of the Retro panel body."},
    {"☀", "Selection glow", MDI_SUN, 0, {}, "The glow and capsule around the selected row."},
    {"★", "Text", MDI_FONT, 0, {}, "The Retro title, row text and values."},
    {"★", "Preset", MDI_STAR, 4, {"DEFAULT", "SMALL", "MEDIUM", "LARGE", "CUSTOM"}, "Sets all four font sizes together; changing one below shows CUSTOM."},
    {"▤", "Option text", MDI_FONT, 4, {"DEFAULT", "SMALL", "MEDIUM", "LARGE"}, "The row labels, values and their icons."},
    {"▤", "Footer text", MDI_TEXT_HEIGHT, 4, {"DEFAULT", "SMALL", "MEDIUM", "LARGE"}, "The MADE BY SWORDPDF footer."},
    {"▤", "Header text", MDI_HEADING, 4, {"DEFAULT", "SMALL", "MEDIUM", "LARGE"}, "The page name, version and row counter."},
    {"▤", "Description text", MDI_ALIGN_LEFT, 4, {"DEFAULT", "SMALL", "MEDIUM", "LARGE"}, "The help box below the list."},
    {"▦", "Layout and Size", MDI_RULER_COMBINED, 0, {}, "The panel's anchor, position, width, rows and heights.\nAera theme only."},
    {"◈", "Anchor", MDI_ANCHOR, 3, {"LEFT", "CENTER", "RIGHT"},
     "Snaps the panel to that side; Horizontal position fine-tunes it.\nVertical position is the panel's top edge."},
    {"◈", "Horizontal position", MDI_ARROWS_LEFT_RIGHT, 0, {}, "The anchor edge across the screen: 0.000 left, 0.500 centre, 1.000 right.\nNegative values move it further left.", false, true, MD_LAY_POS_MIN, MD_LAY_POS_MAX, 5, MD_LAY_DIV},
    {"◈", "Vertical position", MDI_ARROWS_UP_DOWN, 0, {}, "The panel's top edge down the screen: 0.000 top, 1.000 bottom.", false, true, MD_LAY_POS_MIN, MD_LAY_POS_MAX, 5, MD_LAY_DIV},
    {"▤", "Menu width", MDI_TEXT_WIDTH, 0, {}, "The panel's width, as a fraction of its 1024-pixel canvas.", false, true, 200, MD_LAY_W_MAX, 5, MD_LAY_DIV},
    {"▤", "Menu size", MDI_EXPAND, 3, {"SMALL", "MEDIUM", "LARGE"},
     "Scales the whole Aera menu. LARGE is about 1.3x; width still caps at 896 px."},
    {"▤", "Visible rows", MDI_LIST, 0, {}, "How many rows fit on screen at once; the rest scroll.", false, true, MD_LAY_ROWS_MIN, MD_LAY_ROWS_MAX, 1, 1},
    {"▤", "Row height", MDI_RULER_VERTICAL, 0, {}, "The height of one row, as a fraction of the 1152-pixel canvas.", false, true, 20, 100, 1, MD_LAY_DIV},
    {"▤", "Header height", MDI_RULER_HORIZONTAL, 0, {}, "The banner's height, as a fraction of the 1152-pixel canvas.", false, true, 50, 300, 2, MD_LAY_DIV},
    {"▤", "Page strip height", MDI_GRIP_LINES, 0, {}, "The page bar between the banner and the rows.", false, true, 15, 120, 1, MD_LAY_DIV},
    {"▤", "Horizontal padding", MDI_INDENT, 0, {}, "The panel's inner left and right margin.", false, true, 5, 100, 1, MD_LAY_DIV},
    {"↻", "Reset all positions", MDI_ARROW_ROTATE_LEFT, 0, {}, "Puts the panel back on the right, where it starts."},
    {"↻", "Reset all sizes", MDI_ARROW_ROTATE_LEFT, 0, {}, "Restores the panel's width, rows and heights."},
    {"▦", "Banner", MDI_RECTANGLE_AD, 0, {}, "The header image, its text alignment, glow, tint and darkness."},
    {"◈", "Title align", MDI_ALIGN_CENTER, 3, {"LEFT", "CENTER", "RIGHT"}, "Where FRAME GEN sits in the banner."},
    {"◈", "Subtitle align", MDI_ALIGN_RIGHT, 3, {"LEFT", "CENTER", "RIGHT"}, "Where PS5-MVFG sits in the banner."},
    {"▤", "Subtitle", MDI_CLOSED_CAPTIONING, 2, {"ON", "OFF"}, "Show PS5-MVFG under the title."},
    {"☀", "Text glow", MDI_LIGHTBULB, 0, {}, "How strong the halo around the banner text is.\n0 turns it off; Glow colour sets its colour.", false, true, 0, 100, 1, 1},
    {"☀", "Glow colour", MDI_DROPLET, 0, {}, "The halo's colour. ACCENT follows the theme accent."},
    {"≋", "Title animation", MDI_WAND_MAGIC_SPARKLES, 6, {"OFF", "WAVE", "PULSE", "RAINBOW", "TWO TONE", "NEON"},
     "FRAME GEN: WAVE, PULSE, RAINBOW, TWO TONE or NEON.\nNEON lights the text like a neon tube; TWO TONE swaps white and Glow colour."},
    {"≋", "Subtitle animation", MDI_WAND_SPARKLES, 6, {"OFF", "WAVE", "PULSE", "RAINBOW", "TWO TONE", "NEON"},
     "PS5-MVFG: WAVE, PULSE, RAINBOW, TWO TONE or NEON.\nNEON lights the text like a neon tube; TWO TONE swaps white and Glow colour."},
    {"≋", "Animation speed", MDI_GAUGE_SIMPLE_HIGH, 0, {}, "Title and subtitle animation speed. 32 is the default.", false, true, 0, 100, 1, 1},
    {"≋", "Accent animation", MDI_WAND_MAGIC_SPARKLES, 3, {"LEFT→RIGHT", "RIGHT→LEFT", "OFF"},
     "A sweeping glow along the banner's accent line.\nOff by default."},
    {"☀", "Accent animation colour", MDI_SWATCHBOOK, 0, {}, "The sweep's colour. ACCENT follows the theme accent."},
    {"☀", "Tint", MDI_EYE_DROPPER, 0, {}, "Blends a palette colour over the banner image."},
    {"▤", "Darken", MDI_MOON, 0, {}, "Darkens the banner image behind the text.", false, true, 0, 100, 1, 1},
    {"↻", "Reset banner", MDI_ARROW_ROTATE_LEFT, 0, {}, "Restores the banner's default look."},
    {"≋", "Selector", MDI_HIGHLIGHTER, 0, {}, "The selector's fill, edges, border or animation."},
    {"", "Opacity", MDI_EYE, 0, {}, "How strong the selector fill or lines are.", false, true, 0, 100, 1, 1},
    {"", "Glow", MDI_SUN, 0, {}, "A soft halo around the selector.", false, true, 0, 100, 1, 1},
    {"", "Selector colour", MDI_PALETTE, 0, {}, "The colour of the solid fill, brackets or border."},
    {"", "Gradient direction", MDI_ARROWS_LEFT_RIGHT, 3, {"LEFT→RIGHT", "RIGHT→LEFT", "TOP→BOTTOM"}, "Which way the selector gradient runs."},
    {"", "Edge/Border width", MDI_RULER_HORIZONTAL, 0, {}, "How thick the brackets or border are.", false, true, 1, 6, 1, 1},
    {"", "Bracket length", MDI_GRIP_LINES, 0, {}, "How far the bracket arms reach in.", false, true, 10, 100, 1, 1},
    {"", "Border corners", MDI_BORDER_TOP_LEFT, 2, {"SQUARE", "ROUNDED"}, "The shape of the selector border."},
    {"", "Animation", MDI_WAND_MAGIC_SPARKLES, 6, {"RAINBOW", "SWEEP", "FLOW", "WAVE", "SPARKLE", "LAVA LAMP"}, "The selector animation."},
    {"", "Animation speed", MDI_GAUGE_SIMPLE_HIGH, 0, {}, "0 is slowest, 100 is fastest.", false, true, 0, 100, 1, 1},
    {"", "Animation strength", MDI_BOLT, 0, {}, "How strong the sweep, flow or wave is.", false, true, 0, 100, 1, 1},
    {"", "Glow colour", MDI_DROPLET, 0, {}, "The glow's colour. ACCENT follows the theme accent."},
    {"", "Animation colour", MDI_SWATCHBOOK, 0, {}, "The sweep, flow or wave highlight colour."},
    {"↻", "Reset selector", MDI_ARROW_ROTATE_LEFT, 0, {}, "Restores the selector's default style, colours and animation."},
};
/* the Render resolution row's values, the highest first: the row starts at the one the game launched with */
static const char *const MD_RENDER_VALS[3] = {"1440P", "1080P", "720P"};
/* the help of the rows whose values differ most: one a value */
static const char *const MD_MODE_HELP[6] = {
    "40 real fps, 2 generated after each: 120 Hz output.\nA 120 Hz screen. Applies at once.",
    "60 real fps, 1 generated after each: 120 Hz output. A\n120 Hz screen; dips in busy places. Applies at once.",
    "30 real fps, 1 generated after each: 60 on screen.\nAt once on a 120 Hz output; else at the next launch.",
    "No 30 fps cap and no frame generation: real frames\nonly, as fast as the game runs. Applies at once.",
    "No frame generation: the game’s own 30 fps, real\nframes only. The frame rate: at the next launch.",
    "Your /data switches make a mix no mode stands for.\nLeft / right picks a mode."};
static const char *const MD_GEN_HELP[3] = {
    "The game’s own motion vectors: the sharpest picture.\nThe character guard (Tuning) keeps the player clean.",
    "Lossless Scaling’s frame generation: the cleanest HUD\nand menus. Its flow scale (Tuning) sets its cost.",
    "AMD FidelityFX FSR 3.1 frame generation: sharp, and\nnative in HDR."};
static const char *const MD_HUD_HELP[4] = {
    "The minimap and HUD from the real frame while they\nare seen, their rectangles kept sharp.",
    "The minimap and HUD boxes always from the real frame.\nBest in HDR, where seeing them is harder.",
    "As DETECT, but the HUD rectangles are generated with\nthe rest instead of taken from the real frame.",
    "ALWAYS with generated HUD rectangles (set in /data).\nLeft / right picks one of the three."};

/* the Output row's help: [the value][the output the game runs at now: as chosen, or the other one]; live, through the
 * game's reset (upscale_live.inc) */
static const char *const MD_OUT_HELP[2][2] = {
    {"The game’s own 2560x1440, at the render size below.\nApplies at once (the game resets: a short hitch).",
     "Back to 1440p at the game’s next reset (a moment).\nStays at 4K if the game cannot reset now."},
    {"The game’s TAA upscales to 3840x2160 from 1080p or\n720p below. Applies at once. Costs GPU time.",
     "4K at the game’s next reset (a moment). The render\ngoes to 1080p. Costs GPU time."}};
/* the Output row greyed: Upscaler OFF */
static const char *const MD_OUT_OFF_HELP =
    "The game’s own 1440p, no upscaling.\nPick GAME TAA for 4K.";
/* ... the game did not launch at its own 1440p (a launch size set by hand), or its upscaler is not hooked */
static const char *const MD_OUT_NOLIVE_HELP =
    "4K output needs the game’s own 1440p launch:\nrestart the game (the menu set it back to 1440p).";
/* ... PSSR runs */
static const char *const MD_OUT_PSSR_HELP = "PSSR upscales to the game’s own output.\nShown only.";

/* what the pages are built from */
struct md_state
{
    int v[IT_COUNT]; /* the values; v[IT_PRESET] indexes preset_names */
    bool hdr;
    int npresets;                          /* the presets a press steps through */
    const char *preset_names[MD_MAX_VALS]; /* [npresets]: the shown-only name (CUSTOM / STOCK) */
    const char *preset_help, *save_help;
    int out_now; /* the output the game runs at (OUT_*), -1: not known */
    int render_top; /* the Render resolution row: its first value (MD_RENDER_VALS), the launch render; -1 no row */
    bool render_off; /* the Render resolution row greyed: Upscaler OFF */
    bool out_off;    /* the Output row greyed: Upscaler OFF, or no live output */
    bool ups_stuck;  /* Upscaler OFF picked, but the hook stays in until the next launch (upscale_live.inc) */
    bool ups_greyed; /* the Upscaler row can change nothing (no live upscaler, or another launch render) */
    bool pro;        /* a PS5 Pro: its Upscaler row is PSSR 35% / GAME TAA (next launch) while one of them runs */
    bool pro_taa;    /* this launch runs the Pro's TAA mode: live control of the game's TAA is on by itself */
    /* when set (menu.inc, with what runs now): the Upscaler and Render rows' help, the greyed Output row's help */
    const char *ups_help = nullptr, *render_help = nullptr, *out_off_help = nullptr;
};
/* pages 0-2 and 4: the rows that apply now (md_build_pages), with the item each one is; page 3 is built in menu.inc,
 * pages 5-9 (Menu settings, colours, font size, layout, themes) by menu_theme.inc */
static md_item g_md_rows[MD_PAGES][MD_MAX_ITEMS];
static int g_md_rowid[MD_PAGES][MD_MAX_ITEMS];
static volatile int g_md_rcount[MD_PAGES] = {};
/* page 3, the players' own XML patches: rows built at run time from the list the payload writes at launch (menu.inc
 * mx_build_rows; menu_preview.cpp fills samples). Every vals[] slot always points at a string. */
static md_item g_md_xitems[MD_MAX_ITEMS];
static volatile int g_md_xcount = 0;

static void md_page_set(int page, const int *ids, int n, const md_state &s)
{
    for (int i = 0; i < n && i < MD_MAX_ITEMS; i++)
    {
        const int id = ids[i];
        md_item it = MD_IT[id];
        const int v = s.v[id];
        if (id == IT_PRESET)
        {
            it.nvals = s.npresets;
            for (int j = 0; j < MD_MAX_VALS; j++)
                it.vals[j] = j <= s.npresets && s.preset_names[j] ? s.preset_names[j] : "";
            it.help = s.preset_help ? s.preset_help : "";
        }
        else if (id == IT_MODE)
            it.help = MD_MODE_HELP[v >= 0 && v <= MODE_OTHER ? v : 0];
        else if (id == IT_GEN)
            it.help = MD_GEN_HELP[v >= 0 && v <= GEN_FSR3 ? v : 0];
        else if (id == IT_HUD)
            it.help = MD_HUD_HELP[v >= 0 && v <= HUD_OTHER ? v : 0];
        else if (id == IT_SAVE)
            it.help = s.save_help ? s.save_help : "";
        else if (id == IT_OUTPUT)
        {
            const int o = v == OUT_4K ? OUT_4K : OUT_1440;
            it.help = MD_OUT_HELP[o][s.out_now >= 0 && s.out_now != o];
            if (s.out_off)
                it.greyed = true, it.help = s.out_off_help ? s.out_off_help : MD_OUT_OFF_HELP;
        }
        else if (id == IT_RENDER)
        {
            const int top = s.render_top > 0 && s.render_top < 3 ? s.render_top : 0;
            it.nvals = 3 - top;
            for (int j = 0; j < MD_MAX_VALS; j++)
                it.vals[j] = j < it.nvals ? MD_RENDER_VALS[top + j] : nullptr;
            if (s.render_off)
                it.greyed = true, it.help = s.pro && s.v[IT_UPSCALER] == UPS_PSSR ? MD_RENDER_PSSR_PRO_HELP : MD_RENDER_OFF_HELP;
            else if (s.render_help)
                it.help = s.render_help;
        }
        else if (id == IT_UPSCALER) /* the ones past MD_UPS_PICK: shown only */
        {
            for (int j = 0; j < MD_MAX_VALS; j++)
                it.vals[j] = j < UPS_COUNT ? MD_UPS_NAMES[j] : nullptr;
            it.help = s.ups_help                  ? s.ups_help
                      : v == UPS_OFF && s.ups_stuck ? MD_UPS_STUCK_HELP
                                                    : MD_UPS_HELP[v >= 0 && v < UPS_COUNT ? v : UPS_OFF];
            if (s.ups_greyed)
                it.greyed = true;
            if (v == UPS_PSSR) /* PSSR kept by hand: shown, not changeable here */
                it.greyed = true;
        }
        else if (id == IT_TAAMODE) /* a Pro's Upscaler row: what runs now, or what the next launch runs */
        {
            const int now = s.pro_taa ? 1 : 0, pick = v == 1 ? 1 : 0;
            if (pick != now)
                it.help = MD_UPS_PRO_NEXT_HELP[pick];
            else if (pick == 1 && s.ups_help)
                it.help = s.ups_help; /* GAME TAA: the sizes it runs at now */
        }
        g_md_rows[page][i] = it;
        g_md_rowid[page][i] = id;
    }
    g_md_rcount[page] = n < MD_MAX_ITEMS ? n : MD_MAX_ITEMS;
}
/* the four pages from the values: rows that do not apply now are left out (the character guard runs with MOTION and
 * LSFG in SDR, LSFG's rows show with LSFG, "LSFG in HDR" in HDR only) */
static void md_build_pages(const md_state &s)
{
    static const int MAIN[] = {IT_PRESET, IT_MODE, IT_GEN, IT_RCAS, IT_COLOR, IT_TUNING, IT_UPSCALE, IT_SETTINGS,
                               IT_PATCHES};
    /* no Launch resolution row (2026-12-04): the game launches at its own size and RENDER RESOLUTION (Upscaling)
     * picks the render live - live changes only go down from the launch size, so a lower launch only took sizes
     * away. /data/ps5-fg-profile-balanced / -fast / -perf set by hand still work (patches.inc); the menu clears them
     * when it writes the settings. */
    static const int PATCHES[] = {IT_OVERLAY, IT_BLUR, IT_SKIPINTRO, IT_WEATHER, IT_FOV, IT_AUTO, IT_XML};
    const int npatches = (int)(sizeof(PATCHES) / sizeof(PATCHES[0]));
    const int gen = s.v[IT_GEN];
    int tuning[MD_MAX_ITEMS], n = 0;
    tuning[n++] = IT_HUD;
    if (gen != GEN_LSFG || s.hdr) /* MOTION, FSR3 and LSFG in HDR read the exact UI masks */
        tuning[n++] = IT_UIMASK;
    tuning[n++] = IT_SCENE;
    if (gen == GEN_LSFG || (gen == GEN_MOTION && !s.hdr))
        tuning[n++] = IT_GUARD;
    if (gen == GEN_LSFG)
        tuning[n++] = IT_FLOW;
    if (gen == GEN_LSFG && s.hdr)
        tuning[n++] = IT_LSFGHDR;
    tuning[n++] = IT_ANTILAG;
    tuning[n++] = IT_SAVE;
    md_page_set(0, MAIN, (int)(sizeof(MAIN) / sizeof(MAIN[0])), s);
    md_page_set(1, tuning, n, s);
    md_page_set(2, PATCHES, npatches, s);
    /* no Render resolution row without the live render resolution in this session (another upscaler, or the hook
     * could not go in) */
    /* the Upscaling page: one Upscaler row. A Pro running PSSR 35% or the TAA mode: PSSR 35% / GAME TAA, next launch
     * (IT_TAAMODE); otherwise the main's OFF / GAME TAA, live. Every row is shown; one that cannot change now is
     * greyed with the reason (md_page_set) */
    int up[6], m = 0;
    up[m++] = s.pro && (s.pro_taa || s.v[IT_UPSCALER] == UPS_PSSR) ? IT_TAAMODE : IT_UPSCALER;
    up[m++] = IT_OUTPUT;
    if (s.render_top >= 0)
        up[m++] = IT_RENDER, up[m++] = IT_LODBIAS; /* #195: texture detail, with the live render only */
    up[m++] = IT_ULKEEP;
    md_page_set(4, up, m, s);
}
/* the row an item is on (-1: not on that page now) */
static inline int md_row_of(int page, int id)
{
    for (int i = 0; page >= 0 && page < MD_PAGES && page != 3 && i < g_md_rcount[page]; i++)
        if (g_md_rowid[page][i] == id)
            return i;
    return -1;
}

/* what one picture of the menu shows */
#define MD_COLOR_COUNT 28
enum
{
    MD_ACCENT,
    MD_NAV,
    MD_SEL_L,
    MD_SEL_R,
    MD_BODY,
    MD_FOOTCOL,
    MD_TEXT,
    MD_DESC,
    MD_COL_COUNT
};
enum
{
    MD_R_BORDER1,
    MD_R_BORDER2,
    MD_R_BORDER3,
    MD_R_BODY0,
    MD_R_BODY1,
    MD_R_GLOW,
    MD_R_TEXT,
    MD_R_COL_COUNT
};
struct md_layout
{
    int anchor;
    float x, y, width; /* x/y are the screen fraction of the anchor edge/top; width is of the 1024px canvas */
    int size;          /* SMALL / MEDIUM / LARGE */
    int rows;          /* visible rows */
    float row_h, header_h, strip_h, pad; /* fractions of MD_LAY_H, MD_LAY_H, MD_LAY_H, MD_W */
};
static inline md_layout md_layout_default()
{
    md_layout l = {};
    l.anchor = MD_LAY_DEF_ANCHOR;
    l.x = (float)MD_LAY_DEF_X / MD_LAY_DIV;
    l.y = (float)MD_LAY_DEF_Y / MD_LAY_DIV;
    l.width = (float)MD_LAY_DEF_W / MD_LAY_DIV;
    l.size = MD_LAY_DEF_SIZE;
    l.rows = MD_LAY_DEF_ROWS;
    l.row_h = (float)MD_LAY_DEF_ROW_H / MD_LAY_DIV;
    l.header_h = (float)MD_LAY_DEF_HEAD_H / MD_LAY_DIV;
    l.strip_h = (float)MD_LAY_DEF_STRIP_H / MD_LAY_DIV;
    l.pad = (float)MD_LAY_DEF_PAD / MD_LAY_DIV;
    return l;
}
struct md_theme
{
    int col[MD_COL_COUNT];
    int retro[MD_R_COL_COUNT];
    int sel_style, icons, header;
    int style; /* 0 Aera/Luxury, 1 Retro neon */
    int body_alpha, desc_alpha;
    float opt_scale, foot_scale, head_scale, desc_scale;
    md_layout layout;
    int banner_title_align, banner_sub_align, banner_subtitle;
    int banner_glow, banner_glow_col, banner_tint, banner_darken;
    int banner_design;
    int banner_anim_title, banner_anim_sub, banner_anim_speed;
    int banner_accent_anim, banner_accent_col;
    int sel_opacity, sel_glow, sel_glow_col, sel_col, sel_dir, sel_width, sel_bracket, sel_corners;
    int sel_anim, sel_anim_speed, sel_anim_strength, sel_anim_col;
};
static inline md_theme md_theme_default()
{
    md_theme t = {};
    t.col[MD_ACCENT] = 1;  /* cyan */
    t.col[MD_NAV] = 13;    /* black */
    t.col[MD_SEL_L] = 0;   /* blue */
    t.col[MD_SEL_R] = 15;  /* dark blue */
    t.col[MD_BODY] = 13;   /* black */
    t.col[MD_FOOTCOL] = 13; /* black */
    t.col[MD_TEXT] = 11;   /* white */
    t.col[MD_DESC] = 13;   /* black */
    t.retro[MD_R_BORDER1] = 9;  /* magenta */
    t.retro[MD_R_BORDER2] = 10; /* violet */
    t.retro[MD_R_BORDER3] = 16; /* neon cyan */
    t.retro[MD_R_BODY0] = 17;
    t.retro[MD_R_BODY1] = 18;
    t.retro[MD_R_GLOW] = 9;
    t.retro[MD_R_TEXT] = 11;
    t.sel_style = MD_SEL_GRADIENT;
    t.icons = 1, t.header = 1, t.style = 0;
    t.sel_opacity = 100, t.sel_glow = 0, t.sel_glow_col = 0, t.sel_col = 0, t.sel_dir = MD_SEL_DIR_LR;
    t.sel_width = 2, t.sel_bracket = 35, t.sel_corners = MD_SEL_SQUARE;
    t.sel_anim = MD_SEL_ANIM_RAINBOW, t.sel_anim_speed = 50, t.sel_anim_strength = 50, t.sel_anim_col = 11;
    t.body_alpha = 180, t.desc_alpha = 220;
    t.opt_scale = t.foot_scale = t.head_scale = t.desc_scale = 1.f;
    t.layout = md_layout_default();
    t.banner_design = MD_BANNER_PALM;
    t.banner_title_align = t.banner_sub_align = 1;
    t.banner_subtitle = 1;
    t.banner_glow = t.banner_glow_col = t.banner_tint = t.banner_darken = 0;
    t.banner_anim_title = t.banner_anim_sub = MD_ANIM_OFF;
    t.banner_anim_speed = 32;
    t.banner_accent_anim = MD_ACCENT_OFF;
    t.banner_accent_col = 0;
    return t;
}
static const float MD_TEXT_SCALES[4] = {1.f, 0.9f, 1.16f, 1.30f};
static const float MD_FOOT_SCALES[4] = {1.16f, 1.f, 1.30f, 1.42f};
static const float MD_DESC_SCALES[4] = {1.16f, 1.f, 1.30f, 1.42f};
static const float MD_MENU_SCALES[3] = {0.85f, 1.f, 1.30f};
struct md_view
{
    int page; /* 0 main, 1 tuning, 2 patches, 3 XML, 4 upscaling, 5 settings, 6 colours, 7 font, 8 layout, 9 themes */
    int sel, scroll;        /* the selected row, and the first row on screen */
    int vals[MD_MAX_ITEMS]; /* the page's values, a row each */
    int real_fps, gen_fps;  /* < 0: still measuring */
    bool hdr;
    float anim; /* seconds the menu has been open, for the banner animations */
    md_theme theme;
};
/* the tile window the last render used: the compositor blends the picture there (menu.inc) */
static uint32_t g_md_region_tx = MD_TX0, g_md_region_ty = MD_TY0, g_md_region_th = MD_TH;
static inline const md_item *md_page_items(int page, int *count)
{
    if (page == 3)
    {
        *count = g_md_xcount;
        return g_md_xitems;
    }
    const int p = page >= 0 && page < MD_PAGES ? page : 0;
    *count = g_md_rcount[p];
    return g_md_rows[p];
}

/* ---- small maths without libm ---- */
struct md_rgb
{
    float r, g, b;
};
static const md_rgb MD_MAG = {255, 47, 214}, MD_CYAN = {46, 230, 255}, MD_VIOLET = {150, 90, 255};
static const md_rgb MD_WHITE = {255, 255, 255};
struct md_color
{
    const char *name;
    md_rgb rgb;
};
static const md_color MD_COLORS[MD_COLOR_COUNT] = {
    {"BLUE", {37, 114, 255}},     {"CYAN", {0, 186, 255}},      {"TEAL", {0, 200, 180}},
    {"GREEN", {40, 200, 90}},     {"LIME", {150, 220, 50}},     {"YELLOW", {255, 210, 50}},
    {"ORANGE", {255, 140, 40}},   {"RED", {235, 55, 75}},       {"PINK", {255, 95, 170}},
    {"MAGENTA", {255, 47, 214}},  {"PURPLE", {150, 90, 255}},   {"WHITE", {235, 240, 248}},
    {"GREY", {140, 150, 165}},    {"BLACK", {8, 10, 14}},       {"NAVY", {0, 92, 150}},
    {"DARK BLUE", {9, 34, 119}},  {"NEON CYAN", {46, 230, 255}}, {"BODY TOP", {27, 15, 51}},
    {"BODY BOTTOM", {10, 18, 34}},
    {"NEON BLUE", {40, 110, 255}},    {"NEON GREEN", {40, 255, 110}},  {"NEON LIME", {170, 255, 55}},
    {"NEON YELLOW", {255, 235, 50}},  {"NEON ORANGE", {255, 140, 25}}, {"NEON RED", {255, 50, 65}},
    {"NEON PINK", {255, 55, 180}},    {"NEON MAGENTA", {255, 40, 225}}, {"NEON PURPLE", {170, 70, 255}},
};

static inline float md_clip01(float v)
{
    return v < 0.f ? 0.f : v > 1.f ? 1.f : v;
}
static inline float md_abs(float v)
{
    return v < 0.f ? -v : v;
}
static inline float md_max(float a, float b)
{
    return a > b ? a : b;
}
static inline float md_min(float a, float b)
{
    return a < b ? a : b;
}
static inline float md_sqrt(float v)
{
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v)));
}
/* e^x for x <= 0 (0 below -30): 2^(x log2 e), a degree-5 polynomial for the fraction */
static inline float md_exp(float x)
{
    if (x < -30.f)
        return 0.f;
    const float t = x * 1.44269504f;
    int i = (int)t;
    if ((float)i > t)
        i--;
    const float f = t - (float)i;
    const float p =
        1.f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    union
    {
        uint32_t u;
        float v;
    } s;
    s.u = (uint32_t)(i + 127) << 23;
    return p * s.v;
}
static inline md_rgb md_mix(md_rgb a, md_rgb b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
/* the canvas being drawn: the menu's (MD_W x MD_H) or the stats overlay's (MS_W x MS_H); one drawing thread */
static int g_md_cw = MD_W, g_md_ch = MD_H;
/* signed distance to a rounded rectangle (centre, half extents, corner radius) */
static inline float md_sd_rrect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    const float qx = md_abs(px - cx) - (hw - r), qy = md_abs(py - cy) - (hh - r);
    const float ox = md_max(qx, 0.f), oy = md_max(qy, 0.f);
    return md_sqrt(ox * ox + oy * oy) + md_min(md_max(qx, qy), 0.f) - r;
}
/* the border gradient: magenta top-left -> violet -> cyan bottom-right */
static md_rgb g_md_g0 = {255, 47, 214}, g_md_g1 = {150, 90, 255}, g_md_g2 = {46, 230, 255};
static inline md_rgb md_grad(float px, float py)
{
    const float t = md_clip01(px / (float)g_md_cw * 0.55f + py / (float)g_md_ch * 0.45f);
    return t < 0.5f ? md_mix(g_md_g0, g_md_g1, t / 0.5f) : md_mix(g_md_g1, g_md_g2, (t - 0.5f) / 0.5f);
}

/* ---- the canvas: MD_W x MD_H, premultiplied RGBA, 0..65535 = 0..1 ---- */
static inline void md_over(uint16_t *c, md_rgb k, float a)
{
    if (!(a > 0.0004f))
        return;
    if (a > 1.f)
        a = 1.f;
    const float s = a * (65535.f / 255.f), t = 1.f - a;
    c[0] = (uint16_t)(k.r * s + (float)c[0] * t + 0.5f);
    c[1] = (uint16_t)(k.g * s + (float)c[1] * t + 0.5f);
    c[2] = (uint16_t)(k.b * s + (float)c[2] * t + 0.5f);
    c[3] = (uint16_t)(a * 65535.f + (float)c[3] * t + 0.5f);
}
static inline uint16_t *md_px(uint16_t *cv, int x, int y)
{
    return cv + ((size_t)y * (size_t)g_md_cw + (size_t)x) * 4u;
}
static inline void md_box(int &x0, int &y0, int &x1, int &y1)
{
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > g_md_cw)
        x1 = g_md_cw;
    if (y1 > g_md_ch)
        y1 = g_md_ch;
}

/* ---- text ---- */
static uint32_t md_utf8(const char *&s)
{
    const uint8_t c = (uint8_t)*s++;
    if (c < 0x80)
        return c;
    int more = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    uint32_t cp = more == 1 ? (c & 0x1Fu) : more == 2 ? (c & 0x0Fu) : (c & 0x07u);
    while (more-- > 0 && (*s & 0xC0) == 0x80)
        cp = (cp << 6) | ((uint8_t)*s++ & 0x3Fu);
    return cp;
}
static const mf_glyph *md_glyph(int font, uint32_t cp)
{
    const mf_font &f = g_mf_atlas->fonts[font];
    for (uint32_t i = f.first; i < (uint32_t)f.first + f.count; i++)
        if (g_mf_atlas->glyphs[i].cp == cp)
            return &g_mf_atlas->glyphs[i];
    return nullptr;
}
/* a string's width: advances plus the letter spacing between them (one line) */
static float g_md_scale = 1.f;
static float md_text_w(int font, const char *s, float sp)
{
    float w = 0.f;
    int n = 0;
    while (*s && *s != '\n')
    {
        const mf_glyph *g = md_glyph(font, md_utf8(s));
        if (g)
            w += g->adv * g_md_scale, n++;
    }
    return w + (n > 1 ? sp * g_md_scale * (float)(n - 1) : 0.f);
}
/* s if it fits w px (one line, no letter spacing), else its start with "..." in out (cut between characters) */
static const char *md_fit(int font, const char *s, float w, char *out, size_t cap)
{
    if (md_text_w(font, s, 0.f) <= w)
        return s;
    size_t n = strlen(s);
    while (n > 0)
    {
        do /* back to a character's first byte */
            n--;
        while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80);
        if (n + 4 > cap)
            continue;
        memcpy(out, s, n);
        memcpy(out + n, "...", 4);
        if (md_text_w(font, out, 0.f) <= w)
            return out;
    }
    return "...";
}
/* a row's label in capitals, as the values and titles are (2026-12-03: every text of the menu but the two help lines
 * is in capitals). ASCII letters only: the bytes of a longer UTF-8 character are left as they are. Rows built at run
 * time (presets, the players' XML patches) come through here too. */
static const char *md_caps(const char *s, char *out, size_t cap)
{
    size_t i = 0;
    for (; s[i] && i + 1 < cap; i++)
        out[i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
    out[i] = 0;
    return out;
}
enum
{
    MD_PLAIN,
    MD_TITLE_GRAD /* white -> pink downwards (the title) */
};
static md_rgb g_md_tg0 = {255, 255, 255}, g_md_tg1 = {255, 170, 235};
static float g_md_text_a = 1.f; /* text opacity (md_stext's shadow) */
static float md_glyph_cov(const mf_glyph *g, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->w || y >= g->h)
        return 0.f;
    const uint32_t n = (uint32_t)(y * g->w + x);
    return (float)((g_mf_atlas->bits[g->off + (n >> 1)] >> ((n & 1u) * 4u)) & 15u);
}
static void md_glyph_blit(uint16_t *cv, const mf_glyph *g, int ox, int oy, md_rgb k, int style)
{
    if (g_md_scale > 0.999f && g_md_scale < 1.001f)
    {
        for (int j = 0; j < g->h; j++)
        {
            const int y = oy + g->yoff + j;
            if (y < 0 || y >= g_md_ch)
                continue;
            md_rgb kk = k;
            if (style == MD_TITLE_GRAD)
                kk = md_mix(g_md_tg0, g_md_tg1, md_clip01(((float)y + 0.5f - (MD_INSET + 50)) / 80.f));
            for (int i = 0; i < g->w; i++)
            {
                const int x = ox + g->xoff + i;
                if (x < 0 || x >= g_md_cw)
                    continue;
                const uint32_t n = (uint32_t)(j * g->w + i);
                const uint32_t v = (g_mf_atlas->bits[g->off + (n >> 1)] >> ((n & 1u) * 4u)) & 15u;
                if (v)
                    md_over(md_px(cv, x, y), kk, (float)v * (g_md_text_a / 15.f));
            }
        }
        return;
    }
    const int w = (int)(g->w * g_md_scale + 0.5f), h = (int)(g->h * g_md_scale + 0.5f);
    const int dx0 = ox + (int)(g->xoff * g_md_scale + (g_md_scale < 1.f ? -0.5f : 0.5f));
    const int dy0 = oy + (int)(g->yoff * g_md_scale + (g_md_scale < 1.f ? -0.5f : 0.5f));
    for (int j = 0; j < h; j++)
    {
        const int y = dy0 + j;
        if (y < 0 || y >= g_md_ch)
            continue;
        md_rgb kk = k;
        if (style == MD_TITLE_GRAD)
            kk = md_mix(g_md_tg0, g_md_tg1, md_clip01(((float)y + 0.5f - (MD_INSET + 50)) / 80.f));
        for (int i = 0; i < w; i++)
        {
            const int x = dx0 + i;
            if (x < 0 || x >= g_md_cw)
                continue;
            const float sx = ((float)i + 0.5f) / g_md_scale - 0.5f;
            const float sy = ((float)j + 0.5f) / g_md_scale - 0.5f;
            const int ix = (int)sx, iy = (int)sy;
            const float fx = sx - (float)ix, fy = sy - (float)iy;
            const float v = md_glyph_cov(g, ix, iy) * (1.f - fx) * (1.f - fy) +
                            md_glyph_cov(g, ix + 1, iy) * fx * (1.f - fy) +
                            md_glyph_cov(g, ix, iy + 1) * (1.f - fx) * fy +
                            md_glyph_cov(g, ix + 1, iy + 1) * fx * fy;
            if (v > 0.05f)
                md_over(md_px(cv, x, y), kk, v * (g_md_text_a / 15.f));
        }
    }
}
/* one line of text with its pen at (x, y) (left, ascender); returns the pen's end */
static float md_text(uint16_t *cv, int font, float x, float y, const char *s, md_rgb k, float sp, int style = MD_PLAIN)
{
    float pen = x;
    while (*s && *s != '\n')
    {
        const mf_glyph *g = md_glyph(font, md_utf8(s));
        if (!g)
            continue;
        if (g->w)
            md_glyph_blit(cv, g, (int)(pen + 0.5f), (int)(y + 0.5f), k, style);
        pen += (g->adv + sp) * g_md_scale;
    }
    return pen;
}
static void md_image(uint16_t *cv, const mf_image &im, int x, int y, md_rgb k, float amul)
{
    for (int j = 0; j < im.h; j++)
    {
        const int py = y + im.yoff + j;
        if (py < 0 || py >= g_md_ch)
            continue;
        for (int i = 0; i < im.w; i++)
        {
            const int px = x + im.xoff + i;
            const uint8_t v = im.a[j * im.w + i];
            if (v && px >= 0 && px < g_md_cw)
                md_over(md_px(cv, px, py), k, (float)v * (amul / 255.f));
        }
    }
}

/* ---- shapes ---- */
static void md_dot(uint16_t *cv, float cx, float cy, md_rgb k, float r)
{
    int x0 = (int)(cx - r - 2), y0 = (int)(cy - r - 2), x1 = (int)(cx + r + 3), y1 = (int)(cy + r + 3);
    md_box(x0, y0, x1, y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
        {
            const float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            md_over(md_px(cv, x, y), k, md_clip01(r + 0.5f - md_sqrt(dx * dx + dy * dy)));
        }
}
/* a horizontal hairline at y (anti-aliased over w px), between x0 and x1 (exclusive, pixel centres) */
static void md_hline(uint16_t *cv, float yl, float w, float xa, float xb, md_rgb k, float amul, bool grad)
{
    int x0 = (int)xa, y0 = (int)(yl - w - 1), x1 = (int)xb + 1, y1 = (int)(yl + w + 2);
    md_box(x0, y0, x1, y1);
    for (int y = y0; y < y1; y++)
    {
        const float a = md_clip01(1.f - md_abs((float)y + 0.5f - yl) / w) * amul;
        if (a <= 0.f)
            continue;
        for (int x = x0; x < x1; x++)
        {
            const float px = (float)x + 0.5f;
            if (px > xa && px < xb)
                md_over(md_px(cv, x, y), grad ? md_grad(px, (float)y + 0.5f) : k, a);
        }
    }
}
/* a rounded "pill" shape: outer glow (glow_a * e^(-d / glow_r)), fill, stroke - each optional (0) */
static void md_capsule(uint16_t *cv, float cx, float cy, float hw, float hh, float r, md_rgb k, float glow_a,
                       float glow_r, float fill_a, float stroke_a, float stroke_w)
{
    const float m = glow_a > 0.f ? glow_r * 7.f : 3.f;
    int x0 = (int)(cx - hw - m), y0 = (int)(cy - hh - m), x1 = (int)(cx + hw + m + 1), y1 = (int)(cy + hh + m + 1);
    md_box(x0, y0, x1, y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
        {
            const float d = md_sd_rrect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, r);
            uint16_t *c = md_px(cv, x, y);
            if (glow_a > 0.f && d > 0.f)
                md_over(c, k, glow_a * md_exp(-d / glow_r));
            if (fill_a > 0.f)
                md_over(c, k, md_clip01(0.5f - d) * fill_a);
            if (stroke_a > 0.f)
                md_over(c, k, md_clip01(1.f - md_abs(d + stroke_w) / stroke_w) * stroke_a);
        }
}
/* a numeric row's slider: the track, the filled part, and the handle (frac 0..1) */
static void md_slider(uint16_t *cv, float xa, float xb, float cy, float frac, bool selected, bool greyed, md_rgb fg,
                      md_rgb accent, float s)
{
    if (xb - xa < 8.f * s)
        return;
    const float hw = (xb - xa) * 0.5f, cx = (xa + xb) * 0.5f;
    const float hh = 5.f * s, r = hh;
    md_capsule(cv, cx, cy, hw, hh, r, greyed ? fg : accent, 0.f, 0.f,
               greyed ? 0.10f : selected ? 0.22f : 0.14f, 0.f, 0.f);
    md_capsule(cv, cx, cy, hw, hh, r, fg, 0.f, 0.f, 0.f, greyed ? 0.35f : selected ? 0.85f : 0.45f, 1.2f * s);
    const float kx = xa + (xb - xa) * frac;
    if (kx > xa + 1.f)
        md_capsule(cv, (xa + kx) * 0.5f, cy, (kx - xa) * 0.5f, hh - 1.2f * s, hh - 1.2f * s, greyed ? fg : accent,
                   0.f, 0.f, greyed ? 0.25f : selected ? 0.90f : 0.65f, 0.f, 0.f);
    md_capsule(cv, kx, cy, 3.5f * s, 8.f * s, 3.5f * s, greyed ? fg : selected ? MD_WHITE : md_mix(fg, accent, 0.45f),
               0.f, 0.f, 1.f, 0.f, 0.f);
}

/* ---- the menu: the Aera palette, a blue palm banner, black translucent rows ---- */
static inline md_rgb md_theme_col(const md_theme &t, int idx)
{
    const int v = t.col[idx];
    return MD_COLORS[v >= 0 && v < MD_COLOR_COUNT ? v : 0].rgb;
}
static inline md_rgb md_retro_col(const md_theme &t, int idx)
{
    const int v = t.retro[idx];
    return MD_COLORS[v >= 0 && v < MD_COLOR_COUNT ? v : 0].rgb;
}

/* the banner's RGB pixels, opaque, scaled into (x, y, w, h) - the layout can resize the panel */
static void md_banner(uint16_t *cv, float x, float y, float w, float h, int design)
{
    if (w < 1.f || h < 1.f)
        return;
    const uint32_t *art =
        g_ac_headers[design > 0 && design < MD_BANNER_DESIGN_COUNT ? design : MD_BANNER_PALM];
    const int iw = (int)(w + 0.5f), ih = (int)(h + 0.5f);
    for (int j = 0; j < ih; j++)
    {
        float sy = ((float)j + 0.5f) * (float)AC_HDR_H / (float)ih - 0.5f;
        if (sy < 0.f)
            sy = 0.f;
        if (sy > (float)(AC_HDR_H - 1))
            sy = (float)(AC_HDR_H - 1);
        const int y0 = (int)sy, y1 = y0 + 1 < AC_HDR_H ? y0 + 1 : y0;
        const float fy = sy - (float)y0;
        uint16_t *c = md_px(cv, (int)(x + 0.5f), (int)(y + 0.5f) + j);
        for (int i = 0; i < iw; i++, c += 4)
        {
            float sx = ((float)i + 0.5f) * (float)AC_HDR_W / (float)iw - 0.5f;
            if (sx < 0.f)
                sx = 0.f;
            if (sx > (float)(AC_HDR_W - 1))
                sx = (float)(AC_HDR_W - 1);
            const int x0 = (int)sx, x1 = x0 + 1 < AC_HDR_W ? x0 + 1 : x0;
            const float fx = sx - (float)x0;
            const uint32_t p00 = art[(size_t)y0 * AC_HDR_W + x0];
            const uint32_t p10 = art[(size_t)y0 * AC_HDR_W + x1];
            const uint32_t p01 = art[(size_t)y1 * AC_HDR_W + x0];
            const uint32_t p11 = art[(size_t)y1 * AC_HDR_W + x1];
            float rgb[3];
            for (int k = 0; k < 3; k++)
            {
                const int sh = 16 - 8 * k;
                const float a = (float)((p00 >> sh) & 255u), b = (float)((p10 >> sh) & 255u);
                const float d = (float)((p01 >> sh) & 255u), e = (float)((p11 >> sh) & 255u);
                rgb[k] = (a + (b - a) * fx) * (1.f - fy) + (d + (e - d) * fx) * fy;
            }
            c[0] = (uint16_t)(rgb[0] * 257.f);
            c[1] = (uint16_t)(rgb[1] * 257.f);
            c[2] = (uint16_t)(rgb[2] * 257.f);
            c[3] = 65535u;
        }
    }
}

/* a flat rectangle, in canvas pixels */
static void md_fill_rect(uint16_t *cv, float x, float y, float w, float h, md_rgb k, float a)
{
    int x0 = (int)(x + 0.5f), y0 = (int)(y + 0.5f), x1 = (int)(x + w + 0.5f), y1 = (int)(y + h + 0.5f);
    md_box(x0, y0, x1, y1);
    for (int py = y0; py < y1; py++)
    {
        uint16_t *c = md_px(cv, x0, py);
        for (int px = x0; px < x1; px++, c += 4)
            md_over(c, k, a);
    }
}
static void md_outline_rect(uint16_t *cv, float x, float y, float w, float h, float t, md_rgb k, float a)
{
    md_fill_rect(cv, x, y, w, t, k, a);
    md_fill_rect(cv, x, y + h - t, w, t, k, a);
    md_fill_rect(cv, x, y, t, h, k, a);
    md_fill_rect(cv, x + w - t, y, t, h, k, a);
}
/* a glow sweeping along the banner's thin accent line: a bright head, a fading tail, and a soft halo */
static void md_banner_accent(uint16_t *cv, float x, float y, float ytop, float w, float s, md_rgb line_col,
                             md_rgb sweep_col,
                             int dir, float t)
{
    if (w < 2.f || dir < 0 || dir >= MD_ACCENT_OFF)
        return;
    /* a short sweep, then a pause with only the static accent line */
    const float sweep_t = 2.6f, cycle = 3.8f;
    float ct = t - (float)(int)(t / cycle) * cycle;
    if (ct >= sweep_t)
        return;
    const float ph = ct / sweep_t;
    const float margin = w * 0.06f, span = w + margin * 2.f;
    float head = ph * span - margin;
    if (dir == MD_ACCENT_RL)
        head = w - head;
    /* a long thin streak: shorter ahead, longer behind, both fading to nothing */
    const float ahead = w * 0.10f + 16.f * s, behind = w * 0.17f + 34.f * s;
    const md_rgb hot = md_mix(sweep_col, MD_WHITE, 0.80f);
    const int gy = (int)(y + 0.5f), ytop_i = (int)(ytop + 0.5f);
    const float sigma = 10.f * s, den = 2.f * sigma * sigma;
    for (int i = 0; i < (int)w; i++)
    {
        const float xx = (float)i + 0.5f;
        const float d = dir == MD_ACCENT_LR ? head - xx : xx - head;
        const float lim = d >= 0.f ? behind : ahead;
        const float m = 1.f - md_abs(d) / lim;
        float a = 0.f;
        if (m > 0.f)
            a = 0.90f * m * m * (3.f - 2.f * m);
        const float c = 1.f - md_abs(d) / (11.f * s);
        if (c > 0.f)
            a += c * c * 0.20f;
        if (a < 0.004f)
            continue;
        a = md_min(0.97f, a);
        md_fill_rect(cv, x + xx, y, 1.f, 2.f, md_mix(line_col, hot, md_min(1.f, a * 1.7f)), a);
        /* a smooth vertical bloom above the line: tall at the hot spot, fading with the streak */
        const int gx = (int)(x + xx + 0.5f);
        const float vs = 0.30f + 0.70f * md_min(1.f, a * 1.15f);
        for (int j = 1; j <= 40; j++)
        {
            const int py = gy - j;
            if (py < ytop_i)
                break;
            const float v = md_exp(-(float)(j * j) / den) * vs;
            if (v < 0.004f)
                break;
            const md_rgb kc = j < 10 ? hot : j < 22 ? md_mix(hot, sweep_col, 0.45f) : sweep_col;
            md_over(md_px(cv, gx, py), kc, a * v * 0.62f);
        }
    }
}
/* a horizontal gradient rectangle (the selection bar) */
static void md_fill_hgrad(uint16_t *cv, float x, float y, float w, float h, md_rgb a, md_rgb b, float amul = 1.f)
{
    int x0 = (int)(x + 0.5f), y0 = (int)(y + 0.5f), x1 = (int)(x + w + 0.5f), y1 = (int)(y + h + 0.5f);
    md_box(x0, y0, x1, y1);
    for (int py = y0; py < y1; py++)
    {
        uint16_t *c = md_px(cv, x0, py);
        for (int px = x0; px < x1; px++, c += 4)
        {
            const float t = w > 1.f ? md_clip01(((float)px + 0.5f - x) / (w - 1.f)) : 0.f;
            md_over(c, md_mix(a, b, t), amul);
        }
    }
}
/* a vertical gradient rectangle */
static void md_fill_vgrad(uint16_t *cv, float x, float y, float w, float h, md_rgb a, md_rgb b, float amul = 1.f)
{
    int y0 = (int)(y + 0.5f), y1 = (int)(y + h + 0.5f);
    for (int py = y0; py < y1; py++)
    {
        const float t = h > 1.f ? md_clip01(((float)py + 0.5f - y) / (h - 1.f)) : 0.f;
        md_fill_rect(cv, x, (float)py, w, 1.f, md_mix(a, b, t), amul);
    }
}
/* an anti-aliased thick segment (the tick in a checkbox) */
static void md_seg(uint16_t *cv, float ax, float ay, float bx, float by, float thick, md_rgb k, float a)
{
    const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    if (len2 < 0.001f)
        return;
    const float m = thick * 0.5f + 1.f;
    int x0 = (int)(md_min(ax, bx) - m), y0 = (int)(md_min(ay, by) - m);
    int x1 = (int)(md_max(ax, bx) + m + 1.f), y1 = (int)(md_max(ay, by) + m + 1.f);
    md_box(x0, y0, x1, y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
        {
            const float px = (float)x + 0.5f - ax, py = (float)y + 0.5f - ay;
            float t = (px * dx + py * dy) / len2;
            t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
            const float qx = px - t * dx, qy = py - t * dy;
            const float cov = md_clip01(thick * 0.5f + 0.5f - md_sqrt(qx * qx + qy * qy));
            if (cov > 0.f)
                md_over(md_px(cv, x, y), k, a * cov);
        }
}
/* a small filled triangle, up or down, for the value arrows */
static void md_tri(uint16_t *cv, float cx, float cy, float hw, float hh, bool up, md_rgb k, float a)
{
    int x0 = (int)(cx - hw - 1.f), y0 = (int)(cy - hh - 1.f), x1 = (int)(cx + hw + 1.f), y1 = (int)(cy + hh + 1.f);
    md_box(x0, y0, x1, y1);
    for (int y = y0; y < y1; y++)
    {
        const float py = (float)y + 0.5f;
        const float t = up ? (py - (cy - hh)) / (2.f * hh) : ((cy + hh) - py) / (2.f * hh);
        if (t < 0.f || t > 1.f)
            continue;
        const float half = hw * t;
        int xa = (int)(cx - half + 0.5f), xb = (int)(cx + half + 0.5f);
        if (xa < x0)
            xa = x0;
        if (xb > x1)
            xb = x1;
        for (int x = xa; x < xb; x++)
            md_over(md_px(cv, x, y), k, a);
    }
}
/* a left or right triangle, for the value arrows */
static void md_tri_lr(uint16_t *cv, float cx, float cy, float hw, float hh, bool right, md_rgb k, float a)
{
    int x0 = (int)(cx - hw - 1.f), y0 = (int)(cy - hh - 1.f), x1 = (int)(cx + hw + 1.f), y1 = (int)(cy + hh + 1.f);
    md_box(x0, y0, x1, y1);
    for (int x = x0; x < x1; x++)
    {
        const float px = (float)x + 0.5f;
        const float t = right ? ((cx + hw) - px) / (2.f * hw) : (px - (cx - hw)) / (2.f * hw);
        if (t < 0.f || t > 1.f)
            continue;
        const float half = hh * t;
        int ya = (int)(cy - half + 0.5f), yb = (int)(cy + half + 0.5f);
        if (ya < y0)
            ya = y0;
        if (yb > y1)
            yb = y1;
        for (int y = ya; y < yb; y++)
            md_over(md_px(cv, x, y), k, a);
    }
}
/* the pen y that centres a capital's ink on cy */
static float md_vcenter(int font, float cy)
{
    const mf_glyph *g = md_glyph(font, 'A');
    if (!g)
        return cy;
    return cy - (float)g->yoff * g_md_scale - (float)g->h * 0.5f * g_md_scale + 0.5f;
}
static float md_vcenter_glyph(int font, uint32_t cp, float cy)
{
    const mf_glyph *g = md_glyph(font, cp);
    if (!g)
        return md_vcenter(font, cy);
    return cy - (float)g->yoff * g_md_scale - (float)g->h * 0.5f * g_md_scale + 0.5f;
}
/* a sine of t turns (1.0 = a full cycle), a 32-entry table and a line between its neighbours */
static float md_sin01(float t)
{
    static const float s[32] = {0.f,       0.19509f,  0.38268f,  0.55557f,  0.70711f,  0.83147f,  0.92388f,
                                0.98079f,  1.f,       0.98079f,  0.92388f,  0.83147f,  0.70711f,  0.55557f,
                                0.38268f,  0.19509f,  0.f,       -0.19509f, -0.38268f, -0.55557f, -0.70711f,
                                -0.83147f, -0.92388f, -0.98079f, -1.f,      -0.98079f, -0.92388f, -0.83147f,
                                -0.70711f, -0.55557f, -0.38268f, -0.19509f};
    t -= (float)(int)t;
    if (t < 0.f)
        t += 1.f;
    const float x = t * 32.f;
    const int i = (int)x & 31;
    const float f = x - (float)(int)x;
    return s[i] + (s[(i + 1) & 31] - s[i]) * f;
}
/* the rainbow at t turns: red -> yellow -> green -> cyan -> blue -> magenta -> red */
static md_rgb md_rainbow01(float t)
{
    static const md_rgb stops[6] = {{255, 65, 65},  {255, 220, 50}, {65, 255, 105},
                                    {45, 225, 255}, {80, 110, 255}, {240, 65, 225}};
    t -= (float)(int)t;
    if (t < 0.f)
        t += 1.f;
    const float x = t * 6.f;
    const int i = (int)x;
    return md_mix(stops[i % 6], stops[(i + 1) % 6], x - (float)i);
}
static float md_text_glow(uint16_t *cv, int font, float x, float y, const char *s, md_rgb k, md_rgb glow_col,
                          float sp, float glow)
{
    /* shadow first: the bloom sits over it, so its edges are not cut off */
    g_md_text_a = 0.55f;
    md_text(cv, font, x + 2.f, y + 2.f, s, md_rgb{0, 0, 0}, sp);
    g_md_text_a = 1.f;
    if (glow > 0.f)
    {
        const float max_r = (4.f + 12.f * glow) * g_md_scale;
        const float rings[3] = {0.45f, 0.72f, 1.f};
        const float alphas[3] = {0.075f + 0.075f * glow, 0.06f + 0.055f * glow, 0.045f + 0.035f * glow};
        const float dir[8][2] = {{1.f, 0.f},
                                 {0.7071f, 0.7071f},
                                 {0.f, 1.f},
                                 {-0.7071f, 0.7071f},
                                 {-1.f, 0.f},
                                 {-0.7071f, -0.7071f},
                                 {0.f, -1.f},
                                 {0.7071f, -0.7071f}};
        const float save = g_md_text_a;
        for (int ring = 0; ring < 3; ring++)
        {
            const float r = max_r * rings[ring];
            g_md_text_a = alphas[ring];
            for (int i = 0; i < 8; i++)
                md_text(cv, font, x + dir[i][0] * r, y + dir[i][1] * r, s, glow_col, sp);
        }
        g_md_text_a = save;
    }
    return md_text(cv, font, x, y, s, k, sp);
}
static inline uint32_t md_neon_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
static float md_neon_level(float t, int seed)
{
    const uint32_t sb = (uint32_t)seed * 37u;
    const int b = (int)(t * 14.f);
    const uint32_t h = md_neon_hash((uint32_t)b * 131u + sb + 0x9e3779b9u);
    float v = 1.f;
    if ((h & 63u) == 0u)
        v = 0.12f;
    else if ((h & 127u) == 1u)
        v = 0.55f;
    const float cycle = t + (float)(seed & 7) * 0.37f;
    const int burst = (int)(cycle / 2.8f);
    const float ph = cycle - (float)burst * 2.8f;
    if (ph < 0.35f)
    {
        const uint32_t fh = md_neon_hash((uint32_t)(int)(t * 22.f) * 7u + (uint32_t)burst * 131u + sb + 17u);
        v *= (fh & 1u) ? 0.20f : 1.f;
    }
    return v;
}
static float md_text_anim(uint16_t *cv, int font, float x, float y, const char *s, md_rgb k, md_rgb glow_col,
                          float sp, float glow, int anim, float t, float amp)
{
    const float glow_eff = anim == MD_ANIM_NEON ? md_max(glow, 0.45f) : glow;
    const float max_r = (4.f + 12.f * glow_eff) * g_md_scale;
    const float rings[3] = {0.45f, 0.72f, 1.f};
    const float alphas[3] = {0.075f + 0.075f * glow_eff, 0.06f + 0.055f * glow_eff,
                             0.045f + 0.035f * glow_eff};
    const float dir[8][2] = {{1.f, 0.f},
                             {0.7071f, 0.7071f},
                             {0.f, 1.f},
                             {-0.7071f, 0.7071f},
                             {-1.f, 0.f},
                             {-0.7071f, -0.7071f},
                             {0.f, -1.f},
                             {0.7071f, -0.7071f}};
    const float line_level = anim == MD_ANIM_NEON ? md_neon_level(t, font) : 1.f;
    float pen = x;
    int idx = 0, tone = 0;
    while (*s && *s != '\n')
    {
        const mf_glyph *g = md_glyph(font, md_utf8(s));
        if (!g)
            continue;
        float dy = 0.f, level = 1.f;
        md_rgb c = k, gc = glow_col;
        if (anim == MD_ANIM_WAVE)
            dy = amp * g_md_scale * md_sin01(t * 0.55f + (float)idx * 0.09f);
        else if (anim == MD_ANIM_RAINBOW)
        {
            c = md_rainbow01(t * 0.13f + (float)idx * 0.06f);
            gc = c;
        }
        else if (anim == MD_ANIM_TWO_TONE)
        {
            const bool odd = (tone & 1) != 0;
            c = (odd ^ md_anim_swap_on(t)) ? glow_col : k;
        }
        else if (anim == MD_ANIM_NEON)
        {
            const uint32_t hg = md_neon_hash((uint32_t)(int)(t * 16.f) * 131u + (uint32_t)idx * 17u +
                                             (uint32_t)font * 7u + 0x9e3779b9u);
            if ((hg & 63u) == 0u)
                level = 0.15f;
            else if ((hg & 127u) == 1u)
                level = 0.55f;
            level *= line_level;
            c = md_mix(gc, MD_WHITE, 0.58f);
        }
        const float gy = y + dy;
        g_md_text_a = 0.55f * level;
        md_glyph_blit(cv, g, (int)(pen + 2.5f), (int)(gy + 2.5f), md_rgb{0, 0, 0}, MD_PLAIN);
        g_md_text_a = 1.f;
        if (glow_eff > 0.f)
        {
            const float save = g_md_text_a;
            for (int ring = 0; ring < 3; ring++)
            {
                const float r = max_r * rings[ring];
                g_md_text_a = alphas[ring] * level;
                for (int i = 0; i < 8; i++)
                    md_glyph_blit(cv, g, (int)(pen + dir[i][0] * r + 0.5f), (int)(gy + dir[i][1] * r + 0.5f), gc,
                                  MD_PLAIN);
            }
            if (anim == MD_ANIM_NEON)
            {
                const float tight[2] = {1.2f, 2.4f};
                const float tight_a[2] = {0.32f, 0.18f};
                for (int k = 0; k < 2; k++)
                {
                    const float r = tight[k] * g_md_scale;
                    g_md_text_a = tight_a[k] * level;
                    for (int i = 0; i < 8; i++)
                        md_glyph_blit(cv, g, (int)(pen + dir[i][0] * r + 0.5f), (int)(gy + dir[i][1] * r + 0.5f), gc,
                                      MD_PLAIN);
                }
            }
            g_md_text_a = save;
        }
        if (g->w)
        {
            g_md_text_a = level;
            md_glyph_blit(cv, g, (int)(pen + 0.5f), (int)(gy + 0.5f), c, MD_PLAIN);
            g_md_text_a = 1.f;
        }
        pen += (g->adv + sp) * g_md_scale;
        idx++;
        if (g->w)
            tone++;
    }
    return pen;
}
static float md_banner_text_x(float x0, float panel_w, float pad, float tw, int align)
{
    if (align == 0)
        return x0 + pad;
    if (align == 2)
        return x0 + panel_w - pad - tw;
    return x0 + (panel_w - tw) * 0.5f;
}
static void md_banner_line(uint16_t *cv, int font, const char *s, float x0, float panel_w, float pad, int align,
                           float y, float sp, md_rgb text, md_rgb glow_col, float glow, int anim, float t,
                           float amp, float scale)
{
    float line_scale = scale, line_glow = glow;
    if (anim == MD_ANIM_PULSE)
    {
        const float pulse = 0.5f + 0.5f * md_sin01(t * 0.9f);
        line_scale = scale * (1.f + 0.055f * pulse);
        line_glow = glow * (0.7f + 0.3f * pulse);
    }
    g_md_scale = line_scale;
    const float w = md_text_w(font, s, sp);
    const float x = md_banner_text_x(x0, panel_w, pad, w, align);
    const float cy = md_vcenter(font, y);
    if (anim == MD_ANIM_WAVE || anim == MD_ANIM_RAINBOW || anim == MD_ANIM_TWO_TONE || anim == MD_ANIM_NEON)
        md_text_anim(cv, font, x, cy, s, text, glow_col, sp, line_glow, anim, t, amp);
    else
        md_text_glow(cv, font, x, cy, s, text, glow_col, sp, line_glow);
}

/* ---- the selected row: gradient, solid, brackets, border or an animation ---- */
static inline float md_sel_amount(int v)
{
    return md_clip01((float)v / 100.f);
}
static inline md_rgb md_sel_rgb(int idx)
{
    return MD_COLORS[idx >= 0 && idx < MD_COLOR_COUNT ? idx : 0].rgb;
}
/* a visible halo: soft bands above/below plus a brighter inner edge */
static void md_sel_glow(uint16_t *cv, float x, float y, float w, float h, md_rgb glow_col, float glow, float op)
{
    if (glow <= 0.f || op <= 0.f)
        return;
    const float s = g_md_scale;
    for (int k = 1; k <= 8; k++)
    {
        const float a = glow * 0.06f * (1.f - (float)k / 9.f) * op;
        md_fill_rect(cv, x, y - (float)k * s, w, s, glow_col, a);
        md_fill_rect(cv, x, y + h + (float)(k - 1) * s, w, s, glow_col, a);
    }
    md_outline_rect(cv, x + s, y + s, w - 2.f * s, h - 2.f * s, (2.f + 5.f * glow) * s, glow_col,
                    glow * 0.40f * op);
}
static void md_sel_edges(uint16_t *cv, float x, float y, float w, float h, md_rgb col, md_rgb glow_col, float op,
                         float glow, float width, float bracket)
{
    const float s = g_md_scale;
    const float sw = md_max(1.f, width) * s;
    const float inset = 4.f * s;
    const float arm = h * (0.05f + 0.45f * md_clip01(bracket / 100.f));
    const float go = glow * 0.32f * op;
    auto bar = [&](float bx, float by, float bw, float bh) {
        if (glow > 0.f && go > 0.f)
        {
            md_fill_rect(cv, bx - 5.f * s, by - 5.f * s, bw + 10.f * s, bh + 10.f * s, glow_col, go * 0.45f);
            md_fill_rect(cv, bx - 2.f * s, by - 2.f * s, bw + 4.f * s, bh + 4.f * s, glow_col, go);
        }
        md_fill_rect(cv, bx, by, bw, bh, col, op);
    };
    const float lx = x + inset, rx = x + w - inset - sw;
    const float ty = y + inset, by = y + h - inset - sw;
    bar(lx, ty, sw, h - 2.f * inset);
    bar(lx, ty, arm, sw);
    bar(lx, by, arm, sw);
    bar(rx, ty, sw, h - 2.f * inset);
    bar(rx + sw - arm, ty, arm, sw);
    bar(rx + sw - arm, by, arm, sw);
}
static void md_sel_border(uint16_t *cv, float x, float y, float w, float h, md_rgb col, md_rgb glow_col, float op,
                          float glow, float width, int corners)
{
    const float s = g_md_scale;
    const float sw = md_max(1.f, width) * s;
    const float inset = 3.f * s;
    const float bx = x + inset, by = y + inset, bw = w - 2.f * inset, bh = h - 2.f * inset;
    const float go = glow * 0.32f * op;
    if (corners == MD_SEL_ROUNDED)
    {
        const float r = md_min(bh * 0.5f - sw * 0.5f, 14.f * s);
        if (r < 1.f)
            return;
        if (glow > 0.f && go > 0.f)
        {
            md_capsule(cv, bx + bw * 0.5f, by + bh * 0.5f, bw * 0.5f - sw * 0.5f, bh * 0.5f - sw * 0.5f, r, glow_col,
                       0.f, 0.f, 0.f, go * 0.45f, sw + 10.f * s);
            md_capsule(cv, bx + bw * 0.5f, by + bh * 0.5f, bw * 0.5f - sw * 0.5f, bh * 0.5f - sw * 0.5f, r, glow_col,
                       0.f, 0.f, 0.f, go, sw + 4.f * s);
        }
        md_capsule(cv, bx + bw * 0.5f, by + bh * 0.5f, bw * 0.5f - sw * 0.5f, bh * 0.5f - sw * 0.5f, r, col, 0.f,
                   0.f, 0.f, op, sw);
    }
    else
    {
        if (glow > 0.f && go > 0.f)
        {
            md_outline_rect(cv, bx - 5.f * s, by - 5.f * s, bw + 10.f * s, bh + 10.f * s, sw + 10.f * s, glow_col,
                            go * 0.45f);
            md_outline_rect(cv, bx - 2.f * s, by - 2.f * s, bw + 4.f * s, bh + 4.f * s, sw + 4.f * s, glow_col, go);
        }
        md_outline_rect(cv, bx, by, bw, bh, sw, col, op);
    }
}
static inline uint32_t md_sel_hash(int i)
{
    uint32_t x = (uint32_t)i * 2654435761u + 0x9e3779b9u;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
static void md_sel_animated(uint16_t *cv, float x, float y, float w, float h, const md_theme &th, md_rgb col,
                            md_rgb anim_col, md_rgb glow_col, float op, float glow, float t)
{
    const float s = g_md_scale;
    const float speed = 0.25f + 1.5f * md_sel_amount(th.sel_anim_speed);
    const float tt = t * speed;
    const float strength = md_sel_amount(th.sel_anim_strength);
    const float step = md_max(2.f, 4.f * s);
    const int anim = th.sel_anim >= 0 && th.sel_anim < MD_SEL_ANIM_COUNT ? th.sel_anim : MD_SEL_ANIM_RAINBOW;
    if (anim == MD_SEL_ANIM_RAINBOW)
    {
        for (float px = x; px < x + w; px += step)
            md_fill_rect(cv, px, y, md_min(step, x + w - px), h,
                         md_rainbow01(tt * 0.08f + (px - x) / w * 0.7f), op);
    }
    else
    {
        md_fill_rect(cv, x, y, w, h, col, op);
        if (anim == MD_SEL_ANIM_SWEEP)
        {
            const float band = w * (0.10f + 0.25f * strength);
            const float pos = x - band + (w + 2.f * band) * (0.5f + 0.5f * md_sin01(tt * 0.22f));
            for (float px = x; px < x + w; px += step)
            {
                const float d = md_abs(px + step * 0.5f - pos) / (band * 0.5f);
                const float a = md_exp(-d * d * 2.2f) * (0.02f + 0.38f * strength) * op;
                if (a > 0.003f)
                    md_fill_rect(cv, px, y, md_min(step, x + w - px), h, anim_col, a);
            }
        }
        else if (anim == MD_SEL_ANIM_FLOW)
        {
            for (float px = x; px < x + w; px += step)
            {
                const float v = 0.5f + 0.5f * md_sin01(tt * 0.18f + (px - x) / w * 1.2f);
                md_fill_rect(cv, px, y, md_min(step, x + w - px), h,
                             md_mix(col, anim_col, 0.03f + 0.30f * strength * v), op);
            }
        }
        else if (anim == MD_SEL_ANIM_WAVE)
        {
            const float base1 = y + h * 0.28f, base2 = y + h * 0.45f;
            const float amp1 = h * (0.10f + 0.20f * strength);
            const float amp2 = h * (0.08f + 0.16f * strength);
            const md_rgb c1 = md_mix(col, anim_col, 0.55f);
            const md_rgb c2 = md_mix(col, anim_col, 0.85f);
            for (float px = x; px < x + w; px += step)
            {
                const float y1 = base1 + amp1 * md_sin01((px - x) / w * 1.4f + tt * 0.18f);
                const float y2 = base2 + amp2 * md_sin01((px - x) / w * 1.9f - tt * 0.30f + 0.27f);
                const float sw = md_min(step, x + w - px);
                md_fill_rect(cv, px, y, sw, y1 - y, c1, 0.48f * op);
                md_fill_rect(cv, px, y, sw, y2 - y, c2, 0.34f * op);
            }
        }
        else if (anim == MD_SEL_ANIM_SPARKLE)
        {
            const int count = 22;
            const md_rgb core_col = md_mix(anim_col, MD_WHITE, 0.45f);
            for (int i = 0; i < count; i++)
            {
                const uint32_t hs = md_sel_hash(i + 33);
                const float fx = (float)(hs & 0xffffu) / 65535.f;
                const float fy = (float)((hs >> 8) & 0xffffu) / 65535.f;
                const float fp = (float)((hs >> 20) & 0xffu) / 255.f;
                const float fr = (float)((hs >> 28) & 0xfu) / 15.f;
                float phase = tt * (0.18f + 0.35f * fr) + fp;
                phase -= (float)(int)phase;
                const float tw = md_sin01(phase * 0.5f);
                const float a = op * tw * (0.25f + 0.55f * strength);
                if (a < 0.004f)
                    continue;
                const float r = (1.1f + 1.7f * (float)((hs >> 4) & 0xffu) / 255.f) * (0.7f + 0.6f * strength) * s;
                const float px = x + 8.f * s + fx * (w - 16.f * s);
                const float py = y + h * (0.12f + 0.76f * fy);
                md_capsule(cv, px, py, r * 1.9f, r * 1.9f, r * 1.9f, anim_col, 0.f, 0.f, a * 0.20f, 0.f, 0.f);
                md_capsule(cv, px, py, r, r, r, core_col, 0.f, 0.f, a, 0.f, 0.f);
                const float lw = r * 2.8f, th = md_max(1.f, s);
                md_fill_rect(cv, px - lw * 0.5f, py - th * 0.5f, lw, th, core_col, a * 0.65f);
                md_fill_rect(cv, px - th * 0.5f, py - lw * 0.5f, th, lw, core_col, a * 0.65f);
            }
        }
        else if (anim == MD_SEL_ANIM_LAVA_LAMP)
        {
            const int count = 5;
            const md_rgb blob_col = md_mix(col, anim_col, 0.75f);
            const md_rgb core_col = md_mix(col, anim_col, 0.35f);
            for (int i = 0; i < count; i++)
            {
                const uint32_t hs = md_sel_hash(i + 101);
                const float fx = (float)(hs & 0xffffu) / 65535.f;
                const float fy = (float)((hs >> 8) & 0xffffu) / 65535.f;
                const float fs = (float)((hs >> 20) & 0xffu) / 255.f;
                const float fr = (float)((hs >> 28) & 0xfu) / 15.f;
                const float ph = (float)((hs >> 16) & 0xffu) / 255.f;
                const float drift = tt * (0.08f + 0.16f * fr);
                const float base = ((float)i + 0.5f) / (float)count + (fx - 0.5f) * 0.05f;
                float cx = x + w * base + md_sin01(drift + ph) * w * 0.20f +
                           md_sin01(drift * 0.63f + ph * 1.7f + 0.4f) * w * 0.05f;
                float cy = y + h * (0.28f + 0.44f * fy) +
                           md_sin01(drift * 0.7f + ph + 0.3f) * h * 0.12f;
                float r = h * (0.08f + 0.16f * fs) * (0.75f + 0.5f * md_sin01(drift * 0.5f + ph + 0.6f)) *
                          (0.6f + 0.7f * strength);
                if (r < 2.f * s)
                    r = 2.f * s;
                const float ox = r * 1.35f, oy = r * 1.25f;
                cx = md_max(x + ox, md_min(x + w - ox, cx));
                cy = md_max(y + oy, md_min(y + h - oy, cy));
                const float a1 = op * (0.10f + 0.16f * strength);
                const float a2 = op * (0.06f + 0.10f * strength);
                md_capsule(cv, cx, cy, r * 1.35f, r * 1.25f, r * 1.2f, blob_col, 0.f, 0.f, a1 * 0.35f, 0.f, 0.f);
                md_capsule(cv, cx, cy, r, r * 1.15f, r, blob_col, 0.f, 0.f, a1, 0.f, 0.f);
                md_capsule(cv, cx + r * 0.15f, cy - r * 0.15f, r * 0.55f, r * 0.55f, r * 0.55f, core_col, 0.f,
                           0.f, a2, 0.f, 0.f);
            }
        }
    }
    if (glow > 0.f)
        md_sel_glow(cv, x, y, w, h, glow_col, glow, op);
}
static void md_selection(uint16_t *cv, float x, float y, float w, float h, const md_theme &th, float t)
{
    const int style = th.sel_style >= 0 && th.sel_style < MD_SEL_COUNT ? th.sel_style : MD_SEL_GRADIENT;
    const float op = md_sel_amount(th.sel_opacity);
    const float glow = md_sel_amount(th.sel_glow);
    const md_rgb col = md_sel_rgb(th.sel_col);
    const md_rgb anim_col = md_sel_rgb(th.sel_anim_col);
    const md_rgb glow_col = th.sel_glow_col <= 0 ? md_theme_col(th, MD_ACCENT) : md_sel_rgb(th.sel_glow_col - 1);
    const md_rgb l = md_theme_col(th, MD_SEL_L), r = md_theme_col(th, MD_SEL_R);
    if (style == MD_SEL_GRADIENT)
    {
        if (th.sel_dir == MD_SEL_DIR_TB)
            md_fill_vgrad(cv, x, y, w, h, l, r, op);
        else if (th.sel_dir == MD_SEL_DIR_RL)
            md_fill_hgrad(cv, x, y, w, h, r, l, op);
        else
            md_fill_hgrad(cv, x, y, w, h, l, r, op);
        md_sel_glow(cv, x, y, w, h, glow_col, glow, op);
    }
    else if (style == MD_SEL_SOLID)
    {
        md_fill_rect(cv, x, y, w, h, col, op);
        md_sel_glow(cv, x, y, w, h, glow_col, glow, op);
    }
    else if (style == MD_SEL_EDGES)
        md_sel_edges(cv, x, y, w, h, col, glow_col, op, glow, (float)th.sel_width, (float)th.sel_bracket);
    else if (style == MD_SEL_BORDER)
        md_sel_border(cv, x, y, w, h, col, glow_col, op, glow, (float)th.sel_width, th.sel_corners);
    else
        md_sel_animated(cv, x, y, w, h, th, col, anim_col, glow_col, op, glow, t);
}
static void md_checkbox(uint16_t *cv, float x, float y, bool on, md_rgb k, float s = 1.f)
{
    md_outline_rect(cv, x, y, 30.f * s, 30.f * s, 2.f * s, k, 1.f);
    if (on)
    {
        md_seg(cv, x + 6.f * s, y + 15.f * s, x + 13.f * s, y + 23.f * s, 3.f * s, k, 1.f);
        md_seg(cv, x + 13.f * s, y + 23.f * s, x + 25.f * s, y + 7.f * s, 3.f * s, k, 1.f);
    }
}
/* a value without the arrow glyph MF_ROW does not carry: "40→120" -> "40-120" */
static const char *md_value_text(const char *s, char *out, size_t cap)
{
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && o + 1 < cap;)
    {
        if (p[0] == 0xe2 && p[1] && p[2] && p[1] == 0x86 && p[2] == 0x92)
        {
            out[o++] = '-', p += 3;
            continue;
        }
        out[o++] = (char)*p++;
    }
    out[o] = 0;
    return out;
}
/* wrap help into at most eight lines (the explicit '\n' counts as a break too) */
static int md_wrap_help(const char *help, int font, float maxw, char *buf, size_t cap, const char **lines, int maxlines)
{
    snprintf(buf, cap, "%s", help);
    for (char *c = buf; *c;) /* the menu face has no arrow: 40→120 -> 40-120 */
    {
        if ((unsigned char)c[0] == 0xe2 && (unsigned char)c[1] == 0x86 && (unsigned char)c[2] == 0x92)
        {
            *c = '-';
            memmove(c + 1, c + 3, strlen(c + 3) + 1);
            c++;
            continue;
        }
        c++;
    }
    for (char *c = buf; *c; c++) /* the source's manual line breaks are only hints: re-flow for this panel */
        if (*c == '\n')
        {
            if (c > buf && (c[-1] == '-' || c[-1] == '/')) /* a break inside a path: join it, no space */
            {
                memmove(c, c + 1, strlen(c + 1) + 1);
                c--;
            }
            else
                *c = ' ';
        }
    int n = 0;
    char *p = buf;
    while (*p && n < maxlines)
    {
        char *le = p;
        while (*le && *le != '\n')
            le++;
        char *line = p;
        while (line < le && n < maxlines)
        {
            char *end = line;
            for (char *q = line; q < le;)
            {
                char *we = q;
                while (we < le && *we != ' ')
                    we++;
                const char saved = *we;
                *we = 0;
                const float w = md_text_w(font, line, 0.f);
                *we = saved;
                if (w <= maxw)
                {
                    end = we;
                    q = we;
                    while (q < le && *q == ' ')
                        q++;
                }
                else
                    break;
            }
            if (end == line) /* a single word longer than the panel: cut by characters */
            {
                char *q = line;
                while (q < le)
                {
                    char *next = q + 1;
                    while (next < le && ((unsigned char)*next & 0xc0) == 0x80)
                        next++;
                    const char saved = *next;
                    *next = 0;
                    const float w = md_text_w(font, line, 0.f);
                    *next = saved;
                    if (w > maxw)
                        break;
                    q = next;
                }
                end = q > line ? q : line + 1;
            }
            while (end > line && end[-1] == ' ')
                end--;
            lines[n++] = line;
            if (end < le)
            {
                *end = 0;
                line = end + 1;
                while (line < le && *line == ' ')
                    line++;
            }
            else
                break;
        }
        p = *le == '\n' ? le + 1 : le;
    }
    return n;
}

/* the tile-aligned window (MD_TW x MD_TH) that contains a panel at (pos, size) on the screen */
static uint32_t md_region_origin(float pos, float size, uint32_t window_tiles, uint32_t max_origin)
{
    int o = (int)(pos / (float)MD_TILE);
    if (o < 0)
        o = 0;
    if (o > (int)max_origin)
        o = (int)max_origin;
    while (o > 0 && pos < (float)(o * MD_TILE))
        o--;
    while (o < (int)max_origin && pos + size > (float)((o + (int)window_tiles) * MD_TILE))
        o++;
    return (uint32_t)o;
}

static void md_render_aera(uint16_t *cv, const md_view &v)
{
    g_mf_atlas = &g_atlas_aera;
    g_md_cw = MD_W, g_md_ch = MD_H;
    memset(cv, 0, (size_t)MD_W * MD_H * 8u);

    int count = 0;
    const md_item *items = md_page_items(v.page, &count);
    if (count > MD_MAX_ITEMS)
        count = MD_MAX_ITEMS;
    int sel = v.sel;
    if (sel < 0)
        sel = 0;
    if (sel >= count)
        sel = count ? count - 1 : 0;

    md_theme th = v.theme;
    if (th.col[MD_TEXT] < 0 || th.col[MD_TEXT] >= MD_COLOR_COUNT || th.body_alpha <= 0)
        th = md_theme_default();
    const md_rgb accent = md_theme_col(th, MD_ACCENT), nav = md_theme_col(th, MD_NAV);
    const md_rgb body = md_theme_col(th, MD_BODY), text = md_theme_col(th, MD_TEXT);
    const md_rgb desc = md_theme_col(th, MD_DESC);
    const float body_a = (float)th.body_alpha / 255.f, desc_a = (float)th.desc_alpha / 255.f;

    /* the panel's geometry comes from the theme's layout: by default the old wide right-side panel */
    md_layout lay = th.layout;
    if (lay.anchor < MD_ANCHOR_LEFT || lay.anchor > MD_ANCHOR_RIGHT)
        lay.anchor = MD_LAY_DEF_ANCHOR;
    if (lay.size < MD_LAY_SIZE_SMALL || lay.size > MD_LAY_SIZE_LARGE)
        lay.size = MD_LAY_DEF_SIZE;
    const float menu_scale = MD_MENU_SCALES[lay.size];
    const float pos_min = (float)MD_LAY_POS_MIN / MD_LAY_DIV, pos_max = (float)MD_LAY_POS_MAX / MD_LAY_DIV;
    lay.x = lay.x < pos_min ? pos_min : lay.x > pos_max ? pos_max : lay.x;
    lay.y = lay.y < pos_min ? pos_min : lay.y > pos_max ? pos_max : lay.y;
    lay.width = md_clip01(lay.width);
    if (lay.width < 0.20f)
        lay.width = 0.20f;
    if (lay.width > (float)MD_LAY_W_MAX / MD_LAY_DIV)
        lay.width = (float)MD_LAY_W_MAX / MD_LAY_DIV;
    if (lay.rows < MD_LAY_ROWS_MIN)
        lay.rows = MD_LAY_ROWS_MIN;
    if (lay.rows > MD_LAY_ROWS_MAX)
        lay.rows = MD_LAY_ROWS_MAX;
    lay.row_h = md_clip01(lay.row_h);
    lay.header_h = md_clip01(lay.header_h);
    lay.strip_h = md_clip01(lay.strip_h);
    lay.pad = md_clip01(lay.pad);

    float panel_w = lay.width * MD_W * menu_scale;
    const float panel_w_max = (float)MD_LAY_W_MAX / MD_LAY_DIV * MD_W;
    if (panel_w > panel_w_max)
        panel_w = panel_w_max;
    float pad = lay.pad * MD_W * menu_scale;
    if (pad > panel_w * 0.25f)
        pad = panel_w * 0.25f;
    if (pad < 4.f)
        pad = 4.f;
    float header_h = lay.header_h * MD_LAY_H * menu_scale;
    float nav_h = lay.strip_h * MD_LAY_H * menu_scale;
    float row_h = lay.row_h * MD_LAY_H * menu_scale;
    if (header_h < 24.f)
        header_h = 24.f;
    if (nav_h < 12.f)
        nav_h = 12.f;
    if (row_h < 16.f)
        row_h = 16.f;
    const float footer_h = 56.f;
    const float desc_line = 2.f, desc_gap = 8.f;
    float content_w = panel_w - 2.f * pad;
    if (content_w < 32.f)
        content_w = 32.f;

    const bool reset_hint = v.page != 3 && count > 0 && (items[sel].nvals || items[sel].number);
    char help_all[1200];
    const char *help_text = count > 0 && items[sel].help ? items[sel].help : "";
    if (reset_hint)
    {
        snprintf(help_all, sizeof(help_all), "%s%sSquare resets this value to its default.", help_text,
                 *help_text ? "\n" : "");
        help_text = help_all;
    }
    const bool has_help = *help_text != 0;
    char help_buf[1024];
    const char *help_lines[8];
    g_md_scale = th.desc_scale * menu_scale;
    const int nhelp = has_help ? md_wrap_help(help_text, MF_HELP, content_w, help_buf, sizeof(help_buf), help_lines, 4)
                               : 0;
    /* the panel top is fixed by the vertical position; only the description grows or shrinks */
    const float desc_line_h = 34.f * th.desc_scale * menu_scale;
    const float desc_h = nhelp ? 14.f + (float)nhelp * desc_line_h + 14.f : 0.f;
    g_md_scale = 1.f;

    int scroll = v.scroll;
    if (scroll < 0)
        scroll = 0;
    int max_scroll = count > lay.rows ? count - lay.rows : 0;
    if (scroll > max_scroll)
        scroll = max_scroll;
    if (sel < scroll)
        scroll = sel;
    if (sel >= scroll + lay.rows)
        scroll = sel - lay.rows + 1;
    if (scroll > max_scroll)
        scroll = max_scroll;
    const int shown = count - scroll < lay.rows ? count - scroll : lay.rows;
    const float list_h = (float)(shown > 0 ? shown : 0) * row_h;

    /* anchor + horizontal position are screen coordinates; vertical position is the panel's top */
    float panel_left;
    if (lay.anchor == MD_ANCHOR_LEFT)
        panel_left = lay.x * MD_SCREEN_W;
    else if (lay.anchor == MD_ANCHOR_CENTER)
        panel_left = lay.x * MD_SCREEN_W - panel_w * 0.5f;
    else
        panel_left = lay.x * MD_SCREEN_W - panel_w;
    const float max_left = MD_SCREEN_W - panel_w;
    if (panel_left < 0.f)
        panel_left = 0.f;
    if (panel_left > max_left)
        panel_left = max_left;
    float panel_top = lay.y * MD_SCREEN_H;
    if (panel_top < 0.f)
        panel_top = 0.f;
    if (panel_top > MD_SCREEN_H - 1.f)
        panel_top = MD_SCREEN_H - 1.f;

    /* move the 8 x 13 tile window under the panel, then draw at the offset inside it. The vertical window follows the
     * panel top only: a taller help box must not push the menu up or down. */
    const uint32_t tx = md_region_origin(panel_left, panel_w, MD_TW, MD_BUF_TPR - MD_TW);
    const uint32_t ty = md_region_origin(panel_top, 0.f, MD_TH, MD_BUF_H / MD_TILE - MD_TH);
    g_md_region_tx = tx, g_md_region_ty = ty, g_md_region_th = MD_TH;
    float x0 = panel_left - (float)tx * MD_TILE;
    float top = panel_top - (float)ty * MD_TILE;
    if (x0 < 0.f)
        x0 = 0.f;
    if (x0 > MD_W - panel_w)
        x0 = MD_W - panel_w;
    if (top < 0.f)
        top = 0.f;
    const float right = x0 + panel_w - pad;

    /* the banner, with the title and subtitle drawn over it */
    g_md_scale = 1.f;
    const bool banner_image = th.header != 0;
    if (banner_image)
        md_banner(cv, x0, top, panel_w, header_h, th.banner_design);
    else
        md_fill_hgrad(cv, x0, top, panel_w, header_h, accent, nav);
    if (banner_image && th.banner_tint > 0 && th.banner_tint <= MD_COLOR_COUNT)
        md_fill_rect(cv, x0, top, panel_w, header_h, MD_COLORS[th.banner_tint - 1].rgb, 0.32f);
    if (banner_image && th.banner_darken > 0)
        md_fill_rect(cv, x0, top, panel_w, header_h, md_rgb{0, 0, 0}, 0.78f * (float)th.banner_darken / 100.f);
    md_fill_rect(cv, x0, top + header_h - 2.f, panel_w, 2.f, accent, 1.f);
    if (th.banner_accent_anim != MD_ACCENT_OFF)
    {
        md_rgb sweep_col = accent;
        if (th.banner_accent_col > 0 && th.banner_accent_col <= MD_COLOR_COUNT)
            sweep_col = MD_COLORS[th.banner_accent_col - 1].rgb;
        md_banner_accent(cv, x0, top + header_h - 2.f, top, panel_w, 1.f, accent, sweep_col,
                         th.banner_accent_anim, v.anim);
    }
    g_md_scale = menu_scale;
    {
        const int ta = th.banner_title_align < 0 ? 0 : th.banner_title_align > 2 ? 2 : th.banner_title_align;
        const int sa = th.banner_sub_align < 0 ? 0 : th.banner_sub_align > 2 ? 2 : th.banner_sub_align;
        const float glow = (float)th.banner_glow / 100.f;
        md_rgb glow_col = accent;
        if (th.banner_glow_col > 0 && th.banner_glow_col <= MD_COLOR_COUNT)
            glow_col = MD_COLORS[th.banner_glow_col - 1].rgb;
        const float t = v.anim, speed = md_banner_speed(th.banner_anim_speed);
        const float t_title = t * speed * (th.banner_anim_title == MD_ANIM_NEON ? 0.75f : 1.f);
        const float t_sub = t * speed * (th.banner_anim_sub == MD_ANIM_NEON ? 0.75f : 1.f);
        const float ty = top + header_h * (72.f / (float)AC_HDR_H);
        md_banner_line(cv, MF_TITLE, "FRAME GEN", x0, panel_w, pad, ta, ty, 0.f, text, glow_col, glow,
                       th.banner_anim_title, t_title, 7.f, menu_scale);
        if (th.banner_subtitle)
        {
            const float sy = top + header_h * (150.f / (float)AC_HDR_H);
            md_banner_line(cv, MF_SUB, "PS5-MVFG", x0, panel_w, pad, sa, sy, 4.f, text, glow_col, glow,
                           th.banner_anim_sub, t_sub, 3.5f, menu_scale);
        }
    }
    g_md_scale = 1.f;

    /* navbar: version left, page centred, row counter right */
    const float ny = top + header_h;
    md_fill_rect(cv, x0, ny, panel_w, nav_h, nav, 235.f / 255.f);
    g_md_scale = th.head_scale * menu_scale;
    {
        const char *name = v.page == 11  ? "SELECTOR"
                           : v.page == 10  ? "BANNER"
                           : v.page == 9   ? "MANAGE THEMES"
                           : v.page == 8 ? "LAYOUT AND SIZE"
                           : v.page == 7 ? "FONT SIZE"
                           : v.page == 6 ? "COLOURS"
                           : v.page == 5 ? "MENU SETTINGS"
                           : v.page == 4 ? "UPSCALING"
                           : v.page == 3 ? "XML PATCHES"
                           : v.page == 2 ? "GAME PATCHES"
                           : v.page == 1 ? "TUNING"
                                         : "MAIN MENU";
        char num[32];
        snprintf(num, sizeof(num), "%d / %d", count ? sel + 1 : 0, count);
        const float vw = md_text_w(MF_ROW, MD_VERSION, 0.f);
        const float nw = md_text_w(MF_ROW, num, 0.f);
        md_text(cv, MF_ROW, x0 + pad, md_vcenter(MF_ROW, ny + nav_h * 0.5f), MD_VERSION, text, 0.f);
        md_text(cv, MF_ROW, right - nw, md_vcenter(MF_ROW, ny + nav_h * 0.5f), num, text, 0.f);
        char namecut[64];
        const float nmax = content_w - vw - nw - 24.f;
        const char *nm = md_fit(MF_ROW, name, nmax > 8.f ? nmax : 8.f, namecut, sizeof(namecut));
        const float nmw = md_text_w(MF_ROW, nm, 0.f);
        md_text(cv, MF_ROW, x0 + (panel_w - nmw) * 0.5f, md_vcenter(MF_ROW, ny + nav_h * 0.5f), nm, text, 0.f);
    }
    g_md_scale = 1.f;

    /* rows: black translucent body, a blue selection bar, a left icon column */
    const float ry = ny + nav_h;
    md_fill_rect(cv, x0, ry, panel_w, list_h, body, body_a);
    g_md_scale = th.opt_scale * menu_scale;
    const float row_scale = th.opt_scale * menu_scale;
    for (int i = scroll; i < scroll + shown; i++)
    {
        const md_item &it = items[i];
        const float y = ry + (float)(i - scroll) * row_h, rc = y + row_h * 0.5f;
        const bool selected = i == sel;
        if (selected)
            md_selection(cv, x0, y, panel_w, row_h, th, v.anim);
        const md_rgb fg = it.greyed ? md_rgb{140, 146, 168} : text;

        if (th.icons && it.icon_id >= 0 && it.icon_id < MDI_COUNT)
        {
            const uint32_t cp = MDI_CP[it.icon_id];
            const mf_glyph *g = md_glyph(MF_ICON, cp);
            if (g)
                md_glyph_blit(cv, g, (int)(x0 + pad + 0.5f), (int)(md_vcenter_glyph(MF_ICON, cp, rc) + 0.5f), fg,
                              MD_PLAIN);
            else if (it.icon && *it.icon) /* keep the v0.8 icons as a fallback */
            {
                const mf_atlas *save = g_mf_atlas;
                const char *old = it.icon;
                g_mf_atlas = &g_atlas_retro;
                md_text(cv, MF_ICON, x0 + pad, md_vcenter_glyph(MF_ICON, md_utf8(old), rc), it.icon, fg, 0.f);
                g_mf_atlas = save;
            }
        }

        int vi = v.vals[i];
        bool shown_only = false;
        const char *val = "";
        char valbuf[64], numbuf[40];
        if (it.number)
        {
            if (vi < it.nmin)
                vi = it.nmin;
            if (vi > it.nmax)
                vi = it.nmax;
            if (it.ndiv > 1)
            {
                const int mag = vi < 0 ? -vi : vi;
                snprintf(numbuf, sizeof(numbuf), "%s%d.%03d", vi < 0 ? "-" : "", mag / it.ndiv, mag % it.ndiv);
            }
            else
                snprintf(numbuf, sizeof(numbuf), "%d", vi);
            val = numbuf;
        }
        else
        {
            shown_only = vi == it.nvals && vi < MD_MAX_VALS && it.vals[vi] && it.vals[vi][0];
            if (vi < 0 || (vi >= it.nvals && !shown_only))
                vi = 0;
            val = it.nvals && it.vals[vi] ? it.vals[vi] : "";
        }
        const char *vtxt = md_value_text(val, valbuf, sizeof(valbuf));
        const bool toggle = it.nvals == 2 && !shown_only && !it.number &&
                            ((strcmp(it.vals[0], "ON") == 0 && strcmp(it.vals[1], "OFF") == 0) ||
                             (strcmp(it.vals[0], "OFF") == 0 && strcmp(it.vals[1], "ON") == 0));
        const int rid = v.page >= 0 && v.page < MD_PAGES && v.page != 3 ? g_md_rowid[v.page][i] : -1;
        const bool chevron = !it.nvals && !it.number && !it.info && rid != IT_SAVE && rid != IT_SAVE_THEME &&
                             rid != IT_DELETE_THEME && rid != IT_RESET_THEME;
        const bool has_value = it.nvals || it.number;

        float widget_w = 0.f;
        if (toggle)
            widget_w = 30.f * row_scale;
        else if (has_value)
            widget_w = md_text_w(MF_ROW, vtxt, 0.f) + (selected ? 56.f * row_scale : 0.f);
        else if (chevron)
            widget_w = 22.f * row_scale;

        char cut[160];
        const float lx = x0 + pad + (th.icons ? 60.f * row_scale : 0.f);
        bool slider = false;
        float sx0 = 0.f, sx1 = 0.f, sfrac = 0.f;
        if (it.number)
        {
            const float end = right - 80.f * row_scale -
                              (selected ? 28.f * row_scale + 30.f * row_scale : 12.f * row_scale);
            const float room = end - lx - 80.f * row_scale - 14.f * row_scale;
            float sw = 240.f * row_scale;
            if (sw > room)
                sw = room;
            if (sw >= 60.f * row_scale)
            {
                slider = true;
                sx1 = end;
                sx0 = end - sw;
                const int range = it.nmax - it.nmin;
                sfrac = range > 0 ? (float)(vi - it.nmin) / (float)range : 0.f;
                sfrac = md_clip01(sfrac);
            }
        }
        float lm = right - widget_w - (widget_w > 0.f ? 18.f * row_scale : 0.f);
        if (slider)
            lm = sx0 - 14.f * row_scale;
        float lw = lm - lx;
        if (lw < 8.f)
            lw = 8.f;
        md_text(cv, MF_ROW, lx, md_vcenter(MF_ROW, rc), md_fit(MF_ROW, it.label, lw, cut, sizeof(cut)), fg, 0.f);
        if (slider)
            md_slider(cv, sx0, sx1, rc, sfrac, selected, it.greyed, fg, accent, row_scale);

        if (toggle)
        {
            const bool on = strcmp(val, "ON") == 0;
            md_checkbox(cv, right - 30.f * row_scale, rc - 15.f * row_scale, on, fg, row_scale);
        }
        else if (has_value)
        {
            const float vw = md_text_w(MF_ROW, vtxt, 0.f);
            const float vx = right - vw - (selected ? 28.f * row_scale : 0.f);
            md_text(cv, MF_ROW, vx, md_vcenter(MF_ROW, rc), vtxt, fg, 0.f);
            if (selected && !it.greyed)
            {
                md_tri_lr(cv, vx - 20.f * row_scale, rc, 6.f * row_scale, 6.f * row_scale, false, fg, 1.f);
                md_tri_lr(cv, right - 8.f * row_scale, rc, 6.f * row_scale, 6.f * row_scale, true, fg, 1.f);
            }
        }
        else if (chevron)
        {
            /* the '›' glyph: ink is 14 x 25 with a 5 px left and 23 px top offset */
            md_text(cv, MF_CHEV, right - 19.f * row_scale, rc - 35.5f * row_scale, "›", fg, 0.f);
        }
    }
    g_md_scale = 1.f;

    /* footer: a blue hairline and the build name */
    const float fy = ry + list_h;
    md_fill_rect(cv, x0, fy, panel_w, footer_h, md_theme_col(th, MD_FOOTCOL), 235.f / 255.f);
    md_fill_rect(cv, x0, fy, panel_w, 2.f, accent, 1.f);
    g_md_scale = th.foot_scale * menu_scale;
    {
        const char *foot = "MADE BY SWORDPDF";
        const float fw = md_text_w(MF_SUB, foot, 0.f);
        md_text(cv, MF_SUB, x0 + (panel_w - fw) * 0.5f, md_vcenter(MF_SUB, fy + footer_h * 0.5f), foot, text, 2.f);
    }
    g_md_scale = 1.f;

    /* the description: a blue hairline and a black box below the footer */
    if (nhelp)
    {
        const float dy = fy + footer_h + desc_gap;
        md_fill_rect(cv, x0, dy, panel_w, desc_line, accent, 1.f);
        const float by = dy + desc_line + desc_gap;
        md_fill_rect(cv, x0, by, panel_w, desc_h, desc, desc_a);
        g_md_scale = th.desc_scale * menu_scale;
        float ly = by + 14.f + 17.f * th.desc_scale * menu_scale;
        for (int line = 0; line < nhelp; line++, ly += desc_line_h)
            md_text(cv, MF_HELP, x0 + pad, md_vcenter(MF_HELP, ly), help_lines[line], text, 0.f);
        g_md_scale = 1.f;
    }
}


#include "menu_retro.h"

static void md_render(uint16_t *cv, const md_view &v)
{
    g_md_region_tx = MD_TX0, g_md_region_ty = MD_TY0, g_md_region_th = MD_RETRO_TH;
    if (v.theme.style == 1)
        md_render_retro(cv, v);
    else
        md_render_aera(cv, v);
}

/* ---- the stats overlay (top left): small text only - real and total fps, CPU temperature and use, GPU temperature
 * and clock, fan, APU power. The sensors are read the way PrefBar (X1NONs/PrefBar, GPL-3.0) reads them (menu.inc);
 * the fps are our own counts: real = the game's frames shown, total = everything shown (real + generated). ---- */
#define MS_W 384
#define MS_H 256
#define MS_TX0 0u /* the region's first tile: the top-left corner */
#define MS_TY0 0u
#define MS_TW (MS_W / 128u)
#define MS_TH (MS_H / 128u)
#define MS_BTX0 (MD_BUF_TPR - MS_TW) /* the status banner's first tile: the top-right corner (owner, 2026-12-04: where
                                       * the console's own notifications show) */
struct md_stats_view
{
    int real_fps, total_fps; /* < 0: measuring */
    int cpu_c, gpu_c;        /* temperatures (C); < 0: not available */
    int cpu_pct;             /* CPU use over all 8 cores; < 0: not available */
    int gpu_mhz;             /* GPU clock; < 0: not available */
    int fan_pct;             /* fan duty; < 0: not available */
    int power_w;             /* APU (SoC) power, watts; < 0: not available */
    /* the status banner (2026-12-03): one or two lines above the readings, in capitals (MF_STAT has no small
     * letters) - "FRAME GEN STARTING", "APPLYING RESOLUTION"... nullptr: none. rows: the readings are drawn too. */
    const char *note1 = nullptr, *note2 = nullptr;
    bool rows = true;
    bool right = false; /* the banner's lines against the picture's right edge (the banner alone, top right) */
};
/* white, amber when warm, red when hot */
static md_rgb md_level_col(int v, int warn, int hot)
{
    return v >= hot ? md_rgb{255, 92, 110} : v >= warn ? md_rgb{255, 196, 96} : md_rgb{242, 244, 250};
}
static void md_num(char *s, size_t n, int v, const char *unit)
{
    if (v < 0)
        snprintf(s, n, "--");
    else
        snprintf(s, n, "%d%s", v, unit);
}
/* text with a soft dark shadow (readable over bright scenes); returns the pen's end */
static float md_stext(uint16_t *cv, float x, float y, const char *s, md_rgb k)
{
    g_md_text_a = 0.55f;
    md_text(cv, MF_STAT, x + 2.f, y + 2.f, s, md_rgb{0, 0, 0}, 1.f);
    g_md_text_a = 1.f;
    return md_text(cv, MF_STAT, x, y, s, k, 1.f);
}
static void md_render_stats(uint16_t *cv, const md_stats_view &v)
{
    g_mf_atlas = &g_atlas_aera;
    g_md_scale = 1.f;
    g_md_cw = MS_W, g_md_ch = MS_H;
    memset(cv, 0, (size_t)MS_W * MS_H * 8u);
    const md_rgb LABEL = {176, 182, 204}, VAL = {242, 244, 250};
    const float x0 = 24.f, gap = 9.f, line = 34.f; /* a small margin from the screen's corner */
    char s[32];
    float y = 18.f;
    /* a banner line's pen: the margin from the left, or as far from the right edge (its shadow inside the picture) */
    const auto bx = [&](const char *s) { return v.right ? (float)MS_W - x0 - 2.f - md_text_w(MF_STAT, s, 1.f) : x0; };
    if (v.note1 && v.note1[0]) /* the status banner: pink like the menu's title line, its second line in the label grey */
    {
        md_stext(cv, bx(v.note1), y, v.note1, md_rgb{255, 120, 230});
        y += line;
        if (v.note2 && v.note2[0])
        {
            md_stext(cv, bx(v.note2), y, v.note2, LABEL);
            y += line;
        }
        y += 6.f;
    }
    if (!v.rows)
        return;
    /* 40 REAL   120 TOTAL */
    md_num(s, sizeof(s), v.real_fps, "");
    float x = md_stext(cv, x0, y, s, VAL) + gap;
    x = md_stext(cv, x, y, "REAL", LABEL) + 3.f * gap;
    md_num(s, sizeof(s), v.total_fps, "");
    x = md_stext(cv, x, y, s, VAL) + gap;
    md_stext(cv, x, y, "TOTAL", LABEL);
    /* the rows in three columns: label, temperature / duty, use / clock */
    const float c1 = x0 + 80.f, c2 = c1 + 96.f;
    /* CPU 63°C 47% */
    y += line;
    md_stext(cv, x0, y, "CPU", LABEL);
    md_num(s, sizeof(s), v.cpu_c, "°C");
    md_stext(cv, c1, y, s, v.cpu_c < 0 ? LABEL : md_level_col(v.cpu_c, 70, 85));
    md_num(s, sizeof(s), v.cpu_pct, "%");
    md_stext(cv, c2, y, s, VAL);
    /* GPU 71°C 2230 MHZ */
    y += line;
    md_stext(cv, x0, y, "GPU", LABEL);
    md_num(s, sizeof(s), v.gpu_c, "°C");
    md_stext(cv, c1, y, s, v.gpu_c < 0 ? LABEL : md_level_col(v.gpu_c, 70, 85));
    md_num(s, sizeof(s), v.gpu_mhz, " MHZ");
    md_stext(cv, c2, y, s, VAL);
    /* FAN 38% */
    y += line;
    md_stext(cv, x0, y, "FAN", LABEL);
    md_num(s, sizeof(s), v.fan_pct, "%");
    md_stext(cv, c1, y, s, v.fan_pct < 0 ? LABEL : md_level_col(v.fan_pct, 70, 90));
    /* APU 212 W (sceKernelGetSocPowerConsumption: its 8 lanes in mW, summed as PrefBar does, which calls it the SoC /
     * APU power) */
    y += line;
    md_stext(cv, x0, y, "APU", LABEL);
    md_num(s, sizeof(s), v.power_w, " W");
    md_stext(cv, c1, y, s, v.power_w < 0 ? LABEL : VAL);
}

/* ---- the display layout ---- */
static uint32_t g_md_dx[128], g_md_dy[128];
static void md_init_tiling(void)
{
    for (uint32_t i = 0; i < 128; i++)
    {
        g_md_dx[i] = ((i << 2) & 0x0Cu) ^ ((i << 5) & 0x380u) ^ ((i << 4) & 0x400u) ^ ((i << 6) & 0x800u) ^
                     ((i << 9) & 0xA000u);
        g_md_dy[i] = ((i << 4) & 0x70u) ^ ((i << 5) & 0xF00u) ^ ((i << 9) & 0x1000u) ^ ((i << 8) & 0x4000u);
    }
}
/* a region texel's index in tile-ordered picture arrays (tw tiles a row, MD_TILE_TEXELS each) */
static inline uint32_t md_tile_index(uint32_t x, uint32_t y, uint32_t tw)
{
    return ((y >> 7) * tw + (x >> 7)) * MD_TILE_TEXELS + ((g_md_dx[x & 127] ^ g_md_dy[y & 127]) >> 2);
}
/* a picture blended into the display buffers: its tiles, and its arrays in the display format (md_convert) */
struct md_layer
{
    uint32_t tx0, ty0, tw, th; /* its first tile and tile counts in the display buffer (30 tiles a row) */
    const uint32_t *col;
    const uint8_t *alpha;
    bool hdr;
};

/* the canvas -> the menu arrays in the display format. col: MD_TILES * MD_TILE_TEXELS texels; alpha: as many bytes
 * (HDR only; SDR keeps alpha in the texel's top byte) */
static void md_convert(const uint16_t *cv, uint32_t *col, uint8_t *alpha, bool hdr, uint32_t w = MD_W,
                       uint32_t h = MD_H)
{
    const uint32_t tw = w / 128u;
    for (uint32_t y = 0; y < h; y++)
    {
        const uint16_t *c = cv + (size_t)y * w * 4u;
        uint64_t last_key = ~0ull; /* the previous texel of the row: most of the panel repeats along a row */
        uint32_t last_col = 0;
        uint8_t last_a = 0;
        for (uint32_t x = 0; x < w; x++, c += 4)
        {
            const uint32_t idx = md_tile_index(x, y, tw);
            if (hdr)
            {
                uint64_t key;
                memcpy(&key, c, 8);
                if (key == last_key)
                {
                    col[idx] = last_col;
                    alpha[idx] = last_a;
                    continue;
                }
                last_key = key;
            }
            const uint32_t a8 = ((uint32_t)c[3] * 255u + 32767u) / 65535u;
            if (!hdr)
            {
                uint32_t r = ((uint32_t)c[0] * 255u + 32767u) / 65535u, g = ((uint32_t)c[1] * 255u + 32767u) / 65535u,
                         b = ((uint32_t)c[2] * 255u + 32767u) / 65535u;
                col[idx] = r | (g << 8) | (b << 16) | (a8 << 24);
                continue;
            }
            if (!a8)
            {
                col[idx] = last_col = 0;
                alpha[idx] = last_a = 0;
                continue;
            }
            /* unpremultiply -> sRGB code -> linear -> BT.2020 -> PQ code, premultiplied again */
            const float inv = 255.f / (float)c[3];
            float lin[3];
            for (int k = 0; k < 3; k++)
            {
                int code = (int)((float)c[k] * inv + 0.5f);
                lin[k] = g_mf_srgb_lin[code < 0 ? 0 : code > 255 ? 255 : code];
            }
            const float l2020[3] = {0.6274f * lin[0] + 0.3293f * lin[1] + 0.0433f * lin[2],
                                    0.0691f * lin[0] + 0.9195f * lin[1] + 0.0114f * lin[2],
                                    0.0164f * lin[0] + 0.0880f * lin[1] + 0.8956f * lin[2]};
            uint32_t pq[3];
            for (int k = 0; k < 3; k++)
            {
                const int i = (int)(md_sqrt(md_clip01(l2020[k])) * 4095.f + 0.5f);
                pq[k] = (uint32_t)g_mf_pq[i > 4095 ? 4095 : i] * a8 / 255u;
            }
            col[idx] = last_col = pq[0] | (pq[1] << 10) | (pq[2] << 20);
            alpha[idx] = last_a = (uint8_t)a8;
        }
    }
}

/* one tile: dst = menu + src * (1 - alpha), 8 texels at a time, streaming stores */
__attribute__((target("avx2"))) static void md_blend_tile_sdr(uint8_t *dst, const uint8_t *src, const uint32_t *col)
{
    const __m256i z = _mm256_setzero_si256(), k256 = _mm256_set1_epi16(256);
    for (uint32_t i = 0; i < MD_TILE_TEXELS; i += 8)
    {
        const __m256i d = _mm256_load_si256((const __m256i *)(src + i * 4u));
        const __m256i s = _mm256_load_si256((const __m256i *)(col + i));
        if (_mm256_testz_si256(s, s)) /* nothing of the menu here */
        {
            _mm256_stream_si256((__m256i *)(dst + i * 4u), d);
            continue;
        }
        const __m256i slo = _mm256_unpacklo_epi8(s, z), shi = _mm256_unpackhi_epi8(s, z);
        __m256i alo = _mm256_shufflehi_epi16(_mm256_shufflelo_epi16(slo, 0xFF), 0xFF);
        __m256i ahi = _mm256_shufflehi_epi16(_mm256_shufflelo_epi16(shi, 0xFF), 0xFF);
        alo = _mm256_sub_epi16(_mm256_sub_epi16(k256, alo), _mm256_srli_epi16(alo, 7)); /* 256 - a - a/128 */
        ahi = _mm256_sub_epi16(_mm256_sub_epi16(k256, ahi), _mm256_srli_epi16(ahi, 7));
        const __m256i dlo = _mm256_srli_epi16(_mm256_mullo_epi16(_mm256_unpacklo_epi8(d, z), alo), 8);
        const __m256i dhi = _mm256_srli_epi16(_mm256_mullo_epi16(_mm256_unpackhi_epi8(d, z), ahi), 8);
        _mm256_stream_si256((__m256i *)(dst + i * 4u), _mm256_adds_epu8(_mm256_packus_epi16(dlo, dhi), s));
    }
}
__attribute__((target("avx2"))) static void md_blend_tile_hdr(uint8_t *dst, const uint8_t *src, const uint32_t *col,
                                                               const uint8_t *alpha)
{
    const __m256i m10 = _mm256_set1_epi32(0x3ff), k256 = _mm256_set1_epi32(256),
                  top = _mm256_set1_epi32((int)0xC0000000u);
    for (uint32_t i = 0; i < MD_TILE_TEXELS; i += 8)
    {
        const __m256i d = _mm256_load_si256((const __m256i *)(src + i * 4u));
        const __m256i a = _mm256_cvtepu8_epi32(_mm_loadl_epi64((const __m128i *)(alpha + i)));
        if (_mm256_testz_si256(a, a))
        {
            _mm256_stream_si256((__m256i *)(dst + i * 4u), d);
            continue;
        }
        const __m256i s = _mm256_load_si256((const __m256i *)(col + i));
        const __m256i ia = _mm256_sub_epi32(_mm256_sub_epi32(k256, a), _mm256_srli_epi32(a, 7));
        __m256i out = _mm256_and_si256(d, top);
        for (int sh = 0; sh < 30; sh += 10)
        {
            const __m256i dc = _mm256_and_si256(_mm256_srli_epi32(d, sh), m10);
            const __m256i sc = _mm256_and_si256(_mm256_srli_epi32(s, sh), m10);
            const __m256i c =
                _mm256_min_epu32(_mm256_add_epi32(_mm256_srli_epi32(_mm256_mullo_epi32(dc, ia), 8), sc), m10);
            out = _mm256_or_si256(out, _mm256_slli_epi32(c, sh));
        }
        _mm256_stream_si256((__m256i *)(dst + i * 4u), out);
    }
}
__attribute__((target("avx2"))) static void md_copy_tile(uint8_t *dst, const uint8_t *src)
{
    for (uint32_t o = 0; o < 65536u; o += 128)
    {
        const __m256i a = _mm256_load_si256((const __m256i *)(src + o));
        const __m256i b = _mm256_load_si256((const __m256i *)(src + o + 32));
        const __m256i c = _mm256_load_si256((const __m256i *)(src + o + 64));
        const __m256i e = _mm256_load_si256((const __m256i *)(src + o + 96));
        _mm256_stream_si256((__m256i *)(dst + o), a);
        _mm256_stream_si256((__m256i *)(dst + o + 32), b);
        _mm256_stream_si256((__m256i *)(dst + o + 64), c);
        _mm256_stream_si256((__m256i *)(dst + o + 96), e);
    }
}
/* a whole frame (bytes: whole tiles, 30 to a row) into a display buffer, each layer blended into its tiles on the way
 * (layers do not overlap) */
static void md_copy_frame(void *dst, const void *src, size_t bytes, const md_layer *ly, int nly)
{
    const size_t tiles = bytes / 65536u;
    for (size_t t = 0; t < tiles; t++)
    {
        uint8_t *d = (uint8_t *)dst + t * 65536u;
        const uint8_t *s = (const uint8_t *)src + t * 65536u;
        const uint32_t tx = (uint32_t)(t % MD_BUF_TPR), ty = (uint32_t)(t / MD_BUF_TPR);
        const md_layer *l = nullptr;
        for (int i = 0; i < nly && !l; i++)
            if (ly[i].col && tx >= ly[i].tx0 && tx < ly[i].tx0 + ly[i].tw && ty >= ly[i].ty0 &&
                ty < ly[i].ty0 + ly[i].th)
                l = &ly[i];
        if (l)
        {
            const size_t k = (size_t)(ty - l->ty0) * l->tw + (tx - l->tx0);
            if (l->hdr)
                md_blend_tile_hdr(d, s, l->col + k * MD_TILE_TEXELS, l->alpha + k * MD_TILE_TEXELS);
            else
                md_blend_tile_sdr(d, s, l->col + k * MD_TILE_TEXELS);
        }
        else
            md_copy_tile(d, s);
    }
    if (tiles * 65536u < bytes)
        memcpy((uint8_t *)dst + tiles * 65536u, (const uint8_t *)src + tiles * 65536u, bytes - tiles * 65536u);
    _mm_sfence();
}
