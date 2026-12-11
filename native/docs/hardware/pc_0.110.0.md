# Real-hardware checks, 0.110.0, the owner's PC (11 Dec 2026)

Run on the owner's PC against the `latest` release `0.110.0` (commit `656a55e`, `PhysicsLab-windows-x64.zip` and `PhysicsLab-tests-windows-x64.zip` unpacked outside the git tree).
Command: `powershell -ExecutionPolicy Bypass -File pc_tests.ps1 -Parts device,smoke,vkcards,bh,planets,bench,items,logs,validation -Width 2560 -Height 1369` (12 min 3 s).
Raw outputs: `pc_0.110.0_results.txt` and `bench_0.110.0.txt`.

## The device

Unchanged from `pc_0.102.2.md`: AMD Ryzen 5 7500X3D (6 cores, 12 threads), 32.0 GB RAM, AMD Radeon RX 9060 XT, AMD proprietary driver 2.0.416 (`26.11.2 (LLPC)`), Vulkan 1.4.359, main display 2560 x 1440 at 255 Hz, window 2560 x 1369.
Peak app memory during the full benchmark: 1,103 MB (0.102.2: 922 MB; 0.103.1: 1,059 MB).

## Overall result

**77 passed, 13 failed.**
Every Vulkan picture comparison (`bh_sky` 22 tone cases, `bh_edgeon` 16 views, `planets` 6 GPU-vs-CPU views, and `vk_compare_tests` `lensExposure` 6 views) was well within the 1 % over 8 levels limit.

Failures (13):
1. `3b.smoke.orbit.draws`: 1,012 colours, 6,510 of 122,752 samples away from the main colour (5.30 %, needs 8 % at 2560 x 1369). All 4 labs started cleanly on Vulkan; Atom, Molecule, and Black Hole drew well above 8 %.
2. `3c.vkcards`: 905 checks, 13 failed (exit 1, 51.9 s) — scene 13 `2p z + 2p x` (9 checks: GPU kernel did not run in `gpuSuperScenes`, while `vulkanTwins` scene 13 passed with 0 of 240,000 dot-frames differing), rocks regression guard scenes 1 & 6 (`0.005777` vs llvmpipe `0.00357 + 1 %`; within `kRockPx 0.01`), comet grains Hale-Bopp (`0.035783`) and Encke (`0.611590`) vs `0.01`. **Fixed since 0.100.3:** Glow soft dots Wheel dark page (`0` of 200,000 pixels differ, max `0`) and stars on exposure view 0 (`1` of 2,347 over 8 levels, 0.043 %, 198/198 middles match) now PASS. New 0.110.0 `lensExposure` passed all 6 views (`0` pixels over 8 levels, max `1`).
3. `3c.bh.precision.27`: bent sky from 0.1 px of shadow edge `2.795e-05` rad (limit `1e-5`, `dir1 4.761e-06`, edge `3.139e-06` px) — unchanged since `pc_0.85.1`.
4. `3e.fullscreen`: F11 did not reach the window (swapchain stayed 1400 x 860) because the window lacked foreground focus.
5. `logs.vulkan` (5 flags): `lightpaths` early-dropped (> 1000 ms) in `home_bench` (projected 1,024 ms), `home_item_resize_max` (projected 1,085 ms), and the owner's own 0.109.0 log (2,055 ms); Orbit Lab `drawn anew for 30 frames` during startup before rest counting in `home_bench` and `home_item_rest_orbit` (`rest.orbit` itself was `quiet`, 0 redraws).
6. `3g.validation` (4 labs): **0 Vulkan validation errors** (`PLVK validation errors=0 warnings=3` in all 4 labs). Failed the strict `msgs.Count == 0` check only because the host Vulkan loader emitted 3 duplicate/older system layer warnings (`VK_LAYER_AMD_switchable_graphics` and `VK_LAYER_WEOBS_HOOK`).

## Benchmark, Hard scenes, 2560 x 1369, 255 Hz (0.102.2 / 0.103.1 vs 0.110.0)

