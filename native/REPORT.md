# 0.99.9: Black Hole Lab: dotted loop, moving-gas steps, 0.99.8 full-test failures (30 Nov 2026)

## What changed
- Dotted loop (cause): in case (3) the moving gas's I+ of r+ uses Pi(n) with n = alpha^2 / (alpha^2 - 1). On a curve across the front disc alpha passes infinity. In single precision n rounds to 1, Pi past pi/2 needs the complete Pi(1 | m) and gave NaN. These pixels kept the still disc's light: bright dots. Fix: `ellFP` (shaders.h) and new `ellPiangNc` (elliptic.cpp, used by kerr_closed.cpp R1) read n > 1 from nc = 1 - n < 0, take n - 1 as -nc, and take the log term as 2 atanh(y) by its series for |y| < 1/8. The CPU had the same failure in double, on a curve far thinner than a pixel.
- Moving-gas steps (cause): while only the gas moved, vk_blackhole.cpp `glarePump` made a new glare veil at most every 0.25 s. At 255 Hz the glow stepped 4 times a second. The GPU veil is made in the frame's own batch, so it is now made every frame (`veilCard_`). The 0.25 s limit stays on the CPU read-back path.
- Measured, no other cause: at the top rate (1e7, 0.325 M a frame at 100 billion Suns) across T = 64 and 128 the frame change is 0.4 to 1.1 levels, with no step at the epoch. Still pictures at T = 63.995 and 64.005 differ by 0.08 levels mean (0.04 per 0.005 M inside an epoch). The card's white stayed 156.998. `kLife`, `kStreakC` and the CIE glare are unchanged.
- White flash (cause): 0.99.8 kept the GPU glare on while the async picture was behind. Frame 23 showed M87*'s +12-stop picture with its veil (73.9 % white). Now the glare stays on over a behind picture only when the camera alone differs (`shownCameraOnly_`). Frame 23 is 24.1 % white, the old picture alone, as before 0.99.8.
- CI: `part_spin`, the disc on/off and feed/outer runs and `alllight` wait with `PL_BH_SETTLE`. `ui_blackhole` is split: `ui_blackhole_disc` (gasrow, edgeon, precision) runs in the ui-2 shard. `ui_orbit_card` flyby's 300 s: runner speed alone (ui-1's groups 15 to 41 % slower than in the 0.99.6 run; flyby passed in 0.99.6 and 0.99.7; no Orbit Lab change since).

## Tests run
- `blackhole_tests` 1292/1292 (new `b0999` 4/4; with 0.99.8's elliptic.cpp and kerr_closed.cpp 2 of them fail: Pi worst 1, the loop ray's t -inf). `testSpinSurface095` new view "3.4 % grazing": 1809 of 1810 within 0.5 px.
- `check.sh job`: 18 quick tests and ui_smoke passed. `check_shaders.py`: 47/47.
- PL_BH_COMPARE=sky: PLBHSKYMATH pi 4.28e-07 with n = 1 + 1e-6 and 1 + 1e-9 added (0.99.8 shader: 1.0). toneCompare `spin99gasclose`: untimed 0 (0.99.8 shader: 3).
- New gasrow check: a veil every frame while the gas moves, 110 frames at 320 x 200 (0.99.8: 69 frames without one).
- check_blackhole.py by hand: sky 27/27, skyfull 40/40, whiteout 4/4, spin 19/19, open 8/8, distance 7/7, light 7/7, edgeon 33/33, disc 30/30 (174 s, settled runs now started in parallel), alllight 6/6, gasrow 14/14, precision 79/79.
- `skytime` (1280 x 800, reps 5, fastest) against 0.99.8's shader: spin -6 %, spingas -1.7 %, thick -0.2 %, thick30close +2.8 %, thick30edge +1.1 % (noise; limit 5 %).

## Not done
- Real-hardware check on the RX 9060 XT (pc_tests.ps1): the loop's view and the moving gas at 255 Hz. The build machine's frames are slower than 0.25 s at full size, so the step showed only at 320 x 200.
- The full suite on GitHub runs after the push (its link is in the final message).

## References changed on purpose
- None. New checks only: toneCompare `spots` (strict cases) and `untimed` (gas cases), case `spin99gasclose`, PLBHSKYMATH's n just above 1, gasrow's veil check.
