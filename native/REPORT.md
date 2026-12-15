## What changed
- Gravity Sandbox is removed: its code, compute shader, UI, presets, test presets, settings use, About text, README line and data folder. The private sources repo is untouched.
- The Orbit Lab offers the Solar System and Alpha Centauri again. Orbit view, camera, shaders and panel code are back to 0.129.1, except the Moon and Europa picture fix.
- The benchmark lost two Core scenes (orbit.sandbox_chaos, orbit.sandbox_saturn): 22 Core and 7 Extended scenes again. No wait was added by 0.130, so none was removed.
- Cancelled Parts 2 and 3 are out of ROADMAP.md. DECISIONS.md marks the earlier build decision superseded. VERSION is 0.131.0.
- A settings file saved by 0.130.x opens in the Solar System. Settings never stored the Sandbox switch (the file keeps the Solar System state).

## Tests run
- Before: screenshots of eight Orbit presets on 0.130.1, Alpha Centauri included (PL_PICTURE_ONLY, no MSAA). After: Alpha Centauri, comet tails, Earth eclipse and Sun surface match byte for byte.
- Flyby, heaviest, Neptune stars and Saturn vary between two 0.130.1 runs by 1 pixel over 8 levels. Flyby, Neptune and Saturn vary by no more over the removal.
- Heaviest differs from 0.130.1 by 194 pixels: the axes gizmo. Its place follows the toolbar layout, so it is back where 0.129.1 had it. Nothing else changed.
- check.sh job passed: 19 quick tests and ui_smoke. check_orbit_ui.py planets passed 36 checks, Moon and Europa included.
- A 0.130.1 settings file, also with a Sandbox key added by hand, starts the app in the Orbit Lab. It draws and exits with code 0.
- check_sources.py skipped: the private sources checkout is not attached.

## Not done
- No PC run. The removal needs no hardware check. The benchmark list changes on the owner's PC next run.
- The word "Sandbox" is still in changelog.cpp history, DECISIONS.md and this report.

## References changed on purpose
- test_app.cpp benchmark roster: back to 22 Core scenes, 29 scenes in total and their planned durations.
- 0.130.1's Moon and Europa comparison (PL_PICTURE_ONLY), its 1 % / 8-level limit and its TESTS.md text are kept.
