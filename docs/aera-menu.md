# Aera-style menu (fork addition)

This fork keeps ps5-mvfg v0.9's behaviour and replaces only the in-game menu's look.

- **Palette:** Aera-style black navbar, black translucent rows/footer, white text, and a blue-to-dark-blue gradient on the selected row. The navbar and the footer bar each have their own colour and both default to black.
- **Neon palette:** nine neon colours — blue, green, lime, yellow, orange, red, pink, magenta and purple — join NEON CYAN in the Colours, Glow colour and Tint pickers.
- **Header:** an original 820 x 205 blue palm banner, with `FRAME GEN` in Priceup and `PS5-MVFG` in Cologne over it.
- **Position:** right side by default; the Aera layout can place it anywhere on the 3840 x 2160 screen. The 1024 x 1664 Aera tile window follows the panel, so the compositor only blends the tiles it needs. Retro keeps its original 1024 x 1152 window.
- **Rows:** CologneSixty text, Font Awesome 7 Free Solid icons in Aera (Retro keeps its v0.8 icons), right chevrons, value arrows and ON/OFF checkboxes.
- **Footer:** `MADE BY SWORDPDF`.
- **Description:** blue hairline and black box below the list; the panel top stays fixed when the help changes height.
- **Menu settings:** `Theme` first, then `Layout and Size` (Aera only), then Icons, Banner, Selector, Colours, Font size, Manage themes and Reset. Built-in `LUXURY` is this look; built-in `RETRO` is the original v0.8 neon menu. Changing an Aera setting switches to `CUSTOM`, and `Manage themes > Save current as theme` writes `MY THEME N`. Colours, icons, header image, banner text and the selector style are editable. Retro has its own Colours page: border gradient, body top/bottom, selection glow and text; editing them keeps the Retro renderer and marks the theme CUSTOM. Retro's Menu settings page hides Layout and Size, Banner, Selector and Icons (it has none of those), leaving Theme, Colours, Font size, Manage themes and Reset. The v0.9 Upscaling, Game patches and Tuning pages sit alongside these unchanged. Delete appears only for a saved theme, removes its file and manifest entry, and falls back to the built-in theme of the same style.
- **Selector:** Menu settings row opening the Selector page. Selector style is `GRADIENT`, `SOLID`, `EDGES`, `BORDER` or `ANIMATED`. Gradient shows Gradient left/right and Gradient direction; Edges shows Edge/Border width and Bracket length; Border shows Edge/Border width and Border corners; Animated shows Animation (`RAINBOW`, `SWEEP`, `FLOW`, `WAVE`, `SPARKLE`, `LAVA LAMP`), Animation speed, and — except for Rainbow — Animation strength and Animation colour. Opacity, Glow and Glow colour apply to every style. Selector colour is shown for Solid, Edges, Border and the non-rainbow animations, and hidden for Gradient and Animated Rainbow. Animation colour is the sweep/flow/wave highlight; Glow colour is `ACCENT` plus the 28 palette colours. The old Selection left/right rows moved off the Colours page and are the Gradient left/right colours. `Reset selector` restores the selector defaults without touching the banner. Animated redraws about 20 times a second.
- **Banner:** Header (`IMAGE` / `TEXT`), Banner design (`PALM` / `VICE`, shown for `IMAGE`; `VICE` is a deep indigo background with a soft purple glow and detailed palms framing the edges), independent Title align and Subtitle align (`LEFT` / `CENTER` / `RIGHT`), Subtitle (`ON` / `OFF`), Text glow (`0–100`), Glow colour (`ACCENT` plus the 28 palette colours), Title animation, Subtitle animation, Animation speed (`0–100`, default 32, shown while either text animation is on), Accent animation (`LEFT→RIGHT` / `RIGHT→LEFT` / `OFF`), Accent animation colour (`ACCENT` plus the 28 palette colours, shown only when the animation is on), Tint (`OFF` plus the 28 palette colours), Darken (`0–100`) and Reset banner. Animations are `OFF`, `WAVE`, `PULSE`, `RAINBOW`, `TWO TONE` and `NEON`, chosen separately for each line. `WAVE` moves each letter up and down, `PULSE` scales the line and its halo, `RAINBOW` cycles the text and halo colours, `TWO TONE` swaps white and the Glow colour every second, and `NEON` gives each letter a pale Glow-coloured core, a tight tube edge and a soft halo with occasional neon-sign flickers. Animation speed drives all five text animations; 32 keeps the original WAVE, PULSE, RAINBOW and TWO TONE speeds and runs NEON at 0.75x, 0 is slower and 100 is faster. Tint and Darken affect the image only; alignment, glow, glow colour and the animations also work with the plain `TEXT` header. Defaults keep the original centred banner: banner design PALM, title and subtitle centred, subtitle ON, glow 0, glow colour ACCENT, both text animations OFF, animation speed 32, accent animation OFF, accent animation colour ACCENT, tint OFF, darken 0. **Square resets the selected value to its default.**
- **Layout and Size:** Anchor (left/center/right), horizontal and vertical position, menu width, menu size, visible rows, row height, header height, page strip height, horizontal padding, and resets for positions and sizes. Anchor snaps Horizontal position to `0.075` (left), `0.500` (centre) or `0.924` (right); Horizontal and Vertical are screen fractions, and negative values are allowed. Menu size is `SMALL` (0.85x), `MEDIUM` (1.0x) or `LARGE` (1.3x); it scales the text and vertical layout, and the panel width, which still caps at 896 px. Values are stored with the theme, so a saved theme keeps its layout. Pages longer than the visible-row count scroll. Rows default to and reset to 12; menu width caps at 0.875 (896 px), which keeps enough slack in the tile window for smooth horizontal placement. The panel top stays fixed when its height changes; the taller Aera canvas gives 12 larger rows room without moving it. Menu width is normalised to 1024 px and heights to 1152 px. **Square resets the selected value to its default.**
- **Square:** in any value row, Square restores that row to its default. The help box adds this sentence to every value row.
- **Sliders:** every numeric row shows a rounded slider before its value, filled from the row's minimum to maximum. It is an indicator only; left/right or the left stick still changes the value.

