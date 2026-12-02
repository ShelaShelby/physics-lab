# Report: native 0.101.2

## What changed
- Added OFL fountain-pen handwriting font `Kalam-Regular.ttf` (`OFL-Kalam.txt`, embedded via `cmake/embed_fonts.cmake` and copied to `out/font-licences/`) as the primary Equations paper atlas font (`equations_atlas.cpp`), keeping `Inter-Regular.otf` fallback styled with matching ~8 deg slant and ink weight only for math/Greek symbols not in Kalam.
- Fixed washed-out patchy letters in `shaders.h` (`kLensFS`, `kKerrSkyFS`, `papFinal`) and `equations_paper.cpp` (`paperFinal`): when `uSky == 2`, disc brightness uses `gf = 1.0` (no moving-gas streak noise, while keeping orbital `ph` and `t` active) and a richer ink curve so bright/mid disc letters are solid deep black ink fading smoothly only across the radial and Doppler gradient.
- Un-mirrored disc equations in `shaders.h` (`papDisc`), `equations_paper.cpp` (`paperDiscUV`), `equations_atlas.cpp`, and `blackhole_view.cpp` (`u` against `phi`, `v = 1 - ln r / 6`, matching `gx`/`gy` signs) so front-of-disc equations read cleanly left-to-right and right-side-up while orbiting prograde.
- Strictly separated equations by physical region in `equations_atlas.cpp`: orbital, accretion-disc, and light-path equations on the disc rings only; horizon, spacetime, and shadow equations on the black shadow sphere only.

## Tests run
- ctest (`-E ^vk_cards$`): 20 of 20 passed, including updated `eqpaper_atlas` (17 checks, 265.5 ms, 0 missing glyphs), `blackhole_physics`, `font_coverage`, and `glsl_shaders`.
- `check_shaders.py` with glslang: 47 shaders, 0 failed, 0 warnings.
- `PL_BH_COMPARE=eqpaper` on RX 9060 XT (share over 8 levels, limit 1 %): spin0_nodisc 0.42 %, spin0_disc 0.75 %, spin9_nodisc 0.43 %, spin9_disc 0.88 %. Motion: disc ink moves; horizon still at spin 0 (`shadowmoved=0`) and turns at spin 0.9; background clean (`backink=0`, `backmoved=0`).
- `skytime` 2560 x 1369 median ms (0.101.1 -> 0.101.2): spin 5.576 -> 5.589, spingas 7.507 -> 7.539, thick 6.812 -> 6.861, thick30close 6.609 -> 6.578, thick30edge 7.138 -> 7.129 (all within 0.7 %).
- `toneCompare` on RX 9060 XT: 23 of 23 cases ok, `spin99under` 0 holes.
- Visual inspection of 2560 x 1369 screenshots and 1:1 crops on RX 9060 XT confirmed left-to-right right-side-up disc equations, solid crisp fountain-pen ink with no patchy streaks or fallback stripes, and strict disc vs horizon placement.

## Not done
- Input-blocking hardware benchmark (`pc_tests.ps1`): not run per job instructions while running locally on the owner's PC.

## References changed on purpose
- `test_blackhole.cpp` (`testEquationsPaper0101`): updated `paperDiscUV` expected sign (`u` increasing as `phi` decreases, `v = 1 - ln r / 6`) and added mid-bright ink solidity check for 0.101.2.
- `blackhole_view.cpp` (`eqPaperCompare` `PLBHEQMOVE`): excluded 1-pixel disc-boundary neighbours from `shadow`/`back` counts so anti-aliased disc edges are not misclassified as shadow or background movement.
