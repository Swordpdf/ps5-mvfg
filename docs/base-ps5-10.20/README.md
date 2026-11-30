# Firmware 10.20

One console (base PS5), 2026-11-30. Raw firmware `0x10200006`, profile key `0x10200000`.
Read-only `fwprobe` runs, then one short frame generation session, so the profile keeps `tested = 0`.

## Read-only probes

| Run | PSSR check | Code fingerprint | Game check | Allocator slot at arm | After 240 s |
|---|---|---|---|---|---|
| `ps5-fwprobe-20261130-121315.txt` | unpatched import stub | `86817823e4ec3798` | FAIL | `0x80028d670` (resolved) | unchanged |
| `ps5-fwprobe-20261130-125010.txt` | `31 c0 c3` (`pssroff.elf`) | `f0dbef4206a1328c` | PASS | `0x80028d670` (resolved) | unchanged |

`ps5-fwprobe-history.txt` records the same allocator address for both of the first two runs.

- **Game check.** This console's backport leaves the PSSR availability check (`eboot+0x8f67550`) as the original
  import stub. `native/tools/fp_solve.c` on `ps5-fwprobe-regions.txt` (from the failing run) finds a single match:
  `31 c0 c3` over the stub's first three bytes, the rest unchanged. That is the "PSSR off" patch, so every other
  checked byte matches the build the addresses are for. With `pssroff.elf` running, the game check passes.
- **Upscaler.** In both runs the active upscaler is the fallback (`eboot+0xb3d2db0`, vtable `eboot+0xa34c4e0`), the
  one the frame generation reads its motion vectors from.
- **Allocator.** The second allocator's GOT slot (`eboot+0xa3eb400`) is already resolved when m2inj arms, to
  `0x80028d670`, and does not change. 13.00's `0x800299610` is mapped on this firmware but is none of the memory
  functions. The row keeps the probe's fallback `0x80028d670` (both runs agree); it is only used if the slot is
  ever lazy at arm.
- **Required functions.** `sceKernelAllocateDirectMemory` and `sceKernelMapDirectMemory` both resolve.

## Session (base PS5)

The loader was built from this branch with `TESTER=1 VARIANT=120 SF_POOL_BYTES=0`, using SDK v0.50. The module was
extracted with `MODULE_FROM` from the official v0.4 `baseps5.elf` (SHA-256
`ee6fb62a428aaf1d67d938c9c4950d757126a9b6622b2083c7d3366c70298057`); the tested payload's SHA-256 begins `9e8d45dc`.
`pssroff.elf` ran with `/data/ps5-pssroff-gpumem`, so both "PSSR off" and "GPU memory -1 GiB" were applied
(`ps5-pssroff.txt`: 10/10 sites). No other game patches and no FPS unlocker.

`ps5-fg-loader.txt`:
- Game check passed, code cave empty. The second allocator slot resolved at arm to `0x80028d670`.
- The game's GPU block was 5212 MiB, leaving a largest free run of 914 MiB.
- Six display buffers registered in one call (rc 0). Module loader returned 0.
- Upscaler inputs published from the fallback upscaler at 2560x1440.

`ps5-lsfg-run.txt`, at `elapsed_ms=53978`:
- `game_fps=28.9`, `gen_fps=28.3`. The display ran at 59.97 Hz (120 Hz output not configured), so one generated
  frame per real frame.
- Motion-vector generation ON, selected by HDR auto-detection (10-bit display buffers): 1530 of 1532 blocks generating.
- `lastrc=0`, `submit_rc=0`, `bad=0`, `build_fails=0`.
- `marker_timeouts=0`, `label_timeouts=0`, `guard_timeouts=0`, `flip_retries=0`. The hang log was empty.

A 54 s session, so the profile keeps `tested = 0`.

## Setup needed

- **"PSSR off"** before launching the game: the `patches/PPSA38500.xml` entry, or `native/patch/pssroff.elf`.
- **Base PS5:** also the "GPU memory -1 GiB" game patch, and a build with `SF_POOL_BYTES=0`.
- **No FPS unlocker that writes into the code cave** (`eboot+0x8f6a000`). With one loaded, the game check reports
  "code cave NOT EMPTY" and the payload stops.

## Still to do

A longer session (and ideally 120 Hz output) before setting `tested = 1`.
