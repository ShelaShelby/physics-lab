# Report: native 0.116.0

## What changed
- Atom Lab: the Simple quark style is removed (the owner, 13 Dec 2026). atom_view.cpp loses `seaRnd`, `quarkPts`, `classic`, the u/d letters, `lineBlob` and every `qstyle` branch. `rnd` stays because the Accurate dots use it.
- `AtomParams::qstyle` is gone from the lab, the settings file, the state dump and the Most realistic list. `validChoice("qstyle")` accepts only Accurate. `migrateChoice("qstyle", any)` gives Accurate. `setParam("qstyle", …)` changes nothing, so old saved files and scripts still load.
- The Quark style row and its made-up caption are gone. Nucleon detail now reads "+ Gluons (grey dots)" and "+ Sea (quark-antiquark pairs, rings)". `kFluxTubeRadiusFm` and `pkSeaDownShare` are removed.
- Texts: the Simple hint, More info line and Learn sentence are removed. The Accurate hint now also says the spread is extrapolated where the scattering data stop. About marks Bissey 2007 and Suganuma/Baker as used only by the removed style. Also updated: docs/QUARKS.md, PLAN_REVIEW.md, DECISIONS, ROADMAP and changelog.
- GPU: no shader changed. The Accurate dots are drawn the same way as before.

## Tests run
- Written first. On 0.115.0 `testStyleChoices` (test_qcd043.inc) failed 5 checks: Simple was valid, the migrations, madeUpValue, setting qstyle changed the texts, and the texts named the balls. On 0.116.0: atom_tests 12,600 checks, 0 failed. app_tests 202,723 checks, 0 failed.
- `check.sh job`: quick 19 of 19 passed. ui_smoke 1 of 1 passed. check_sources: ok.
- ui_atom (check_atom_chip, check_atom_toolbar, check_022 honest) was run by hand: passed in 255 s.
- Pictures from 0.115.0 and 0.116.0 compared on Mesa, frame 130, fixed step: one nucleon (bench scene 3), lawrencium at full zoom, U-238 nucleus. 0 pixels differ by more than 8 levels in any of them (limit 1 %).
- A start with `PL_ATOM_SET=qstyle=Simple` loads and shows no Quark style row. Its state line has no qstyle.

## Not done
- Hardware check: no new drawing and no new bench scene. pc_tests.ps1 is not needed for this job.
- Shader blob kind 8 (line) has no user now. It stays in the shader.

## References changed on purpose
- test_qcd043 `testStyleChoices`: rewritten for one style. Removed: the "Classic -> Simple" migration and "Simple: a model for learning". test_qcd042 `testQuarkWords`: the Simple-only checks are removed (lattice shapes, its quark size and strange words). `labWords` takes no style.
- test_qcd045: `kFluxTubeRadiusFm`, the Simple sea's `pkSeaDownShare` and finding 2's "bubble" check are removed. The d-bar/u-bar 1.2-1.3 check now reads pkShare directly.
- test_atom `testMadeUp086`: two made-up pictures (Orbit, Nucleons), not three. test_app: the realistic list has 15 Atom rows (was 16). The qstyle comparisons are gone. The bench settings text is checked for "quark style Accurate".
