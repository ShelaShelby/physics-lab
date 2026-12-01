# 0.100.2: Black Hole Lab: the dotted arc and the bright blocks fixed, the Film look removed, 6 test shards (1 Dec 2026)

## What changed
- Dotted arc (the owner saw it under the disc): kKerrSkyTracePart. With the camera at the ray's turning point (sub 2, rc < r4), the nearer root is now replaced (r3 = rc gives sub 1). Before, r4 was always replaced.
- Bright blocks next to the shadow (the table pass, spin 0.99 close in): the spin table now interpolates the slopes as atan, then tan. A surface hit counts only within kSurfLineSpan = 2 of the crossing radius (disc.h). Both changes are made on the CPU (spin_sky.cpp) and in the shader (tableAt, kKerrFS).
- The Film look is removed (DECISIONS.md, 30 Nov 2026). Removed: the switcher, uDFix, discFix and filmRaw, the guide section, Most realistic's look row, blackhole.film_tilt, the two look waits, the Film tests and pc_tests 3c.bh.skyfull. An old look=film loads as Real. uTone stays, because the sky's start-up probes use tone 0.
- native-full-tests.yml now runs 6 shards: quick, ui-orbit, ui-blackhole, ui-atom, ui-atom-classic and ui-molecule. Each of the 14 ui_* tests is in exactly one shard (checked against CMakeLists).
- Glare levels: one MRT pass per level (kGlareLevelPart). The per-pass GPU timer stays (PL_BH_PASSTIME).

## Tests run
- Windows, MSVC 14.52, Release: ctest -E vk_cards 19/19. blackhole_tests 1267 checks, 0 failed. New tests: testSpinTableLine0100 (old code g 4754, now under 1.1 x exact 1.624) and testLookFilmLoad (fails on 0.100.1).
- check_shaders.py with glslang: 47 shaders, 0 failed. RX 9060 XT: toneCompare 23/23 cases ok (spin99under maxdiff 1, no holes). skyCompare, exposures and moving=rest ok. Glare card against CPU 2.3e-6.
- Per pass at 2560 x 1369, before and after, ms. thick_spin: glareLevel 1.6 → 1.0, lens 14.4 → 13.1-13.4 (67.4 → 72.9 fps). everything 69.1 → 74.0 fps. circle_spin 112.3 → 114.2 fps. real_move 104.9 → 114.0 fps.
- pc_tests.ps1 -NoKeys on the local build: 74 passed, 13 failed. These are the same 13 known failures as 0.100.0 (docs/hardware/pc_0.100.2.md, bench_0.100.2.txt).

## Not done
- Faint grey bars stay in the table pass's first picture at spin 0.99 and 2.2 GM/c^2. They come from table rows switching from a crossing to none. The picture at rest is clean (ROADMAP).
- No speedup to the exposure pass (0.48 ms) or the sky pass (6.0 ms) in this job (ROADMAP). check.sh and the Linux UI scripts were not run on this PC. GitHub runs them.

## References changed on purpose
- New tone case spin99under. The PLBHSKYSTOP pair now uses Real at J15's far view (was Film). The PLBHSKYEXP film case is gone.
- test_app: the benchmark lists are 28 and 74 scenes with 43 waits (were 29, 75 and 49). Most realistic has 7 Black Hole rows (was 8).
