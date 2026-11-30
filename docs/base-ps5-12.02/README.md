# Base PS5, firmware 12.02: one `fwprobe` run

Read-only probe (`native/m2r/fwprobe.c`), launched from PLDMGR on the console; the game was closed, then launched
by hand within the window and left in the world. Nothing was written into the game.

- `ps5-fwprobe-20261130-221049.txt` — the report.
- `ps5-fwprobe-regions.txt` — the six checked code regions, for `native/tools/fp_solve`.
- `ps5-fwprobe-history.txt` — the allocator slot seen by later runs.
- `fp_solve.txt` — `fp_solve` against `FP_HASH` with those bytes.

## What it measured

- Firmware `0x12020000`, no row.
- Second allocator GOT slot (`0xa7eb400`) **resolved at arm** to `0x80029d610` (153 ms after the process appeared)
  and **unchanged after 240 s** (0 changes). The same address as 12.40 and 12.70.
- The fallback upscaler (`0xb7d2db0`) was active after ~39 s.
- Game check **FAIL**, only because this backport leaves the PSSR check alone (`ff 25 ...` import stub at
  `eboot+0x8f67550`) and because VI-Patch's FOV / Weather fix / Unlock hidden settings were in the code cave.
  `fp_solve` shows that replacing the first three bytes of that region with `31 c0 c3` (what the PS Patch System's
  "PSSR off" entry writes) makes the fingerprint exactly `f0dbef4206a1328c`; every other checked region already
  matches. With "PSSR off" applied and those VI-Patch patches off, the check should pass.

## Not done

One run only (no second boot to see the slot again, so the row keeps the fallback at 0), and no full frame-generation
session on this console yet: `tested` stays 0.
