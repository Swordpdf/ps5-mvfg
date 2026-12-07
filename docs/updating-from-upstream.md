# Updating the Riviera menu onto a newer ps5-mvfg

This fork is based on upstream **v0.8** (`d7a103e`). The menu look lives almost entirely in
`native/m3b3/menu_draw.h`, so it can be moved to a newer Sword release without redoing the
whole thing.

## Commits to reuse

On branch `riviera-menu`:

| Commit | What it adds |
|---|---|
| `2e00bf2` | Riviera-style layout, palette, banner, icons |
| `33f8d34` | Connected banner hills, left/right value arrows, fixed panel top |
| `982f71c` | Priceup title, Cologne options, gradient selection |
| `2a4b8f8` | Larger description text |
| `a92c595` | Menu settings theme editor |
| `d43551b` | Retro theme and its original DejaVu atlas |
| `066e652` | Editable Retro colours |
| `861b0d3` | Reset follows the active style |
| `ce02e5f` | Theme/Retro files split; Retro hides Header/Selection |
| `3b6d8e6` | Saved Retro themes reload with style=retro |
| `83f9dec` | Retro settings page hides Icons/Header/Selection |
| `1c6a3e7` | Delete saved themes |
| `1ed5eb8` | Font size page |
| `7367254` | V8.0B test label and larger text scales |
| `1de2f1c` | Medium footer/description defaults |
| `cf868dc` | Font size Preset row |
| `d0088d8` | Show CUSTOM on the Font size Preset |

`d43551b` contains the current generated `menu_font.h` and `menu_font_retro.h`; later commits supersede
earlier versions of the same files.

## Steps

1. Fetch the new upstream tag:

   ```bash
   cd /home/naoko/Projects/ps5-mvfg-look
   git fetch origin --tags
   git tag --sort=-creatordate | head
   ```

2. Branch from the new tag (example: `v0.9`):

   ```bash
   git switch -c riviera-menu-v0.9 v0.9
   ```

3. Cherry-pick the commits:

   ```bash
   git cherry-pick 2e00bf2 33f8d34 982f71c 2a4b8f8 a92c595 d43551b 066e652 861b0d3 ce02e5f 3b6d8e6 83f9dec 1c6a3e7 1ed5eb8 7367254 1de2f1c cf868dc d0088d8
   ```

   If a conflict is only in a generated file, prefer the upstream version and regenerate it
   later:

   ```bash
   git checkout --ours native/m3b3/menu_font.h native/m3b3/menu_header.h
   git add native/m3b3/menu_font.h native/m3b3/menu_header.h
   git cherry-pick --continue
   ```

4. If upstream changed `menu_draw.h`, reconcile it by hand. Keep upstream's `md_view`,
   `md_item`, `md_build_pages` and compositor contracts; port the Riviera drawing code on top.
   The files that must stay compatible are:

   - `native/m3b3/menu_draw.h` — drawing and layout
   - `native/m3b3/menu_retro.h` — original neon renderer
   - `native/m3b3/menu_theme.inc` — theme pages and persistence
   - `native/m3b3/menu.inc` — pages, input, switches
   - `native/m3b3/m3b3c.c` — menu memory and compositing

5. Regenerate the banner and font atlas:

   ```bash
   python3 native/m3b3/make_menu_header.py
   python3 native/m3b3/gen_menu_font.py /home/naoko/Projects/fonts
   ```

   The second command needs `Priceup.otf`, `CologneSixty.ttf`,
   `DejaVuSans.ttf` and `DejaVuSans-Bold.ttf` in that directory. The Priceup/Cologne
   fonts are commercial and are not committed to this repository.

6. Build the tester and auto launcher:

   ```bash
   export PS5SX2="$PWD/toolchain/PS5SX2"
   export LOSSLESS_DLL='/run/media/naoko/4TB HDD/PS5/Payloads/Frame Gen/Lossless.dll'
   export SF_POOL_BYTES=0
   bash toolchain/build-all.sh

   export PS5_PAYLOAD_SDK="$PWD/toolchain/ps5-payload-sdk"
   export LLVM_BIN=/usr/bin
   export LLVM_CONFIG=/usr/bin/llvm-config
   PAYLOAD="$PWD/native/one/ps5-fg-tester.elf" OUT=auto-baseps5.elf bash native/auto/build.sh
   ```

   `SF_POOL_BYTES=0` is for the base PS5; drop it for a PS5 Pro build.

7. Preview before sending:

   ```bash
   .venv/bin/python native/m3b3/menu_preview.py frame.png /tmp/preview 1 00211000000000100 0
   ```

8. Commit, push and release:

   ```bash
   git add native/m3b3/menu_draw.h native/m3b3/menu_font.h native/m3b3/menu_header.h \
           native/m3b3/gen_menu_font.py native/m3b3/make_menu_header.py native/m3b3/setup.sh \
           docs/
   git commit -m "menu: port Riviera look to <new version>"
   git push fork riviera-menu-v0.9
   gh release create v0.9-riviera /path/to/auto-baseps5.elf --repo r8tten/ps5-mvfg \
     --target "$(git rev-parse HEAD)" --title "ps5-mvfg <new version> + Riviera menu"
   ```

## If the toolchain is gone

`toolchain/` is git-ignored. Re-create it with:

```bash
bash toolchain/setup.sh
git clone --depth 1 https://github.com/Swordpdf/PS5SX2 toolchain/PS5SX2
```

Then rerun `build-all.sh`.

## Licences

The fork is GPL-3.0-or-later. The banner and generators are original work. Priceup and
CologneSixty keep their own licences; do not publish them or a font-derived atlas unless
you have redistribution rights.
