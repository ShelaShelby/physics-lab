# Report: native 0.125.0

## What changed
- Glare: the veil's levels and sums are compute shaders (kGlareLevelCS, kGlareFineCS, kGlareSumCS). A group loads its shared sources into shared memory once, as a lit list in row order. The fragment passes stay as the fallback (no storage images, under 24 KB of shared memory, groups under 12 x 12, or PL_VK_CARDFAIL=glarecs).
- Glare at one pixel a block: the veil reads the picture's disc light (layer_[0]) directly. glareDown runs only where the CPU veil needs the blocks read back.
- Stars: SpinTable::lookupDir and lookupB (no atan or tan of the slopes) for SpinStars::images and the image shifts. parallelFor keeps two pools of threads (normal and lowered), so no threads are started per call. The SpinTable fill uses it too.
- Lag: with the card's sky and no catalogue stars (Sky not ours, or the Equations paper) the picture counts as current: lagMs 0. The worker still runs for the readouts.
- Collider: the RICH readout's numbers are kept per (radiator, momentum, track, particle) (cherenkov.h RichCache). Benchmark Ask: scene names wrap. check_shell gh_var waits for its helpers (PL_HELPERS_SETTLE).

## Tests run
- New: vk_compare vkGlareCompute0125 (b 1, b 3, a 6 x 4 top grid): the compute veil has the same bits as the fragment passes and is within 2e-7 of light.cpp's peak. 0 validation errors. testStars0125 (lookupDir and lookupB the same bits as lookup over 3 views, the pool: each job once, nested, 4 callers, no new threads). testRichCache0125 (the same bits as 0.124.0's calls, made again only on a change).
- check.sh job (app_tests as app_settings in quick): quick 19/19, ui_smoke passed. collider_tests 3802/0, blackhole_tests 1678/0. check_shaders.py: 53 shaders, 0 failed.
- vk_compare_tests with PL_VK_VALIDATION=1 (lavapipe): 991 checks, 0 failed, 0 validation errors.
- check_shell.py: gpuhelper 9/0 (5 kKerrTableCS helpers made), gpuhelper_two 5/0, gpuhelper_bh 7/0 (one lens and one sky pipeline).
- check_blackhole.py, all 20 parts: 349 checks, 0 failed.

## Not done
- 1c: the veil by one hardware bilinear read, and an RGBA16F sky layer. The filter's weights are fixed point (subTexelPrecisionBits, 8 on many cards), and 16-bit floats round the sky to 11 bits. Both make the picture no longer the exact sum. The gain is about 0.1 ms.
- 2a: the yaw-only ray cache. Every value the shading reads (four crossings) is about 116 bytes a pixel, 400 MB at 2560 x 1369. Two crossings change pixels where a third shows through. In ROADMAP.md.
- 2b: the sky shader's four changes. ROADMAP.md records a polynomial arcsine (-1.5 %) and skipping crossings behind an opaque front disc (changes the neighbours' gas footprint) as tried and not kept. The others need proofs on the shader's branches and timing on the owner's card.
- 3a under the true exposure: no magnitude bounds a lensed image (its magnification has no upper limit near the critical curve). So the stars cannot be left out by the brightest star's magnitude. In ROADMAP.md.
- Needs the owner's PC (pc_tests.ps1 on this release): bh_glare, bh_sky and lag in the six scenes, idle.collider_still, 0 validation errors. A compute version of the sums gave no gain in 0.100.3. If this one is not faster, PL_VK_CARDFAIL=glarecs gives the fragment passes back.

## References changed on purpose
- None.
