# 0.97.2: benchmark, threading, memory and CI speedup fixes (28 Nov 2026)

## What changed
- Benchmark: set `D.benchDraw = true` in `dataBenchShow` (`ui/data_panel.cpp`) so `ui.data_plot` draws the Data panel during the benchmark instead of measuring behind a hidden panel; removed the fixed line from `ROADMAP.md`.
- Orbit Lab: replaced chained `std::async` threads in `NBodyClock::topUp` (`orbit/nbody.h`, `orbit/nbody.cpp`) with a single background `PrefetchWorker` thread and FIFO queue that cancels stale stretches cleanly on direction change or destruction.
- Black Hole Lab: replaced the leaked 4,096-slot raw-pointer array in `returnFluxStore` (`blackhole/returning.cpp`) with a mutex-guarded `std::deque<ReturnFlux>` and `std::map<double, const ReturnFlux*>` (pointer-stable, uncapped, freed at exit).
- Shaders: added `("kCompositeVS", "kGlareLevelFS")` and `("kCompositeVS", "kGlareSumFS")` to `PAIRS` in `tests/check_shaders.py` so both glare shaders are interface-linked.
- CI: added FetchContent and `ccache` caching, parallel Windows `ctest --parallel 4`, merged `test-package` into `build` in `.github/workflows/native-windows.yml`, and sharded `.github/workflows/native-full-tests.yml` across 3 parallel runners (`quick`, `ui-1`, `ui-2`).

## Tests run
- `glsl_shaders` passed (12 s, including new glare pairs), `app_settings` passed (45 s), `check_6b.py bench` passed (6/0, including `ui.data_plot`).
- `nbody_physics` passed (113 s, down from 374 s), `blackhole_physics` passed (399 s), `ui_smoke` passed (48 s).

## Not done
- None. Hardware: none needed.

## References changed on purpose
- None.
