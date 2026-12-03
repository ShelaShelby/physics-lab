# Report: native 0.101.5

## What changed
- Orbit Lab (`make_moon_sats.py`, `moon_sats_data.inc`, `moon_sats_worst.inc`, Bug #8): unfroze `wdot` and `Odot` once the fit window exceeds 30 days (keeping `ndot` frozen until 5 years) and refitted Phobos, Io, Europa and Enceladus to JPL Horizons, cutting worst errors against `moon_sats_table.inc` sharply (Phobos 507 to 27 km, Io 4,514 to 234 km, Europa 17,714 to 1,625 km, Enceladus 4,444 to 2,153 km) and removing the stale Europa Laplace-terms note from `ROADMAP.md`.
- Orbit Lab (`moon_jpl_elements.inc`, Bug #9): fixed Phobos's outside-1800-2100 precession signs to prograde apsis advance (`+1`) and retrograde nodal regression (`-1`) with sidereal period kind `'S'`, consistent with secular J2 dynamics and keeping mean-longitude rate within 0.07 % of Horizons.
- Orbit Lab (`comet_tail.cpp`, `shaders.h` `kGrainsCS`, `vk_card.cpp`, Bug #10): precomputed `alpha = 2/R0 - v0^2/mu` in double on CPU in `el[7]` to eliminate float32 cancellation and capped the parabolic/near-parabolic `hi` bracket at `1e6` (guarding hyperbolic start at `alpha < -1e-12`) so bisection cannot overflow `x^3` to Inf/NaN.
- Orbit Lab (`giant_photometry.h`, `renderer2d.cpp`, `planet_picture.cpp`, `check_orbit_ui.py`, Bug #11): factored `giantCosPhase()` into `giant_photometry.h` (fixing the stale `L.z` comment/param; `0.99.3` had already applied the off-axis `(-a, -b, 1)` line of sight in `renderer2d.cpp` and `planet_picture.cpp`) and added off-axis 3D pinhole unit tests.
- Orbit Lab (`nbody.cpp`, `moon_elp.cpp`, Bug #12; `shading.h`, `shaders.h` `kPlanetFS`, Bug #23): switched `stateAccel` and `nbodyStepAccurate` outside 1800-2100 to `moonGeocentricEllipse`, clamped `1 - pw^2 - qw^2 >= 0` in `moonGeocentricElp`, and clamped `airTransmit` and GPU `airT` to `>= 0` so grazing blue Rayleigh air never injects negative surface light.

## Tests run
- New 0.101.5 failing-first tests on 0.101.4: `orbit_tests` `testFix01015` failed on Bugs #8, #9, #23; `moon_tests` and `nbody_tests` failed on Bug #12 (NaN at T = +-5000 centuries and 1.95 m mismatch outside 1800-2100).
- After fixes: `orbit_tests` (3540 checks, 0 failed), `moon_tests` (37 checks, 0 failed), `nbody_tests` (72 checks, 0 failed), `moon_real_tests` (65 checks, 0 failed), `check_shaders.py` (47 shaders, 0 errors, 0 warnings).
- `vk_compare_tests` (lavapipe + validation): 804 checks, 0 failed (including 8 parabolic/near-parabolic/cancellation grain cases; `alpha = -1e-5` error dropped 62x from 5.3e-4 to 8.5e-6 px).
- `check_orbit_ui.py planets`: 30 checks, 0 failed (Jupiter 0.06 %, Earth 0.26 %, 3D pinhole Jupiter 0.25 % over 8 levels, all < 1 %).
- `check.sh job`: 17 of 18 `quick` tests passed (`atom_physics` 482 s + other 16 `quick` tests 307 s; `blackhole_physics` timed out at 10 min on 2 cores alongside `atom_physics` and was untouched); `ui_smoke` passed (63.2 s).

## Not done
- `pc_tests.ps1` hardware check on the owner's PC: recommended to re-check Radeon `vk_compare_tests` comet grains (Hale-Bopp and Encke) after moving `alpha` to CPU double.

## References changed on purpose
- `moon_sats_worst.inc`: updated measured worst km against independent `moon_sats_table.inc` after Bug #8 refits (Phobos 27, Io 234, Europa 1625, Enceladus 2153).
