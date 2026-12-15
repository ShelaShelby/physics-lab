# Real-hardware checks, 0.129.1, the owner's PC (15 Dec 2026)

Local Release builds of 0.129.1 (candidate) against 0.129.0 (baseline, commit `4e7d478`), built with identical MSVC 14.52 / Ninja Release configuration outside the checkout, benchmarked in 3 alternating pairs at `2560 x 1369` on the owner's PC.

Hardware: AMD Ryzen 5 7500X3D, 32 GB RAM, AMD Radeon RX 9060 XT (driver 26.11.2, Vulkan 1.4.359, 15,419 MB VRAM budget), 255 Hz display.

## What was evaluated (A1 candidates)

- **A1-B + dark-neighbourhood early exit (kept)**: `kGlareSumPart` uses the exact closed-form equispaced Lagrange quadratic weights `w(z) = (0.5 z(z-1), 1 - z^2, 0.5 z(z+1))` with constant interior `z` (separate exact formula for partial edge blocks) and defers `dirAt` / skips both the far and finest near loops when `anyLit == 0` (all 5x5 parent blocks dark). Zero extra VRAM.
- **A1-A (finest target direction fetch `texelFetch(uD, q, 0)` — discarded)**: tested independently against deferred `dirAt` in `glarefine_frag`. Reading the 56 MB `RGBA32F` `uD` texture was `+0.012 ms` slower (`1.633 ms` vs `1.621 ms` on `glareSum0`) on the memory-bound RX 9060 XT.
- **A1-C (coarse target direction texture — rejected)**: storing `RGBA32F` target directions for all coarse levels would cost `~33.7 MB` VRAM and `~20 MB`/frame of texture reads while `dirAt` on coarse levels costs `<0.01 ms` and dynamic projections (`dolly`, `resize`) would rebuild it every frame.

## Shader compiler stats (RGA 2.15, `gfx1200`)

| Shader | Baseline VGPR / SGPR / Scratch / ISA | 0.129.1 VGPR / SGPR / Scratch / ISA |
|---|---|---|
| `glarefine_frag` | 44 / 55 / 0 / 3924 B | 41 / 52 (54) / 0 / 4076 B |
| `glaresum_frag` | 46 / 50 / 0 / 3828 B | 44 / 46 / 0 / 4128 B |

## Glare pass breakdown (`PL_BH_PASSTIME=100`, `bh.kerr_horizon_360`, median ms)

| Pass | Baseline 0.129.0 | 0.129.1 | Change |
|---|---|---|---|
| `glareDown` | 0.132 | 0.132 | 0.000 ms |
| `glareLevel` (hierarchy) | 0.530 | 0.530 | 0.000 ms |
| `glareSumCoarse` | 1.679 (1.673-1.685) | 1.660 (1.652-1.669) | -0.019 ms (-1.1 %) |
| `glareSum0` (finest) | 1.682 (1.675-1.697) | 1.621 (1.613-1.631) | -0.061 ms (-3.6 %) |
| `glareAdd` | 0.297 | 0.297 | 0.000 ms |

## Full 7-scene alternating benchmark (3 pairs, `2560 x 1369`)

GPU timer self-check passed (`gpu_reliable: true`) on `base-1` (12.15/12.30 ms), `cand-1` (11.94/14.07 ms), `base-2` (12.05/13.26 ms), and `cand-3` (12.22/12.93 ms); `cand-2` (12.10/17.84 ms) and `base-3` (12.16/19.13 ms) failed self-check (provisional). All scenes had `window_inactive: false` except `base-3` `ui.window_resize_kerr`.

Mean across all 3 alternating runs (calibrated-only means in parentheses for primary scenes):

| Scene | Base Avg FPS | 0.129.1 Avg FPS | Base 1% low | 0.129.1 1% low | Base Glare p50 | 0.129.1 Glare p50 | Base GPU p50 | 0.129.1 GPU p50 |
|---|---|---|---|---|---|---|---|---|
| `bh.kerr_horizon_360` | 184.15 (184.28) | 185.33 (185.98) | 102.05 | 100.99 | 4.34 ms (4.34) | 4.29 ms (4.30) | 5.21 ms | 5.17 ms |
| `bh.kerr_spin_orbit` | 93.37 (93.45) | 93.60 (93.79) | 58.41 | 58.31 | 4.57 ms (4.55) | 4.51 ms (4.52) | 10.78 ms | 10.74 ms |
| `bh.kerr_dolly_radii` | 140.23 | 139.92 | 65.20 | 66.55 | 1.33 ms | 1.32 ms | 7.66 ms | 7.67 ms |
| `ui.settings_over_kerr` | 308.49 | 307.58 | 176.37 | 180.59 | 1.98 ms | 1.97 ms | 2.95 ms | 2.94 ms |
| `ui.window_resize_kerr` | 90.43 | 88.21 | 27.70 | 27.34 | 0.20 ms | 0.19 ms | 5.03 ms | 5.11 ms |
| `bh.kerr_equations_ink` | 129.89 | 128.83 | 68.22 | 67.08 | 0.00 ms | 0.00 ms | 7.32 ms | 7.35 ms |
| `bh.kerr_all_light` | 159.75 | 158.66 | 80.45 | 78.97 | 0.00 ms | 0.00 ms | 6.18 ms | 6.24 ms |

Every candidate run improved over every baseline run on `bh.kerr_horizon_360` frame p50 (`5.29-5.32 ms` vs `5.36-5.40 ms`), glare p50 (`4.29-4.30 ms` vs `4.31-4.36 ms`), and GPU p50 (`5.17-5.18 ms` vs `5.19-5.23 ms`), and on `bh.kerr_spin_orbit` glare p50 (`4.51-4.52 ms` vs `4.54-4.63 ms`). Peak RAM and VRAM usage were unchanged (`~677 MB` RAM, `~1177 MB` VRAM).

## Accuracy and validation

- `PL_BH_COMPARE=glare`: `320x200 b4` diff `4.51e-07`, rel `1.73e-05`; `400x250 b2` diff `8.15e-07`, rel `2.68e-05` (exact match to 0.129.0 baseline).
- `vk_compare_tests` (`vulkanTwins:blackhole,lensExposure,vkSkyCache0127`, `PL_VK_VALIDATION=1`): 64/64 checks passed, 0 failed, 0 validation errors.
- Live benchmark run under `PL_VK_VALIDATION=1` (`bh.kerr_spin_orbit`, `bh.kerr_horizon_360`): 0 `PLVKVALIDATION` errors.
