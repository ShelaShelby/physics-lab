# Real-hardware checks, 0.100.0, the owner's PC (30 Nov 2026)

Run on the owner's PC by a local session (the owner away), from a local build of origin/native 0.99.9 plus this job's changes (VS 2026 Build Tools, MSVC 14.52, Ninja, Release).
Baseline: the GitHub release 0.99.9 (commit 256994c, PhysicsLab-windows-x64.zip and PhysicsLab-tests-windows-x64.zip) in C:\PhysicsLabTest\rel0999.
New: C:\PhysicsLabTest\v0100. Every line of the new run is in pc_0.100.0_results.txt. The benchmark's file is bench_0.100.0.txt.
The full new run (pc_tests.ps1 -NoKeys) used the exe built before VERSION was raised (it reports 0.99.9; the same code and shaders). Its bench part was run again on the final 0.100.0 exe.

## The device

Unchanged from pc_0.85.2.md: AMD Ryzen 5 7500X3D, 32 GB; AMD Radeon RX 9060 XT, AMD proprietary driver 2.0.416, 26.11.2 (LLPC), Windows driver 32.0.32029.2010; Vulkan 1.4.359; main screen 2560 x 1440 at 255 Hz, window 2560 x 1369.
Validation layers: now found (Vulkan SDK 1.4.363.0), see 3g.

## 1. The spinning hole's sky pass (kKerrSkyFS) at 2560 x 1369

PL_BH_COMPARE=skytime, GPU timestamps, median of 25 pictures, ms. The views are blackhole_view.cpp skyTimeHook's.

| View | 0.99.9 | 0.100.0 | Change |
|---|---|---|---|
| spin (0.9, 30 GM/c², no gas) | 8.190 | 5.463 | -33 % |
| spingas (the same, moving gas) | 10.869 | 7.249 | -33 % |
| thick (top spin, closest, widest) | 9.955 | 6.585 | -34 % |
| thick30close | 9.632 | 6.326 | -34 % |
| thick30edge | 10.370 | 6.912 | -33 % |

255 Hz needs 3.92 ms for the whole frame. The pass alone is still above that.

The split of 0.99.9 (PL_BH_SKYSTOP, 15 pictures, ms, spin / spingas / thick / thick30close / thick30edge):
- 1 set-up: 0.30 / 0.31 / 0.31 / 0.31 / 0.30. 2 radial roots: 0.46 / 0.44 / 0.46 / 0.44 / 0.64. 5 fixed pass cost: 0.17 / 0.17 / 0.17 / 0.17 / 0.25.
- 3 the 20 sets (integrals, crossings, surface, moving-gas times): 7.80 / 10.18 / 9.34 / 8.97 / 9.68. 4 the whole ray: 7.31 / 9.68 / 8.89 / 8.50 / 9.18.
- So the set loop is the whole cost. Disc in its plane (PL_BH_SKYTIME_PLANE): spin 5.83 (the surface search: 2.4 ms of 8.2).

## 2. The cause and the change

The driver's statistics (VK_KHR_pipeline_executable_properties, a small tool on the PC: the sky shader in a graphics pipeline with the app's four targets):
- 0.99.9: 256 VGPRs (the most) and 80 bytes of scratch per lane (spills). The one loop over 20 sets kept every set's values live at once.
- 0.100.0: the same body as five loops (sets 0-4, 5-8, 9-10, 11-12, 13-19; cmake/extract_glsl.cmake): 183 VGPRs, 32 bytes of scratch.
- The same sets in the same order. Every Black Hole check of section 3 gives the same counts as 0.99.9, pixel for pixel.

Tried and not kept (each measured at 2560 x 1369, 15 pictures, ms spin / spingas / thick / thick30close / thick30edge):
- Separate live SPIR-V (uMode fixed at 0): 7.91 / 10.57 / 9.71 / 9.32 / 10.08 (-3 %); also with the gas fixed off: spin 7.80 (-5 %). Two more pipelines to make at start. Not kept.
- One call site each for sfRoot and sfPiece: 8.17 / 10.89 / 9.99 / 9.63 / 10.38 (no change).
- The AGM's two arrays as one array of ratios: 246 VGPRs, 8.19 / 10.87 / 9.97 / 9.62 / 10.41 (no change).
- The complete integrals' duplication kept between calls (a branch around carlsonFJ): 12.34 / 16.32 / 14.52 / 14.35 / 15.55 (+50 %). Reverted.
- Other splits: sets 9-12 in one loop (0-9, 9-13, 13-20): 196 VGPRs, 7.25 / 9.54 / 8.73 / 8.34 / 9.08. Four parts (0-9, 9-11, 11-13, 13-20): 192, 5.59 / 7.50 / 6.91 / 6.58 / 7.10. Twenty loops: 147, 5.54 / 7.35 / 6.73 / 6.43 / 7.01 (no better than five; 14.7 s to make).
- The cost: the pipeline takes 8.6 s to make on the first start after an update (0.99.9: 2.9 s). The pipeline cache keeps it for later starts (1.4 ms). No time limit applies to that step.

## 3. The checks

