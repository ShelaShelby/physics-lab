# 0.97.3: physics fixes from the 28 Nov review (Atom, Black Hole, Orbit) and the cardpic CI timeout (28 Nov 2026)

## What changed
- Atom: `hf.cpp` evalPart now divides the stored GRASP2018 P(r), Q(r) by r (multipoles.py integrates P^2 + Q^2 dr to 1). Before, every GRASP density had an extra r^2. radialR divides by electronsIn (focc), so natural orbitals under 0.5 electron are finite. The prep grid reaches the stored grid's 400 bohr (helium Rydberg levels). graspShape now divides D_k by the true D_0.
- Black Hole: `hot::farFluxJy` sums chi over [0, 2 pi). chi -> -chi flips B at fixed A, which swaps the near and far sides. nchi now counts the whole turn. kDrawn stays false.
- Orbit, Lambert: the Eq. (30) exponent is log 2 / log(T1/T00) (checked in the saved Izzo text). Near x = 1 the derivatives are exact Taylor terms of Battin's series. S.ok needs the time of flight met to 1e-10. The GPU porkchop shader got the same exponent fix.
- Orbit, drift: new nbodyEnergy1PN and nbodyAngularMomentum1PN, the constants of the 1PN test-body Lagrangian. sympy check: its Euler-Lagrange equation is IERS eq. 10.12 to O(1/c^2). driftCheck uses them for Accurate with gr. The Data panel caption says so.
- CI: check_molecule.py cardpic split into cardpic (water) and cardpicbenzene, both in ui_molecule_card (CMakeLists.txt, TESTS.md).

## Tests run
- New checks failed on the old build: Atom 4 (density off by up to 100 %, <r> by 94x, R infinite, |D_k|/((2k+1)D_0) up to 99.6), Black Hole 1 (4.55 against 4.72 Jy), nbody 3 (drift check reported the Nobili-Roxburgh 2.9e-9). The Lambert API checks (startX, timeOfFlightDerivs) did not compile on it.
- New build: density within 1.6e-6, <r> 2.3e-6, shape ratio 0.33. Lambert near x = 1: 15 of 15 solved, T to 9e-16. 1PN energy 6.3e-12, L 3.3e-12 (9 bodies). Sun and Mercury: 3.0e-13 and 1.7e-13.
- `check.sh job`: 18 quick tests and ui_smoke passed. By hand: check_molecule.py cardpic passed (48 s), cardpicbenzene passed (45 s).
- check_sources.py: the checkout is sparse (data/celestial only), so other files are reported missing. data/celestial has no problem.

## Not done
- The GPU porkchop shader still keeps unconverged cells (ROADMAP). Hardware: run pc_tests.ps1 for the porkchop shader (one changed line).

## References changed on purpose
- test_blackhole.cpp testHotSpectrum: the four readings' fluxes now come from the full chi range: 4.74 Jy / 0.161 mJy, 2.23 / 0.0416, 21.7 / 2.88, 14.3 / 0.733 (0.80.0's came from the doubled half). The flux-grid test passes nchi 48 and 96 for the same chi spacing.
- test_atom0910.inc: the Na 3d and Mg level 1 Slice dot hashes are now 0.97.3's. These GRASP clouds' radii changed with the fix.
