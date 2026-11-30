# 0.99.6: the fly-by's CPU rings back to their speed, the flyby check under its time limit (30 Nov 2026)

## What changed
- ring_draw.h ringTriangles: the angular steps are chosen per block of 1/128 of the circle, by ringSegments' sagitta rule (0.05 pixel) with the block's own nearest depth (a lower bound of w over the block).
- 0.99.3 took the nearest point of the whole circle. In the fly-by every band then got 4096 steps, also on its far side, and lavapipe drew about 30 times the triangles needed. A block's steps are a subset of the finest grid, so the block that holds the nearest point has the same steps as before.
- check_orbit_ui.py flyby: the counted time ends at 1.6 s (was 2.0). The compared picture is the one at 1.5 s. The 25 frames after it were not used.
- 0.99.5 (pushed before): Data panel analytic Jacobian and the Molecule Lab fixes. Its Windows run and release are green.

## Tests run
- GitHub full tests of 0.99.5 (run 46325457556): ui_orbit_card failed (rings and flyby stopped at 300 s). ui_blackhole was stopped at 900 s, though each of its parts passed. Every test on that runner took 1.6 to 1.7 times as long as in the 0.99.4 run.
- Local flyby: 468 s before, 127 s now. The CPU half went from 326 s to 113 s. Card against CPU: 424 of 1,024,000 pixels over 8 levels (0.04 %, limit 1 %).
- ui_orbit_card (with the new rings, before the 1.6 s change): 9 of 9 parts passed in 585 s. rings 114 s, flyby 192 s.
- `check.sh job`: 18 quick tests and ui_smoke passed.

## Not done
- ui_blackhole: not changed. It passed in 576 s in the 0.99.4 run and was stopped at 900 s only on the slow runner. If it fails again on a normal runner it becomes a job (split the group or shorten its parts).

## References changed on purpose
- None. The flyby check compares the same moment (1.5 s) with the same limit (1 %).
