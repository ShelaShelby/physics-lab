## What changed
- Orbit Lab now has a Gravity Sandbox with five starting scenes, a launch bar, live editing and a separate camera and clock.
- Double precision Vulkan gravity checks itself against C++ before use. The CPU takes over when needed. Close passes shorten the step.
- Inelastic impacts produce trails, flashes, debris or black hole ripples. Reduced motion uses quiet markers.
- Added the moving Core benchmark orbit.sandbox_chaos and saved the Figure 1 source in physics-lab-sources.

## Tests run
- The new test failed first on the missing header. sandbox_tests then passed, including the flyby, mergers and Figure-8 period.
- orbit_tests, nbody_tests and jpl_tests passed. The source check verified 967 files and 156 extracts.
- check_orbit_ui.py sandbox passed all four checks on Mesa Vulkan. No validation errors.
- Both paused systems kept their picture keys across Sandbox visits. Tested Space and the CPU fallback.
- check.sh job reached the time limit on two CPU cores. ui_smoke passed separately. Font coverage passed after installing Linux fallback fonts.
- All 20 quick checks passed across the runs. Atom and Black Hole timed out under parallel load, then passed separately with 12,711 and 1,689 checks. The earlier N-body run passed 75 checks.

## Not done
- Run native/tools/pc_tests.ps1 on the owner's Windows PC for the new scene and real driver timing. Linux used software Vulkan.
- The 64-body limit and step budget keep frames bounded. Prediction freezes the other bodies. Debris and waves are visual.
- Stopped the combined build and regression command and the first full build at the time limit on two CPU cores. Finished in smaller runs.

## References changed on purpose
- Updated the exact benchmark order, counts and planned duration in test_app.cpp for one extra Core scene. No physics tolerances changed.
