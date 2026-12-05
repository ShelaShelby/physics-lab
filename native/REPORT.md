# Report: native 0.103.0

## What changed
- Step 1 diagnosis of blackhole.real_move on the owner's PC (pc_0.102.2.md). (a) The view waited for the GPU's light-path table: no worker request while the check or fill ran ("3750 to 5745 ms: the first fill ... 1,995 ms"; turning and tilting gave 0 new pictures). (b) The 124.7, 122.4 and 120.2 ms acquire stalls are fill pieces of 8,192 rays (127.8, 129.8, 132.7 ms) sharing the GPU queue. (c) The CPU table is not on the frame path (coarse table 8 ms on the worker).
- Feasibility written first: drop a fill that cannot finish within 1 s as soon as its timed pieces prove it, and let the view use the CPU table meanwhile. Expected: lag from about 5 s to about 0.1 s. Kept: CardFill times each piece of 4,096 rays or more with GPU timestamps (IKerrCompute::pieceGpuMs) and drops the fill on a lower bound over 1,000 ms. Requests are no longer held while the card's check or fill runs.
- blackhole.extreme is not the same cause. Its frame spikes and ui.resize_blackhole's were the glare tables made on the frame thread (39.8 and 67.4 ms per new scale). They are now made on a thread of their own (render/async_keyed.h). The CPU veil is shown until they are ready.
- ui.resize_blackhole, the six images: not done (see Not done). Each new size measured: swapchain made again 8 to 78 ms, images about 20 ms.
- VERSION 0.103.0, changelog entry, ROADMAP: the tilt line removed (response.blackhole_tilt 447 and 459 ms on the CPU table, pc_0.102.2), the resize line rewritten, a line for the first pieces' remaining stall.

## Tests run
- New tests first: vk_compare part cardFillEarly fails on the old behaviour ("finished after 2080 ms, 147456 of 147456 rays", 2 of 10 checks) and passes now (dropped after 233 ms, 5,440 rays). blackhole_tests async01030: 11 checks, 0 failed.
- ctest -E ^ui_ on this PC (RX 9060 XT): 20 of 21 passed. vk_cards: 814 checks, 4 failed. All four are Orbit rocks and grains, failing the same way in pc_0.100.3_results.txt. Every Black Hole GPU-against-CPU part passed, including the glare veil.
- Hard scenes, local build, 2560 x 1369 (bench_0.103.0_local.txt), 1 % low fps against 0.102.2: real_move 13.3 → 46.7 (lag 4,981 → 119 ms), extreme 26.0 → 42.3, resize 11.4 → 21.5, true_light_stars 254.1 → 306.3. No scene dropped by more than 10 %. The app's peak memory was 1,027 MB (0.102.2 run: 922 MB).
- pc_tests.ps1 on the 0.103.0 release: results in docs/hardware/pc_0.103.0.md (run after the push, not committed).

## Not done
- The six images kept at the largest size (resize): every pass would need to take a sub-rectangle, for at most about 20 ms of a 40 to 80 ms resize frame. The swapchain remake (the driver) is the larger part. Left in ROADMAP.
- The first 3 or 4 fill pieces still hold frames for 57 to 68 ms before the drop. Left in ROADMAP.

## References changed on purpose
- None.
