# 0.99.5: Data panel analytic Jacobian in fitCurve, Molecule Lab small physics fixes (29 Nov 2026)

## What changed
- fit.h/fit.cpp: a fitCurve overload takes the exact gradient (GradFn). fitModel passes modelGradient, also for held parameters. It is used when there are no x errors (with x errors the weights depend on p).
- Central differences: the step grows 10 times at a time (at most 8 times) while the largest change in f is under 1e6 x the rounding of the largest |f|. Until 0.99.4 an offset C near 0 on data of 1e6 got a step under that rounding, so d f/d C was wrong or 0 and the fit said "The data do not fix every parameter".
- fit.cpp: sigma_y on some rows only gives a note (fitCurve and fitLinear). A peak width held below 0 is held at its size, with a note (positiveWidth had flipped the answer while the note kept the minus). A power law with n held at a whole number >= 0 takes x <= 0 (A starts at sum y x^n / sum x^2n).
- rotation.cpp lines(): an upper level above risingTop of its v is left out, and so is any line with nu <= 0. HCl at 3000 K gave lines at nu <= 0 with a positive absorbance. termG returns G(v) - G(0): 0, nu0, NaN for v >= 2. rotation.h now says so.
- molecule.cpp principalMoments: the tensor is about the centre of mass (it was about the origin). The stored molecules are already centred, so the app's values do not change.
- Unit labels "bohr" to "angstrom" where the length is the mesh's: surface_draw.h:39, surface_check.h:7, 14, 36, surface_check.cpp:116.

## Tests run
- New checks written first. On 0.99.4: analysis 7 of the new checks fail, rotation 32, molecule 15 (all 15 molecules). Now: analysis_tests 739 checks, rotation_tests 638, molecule_tests 675, 0 failed.
- The fit references: s^2 (J^T J)^-1 with the derivatives written out in the test (Bevington & Robinson eq. 8.28), 1e-6. The FD fit from C = 0 matches the analytic one to 1e-5. The power fits match sum y x^n / sum x^2n to 1e-10.
- `check.sh job`: 18 quick tests and ui_smoke passed.
- Hardware: no pc_tests.ps1 run needed (no drawing or GPU code changed).

## Not done
- With x errors the Jacobian stays central differences (with the new step floor). An exact one needs d sigma_eff / d p, so it also needs the second derivative d^2 f / dx dp.

## References changed on purpose
- None. The new test "σ held at −2.2" was corrected before shipping: it looked for any note with "-2.2" and "held at", and the new note says "given as -2.2 ... held at 2.2". It now looks for "held at -2.2" (0.99.4 still fails it).
