# Report: native 0.106.2

## What changed
- Black Hole edgeon (0.106.1 full-test failure): the camera sat inside the thick slab, and the secant in `rootPiece` (CPU) and `sfPiece` (GPU) extrapolated past the far end. The step is now clamped to the bracket.
- Black Hole: kKerrSkyTracePart takes Ψ₀ from atanS. The Kerr sub 1 I± average across r = r₋ (q2 = 0) on the CPU and GPU, and a finite r now gives I± (it gave 0). Rayleigh–Jeans scaling above the colour table's top is used on the CPU and at 3 shader sites. hotVsSun = visibleVsSun(f·T)/f⁴. The pole shadow scan uses a golden-section search on the top and bisection on the ends.
- Collider: a daughter born in the ECAL or HCAL stops there. Undecayed particles say how far they flew and why they stopped.
- Atom: partDensity uses lq. Dirac labels work for 2j ≥ 10 and l ≥ h. Molecule: DCl turns about its own centre of mass. The single swing uses the shown wavenumber's size.
- Analysis: modesOf sums each degenerate set's components. The quantumDefects σ uses u_E only, and u_I has its own column. fitCurve and fitLinear refuse a negative σx. A small last step counts as convergence. Trilinear sampling skips NaN corners (CPU Grid::sample and samplePot). Orbit: the sunspot switch is at midnightFrom − 0.25, and the shader's sunCoveredLimb has the a, b ≤ 0 guard.

## Tests run
- New tests in test_blackhole (b01062), test_collider, test_atom01062.inc, test_molecule, test_analysis, test_density, test_orbit. On 0.106.1 with the new tests copied in, all failed: blackhole b01062 6/12 failed (36,646 hits behind the camera), analysis 8, atom 4, collider 3, density 2, orbit 2. molecule did not compile (rot::turned, vib::shownScale). The exception is the orbitAngMom sign pin, which already passed.
- Now: blackhole 1328 checks/0 failed (full run), analysis 796/0, atom 12527/0, collider 3579/0, molecule 686/0, density 388/0, orbit 3560/0.
- `check_blackhole.py edgeon` by hand: 33 checks, 0 failed (0.106.1 full run: 2,246 of 1,024,000 pixels differed).
- `check.sh job`: quick 19/19 passed, ui_smoke 1/1 passed.

## Not done
- Item 8 (orbitAngMom, a < 0): this is not a bug. The signed-a Page–Thorne convention gives L > 0 for gas moving in +φ. A test now pins L = u_φ.
- Saturn profile: needs a μ0-dependent table remade for each Sun height. This is an architectural change. The size of the error is measured in saturn_profile.h and listed in ROADMAP.
- hfs l > 0 keeps the documented formula (no a_e, no Dirac p/d factors). It is now tested against that formula and listed in ROADMAP. Only 1s is shown.
- Hardware: pc_tests.ps1 on the owner's PC is needed for the shader changes (sfPiece, RJ, samplePot).

## References changed on purpose
- test_analysis 0.101.3 "modes": the calculated IR of a degenerate set is now the sum of its components, not degeneracy × the first one. A band's intensity is the sum over its states.
