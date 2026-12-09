# Report: native 0.107.0

## What changed
- Calculator (ui/calc_panel.cpp): the answer is at the top, in a box of fixed height. The height is the taller of a 4x4 grid (kron(sigmax, sigmaz) at the grid's digits for the width) and 3 lines of error text. It is 146 px at 1280 x 800. The keys do not move between a number, a 4x4 matrix and an error.
- Feasibility: at 880 x 560 the panel is about 360 px tall, so no box leaves the keypad on screen. 0.106.3 also cut the last key row there. The box then takes its least height (102 px, the 3 error lines). A matrix scrolls inside it and the panel scrolls to the keys.
- Unit chips: calc::conversionChips (app/calc.cpp) offers up to 4 units: the "also" units and, for an energy, cm^-1, THz, K and nm. Each value is calc::evaluate of "<line> to <unit>", with the "also" range rule (0.01 to 10^6). calc::lineInUnit finds the old "to" with the tokenizer's TT::To and replaces it.
- The notes stay under the chips. Show working (open at first) has Read as, the constants with sources, "also", ans and the variables. Examples, Formulas, History, Constants and units, How to write things are folded rows. Keep is the primary button.
- After Enter or Keep the line stays, all selected (a new box id and an input callback). Typing or a key replaces it. A key or chip tap puts the cursor at the end with nothing selected.

## Tests run
- New checks on 0.106.3: check_5k.py calc failed 6 of 18 (no answer box, no chips, typing 2 after Enter gave "hP c / 500 nm2"). calc_tests did not compile (no conversionChips).
- Now: calc_logic 1045 checks, 0 failed. The chips match the SI's exact h, c, e, k: 2.4796839687 eV, 28775.54 K, 20000 cm^-1, 599.584916 THz.
- check_5k.py calc by hand: 22 checks, 0 failed, 31 s.
- check.sh job: quick 19/19 passed, ui_smoke 1/1 passed.

## Not done
- No new Hard benchmark scene. The panel is Dear ImGui widgets and adds no GPU drawing.
- Lines with notes push the keys down by the notes' height, because the notes sit above the line (the agreed order). In ROADMAP as owner decides.
- Hardware: none needed. The owner can check the look on the PC.

## References changed on purpose
- check_5k.py calc: the taps on a formula and on the history now scroll the panel first (wheel at 400,600 before each). They are below the answer, the keypad and Show working. The run is 84 frames (was 80). No check dropped.
