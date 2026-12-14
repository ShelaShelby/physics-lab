# Report: native 0.124.0

## What changed
- Benchmark v2 (bench.cpp, bench_scenes.cpp, benchmark.cpp): all 79 old scenes removed. 25 scenes, 17 waits and 6 idle checks. Profiles Quick, Standard and Full, a lab filter, repeats, a live HUD and a tabbed Done window with a Compare tab.
- Statistics: p50, p95, p99, p99.9, MAD jitter, drift, missed refreshes at the screen's real rate, severe hitches, OS spikes, a 5-way bottleneck. One FrameRecord per frame after the present. No frame is dropped.
- Vulkan timing: a 16-slot ring of 8 timestamps. The start stamp is TOP_OF_PIPE. Results are copied without WAIT_BIT once the slot's fence has signalled. The delta is masked to the valid bits. Passes compute, picture, copy_ui, total, bh_sky, bh_glare. The GPU timer self-check takes 32-39 ms on the build machine (was 154 ms). VRAM comes from VK_EXT_memory_budget, else "not available" (-1).
- Output: the .txt first, then the .json (schema v2, bench_json.cpp, no dependency) through a temp file and a rename. New tools/bench_diff.py. pc_tests.ps1 reads the .json with ConvertFrom-Json and takes -Baseline.
- GPU-against-CPU checks set their lab with PL_TEST_PRESET (ui/test_preset.cpp, lab_presets.cpp, atom_presets.cpp, blackhole/scene_presets.cpp), not with benchmark ids. The Collider Lab is saved and restored around a run.

## Tests run
- app_tests 202,664/0 (new: BenchStats v2, FrameRecord alignment, timestamp wrap, JSON round trip, the 25/17/6 roster, Collider restore). They do not build on 0.123.0.
- check.sh job: quick 19/19 (windows_decorated failed once on ImGui::BeginCombo, fixed) and ui_smoke passed. vk_compare_tests with PL_VK_VALIDATION=1: 987/0, 0 validation errors.
- check_6b bench 8/0, benchrest 5/0, benchporkchop 2/0, benchrestore 6/0. Two short benchmark runs with validation, memory budget on and off: 0 errors, 0 warnings.
- Moved checks: check_orbit_ui rings, flyby, cardlines 14/0. check_6c nucdens 6/0, nucdenscard 4/0. check_molecule card, cardsurface, gridlate 19/0. check_atom_chip card, carddirac, cardstark 50/0.

## Not done
- The build machine has no real GPU. pc_tests.ps1 on the owner's Radeon is required to record the first v2 baseline (bench_0.124.0.json and .txt) and to see 0 validation errors there.
- On lavapipe idle.collider_still and idle.bh_static_spin read as busy (slow software drawing). Real hardware is judged by pc_tests.
- Quick plans 56 s, not the asked 1.2 min. Its 8 scenes take 7 s each.
- check_shell gpuhelper fails 2 checks (kKerrTableCS helper variants), the same as on 0.123.0. Added to ROADMAP.md.

## References changed on purpose
- GPU timer self-check bounds 0.6..1.3 to 0.75..1.15 (the job's spec). The judge tests follow.
- Percentile ranks: a floating-point error took rank 1000 for 99.9 % of 1000. Fixed, so a spiky 1 % low now needs two 50 ms frames in testBenchSummary.
- The old benchmark tests went with the feature (scene numbers, names, CPU twins, the 4.9 min limit). Physics tests that used them now use presets. check_6b uses the v2 ids. The unreliable-GPU and pass-coverage text changed.
