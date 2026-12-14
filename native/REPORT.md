# Report: native 0.127.0

## What changed
- Black Hole Lab, spinning hole: a sky cache. kKerrSkyCachePopFS traces each pixel's ray (kKerrSkyFS's traceRay and pixel rules) into 8 targets (128 B/px, 448.6 MB at 2560 x 1369). kKerrSkyCacheShadeFS then makes the 4 usual outputs from them with this frame's yaw (uKs, uGasCam), gas clock and look. kKerrSkyFS's text is unchanged byte for byte (checked against 0.126.0's shaders.h).
- Lazy fill: a new ray key draws with the sky pass and keeps nothing. The same key on the next frame starts the fill pipeline on a worker (the sky pass draws meanwhile). Once it is made, the cache is filled once and then read alone. The shade pass compiles in init(). Targets are plain colour attachments (no STORAGE_BIT): RGBA32F and RGBA32UI.
- The cache is used only with maxColorAttachments >= 8, R32G32B32A32_UINT as attachment and sampled, VK_EXT_memory_budget on the device, and at least 3 x its size free in a device-local heap. releaseCache() runs on a resize, after 8 frames with no Black Hole picture, and in destroy(). PL_VK_CARDFAIL=skycache turns the cache and the exposure skip off.
- Exposure: not made again while its key (the ray's inputs plus the disc's light, step, delta and white mode) is unchanged. Yaw and gas do not enter the exposure samples.
- Differences from the job text: the .w channel of each crossing holds cov, not tr cov. The shade pass then forms tr in kKerrSkyFS's own order, not as 1 - sum w. kO is compared within 2.5e-7: blackhole_view.cpp makes it from the yaw's cosines and its float changes by an ulp between yaws. The fill shader carries its own copy of limbOf, because kDiscLightPart's unused uDC shared uHgt's binding. The shade shader is 42.6 KB of SPIR-V (the gas part), not 15 KB.

## Tests run
- New vk_compare part vkSkyCache0127 (lavapipe, PL_VK_VALIDATION=1): spin 0.99, the thickest disc at 85 degrees, moving gas. 306 px have crossing 3 on the disc and 34 px crossing 4. Paths: new view 0, while compiling 0, fill 1, read 2. Against a fresh sky pass at the same yaw and gas clock (64,000 px): fill 0 px over 8 levels (73 differ, worst 2), read 0 over (54 differ, worst 4), brighter disc 0 over (51 differ, worst 4).
- In the same part: the kept exposure equals the fresh one bit for bit (white, whiteY, logAvg). A brighter disc makes it again. The cache is freed off the lab. 0 validation errors. By hand with PL_VK_NO_MEMORY_BUDGET=1: the cache stays off cleanly, 0 errors.
- vk_compare_tests, whole run with validation: 999 checks, 0 failed, 0 validation errors. check_shaders.py: 52 shaders, 0 failed.
- check.sh job: quick 19/19 (app_settings, blackhole_physics 280 s), ui_smoke passed. check_shell.py: gpuhelper 9/0, gpuhelper_two 5/0, gpuhelper_bh 7/0 (still 1 lens + 1 sky pipeline). check_blackhole.py, all 20 parts: 349 checks, 0 failed.

## Not done
- Needs the owner's PC (pc_tests.ps1 on this release): frame times of bh.kerr_horizon_360 and bh.kerr_spin_orbit with the cache, the shade pass's time, 0 validation errors on AMD, the PLVKBH skycache lines in the log.
- The 1 to 4 level differences were not traced to their cause. Likely the half-precision fields (fe, fph, crossings 2 and 3's g and limb) and cover16, or the two shaders compiled apart.
- The fill pipeline is made in the app, not by the helper process (ROADMAP line).

## References changed on purpose
- None.
