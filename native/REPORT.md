# Report: native 0.104.0

## What changed
- New fifth lab, the Collider Lab (src/collider/, library collider_core). e+e- events at lowest order: PDG 2025 Review 51 eqs. (51.1)-(51.3), (51.8), (51.24), (51.25), with photon-Z interference as helicity amplitudes. Masses, widths, lifetimes and branching fractions come from the PDG 2025 tables (saved in physics-lab-sources, extracts in data/collider/).
- Decays use measured fractions and exact lifetimes (beta gamma c tau). Tau and muon decays follow V-A. An ideal detector steps the helices in the field, records silicon and muon hits and calorimeter deposits, and computes the missing pT and the pair mass.
- The picture is drawn on the GPU through the 2D renderer: 3D cut-away (drag to turn) or end-on view, zoom to 2000x. The card shows the clicked track or deposit. Controls: energy and presets, field 0-4 T, process, layers, "Model limits". About lists the sources.
- Wiring for five labs (prefs, tabs, key 5, Space = Collide, settings popup). A Hard bench scene collider.orbit (tau pairs at 10 GeV, field dragged 0.5-4 T, a new event every 0.4 s).
- vk_blackhole destroy() now frees cpuTex_ (the 0.103.1 ui_smoke validation error).
- VERSION 0.104.0, changelog, README, ROADMAP (Collider Lab section), CLAUDE.md (five labs), DECISIONS.md.

## Tests run
- Tests first: collider_physics (tests/test_collider.cpp, new, quick) 3349 checks, 0 failed. It checks the quoted numbers against the extracts, CODATA 2022, the cross sections against the review's formulas, conservation at B = 0, 2 and 4 T, the helix radius, time dilation, Michel's moments, the settings and the picking.
- check_shell.py collider (new, ui_shell): 8 checks, 0 failed. smoke: 5 labs draw.
- check.sh job: quick 19 of 19 passed, ui_smoke passed (five labs draw). check_sources: ok (847 manifest lines, 112 extracts). app_tests after the VERSION change: 202661 checks, 0 failed.
- pc_tests.ps1 on the owner's PC is recommended: smoke with five labs and the collider.orbit bench scene at 255 Hz.

## Not done
- Event tracking runs on the CPU: about 0.2 ms mean, 1.3 ms worst on the build machine, only when the event or field changes. Drawing is on the GPU. Moving it to the GPU is in ROADMAP with part 2.
- Parts 2 and 3 (Discovery Mode, burst histogram, Data panel fit, Learn guide, resolution, Cherenkov light). The lab has no guide yet.
- Doubtful values: PDG 2025 G_F = 1.1663785e-5 GeV^-2 is used. CODATA 2022 gives 1.1663787e-5. The e and p masses come from CODATA 2022, not the MC table's older 2018 values.

## References changed on purpose
- test_app.cpp and test_shell.inc: the lab count is 5, labName(4) is "Collider Lab", the tab ids for lab 4, About says five labs, the bench lists have 21 and 76 scenes with collider.orbit after blackhole.equations. All follow from the new lab.
