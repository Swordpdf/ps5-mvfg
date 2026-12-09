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

## 6. The sky still changes brightness at speed, even without frame generation

- **Seen:** with generation off and REAL at a stable 40, the sky's brightness still rose and fell while driving fast. The player described it as clouds going too grey, then too white.
- **Ruled out, one launch at a time:**
  - the sky and side darkening fix (`patch-skyfix-off`);
  - the clean picture patch (`patch-clean-off`);
  - the game's local exposure: timecycle `0x329` `postfx_local_exposure_enabled` written to 0 every frame in both live arrays (indexes from ZiZc3/VI-Patch#42);
  - the PS5 preset and motion blur.
- **At 30 fps on 60 Hz** it was still there, only milder.
- **Measured:**
  - Setup: a 30 s PS5 capture (HDR, about 60 fps) driving fast on a highway. I took the 90th percentile of the top 40 % of each frame, since clouds and sky are the brightest things up there.
  - It drifts by 50-80 PQ code values over 1-3 s, and follows the scene: it goes up when trees or buildings fill the view.
  - That looks like the game's normal eye adaptation, not a patch.
  - The one sudden jump in the capture (576 -> 693) was a camera cut to a crash cinematic, not exposure.
- **Not done:** a comparison with the game with no mod at all. The adaptation's speed and range are probably in the visual settings table VI-Patch#42 mentions (common.rpf) or in `postfx_exposure_min` / `_max` (`0x31c` / `0x31d`). I didn't try them.
- **Update (section 9):** with PSSR off and the game's own TAA, the player saw no sky pulsing at speed, by day. So PSSR is the likely cause, not eye adaptation.

## 7. A stable 40 without frame generation (re: #205)

What the player ended up keeping, on V0.9 with two additions:

