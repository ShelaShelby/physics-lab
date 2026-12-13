# Report: native 0.119.0

## What changed
- 0.118.0's red check_shell.py gpuhelper_two: the Collider's helper took 18.7 s on the software driver (pipeline 3.3 s, first small run 14.9 s: llvmpipe compiles the machine code at the first dispatch). GitHub's runner passed the 30 s limit, so the collider was switched off. Locally 300 frames also ended before that helper finished. Fix: the collider gets the 180 s limit of the other large shaders (lens, sky). A test switch PL_HELPERS_SETTLE keeps the app open until the helper queue is empty. Tried and dropped: the helper's pipeline cache for the card's second build (no gain on llvmpipe) and [[dont_unroll]] on kColliderCS's channel loops (22 s, slower).
- Sun granulation: the contrast now falls towards the limb as Wedemeyer-Böhm & Rouppe van der Voort 2009 Table 2 (19 mu bins, 3 bands) shows. It is Mathew et al.'s deconvolved disc centre times the table's ratio. kPlanetFS gets 19 nodes (uGranC[19]), the CPU twin uses the same interpolation (sun_surface.h granContrastRgbAt).
- Sunspots turn differentially: Omega = 14.381 − 2.72 sin²(lat) deg/day sidereal (Jha et al. 2021, Kodaikanal) against the Carrington rate 14.1844 (sunspots.h spotTurned). The card line, About and the changelog say so.
- belts.cpp, belt_layer.cpp: 6.2832 replaced by 2π (Oort azimuth, the unused Trojan sway phase).
- Sources saved (private repo, SOURCES.md, extracts for the two used): arXiv 0905.0705, 0804.4230, 2101.01941, 1210.4727, 2305.07190, 2507.22258, 2207.13495, 2612.04525. check_sources: ok. VERSION 0.119.0.

## Tests run
- Written first: tests/test_orbit0119.inc. Against 0.118.0 it does not build (28 errors: no kGranClv, granContrastRgbAt, spotTurned). Now: orbit_tests 3625 checks, 0 failed. rms at mu = 0.3 is 0.066/0.089/0.118 (r, g, b) against 0.121/0.165/0.216 at the centre, within 6 % of the source.
- test_app: a new check that the collider's helper limit is 180 s.
- check_shell.py gpuhelper_two by hand: failed on 0.118.0 here (collider missing), now 5 checks, 0 failed, 31 s. check_orbit_ui.py sun094 19 of 19 (GPU vs twin: 1015 of 334800 pixels over 8 levels) and review085 35 of 35.
- `check.sh job`: quick 19 of 19, ui_smoke 1 of 1.

## Not done
- Only part of the requested list was done in this job. These are in ROADMAP with the saved sources: rings (per-ring colours, phase laws), Earth (Robinson 2025, twilight, sunglint), Venus and icy moons, the colour moon mosaics, Alpha Centauri's limb darkening (Claret 2000 is reachable on a VizieR mirror), EIH 1PN, J2 and massive asteroids, librating Trojans, taxonomic belt colours, comet physics.
- No granulation skewness or faculae: the paper gives them only as figures. Spot morphology still needs the DPD. The 2π fix has no failing test: the difference (1.5e-6 rad) cannot be told apart in 3,000 random points.
- pc_tests.ps1 on the owner's PC is recommended: kPlanetFS changed (uGranC is now an array of 19).

## References changed on purpose
- None. check_shell.py gpuhelper_two keeps all its checks; it only waits for the helpers to finish (PL_HELPERS_SETTLE).
