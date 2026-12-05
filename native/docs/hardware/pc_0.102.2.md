# Real-hardware checks, 0.102.2, the owner's PC (6 Dec 2026)

Run on the owner's PC by a local session, from the "latest" release 0.102.2 (PhysicsLab-windows-x64.zip and PhysicsLab-tests-windows-x64.zip in one new folder, C:\PhysicsLabTest\r01022).
`pc_tests.ps1 -Parts device,bh,bench -NoKeys -Width 2560 -Height 1369`. Every line is in pc_0.102.2_results.txt. The benchmark's file is bench_0.102.2.txt.
The baseline of the job native 0.103.0: the PC's last numbers were 0.100.3's (pc_0.100.3.md, bench_0.100.3.txt).

## The device

Unchanged from pc_0.100.3.md: AMD Radeon RX 9060 XT, AMD proprietary driver 2.0.416 (26.11.2), main screen 2560 x 1440 at 255 Hz, window 2560 x 1369.

## Result

57 passed, 1 failed. The failure is the known one: 3c.bh.precision.27 (2.795e-05 rad from 0.1 px of the edge, limit 1e-5; the same number since pc_0.85.1).

## Benchmark, Hard scenes, 2560 x 1369, 255 Hz, 1 % low fps (0.100.3 → 0.102.2)

| Scene | 0.100.3 | 0.102.2 | Lag 0.100.3 → 0.102.2 |
|---|---|---|---|
| blackhole.real_move | 9.5 | 13.3 | 2753 → 4981 ms |
| ui.resize_blackhole | 11.1 | 11.4 | 106 → 103 ms |
| blackhole.extreme | 28.7 | 26.0 | 158 → 168 ms |
| blackhole.everything | 49.2 | 53.5 | 200 → 216 ms |
| ui.settings_over_blackhole | 51.8 | 52.6 | |
| blackhole.thick_spin | 53.2 | 51.9 | 56 → 172 ms |
| blackhole.dolly_spin | 60.5 | 54.6 | |
| blackhole.equations | (new in 0.101.0) | 62.0 | 16 ms |
| blackhole.circle_spin | 65.6 | 63.5 | |
| blackhole.all_light | 70.7 | 71.2 | |
| orbit.true_light_stars | 308.2 | 254.1 | |
| orbit.porkchop | 270.4 | 262.6 | |
| atom.emit_all | 363.3 | 313.5 | |

The other scenes moved by under 10 %. The waits are within a few ms of 0.100.3's.
Memory: the app's peak in the whole run was 922 MB. 0.102.1 peaked at 1,296.9 MB in one run on this PC (REPORT 0.102.2), so 0.102.2's fix holds.

## blackhole.real_move: what holds it (the light paths' first fill)

In this run the scene is the first Black Hole scene and the light paths' start-up check and first fill run inside it (gpu-paths-log.txt, home_bench):
- 3664 ms (from the app's start): the check begins. 3744 ms: passed (81 ms).
- 3750 to 5745 ms: the first fill, 147,456 rays in 22 pieces, 1,995 ms. The pieces of 8,192 rays took 58 to 133 ms each.
- 5745 ms: "the whole fill took 1995 ms (more than 1000 ms)": the light paths go off, and stay off for this version.
- The spinning sky per pixel (PLBHSKY state=1) is switched on only after that: its start-up waits for the guards' turn, which the light paths hold from their check to their first fill.
Turning and tilting at spin 0.9: 0 new pictures (the view waits for the card's table and asks the worker for none). Distance: 0 new pictures and 21 frames in 0.6 s while the sky's own start-up runs.
The three worst frames (124.7, 122.4, 120.2 ms) are almost all acquire. They match the fill's longest pieces (127.8, 129.8, 132.7 ms): the fill and the frames share the GPU's queue.
