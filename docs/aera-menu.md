# Aera-style menu (fork addition)

This fork keeps ps5-mvfg v0.8's behaviour and replaces only the in-game menu's look.

- **Palette:** Aera-style blue navbar and selection, black translucent rows/footer, white text.
- **Header:** an original 820 x 205 blue palm banner, with `FRAME GEN` and `PS5-MVFG` drawn over it.
- **Position:** right side, inside the existing 1024 x 1152 display region.
- **Rows:** the original left icons, right chevrons, value arrows and ON/OFF checkboxes.
- **Footer:** `PS5-MVFG · V0.8` with the up/down arrows.
- **Description:** blue hairline and black box below the list.

No Aera code, fonts, GTA sprites or example image are included. The banner is generated from scratch by `native/m3b3/make_menu_header.py`.

## Files

- `native/m3b3/menu_draw.h` — the new renderer.
- `native/m3b3/menu_header.h` — generated banner pixels.
- `native/m3b3/make_menu_header.py` — regenerates `menu_header.h` (needs Pillow).
- `native/m3b3/setup.sh` — stages `menu_header.h` for the module build, like `menu_font.h`.

## Build

Follow the upstream `BUILD.md`. The banner is baked into the module, so no new runtime files are needed:

```bash
python3 native/m3b3/make_menu_header.py   # only when changing the banner
```

## Licence

The fork remains GPL-3.0-or-later, like ps5-mvfg. The banner and its generator are original work.
