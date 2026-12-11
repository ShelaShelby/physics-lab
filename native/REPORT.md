# Report: native 0.110.0

## What changed
- Returning light's torque (Cunningham 1976 (6d), (7b), (8b), (8c), (A7f), (A7g), (A11), typed from the scan into the extract). returnSolve iterates f_o, s and f_g together. r_in by (A11): at a = 0.99, 1.4637 against r_ms 1.4545. ReturnFlux::addedAt = F* (f_o + f_g - f_g0) on the CPU and the GPU (spin_card.cpp). Prograde and retrograde. The GPU flux tables start at r_in.
- Tilted-surface limb darkening: disc.h surfaceEmissionCos, the cosine to the normal of |z| = h(R) in the gas's frame, with dh/dR from HeightTable::slope. Used in traceClosed, discRayTable and spinDisc on the CPU, and in kLensFS, kKerrFS and kKerrSkyFS. It equals emissionCos exactly on the plane.
- Equations paper: the ink rings turn at sgn / (r^1.5 + aDisc), with the disc's signed spin (uPapA.w). The horizon still turns at Omega_H.
- gasrow: the Gas disc section now comes before Camera. 0.109.0's "Show special radii" row had pushed Streaks and clump below the panel at 1280 x 800.
- Thickest-disc t/phi: the GPU was right. The test gave both discs one hgtVersion, so the card kept the thinner table. Each disc now has its own version.
- New vk_cards part lensExposure. It covers manual exposure (+3, -4, +2 stops) and the thickest disc on the lens, sky and table passes, against the CPU.

## Tests run
- The new unit tests do not compile on 0.109.0 (paperFrame aDisc, returnCosPsi, surfaceEmissionCos, exposureCompare). The thickest-disc vk check failed before its fix: 118 of 118 over, t 0.009.
- blackhole_tests: 1589 checks, 0 failed. torque: Table 1 worst 0.62 of bound, Table 2 worst 0.21. surfmu: within 1.2e-11 of the full metric, 0 of 11784 hits with mu = 0.
- vk_compare_tests: 904 checks, 0 failed. lensExposure: 0 pixels over 8 levels in all 6 views (worst 1). check_shaders.py: 48 of 48 passed. check_sources.py ok.
- check_blackhole.py by hand: gasrow 14/0 (2 failed before, as GitHub run 48551074538), eqpaper 25/0, disc 30/0, skyfull 38/0. First skyfull run: 8 failed (bleed at r_ms to r_in), fixed by the table start above.
- check.sh job: quick 19/19, ui_smoke 1/1 (5 min 47 s).

## Not done
- The rim's walls take the face's emission angle. The falling gas inside r_in stays dark (ROADMAP).
- No owner's PC run. A pc_tests.ps1 run on the new release is recommended: blackhole.thick_spin uses the changed sky pass.

## References changed on purpose
- testReturning087 R11 (d): T = ((F + F* (f_o + f_g - f_g0)) / sigma)^(1/4), was F + F_o. The torque is now in the disc's flux.
- check_blackhole.py hottest_with_return: T^4 = T_own^4 (1 + ret + tq), with tq the torque's share from the readout (new field tq; thot printed to 9 digits).
- testEquationsPaper0101: paperFrame takes the disc's signed spin. The old calls pass 0.9 for both spins.
