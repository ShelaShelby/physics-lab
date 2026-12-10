# Report: native 0.109.0

## What changed
- Gas against the spin (Settings::discRetro, key `discdir`, shown only at spin > 0). The spacetime stays at +a. The disc's own numbers use the signed spin discSpin = -a (BPT (2.12), (2.21), PT (15k)-(15n), thickness, returning light). The gas's Omega = sgn / (r^1.5 + aSigned) on the CPU (disc, gas, returning.cpp) and in kKerrFS, kKerrSkyFS and kGasPart (uDiscSgn, uGasG.w).
- The shift of the retrograde disc is the mirror of the prograde one: discShiftGas(r, b, a, true) = discShiftKerr(r, -b, -a). Spin 0 is unchanged bit for bit (the switch is hidden there).
- Show special radii (key `radii`): the shadow's edge, the ergosphere at the equator, the photon orbit(s) and the disc's ISCO. Each ring's image is found with traceClosed on a worker (lab.cpp specialRadii) and drawn with ImGui's draw list on the GPU, with stacked labels in theme colours.
- Data panel, Black Hole Lab: tables bh_profile (r, T_eff, F, v/c, h/r, power-law preset on the outer zone), bh_radii (spin 0 to 0.99) and bh_shadow (width, height, shift at the current tilt). The collider text now says "75 % of a beam's energy".
- Learn topic "Special radii, and gas against the spin". Hard scene blackhole.retro_radii and wait response.blackhole_radii (243.8 s planned, under 4.9 min).

## Tests run
- Before (0.108.0 sources, new test files): test_blackhole.cpp 53, test_analysis.cpp 21 and test_app.cpp 3 compile errors.
- blackhole_tests 1565 checks, 0 failed (retro part: 229, conservation at a = -0.9 and -0.99, bright side flipped, shadow unchanged). analysis_tests 910, 0 failed. app_tests 202687, 0 failed.
- check_blackhole.py spin by hand: 26 checks, 0 failed (retro click and radii with the validation layer: 0 errors). First run: 3 failed because the clicks came before the slow validated start-up. The clicks moved to frame 30.
- check_blackhole.py skyfull by hand: 38 checks, 0 failed (retrosky and retrotable within 1 % of pixels over 8 levels). check.sh job: quick 19 of 19 passed, ui_smoke passed (23 s).

## Not done
- The Equations paper skin's ink rings still turn with the spin when the gas goes against it (ROADMAP).
- No owner's PC run yet. A pc_tests.ps1 run on the new release is recommended for blackhole.retro_radii and response.blackhole_radii at 255 Hz.

## References changed on purpose
- test_analysis.cpp: the 0.55.0 check "the Black Hole Lab has no tables yet" is replaced. Lab 3 now has three tables, tested against BPT, PT and L79.
- test_app.cpp: benchmark lists 22 Hard and 77 in All (+ blackhole.retro_radii), 48 waits (+ response.blackhole_radii x 3).
