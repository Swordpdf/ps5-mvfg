# FSR3 replay: tune the generated frame on the PC

This tool runs the console's own FSR3 frame-generation shaders on a PC, on real frames captured from the PS5. You
change `native/m3b3/fsr3/fi_resolve.comp`, replay, and look at the generated frame in about 10 seconds. The same
captured scenes are replayed every time, so a change can be checked against all of them before a console build.

It replays the game-vector path of FSR3 for one generated frame (30→60, t = 0.5), in the same pass order and with
the same push constants as an active block in `fsr3.inc`:

1. `fi_mv_prep` for frame A, then for frame B (motion and depth → the 720p dual-depth images)
2. `fi_mv_scatter_keys` and `fi_mv_scatter_write` (B's vectors projected forward to t)
3. `fi_resolve` (the 4K generated frame)

The shaders run on Mesa's CPU Vulkan driver (lavapipe) in Docker. No GPU is needed.

## What the replay leaves out

| Left out | Why | Effect on the output |
|---|---|---|
| Optical flow (OF fusion) | It needs the OF pyramid passes; it draws about 0.4 % of pixels | Flag 256 is always set: the OF branch never runs |
| HUD boxes and exact UI masks | They come from MOTION's HUD passes (`mvfg.comp`) | HUD elements (minimap, health bar, subtitles) are warped like the world, so they show doubled. Ignore them |
| 2 generated frames (30→90/120) | One pair, one t | Only gens 1 is replayed |

Everything else is the console's shader, compiled from the live source by the same glslang flags.

## One-time setup

- Docker Desktop running, and the build image `ps5-mvfg-build:ubuntu24` present (the normal payload build needs it).
- The PS5Upload engine running on this PC (its MCP server at `http://127.0.0.1:19113/mcp`).
- The console address in `native/tools/local.json` (`{"host": "<console-ip>"}`, see `local.example.json`; gitignored) or `PS5_HOST`.
- Build the image, shaders and host:

```
python -I native/tools/replay/replay.py build
```

This builds the `ps5-mvfg-replay` image the first time (the build image plus `mesa-vulkan-drivers`). Every `run`
recompiles the shaders from the live sources first, so `build` is only needed once.

## Capture a scene on the console

Needs a payload with the replay switch: menu version **V0.9 CAL13** or later. FSR3 must be on, and sharpening saved
OFF before the game launches. Sharpening holds ~96 MiB until relaunch, and then the capture's two slots do not fit
on a base PS5.

Drive or walk into the situation you want, then on the PC:

```
python -I native/tools/replay/replay.py capture <name>
```

This creates `/data/ps5-fg/switches/replay` and waits for the worker log line `mvcalib: saved`. Then it deletes the switch,
downloads the set and prepares it. The set is the next two consecutive real frames. Each comes with the game's motion
vectors and depth at render size (exact), and its final 4K frame as shown. It lands in
`native/m3b3/runs/replay-<name>/` (gitignored): `index.txt`, the `ps5-cal-*` files, `in/` (the shader inputs, linear),
`A.png` and `B.png`.

Capture several situations once and keep them: straight fast driving, a turn, close traffic, a crash, hurt (red
damage vignette), on foot, foliage. Use `replay.py list` to see what you have.

The console side is `mvcalib.inc` with `g_cal_shift = 1`. Each slot's frame is the one its vectors belong to, which is
frame seq + 1: the H1 pairing measured on 2026-12-03. The older calibration switch `/data/ps5-fg/switches/mv-calib` keeps its old
alignment, and its sets cannot be replayed.

## Replay

```
python -I native/tools/replay/replay.py run <name> [--flags 40000] [--not 0] [--tint] [--tag x] [--crop x0,y0,w,h]
```

- `--flags` (hex) is OR'd into the resolve's flags. Bits that matter:
  - `40000`: bit 18, `fill_fix()`, all of the 2026-12-03 changes
  - `20000`: bit 17, `shadow_move()` (rejected on the console). It is compiled out of the console's resolve
    (`FSR3_SHADOW_MOVE=0`, which keeps the lean resolve at 80 VGPRs); `build.sh` builds it into the replay's.
- `--not` (hex) clears bits.
- The base flags are what the console sends for these settings: `512 | 256`, plus `128 | 1` for 10-bit frames.
  10-bit frames use the software 2:10:10:10 variant (`HW_HDR=0`), because lavapipe has no PS5 raw views. SDR uses the
  `HW_HDR=1` variant.
- `--tint` runs once more with bits 11 and 19. Bit 19 is a replay-only mode in `fi_resolve.comp`: it writes the
  branch ID exactly (red = branch × 16, green = 255 on a hole), not the 50 % tint. You get:
  - `branch-<tag>.png`: the branch colours
  - `tint-<tag>.png`: the colours over the frame
  - `ids-<tag>.npy`: a branch-ID array, for your own statistics
  - each branch's share of the frame, printed

  The colours are the console tint's, from `dbg_col`: green A+B, cyan shadow hold, blue OF, yellow ramp, orange
  A only, magenta A held, purple B only, pink B held, red neither:B, dark red neither:A, violet neither held, white
  minimap, grey still. Holes are striped darker.
- Outputs go to `native/m3b3/runs/replay-<name>/`:
  - `gen-<tag>.png`: the generated frame at 4K, tone-mapped like the TV
  - `strip-<tag>.png`: A | G | B at half size
  - `crop-<tag>.png`: with `--crop`, full size
  - `gen-<tag>.raw`: the words, linear

A typical loop: edit `fi_resolve.comp`, then:

```
python -I native/tools/replay/replay.py run fast-straight --flags 40000 --tag try1 --crop 1250,1600,1400,560
python -I native/tools/replay/replay.py run fast-straight --flags 40000 --tag try1 --tint
```

Then compare with `--tag base` (no flags: the committed behaviour) on every saved scene. Only when it is clean on all
of them does it go to the console (`gen_fsr3_spv_h.sh`, payload build, test).

## Files

| File | What it is |
|---|---|
| `replay.py` | Capture, fetch, prepare, build, run, PNGs, branch statistics |
| `replay.cpp` | The headless Vulkan host: images, descriptor sets and push constants as `fsr3.inc` has them |
| `replay_mvfg.cpp` | The same for MOTION: `mvfg.comp`'s passes as `mvfg.inc` records them (see below) |
| `synth.py` | A synthetic set with a known answer, and its score (see below) |
| `score.py` | MOTION variants scored on every set at once: against a real middle frame, and pair by pair (see below) |
| `build.sh` | Run in the image: compiles FSR3's 4 passes (resolve twice), MOTION's 9 (optimised as the console's are) and the hosts into `build/` (gitignored) |
| `Dockerfile` | `ps5-mvfg-replay` = `ps5-mvfg-build:ubuntu24` + lavapipe |

## Checking the replay against the console

The replay should reproduce the console's generated frame up to filtering and float rounding. To check it:

1. Take a normal frame capture (`/data/ps5-fg/switches/capture`: real, generated, real) right after a replay capture, in the
   same situation.
2. Compare by eye. The same frames cannot be in both captures: each capture needs its own staging memory and only one
   fits at a time.

One known difference: the console's 10-bit path reads the frames through hardware `2_10_10_10_UNORM` views
(`HW_HDR=1`), while the replay reads them with the software unpack. Both use the same 0..255 scale.

## MOTION (mvfg.comp) on the same sets

`run <name> --motion` replays MOTION's own passes instead of FSR3's, from the live `native/m3b3/mvfg.comp`, in the
order and with the descriptor sets and push constants of `mvfg.inc`'s `mvfg_record` for one generated frame:

1. pass 0 for frame A, then for frame B (the game's motion and depth into the 3-slot ring, tagged)
2. pass 1 (prep), 2 and 3 (scatter), the pyramid (4 down × 9, 5 up × 9), 10 (hole check)
3. pass 7 (the HUD check, when bit 0 is set), then 6 (the resolve, 4K)

The capture is the same: `/data/ps5-fg/switches/replay` is read by `mvcalib.inc` whatever the generator, so a set
captured with MOTION running replays with both. `--flags` and `--not` (hex) are `hud_mask` bits, over the console's
defaults with the UI masks on: `1 | 200 | 10000` (the shadow's edge, on since TEST 5J; plus `2` for 10-bit frames,
which `mvfg.comp` unpacks itself). The other shadow and exit-band bits are opt-outs, as their switches are: `--flags
20000` is `noshadowhold`, `--flags 200000` is `noexitfix`. A shader older than TEST 5J reads bit 16 as something else
or not at all: replay it with `--not 10000`.

```
python -I native/tools/replay/replay.py run fast-straight --motion --tag base
python -I native/tools/replay/replay.py run fast-straight --motion --comp ../other-tree/native/m3b3/mvfg.comp --flags 20000 --tag try1 --tint
```

- `--comp <file>` compiles that `mvfg.comp` instead of the tree's (into `build/comp-<hash>/`): another branch's
  shader on the same captures, without switching branches.
- `--t` is the generated frame's time (default 0.5).
- `--tint` runs once more with `--tint-bits` (default `400000`: `exitdebug`, the exit band tinted by the rule that
  drew it) and writes `tint-<tag>.png`: the shader's own debug colours. Bit 10 tints the UI masks; a branch with
  another tint names its bit.

| Left out | Why | Effect on the output |
|---|---|---|
| The UI masks (pass 7 half 2, pass 11) and UI motion (pass 12) | The game's UI layer is not in the capture | With bit 9 the masks are given as empty and valid: the resolve takes its "exact masks" paths as on a console with the masks on, and the HUD is warped like the world. Ignore the HUD. `--not 200` gives the hand-made HUD rules instead, from a single block's pass 7 (no votes held from earlier blocks) |
| The Guard (pass 8) | Not written yet | As with `/data/ps5-fg/switches/noguard` |
| 2 generated frames | One pair, one t | Only gens 1 |

The modules are the console's: `build.sh` compiles each pass with `gen_mvfg_spv_h.sh`'s commands (`glslangValidator`,
then `spirv-opt -Os --strip-debug`, then `spirv-val`), so with the same tool versions a pass here is word for word the
one in `mvfg_spv.h`. Optimised or not, the generated frame is the same to one level in 255 (rounding, on a few percent
of the pixels).

## Scoring MOTION on every set (score.py)

`run --motion` shows one pair. `score.py` replays every captured set with several variants of the shader and puts
numbers on each, so a change is measured on all the scenes before it goes near the console:

```
python -I native/tools/replay/score.py pairs out/pairs main=tree try=../other-tree/native/m3b3/mvfg.comp:20000
python -I native/tools/replay/score.py truth out/truth main=tree try=../other-tree/native/m3b3/mvfg.comp:20000 -- turn fast-straight
```

A variant is `<name>=<mvfg.comp | tree>[:<hud_mask bits, hex>]` (`tree` = this tree's shader; the bits as `--flags`).
After `--`, the sets to score; none = all. Each writes `scores.csv` and a sheet per set or pair into the folder.

- **`pairs`**: every pair of consecutive frames, at the real speed and t = 0.5, as on the console. No real frame is
  there to compare with, so it counts what needs none, on the near ground (the lower 3/5 of the screen, HUD areas left
  out): `isolated` = pixels more than 32 levels off all four neighbours, per megapixel (grain, speckle; the real
  frame's own count is printed beside it); `held` = the share of the moving ground shown as the real frame B;
  `diff` = the share of pixels more than 24 levels off the first variant's.
- **`truth`**: for sets of three frames F0 F1 F2 (a console with room for three capture slots; a Pro has). MOTION makes
  the frame between F0 and F2, scored against F1, the real frame that was there. Per variant, on the near ground and on
  the whole screen: `err8` = the error of the mean luminance of 8x8 blocks (structure and lighting; blind to grain),
  `gross` = the share of blocks more than 16 levels off, `err1` = the pixel error, `dark` = the share of pixels more
  than 60 levels darker than the real frame (#213's dark dots). For scale it also gives `err8` for the nearer real
  frame shown as it is, and for the blend of F0 and F2.

The motion between F0 and F2 is twice a frame's, so `truth` is a harder test than the console, and its vectors have to
be made from one-frame vectors. Two ways, and they do not measure the same thing:

- **composed** (the default; as in #213's mreplay): F2's motion to F0 is F2's own vector, then F1's from where that
  lands, and the frame is made at F1's real time between F0 and F2, measured on those vectors (the frames are not evenly
  spaced; F0's own vectors are stretched to the same span). The vectors and the time are the right ones for the pair.
  Two things to know when reading its numbers. One time for the whole screen cannot be right where the two frames'
  motions are not in the same proportion everywhere (a camera turn that speeds up while the player runs: on one such
  set B's texels land a median of 4 px, and a tenth of them 70 px, from where F1 has them). And where both samples
  are visible the resolve shows A's when t is under 0.5 and B's from 0.5 up: most measured times are a little under
  0.5, so this test mostly scores A's side, which the console does not show at 30 -> 60 (t = 0.5).
- **`--doubled`**: F0's and F2's vectors doubled, t = 0.5. Cruder for the pair, but B's texels land exactly where F1
  has them (half of twice F2's vector is F2's vector), whatever the spacing of the frames, and at t = 0.5 the resolve
  shows B's side, as on the console at 30 -> 60. So it scores B carried a whole frame's motion instead of half. A's
  side is a guess (its vectors assume evenly spaced frames) and shows only where B has nothing.

The side matters more than the vectors: with doubled vectors, t = 0.49 instead of 0.5 took the near ground's `err8`
from 1.66 to 3.06 on a slow walk and from 8.32 to 10.69 on a driving set. Neither test is the console's half-frame
case; run both, and look at the sheets before trusting one set's number.

Limits: the replay has no UI, so HUD areas are left out of every measure (the top band, the minimap's corner, the
bottom right prompts). The measures were tuned on SDR sets from one console (PS5 Pro 13.60, render 2560x1440). Each
replay runs lavapipe on one thread (`LP_NUM_THREADS=1`): pass 10 reads and writes the level-0 motion image in one
dispatch, and on several threads two runs of the same input differ by thousands of pixels; `--jobs` replays several
sets at a time instead.

## Without Docker, without PS5Upload

- `REPLAY_NATIVE=1` builds and runs on the PC itself: it needs `glslangValidator`, `g++`, the Vulkan loader, and
  a CPU Vulkan driver (lavapipe) named by `VK_DRIVER_FILES=<path>/lvp_icd.json`; `VULKAN_INC=<dir>` if the Vulkan
  headers are not installed. `REPLAY_DEVICE=<part of a device name>` picks among several Vulkan devices.
- `PS5_FTP_PORT=<port>` (or `"ftp_port"` in `local.json`) makes `capture` use the console's FTP server instead of
  the PS5Upload engine.
- A tester build removes `/data/ps5-fg/switches/replay` when its payload starts (`native/one/cleanup.inc`): `capture` creates
  it afterwards, with the game running, so nothing changes for it.

## A synthetic set with a known answer

```
python -I native/tools/replay/synth.py make synth-road
python -I native/tools/replay/replay.py run synth-road --motion --tag base
python -I native/tools/replay/synth.py score synth-road base
```

`synth.py make` writes a set like a prepared capture, plus `truth.png`: a road that grows about its vanishing point
(driving straight: the bottom and side edges are where it leaves the screen), a static sky, and a block with a shadow
that both stay put on the screen while the road moves under them. `score` gives the mean difference from the truth
and the share of pixels over 24 levels off, per region (exit band, shadow, around the car, the rest of the road), and
`err-<tag>.png`. It checks the hosts without a console, and shows what a rule does where the right picture is known.
It is not the game: grain, lighting and the parts under a real car are not modelled.
