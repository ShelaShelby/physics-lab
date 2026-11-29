# 0.99.1: Black Hole Lab Kerr principal null rays and grazing thick-disc moving gas (29 Nov 2026)

## What changed
- Principal null rays (B = 0, eta = -(lambda - a)^2): A^2 + 4 a^2 eta = 2 a^2 B, so u+ = u-. Polar::init and kKerrSkyFS now keep theta fixed there, as at eta = 0. Before, rounding gave sqrt of a negative number or 0 / 0: a lost ray (a black pixel on the GPU, no state on the CPU).
- Radial::timeInts at g0 = 0 (case (4), R = ((r + b1)^2 + a2^2)^2): I1 = -ln cos phi - b1 F, I2 = a2 (tan phi - phi) + 2 b1 ln cos phi + b1^2 F (derived here). Before, Q = a2 / g0 divided by 0. New closedStateOf takes the constants directly.
- kKerrSkyFS: the moving gas is timed by rS after the surface's sets (it 12): the crossing's r, or the surface hit's R where there is one (kerr_closed.h gasTimedRadius). Before, the plane crossing's r at it 8 decided, so grazing rays kept the still light. g0 is held to [0, 1e18] (no NaN, no overflow). rS now holds 4 entries: 100,948 bytes inlined, 253 under the limit (121 before).
- Cleanups: the redundant `rad.sub == 4 ? Fc : Fc` removed. disc.cpp says why h(r) uses the generated flux, gas.cpp why the clump keeps the plane's distance. The guide's "What is a model" states that limit.

## Tests run
- New testKerrFixes0991: 90 of 108 principal-ray points and the exact B = 0 ray failed on 0.99.0. Now closedStateAt = mino.h's equations by RK4 (worst 4.4e-9, limit 1e-7), and the exact ray's r, t (tortoise coordinate) and |phi| agree to 1e-12. blackhole: 1277 checks, 0 failed.
- New PLBHSKYGRAZE (check_blackhole.py sky): 0.99.0's shader left all 111 grazing pixels untimed. Now 0 of 111, no NaN.
- check_blackhole.py sky (27), spin (19), gasrow (13), precisioncard (23): 0 failed. toneCompare: worst 0.09 % of pixels over 8 levels (limit 1 %). check_shaders.py: 47 shaders, 0 failed. `check.sh job`: 18 quick tests and ui_smoke passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.99.1 release (kKerrSkyFS changed).

## Not done
- The GPU's g0 = 0 time integrals: 388 to 408 bytes in three forms, 253 left (stop rule). Such a crossing keeps the still light (t = -1). ROADMAP.
- The clump's g_thth dtheta^2 term at the surface: 1,108 bytes in kKerrSkyFS. Documented instead (gas.cpp, guide). ROADMAP.
- The GPU still takes the gas's phi and t at the plane crossing (ROADMAP).

## References changed on purpose
- None.
