# Report: native 0.101.4

## What changed
- Black Hole Lab (`kerr_closed.cpp`, `shaders.h` `kKerrSkyTracePart`): fixed `Polar::poles()` and GPU `npol` so vortical (`eta < 0`) `lambda == 0` rays use pole offset `pi/2` (where `sin^2(Upsilon) == 1` and `|cos theta| == 1`), not `0` (equatorial turning point).
- Black Hole Lab (`kerr_closed.cpp`, `shaders.h` `kKerrSkyTracePart`): replaced vortical `nc = (1 - up) / (1 - um)` with cancellation-free `lam^2 / (a^2 (1 - um)^2)` so `noG` is exact at `lambda == 0` and small `|lambda|` keeps full precision.
- Black Hole Lab (`kerr_closed.cpp`, `shaders.h` `kKerrSkyTracePart`): added the exact closed-form hyperbolic `sech` polar branch (Gralla & Lupsasca 2020a Sec. III.C) for off-equatorial `eta == 0` separatrix rays (`cos(theta_c) != 0`, `A > 0`) on both CPU and GPU, outside the 5-way split loop (`kKerrSkyFS` inlined SPIR-V +1.7 KB). Equatorial `eta == 0` and `B == 0` principal null rays stay constant-theta.
- Black Hole Lab (`spin.cpp`, `spin_card.cpp`, `shaders.h` `kKerrTableCS`): guarded `trappedB()`, `fromHorizonPos()`, `cardParams()`, and GPU `fromHorizon()` at `a == 0` so `Pa[16..17]` (`B1, B2`) are finite `+-sqrt(27)` and Schwarzschild shadow edges match `asin(sqrt(27) sqrt(1 - 2/r) / r)`.

## Tests run
- `test_blackhole.cpp` `fix01014` (6 checks): 5 failed on 0.101.3 (Bugs #13, #14, #15), 6 passed (0 failed) after fixes.
- `check_shaders.py`: 47 shaders, 0 errors, 0 warnings (`kKerrSkyFS` 209,464 / 205,472 bytes plain/inlined).
- `check.sh job`: 17 of 18 `quick` tests passed via `ctest`; `blackhole_tests` ran past `testSpinSurface095` with 0 failures before the 10-minute command timeout on 2 cores, and all remaining groups (`fix0982`, `fix0991`, `fix01014`, `b0990`, `b0998`, `b0999`) passed (0 failed). `ui_smoke`: passed (104.2 s).
- `vk_compare_tests` (`vulkanTwins:blackhole`, lavapipe + validation): 24 checks, 0 failed, 0 validation errors (including new spin-0 `cardParams` and `cardEdges` checks).
- `check_blackhole.py` `sky`: 27 checks, 0 failed (every CPU-vs-GPU tone/picture view well under 1 % over 8 levels).

## Not done
- `pc_tests.ps1` hardware check on the owner's PC: recommended to confirm `kKerrSkyFS` register count and frame time on RX 9060 XT after the small (+1.7 KB) post-loop separatrix addition.

## References changed on purpose
- None.
