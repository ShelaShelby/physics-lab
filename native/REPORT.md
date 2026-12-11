# Report: native 0.110.2

## What changed
- Found while reading: the `lens` and `sky` helpers built their pipelines into a private cache that was never saved. The helper cache file never held them. `VkBlackHole::useHelperCache` now puts them into the helpers' cache file.
- The helpers' cache is merged into the Black Hole cache once per finished helper (`gpuHelperOnFinished`, `HelperMergeGate`). The merge happens before that program stops being "pending", so a waiting worker builds from the merged cache. No new helper starts until the merge is done.
- `VkBlackHole::cacheMx()` (a shared_mutex) guards the cache. Merges take it exclusively with try_lock, so the frame never waits. Pipeline builds (workers, `VkKerr`) and `vkGetPipelineCacheData` take it shared.
- `lens` builds kLensFS + kKerrFS. `sky` builds only tiny, elliptic and kKerrSkyFS (`gpuHelperBlackHolePipelines`). On a cold AMD cache this saves about 5 s inside `sky`, giving more headroom under the 30 s limit.
- When the app opens into the Black Hole Lab, `lens` and `sky` run right after the four start-up helpers. `gpuHelperPreferList` keeps them ahead of other labs' guards that ask later (the Collider's did). The light paths wait until the card's sky is drawn or off (`cardReady(R, skyFirst)`).
- VERSION 0.110.2, changelog entry, ROADMAP, TESTS.md.

## Tests run
- `app_tests`: 202,703 checks, 0 failed. New `testGpuHelperColdStart` (queue priority, merge once per finished helper, no pipeline built twice) failed to compile on 0.110.1.
- `check_shell.py gpuhelper`: 20/20 (2 m 36 s). The new cold Black Hole run (validation on) failed 4 checks on the 0.110.1 binary.
- Cold launch on Mesa (validation on): sky drawn by the lens pass at frame 92 (0.110.1: frame 181). 0 validation errors and 0 warnings.
- `check_blackhole.py`: spin 26/26, coldlens 6/6, skyfull 38/38, precisioncard 23/23. `vk_cards` passed. `check.sh job`: 19 quick tests + ui_smoke passed.

## Not done
- The real speed-up cannot be measured here. Mesa's software driver keeps no pipeline data (32-byte cache files). Owner: please run a quick cold-start check with the new release (fresh settings folder, cold AMD driver cache, open the Black Hole Lab at spin 0.9) and time the first clean spinning frame. Before: ~41 s (pc_0.110.0.md).
- Startup still waits for the four start-up helpers (groups, outline, rocks, Glow dots) even when the app opens into another lab. The app builds those programs at startup, and `app.computeOk` depends on them in three labs. Building them later would mean changing those labs. Written in ROADMAP.

## References changed on purpose
- None.
