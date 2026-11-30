# Base PS5, firmware 4.03

One console (launch-model base PS5), 2026-11-30. `kernel_get_fw_version` reports `0x04030000`,
profile key `0x04030000`. Homebrew: umtx2, kstuff 1.15 (dr-test3) and BackPork, no etaHEN.
Game: PPSA38500 01.002.001 with an "FW 4xx" backport. Short-to-medium sessions,
visual quality not formally assessed, so the profile keeps `tested = 0`.

## Read-only probes

Two `fwprobe` launches, the second after a full reboot (`ps5-fwprobe-20261130-154352.txt`,
`ps5-fwprobe-20261130-171655.txt`):

- The second allocator was resolved at arm to `0x800209600` both times, with no changes over 240 s:
  the same address as 4.50. Leave `alloc2_fallback = 0` (the slot resolves at arm).
- The active upscaler was the expected fallback (`0xb7d2db0`, vtable `0xa74c4e0`).
- The game check failed on an unmodified launch: code fingerprint `86817823e4ec3798`. This backport
  **keeps the PSSR import stub** (`ff 25 0a 33 48 01 ...` at `0x8f67550`). `fp_solve` on the dumped
  regions finds exactly one match, `31 c0 c3` there, so every other fingerprinted region is identical
  and only "PSSR off" is needed.

## Payload and setup

The sessions used the official v0.4 `baseps5.elf` (SHA-256
`ee6fb62a428aaf1d67d938c9c4950d757126a9b6622b2083c7d3366c70298057`; v0.4 still refused firmwares
without a row) with only its 4.50 row retargeted to 4.03: two bytes, the immediate of the inlined
`fw_profile_for` compare and `FW_PROFILES[4].fw`, `0x04500000` to `0x04030000`. So the loader and
module are the released v0.4 ones; the log line `profile 4.50 (UNTESTED on this firmware)` is that
edited row. Current `main` runs this firmware with `FW_GENERIC`, which has the same values; this row
records the evidence. No DLL or extracted proprietary shaders are included here.

- Game patches were applied **by the payload** (`/data/ps5-fg-patch-{pssr-off,gpumem,fps-unlock,noblur}`):
  `4 applied`, then the game check matched `f0dbef4206a1328c`. The same patches through the
  PS Patch System were too late for the check on this console (m2inj arms ~153 ms after the
  process appears), which made the payload stop with "a different build".
- The PS Patch System was loaded only for its 120 Hz VideoOut setting.
- The user's Lossless Scaling 3.2.2.0 DLL was verified by the payload.
- Settings: `mvfg`, `nosuspend`, `flow75`.
- Launch: 5212 MiB type-1 game allocation, 914 MiB largest free run afterward; six display buffers
  accepted in one call (two game + four added); module loader returned 0.

## Session evidence

Three launches, each ended by the player closing the game:

| Session | Frame generation | Real fps | Generated fps |
|---|---|---|---|
| 1 | 200 s | 27.6 | 54.6 |
| 2 | 138 s | 28.7 | 56.7 |
| 3 (attached logs) | 638 s | 28.6 | 56.4 |

From the attached `ps5-lsfg-run.txt` (session 3, `elapsed_ms=637979`):

- Display refresh 119.52 Hz; two generated frames per real frame; 18240 flips, 17988 generations.
- Motion-vector generation ON and ready; 18205 generating blocks; 2 camera cuts.
- `lastrc=0`, `submit_rc=0`, `bad=0`, `build_fails=0`, `marker_timeouts=0`; the hang log was empty.
- Display buffers 10-bit (HDR output), registered as 10-bit; no format pauses.
- Upscaler input descriptors report 2560 x 1440.

The player saw the expected interpolation artifacts on fast motion; no crashes, freezes or colour
problems. Longer play and visual feedback remain before marking the profile tested.
