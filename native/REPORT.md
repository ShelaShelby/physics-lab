# Report: native 0.120.0

## What changed
- Rings (CPU and GPU, kRingsPart): Saturn's A, B and C rings and Uranus's rings brighten towards phase 0 by Deau et al. 2009's linear-exponential surge (Table 3). Jupiter's dusty rings take Hedman & Stark 2015's three Henyey-Greenstein terms (G ring, Table 7). Cassini Division and Neptune stay even. New orbit/ring_phase.h. The phase angle is 2 atan2(|s - v|, |s + v|).
- Earth: full disc 0.226 (Robinson 2025, V band; was Mallama 2017's 0.434, drawn 0.208). The map's factor is 2.1269, solved so the disc with clouds and air gives 0.226. The air now has twilight: the column above the Earth's shadow is integrated in 24 steps, x = 1 - (1 - x_s) v^3. It is continuous across mu0 = 0 and ends 2.96 degrees past the terminator. The air table is 64 rows in ln(1 + m), up to 4 horizon air masses.
- Moons: Io, Europa, Ganymede, Callisto, Rhea and Triton take Deau 2009's surge (kPlanetFS uSurge). Europa, Rhea and Triton now reach 0.68, 0.70 and 0.72 (reached = true). map_albedo_scale.py has a 'surge' law; its new factors are in planet_maps.cpp.
- Alpha Cen A, B and Proxima: Claret 2000's four-coefficient law per channel (B, V, R for b, g, r) replaces grey Eddington, on CPU (orbit/alphacen_limb.h) and GPU (kFragmentShader mode 3, uStarLd[15]). Each channel is scaled so the disc keeps its colour. starLimbEddington is removed.
- Sources (private repo, pushed): Claret 2000 tables from the VizieR mirror, Hedman & Stark 2015, Robinson 2025's text, and the USGS mosaics page. SOURCES.md, extracts, About, guide, changelog and VERSION 0.120.0 are updated.

## Tests run
- Written first: tests/test_orbit0120.inc (sections a-e). On 0.119.0 it does not build: alphacen_limb.h, ring_phase.h and moonSurge are missing. Its run on the first new build also failed 18 checks (twilight 0, Europa, Rhea, Triton, Earth). Now orbit_tests: 3637 checks, 0 failed. The first Windows run failed the Table 7 check: Windows checks the extract out with CRLF. The check now drops the \r. It passes on a CRLF copy here.
- vk_compare_tests, new part starDiscs0120: the three star discs on Vulkan against Claret's law, within 1 % of pixels over 8 levels, and the edge redder. 11 checks, 0 failed, validation 0 errors.
- check.sh job: quick 19 of 19, ui_smoke 1 of 1. ui_orbit_card (563 s) and ui_orbit (386 s) passed. check_orbit_ui.py planets by hand: 36 checks, 0 failed (Europa 0.78 %, Earth 0.25 % of pixels over 8 levels). check_sources: ok (936 lines, 139 extracts).

## Not done
- Per-ring colours: Hedman 2013 gives the VIMS spectra only as figures and Shkuratov parameters, so kRingTint stays one tint. The dense rings' multiple scattering needs a single-scattering albedo and phase function, not saved. Cox & Munk sunglint and the ozone tint: the PSG handbook URL answered 404 on 13 Dec 2026, and no open text of Cox & Munk was saved. All in ROADMAP.
- Venus: both saved papers give only disc-integrated or UV values, and Venus has no map. Colour moon maps: USGS's catalogue calls its Io colour mosaics false colour (violet, green, 756 nm; page saved), and no true-colour mosaic of Europa, Ganymede or Callisto was found. Both are in ROADMAP.
- With the surge, Europa's and Rhea's maps clip in about 63-65 % of their pixels at full phase (display mosaics; only the mean is measured).
- pc_tests.ps1 on the owner's PC is recommended: kPlanetFS (24-step air, uSurge), kRingsPart (surge) and kFragmentShader mode 3 (uStarLd) changed.

## References changed on purpose
- Earth's reference albedo 0.434 (Mallama 2017) is now 0.226 (Robinson 2025, V band), with reached = true. The 0.77.0 print and planet_maps.cpp say so.
- The 0.98.0 terminator check ("no step at mu0 = 0", air zero past it) and the Eddington star-disc check are removed: twilight and Claret replace them. The night-side check now uses mu0 = -0.06, past the twilight's end.
- 0.99.3 "Earth (factor 1) keeps its bytes" now checks that Earth's colours are scaled and its cloud alpha is kept, because the factor is no longer 1.
- The moons' factors in map_albedo_scale.txt changed (surge law). For example, Io went from 7.5682 to 5.6917.
