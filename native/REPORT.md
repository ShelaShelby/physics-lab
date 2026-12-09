# Report: native 0.107.3

## What changed
- CI flake (check_5k celestial, cardstate=0): PorkchopRunner::start() could find the GPU guard's turn held. The CPU grid then finished, celestialTick stopped polling, and the card's check never started. stepping() now stays true while a wanted start waits. Reproduced under 6 busy loops: the 0.107.2 app failed, the new one passed 19 of 19.
- Atom M1-M3: no 90 % outline or readout on a Stark cloud, targets() empty for a Stark cloud (with a message), Dirac emission shares weighted by S E^3 (absorption stays S). phaseRingHidden for Dirac clouds, radial P(r) in a0 integrates to 1 (radialGraphInA0), Stark and Dirac view notes and Learn text. GPU parity: Stark n = 6 and deuteron M = 0.
- Molecule M4-M7: the + stepper and rotLevel stop at risingTop (J = 23 for H2). The ladder steps by 2 for CO2 and O2 and windows round the busiest and the chosen level. IR axis starts at min(300, lowest band - 50). compareMade checks the made surface's ESP (NaN agreement included) and its normals. vkSurface has a pot = false case. Partition::cut uses the last allowed level, shown in the UI. Aromatic text, / (2J + 1), O2 B0 D0, IR sums over components.
- Black Hole chip suffix and four captions. Collider: pm <= 0 ends at once (End::Rest), "higher" when ISR raises the cross section. Orbit: four kLook texts. Data panel dof = 0 guard. Calculator recipes for Black Hole and Collider.
- planet_picture compares each body up to kPlanetFS's smooth edge (d <= 1 - fwidth(d)), not 0.95. The edge pixels are mixed with the sky by coverage, which the twin does not draw.

## Tests run
- atom_tests 12541 checks, molecule_tests 690, collider_tests 3599, calc_tests 1081: 0 failed. The new tests call functions 0.107.2 lacks (radialGraphInA0, partitionCut, End::Rest, the recipes), so they do not build there. They were not run against the old behaviour.
- vk_compare_tests (surface, nucdens, slicejump): 52 checks, 0 failed, 0 Vulkan validation errors. Made-surface ESP at 0.11-0.18 of its limit, normals at 0.013.
- check_5k.py celestial: 19 checks, 0 failed. check_orbit_ui.py planets: 30 checks, 0 failed.
- check.sh job: quick 19 of 19 passed (333 s), ui_smoke passed (20 s). After a last fix (nucdens_check's axis copy, a UB loop in this job's own edit): vk nucdens 19 checks, check_6c nucdenscard 4, atom_tests again: 0 failed.

## Not done
- Io (check_orbit_ui planets) is GPU-darker from r = 0.90 outward: 2979 of 383136 pixels, 0.78 % (limit 1 %). Cause not narrowed (suspect: mip level from 2x2-block derivatives at grazing angles). In ROADMAP. With d <= 1.0 and no edge rule, Mars (1.5 %) and Io (1.0 %) failed, mostly on the edge pixels.
- Dirac emission shares use nonrelativistic line strengths times E^3. The relativistic radial integrals are left out (the jump text says so).
- No new drawing, so no new benchmark scene. No owner's PC run is needed.

## References changed on purpose
- test_atom0493.inc: the 3d3/2 -> 2p emission share was 5/6 (line strength only). It is now 5 E1^3 / (5 E1^3 + E2^3) with the lab's Dirac energies (0.9128), as emission goes by A ~ E^3 S.
- check_atom_chip.py: the Stark GPU check has 4 cases, not 3 (n = 6 added).
