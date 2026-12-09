# Report: native 0.107.1

## What changed
- Collider, phi -> kaons: discovery.cpp defaultMassRange runs from 0 to 1.15 sqrt(s) for PhiKaons and for the natural mix up to the phi window's top (M + 4 Gamma). 0.107.0 put 98.6 % of the events below 0.85 sqrt(s) (1 bin filled). Now 0 % outside, 38 bins filled.
- Collider text: axisTickLabels (fewest decimals that keep each tick within 1/20 of a step) and energyText (J/psi Gamma "92.6 keV"). Channels more than 10 % of their resonance's mass off peak (ee_sim.h farOffPeak, the lab's choice) are not listed under Cross sections here.
- Feasibility M1: the saved Review 51 lines give no phase convention for gamma + V, so option (a). Controls, Discovery Mode and the guide say phi, J/psi and Upsilon(1S) are added incoherently. They give the convention-free bound 2 sqrt(sigma_bg sigma_res) (Cauchy-Schwarz) from the lab's own sigma: 8.2 % of the J/psi peak, 20 % of the Upsilon(1S) peak (mu+ mu-).
- Feasibility M3: Review 35 (saved copy) has only per-experiment tables (Table 35.13, Sec. 35.12). ResolutionParams stays and is labelled an illustrative model in discovery.h, Discovery Mode and the guide. No new source, so About and SOURCES.md are unchanged.
- Guide: the "every number is measured" line now separates measured values (PDG 2025, CODATA 2022) from the lab's choices. It also covers the natural mix and unpolarised, independent tau decays. Icons: layers ◎, curve ↻ (both in the font chain). The Cherenkov title is shorter.
- UI: the fact line hides while the lab's guide is open. Atom decay lines wrap short of the nuclide label, or move above it. Orbit ring labels are drawn after body labels and skip one that touches a placed label. True sunlight says "about the same sunlight" for a ratio that rounds to 1.0.

## Tests run
- On 0.107.0 (worktree with the new tests): orbit_tests 4 of 3574 failed ("1.0 times less/more"). vk_compare gpuCollider failed "phi -> kaons: at least 10 dof (1)". collider_tests did not compile (no axisTickLabels, energyText, farOffPeak). The old library gave 98.6 % outside.
- Now: collider_tests 3592 checks, 0 failed. orbit_tests 3574 checks, 0 failed. PL_VK_PART=gpuCollider vk_compare_tests: 77 checks, 0 failed, phi -> kaons chi2 45.8 for 42 dof and 49.7 for 48 dof, 0 validation errors.
- check.sh job: quick 19/19 passed (font_coverage included), ui_smoke 1/1 passed. check_shell.py collider by hand: 14 checks, 0 failed.
- By hand, headless 1280 x 800: the Atom Lab fact line is shown with the guide closed and left out with it open ("guideopen 1").

## Not done
- The decay-log placement could not be reproduced headless. No decay fired for Be-8 or Po-212 in 150 frames. The nuclide label was at (242, 641, 163, 18) points at 1280 x 800 and (42, 396, 163, 18) at 880 x 560. The log block is now logged as PLATOMBOX decaylog=. In ROADMAP.
- Orbit ring labels against planet labels have no automatic check (the body labels are not logged). No new UI check: the owner's PC can confirm.
- The Atom guide still uses 🧲 (not in this job's files). Coherent interference and tau spin correlations are in ROADMAP. No new GPU drawing, so no new benchmark scene.

## References changed on purpose
- None. vk_compare gpuCollider gained a dof >= 10 check for phi -> kaons. No expected value changed.
