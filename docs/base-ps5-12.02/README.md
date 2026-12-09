# Base PS5, firmware 12.02

One console, CFI-1216A (Fat), 2026-11-30 .. 2026-12-03. Raw firmware `0x12020000`. GTA VI PPSA38500 01.002.001.
Kernel exploit with kstuff, payloads from Payload Manager (elfldr, kstuff, ShadowMountPlus). Display: a 60 Hz 1080p
monitor over HDMI, SDR, so frame generation runs 30 → 60 (one generated frame per real frame).

## Firmware row
`fw_profiles.h` uses the 11.40 row's values: fallback 0, 4 buffers, type 12, no early region. Before the row, the
payload refused the console ("row: NONE", as in #109). The firmware was first run as a byte patch of the v0.2 / v0.4
`baseps5.elf`, then with builds from this tree (macOS, LLVM 18, `TESTER=1 VARIANT=120 SF_POOL_BYTES=0`) from v0.5 to
v0.9. The GPU memory -1 GiB patch was applied by the PS Patch System up to v0.4 and by the payload itself since
v0.5.

## Sessions
Two `ps5-lsfg-run.txt` samples about 30 s apart, in the world (on foot and driving). "On time" is the share of
generated frames presented in their vblank, and "headroom" is the limiter's wait over the elapsed time.

| Build | Generator, render | Real + generated fps | On time | Headroom |
|---|---|---|---|---|
| v0.5 | LSFG Quality, flow 1.0, 1080p | 30.0 + 30.0 | — | ~27 % |
| v0.5 | LSFG Quality, flow 1.0, 1440p | 27.5 | — | ~0 % (too heavy) |
| v0.7 | FSR3, the game's 1440p | 29.96 + 29.8 | 99.8 % | ~45 % (quiet scene) |
| v0.8 | LSFG Quality, flow 1.0, 1080p | 29.9 + 29.9 | 100 % | 65 – 68 % |
| v0.9 | MOTION, GAME TAA 1080p | 29.4 + 29.3 (34 min average, menus and loading included) | — | — |

No marker timeouts, label timeouts or command-build failures in any of them. MOTION at 1440p held only ~27 real fps
on v0.7, so 1080p is the render to use on this console.

## Artifacts found here and fixed
- Dark specks above the car roof with the Character guard (LSFG and MOTION): the Guard now pastes the real frame's
  pixel only where frame A agrees with it along the same vector (`/data/ps5-fg/switches/noguardagree` turns it off).
- The HUD's text wobbling with LSFG: UI keep blends A and B on UI pixels only (`/data/ps5-fg/switches/nouikeep` turns it off).
- L3 + R3 (the slow-motion aim) with MOTION: 12 – 16 % of the motion vectors too long, so the generated frames warp
  along them. Such frames are now tagged as cuts and show the nearer real frame (`/data/ps5-fg/switches/nolongcut` turns
  it off).
