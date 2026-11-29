# 0.98.1: benchporkchop stall, Data panel fits, Molecule Lab cloud and potential (29 Nov 2026)

## What changed
- Benchmark: a wait does not act while a porkchop grid left over from an earlier scene is still solved or its card steps run (celestialIdle, up to 60 s, counted as preparation). A capped wait prints what it waited for. PLBENCH-PREP names a left-over grid.
- fit.cpp: Levenberg-Marquardt takes only strictly lower steps. It is done only where More's scaled gradient is at most 1e-6, or the rms residual is at most 1e-10 of the model's values. Otherwise "stuck", ok = false.
- fit.cpp: modelBand uses exact derivatives (new modelGradient). x errors: the x step never reaches x <= 0. fitLinear and held fits size their buffers by np. scaledErrors writes the ratio with %.4g.
- Molecule cloud (mol_cloud.h and kMolDotsCS together): every dot r = 4.6, wt = 0.75 (the old formulas' means at near = 0.5). The 4x front-back weight and the 1.5x radius are gone.
- surfacePotColour and kSurfaceCS potColour: a non-finite potential is mid grey. blendVib and kSurfaceMakeCS potAt: a NaN end is left out (s = 0 gives the still value). Energy and dipole by the quadratic in double. Fixed-grid limit in density.cpp and the app's vibration caption.

## Tests run
- New checks failed on the 0.98.0 build: analysis_tests 6, density_tests 7 (plus 5 plain-waste lines from the reference change), molecule_tests 3. All pass now: analysis 730, density 386, molecule_logic 657 checks.
- The app's own vibrating potentials lose no value at s = 0 on either build. The NaN fault shows on a synthetic grid.
- `check.sh job`: 18 quick tests and ui_smoke passed.
- By hand: check_6b.py benchporkchop (2 checks) and check_molecule.py card (10), cardpic, cardpicbenzene, cardpiclight (2 each), cardsurface (9) passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.98.1 release (kMolDotsCS, kSurfaceCS and kSurfaceMakeCS changed).

## Not done
- The fixed-weight Fisher covariance with x errors was not adopted. York et al., Am. J. Phys. 72, 367 (2004) give the old covariance's errors (Pearson's data, and a new line with residuals of several sigma, both to 1e-5). Fixed weights differ by 0.5 % and 1.3 %. The York test is kept, and a new check prints both.
- The 15 s stall did not reproduce here (1 or 2 cores, LP_NUM_THREADS=1, a loaded core: 3-21 ms). The fix follows the code path. The cause is not confirmed: the porkchop grid's first full use (5.7 s here) stays open after orbit.porkchop. GitHub's ui-1 shard will show it.

## References changed on purpose
- test_density.cpp plain waste: the reference energy and dipole now use the quadratic in double (were the still energy and the dipole in float).
