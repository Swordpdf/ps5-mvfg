# mreplay - MOTION on the PC, scored against a real frame

`mreplay` runs MOTION's own shader (`native/m3b3/mvfg.comp`, passes 1, 2, 3, 4, 5, 10 and 6) on the PC with Mesa's CPU
Vulkan driver (lavapipe), on frames captured from the console. It uses the same SPIR-V, pass order, push constants and
bindings as `mvfg.inc`'s MOTION block. The HUD rules, the UI masks and the Guard are not in it: it measures the world.

The test: three consecutive real frames F0 F1 F2 from the calibration capture. MOTION makes the frame between F0 and F2
(F2's motion to F0 composed from the game's two one-frame vectors). That frame is scored against F1, the real frame that
was really there. Each run takes about 8 s, so a shader change can be measured before it goes near the console.

## Setup

```bash
docker build -t mvfg-mreplay native/tools/mreplay
```

The host needs Python 3 with numpy and Pillow (prep and scoring run there). The set must be inside the repo, for
example `native/m3b3/runs/<name>` (gitignored): the repo is mounted at `/repo`.

## Use

1. On the console, during the motion you want to test (a fast turn, say): `mkdir /data/ps5-mv-calib`. Three frames are
   saved to `/data/ps5-framegen-logs/` (`ps5-cal-mv-*.bin`, `ps5-cal-frame-*.raw`, `ps5-cal-index.txt`). Copy them into
   `native/m3b3/runs/<name>/`.
2. Prepare, build, run:

```bash
python native/tools/mreplay/mreplay.py prep native/m3b3/runs/<name>
python native/tools/mreplay/mreplay.py build                      # -> native/tools/mreplay/build
python native/tools/mreplay/mreplay.py run native/m3b3/runs/<name>
```

The output gives MAE, PSNR and gross errors (> 48) against F1, next to two baselines (the nearer real frame, and the
blend of the two), plus the share of dark dots. `gt/err-<tag>.png` and `gt/gen-<tag>.png` show where.

To compare a change, build it into its own folder and run with a tag:

```bash
python native/tools/mreplay/mreplay.py build test " -DMVFG_SOMETHING=0"
python native/tools/mreplay/mreplay.py run native/m3b3/runs/<name> --spv test --tag test
```

`--dump` also writes the level-0 motion field and the hole map (`gen-<tag>.raw.lvl0`, `.keys`). `--hud <mask>` sets
`hud_mask` (default 0).

## Two things the captures need (both measured)

- **Slot k's vectors and depth are frame k+1's.** `mvcalib.inc` records the chain for frame k at frame k+1's flip.
  Checked on four sets: F0 -> F1 warps best with slot 0's vectors (MAE 4.1 against 6.2 with slot 1's). Paired the
  other way, the railing in a turn comes out in false blocks. So F1's motion and depth are slot 0's and F2's are slot
  1's. F0's depth and motion are not in a 3-frame set; `prep` builds them by splatting F1's.
- **F1 is not half-way.** In a turn the frames are not evenly spaced. One slow set had F1 at t = 0.73, and scoring it
  at 0.5 doubled its error. `prep` writes F1's real time (`t_true.txt`), and `run` uses it unless `--t` is given.
