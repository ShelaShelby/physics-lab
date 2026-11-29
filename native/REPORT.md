# 0.99.4: Atom Lab Slice 90 % outline to 6s on the GPU, Cloud 3D Glow without depth bias, the nucleus line for Dirac and Stark states (29 Nov 2026)

## What changed
- kOutlineDensityCS and render::OutlineDensity hold 6 Laguerre coefficients (uLagHi), every orbital the lab has (n - l <= 6). The Slice's GPU plane dropped two terms of 5s, 5p, 6s, 6p, 6d and drew a wrong contour. outlineReady's CPU fallback for them is gone: their 64^3 grid is on the GPU too.
- Cloud 3D Glow: one dot radius and weight at every depth (cloud_dots.h kGlow3DRadius 4.6, kGlow3DWeight 0.75), CPU paths and kCloudVS / kCloudGridVS, as the Molecule Lab since 0.98.1. A near dot was 4 x the weight and 9 x the flux of a far one. Perspective of the places is kept. The quick pass's reach is now the one radius.
- AtomLab::nucleusChance: the nucleus line follows the cloud's wave. Dirac kappa = -1, +1: dirac_cloud.h diracInsideShare (P^2 + Q^2 inside R, in s = r^(2 gamma + 1)). Parabolic m = 0: |psi(0)|^2 V. |kappa| > 1 and m != 0 say density 0.
- Stark: AtomLab::starkMu, the isotope's reduced mass (energies, slider top, Stark card). starkOk now takes H-1, H-2, H-3 (it was H-1 only, so a deuterium mass could not be used). psiPar clamps r + z at 0.
- buildNucleus Woods-Saxon trials reach 9 a + 1 fm past the farthest surface (atom_core.h wsSampleRmax: pole of a prolate shape, the neutrons' skin). 2 kPi replaces 6.2832. Dirac gap rows without the Lamb shift use diracEV (recoil included), in diracLevelRows and diracOnNote.

## Tests run
- New test_atom0994.inc (20 checks). On 0.99.3 (a shim for the three new names) 17 fail. The other 3 check what must stay (H-1 mass, H 1s, U 2p3/2 density 0). Now: atom_physics passes (12454 checks). U91+ 2p1/2 inside R: 7.967239e-7 (sampler's table 7.967240e-7). Stark (1, 0, 0): 3.336619e-16, = (1/n) |psi_2s(0)|^2 V. H n = 3 gap row 4.323 GHz (levels 4.32341, without recoil 4.32576).
- vk_compare_tests (lavapipe): 792 checks, 0 failed, 0 validation errors. 5s, 6s, 6p z grids and Slice planes: 0 cells over the bound, 0 segments apart.
- `check.sh job`: 18 quick tests and ui_smoke passed.
- Hardware: run pc_tests.ps1 on the 0.99.4 release (kOutlineDensityCS, kCloudVS and kCloudGridVS changed: the benchmark's atom glow and slice scenes).

## Not done
- nuclearMassMe takes B/A from kBeaLines in whole keV: the deuteron 1112 keV against AME2020's 1112.2831 keV (ame.h), so its mass is 0.57 keV high and mu(D) 8.2e-11 high against CODATA 2022 m_d / m_e = 3670.482967655. The test allows that bound (1.5e-10). In ROADMAP.
- The Dirac share uses the point-nucleus wave. The finite nucleus changes the wave inside it (said in the app's line).

## References changed on purpose
- test_atom.cpp "Glow core" and vk_cards.inc's two Glow grid references (kCloudGridVS's formulas): r = 4.6, wt = 0.75 at every depth, the new rule.
- test_outline_norm.inc descDensity sums all 6 coefficients (it summed 4).
