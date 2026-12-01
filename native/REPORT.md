# 0.100.3: RX 9060 XT speed sweep: glare sums, atom.emit_all, orbit.porkchop, Hard list trim (1 Dec 2026)

## What changed
- atom.emit_all: a valence jump with every electron is built by a job on its own threads (atom_sim.cpp startManyJob). The job also joins the two populations and works out each dot's group. Same dots, bit for bit. With PL_FIXED_DT > 0 (the UI checks) the jump still shows on the old build's 4th frame.
- orbit.porkchop: the plot is one GPU image, one pixel a cell, up to 256 x 256, drawn with the nearest sampler (render/panel_image.h, vk_backend.cpp). Same ramp colours, ring and hover. Before, at most 96 x 96 squares were drawn.
- Glare sums (kGlareSumPart): u and v of the near table made once per block in the level pass, rows and columns of dark parents skipped, one reciprocal in psf and psiSpread, a series for small asin.
- Hard list: 19 scenes. orbit.real_fast, orbit.heaviest, atom.all_enlarged, orbit.true_light, atom.slice_dirac_drag, molecule.vib_density, atom.slice_dense, atom.jump_all and orbit.jupiter_limb moved to All scenes (DECISIONS.md).
- orbit.porkchop sets the Orbit Lab's default view behind the panel. It kept the scene before it (True sunlight, every star: 3 ms a frame). toneCompare prints the first three holes. pc_tests 3b smoke runs the Atom Lab at zoom 1.2, as ui_smoke does.

## Tests run
- Windows, MSVC 14.52, Release: ctest -E vk_cards 19/19. atom_tests 12457 checks, 0 failed (new: the job's joined dots and groups equal the frame's). app_tests 202618, 0 failed.
- check_shaders.py with glslang: 47 shaders, 0 failed. RX 9060 XT: toneCompare 23/23 ok (spin99under 0 holes). Sky check ok. Glare card against CPU: diff 8.2e-7, reldiff 2.7e-5.
- vk_compare_tests from a clean folder: 792 checks, 6 failed. The 0.100.2 build gives the same 6 there.
- Per pass, thick_spin, ms: glareSum0 2.9-3.0 to 1.9-2.0, glareSumCoarse 2.3-2.4 to 1.7-1.8, lens 13.1-13.4 to 11.7. everything lens 11.4. circle_spin lens 8.1-8.3.
- pc_tests.ps1 on the PC: 74 passed, 13 failed (docs/hardware/pc_0.100.3.md). Benchmark 1 % low: atom.emit_all 71.2 to 363.3 fps, orbit.porkchop 190.1 to 270.4 fps, both reach 255 Hz.

## Not done
- Glare sums are 3.6 ms, not 1 ms. A compute version was slower (fine 3.4, coarse 3.6 ms). ROADMAP.
- spin99under's lavapipe hole: not seen on the Radeon (5-loop and one-loop). The check now prints where it is (ROADMAP).
- vk_compare's 6 Radeon failures and 3c.bh.precision.27 are unchanged (ROADMAP). 3b smoke Orbit is below its 8 % share. 3b smoke Black Hole is black on a new exe's first start (kLensFS made in 2.5 s, cold driver cache).

## References changed on purpose
- test_app: the benchmark lists are 19 and 74 scenes (were 28 and 74).
