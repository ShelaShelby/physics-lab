# Report: native 0.110.1

## What changed
- Ran the full `pc_tests.ps1` real-hardware suite and 255 Hz benchmark at 2560 x 1369 against the `0.110.0` release on the owner's RX 9060 XT; saved `native/docs/hardware/pc_0.110.0.md`, `pc_0.110.0_results.txt`, and `bench_0.110.0.txt`.
- Diagnosed the ~1-minute Black Hole cold-start delay from the owner's `%APPDATA%` log and controlled cold/warm launches: `VkBlackHole::mergeCache` is only called at `init()` before helpers finish (`gpuHelperFinishedCount()` is never called), causing the app to recompile `kKerrFS` (0.8 s), `kLensFS` (3.5 s), and `kKerrSkyFS` (12.5 s) from scratch after the `sky` helper already spent ~18–23 s compiling them, plus serial unrelated helpers ahead of `lens`/`sky` and `lightpaths` blocking the guard turn before early-dropping (> 1000 ms).
- Updated `ROADMAP.md`: removed confirmed Radeon fixes (`3c.bh.tone.close`, Black Hole rest CPU, Glow soft dots, stars on exposure view 0), updated `kKerrSkyFS` and `vk_compare_tests` Radeon numbers, and added the cold-start pipeline-cache merge fix.
- Bumped `VERSION` in `native/CMakeLists.txt` to `0.110.1` (`changelog.cpp` unchanged; no C++ source changes).

## Tests run
- `pc_tests.ps1 -Parts device,smoke,vkcards,bh,planets,bench,items,logs,validation -Width 2560 -Height 1369`: 77 passed, 13 failed (12 m 3 s).
- All Vulkan picture checks passed within 1 % over 8 levels: `bh_sky` 22/22 (`3c.bh.tone.close` 0/4146, max 1), `bh_edgeon` 16/16, `planets` 9/9 (including NASA SDO/HMI download), `vk_compare_tests` `lensExposure` 6/6 (0 over 8, max 1).
- Known/host failures: `3c.bh.precision.27` (2.795e-05 rad), `3b.smoke.orbit.draws` (6510/122752), `3c.vkcards` 13/905 (scene 13, rocks 0.005777, grains Hale-Bopp 0.0358 & Encke 0.6116), `3e.fullscreen` (focus), `logs.vulkan` (`lightpaths` > 1000 ms early-drop, Orbit startup redraws), `3g.validation` (0 errors; 3 host loader layer warnings).
- Benchmark (2560 x 1369, 255 Hz, unfocused window): `blackhole.retro_radii` 108.6 avg / 60.4 1 % low, `response.blackhole_radii` 435 ms, `blackhole.thick_spin` 86.4 / 39.8, `blackhole.real_move` 372.0 / 37.3 (144.8 ms lag), `ui.resize_blackhole` 68.4 / 20.6. `3c.bh.skytime` cut 0: 7.57 ms (no gas), 8.81–10.12 ms (moving gas).
- Controlled cold vs warm Black Hole launches (`coldstart-0.110.0`, `coldstart-spin-0.110.0`): cold 3.6 s (warm driver) / ~41–55 s (cold driver) vs warm 2.5 s to first clean spinning frame.

## Not done
- No C++ source changes or rebuild (measurement and diagnosis job only).
- `3e.fullscreen` and the benchmark ran without foreground window focus (documented in `pc_0.110.0.md`).

## References changed on purpose
- None.
