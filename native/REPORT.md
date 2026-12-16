## What changed
- 0.132.0 adds Split, XY, signed RZ and perspective 3D with independent saved cameras. One event, clock and selection serve every pane. Small windows fall back to XY.
- ROOT TEveRhoZProjection gives (z, sign(y) × radius). Paths split at the seam. Azimuth is lost. RZ shows each shower slice along its axis.
- The old CPU drew and radix-sorted about 20,000 parts per moving material view. Vulkan now projects one cached mesh, sorts for 3D and clips each pane. CPU fallback retained.
- Reproduced future-track and hidden-tower picks before playback. Picking now uses visible paths, dash intervals, layers, shower faces and depth. Corrected mass and missing momentum units.
- W-pair scans separate the nominal threshold from W mass, decay width and maximum count. Fixed ISR pending states, scan statistics, histogram limits and the inappropriate resonance fit. Cross sections unchanged.

## Tests run
- check.sh job reached the 890 s command limit on two CPUs. All 19 quick tests passed across runs. Retried Atom and Black Hole after 600 s timeouts, N-body after interruption and app_settings after the roster correction. ui_smoke passed separately.
- check_shell.py collider passed 30 checks plus 2 new W-pair checks run separately. All five event captures had zero Vulkan validation errors or warnings.
- All nine check_molecule.py cardsurface checks passed for the shared Vulkan shader. No pixels exceeded eight levels in its three comparisons.
- GPU vs CPU pixels differing by over eight levels were 4/1520000 overall, XY 0/419748, RZ 2/138996 and 3D 2/138996. Each limit stays at 1%.
- Isolated 0.131.0 ColliderView::draw on the CPU with seed 7 at 1440×900 took a median 1.44 ms in XY and 2.53 ms in 3D over 100 draws. These exclude rasterization and presentation.
- Mesa 25.0.7 llvmpipe at 1440×900 slowed down. Average fps before → after for Z jets, tau and WW was 13.6 → 8.38, 17.0 → 10.4 and 13.6 → 6.66. New Split averaged 6.67.
- Seed 7 material jets at 1600×950 gave median frame times in ms of 85.9 XY, 65.9 RZ, 118.0 3D and 138.4 Split. Camera interaction took 137.9 and replay 124.1. Resizing to 880×560 gave 35.1 and restoring Split gave 127.2.
- check_sources.py found two unlisted private files from the removed Sandbox (figure8.pdf and figure8.txt.gz). Neither was changed.

## Not done
- No owner PC access. Run native/tools/pc_tests.ps1 on the Windows release to check the real GPU, display scaling and 255 Hz target. Software Vulkan cannot establish these.
- CPU stepping remains on event changes. Playback rebuilds and uploads one visible mesh per time change. Mean-depth sorting approximates intersecting transparent faces.
- No separate mockup was available. The pane arrangement follows the written specification.

## References changed on purpose
- test_app.cpp now expects 23 Core scenes, 7 Extended and their updated indices, totals and durations after adding collider.split_material.
- check_shell.py expects Split on first use and explicitly requests 3D for the existing flight test. Physics and picture tolerances are unchanged.
