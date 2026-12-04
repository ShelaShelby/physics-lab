# Report: native 0.102.2

## What changed
- Atom Lab (`native/src/atom/alkali.h`, `alkali.cpp`, `atom_sim.cpp`): made `GraspLevel::maxBound` lazy via `graspMaxBound()` instead of computing it eagerly for every stored GRASP2018 level inside `graspLevels(Z)` (introduced in 0.101.3), and made `graspHas(Z)` check the embedded header without parsing all levels. Previously, opening any non-GRASP atom with `Electrons: All` (triggered by `response.atom_element` on Carbon) called `cloudsNotComputedText()` -> `levelJumps(1..118)` -> `graspLevels()`, which ran `hf::totalRadial()` on every level of all 10 level atoms and permanently populated ~450 MB of `hf::prep()` radial tables in CPU RAM.
- Black Hole Lab (`native/src/blackhole/blackhole_view.cpp`): `ensureEqPaperOnGpu()` now calls `generateEquationsPaper()` into a local `EqPaperImage` instead of `equationsPaper()`, freeing the 33.5 MB 4096 x 2048 RGBA CPU buffer right after GPU upload.
- Regression tests (`native/tests/test_atom.cpp`, `native/tests/test_eqpaper.cpp`): added `testGraspLazyBound01022()` verifying `cloudsNotComputedText()` leaves `GraspLevel::maxBound` lazy (`< 0`) and `graspMaxBound()` computes and caches a valid bound on demand, plus a check that `generateEquationsPaper()` does not populate `equationsPaperReady()`.
- Version & docs (`native/CMakeLists.txt`, `native/src/ui/changelog.cpp`): bumped to `0.102.2`.

## Tests run
- Baseline 0.102.1 warm-cache measurement on owner's PC (RX 9060 XT, 2560 x 1369, two back-to-back Hard-scenes runs in one session):
  - Run 1: start `ws=464.9 MB` (`priv=674.3 MB`); scenes peak `848.1 MB` (`ui.settings_over_blackhole`); `blackhole.equations` `+44.4 MB` (`759.5 -> 803.9 MB`); `response.atom_element` `+406.7 MB` (`817.7 -> 1,224.4 MB`, `priv 1,482.1 -> 1,878.0 MB`, permanent); Run 1 peak `1,296.9 MB`, end `1,271.2 MB`.
  - Run 2: started at `1,271.2 MB` (retained from Run 1); `blackhole.everything` + `ui.settings_over_blackhole` transient `+97 MB` on top -> Run 2 peak `1,376.0 MB` (`+79.1 MB`), end `1,281.8 MB`.
  - Isolated `response.atom_element` reproducer: `ws 479.7 -> 931.0 MB` (`+451.3 MB`) on frame 1 inside `shellFrame -> atomControls -> cloudsNotComputedText()`.
- `eqpaper_tests`: PASSED (0 failures, including check 6 for no static CPU retention).
- `atom_tests`: `testGraspLazyBound01022()` passed; full `atom_tests` and `PhysicsLab` compiled cleanly with VS 2026 Release.

## Not done
- Full post-fix 2-run Hard-scenes re-measurement and full `ctest` on this PC were cut short at the owner's request to push immediately; verify on the new release with `pc_tests.ps1 -Parts bench` and GitHub Actions (`Native Windows build` + `Native full tests`).

## References changed on purpose
- None.
