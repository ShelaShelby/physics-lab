# Real-hardware checks, 0.111.0, the owner's PC (12 Dec 2026)

A local Release build of 0.111.0 (outside the git tree) against 0.110.3 built the same way, in turn, on one day. Raw outputs: `pc_0.111.0_results.txt`, `bench_0.111.0.txt` (the 0.111.0 Hard run).
Device: as in `pc_0.110.0.md` (Radeon RX 9060 XT, driver 2.0.416, window 2560 x 1369, 255 Hz).
The `bh`, `vkcards` and benchmark runs were made before the last changes (when the programs of Saturn's rings and of the Collider are made), which touch no Black Hole code. `device,smoke`, `planets` and `validation` were run again after the rings' change, `smoke` once more on the final build.

## Glare and exposure, median ms on the GPU

| Pass | Widest view, 0.110.3 | 0.111.0 | Normal view, 0.110.3 | 0.111.0 |
|---|---|---|---|---|
| Light and spread per level | 1.096 | 0.603 | 0.182 | 0.057 |
| Coarse sums | 1.688 | 1.681 | 0.441 | 0.540 |
| Finest sum | 1.875 | 1.634 | 0.352 | 0.343 |
| Halving | 0.170 | 0.167 | 0.668 | 0.226 |
| Adding to the picture | 0.280 | 0.288 | in the total | in the total |
| **All glare passes** | **5.11** | **4.37 (-14 %)** | **1.87** | **1.39 (-26 %)** |
| Whole lens pass group | 10.95 | 10.25 | 8.40 | 7.82 |

The exposure pass is unchanged: 0.44 ms. Blocks of 16 x 16 in fewer passes took 0.72 ms and were not kept. A spread term without its square root gained nothing and was not kept.
Accuracy (`PL_BH_COMPARE=glare`, the GPU veil against `light.cpp` glareVeil): largest difference 4.5e-07 and 8.2e-07, relative 1.7e-05 and 2.7e-05, the same as 0.110.3.

## Resizing (`ui.resize_blackhole`)

| | 0.110.3 | 0.111.0 |
|---|---|---|
| Average | 68 to 80 fps | 87 to 116 fps |
| 1 % low | 15 to 20 fps | 15 to 23 fps |

What is left is the swapchain, made again by the driver at every size: 14 to 21 ms on average, the longest 43 to 101 ms. 0 validation errors over the resizes (`3g.validation.resize`).
Until 0.110.3 the exposure chain freed its memory at every size (1,135 allocations in one run of the new check during this job). `3g.resize.memory` now fails when there are as many allocations of 1 MB or more as window sizes.

## Hard benchmark (fps average, 1 % low)

| Scene | 0.110.3 | 0.111.0 |
|---|---|---|
| ui.resize_blackhole | 68.4, 20.0 | 105.3, 21.5 |
| blackhole.real_move | 122.1, 21.9 | 129.3, 29.3 |
| blackhole.everything | 85.3, 35.2 | 92.6, 58.0 |
| blackhole.extreme | 95.2, 40.9 | 102.0, 56.1 |
| blackhole.thick_spin | 123.4, 49.3 | 90.0, 53.6 |
| blackhole.dolly_spin | 116.3, 59.5 | 123.0, 60.7 |
| blackhole.circle_spin | 120.4, 67.1 | 126.7, 64.6 |
| blackhole.all_light | 149.2, 73.6 | 147.9, 76.2 |
| blackhole.retro_radii | 140.3, 80.4 | 153.0, 87.6 |

`thick_spin` is not slower like for like: 0.110.3 drew no glare in it (its glare passes took 0.000 ms, the CPU was still making the glare's tables). 0.111.0 draws it, about 4.3 ms.
The benchmark now waits for the sky pass's own picture before it counts. Until 0.110.3 the first run after an update counted about 5 s on the light paths' table (ragged shadow edge).

## Radeon differences

| Check | 0.110.3 | 0.111.0 | Limit |
|---|---|---|---|
| Comet grains, worst place (Encke) | 0.612 px | 0.0005 px | 0.01 |
| Rocks, worst place | 0.0058 px | 0.0002 px | 0.0005 (guard, was 0.0036) |
| `3c.bh.precision.27` | 2.8e-05 rad | 2.2e-06 rad | 1e-05 |
| `3b.smoke.orbit.draws`, 2560 x 1369 | 5.3 % | 9.9 % at 1280 x 800, 13.7 % at 2560 x 1369 | at least 8 % |

The smoke test counted points of a picture whose card programs were not all made yet, on a grid that grew with the window. It now waits for the programs and samples 224 x 160 places at any size. With the labs' picture switched off it fails 8 of 8 at both sizes.

### "card fill on its own queue"
It failed in 1 of 3, 3 of 6 and 1 of 1 runs: one frame batch of 8.8 to 12.5 ms among about 2,600 (limit 7.8 ms, mean 0.06 to 0.14 ms). The check now prints the longest time its own CPU thread did not run: never more than 0.03 ms. So the CPU does not cause it. The delay is in the driver or in how the GPU shares itself between its queues. The limit is unchanged.

## The freeze on the way to Saturn (owner's report)
`orbit.saturn_real_fast` after `atom.nucleon`, `PL_BENCH_SLOW=1` (frames over 250 ms):

| | 0.110.3 | 0.111.0 |
|---|---|---|
| Slow frames, warm-up | 279, 316 ms | none |
| Slow frames, counted | 343, 427 ms | none |
| 1 % low | 25 fps | 318 to 340 fps |

Cause: the rings' GPU program was made and checked only when the rings first showed. Until it was ready the CPU drew 700 bands of triangles close up (about 0.3 s a frame), and the check's five CPU pictures took one more frame.
Now the check runs when the Orbit Lab opens, its CPU pictures on a thread of their own. If the rings show before that, the CPU draws at most 70 bands with chords within half a pixel. The check's limits and its reference pictures are unchanged.

## The first start after an update (a driver cache that has never seen the app)
`blackhole.thick_spin` alone: the worst frames were the app making other labs' GPU programs in the middle of the scene (the Collider's 413 ms, the rings' 281 ms). Each is now made when its own lab opens: 1 % low 4.7 to 24.2 fps, worst frame 447 to 65 ms.

The striped strip at the right edge of the shadow in this view is light, not a fault: thinner and thinner images of the disc and the sky. The check `spin99under` (the same spin, distance and field of view) has 0 of 146,205 disc pixels more than 8 levels off the processor's picture.

## UI checks (Python, in real windows)

| Part | 0.111.0 |
|---|---|
| check_shell `smoke` | 20 checks, 0 failed (warm driver cache). With a cold one `orbit` and `atom` fail at frame 30 in both versions, pixel for pixel the same |
| check_shell `vulkan` | 13, 0 failed |
| check_shell `gpuhelper`, `gpuhelper_two`, `gpuhelper_bh` | 9, 5 and 7, 0 failed, with 25 times the frames (300 frames last 1.2 s here, too short for 17 helpers) |
| check_blackhole `sky`, `skyfull`, `coldlens` | 28, 38 and 6, 0 failed |
| check_blackhole `precisioncard` | 23, 1 failed: the shader's double functions, sin 3.8e-14, cos 4.0e-14 (limit 1e-15), exp 1.7e-14 (limit 4e-15). The same digits in 0.110.3 |
| check_blackhole `spin` | 26, 1 to 3 failed (0.110.3: 8): scripted clicks in a real window, where the mouse takes part |
| check_orbit_ui `rings` | 4, 0 failed |
