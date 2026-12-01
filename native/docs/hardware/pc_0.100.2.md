# Real-hardware checks, 0.100.2, the owner's PC (1 Dec 2026)

Run on the owner's PC by a local session (the owner asleep), from a local build of origin/native 0.100.1 plus this job's changes (VS 2026 Build Tools, MSVC 14.52, Ninja, Release), in C:\PhysicsLabTest\local.
The run used the exe built before VERSION was raised, so it reports 0.100.1. It has the same code and shaders as 0.100.2.
`pc_tests.ps1 -NoKeys -Width 2560 -Height 1369`. Every line is in pc_0.100.2_results.txt. The benchmark's file is bench_0.100.2.txt.

## The device

Unchanged from pc_0.100.0.md: AMD Radeon RX 9060 XT, AMD proprietary driver, main screen 2560 x 1440 at 255 Hz, window 2560 x 1369.

## Result

74 passed, 13 failed. The 13 failures are the same 13 as in 0.100.0, with the same causes:
- 3b.smoke.orbit.draws, 3b.smoke.atom.draws, 3c.vkcards (13 of 792 checks), 3c.bh.precision.27.
- logs.vulkan (5 lines: the light-paths fill over 1000 ms, and the Orbit Lab redrawn at rest).
- 3g.validation (4 labs): the AMD driver's duplicate-layer warning.

0.100.0 had 77 passes. The 3 checks fewer are 3c.bh.skyfull, removed with the Film look.

## Per-pass GPU time, 2560 x 1369 (PL_BH_PASSTIME, ms per frame, median of 120)

| Scene | glareLevel before | after | lens before | after | fps before | after |
|---|---|---|---|---|---|---|
| blackhole.thick_spin | 1.6 | 1.0 | 14.4 | 13.1-13.4 | 67.4 | 72.9 |
| blackhole.everything | 1.6 | 1.0 | 14.0 | 13.1-13.4 | 69.1 | 74.0 |
| blackhole.circle_spin | 0.23 | 0.18 | 8.55 | 8.3-8.5 | 112.3 | 114.2 |
| blackhole.real_move | - | - | 10.5 | 10.1-10.5 | 104.9 | 114.0 |

After, in thick_spin: exposure 0.48, sky 5.9-6.1, glareDown 0.18, glareSumCoarse 2.3-2.4, glareSum0 2.9-3.0, glareAdd 0.28. The sky pass and the two glare sums are most of the frame.
