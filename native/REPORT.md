# Report: native 0.103.1

## What changed
- The light-path fill runs on a compute-only Vulkan queue of its own, where the device has one. The RX 9060 XT's family 1 is compute-only with 8 queues. A piece no longer holds the frames' queue. PL_VK_ONE_QUEUE=1 keeps the old shared queue. Smaller pieces would not help: a piece's time is set by one ray's latency (64 rays 29.4 ms, 4,096 rays 76.7 ms on the owner's PC).
- Before the change (1400 x 860, fresh settings): pieces took 30.6, 16.6, 60.8 and 59.0 ms, and the worst frames were 55.0, 52.7 and 51.3 ms (acquire). With two queues (validation on) the worst frame was 19.3 ms. The fill was still dropped early.
- No black first picture: the drawing waits only for the pass it needs. Spinning views use the table pass (pKerr) and no longer wait for pLens. Until that pass is ready, the view shows a CPU picture made on the worker. It is at most 320 x 200, one ray per pixel, with the same lensPixel/discPixel/spinPixel and tone.h code as the CPU reference.
- Why pLens is late on a first start: a cold driver cache (kLensFS 2,928 ms), and the lens guard waits for the "lens" helper, which runs after about ten other helpers (about 2.6 s with fresh settings). The helper does not warm the AMD driver cache.
- A 640 x 400 CPU picture took 52 ms and raised real_move's lag to 213-235 ms. At 320 x 200 it takes about 16 ms. A lower priority for the fill's queue was tried and made no difference. It was removed.
- VERSION 0.103.1, changelog entry. ROADMAP: the "first 3 or 4 pieces" line and the "black Black Hole picture ... 2.5 s" line removed.

## Tests run
- Tests first. vk_compare cardFillEarly gets a check that a fill under the limit dispatches every ray. The new part cardFillQueue fails when a frame batch takes over 7.8 ms while a real fill piece runs. On one queue (the 0.103.0 path): worst 184 ms (fails). With the queue: 3,070 batches, worst 1.31 ms (passes).
- check_blackhole.py coldlens (new, ui_blackhole) holds pLens (PL_VK_LENS_HOLD_MS). The 0.103.0 release failed 5 of 6 checks: the held picture was black. 0.103.1 passes 6 of 6: the CPU picture at frame 42, 96.7 % lit, then the lens pass.
- ctest -E ^ui_ on the RX 9060 XT: 20 of 21 passed. vk_cards: 816 checks, 4 failed, the same Orbit rocks and grains as in 0.103.0. 0 validation messages.
- check.sh job steps on Windows: the stray-file guard is clean. check_sources was skipped (no sources checkout). ui smoke: 16 checks, 0 failed.
- pc_tests.ps1 -Parts smoke,bh on the local build: 64 passed, 1 failed. The failure is the known 3c.bh.precision.27 (2.795e-05 rad, unchanged since 0.85.1). 3b.smoke.blackhole.draws passes.
- Hard scenes at 2560 x 1369 (bench_0.103.1_local.txt), against 0.103.0: real_move 1 % low 46.7 → 51.2, its worst frame 36.0 → 22.9 ms. 19 of 20 scenes are within 10 %. blackhole.extreme read 36.6 (42.3) because of one 29 ms frame-thread spike. In two reruns it read 43.3 and 47.3.
- real_move's lag is 145 ms (0.103.0 file: 119 ms; three 0.103.0 reruns: 90, 121 and 198 ms). The CPU picture now shows during the 2.6 s wait, where 0.103.0 showed black. With it switched off, the lag was 103 and 116 ms.

## Not done
- The CPU picture of a spinning view draws the disc only: the sky is black and there is no gas or glare. It shows for about 2.6 s with fresh settings.
- pc_tests.ps1 on the 0.103.1 release: not run yet.

## References changed on purpose
- None.
