# Real-hardware checks, 0.100.3, the owner's PC (1 Dec 2026)

Run on the owner's PC by a local session, from a local build of this job (VS 2026 Build Tools, MSVC 14.52, Ninja, Release), in C:\PhysicsLabTest\local.
`pc_tests.ps1 -NoKeys -Width 2560 -Height 1369`. Every line of the full run is in pc_0.100.3_results.txt.
The porkchop scene's set-up was then fixed (below). The parts device, smoke and bench were run again on that build. bench_0.100.3.txt is that second benchmark.

## The device

Unchanged from pc_0.100.0.md: AMD Radeon RX 9060 XT, AMD proprietary driver 2.0.416 (26.11.2), main screen 2560 x 1440 at 255 Hz, window 2560 x 1369.

## Result of the full run

74 passed, 13 failed (0.100.2: 74 and 13).
- 3b.smoke.atom.draws passes now. pc_tests runs the Atom Lab at zoom 1.2, as ui_smoke does (668 colours, 70862 of 122752 samples away from the main colour).
- 3b.smoke.blackhole.draws failed (a black frame). It fails on the first start of a new exe only: the lens pipeline (kLensFS) takes 2.5 s to make with a cold driver cache, and the 30 frames are shown before it. Later starts make it in 1 ms, and the check passed 3 of 3 runs. It failed again in the second run, the first start after the exe was replaced.
- Unchanged: 3b.smoke.orbit.draws (5690 of 122752 samples, needs 8 %), 3c.vkcards (792 checks, 6 failed: the same 6 as the 0.100.2 build from a clean folder), 3c.bh.precision.27 (2.795e-05 rad, limit 1e-5), logs.vulkan (light-paths fill about 2 s; the Orbit Lab redrawn at rest), 3g.validation (the AMD duplicate-layer warning).
- 3c.vkcards: the 0.100.2 run had 13 failures. Its extra 7 (scene 13 and others) do not appear in a clean folder with either build.

## Benchmark, Hard scenes (19 since 0.100.3), 2560 x 1369, 255 Hz, 1 % low fps (0.100.2 → 0.100.3)

| Scene | 0.100.2 | 0.100.3 |
|---|---|---|
| atom.emit_all | 71.2 | 363.3 |
| orbit.porkchop | 190.1 | 270.4 |
| blackhole.thick_spin | 48.6 | 53.2 |
| blackhole.everything | 50.2 | 49.2 |
| blackhole.circle_spin | 64.4 | 65.6 |
| blackhole.all_light | 69.7 | 70.7 |
| blackhole.extreme | 24.0 | 28.7 |

orbit.porkchop: in the full run it gave 200.8 fps. The scene kept the Orbit view of the scene before it (orbit.true_light_stars: True sunlight and every star), 3.1 ms a frame of drawing. Since 0.100.3 it sets the Orbit Lab's default view of the Solar System today.

## Per-pass GPU time, 2560 x 1369 (PL_BH_PASSTIME, ms per frame)

blackhole.thick_spin: glareSum0 2.9-3.0 → 1.9-2.0, glareSumCoarse 2.3-2.4 → 1.7-1.8, glareLevel 1.0 → 1.1, lens 13.1-13.4 → 11.7. blackhole.everything lens 13.1-13.4 → 11.4. circle_spin lens 8.3-8.5 → 8.1-8.3. real_move lens 10.1-10.5 → 9.8-10.2.