- **Manage themes:** Menu settings row opening Theme, Save current as theme and Delete theme. The Theme row is the same list as the main settings row and applies the chosen theme. Delete removes the selected saved theme and its manifest entry. It acts only on one of the player's saved themes.

No Aera code, GTA sprites or example image are included. The banner is generated from scratch by `native/m3b3/make_menu_header.py`.

## Fonts

`menu_font.h` is generated from the user-supplied `Priceup.otf` (banner title), `CologneSixty.ttf` (rows/nav/footer/help), Font Awesome 7 Free Solid (Aera icon column) and DejaVu Sans (chevron, sparkle, stats). The `menu_font_retro.h` atlas keeps the original v0.8 DejaVu glyphs for Retro. The Priceup/Cologne and Font Awesome font files are **not** part of this repository; supply your own licensed copies before regenerating the atlas.

## Files

- `native/m3b3/menu_draw.h` — the new renderer.
- `native/m3b3/menu_header.h` — generated banner pixels.
- `native/m3b3/make_menu_header.py` — regenerates `menu_header.h` (needs Pillow).
- `native/m3b3/menu_font.h` — generated Aera glyph atlas (Priceup + CologneSixty + Font Awesome + DejaVu).
- `native/m3b3/menu_font_retro.h` — the original v0.8 DejaVu atlas for the Retro renderer.
- `native/m3b3/gen_menu_font.py` — regenerates `menu_font.h`.
- `native/m3b3/setup.sh` — stages the generated headers for the module build.
- `native/m3b3/menu.inc` — pages, input and frame-generation settings.
- `native/m3b3/menu_theme.inc` — Menu settings pages, theme persistence and saved themes.
- `native/m3b3/menu_retro.h` — the original v0.8 neon renderer, kept separate.

Font size page: option text, footer text, header text and description text, each DEFAULT/SMALL/MEDIUM/LARGE. Runtime glyph scaling; the banner title stays fixed.

Layout keys are written with the theme as `lay_anchor`, `lay_x`, `lay_y`, `lay_w`, `lay_size`, `lay_rows`, `lay_row_h`, `lay_head_h`, `lay_strip_h` and `lay_pad`, with `lay_version=2` marking screen-relative positions. Fractional values use thousandths so the file stays plain integers. Version 1 theme files are converted once from the old canvas-relative position; files older than the layout page fall back to the original right-side layout.

Colour keys are written as `accent`, `nav`, `sel_l`, `sel_r`, `body`, `foot_col`, `text` and `desc` (0–27 palette).

Selector keys are written as `gradient` (0 GRADIENT, 1 SOLID, 2 EDGES, 3 BORDER, 4 ANIMATED), `sel_opacity`, `sel_glow`, `sel_glow_col` (0 ACCENT, 1–28 palette), `sel_col`, `sel_dir`, `sel_width`, `sel_bracket`, `sel_corners`, `sel_anim` (0 RAINBOW, 1 SWEEP, 2 FLOW, 3 WAVE, 4 SPARKLE, 5 LAVA LAMP), `sel_anim_speed`, `sel_anim_strength` and `sel_anim_col` (0–27 palette). The existing `sel_l` / `sel_r` colours are the Gradient left/right. They save with the theme; `Reset selector` restores these defaults.

Banner keys are written as `banner_design` (0 PALM, 1 VICE), `banner_title_align`, `banner_sub_align`, `banner_sub` (0 ON, 1 OFF), `banner_glow` (0–100), `banner_glow_col` (0 ACCENT, 1–28 a palette entry), `banner_anim_title` / `banner_anim_sub` (0 OFF, 1 WAVE, 2 PULSE, 3 RAINBOW, 4 TWO TONE, 5 NEON), `banner_anim_speed` (0–100, default 32), `banner_accent_anim` (0 LEFT→RIGHT, 1 RIGHT→LEFT, 2 OFF, the default), `banner_accent_col` (0 ACCENT, 1–28 a palette entry; the row is hidden while the animation is off), `banner_tint` (0 OFF, 1–28 a palette entry) and `banner_darken` (0–100). They save with the theme and reset with `Reset banner`. While WAVE, PULSE, RAINBOW, NEON or the Accent animation is on, the menu redraws about 20 times a second; TWO TONE redraws only when its swap changes.

Theme files:

- active theme: `/data/ps5-fg-menu-theme.txt`
- saved themes: `/data/ps5-fg-menu-themes/*.txt`
- manifest: `/data/ps5-fg-menu-themes/list.txt`

## Build

Follow the upstream `BUILD.md`. The banner and glyphs are baked into the module, so no new runtime files are needed:

```bash
python3 native/m3b3/make_menu_header.py
python3 native/m3b3/gen_menu_font.py /path/to/fonts /path/to/"Font Awesome 7 Free-Solid-900.otf"
# Priceup.otf, CologneSixty.ttf, DejaVuSans*.ttf in fonts/
```

## Licence

The fork remains GPL-3.0-or-later, like ps5-mvfg. The banner and its generator are original work. The Priceup and CologneSixty fonts keep their own licences and are not redistributed here. Font Awesome Free icons are by Fonticons, Inc. under CC BY 4.0; the font files are not redistributed here. The Retro atlas is the original v0.8 DejaVu data.

See [`updating-from-upstream.md`](updating-from-upstream.md) for porting this look to a newer ps5-mvfg release.
