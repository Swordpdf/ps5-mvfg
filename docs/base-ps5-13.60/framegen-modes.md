# Base PS5 13.60 frame-generation modes

This records one owner's play sessions using the `PPSA38500` patch profiles on a base PS5 running firmware 13.60. These are user observations, not controlled benchmarks; frame rate varied with scene and build.

| Profile | Internal resolution | Game cap | Generated frames | Nominal output | User-reported result |
|---|---:|---:|---:|---:|---|
| 40→120, stock internal | Stock | 40 FPS | 2 per real frame (3×) | 120 FPS | 85–95 FPS average |
| 40→120, 50% internal | 50% | 40 FPS | 2 per real frame (3×) | 120 FPS | Stable ~120 FPS; the most fluid option, with a bit of perceived lag and more artifacts than stock internal. |
| 30→60, native internal | Stock | Stock 30 FPS | 1 per real frame (2×) | 60 FPS | 55–65 FPS average, with little perceived lag. |
| 40→90, 50% internal | 50% | 40 FPS | 1 per real frame, plus a second every fourth real frame | 90 FPS | User reports stable 90 FPS; it feels like the best-balanced option, very fluid with almost no perceived lag. |

The 40→90 mode is proposed in [PR #65](https://github.com/Swordpdf/ps5-mvfg/pull/65); its selection mechanism is left to that PR.

The owner describes 40→90 as the best-balanced option. The perceived lag is subjective; no instrumented input-to-screen latency measurement was made.
