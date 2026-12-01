# Report: native 0.101.0

## What changed
- Added the Black Hole Lab's "Equations paper" visual skin (`equations_paper.h/.cpp`, `shaders.h`, `vk_blackhole.cpp`, `shell_blackhole.cpp`): lazily generates a seamless 4096×2048 warm matte paper map (`~250 ms`, zero startup cost) covered in the 18 verified equations the lab uses, with `1/cos(lat)` compensation and clean polar caps.
- Bent the paper through the exact same GPU light-path calculation (`kLensFS`, `kKerrFS`, `kKerrSkyFS`) and CPU reference, with a 1-click bottom-bar toggle (`Equations paper`), `More settings › Sky: Equations`, monochrome black-ink disc wash (`glare` off), and `Most realistic` resetting back to `Our sky`.
- Added `blackhole.equations` to the benchmark Hard list (now 20 Hard scenes, 75 All scenes).
- Fixed the spin-0 moving-gas toggle bug (`blackhole_view.h/.cpp`): added `gasMoving`, `gasClump`, `gasPattern`, `gasClumpR`, and `eqPaper` to `BlackHoleView::Key` so toggling Streaks and clump updates immediately in async mode.
- Fixed the 1-pixel `spin99under` lavapipe hole (`shaders.h` `kKerrSkyTracePart`): added the exact closed-form `E/F` antiderivative when `r4` lands within `1e-3 * r43` of `r_-` (or `r_+`), eliminating the `1/r4_^2` NaN (`0 holes`, `maxdiff=1`).

## Tests run
- `check_shaders.py`: 47 shaders, 0 failed (5-loop and `oneloop`).
- `blackhole_tests`: 1,279 checks, 0 failed; `app_tests`: 202,623 checks, 0 failed; all remaining `check.sh job` quick tests + `ui_smoke`: 100 % passed.
- `check_blackhole.py` parts: `eqpaper` (15/15; GPU-vs-CPU 0.008–0.051 % over 8 levels), `gasrow` (14/14, incl. async spin-0 toggle), `open` (8/8), `light` (7/7), `realest` (2/2), `settings` (4/4), `sky` (27/27), `skyfull` (36/36, `spin99under` 0 holes), `gasglare` (1/1).

## Not done
- Real-hardware checks: owner should inspect the Equations paper skin (with and without the gas disc, Bending ON/OFF) on his PC and run a benchmark if he wants `blackhole.equations` measured on his RX 9060 XT.

## References changed on purpose
- `app::kBenchHardScenes` / `kBenchAllScenes` updated from 19 / 74 to 20 / 75 for the new Hard scene `blackhole.equations` (`test_app.cpp`).
