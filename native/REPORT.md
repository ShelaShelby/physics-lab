# Report: native 0.107.4

## What changed
- ui_atom_card failed on 0.107.3. The Atom card's start-up check starts 17 batches at once: the Slice's 7 planes, its Dirac program's 6 and the Stark cloud's 4 (n = 6 was added in 0.107.3). VkAtomCard took at most 16, so the 17th beginStark returned 0. The check then said "could not be started" and the Slice, Dirac and Stark clouds fell back to the CPU.
- VkAtomCard (render/vk_card.cpp) now has kMaxAtomJobs = 32. It replaces the literal 16 in beginSlice, beginDirac, beginStark and beginJumpRead.
- Nothing else was sized to 16. VkCards makes a new descriptor pool when one is full. It has 8 command slots in flight and waits on the oldest fence when all are busy. The other 16 in the file (line 1931) is a different class and was left alone.
- VERSION 0.107.4 and a changelog entry.

## Tests run
- Before (0.107.3 build): check_atom_chip.py card 9 of 19 failed, carddirac 1 of 3 failed, cardstark 1 of 4 failed. Each failure said the check did not pass ([]).
- After: card 19 checks, carddirac 3, cardstark 4: 0 failed.
- The same three parts again with PL_VK_VALIDATION=1 added to every app start (a wrapper around shell_lib._run_app): 12 runs with the layers on, 0 validation errors. The 2 card_die runs stop the app on purpose, so they print no summary line. Their stderr has no error lines.
- check.sh job: quick 19 of 19 passed (318 s), ui_smoke passed (18 s).

## Not done
- No new drawing, so no new benchmark scene. No owner's PC run is needed.
- Io (check_orbit_ui planets) is still 0.78 % GPU-darker at its edge. It is in ROADMAP.

## References changed on purpose
- None.