- Switches V0.9 already reads:
  - `gens0` (no generated frames), `patch-120hz`, `patch-fps-40`, `antilag`;
  - `patch-pssr-35-off`, `profile-perf` (1984x1116), with the PS5 preset kept (the V0.9 default on a Pro with PSSR);
  - `patch-pssr-lodbias` switched on by hand. With 35 % off it is not on by default, and it removes most foliage shimmer at this size (as #228 found at 50 %);
  - `patch-noblur`, `patch-skipintro`, `patch-clean`, `patch-skyfix` (VI-Patch's No Dark Edges).
- **Pro lighting from #228**, as a built-in patch: GI High, shadow alpha High, a 4096 sun shadow map and soft filter 12, written at the settings hook (XML 0x04373dba, code at 0x093694c0, esp1esp1's bytes). All sites matched and applied, with no crash across many launches.

With these, on this Pro:
- REAL holds 40 at 120 Hz, three refreshes per frame, so the pacing is even. The player called it rock solid over several hours.
- Over a long city and highway session, Anti-Lag's counters showed the GPU was the limit in 147 of 25,317 frames (0.6 %). Every other frame waited on the 40 lock, and the average pre-input sleep was about 9.5 ms.
- The shadows are clean, and the skin and cloth marks are small.
- The game's own flip is used straight from its buffer (Mode OFF's direct flip), so no copy is added.
- **Full Pro preset** (`patch-ps5-preset-off`) at 1984x1116 ran at 36-40. Holding 40 with it would mean a lower render size. With #228's lighting, the PS5 preset at 1984x1116 was the better trade on this console.

The player found it more playable than 40 -> 120 at any size we tried.

**What would make it lighter:** with generation off, the module still takes the `gpumem` patch (1 GiB less for the game), the flip-hook pool, four extra display buffers and the MOTION pipelines. Mode OFF could skip all of that. Then only the 120 Hz output, the 40 lock and Anti-Lag would still need the module.

## 8. Console crashes

- **Payload manager autoload:** autoloading the module chain from the payload manager crashed the console. The player now loads everything by hand.
- **Replacing a waiting launcher crashed the console once:**
  - The state was: the game was closed, an older auto-launcher was resident, and its payload was armed (`m2inj: ... armed: waiting for the game launch`).
  - I sent a newer auto-launcher to elfldr (9021). The console crashed within seconds.
  - The new launcher's `ps5-fg-auto.txt` was truncated to 0 bytes, so it crashed before its first log line. The new payload never ran (no new `ps5-fg-loader.txt`).
  - After a reboot, sending the same launcher to a clean console worked.
  - I only saw this once. Until it is understood, I reboot before switching between two launcher builds.
- **The game closed right after the module started, once (V0.9, Mode OFF, Anti-Lag on).**
  - The crash dump showed SIGSEGV (access error) at `0xa7eb368`, which is `ES_GOT_WRITE`.
  - The menu's pad hook and the early snapshot's PSSR hooks make the same GOT page writable and read-only from two threads.
  - Fixed with one lock around those writes: #236. No crash since, across all the later launches.
- **For tests:** Remote Play forces 60 Hz SDR output, so frame-rate and pacing results taken through Remote Play don't apply to a 120 Hz TV.

## 9. Later tests without frame generation: sky, a shadow square, LOD and slow motion (2026-12-08)

These came from a small separate payload (no module, no generation): 120 Hz, the 40 lock, Anti-Lag, and the same game patches as section 7. It also had a live command channel, so timecycle values and the render scale could be changed while playing, and memory could be sampled. The game was 01.002.001 on the same Pro. Everything below was seen by the player on a 120 Hz TV and checked in the payload's logs.

**The sky pulsing at speed went away with the game's TAA.**
- Setup: `pssr-off` plus `ps5-preset-taa` (the same bytes as the built-in patches), render 1984x1116, then 2176x1224.
- Result: driving fast by day, the player saw no brightness pulsing in the sky. With PSSR (any size) it was there.
- Cost: none seen. 40 held, with 0 to 2 late frames per 30 s, only in city CPU hitches.
- At 2304x1296 with TAA, the GPU margin fell to about 8 ms and a frame came late, so 2176x1224 is the size that held.

**With TAA, starting the game at a scale other than 31/60 crashed the first load (2 of 2).**
- TAA2U::Update (`0x62eadc0`) read 2176x1224 (scale 34/60) from the first frame, and the game closed about 12 s after launch. It did this twice, with and without other changes.
- Starting at 1984x1116 (31/60) and raising the scale once in game (live, through the same site) worked every time.
- I don't know whether this applies to the module's render profiles with TAA on a Pro. It may only affect this combination. I'm noting it in case someone sees a crash on load with TAA and a larger profile.

**The "square" of different shadow around the player comes from the game's own shadow cuts.**
- Seen: a patch of about 1 m² around the player, lit or shadowed differently from the ground 2-3 m away.
- Measured from the live timecycle array: while playing, the game keeps changing `dir_shadow_use_low_resolution` (`0xc6`, 0.0 to 1.0), `dir_shadow_quality_override` (`0xc4`) and `light_shadow_num_local_cascades` (`0xff`, 2 to 0, for example when driving fast).
- Fix: write `0xc4` = 0, `0xc6` = 0, `0xff` = 2 and `0x10f..0x111` = 1.0 every frame, which is what the action-mode quality lock (OverkillLabs3) does in code. The player saw the square go away. Cost: about the same as above.
- The game's names for these indexes were checked by hashing them (joaat) against its own timecycle name table at `0x9e48870`.

**Draw distance at 1.0 makes the world slow down at speed.**
- Writing the `lod_mult` values (`0x533`, `0x53b`, `0x545`, `0x54b`) to 1.0 every frame (what LOD Lock does) cut the pop-in. But while driving fast, the player felt short moments where "the car brakes and everything around slows down".
- Measured by sampling the game's timer block 50 times a second (`0xe76ac80`: +0 game time in ms, +4 frame count, +0xc time step in s, +0x10 frame time in ms, +0x14 fps):
  - with LOD at 1.0: one event in 120 s where the time step fell to 1.1-1.3 ms for about 2 s while frames kept coming at 40/s, so game time ran at about 5 %;
  - with the game's own LOD, same roads: none in 180 s, game time at 100.0 %. The player said the slow-downs were gone.
- My reading: the game slows its clock when streaming cannot keep up, and a longer draw distance at speed makes that happen. A late frame alone does not slow the world: the time step follows real time (18-36 ms when a frame is late).

**Anti-Lag:** on this Pro, with 40 held, a 16 ms pre-input sleep was reached and held for 90 s with no late frame. In the city, an occasional CPU hitch makes the controller back off, so the average there was lower.

**One kernel detail:** on 13.60, `kern.proc.pid` returns a 1096-byte `kinfo_proc`, while the SDK's struct is 1088 bytes. A buffer of exactly `sizeof(struct kinfo_proc)` fails (ENOMEM). mvfg's own readers use an 8 KB buffer, so they are not affected.

## Thanks

Thanks to Swordpdf and everyone working on mvfg, to HSgod for ViceTuner, and to OverkillLabs3 for VI-Patch. Most of what is above only took a few switches, because the switches and logs were already there.

Written with Claude Code (AI-assisted). The tests were run on my console, and I checked the results.
