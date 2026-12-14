# Report: native 0.126.0

## What changed
- Glare: 0.125.0's compute shaders (kGlareLevelCS, kGlareFineCS, kGlareSumCS) are removed with their build rules, pipelines, dispatch path, storage-image descriptors and the STORAGE_BIT on the gL_ textures. shaders.h's glare text is 0.124.0's again. The b == 1 direct read of layer_[0] is kept (now in glareRecord, used by glarePump and the test).
- Collider at rest: collider::SigmaCache keeps the 13 cross sections and their total until the energy changes. sh::wrapText uses app/text_wrap.h: the same wrapping, with a cache of at most 512 texts keyed on type, bold, font, font generation, px, width and text.
- parallelFor: a thread takes chunks of max(1, n / (4 threads)) indices instead of one at a time.
- blackhole_physics timeout: measured first. testStars0125 takes 0.2 s. testSpinSurface095 takes 223 of the 370 s, one view after another. Its 14 views now run on threads and are printed and checked in order after. Same output line for line.

## Tests run
- New: vk_compare vkGlareDirect0126 (replaces vkGlareCompute0125): the veil from a picture through glareRecord. b 1 reads layer_[0] directly, b 3 and the 6 x 4 top grid go through glareDown. Against light.cpp glareVeil: at most 1.8e-7 of the peak. Against uploaded blocks: at most 1.5e-8 of the peak.
- New: testSigmaCache0126 (bit-for-bit at 13 energies, made 10 times for 10 changes). testWrapCache0126 (equal to a fresh wrap over texts, widths, sizes, faces, bold. No measuring on a repeat. A new font generation wraps afresh. At most 512 texts).
- app_tests 202670/0. collider_tests 3806/0. blackhole_tests 1678/0 in 232 s alone (370 s before, same machine). Under check.sh's parallel load, blackhole_physics 343 s.
- vk_compare_tests with PL_VK_VALIDATION=1 (lavapipe): 990 checks, 0 failed, 0 validation errors. check_shaders.py: 50 shaders, 0 failed.
- check_shell.py: gpuhelper 9/0, gpuhelper_two 5/0, gpuhelper_bh 7/0. check_blackhole.py, all 20 parts: 349 checks, 0 failed.
- check.sh job: quick 19/19, ui_smoke passed. GitHub full tests on the first push: blackhole_physics finished in 519 s (no timeout) but failed the thread check above. Fixed.

## Not done
- testStars0125's grid was not cut from 401 x 97 to 100 x 49. It takes 0.2 s, so the cut saves nothing and loses coverage. The time was in testSpinSurface095 (above).
- Needs the owner's PC (pc_tests.ps1 on this release): bh_glare back near 4.7 ms on bh.kerr_spin_orbit and bh.kerr_horizon_360, idle.collider_still under 15 %, 0 validation errors.

## References changed on purpose
- testStars0125's thread check: the thread count is now read inside the jobs and must stay at or below the count before. The old form (equal counts before and after) failed on GitHub when another test's thread ended in between (5 before, 4 after). The new form fails on threads started per call (tried: 1 before, 4 during).
- vkGlareCompute0125 was removed with the feature it tested.
