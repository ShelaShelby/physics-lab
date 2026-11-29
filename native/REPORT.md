# 0.99.2: Orbit Lab Saturn unlit ring NaN fix, True sunlight for the Sun and belts, celestial mechanics edge cases (29 Nov 2026)

## What changed
- kRingsPart, the unlit face: sh = tau imu exp(-tau m) phi(-u), m = min(imu, imu0), u = tau |imu - imu0|, phi(-u) = (1 - exp(-u)) / u. Every exp argument is <= 0. Before, exp(tau (imu - imu0)) was Inf in float at mu = 0.004 and 0 x Inf gave NaN. The CPU twin is ring_light.h ringDarkShineF.
- True sunlight, Sun followed: the stars' screen white is the Sun's surface luminance (star_light.h starScreenWhite = 1), so no star is drawn. The planets keep the 1 au exposure. The readout says both.
- Feasibility: belt_layer.cpp draws each belt as fixed squares in one colour (CPU and kRocksCS alike). The rocks' light is not modelled, so no honest dimming exists. The dots are markers: drawn with nothing followed and with Even lighting, hidden while True sunlight follows a body, moon or the Sun (true_light.h beltDotsDrawn). The Lighting caption says so.
- nbody.cpp: energy, GR energy, angular momentum and both 1PN forms include the Pluto system when s.pluto (as momentum and centre of mass did). nbodyStepN's buffers are sized by n (n = 10 overran 9-element arrays).
- lambert.cpp transferArc: bracketed bisection after Newton, ellipse [M - e, M + e], hyperbola [asinh(M/e), asinh(M/(e-1))]. solar_system.cpp: substeps from |total|.
- Comments and constants: ring_draw.h sz is polar / equatorial. lagrange.h says bisection only. spin.cpp obliquity 84381.448" (IAU 1976, as iau_rotation.h). alphacen_view.inc 1 pc = 648000/pi au (IAU 2015 B2, as alphacen.cpp).

## Tests run
- New testRingsSunBelts0992 (orbit): 765 float32 points at mu 0.004..0.02, mu0 0.3..0.5, tau 1..3 are finite, >= 0, worst 7.6e-7 from double. 0.99.1's formula is not finite at 651 of them. Wider range (300 points) within 1e-3. No star drawn on the Sun's exposure (9 on 1 au). orbit: 3225 checks, 0 failed.
- New testPlutoDiagnostics0992 (nbody): the ten-body sums written out in the test agree to 0 (Pluto's share of L is 1.3e-5). Accurate step with GR, ten bodies, 100 years: 1PN E 6.5e-12, L 3.5e-12 (limit 1e-11). nbodyStepN n = 10, 100 years: E 2.2e-9, L 1.9e-14 (limits 1e-8, 1e-12, as the nine-body checks). 0.99.1 aborted there (stack overrun). nbody: 70 checks, 0 failed.
- New testNearParabolic0992 (celestial): e = 0.9999 and 1.0001, M 0.01..1, conic and time of flight back to 1e-9. 0.99.1 failed e = 0.9999, M = 0.1 (21 times off). celestial: 420 checks, 0 failed.
- check_orbit_ui.py rings (4), ringslant (7), review085 (35): 0 failed. check_shaders.py: 47 shaders, 0 failed. `check.sh job`: 18 quick tests and ui_smoke passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.99.2 release (kRingsFS changed).

## Not done
- The belts are hidden, not exposed: each rock's light needs its H magnitude (ROADMAP). The hyperbolic bisection is a safety net: Newton converged at the points tested.

## References changed on purpose
- None.
