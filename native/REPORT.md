# Report: native 0.108.0

## What changed
- Lab times in detector.cpp: Track t0 (0, or the parent's decay time) and t1 = t0 + length / (beta c) with beta = p / E. Hit::t, Deposit::t (= its track's t1) and Reco::tEnd. Pure helpers flightS and flightPath give a track's drawn part at any lab time.
- 3D view is a pinhole camera (lab.cpp Projection). The eye sits at kCamDist = 3 x kSceneR (26.7 m) and zoom narrows the field of view. Every detector point stays at least 2/3 kCamDist in front of the eye at any zoom (1 to 2000 x) and angle. Points farther out are clamped at 0.05 kCamDist, so nothing is turned over and nothing is NaN. End-on stays orthographic.
- collider_view.cpp: one far-to-near sorted list of lit back walls (Lambert, one light fixed to the camera), cut faces, tracker staves and rings, track pieces (depth cue 0.45 to 1), 3D towers (depositTower, picked on their axis) and hits. Colours are the theme's and the lab's own. Monochrome greys them as before.
- Collide plays the flight: bunches at z = -/+ c|t| for 0.35 s, a flash at t = 0, then the lab clock runs 0 to tEnd in 1.2 s. Bottom bar: Replay. Controls › Collision replay has a nanosecond readout and a scrubber. Reduce motion shows the whole event. Limits are in Controls, Model limits and the guide.
- main.cpp: the Collider picture is kept (Renderer2D::keepLast) while its key is unchanged, so a finished flight costs no redraws. The bench scene collider.orbit (same id) now draws the shaded detector and towers with the whole event.

## Tests run
- Before (0.107.4 sources, new test_collider.cpp): collider_tests does not compile, 62 errors (no t0, t1, scaleAt, Tower, flight API).
- After: collider_tests 3624 checks, 0 failed (27 new 0.108.0 checks: causality, child t0 = parent t1 exactly, worst |t1 - t0 - L / (beta c)| 6.6e-24 s, photon at c, K+ from the phi beta 0.249, hits and deposits, flight path, camera at zoom 1 to 2000 x, 3D picking, Replay and Reduce motion).
- check_shell.py collider by hand: 19 checks, 0 failed (26 s). The new co_flight start has the validation layers on: 0 errors.
- check.sh job: first run, app_settings failed (my longer collider.orbit text was over 420 characters; shortened). Re-run: quick 19 of 19 passed, ui_smoke passed (18 s).
- Frames looked at by hand: 3D dark, mid-flight, end-on, light, monochrome, zoom 2000 x on a tau decay. All had 0 validation errors.

## Not done
- No owner's PC run yet. A pc_tests.ps1 run on the new release is recommended to confirm 255 Hz on collider.orbit (the benchmark was not run on the build machine).
- The 3D sort runs on the CPU each frame the view moves (ROADMAP).

## References changed on purpose
- None. The old checks all pass unchanged. The 3D view's direction check still holds because the depth is the same z2.
