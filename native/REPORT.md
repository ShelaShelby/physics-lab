# Report: native 0.121.0

## What changed
- CI: ui_orbit_card (563 s in 0.120.0) is split. ui_orbit_card keeps rings, ringslant, airedge, nightside and cardlines. ui_orbit_card2 has flyby, planets, review085, sun094. No check dropped. The ui-orbit-card shard runs both.
- Real: with relativity on, the full EIH 1PN equations between all bodies with mass (Folkner et al. 2014 eq. 27). The Sun's J2 (DE441 header) along its IAU pole, always. Ceres, Pallas, Vesta and Hygiea pull (gm_de440.tpc GMs, Horizons 2026-01-01 states). Measured vs Horizons, GR on: Mercury 5.2, Venus 1.9, Earth 20.9, Mars 25.6, Jupiter 189.6, Saturn 5.8, Uranus 350.3, Neptune 1675.4 km (0.120.0: 24.2, 4.2, 13.2, 123.9, 377.1, 359.0, 133.2, 1435.7). Switching parts off: J2 brings Mercury from 31 to 5 km; the asteroids help Mars, Jupiter, Saturn and Ceres but cost Earth 8 km, Uranus 218, Neptune 240 (the rest of the belt is missing). Ceres 9323 to 524 km.
- Trojans librate about L4/L5 (linear theory, period 147.4 yr, lagrange.h) on CPU and GPU. The GPU gets sin and cos of nu t in double (uLib); each rock stores A cos p and A sin p.
- Belt colours from reflectance under D65 and CIE 1931: main belt Bus-DeMeo means weighted by SBDB albedo and class (#858079), Trojans D type (#66625d), Kuiper belt Hainaut 2012 slope 19.86 %/100 nm and albedo 0.083 (#71685d). One display scale keeps the main belt's old luminance.
- Comets (CPU and kGrainsCS): ejection 139 sqrt(beta) m/s (Liu & Liu 2024); production by the water-ice g(r) (Horizons manual constants) instead of the 4 AU switch; Poynting-Robertson drag as kicks round two exact Kepler drifts. The reach is the farthest of each release's largest made beta.
- Sources pushed to the private repo (Folkner 2014, Will 2014, Liu 2024, Sekanina & Kracht 2017, Moro-Martin 2012, Horizons manual, Bus-DeMeo, Hainaut 2012, Mueller 2020, Wikipedia nodal precession). Public: gm_de440.tpc, header.441, Horizons Pallas/Vesta/Hygiea, SBDB taxonomy replies, 10 extracts.

## Tests run
- Written first: tests/test_orbit0121.inc. On 0.120.0 it does not build (kSunJ2, sunPoleEcliptic, belt_colour.h, grainPropagate missing). EIH binary: periastron ratio 1.00020 to Will 2014 (106). J2 node: ratio 1.00000. 14 bodies with J2, 100 yr: energy 1.8e-13, momentum 3.7e-14. Trojans 1926-2100 at Horizons' Jupiter: 0 of 26,400 outside their room. Drag dh/h -3.418e-5 (want -3.418e-5).
- orbit_tests 3591/0, nbody_tests 72/0, jpl_tests 62/0, moon_real_tests 0 failed, celestial_tests 0 failed, vk_compare_tests 987/0 (rocks worst 0.00016 points, grains 0.00025), app_tests: 202809 checks, 0 failed. check_sources: ok (955 lines, 149 extracts).
- check.sh job: passed (19 quick tests and ui_smoke, 6 min 12 s). ui_orbit_card passed in 214 s. ui_orbit_card2 passed in 371 s with cardlines (91 s), about 280 s without it (limit 900).

## Not done
- Parker spiral for the ion tail: no formula found. The Wikipedia pages "Parker spiral" and "Interplanetary magnetic field" (13 Dec 2026) give none. The gas tail stays along the aberrated wind. In ROADMAP.
- 1/r^2 light on the belt dots and per-rock colours: one mean colour per belt (ROADMAP). Rest of the belt mass, solar wind drag on grains, other ices: ROADMAP.
- Doubtful value: Folkner 2014 Table 9 prints the Sun's pole RA as 268.13 deg. IAU (pck00011) has 286.13; the app uses 286.13. DE430's J2 2.1106e-7 differs from DE441's 2.1961e-7; the app uses DE441's.
- pc_tests.ps1 on the owner's PC is recommended: kRocksCS (uLib) and kGrainsCS (drag, uGrainK) changed.

## References changed on purpose
- test_jpl guards, real_errors.h quoted errors, test_moon_real Earth guards, the Real note and Pluto/Ceres/Eris card numbers: re-measured for the new model (numbers above).
- test_nbody: the GR-on barycentre check now tests Folkner 2014 eqs. 1-4 (the 1PN centre moves uniformly: 8.5 mm off its line). The Newtonian centre is not an EIH constant (4.1 m). Energy/L sums and the Bug #12 step include the asteroids and J2.
- test_orbit comets: grains made by g(r)/g(q) (5270 of 6400 at Hale-Bopp's perihelion), places against a fine RK4 run with drag (5 % of the drag's shift; 3 % measured), and the new reach. Old rock libration formula replaced in rock_reference.h, vk_cards.inc, test_rocks.inc. test_shell's comet card line.
