# Report: native 0.102.0

## What changed
- Stars (Bug #16 — `star_colour.py`, `star_colours.inc`, `sky.cpp`, `blackhole/lab.cpp`, `orbit_view.cpp`, `blackhole_view.cpp`, `shaders.h` `kFragmentShader`): normalized linear star colours to unit CIE luminance `Y = 1` (gamut-desaturating negative channels toward D65 white at fixed `Y`), added `starGamut()` highlight roll-off, and drew stars in linear light with additive blending and hardware sRGB OETF in both Orbit and Black Hole Labs.
- Linear 4x MSAA resolve & sRGB Gaia sky (Bugs #17, #18 — `vk_draw2d.cpp`, `renderer2d_vk.cpp`, `shaders.h`): resolved `ms.srgbView -> pic.srgbView` via `kPassMsL` in `endPicture()`, uploaded `Map::Sky` (`gaia_sky.jpg`) as `VK_FORMAT_R8G8B8A8_SRGB`, removed redundant post-filter `decS()` in Black Hole sky shaders, and switched `kPlanetFS` modes 2-3 to linear-light output.
- Volumetric clouds in linear light & Molecule float HDR layer (Bug #19 — `vk_draw2d.cpp`, `renderer2d_vk.cpp`, `shaders.h`, `molecule_view.cpp`): accumulated cloud dots in linear light in the float HDR layer and composited through the sRGB view (`kPassMsL`/`kPass8L`), and wrapped Molecule Lab's `drawRealistic()` cloud in `beginCloudLayer()` / `endCloudLayer()`.
- Molecule translucent isosurface & ESP ramp (Bug #20 — `surface_draw.h`, `shaders.h` `kSurfaceCS`, `vk_draw2d.cpp`, `renderer2d_vk.cpp`, `molecule_view.cpp`): output linear-light Lambert vertex colours (blended in linear light on CPU and GPU) and replaced the asymmetric red-white-blue ESP ramp with a luminance-symmetric perceptual diverging ramp (`Y(-t) == Y(+t) == 0.160` at endpoints).
- Atom phase wheel (Bug #22 — `phase_wheel.h`, `shaders.h` `kBlobVS`/`kCloudVS`): lowered CIELAB chroma `C*` from `52/58` to `39/30` (dark `L*=72`, light `L*=52`) so all 24 hue bins stay strictly inside `[0, 1]` linear sRGB with zero channel clipping and constant `L*`.
- Orbit visual polish (`orbit_view.cpp`, `saturn_profile.cpp`, `renderer2d_vk.cpp`, `shaders.h` `kPlanetFS`, `planet_picture.cpp`): added flattened `hiEllipse` selection outline for oblate planets, replaced the 32-band `uRingB` Saturn ring shadow with a 1024-sample Cassini UVIS profile (`uRingProf[256]`) plus `<` boundary fix, and capped `lodHere` at `latLod + 1.0` to prevent polar mip bleed.

## Tests run
- Failing-first on 0.101.5: `molecule_tests` (`testSurfaceLinearAndEsp102`, 5 failed); `vk_compare_tests` (`testVisual102`, 4 failed: MSAA=128 vs 188, star=255 vs 63, cloud=13 vs 63, sky ratio=0.225 vs 0.50); `atom_tests` (`testPhaseWheelInGamut102`, clipped bins).
- After fixes: `check_shaders.py` (47 shaders, 0 errors, 0 warnings); `orbit_tests` (3541 checks, 0 failed); `molecule_tests` (680 checks, 0 failed); `vk_compare_tests` (lavapipe + validation: 808 checks, 0 failed, 0 validation errors).
- UI/picture checks: `check_orbit_ui.py planets` (30 checks, 0 failed; Mars 0.65 %, Earth 0.26 % over 8 levels); `check_orbit_ui.py review085` (35 checks, 0 failed; `true_Saturn` 0.52 %); `check_molecule.py cardsurface` (9 checks, 0 failed; 0.000 % diff) and `cardpic` (2 checks, 0 failed); `check_blackhole.py light` (7 checks, 0 failed); `check_022.py honest` (7 checks, 0 failed).
- `check.sh job`: 17 of 18 `quick` tests passed (`atom_physics` 494.7 s + all other 16 `quick` tests; `blackhole_physics` timed out at 10 min on 2 cores); `ui_smoke` passed (70.6 s).

## Not done
- `pc_tests.ps1` on the owner's PC is recommended after this push, especially to verify Radeon `vk_compare_tests` (stars, clouds, 4x MSAA, surface) and visual inspection across all 4 labs.
- Venus reflectance/phase law (Bug #21), Earth ocean sunglint (Bug #23), and bundled `earth_clouds.jpg` polar row variance (41-127 at row 0): documented on `ROADMAP.md` (source needed for #21 and #23; no formula invented).

## References changed on purpose
- `test_gpu_colours.inc` (`39/30` replacing `52/58` for Bug #22); `test_molecule.cpp` `testSurfaceLight()` (linear-light `surfaceColours` output for Bug #20); `vk_compare.cpp` `starDots()` (linear-light additive + `starGamut` + sRGB OETF for Bug #16).
- `test_blackhole.cpp` sky-decode check (now checks hardware sRGB `c * uBright * cover` without double-decoding `decS(c)` for Bug #18); `check_orbit_ui.py` `ringslant` (keeps B-ring 9x9 sample 18 px clear of Saturn's new oblate selection outline).
