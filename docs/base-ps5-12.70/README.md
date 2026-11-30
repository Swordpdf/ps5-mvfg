# Base PS5, firmware 12.70 — frame generation at 60 Hz, HDR, with `/data` in the sandbox

One console, 2026-11-30. Raw firmware `0x12700001`, profile key `0x12700000`, game `PPSA38500` `01.002.001` EUR.
Base PS5 (Slim, not Pro), 60 Hz TV, **HDR on**. Jailbreak: **OnionHEN + kstuff-ng** (no etaHEN), payload manager on
9021 and FTP, no PS Patch System loaded. **ShadowMount+** exposes `/data` inside the game sandbox (writable
nullfs; the `/data` mount is in 1.7beta4 and later). This is one session, not a compatibility sweep.

## Read-only probes

Two `fwprobe.elf` launches (13:32 and 13:38 local). Both PASSed the code fingerprint `f0dbef4206a1328c` (PSSR off
applied by `pssroff.elf` first: `31 c0 c3 33`), reported the fallback upscaler `0xb7d2db0` after ~3.1 s, and had
the second allocator's GOT slot (`0xa7eb400`) **already resolved at the arm moment** to `0x80029d610`, unchanged
at +240 s (0 changes). `ps5-fwprobe-history.txt` has the same address for both runs, so the row is measured:

```c
{0x12700000u, "12.70", 1, UINT64_C(0x80029d610), 4, 12, 0},
```

13.00's `0x800299610` is mapped on this firmware but is **not** one of the memory functions
(`0x800017f80`, `0x800018100`, `0x800018520`, `0x8000178a0`, `0x800019b40`), so it must not be copied here.
The two probe logs say `12.70 (untested)` because they ran before the row was marked `tested = 1`.

## `/data` must be visible inside the sandbox

On a stock OnionHEN launch this console's game sandbox has no `/data` (the same failure as #76 and #79): the
launch hook works, the game check PASSes, but the module cannot open `/data/ps5-lsfg/module.img`
(`image_loaded 3`) or the player's `Lossless.dll` (`module_start` returns **9**). It is not a permissions problem
(the files are `0777`, the payload is root).

**ShadowMount+ mounts the real `/data` into the sandbox**, so the module's own `/data/...` opens work unchanged.
With ShadowMount+ the unmodified payload loaded on this console: no `data -> download0` symlink, no
copy of `Lossless.dll`, no per-sandbox switch mirror, no module rebuild. This PR therefore only adds the firmware
row; the sandbox workaround from an earlier revision was dropped.

## Payload and setup

Built with SDK v0.50, `VARIANT=120 TESTER=1 SF_POOL_BYTES=0`, module taken from the official v0.4 `baseps5.elf`
(SHA-256 `ee6fb62a428aaf1d67d938c9c4950d757126a9b6622b2083c7d3366c70298057`, `ce9ba945`). The base-console GPU
memory patch is applied by the payload itself (`/data/ps5-fg-patch-gpumem`); no etaHEN and no PS Patch System were
used. The player's `Lossless.dll` (3.2.2.0, 7,521,280 B) is in `/data/ps5-lsfg`.

## Session evidence

From `/data/ps5-fg-loader.txt` (attached):

```
m2inj: firmware 0x12700001 -> profile 12.70
game check: code fingerprint f0dbef4206a1328c (expected f0dbef4206a1328c), 0 region(s) differ, code cave empty
launch hooked: pid 117, 6 display buffers
game alloc #0: 5212 MiB (0x145c00000) type 1 -> rc 0; then largest free run 914 MiB
game patches: 5 applied: pssr-off, gpumem, noblur, skipintro, closefix
module loader returned 0
ps5-fg: done
```

There are no `sandbox: ...` lines: the module reads `/data/ps5-lsfg/module.img` and the DLL through the real
`/data`.

From `/data/ps5-lsfg-run.txt` and `/data/ps5-lsfg-ok.txt` (attached):

```
LSFG backend initialized inside the game
flips=120 gen=99 sub=100 ok=99 ... skipped=0 ... elapsed_ms=6277 game_fps=19.1 gen_fps=15.8 ... running
mvfg: ON ... display 10-bit, ours registered 10-bit
pipeline: ... torn_skips 0 ring_waits 0
label loop: ... real_flips 119 ... label_timeouts 0
```

`ps5-worker.txt` (attached) reports `vblank 16.675 ms (59.97 Hz) -> 1 generated per real frame, base 29.99 fps`,
`MOTION-VECTOR frame generation (mvfg)` and `our display buffers are registered as 10-bit (HDR)`.

This run was a **short check** (6.3 s, 120 flips / 99 generated) with mvfg and warm-up; it is not a performance
measurement. An earlier full session on this console (with a temporary local `/data` workaround, not part of this
PR) showed 30 real + 30 generated at 60 Hz in the menu counter; that session was not timed. The row's
`tested = 1` comes from the measured addresses plus that full session; this check confirms the module loads again
with it. A long session with the ShadowMount+ path is still pending.

## Files

| File | What it is |
|---|---|
| `ps5-fwprobe-20261130-133238.txt` | first read-only probe |
| `ps5-fwprobe-20261130-133830.txt` | second probe (same values) |
| `ps5-fwprobe-history.txt` | allocator address per run (both `0x80029d610`) |
| `ps5-pssroff.txt` | PSSR off applied per launch |
| `ps5-fg-loader.txt` | payload log of the ShadowMount+ session |
| `ps5-lsfg-run.txt` | module counters / frame-generation state for that session |
| `ps5-lsfg-ok.txt` | module "backend initialized" marker |
| `ps5-worker.txt` | worker/refresh/10-bit diagnostics |

No `Lossless.dll`, no extracted proprietary shaders and no game files are included. The logs carry no personal
paths.

## Notes

- Without `/data` in the sandbox (i.e. without ShadowMount+), the payload still fails on this setup; this PR does
  not add a workaround. It documents the requirement.
- The fwprobe runs were made with PSSR off; the payload applies the same patch (`pssr-off`) and the base-PS5
  GPU-memory patch at launch.
