# Report: native 0.102.1

## What changed
- CI `check_5k.py:celestial` & `check_shell.py:vulkan` (`main.cpp`, `check_5k.py`, `check_shell.py`): added `PL_PORKCHOP_SETTLE="30:3"` and `PL_VK_SETTLE="20:2"` (1200-frame ceiling) so loaded CI runners wait for startup guards (`lens`, `lines`, `rocks`) to release the turn before exiting.
- Atom Lab (`hf.cpp`, `alkali.cpp`, `stark.cpp`, `renderer2d.cpp`, `nucdens_check.cpp`/`.h`): extrapolated tabulated `Q(r)` near `r -> 0` with lower-component angular momentum `l'`; added `lambda^3` to Einstein `B_ik` alkali absorption weights; rewrote `diracFineSplitAu` in a cancellation-free algebraic form; halved the `u = 0` endpoint weight in `fuzzTable()` for O(h^2) trapezoidal quadrature; fixed the `spin = 1` deuteron label (`M = ±1`).
- Molecule Lab & Analysis (`molecule_view.cpp`, `molecule.h`/`.cpp`, `fit.cpp`): depth-sorted Density-view nuclei far-to-near; replaced the non-transitive `1e-12` eigenvalue comparator in `place()` with a strict weak ordering (`inertiaEigenLess`); guarded `sigmaX`-only fits on zero-sigma or zero-slope rows; allowed nonlinear held-parameter fits whenever points cover the free parameters.
- Orbit Lab (`spin.cpp`, `shaders.h`, `lambert.cpp`, `card_text.cpp`, `planet_maps.cpp`): computed `earthSeason()` quadrant and true anomaly consistently from the EMB vector to eliminate the 365-day equinox wrap-around glitch; skipped the unused `ringAt(vUV)` evaluation in `kRingsMainFSPart` when `uAA != 0`; fixed parabolic Barker cancellation for large negative `W`; compared comet `perihelionJD` in TDB; unified polar rows (row 0 and last row) on equirectangular planet/cloud maps during `decodeMap()`.
- Black Hole Lab (`kerr_closed.cpp`, `lab.h`/`.cpp`, `orbit_panel.h`, `shell_blackhole.cpp`, `main.cpp`, `blackhole_view.cpp`): clamped rounding-induced `rc < r4` at turning points in `Radial::init` (matching `kKerrSkyTracePart`); integrated moving-gas proper-time clocks incrementally over `dt` (`gasTickClocks`); removed the Sirius magnitude cap in True brightness mode.

## Tests run
- Failing-first on 0.102.0: `analysis_tests` (5 failed), `celestial_tests` (1 failed: Barker `rel err 1.0`), `orbit_tests` (3 failed: `earthSeason` 365.25 d jump, Encke TDB apparition, Earth polar span 96/15), `vk_compare_tests` `testFuzzTable01021` (1 failed: `3.743e-03`), `check_5k.py celestial` (1 failed: porkchop card).
- After fixes: `check_shaders.py` (47 shaders, 0 errors, 0 warnings); `analysis_tests` (771 checks, 0 failed); `molecule_tests` (681 checks, 0 failed); `celestial_tests` (421 checks, 0 failed); `orbit_tests` (3544 checks, 0 failed; equinoxes worst 0.184 h); `blackhole_tests` `fix01021` (4 checks, 0 failed); `vk_compare_tests` (809 checks, 0 failed, 0 validation errors).
- UI/picture checks: `check_5k.py celestial` (19 checks, 0 failed); `check_shell.py vulkan` (13 checks, 0 failed); `check_orbit_ui.py planets` (30 checks, 0 failed; Earth 0.26 %, Mars 0.65 %, Jupiter 0.06 % over 8 levels).
- `check.sh job`: 17 of 18 `quick` tests passed (`atom_physics`, `orbit_physics` after EMB fix, and all 15 other `quick` tests; `blackhole_physics` timed out at 600 s on 2 cores); `ui_smoke` passed (101.68 s).

## Not done
- Venus cloud reflectance/phase law (Bug #21) and Earth ocean sunglint (Bug #23): no verified published source is saved in `native/data/SOURCES.md`; left on `ROADMAP.md` under "source needed".

## References changed on purpose
- `test_stark.inc` `testStarkFineStructure`: replaced the naive cancellation-prone `double` Dirac subtraction (`5.46e-6` error at `n = 5`) with an extended-precision cancellation-free reference (`n = 2..10`).
