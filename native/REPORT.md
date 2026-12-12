# Report: native 0.112.0

## What changed
- Maps: Mercury, Earth, Moon, Mars, Jupiter and Pluto are 4096 x 2048 (were 2048 x 1024), re-read from USGS, NASA Blue Marble and the SVS Moon Kit. JPEG quality 92, 4:4:4 colour. The six files are 12.9 MB (were 2.9 MB). Maps are decoded on worker threads at start (1.24 s on one core of the build machine).
- Jupiter: the Cassini map (PIA07782) is replaced by Hubble OPAL's calibrated true-colour map of 11 Dec 2025 (`map_opal.py jupiter`, 5 filters). Cause of the washout: Cassini's display picture needed a factor of 2.92, so 40 % of its texels clipped to white. OPAL needs 1.077 (13.7 % clipped). Seam: the wrap step is now 1.56, under the largest inner block edge 1.66 (Cassini's was 5.7 against 4.8). Colour r/g 1.06, b/g 0.83 against the measured 1.03, 0.87.
- Uranus and Neptune: Minnaert's law per channel with the k the OPAL READMEs list (F657N, F547M, F467M: Uranus 0.57, 0.80, 0.85; Neptune 0.50, 0.80, 0.88). Same in `giant_photometry.h`, `kPlanetFS` and `planet_picture.cpp`. Their albedo factors fall to 1.080 and 1.089 (were 1.28, 1.29), and Neptune now reaches its measured 0.442.
- Close-up: the pink selection ring and the moons' orbit lines fade out when the ball's radius goes from 0.35 to 0.7 of the window's half short side (`orbit/close_up.h`). Nothing changes at system and moon zoom.
- Earth's clouds stay NASA's 2048 x 1024 layer, read bilinearly onto the 4096 grid. About and the Orbit Lab's text say the new sources and limits.

## Tests run
- `orbit_tests`: 3609 checks, 0 failed. New `testPlanets0112`: map sizes, cloud upscale, Jupiter seam, Minnaert k against the extracts, disc integral 2/(2k+1), close-up fade. The map and seam checks fail on 0.111.0's maps.
- `check_orbit_ui.py` with PL_VK_VALIDATION=1: planets 36/36 (Neptune 241 of 100,821 pixels over 8 levels; ring 1558 pink pixels at 0.45, 0 at 1.55; with the fade off: 653, fails), review085 35/35, cardlines 8/8. Validation: 0 errors, 0 warnings.
- `check_sources.py`: ok. `check.sh job`: quick 19 of 19, ui_smoke 1 of 1 passed (7.3 min). Quick again after the last edits: 19 of 19.
- Owner's PC: please run `pc_tests.ps1` (planets, smoke, benchmark `orbit.jupiter_limb`) on the new release. The start time with the larger maps is not measured on real hardware.

## Not done
- Earth's limb glow, twilight, multiple scattering, ocean glint: not done. Cox & Munk 1954 is behind a captcha. A water mask and a sourced wind speed are also needed. ROADMAP.
- Venus's cloud law: arXiv's search timed out from the cloud. ROADMAP.
- Saturn, Uranus and Neptune stay 2048 x 1024: OPAL's maps are 1800 x 900 and 721 x 361, so a larger file adds no detail.
- No new benchmark scene. The Minnaert branch is lighter than Jupiter's law, which `orbit.jupiter_limb` already measures.

## References changed on purpose
- `testAlbedo077`: Uranus and Neptune now integrate with the Minnaert law (`fullPhaseAlbedo`). Neptune moved from "not reached" (0.4338) to reached (0.442). New factors are in `tools/map_albedo_scale.txt`.
- check_orbit_ui planets: Neptune's ball was added at zoom 4. At larger zooms the ball runs under the panels (4-11 % differ, largest 234: the UI, not the shading).