Note: in `bench_0.110.0.txt`, all 22 scenes reported `WARNING: the window lost focus or was minimised`, so absolute FPS numbers are slightly lower than an unobstructed foreground run.

| Scene | 0.102.2 avg / 1 % low | 0.103.1 avg / 1 % low | 0.110.0 avg / 1 % low | 0.110.0 lag / GPU | Notes |
|---|---|---|---|---|---|
| `ui.resize_blackhole` | 37.7 / 11.4 | 78.6 / 19.9 | 68.4 / 20.6 | 129.1 ms / 7.78 ms | Standalone `3e.resize.maximised`: 75.9 / 21.7, worst 47.2 ms |
| `blackhole.real_move` | 461.6 / 13.3 | 238.1 / 51.2 | 372.0 / 37.3 | 144.8 ms / 1.77 ms | Lag cut from 4,981 ms (0.102.2) via 0.103.0 early `cardFill` drop |
| `blackhole.thick_spin` | 81.4 / 51.9 | 108.3 / 49.7 | 86.4 / 39.8 | 200.0 ms / 11.13 ms | Sky pass changed in 0.110.0 (`surfaceEmissionCos`, returning torque) |
| `blackhole.extreme` | 88.1 / 26.0 | 89.4 / 36.6 | 74.2 / 40.0 | 167.0 ms / 13.36 ms | 1 % low up from 26.0 |
| `ui.settings_over_blackhole` | 93.5 / 52.6 | 93.5 / 51.9 | 74.6 / 40.5 | 66.1 ms / 13.27 ms | GPU-limited |
| `blackhole.everything` | 83.3 / 53.5 | 83.3 / 53.3 | 69.6 / 41.1 | 216.1 ms / 14.23 ms | GPU-limited |
| `blackhole.dolly_spin` | 110.3 / 54.6 | 110.1 / 56.0 | 86.7 / 42.0 | 72.7 ms / 11.43 ms | GPU-limited |
| `blackhole.equations` | 119.0 / 62.0 | 118.3 / 62.1 | 89.7 / 46.1 | 21.9 ms / 10.65 ms | GPU-limited |
| `blackhole.circle_spin` | 114.1 / 63.5 | 114.0 / 63.5 | 90.4 / 49.4 | 67.4 ms / 10.97 ms | GPU-limited |
| `blackhole.all_light` | 138.5 / 71.2 | 138.4 / 73.5 | 103.6 / 52.7 | 66.1 ms / 9.21 ms | GPU-limited |
| `blackhole.retro_radii` | (new in 0.109.0) | (new in 0.109.0) | 108.6 / 60.4 | 64.7 ms / 9.07 ms | 118.3 pic/s, GPU-limited |
| `orbit.porkchop` | 400.9 / 262.6 | 394.6 / 258.3 | 370.0 / 242.9 | - / 0.68 ms | Just below 255 Hz (unfocused window) |
| `atom.nucleus_zoom` | 328.5 / 288.3 | 323.3 / 276.2 | 310.1 / 251.9 | - / 2.98 ms | Just below 255 Hz (unfocused window) |
| `orbit.true_light_stars` | 369.1 / 254.1 | 375.6 / 300.9 | 367.7 / 294.5 | - / 0.93 ms | Reaches 255 Hz |
| `atom.emit_all` | 623.8 / 313.5 | 628.5 / 322.2 | 594.6 / 298.6 | - / 1.43 ms | Reaches 255 Hz |
| `atom.nucleon` | 406.9 / 332.9 | 402.8 / 337.3 | 384.6 / 311.0 | - / 2.34 ms | Reaches 255 Hz |
| `orbit.saturn_real_fast` | 724.4 / 345.3 | 728.1 / 370.9 | 698.0 / 320.5 | - / 1.12 ms | Reaches 255 Hz |
| `atom.stark_drag` | 431.7 / 331.4 | 435.5 / 341.2 | 425.7 / 325.7 | - / 0.91 ms | Reaches 255 Hz |
| `orbit.sun_surface` | 421.8 / 378.3 | 418.8 / 366.1 | 408.1 / 335.3 | - / 2.16 ms | Reaches 255 Hz |
| `atom.side_all_glow` | 500.5 / 352.4 | 502.0 / 356.1 | 479.1 / 338.5 | - / 1.56 ms | Reaches 255 Hz |
| `ui.settings_open` | 1191 / 378.5 | 1178 / 377.4 | 1076 / 353.2 | - / 0.37 ms | Reaches 255 Hz |
| `collider.orbit` | (new) | (new) | 780.8 / 621.1 | - / 0.38 ms | Reaches 255 Hz |

