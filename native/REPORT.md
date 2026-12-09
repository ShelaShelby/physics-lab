# Report: native 0.106.3

## What changed
- Atom: nuclearMassMe takes the unrounded AME2020 B/A from ame.h. The deuteron is no longer 0.57 keV heavy.
- Orbit: kPorkchopCS drops a cell whose time of flight misses by more than 1e-3 relative. Converged cells reach 4.7e-4 at most on llvmpipe. Saturn's ring cards give the Cassini UVIS means (PDS COUVIS_8001, Colwell et al. 2010): B 3.27, Cassini Division 0.148. A released turn coasts with momentumCoastSeconds, the exact integral.
- Molecule: H2 uses Woolley, Scott & Brickwedde 1948 eq. 2.17-2.18 (B, D, F, H, tail). F(1) is 118.480 cm-1 against Hoelsch 2019's 118.487 (was 118.455). The rising-top limit comes from the paper's own G_v.
- Black Hole: kKerrSkyTracePart has the g0 = 0 form of case (4)'s time integrals (also rewritten in Radial::timeInts). The moving gas's polar G_phi and G_t are taken at the thick-disc surface hit, not at the plane crossing.

## Tests run
- New tests on 0.106.2 with the new tests copied in: orbit and rotation did not compile (momentumCoast, Ring::tau, Measured::fv0). atom 4 of 12,529 failed (the 2 new checks and the 2 Dirac hybrid checks). blackhole 2 of 1,331 failed (the g0 = 0 form and the polar timing). vk_compare's porkchop source check and check_blackhole sky's moving-gas probe fail on 0.106.2 (45,515 of 51,686 timed pixels over the limits).
- Now: atom 0 failed, orbit 3568/0, rotation 722/0, blackhole b01063 0 failed (g0 = 0 closed forms against Simpson: 1.5e-14), vk_compare 27/0 with 0 validation errors.
- check_blackhole.py sky by hand: 28 checks, 0 failed. The probe has 1 pixel over in 49,164 (a fold of the surface root), within the 1-in-10000 rule of the other moving-gas check.
- check_sources.py: ok. check.sh job: quick 19/19 passed, ui_smoke 1/1 passed.

## Not done
- No GPU view reaches a g0 = 0 ray or an unconverged porkchop cell (none in 10 grids on llvmpipe). Those two fixes are tested by CPU quadrature and by source checks.
- Hardware: pc_tests.ps1 on the owner's PC is needed for the shader changes (kPorkchopCS, kKerrSkyTracePart).

## References changed on purpose
- test_atom nuclearMassNew: the reference now uses the unrounded ame() row. The old rounded one made 2 Dirac hybrid checks fail at 1.2e-11.
- test_rotation: risingTop(H2) is 23, not 25 (Woolley's G_v and his validity limit of 25,000 cm-1). H2 left the Huber & Herzberg constants loop.
- test_rotation testOrthoPara: Table 12 is checked against its own c2 = 1.4384 cm K (p. 380). The lab uses today's c2. The limit 0.00193 is the measured 0.00191 plus 1 %.
