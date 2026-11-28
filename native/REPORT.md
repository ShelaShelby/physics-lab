# 0.97.1: outside review fixes (28 Nov 2026)

## What changed
- Vulkan: added `checkMx` in `render/vk_backend.cpp` so `failedCalls` and `lastFailure` do not race across background pipeline threads. Fixed multi-pixel `kRgba8` indexing in `VkBlackHole::upload` (`render/vk_blackhole.cpp`, alpha defaults to 255). Scoped the GPU helper's result file per PID (`app/gpu_helper.cpp`, `render/vk_helper.cpp`) so two open app instances do not overwrite each other.
- Orbit Lab: added `HttpCancel` in `orbit/sun_photo.cpp` so closing the app or dropping memory closes the active WinHTTP request handle immediately instead of waiting 30-70 s for timeouts, and guarded `dropCacheDay` against path separators or `..`. Handled exact and near-parabolic orbits (`|energy| <= 1e-12 * mu / r`) in `lambert::transferArc` (`orbit/lambert.cpp`) via Barker's equation instead of dividing by zero.
- Atom Lab and docs: updated `diracOnNote` (`atom/dirac.cpp`) to mention the leading relativistic recoil correction included since 0.91.0. Updated `native/README.md` version from 0.75.3 to 0.97.1.
- CI and test hygiene: added `needs: linux-checks` to `build` in `.github/workflows/native-windows.yml` so broken shaders or `vk_cards` failures block Windows releases. Asserted `decodeMap(Map::Sky, g)` in `tests/test_orbit.cpp`, removed a dead `if (false)` block in `tests/test_calc.cpp`, and added an exact-parabola test in `tests/test_celestial.cpp`.

## Tests run
- All 18 `quick` tests passed (`orbit_physics`, `atom_physics`, `molecule_logic`, `vibration_logic`, `rotation_logic`, `blackhole_physics`, `movinggas_physics`, `density_logic`, `app_settings`, `calc_logic`, `analysis_logic`, `nbody_physics`, `celestial_physics` with new parabolic `transferArc` test, `jpl_validation`, `moon_validation`, `moon_real_validation`, `glsl_shaders`, `windows_decorated`, `font_coverage`).
- `ui_smoke` passed (125 s) and `vk_cards` passed on lavapipe (70 s).
- Public-repo stray-source guard passed; `check_sources.py` skipped (no `PL_SOURCES_DIR` checkout here).

## Not done
- `VkSurfaceKHR` double-destroy was ruled out after checking the pinned Dear ImGui 1.92.6 source (`ImGui_ImplVulkanH_DestroyWindow` no longer destroys `wd->Surface`).
- Hardware: none needed.

## References changed on purpose
- None.