### Waits (middle / worst, ms)

| Wait | 0.102.2 | 0.103.1 | 0.110.0 |
|---|---|---|---|
| `response.blackhole_spin` | 574 / 608 | 581 / 584 | 606 / 619 |
| `response.blackhole_return` | 584 / 584 | 627 / 627 | 631 / 631 |
| `response.blackhole_streaks` | 220 / 239 | 231 / 239 | 227 / 231 |
| `response.blackhole_tilt` | 447 / 459 | 447 / 447 | 451 / 467 |
| `response.blackhole_dolly` | 600 / 601 | 596 / 604 | 605 / 608 |
| `response.blackhole_radii` | (new in 0.109.0) | (new in 0.109.0) | 435 / 439 |
| `response.collider_burst` | (new) | (new) | 8 / 8 |
| `response.collider_isr_scan` | (new) | (new) | 13 / 13 |
| `response.porkchop_grid` | 12 / 12 | 12 / 12 | 12 / 12 |
| `response.sun_photo.network` | 15000 / > 15000 | 15000 / > 15000 | 3250 / 3250 |
| `response.sun_photo.cache` | 4307 / 4307 | 5256 / 5256 | 15000 / > 15000 |

## Spinning sky pass GPU timestamps (`3c.bh.skytime`, 2560 x 1369)

Median (fastest) GPU time in ms across 9 frames per view:

| Cut | `spin` (gas 0) | `spingas` (gas 1) | `thick` (gas 1) | `thick30close` (gas 1) | `thick30edge` (gas 1) |
|---|---|---|---|---|---|
| 0 (whole pass) | 7.567 (7.504) | 10.120 (10.013) | 8.976 (8.828) | 8.809 (8.720) | 9.665 (9.527) |
| 1 (after set-up) | 0.307 (0.306) | 0.302 (0.291) | 0.304 (0.293) | 0.307 (0.296) | 0.306 (0.297) |
| 2 (after radial case) | 0.652 (0.619) | 0.431 (0.414) | 0.436 (0.419) | 0.433 (0.413) | 0.431 (0.414) |
| 3 (after integrals & crossings) | 6.874 (6.821) | 9.023 (8.966) | 8.043 (7.947) | 7.835 (7.737) | 8.658 (8.607) |
| 4 (after whole ray) | 6.704 (6.675) | 8.930 (8.850) | 7.897 (7.691) | 7.772 (7.724) | 8.551 (8.420) |
| 5 (immediate return) | 0.169 (0.169) | 0.169 (0.169) | 0.250 (0.167) | 0.169 (0.169) | 0.169 (0.168) |

Compared with `pc_0.100.0.md` (5.5 ms without moving gas, 6.3-7.3 ms with it), `kKerrSkyFS` (now 451,396 bytes SPIR-V) is ~2 ms slower in 0.110.0 (7.57 ms without gas, 8.81-10.12 ms with gas), still dominated by cut 2 -> cut 3 (elliptic integrals and crossings, ~6.2-8.6 ms).

## Black Hole cold-start diagnosis (~1-minute delay on fresh download)

