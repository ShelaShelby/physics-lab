# Real-hardware checks, 0.110.3, the owner's PC (12 Dec 2026)

A local Release build of 0.110.3 (outside the git tree) against 0.110.2 built the same way, in turn, on one day. The release's own `pc_tests.ps1` parts `device,smoke,bh`, `bench` and `vkcards`.
Raw outputs: `pc_0.110.3_results.txt`, `bench_0.110.3.txt`. The sky pass's shader in the `bh` part is the final one; after that part only the test switch `PL_VK_CARD` and comments changed.
Device: as in `pc_0.110.0.md` (Radeon RX 9060 XT, driver 2.0.416, window 2560 x 1369, 255 Hz). A local AI server was loaded but idle; the sky pass's times were the same with and without it.

## The spinning sky pass (kKerrSkyFS), 2560 x 1369, median ms of 25 frames

| View | 0.110.2 | 0.110.3 | Change |
|---|---|---|---|
| `spin` (no moving gas) | 7.52 | 4.88 | -35 % |
| `spingas` | 10.05 | 6.78 | -33 % |
| `thick` | 8.84 | 6.18 | -30 % |
| `thick30close` | 8.77 | 5.90 | -33 % |
| `thick30edge` | 9.60 | 6.44 | -33 % |

The time test draws the four real targets since 0.110.3 (about +0.1 ms against the old one-target test), so the gain is slightly larger than shown.

| Cut (9 frames) | `spin` | `spingas` | `thick` | `thick30close` | `thick30edge` |
|---|---|---|---|---|---|
| 0 (whole pass) | 5.047 | 7.052 | 6.363 | 6.175 | 6.696 |
| 1 (after set-up) | 0.430 | 0.431 | 0.433 | 0.432 | 0.432 |
| 2 (after radial case) | 0.757 | 0.507 | 0.748 | 0.512 | 0.499 |
| 3 (after integrals & crossings) | 4.419 | 6.209 | 5.617 | 5.409 | 5.934 |
| 4 (after whole ray) | 4.283 | 6.000 | 5.363 | 5.162 | 5.730 |
| 5 (immediate return) | 0.407 | 0.410 | 0.268 | 0.408 | 0.409 |

### Where the 2 ms came from

Not 0.110.0: each version's shader built and timed by itself shows the step at 0.106.3, where the pass went from 186 to 208 vector registers (5.59 to 7.48 ms). Above 192 this card runs three waves at a time instead of four.

| Change (one after the other) | Gain |
|---|---|
| Each of the five loop copies holds only its own sets' code (`SKY_SETS`) | SPIR-V -36 %, 0-1 % time |
| The slots of the Carlson integrals: 4, 2 or 1 by the copy | about 5 % |
| The amplitude's AGM stops at 1e-5 instead of 3e-8 (below a float's rounding: 24 % of the amplitudes ran on to 15 steps); what the stop leaves is 1.3e-10 rad, the float error is the same 9.5e-6 | about 12 % |
| Values of the two radial cases that never live together share registers: 199 to 191 | about 23 % |

SPIR-V 451,396 to 287,360 bytes, registers 216 to 191.
Tried and not kept: 32-pixel waves (no gain), a polynomial arcsine (-1.5 %), D and Pi folded into the first two sets (-3 to -5 % with gas, +3.6 % without). Three misses: the job's stop rule.

## Accuracy

`bh`: every tone view (25), edge-on view (16) and precision number is the same as in `pc_0.110.0_results.txt`. Of the four sky comparisons against the processor only `plane` moved: its largest place error 2.90e-5 to 2.94e-5, its largest time error 6.00e-4 to 7.06e-4, 0 pixels wrong, as before. No sky-pass view has a pixel over 8 levels (largest difference 1 or 2); the table-pass views `edgetable`, `thick99table`, `retrotable` keep their 3, 6 and 3 pixels.
`3c.bh.precision.27` still fails with the same 2.795e-05 rad (limit 1e-5; ROADMAP).

## Cold start into a spinning hole (spin 0.9, disc on, 2560 x 1369, fresh settings folder)

