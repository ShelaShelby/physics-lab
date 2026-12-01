# Report: native 0.101.1

## What changed
- Equations paper is Option B (DECISIONS.md, 1 Dec 2026). The paper is clean, with grain and no writing in the sky. A new atlas (`equations_atlas.cpp`, bundled fonts through imstb_truetype, 4096 x 2048, mipmapped, about 0.26 s) holds disc rings, horizon lines and grain.
- With the disc on, the disc is an opaque engraving in (ln r, phi). It has 15 rings, with more rows of smaller writing on outer rings and orbital hairlines. Each ring turns at BPT (2.16) Omega at its centre, read at the emission time. Ink contrast follows the tone-mapped brightness. Writing smaller than 8 to 32 texels a pixel fades into the paper.
- The shadow holds white horizon equations on a sphere that turns at Omega_H = a/(2 r+) (J15 omega at r+), with a black rim and a fade at the limb. The sphere is drawn facing the camera. It is not the lensed horizon, because Boyer-Lindquist phi diverges there. The guide and caption call it a visual skin.
- The same code runs in all three passes (kLensFS, kKerrFS, kKerrSkyFS) and in their CPU twins (`equations_paper.cpp`). The pixels of every other sky are unchanged. Fix: at spin 0 the disc's travel-time table was uploaded only for the moving gas. It is now uploaded in paper mode too.

## Tests run
- ctest (`-E ^vk_cards$`): 20 of 20 passed. This includes the new `eqpaper_atlas` (15 checks) and `blackhole_tests` (1288 checks, 0 failed). The new eqpaper checks cover phases, UV motion, the ink fade, the horizon's orientation and fade, and the final colour.
- `PL_BH_COMPARE=eqpaper` on the RX 9060 XT, share over 8 levels (limit 1 %): spin0_nodisc 0.48 %, spin0_disc 0.50 %, spin9_nodisc 0.43 %, spin9_disc 0.44 %. Motion: the disc ink moves. The horizon is still at spin 0 and turns at spin 0.9. The paper behind has no ink.
- `check_shaders.py` with glslang: 47 shaders, 0 failed. The one-loop and 5-loop sky variants compile with 0 warnings.
- skytime 2560 x 1369, median ms (0.101.0, then now): spin 5.589 / 5.576, spingas 7.463 / 7.507, thick 6.876 / 6.812, thick30close 6.617 / 6.609, thick30edge 7.071 / 7.138. All within 1 %.
- toneCompare: 23 cases ok, spin99under 0 holes. Every line is identical to the run before this job.
- check_blackhole.py eqpaper on Windows, with a settings file per run: 23 of 25 pass. The 2 scripted-click checks fail. The 0.100 release fails them the same way: clicks do not land in a real Windows window. They run on GitHub.
- Screenshots at 2560 x 1369 (spin 0.99 and 0 at several feeds, close view, no disc, two times) were checked by eye: no giant writing, no smear, clean paper, crisp ink in the shadow.

## Not done
- Hardware benchmark: not run, because the owner was using the PC. `blackhole.equations` should be measured with pc_tests.ps1 later.
- At spin 0.9 the GPU's crossing phi differs from traceClosed's by a median of 0.015 rad on the thick disc. This is the known ROADMAP fix (the polar part at the crossing). For spinning holes the parity test therefore reads the ink at the GPU's own crossing, from its probe, and prints the difference (PLBHEQGEOM).

## References changed on purpose
- check_blackhole.py eqpaper: the 0.101.0 checks (ink around the shadow, a dark middle, a charcoal wash) are replaced by Option B's checks: clean paper, black plus white ink in the shadow, ink that turns at spin, ink motion.
- test_blackhole.cpp testEquationsPaper0101 parts 1 to 2 now test the new paper, frames and colours, not the 0.101.0 sky map.