Three sources were timed:
1. **Owner's own `%APPDATA%\PhysicsLab\PhysicsLab\gpu-paths-log.txt`** (read-only; 0.109.0 launch with a cold AMD driver shader cache for the new shaders, `lightpaths` already disabled from an earlier fill of 2,055 ms).
2. **`home_bench\gpu-paths-log.txt`** (0.110.0; `kKerrTableCS` cold in AMD's driver cache for the first time).
3. **Controlled cold vs warm tests outside the git tree** (`coldstart-0.110.0` at default spin 0; `coldstart-spin-0.110.0` at `spin=0.9;disc=on`, 2560 x 1369 maximised, empty `PL_SETTINGS` and cache dir, helpers enabled; note AMD's `%LOCALAPPDATA%\AMD\VkCache` was already warm for 0.110.0 from `pc_tests.ps1`).

### Phase timings

| Phase | Owner cold driver cache (0.109.0) | Controlled cold app cache, warm driver (0.110.0, spin 0.9) | Controlled warm cache (0.110.0, spin 0.9) |
|---|---|---|---|
| Vulkan init -> first frame | 3,920 ms (`renderer2d` pipelines 1,740 ms, textures 949 ms) | 2,121 ms (`renderer2d` pipelines 6 ms, textures 937 ms) | 1,828 ms (`renderer2d` pipelines 6 ms, textures 911 ms) |
| Cache merge in `VkBlackHole::init()` | 3,732 ms (merged stale 808 KB helper cache **before** `sky` helper finished) | 1,999 ms (merged empty 52-byte helper cache **before** helpers finished) | 1,717 ms (merged 208 KB helper cache + 1.23 MB app cache) |
| `lightpaths` helper + app compile + `cardFill` | Already off (prior fill took 2,055 ms > 1,000 ms) | Helper 281 ms (1 ms compile; `home_bench` cold: **1,145 ms** helper + **1,292 ms** app recompile); check 77 ms; `cardFill` early-dropped after 5,440 rays (272 ms, projected **1,452 ms > 1,000 ms** -> disabled) | Skipped (disabled for this version); 5 variant helpers run in background (+2.1 s) |
| `sky` helper (builds tiny, elliptic, `kKerrFS`, `kLensFS`, `kKerrSkyFS`) | **18,263 ms** (`292 -> 18,555 ms`; `kKerrSkyFS` **17,012 ms**, `kLensFS` **4,979 ms**, `kKerrFS` 789 ms, elliptic 239 ms) | 196 ms (warm driver; queued behind 8 other helpers until `2,072 ms`) | Skipped (`sky` already succeeded) |
| `lens` helper (redundant after `sky`) | 451 ms (`19,870 -> 20,320 ms`, 0 ms + 0 ms) | 183 ms (`2,269 -> 2,452 ms`) | Skipped (`lens` already succeeded) |
| App pipeline builds (`kKerrFS`, `kLensFS`, `kKerrSkyFS`) | **16,809 ms** (**recompiled from scratch**: `kKerrFS` 803 ms, `kLensFS` 3,528 ms, `kKerrSkyFS` **12,478 ms**) | 2.1 ms (`kKerrFS` 0.2, `kLensFS` 0.6, `kKerrSkyFS` 1.4; warm driver) | 4.6 ms (`kKerrFS` 0.2, `kLensFS` 2.0, `kKerrSkyFS` 2.4) |
| `sky` probe + check + first full picture | 89 ms (`37,326 -> 37,416 ms`; 15.5 ms GPU) | 41 ms (`2,502 -> 2,543 ms`; 8.7 ms GPU) | 593 ms (`814 -> 1,406 ms`; 13.0 ms GPU) |
| `pumpReturn` (returning light) | CPU fallback (~600 ms on background thread) | CPU fallback (`response.blackhole_return` 631 ms) | CPU fallback |
| First clean spinning Black Hole frame | **~41.3 s** (with `lightpaths` cold: **~45–55 s**) | **~3.6 s** (`frame=360`; CPU `320x171` until `frame=349`) | **~2.5 s** (`frame=20`) |
| All background helpers finished | ~41.3 s | **~4.7 s** (`3,608 ms` post-init) | ~4.0 s (plus 2.1 s variants) |

### Root causes identified (for the next fix job)

1. **Duplicate shader compilation — helper cache is never merged after helpers finish (~17–18 s wasted):** `VkBlackHole::init()` calls `mergeCache(app::gpuHelperCacheFile(cacheDir))` only once during startup (`vk_blackhole.cpp:190`), **before** the `sky` and `lens` helpers run. `app::gpuHelperFinishedCount()` (`gpu_helper.h:35`, commented *"the app merges the cache when it grows"*) is never called anywhere in the codebase. Consequently, after the `sky` helper spends **~18–23 s** compiling all 5 Black Hole pipelines into `vulkan-pipeline-cache-helper.bin`, the app misses its own cache and compiles `kKerrFS` (0.8 s), `kLensFS` (3.5 s), and `kKerrSkyFS` (12.5 s) a second time (**+16.8 s**). The same happens to `kKerrTableCS` (`lightpaths`: 1.15 s helper + 1.29 s app recompile in `home_bench`).
2. **Serial helper queue puts unrelated labs ahead of Black Hole (`lens`/`sky`):** On a fresh version, 15 helpers run one at a time. Launching into Black Hole still waits behind `groups`, `outline`, `rocks`, `cloud`, `slice`, `collider`, `jump`, `molcloud`, and `lightpaths`, leaving the view on a `320x171` CPU fallback (`path=1`) until `lens` and `sky` reach the front. `lens` also runs a redundant helper process even though `sky` already built `kLensFS` and `kKerrFS`.
3. **`sky` helper is close to the 30 s hang kill limit:** `sky` compiles all 5 Black Hole shaders in one process (~23 s cold on RX 9060 XT vs `helperLimitSeconds() == 30 s`). Any extra CPU/GPU load risks a false hang timeout that permanently disables GPU sky.
4. **`lightpaths` (`kKerrTableCS`) blocks the global guard turn before always disabling itself:** On RX 9060 XT it takes ~2.5 s cold (helper + app recompile + check + early-dropped `cardFill` projecting 1,024–1,452 ms > 1,000 ms) while blocking `lens` and `sky` from taking the guard turn.

## Status of open Radeon ROADMAP items

- `3c.bh.tone.close`: **PASS** (`0` of 4,146 disc pixels over 8 levels, max `1`). The 0.87.0 fix holds on Radeon — removed from ROADMAP.
- `Black Hole Lab at rest CPU (58–62 % of a thread in 0.93.0)`: **RESOLVED** (`rest.blackhole` 18 % of a thread, `rest.blackhole_spin` 19 % of a thread, both `quiet`) — removed from ROADMAP.
- `3c.bh.precision.27`: **FAIL** (`2.795e-05` rad from 0.1 px of edge, limit `1e-5`). Kept in ROADMAP.
- `rest.blackhole_glare`: in full benchmark (`home_bench`, helpers finished), `busy`, 1.1 % CPU (13 % of a thread), 4.74 ms GPU, 461 redraws, worker `idle`. In standalone `item_glare_gas` / `item_glare_nogas`, background helpers were still running (`worker busy`, 8.6 % / 9.6 % CPU; gas on 421 redraws / 3.51 ms GPU vs gas off 2 redraws / 0.46 ms GPU). Kept as `owner decides`.
- `3c.vkcards`: Glow soft dots (**PASS**, 0/200,000 differ) and stars on exposure view 0 (**PASS**, 1/2,347 over 8 levels) removed from ROADMAP. Rocks regression guard (`0.005777` vs `0.00357 + 1 %`), comet grains Hale-Bopp (`0.0358`) and Encke (`0.6116`) vs `0.01`, scene 13, and `3b.smoke.orbit.draws` (6,510/122,752) remain open.
- `planets`: **ALL 9 PASS** (`true_Earth` 0.22 %, `true_Jupiter` 0.29 %, `true_Neptune` 0.40 %, `eclipse_Earth` 0.28 %, `sun_groups` 7, `sun` 0.24 %, `sun_photo_download` 1.24 MB, `sun_photo_shown` 1, `sunphoto` 0.24 %).
