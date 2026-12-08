# Report: native 0.106.0

## What changed
- Fixed the 0.105.0 GitHub failure: `check_shell_state.py` is split into parts `a` and `b` (ui_orbit, TESTS.md). Every check is kept: 66 + 55 = 121 checks.
- `discovery.cpp` `pairMassEvent`: a decay is inside when its flight is shorter than the straight path from its vertex to the stopping cylinder's barrel or end cap (`kEcalIn`, `kHcalIn`, `kMuonOut`), as `detector.cpp` stops tracks. It was the barrel radius alone.
- New `collider/cherenkov.h/.cpp`: angle, threshold, relative yield and the e, mu, pi, K, p table (PDG 2025 Review 34). Radiators from Review 35: C5F12 gas 1.0017, C6F14 liquid 1.276, fused silica 1.474. The card shows the clicked (or fastest) charged particle's ring beside the five dashed reference rings. A radiator selector is in the card and Controls.
- ISR for energy scans: first-order Kuraev-Fadin radiator (Benayoun et al. 1999 Eq. (8), beta also Actis et al. 2010 Eq. (34), convolution PDG Review 55 Eq. (55.1)), x <= 0.75. Substitution u = x^beta, 2,048 midpoint nodes, the same sum in `kColliderCS` with shifted energies and a Kahan sum. Discovery check box, readout and the Data panel table show it.
- Collider Learn guide (`ui/collider_learn.cpp`, `app.coLearn`): Controls button, Learn tab card, Ctrl+K search, benchmark guide scroll. Every number in it is computed by the physics modules.
- Benchmark: `collider.orbit` now draws the card's ring diagram and changes the radiator with each Collide. New wait `response.collider_isr_scan`. VERSION 0.106.0, changelog, About sources, ROADMAP, SOURCES.md, data/collider/README.txt.

## Tests run
- Tests first: `collider_tests` failed on the old code (19 failed). Now 3575 checks, 0 failed. `app_tests` 202661 checks, 0 failed.
- GPU vs CPU: `PL_VK_PART=gpuCollider vk_compare_tests` 34 checks, 0 failed. ISR worst rel err 4.49e-7 phi, 2.65e-7 J/psi, 4.26e-7 Upsilon(1S), 1.96e-7 Z0 (limit 1e-4). 0 Vulkan validation errors.
- ISR numbers: Z peak 26.3 % lower (PDG Review 55 says about 25 %). 16x the nodes moves the tested points by at most 3e-6 (phi) and 3e-7 (the others). The closed-form integrals match to 7e-8.
- UI by hand: `check_shell_state.py a` 66 checks, 0 failed, 68 s. `b` 55 checks, 0 failed, 63 s (both run side by side). `check_shell.py collider` 14 checks, 0 failed, 17 s.
- `check.sh job`: quick 19/19 passed, ui_smoke 1/1 passed. A real-PC `pc_tests.ps1` run is recommended for `kColliderCS` with ISR on the Radeon and `response.collider_isr_scan`.

## Not done
- Silica aerogel and C4F10: PDG 2025 Review 35 gives aerogel only as a range (1.003 to 1.26) and no C4F10 index. Both left out (ROADMAP, source needed).
- No separate benchmark scene for the ring diagram: it is drawn in `collider.orbit`, which now cycles the radiators. A new Hard scene would need room in the 4.9-minute run.
- The start-up check of the collider shader stays on the Born scan: the CPU reference of an ISR scan would stall a frame. vk_compare checks the ISR path. ISR is not applied to the histogram's generated events.

## References changed on purpose
- `tests/test_app.cpp`: `kBenchResponseActions` 44 -> 45 for `response.collider_isr_scan` (1 try; the planned run stays under 294 s).
- `tests/check_shell.py` collider: the Discovery run is 66 frames (was 48) for the ISR re-scan and the guide.
