# Report: native 0.106.1

## What changed
- Collider: `kColliderCS` bursts now decay tau and K± through the full pdg.cpp mode tables, as the CPU does. Three-body decays use a flat Dalitz plot, and muon and lepton modes use massive V-A by accept-reject. Decays in flight are checked against the barrel and the end caps, and KS→π0π0 is included. Angles come from the massive Born cos θ law. Every variable is initialised and there is no implicit int/float conversion.
- Collider text: ISR says 75 % of one beam's energy (37.5 % of √s, √s′ ≥ √s/2). The resolution switch is hidden in Energy Scan. The σ y-label has its own row. The RICH caption is above the box, the box is 200 px, and the ring labels are clamped inside it.
- Atom: the `deuteronFold` R = 0 node now has its `kStep` (the centre was 40x too high). The deformed charge density and dots carry Q0 = Z·shapeMomentRatio(β)·pointProtonMs: the ratio is scaled by pointProtonMs/⟨r²⟩_charge.
- Black Hole: manual exposure keeps L_white at the automatic value (tone.cpp and the 4 shader copies of `cardExposure`). The spin-0 thick-disc surface hit must lie on the slab (CPU `discRayTable`, GPU `lensSurf`). The chip subtitle is shorter.
- Orbit: `kPlanetFS` clamps ce and mu to 0 (no seam at the terminator). Star labels that would cover a planet are hidden. Molecule: `rotLines` uses the chosen isotope's rotor. The key hint reads "1 2 3 4 5 switch lab" in every lab.

## Tests run
- Tests first. On the old build: atom (deuteron 3.339 vs 0.0835, Q0 Ne-20 61.62 vs 57.36), analysis (8 failed), orbit, blackhole b01061 (18 surface hits off the slab, L_white) and vk gpuCollider all failed.
- Now: analysis 785/0, atom 12518/0, orbit 3558/0, blackhole 1316/0, collider 3575/0, app 202674/0 (checks/failed).
- `PL_VK_PART=gpuCollider vk_compare_tests`: 75 checks, 0 failed, 0 Vulkan validation errors. Tau Z0 χ² 45/51, tau 10 GeV 34/49, angles within 5√2 SE.
- UI by hand: check_blackhole sky 27/0, skyfull 36/0, precisioncard 23/0. `check.sh job`: quick 19/19 passed, ui_smoke 1/1 passed.
- Hardware: pc_tests.ps1 on the owner's PC is needed for `kColliderCS` and the tone change on the Radeon.

## Not done
- No new benchmark scene. Nothing new is drawn. The RICH diagram is already drawn in `collider.orbit`.
- The RICH box and the BH chip at 1280x800 were checked by layout arithmetic, not by a screenshot.

## References changed on purpose
- vk_compare gpuCollider ideal burst: 61 bins (√s was on a bin edge with 60). Up to 3 of 2000 events may fall below √s, because a muon can decay in flight. The app's burst also uses 61 bins, and its start-up check allows the same 3 events.
- test_atom0541.inc: the deformed ⟨3z²−r²⟩/⟨r²⟩ and the U-238 across-axis ratio now expect shapeMomentRatio·pointProtonMs/rms², not shapeMomentRatio.
- shading.h `mcewenLunar`: cosE = 0 gives the limit value, not 0.
