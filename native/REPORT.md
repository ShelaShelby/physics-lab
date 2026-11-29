# 0.98.2: benchporkchop stall, Kerr ray fixes, Zeeman and 3j guards, Orbit Lab moons, rings, comet dust (29 Nov 2026)

## What changed
- Benchmark: response.lab_switch.blackhole_orbit shows the Orbit Lab first in its preparation until it is finished (card lines checked, up to 60 s), then the Black Hole Lab, then the timed switch. PLBENCH-PREP prints how long. check_6b.py benchporkchop prints every PLBENCH-WAIT and PLBENCH-PREP line when it fails.
- Black Hole: mino.cpp minoMuMax gives the true polar turning point for vortical rays (q < 0) and avoids the cancellation for q > 0, c3 < 0. rootsOf takes w = 0 at z = 0 (B = 0: exact there, A²/4 = C), and g0 = 0 where both of its parts are 0. The same two guards are in kKerrSkyFS (101112 of 101201 bytes). traceClosed times the moving gas at the surface hit tauS. readout gives photonOrbit(spin, true), also shown in the distance caption.
- Atom: Zeeman Mode::Linear keeps each state on its own level past a crossing. threeJ returns 0 for j < 0 and for j - m not whole. diracOnNote uses defaultN(Z).
- Orbit: moon rings are each moon's Kepler ellipse with the planet at the focus (Earth's Moon: kepler.h ellipseAxes from ELP's place and velocity, GM from JPL; the 13 big moons: moon_sats.h satEllipse; the rest: their table's e). Rings at 1 to 3 px use the real IAU pole and Sun elevation (spin.h ringSunSine). Alpha Centauri's sky follows True sunlight (exposure as at 1 au).
- Comet grains (comet_tail.cpp propagate and kGrainsCS): Newton kept in a bracket [0, B], a hyperbolic start (Vallado's KEPLER), halving when a step leaves it. cosh and sinh stay finite.

## Tests run
- New checks, each failed on the 0.98.1 libraries (scratch runs): nearPole missed (q = -0.81), B = 0 roots NaN, photon orbit 3 at spin 0.9, 474 of 474 moving-gas hits off the surface, 6 of 12 sungrazer grains NaN, Zeeman shift off by 1.37 cm-1, 3j(1 ½ ½; ½ -½ 0) = 0.408, 7 of 110 Dirac notes off. ringslant at 2.65 px: mu0 0.34 (real 0.134) on 0.98.1.
- Now: blackhole 12 new checks, atom 12434, orbit 3213 checks, all passed. `check.sh job`: 18 quick tests and ui_smoke passed.
- By hand: check_shaders.py (all compile), vk_cards, check_6b.py benchporkchop (2 checks: switch 2.0-2.1 ms, the Orbit Lab first for 0.3 s), check_orbit_ui.py ringslant (7, one new), check_blackhole.py sky (26) passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.98.2 release (kKerrSkyFS and kGrainsCS changed).

## Not done
- The CI stall still does not reproduce here (1 core, LP_NUM_THREADS=1: 3-7 ms). The fix makes the one-time Orbit Lab work preparation. GitHub ui-1 confirms it (ROADMAP).
- kKerrSkyFS still times the moving gas at the plane's crossing: it needs the polar G at a general Mino time, with 89 bytes of room (ROADMAP). The ray lambda = a, eta = 0 (R = r^4) stays Lost (ROADMAP).

## References changed on purpose
- None. The moon rings test needs e > 0 only in the 1800-2100 fit: JPL's mean-element table prints e = 0 for Deimos, Triton and Charon.
