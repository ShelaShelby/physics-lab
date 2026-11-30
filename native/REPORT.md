# 0.100.1: Black Hole Lab: fixes for 0.100.0's GitHub full-test failures (30 Nov 2026)

## What changed
- Full tests of 0.100.0 (run 46503575197) failed in three places: gasrow stopped at its 300 s part limit, and ui_molecule_card and ui_orbit_card hit 900 s. edgeon and precision also ran slower than in 0.99.9 (234 / 247 s against 166 / 187 s).
- A CPU Vulkan device (lavapipe) now gets the sky shader with its one loop over the sets, as in 0.99.9 (VARIANT oneloop in cmake/extract_glsl.cmake, r2d_sky1loop.h; vk_blackhole.cpp codeOf picks it when the device type is VK_PHYSICAL_DEVICE_TYPE_CPU). The five-loop SPIR-V is twice the size (400 KB) and only pays off on a real GPU.
- The glare check moved out of part gasrow into its own part gasglare (ui_blackhole) with a 240 s cap (PL_EXIT_AFTER_SECONDS). The check line is unchanged: `dg == 1 and dt > 0` for at least 20 frames after the third veil.
- The 0.100.0 real-hardware results stay in native/docs/hardware/pc_0.100.0.md and bench_0.100.0.txt.

## Tests run
- Local Windows build (MSVC 14.52, Release): ctest -E vk_cards 19/19 passed. check_shaders.py: 47 shaders, 0 failed. Both sky variants compile with glslang.
- skytime at 2560 x 1369 on the RX 9060 XT (the GPU still gets the five loops): spin 5.51, spingas 7.30, thick 6.69, thick30close 6.41, thick30edge 6.96 ms (0.100.0: 5.46 / 7.25 / 6.59 / 6.33 / 6.91).
- gasglare's run by hand on Windows (own settings file): PASS, 59 of 59 frames with a new veil, from frame 40.

## Not done
- The one-loop path on lavapipe is checked only by the GitHub full suite after the push. No CPU Vulkan driver on this PC.
- Whether the two card timeouts came from the larger SPIR-V on lavapipe is not proven. The full suite after the push shows it.
- check.sh job and the Linux UI scripts: not run on this Windows PC (they write to the owner's settings).

## References changed on purpose
- None. No limit or expected value changed.
