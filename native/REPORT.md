# Report: native 0.111.0

## What changed
- Black Hole glare on the RX 9060 XT (2560 x 1369): 1.87 to 1.39 ms in normal views (-26 %), 5.11 to 4.37 ms in the widest (-14 %). The finest level reads its light straight from the source, the coarse levels halve with filtered reads, and the near blocks have their own loop. The GPU veil differs from the exact CPU one as before (worst 2.7e-5).
- Resizing: the lens, glare and exposure images keep their memory and grow with 25 % to spare. The images themselves are still made at the exact size, so no pass needed a sub-rectangle. `ui.resize_blackhole` 68-80 to 87-116 fps.
- Radeon: Kepler's equation for grains and rocks is solved in double precision (grains 0.612 to 0.0005 pixel, rocks 0.0058 to 0.0002). The lens's shadow edge is `precise`: `3c.bh.precision.27` 2.8e-5 to 2.2e-6 (limit 1e-5).
- Owner reports: the benchmark waits for the sharp picture of a spinning hole. The first flight to Saturn no longer freezes: the rings' start-up check runs when the Orbit Lab opens, with its CPU pictures on a thread, and the CPU draws coarser rings until the card takes over (frames of 280-430 ms before, none over 250 ms now). The Collider's GPU program is made when its lab opens, not in the middle of another lab (0.4 s after an update).
- `pc_tests.ps1`: new resize validation and resize memory checks. The smoke test samples a fixed grid and waits for the card programs. An empty frame still fails 8 of 8.

## Tests run
- The processor's tests: 21 of 21 passed (the shader check among them).
- Owner's PC (`docs/hardware/pc_0.111.0.md`): `bh` 59, `planets` 9, `validation` 6, `smoke` 8, 0 failed. `vk_cards` 904 of 905. Hard benchmark: `everything` 85 to 93 fps (1 % low 35 to 58), `extreme` 95 to 102 (41 to 56).
- By hand there: `smoke`, `vulkan`, the three helper parts, `sky`, `skyfull`, `coldlens`, rings: 0 failed. `precisioncard` fails one line and `spin` some click checks, in 0.110.3 too (next heading).

## Not done
- `vk_cards` "card fill on its own queue" still fails in about every second run (9-12 ms, limit 7.8). The test's CPU thread never stopped for more than 0.03 ms, so the delay is in the driver or the GPU. Limit kept. ROADMAP.
- Exposure 0.44 ms: 16 x 16 blocks were slower (0.72 ms), reverted. A spread term without its root gained nothing, reverted.
- The swapchain is still made again at each size (about 15 ms, the driver). `thick_spin` fell from 123 to 90 fps: 0.110.3 did not draw the glare there at all.
- `precisioncard` on the Radeon: the shader's double sine, cosine and exp are 1.7e-14 to 4.0e-14 off (limits 1e-15 and 4e-15), as in 0.110.3. Scripted clicks fail at random in a real window (`spin`, `collider`, both versions). GitHub's run covers them.
- Track 4 (resting picture in strips): ROADMAP. The owner's 255 fps 1 % low goal: ROADMAP, first Black Hole line.

## References changed on purpose
- Rock regression guard (`vk_rocks.inc`) 0.003606 to 0.0005, tighter. `check_shaders.py` lets the lens be GLSL 4.00 (`precise`).
