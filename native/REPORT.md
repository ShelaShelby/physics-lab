# Report: native 0.105.0

## What changed
- Fixed 0.104.0 `check_022.py:factsrc`: `ui/html_view.cpp` now settles the About page's source-entry scroll over the initial frames via `SetScrollY(localY - 0.25 * winH)` until the highlighted entry is inside the visible window, independent of page height.
- Added visibility toggles to `collider::Settings` (`saveSettings`/`loadSettings`), `ui/shell_collider.cpp`, and `collider/collider_view.cpp`: "Invisible neutrino paths" (default off, teaching aid) and "Missing pT arrow" (default on).
- Added Collider Lab Discovery Mode: CPU double-precision reference (`src/collider/discovery.h/.cpp`, Welford/Chan variance), Vulkan compute path (`kColliderCS` in `shaders.h`, `render/collider_card.h/.cpp`, `vk_card.cpp`, `vk_helper.cpp`, guarded by `gpuVkColliderGuard`, non-blocking `ui/collider_runner.h/.cpp`), and UI (`ui/collider_discovery.h/.cpp`, bottom bar Burst & Discovery buttons, ideal vs. parametric measured detector resolution, publication-style plot with Poisson error bars and theory overlay).
- Shifted-energy Breit-Wigner parameterization (`delta = double(sqrtS - M_res)`) in `kColliderCS` matches double-precision CPU `sigma()` to `< 4e-7` relative error on all four resonances (`phi(1020)`, `J/psi`, `Upsilon(1S)`, `Z0`) in float32 without `shaderFloat64`.
- Wired Collider Lab live tables ("Collider: energy scan", "Collider: invariant-mass histogram") into `analysis/lab_tables.h/.cpp` and `ui/data_panel.h/.cpp` (5-lab `tableId`, live refresh via `colliderGen`, `dataOpenTable`), plus benchmark response line `response.collider_burst` in `ui/benchmark.cpp`.
- Updated `VERSION` to `0.105.0`, `ui/changelog.cpp`, `ROADMAP.md`, and `tests/TESTS.md`.

## Tests run
- Tests first: `analysis_tests` failed on old `lab_tables.cpp` (3 failed for lab 4); after implementation: `analysis_tests` 776 checks, 0 failed; `collider_tests` 3374 checks, 0 failed; `app_tests` 202661 checks, 0 failed.
- GPU vs CPU: `PL_VK_PART=gpuCollider vk_compare_tests` 22 checks, 0 failed (worst rel err `3.52e-7` phi, `2.68e-7` J/psi, `2.70e-7` Upsilon(1S), `2.12e-7` Z0; 0 Vulkan validation errors).
- UI checks by hand: `check_022.py factsrc` 4 checks, 0 failed; `check_shell.py collider` 11 checks, 0 failed.
- `check.sh job`: 18 of 19 `quick` passed (`glsl_shaders`, `windows_decorated`, `font_coverage`, `collider_physics`, `analysis_logic`, `app_settings`, etc.; untouched `blackhole_physics` hit the 600 s single-test timeout on 2 cores); `ui_smoke` passed (108.7 s, all 5 labs draw with 0 Vulkan validation errors).
- A real-PC `pc_tests.ps1` run on the Radeon is recommended after release to confirm `kColliderCS` on AMD hardware and `response.collider_burst`.

## Not done
- Collider Lab Part 3 (Learn guide, Cherenkov light) and higher-order physics (initial-state radiation / radiative return tail, QCD/jets) remain in `ROADMAP.md`.

## References changed on purpose
- `app/bench_scenes.h` and `tests/test_app.cpp`: `kBenchResponseActions` raised from 43 to 44 for the new `response.collider_burst` wait (1 try; planned run stays within the 294 s limit).
