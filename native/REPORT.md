# 0.99.8: 360-degree camera, outer-rim opacity, shadow-edge seam, moving GPU glare, 255 Hz scaling, and CI fixes (30 Nov 2026)

## What changed
- 360-degree camera (`lab.h`/`lab.cpp`, `spin_card`, `blackhole_view.cpp`, `shell_blackhole.cpp`): pitch wraps over `[0, 2*pi)` while Boyer-Lindquist `camTheta(pitch)` stays in `[0.005, pi - 0.005]`, `dragTurn` flips yaw when `sin(pitch) < 0`, and `keepOutsideDisc` hops cleanly across the thick disc from `+h(R) + margin` to `-h(R) - margin` and back (DECISIONS.md 30 Nov 2026).
- Outer-rim wall opacity (`disc.cpp`, `kerr_closed.cpp`, `shaders.h`): `rootPiece`/`sfPiece` no longer secant-extrapolate past the rim wall jump; confirmed surface hits are validated against `[rIn, rOut]` and `h(R)` before clamping, and `kLensFS`/`kKerrFS`/`kKerrSkyFS` set `cov = 1` on `sHit` (plus `whole = sc == 1 && sOn[0]` skips `k = 1` behind `k = 0`).
- Close-up vertical shadow-edge seam (`shaders.h` `kKerrSkyFS`): nudged `|d34| < 1e-7 * (z^2 + 1)` when `d12 >= 0`, replaced `sub == 3` `rk` with the cancellation-free Brahmagupta-Fibonacci form, and guarded `timeInts` log/division denominators so rays along the prograde critical column never lose `o.kind` or produce NaN times.
- Steady GPU glare (`blackhole_view.cpp`): `glareReady_` stays true while moving when `glareCardOn()` is true (`kGlareRest` kept on CPU fallback only). Top-down spin 0.99, 3.4 % L_Edd (`dist=50, fov=45, pitch=0.05`) checked: no bug in `kGlareAddFS` or `glareVeil` (`peakL=0.27`, `lw=0.27`, `veilMid=0.0039`, `veilCorner=0.0152`; CIE 1999 scattering is physical).
- 255 Hz low-res cliff (`blackhole_view.cpp`): `lensFor` sets `L.frameBudgetMs = kSkySharpMs` (16.67 ms) instead of `500 / refreshHz` (1.96 ms at 255 Hz), preventing the sudden drop to 0.25 scale when `fullMs` exceeds 16.7 ms.
- 0.99.7 CI fixes (`main.cpp`, `atom_card_paths.cpp`, `check_blackhole.py`, `check_atom_chip.py`): `bhSettled` waits for `skyLensState() != 0 && != 1` (and `open`/`distance`/`light` use `PL_BH_SETTLE`); `AtomCardPaths::frame` no longer holds `gpuSliceGuard` while paused with a full cloud (fixing the `cardstark` deadlock that starved `VkGlow` under `PL_MOTION=on`); `atomSettled` also waits for `!gpuGuardBusy()`.

## Tests run
- `blackhole_tests` (`b0998` 6/6 + full suite), `atom_physics`, and all 16 other `quick` tests + `ui_smoke`: 100 % passed. `check_shaders.py`: 47/47 passed.
- `check_blackhole.py`: `open` (8/8), `distance` (7/7), `light` (7/7), `sky` (27/27, all 21 `toneCompare` cases including `spin99rim`, `spin99close`, `upside0`, `upside9` at `maxdiff=1`, `holes=0`, `stray=0`, `bleed=0`, plus `PLBHSKYAUTO` `scale=0.875`, `glaremove=1`), `edgeon` (33/33).
- `check_atom_chip.py cardstark`: 4/4 passed (`0 of 256000` pixels over 8 levels, `29072` lit).
- `skytime` (`1280x800, reps=5` on build machine vs 0.99.7 baseline): `spin` 940 ms (-42 %), `spingas` 1294 ms (-54 %), `thick` 1148 ms (-30 %), `thick30close` 1118 ms (-45 %), `thick30edge` 1205 ms (-44 %).

## Not done
- Real-hardware check on AMD Radeon RX 9060 XT (2560 x 1369, 255 Hz) for 360-degree camera feel, steady GPU glare while dragging, and smooth zooming; speeding up `kKerrSkyFS` toward 255 Hz is the next dedicated job.

## References changed on purpose
- `test_blackhole.cpp` (`testCameraMotion` pole drag/flick and `testCameraOutsideDisc094` Film/spin-0.9): updated 5 pre-0.99.8 pole-clamp and same-side camera assertions to match the 30 Nov 2026 360-degree camera decision (`DECISIONS.md`).
