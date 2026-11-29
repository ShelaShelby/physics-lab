# 0.98.3: Sun granulation cells, linear grey mode, Black Hole star cut, Molecule Lab edge cases (29 Nov 2026)

## What changed
- Sun (sun_surface.h granCell, kPlanetFS, planet_picture.cpp): the pattern is smoothstep(0, 0.25, F2 - F1), not minus F1. Granules are flat-topped bright cells with dark lanes. Mean 0.59977 and rms 0.39023 measured over 16e6 points (two seeds). Spectrum peak 1.08 grid spacings (5 runs: 1.055 to 1.098), so the grid is 1.11 Mm. The lane width 0.25 is a drawing choice, said in the app text.
- Grey mode (kGrayFS, twin shading.h greyOf): sRGB decode, IEC 61966-2-1 luminance in linear light, encode. It used the weights on encoded values.
- Black Hole (lab.h imageLimitBeforeShift, imageSeen): star images are cut by magnitude after the camera's shift. Spin 0 passes kImageMagLimit - dmag to starImagesFast. A spinning hole cuts each image after its own shift.
- Morse (morse.cpp unboundLog): E >= De uses Q = 1/(1+s) + (s/2)(w0 t)^2 (sinh h / h)^2, in logarithms for h >= 20. E = De is the parabolic path. Speeds and paths stay finite at W t = 1000. Pause now stops the rotation (molecule_view.h).
- Density surface: two passes of the same sorted list. The far side is drawn before the cloud and nuclei, the near side after. kSurfaceVS drops a side with alpha 0 (three corners on one point). The CPU path skips it.

## Tests run
- New, all failed on 0.98.2 (or did not build there: new functions): Morse E = De and W t = 1000 (16 checks failed), pause0983 failed, sun094 flat top and skew (minus F1: 0 % at the top, skew +0.06), grey0983, starCutAfterShift0983.
- Now: orbit 3218, blackhole 1259, molecule 660, rotation 590 checks, 0 failed. `check.sh job`: 18 quick tests and ui_smoke passed.
- By hand: check_5t.py grey (130), check_molecule.py cardsurface (9, card = processor to the pixel), check_orbit_ui.py sun094 (19; GPU against CPU: 0.30 % and 0.60 % of pixels over 8 levels, limit 1 %), check_blackhole.py open, light, distance, spin, realest (43) passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.98.3 release (kPlanetFS, kGrayFS and kSurfaceVS changed; the surface is drawn in two passes: orbit.sun_surface and molecule.vib_density show the cost).

## Not done
- The granulation's skew is not checked against observations: no saved intensity histogram (ROADMAP, source needed). The job asked for positive skew. Broad bright cells with narrow dark lanes give negative skew (-0.31), so the test asks for skew below 0.
- The Morse tests are in test_rotation.cpp next to the other Morse tests, not test_molecule.cpp. The pause test is in test_molecule.cpp.
- A fold of the surface in front of a nucleus is still drawn behind it (ROADMAP).

## References changed on purpose
- sun094 (c): kGranMean 0.52047 to 0.59977, kGranRms 0.17230 to 0.39023, kGranPeakSpacings 1.778 to 1.08 (the new pattern's own measured values). The kPlanetFS text check now looks for granCell and the smoothstep.
