# Report: native 0.129.1

## What changed
- Black Hole Lab (`render/shaders.h` `kGlareSumPart`): replaced the 12-division Lagrange interpolation loop with the exact closed-form equispaced quadratic weights `w(z) = (0.5 z(z-1), 1 - z^2, 0.5 z(z+1))`, using exact constant `z` for complete interior parent blocks and the exact `spanOf` form for partial edge blocks.
- Black Hole Lab (`kGlareSumPart`): deferred `dirAt(px, py)` behind the `5 x 5` parent light mask and returned immediately when `anyLit == 0` (skipping `dirAt`, the far loop, and the finest `5 x 5` near loop where all surrounding parent blocks are dark). Zero extra VRAM; RGA `gfx1200` VGPRs dropped 44 -> 41 (fine) and 46 -> 44 (coarse, SGPRs 50 -> 46, 0 scratch).
- Tested and discarded A1-A (`texelFetch(uD, q, 0)` in `glarefine_frag`): reading the 56 MB `RGBA32F` `uD` texture was `+0.012 ms` slower than deferred `dirAt` on the RX 9060 XT (`1.633` vs `1.621 ms`). Rejected A1-C (coarse target direction texture, ~33.7 MB VRAM) on the same bandwidth and dynamic-projection grounds.
- Added glare A1 regression tests (`testGlareA101291` in `test_blackhole.cpp`, `vkGlareA101291` in `vk_cards.inc`) covering interior/partial weights, odd sizes, off-centre projections, varied FOVs/block sizes, light distributions, projection invalidation, and dynamic light updates. Updated `VERSION` to 0.129.1, `changelog.cpp`, `ROADMAP.md`, and `native/docs/hardware/pc_0.129.1.md`.

## Tests run
- `blackhole_tests`: 1681 checks, 0 failed. `check_shaders.py`: 53 shaders, 0 failed.
- `vk_compare_tests` (`vulkanTwins:blackhole,lensExposure,vkSkyCache0127`, `PL_VK_VALIDATION=1`): 64 checks, 0 failed, 0 validation errors. Live validation benchmark (`bh.kerr_spin_orbit`, `bh.kerr_horizon_360`): 0 validation errors.
- `PL_BH_COMPARE=glare`: `320x200 b4` diff `4.51e-07`, rel `1.73e-05`; `400x250 b2` diff `8.15e-07`, rel `2.68e-05` (exact match to 0.129.0).
- RX 9060 XT (`2560 x 1369`, 3 alternating pairs, `pc_0.129.1.md`): `glareSum0` 1.682 -> 1.621 ms (-3.6 %), `glareSumCoarse` 1.679 -> 1.660 ms (-1.1 %); `bh.kerr_horizon_360` avg 184.15 -> 185.33 fps (calibrated 184.28 -> 185.98), glare 4.34 -> 4.29 ms; `bh.kerr_spin_orbit` avg 93.37 -> 93.60 fps, glare 4.57 -> 4.51 ms. No regressions in secondary or control scenes.

## Not done
- 255 FPS is not reached (sky pass and remaining glare loop work remain for future jobs: A2 child masks, Kerr specialization, frame pacing).
- Retrograde inner disc 58 dark pixels (out of scope for this job; unchanged).
- Full GitHub UI suite runs after push (`Native full tests`).

## References changed on purpose
- None.
