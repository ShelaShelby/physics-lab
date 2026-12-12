# Report: native 0.110.3

## What changed
- `kKerrSkyFS` takes about a third less time on the RX 9060 XT (2560 x 1369): 7.5 to 4.9 ms without moving gas, 8.8-10.1 to 5.9-6.8 ms with it. The lost 2 ms came from 0.106.3 (186 to 208 registers; above 192 the card runs three waves instead of four), not 0.110.0. Each loop copy holds its own sets' code only, the AGM stops at what a float can hold, and values of the two radial cases share registers: 216 to 191.
- Its SPIR-V is 36 % smaller, and the lens and the sky make one pipeline each, not two. Cold start to the first clean spinning frame: 24.1 to 11.2 s.
- The `gpuhelper` part is now three (`gpuhelper`, `gpuhelper_two`, `gpuhelper_bh`), all in `ui_shell`.
- The lens and sky helpers may take 180 s (30 s before): slow PCs could lose the card's sky on a first start. On Windows the five `kKerrTableCS` variants no longer run again at every start (a line-ending fault).
- Test switch `PL_VK_CARD=integrated|discrete`. With it, all five labs run on the two-core Radeon chip in the owner's processor: 0 validation errors, the sky pass 416 to 220 ms.
- VERSION, changelog, DECISIONS (GT 1030 DDR4 and UHD Graphics 600), ROADMAP, TESTS.md, `docs/hardware/pc_0.110.3.md`.

## Tests run
- The processor's tests: 21 of 21 passed (`blackhole_tests` with the new `testAgmStop1103`, `app_tests`, the shader check among them).
- Owner's PC, `pc_tests.ps1`: `bh` every picture and accuracy number as in 0.110.0 but two last digits of one view; Hard benchmark `thick_spin` 87.9 to 121.5 fps, `everything` 70.7 to 88.8. The three helper parts by hand: 47, 17 and 17 s, 0 failed.

## Not done
- No GeForce GT 1030 or UHD Graphics 600 was at hand. The resting picture in strips for such cards is in the ROADMAP.
- Still failing on the owner's PC, as before: `3c.bh.precision.27` (2.795e-05), `3b.smoke.orbit.draws`, four rock and grain checks of `vk_cards`. New there: "card fill on its own queue" in three of four runs (one batch in about 2,000 is late). Its program is unchanged; the cause was not found.

## References changed on purpose
- None.
