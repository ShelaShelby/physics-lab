# 0.100.0: Black Hole Lab: spinning-sky shader a third faster on the RX 9060 XT, gasrow CI fix, real-hardware run (30 Nov 2026)

## What changed
- Cause found on the owner's RX 9060 XT: kKerrSkyFS used 256 VGPRs plus 80 bytes of spills per lane. Its one loop over 20 sets of integrals kept every set's values live (driver statistics, VK_KHR_pipeline_executable_properties).
- The Vulkan build now runs that loop as five loops (sets 0-4, 5-8, 9-10, 11-12, 13-19), each the same body (cmake/extract_glsl.cmake, up to `SKY_SETS_END` in shaders.h). The same sets run in the same order, with guards for the old breaks. Result: 183 VGPRs, 32 bytes of scratch.
- skytime at 2560 x 1369 (median ms, 0.99.9 → 0.100.0): spin 8.19 → 5.46, spingas 10.87 → 7.25, thick 9.96 → 6.59, thick30close 9.63 → 6.33, thick30edge 10.37 → 6.91 (-33 %). 255 Hz needs 3.92 ms per frame.
- Hard benchmark (same day): thick_spin 55.2 → 68.5 fps, everything 56.5 → 70.5, dolly_spin 80.4 → 108.9, circle_spin 81.9 → 112.8, all_light 97.5 → 141.5, film_tilt 151 → 218. 17 of 30 scenes reach 255 Hz (unchanged).
- gasrow (0.99.9 GitHub failure "0 frames ... from frame None"): the run stopped at its fixed 400 frames before the loaded runner's third glare veil. New hook PL_BH_GLARE_RUN="3:60" ends the run 60 frames after the third veil, at most 3000 frames. The check itself (`dg == 1 and dt > 0`, at least 20 frames) is unchanged.
- pc_tests.ps1 judges the tone cases by check_blackhole.py's rules (spin99rim floor 20000; the two moving-gas cases by stray and untimed pixels) and adds the thick30 / spin99 clean check. Saved: native/docs/hardware/pc_0.100.0.md, pc_0.100.0_results.txt, bench_0.100.0.txt.

## Tests run
- ctest (Release, -E vk_cards): 19/19 passed. check_shaders.py: 47 shaders, 0 failed.
- pc_tests.ps1 -NoKeys on the RX 9060 XT: every Black Hole check gives the same counts as the 0.99.9 release, pixel for pixel. That covers 22 tone cases, the sky start-up check, skyfull at 2560 x 1369, precision and the 16 edge-on views. 77 passed, 13 failed: all 13 are the same in 0.99.9 (list in pc_0.100.0.md).
- gasrow's glare run by hand on Windows (own settings file): PASS, 59 of 59 frames with a new veil (old 400-frame run: 359 of 359).

## Not done
- 255 Hz in the Black Hole scenes: the pass is 5.5-7.3 ms and the frame 9-15 ms. Tried and not kept: live-only SPIR-V (-3 to -5 %, two more pipelines), one sfRoot call site (0 %), one AGM array (0 %), cached complete integrals (+50 %). Numbers in pc_0.100.0.md.
- The first start after an update makes the sky pipeline in 8.6 s (was 2.9 s). It is cached after that.
- The SPIR-V grew from 195 to 400 KB. lavapipe's time to make it on GitHub's runners is first seen in the full suite after the push.
- check.sh job and the Linux UI scripts: not run on this Windows PC (they write to the owner's settings). The gasrow change is checked by the GitHub full suite.
- Full screen (F11) check: skipped with -NoKeys (the owner away).

## References changed on purpose
- pc_tests.ps1 tone cases: thick30streaks and spin99gasclose are judged by stray and untimed pixels, and spin99rim's floor is 20000. These are check_blackhole.py's rules since 0.99.7 and 0.99.9. No limit in check_blackhole.py changed.
