# Report: native 0.101.3

## What changed
- Atom Lab: the aligned GRASP2018 Slice keeps a dot with odds w / M, one bound M for every radius (`GraspLevel::maxBound`), not w / B(r). The outer shell was too faint against the round core.
- Atom Lab: a many-electron jump keeps the camera on `manyExtM()` (no `orbitals()` read with a level index). One electron in Fixed scale uses `fitSizeOne` in `tick()`, as `sizeM()` does.
- Atom Lab: a Dirac cloud's photon pattern is the E1 pattern of |l j m=+j> summed over the final m' (3j odds; round state isotropic), not the cubic-harmonic dipole. The outline uses it too.
- Molecule Lab and Data panel: `rotLevels` no longer stops at a forbidden level (CO2, O2). `partitionRel` ends on an underflowed allowed level. `mostPopulated` and `lines` make the sum once. Calculated IR of a degenerate set is the whole band, in the table and in the readout.
- Data panel: the power-law band is the exact sigma_A |x|^n at x <= 0 with a held exponent. A free exponent there is NaN, not 0.

## Tests run
- `rotation_tests` 670 checks, 0 failed. `analysis_tests` 766, 0 failed. Both new groups fail on 0.101.2 (checked by restoring the old sources).
- `atom_tests` 12491 checks, 0 failed. The new Slice test fails with the old bound (checked).
- `check.sh job` (quick + ui_smoke) and the full app build: NOT run. The owner asked to push now (usage limit). The unit binaries above were built and run.

## Not done
- "Outer electron alone" in the GRASP Slice still uses the whole atom's D_k / D_0. Valence-only multipoles are not stored and need a new GRASP run. The app text says so. ROADMAP.md has the item.
- `pc_tests.ps1` hardware checks not run (no hardware change).

## References changed on purpose
- `test_atom0910.inc`: the 0.97.3 dot hash of Na 3d changed from 14949517572887258205 to 16447779745672500683, because the Slice sampling bound changed. Mg level 1 (J = 0, round) is unchanged.
