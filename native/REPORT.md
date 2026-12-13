# Report: native 0.113.0

## What changed
- Black Hole clock box: three rows, always. "Outside gravity (∞)" (r → ∞, Boyer-Lindquist t; was "Far away"), "On the clump" / "On the gas" with its orbit radius, and "Your clock" with the camera's distance. Each row has its rate against the far clock (e.g. 0.577× at 3 GM/c², spin 0). The camera row is no longer hidden within 1 %.
- New setting `gasPaceCam` (saved as `gaspace=far|you`; a file without it: far). Control "Time paced by: Outside gravity (∞) / Your clock" under the moving gas. The paced clock's row is bold.
- `gasTickClocks`: paced by your clock, dCam = dt gasRateOf, dFar = dCam / alpha, dClump = dFar qc, T += dFar / (GM/c³). Paced by the far clock: unchanged. The Equations paper's clock alone keeps the far pace. `gasTick` and `PL_BH_GAST` unchanged.
- `camRateOf`: the camera's alpha with a floor `kCamRateFloor` = 0.25. The smallest alpha in reach is (1 − 2/2.2)^1/2 = 0.3015 (spin 0, any theta; a larger spin gives a larger alpha at kDistMin, scanned 0 to 0.99, pole to equator). So 1/alpha is at most 3.32 and the floor never binds in reach.
- Tooltip, More settings caption and the guide (Moving gas) say where each clock is, both pacing modes, and the limits: a held camera (a FIDO round a spinning hole), not falling or orbiting; gas on circular orbits in the disc's plane. Changelog entry, VERSION 0.113.0.

## Tests run
- New `testClockPacing0113` (written first; it did not compile on 0.112.0: no `gasPaceCam`, `camRateOf`, `kCamRateFloor`): exact ratios in both modes, monotone speed-up / slow-down over 1000 to 2.2 GM/c², the closest zoom at spin 0 to 0.99 and pole to equator (finite, alpha min = (1 − 2/2.2)^1/2 to 1e-12), settings round trip. `blackhole_tests`: 1608 checks, 0 failed.
- `check_blackhole.py gasrow` with PL_VK_VALIDATION=1: 18 checks, 0 failed. New check 5: the click on Your clock paces by it, qa = 3^-1/2 and qc = (5/8)^1/2 at spin 0, cam = far × qa, the labels drawn, the box clear of the controls and top bar at 880 x 560.
- `check.sh job`: quick 19 of 19, ui_smoke 1 of 1 passed (7.4 min).
- Screenshots by hand at 880 x 560 and 2560 x 1369: the box is 361 x 100 px at top left, clear of the controls.

## Not done
- No benchmark scene: the change is text in the existing box, no new drawing. No shader changes. No owner's PC run needed beyond the usual release checks.

## References changed on purpose
- None. The `bhgas` audit note keeps its fields (`camshown` is now always 1) and adds `pace` and `dist`.