| Check | 0.99.9 release | 0.100.0 |
|---|---|---|
| 3b smoke: each lab starts and ends with exit 0 | 4 of 4 | 4 of 4 |
| 3b smoke draws: Orbit, Atom "the frame is not empty" | FAIL (2168 and 462 of 35840 samples away from the main colour) | the same |
| 3c vk_compare_tests | 792 checks, 14 failed | 792 checks, 13 failed (the same list less one: scene 13 beat quarter) |
| 3c.bh.sky start-up check, its camera curve (0 of 3840 over) | PASS | PASS |
| 3c.bh.tone, 22 cases | 19 PASS, 3 FAIL by pc_tests.ps1's old rule (below) | 22 PASS, every count the same as 0.99.9 |
| 3c.bh.skyfull: Film at 2560 x 1369, four tilts | PASS (none over) | PASS (none over) |
| 3c.bh.precision 1000, 2.5 | PASS | PASS (the same values) |
| 3c.bh.precision.27: from 0.1 px of the edge 2.795e-05 rad (limit 1e-5) | FAIL | FAIL (the same; ROADMAP since 0.85.1) |
| 3e.edgeon, 16 views | not run | PASS (the card = the double lookup, at most 8 of 1024000) |
| 3c.planets: True sunlight Earth, Jupiter, Neptune, eclipse, the Sun, NASA's photo | not run | PASS |

pc_tests.ps1's tone rule: it judged every case by the share over 8 levels. check_blackhole.py part_sky (the reference) gives spin99rim a floor of 20000 pixels and judges thick30streaks and spin99gasclose (moving gas: no CPU reference for their light) by no stray and no untimed pixel. 0.100.0's pc_tests.ps1 uses the same rules, and adds the thick30 / spin99 "no hole, stray, bleed or spot" check. Under it 0.99.9's three FAILs are PASS: spin99rim 0 of 39322 over; thick30streaks 0 stray, 0 untimed; spin99gasclose 0 stray, 0 untimed.

vk_compare_tests failures, both builds (not Black Hole; ROADMAP has the first two since 0.85.2): Glow soft dots additive (1 level limit); rocks' regression guard scenes 1 and 6; scene 13 2p z + 2p x (the GPU kernel ran, 5 beat clocks; dots and pictures differ); comet grains Hale-Bopp (worst 0.0366 points) and Encke (0.611) against the 0.01 limit; stars on the exposure view 0.

Moving gas, the glare veil (check_blackhole.py gasrow's run, by hand with its own settings file, 320 x 200): a new veil every frame, 59 of 59 frames after the third veil (the new PL_BH_GLARE_RUN end), 0 without one. With the old fixed 400 frames: 359 of 359.

Logs (both builds): the light paths' fill took 2.0-2.1 s on the card (limit 1 s), so the light paths use the CPU table (kept as "slow"). The Orbit Lab redrawn 30 frames in a row at rest in the bench's log (but 3e.rest.orbit: quiet). Validation (3g): each lab printed 3 messages; the first is the loader removing a duplicate AMD layer (VK_LAYER_AMD_switchable_graphics), not the app.

## 4. The benchmark, Hard scenes, 2560 x 1369, 255 Hz (0.99.9 release → 0.100.0)

Both runs on the same day, -NoKeys, no other program working (the 0.99.9 run had a build running for its first minute). bench_0.85.2.txt's scene list is older and shorter.
fps, 1 % low. "Limited by" is the graphics card for every Black Hole scene below except real_move.

| Scene | avg fps | 1 % low |
|---|---|---|
| blackhole.thick_spin | 55.2 → 68.5 | 35.3 → 46.8 |
| blackhole.everything | 56.5 → 70.5 | 36.0 → 47.7 |
| blackhole.extreme | 63.4 → 81.0 | 21.8 → 28.1 |
| blackhole.dolly_spin | 80.4 → 108.9 | 41.8 → 56.1 |
| blackhole.circle_spin | 81.9 → 112.8 | 44.3 → 63.5 |
| blackhole.all_light | 97.5 → 141.5 | 48.4 → 69.2 |
| blackhole.film_tilt | 151.4 → 218.2 | 71.5 → 103.7 |
| ui.settings_over_blackhole | 68.1 → 91.9 | 37.2 → 52.1 |
| blackhole.real_move | 474.5 → 112.1 (pictures/s 43.1 → 132.6) | 13.3 → 9.0 |
| ui.resize_blackhole | 39.8 → 41.9 | 15.2 → 15.0 |
| orbit.saturn_real_fast | 709.3 → 710.7 | 334.8 → 352.4 (reaches 255 Hz in both) |

The other 18 scenes are within run-to-run spread. 17 of 30 Hard scenes reach 255 Hz in both runs; every Black Hole scene is still below it.
blackhole.real_move now makes 3x as many pictures a second; with its pictures made on the frame it is limited by the card (avg fps lower, lag 5366 → 2822 ms).
The waits: in the 0.99.9 run every Black Hole wait from molecule_blackhole on stopped at its 15 s limit; in the 0.100.0 run they finished (blackhole_spin 545 ms, tilt 435 ms, dolly 592 ms). Not looked into further.

## Not done here
- The frame's other GPU work in the Black Hole scenes (thick_spin: 14.6 ms a frame, the sky pass about 6.6 of it): not split.
- Full screen (F11, -NoKeys) and the screen-control checks: not run (the owner away).