Seconds from the start of the program to the first frame the sky pass drew. Cold: a copy of the program under a name the AMD driver had never seen (its cache is kept per program name: every shader compiled again).

| | 0.110.2 | 0.110.3 |
|---|---|---|
| Cold driver cache | 24.1 | **11.2** |
| ... `kKerrSkyFS` in the helper | 10.2 | 4.3 |
| ... `kLensFS` in the helper | 3.2 | 2.1 |
| Second start | 2.7 | 2.6 |

(0.110.0: about 41 s. The owner saw 10-15 s with 0.110.2.) The lens and the sky make one pipeline each now; the second one, for the exposure's one target, was the same shader compiled again.
On Windows the five test variants of `kKerrTableCS` ran again at every start (a line-ending fault in the file that remembers them): about 2 s of background work, fixed.

## Benchmark, Hard scenes, 2560 x 1369 (average / 1 % low fps)

| Scene | 0.110.2 | 0.110.3 | GPU ms a frame |
|---|---|---|---|
| `blackhole.thick_spin` | 87.9 / 36.3 | **121.5 / 56.7** | 11.11 to 7.95 |
| `blackhole.everything` | 70.7 / 43.6 | **88.8 / 57.8** | 14.06 to 11.18 |
| `blackhole.dolly_spin` | 88.1 / 43.9 | 119.6 / 60.9 | 11.26 to 8.27 |
| `blackhole.equations` | 92.2 / 47.2 | 131.7 / 69.0 | 10.58 to 7.29 |
| `blackhole.retro_radii` | 110.6 / 62.2 | 146.1 / 90.3 | 8.95 to 6.76 |
| `ui.settings_over_blackhole` | 75.8 / 41.5 | 101.7 / 57.5 | 13.10 to 9.73 |
| `ui.resize_blackhole` | 64.8 / 15.8 | 71.1 / 17.7 | 8.16 to 6.34 |

Not compared: `extreme`, `all_light`, `circle_spin` and `real_move`. They run first, and 0.110.2 was still compiling its sky pass then (10 to 57 new pictures a second), so its frame rates there are not the sky pass's. The other labs' scenes are the same within their noise; `atom.nucleus_zoom` ran during the same start-up work (285.6 against 327.4).

## A slow card: the Radeon chip in the processor

Ryzen 5 7500X3D's "AMD Radeon(TM) Graphics" (two cores), driver 2.0.353, chosen with the new test switch `PL_VK_CARD=integrated`. It stands in for the low-end cards of DECISIONS (12 Dec 2026). **No GeForce GT 1030 and no Intel UHD Graphics 600 was tested.**

| 2560 x 1369, median ms | 0.110.2 | 0.110.3 |
|---|---|---|
| `spin` | 416 | 220 |
| `spingas` | 591 | 319 |
| `thick` | 517 | 280 |
| `thick30close` | 513 | 277 |
| `thick30edge` | 557 | 300 |
| `kKerrSkyFS` compiled, cold | 12.8 s | 3.2 s |

(One earlier run gave 151 ms for `spin`, the others the same.) Cold start to the sky pass's first frame: 12.3 s. All five labs opened at 1366 x 768 with validation on: exit 0, 0 validation errors, no program off but the light paths (too slow on every card so far; the processor makes them).

## vk_compare_tests

905 checks; 5, 4, 5 and 5 failed in four runs (0.110.0: 13).
- The same as before (ROADMAP): the rocks' guard in scenes 1 and 6, the grains of Hale-Bopp and Encke.
- Scene 13 `2p z + 2p x` passes now (9 checks in 0.110.0). Nothing of it was changed here.
- New: "card fill on its own queue" in three of four runs: one frame's batch took 10.2 to 14.5 ms (limit 7.8) among about 2,000 with a mean of 0.06 to 0.09 ms. The light paths' program is the same text as in 0.110.2 and the queue's code was not changed; the cause was not found (ROADMAP).
- `3b.smoke.orbit.draws`: 2,784 of 35,840 samples at 1280 x 800 (7.8 %, needs 8 %; 5.3 % at 2560 x 1369 in 0.110.0). In the ROADMAP.
