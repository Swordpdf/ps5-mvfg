# Field notes: PS5 Pro, 13.60, 120 Hz (2026-12)

These are notes from about a week of testing on one PS5 Pro. They cover what I tried on top of V0.9, what I measured, what broke and how I fixed it. They are not a guide. I'm sharing them in case the numbers and dead ends save someone else some time.

The changes themselves are in their own PRs (#212, #213) and in ViceTuner (HSgod/ps5-fpsunlocker-gta6#74). This file only records the results.

## Setup

- PS5 Pro on firmware 13.60. GTA VI PPSA38500 version 01.002.001, as an installed fPKG, with the game's own eboot (no backport).
- 120 Hz TV, SDR. Some checks were done in HDR, and those are marked.
- Loaded by hand from a payload manager in this order: Kstuff NG 1.04, nanoDNS, elfldr 0.28, ShadowMount+ 1.7, then ps5upload or ftpsrv for files.
- mvfg: V0.9 tester build, MOTION generator, Guard on, exact UI masks on, Mode 40 -> 120.
- Built-in game patches on top of V0.9's defaults:
  - the clean picture patch (vignette, film grain and chromatic aberration at 0);
  - VI-Patch's No Dark Edges (OverkillLabs3), the same five sites ViceTuner calls the sky and side darkening fix.

How I measured:
- frame rate from the stats overlay (REAL), read by the player while driving fast in the city and sprinting on foot;
- pictures from `/data/ps5-fg-capture` (real, generated 1/3, generated 2/3, real), turned into PNGs with `detile_frames.py`;
- the worker and loader logs.

## 1. The sky and side darkening fix made the whole picture dark

- **Seen:** with the fix applied at launch, the game was very dark in SDR and in HDR, while the menus looked normal.
- **Cause:** the five patched loads read `{1,1,1,1,0,0,0,0}` from a spot in the game's `.bss`. The game writes to that memory too, so the multipliers became whatever the game had left there.
- **Fix:** point the same five loads at `1.0f` and `0.0f` constants the game already has in its read-only data (the targets of VI-Patch's No Dark Edges). Nothing is written to `.bss` any more.
- **Result:** in the same scene, average brightness went from 44.2 to 49.6, and the screen sides from 35 to 45. The picture is no longer dark.
- Sent to ViceTuner as HSgod/ps5-fpsunlocker-gta6#74.

## 2. Black dots in fast camera turns (MOTION)

- **Seen:** dark single-pixel dots on the generated frames during fast turns.
- **Fix:** #212, which also has the bench numbers.
- **Follow-up:** idarius's `nearfast` variant (near the bottom of the screen, under 40 m, more than 48 px a frame, away from the HUD) keeps the car shadow working, and #212 now includes it.

## 3. Dark "squares" where skin meets cloth: from PSSR 35 %, not from frame generation

- **Seen:** small black stepped marks along the edge of Jason's tank top on his chest and neck. The player found them "really ugly", and they are easy to see close up.
- **Not the cause:**
  - The Guard: turning it off live (`/data/ps5-fg-noguard`) changed nothing.
  - Frame generation: the marks were the same in the two real frames of a capture as in the generated ones.
- **Cause:** PSSR at 35 % (1344x756). With `/data/ps5-fg-patch-pssr-35-off` and the game's own PSSR size (2560x1440 with the PS5 preset), they were gone.
- **Middle ground:** at the Perf profile (1984x1116) they came back, but much smaller and harder to see.

So the marks scale with the render size. The game draws something along that edge (a contact shadow or a dithered alpha edge, I'm not sure which), and PSSR cannot rebuild it from 1344x756.

## 4. The frame-rate cost of a larger render size, with and without frame generation

All with 120 Hz, the 40 LOCK, the PS5 preset and Motion blur off. REAL is the game's real frame rate, read from the overlay during fast driving in the city.

| Render size                  | Frame generation (MOTION, 2 generated) | REAL                     |
|------------------------------|----------------------------------------|--------------------------|
| 1344x756 (PSSR 35 %, V0.9)   | on                                     | 40, stable               |
| 2560x1440 (game's own PSSR)  | on                                     | 28 to 30                 |
| 1984x1116 (Perf profile)     | on                                     | about 36                 |
| 1728x972 (`profile-s27`)     | on, plus Anti-Lag                      | 33 in places             |
| 1984x1116 (Perf profile)     | off (`gens0`, live)                    | 40, stable               |

- At 1984x1116, turning generation off live (`/data/ps5-fg-gens0`) brought REAL back to a stable 40. So on this Pro, MOTION's own GPU time is what separates 36 from 40 at that size.
- The 1728x972 run had Anti-Lag on as well, and it was a different drive. I can't say whether Anti-Lag or the route made it lower than the 1984x1116 run. That needs a cleaner A/B.

## 5. Shadows doubling at speed: from the generated frames, worse when REAL is under 40

- **Seen:** at 1984x1116 with generation on, shadows broke up and doubled at speed, both in a car and when sprinting on foot.
- **With generation off** (same size, same drive): the shadows were clean.
- **My reading:** a shadow on the ground carries the ground's motion vector, while it really moves with whatever casts it. With REAL under 40, the spacing between real frames is uneven, so the error is larger and lasts longer on screen.

## 6. The sky still flickers a little at speed, even without frame generation

- **Seen:** with generation off and REAL at a stable 40, the sky still flickered slightly at high speed.
- **So:** at least part of it comes from the game (or from one of the picture patches), not from frame generation. This may be related to #203.
- **Not isolated yet:** I have not tested the sky fix and the clean picture patch one at a time. I'll add the result here.

## 7. A stable 40 without frame generation (re: #205)

What the player ended up preferring, using only switches V0.9 already reads:

- `gens0` (no generated frames), `patch-120hz`, `patch-fps-40`
- `patch-pssr-35-off`, `profile-perf` (1984x1116)

With these, on this Pro:
- REAL holds 40 at 120 Hz, three refreshes per frame, so the pacing is even;
- the shadows are clean;
- the skin and cloth marks are small;
- the game's own flip is used straight from its buffer (Mode OFF's direct flip), so no copy is added.

The player found it more playable than 40 -> 120 at any size we tried.

## 8. Console crashes

- **Payload manager autoload:** autoloading the module chain from the payload manager crashed the console. The player now loads everything by hand.
- **Replacing a waiting launcher crashed the console once:**
  - The state was: the game was closed, an older auto-launcher was resident, and its payload was armed (`m2inj: ... armed: waiting for the game launch`).
  - I sent a newer auto-launcher to elfldr (9021). The console crashed within seconds.
  - The new launcher's `ps5-fg-auto.txt` was truncated to 0 bytes, so it crashed before its first log line. The new payload never ran (no new `ps5-fg-loader.txt`).
  - After a reboot, sending the same launcher to a clean console worked.
  - I only saw this once. Until it is understood, I reboot before switching between two launcher builds.
- **For tests:** Remote Play forces 60 Hz SDR output, so frame-rate and pacing results taken through Remote Play don't apply to a 120 Hz TV.

## Thanks

Thanks to Swordpdf and everyone working on mvfg, to HSgod for ViceTuner, and to OverkillLabs3 for VI-Patch. Most of what is above only took a few switches, because the switches and logs were already there.

Written with Claude Code (AI-assisted). The tests were run on my console, and I checked the results.
