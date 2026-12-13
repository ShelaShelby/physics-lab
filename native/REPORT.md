# Report: native 0.115.0

## What changed
- Star colours from the Pickles (1998, PASP 110, 863) UVKLIB dwarf spectra: 36 solar-metallicity FITS files from STScI CDBS (VizieR and the paper were not reachable), saved in the sources repo. `tools/star_colour.py` writes `orbit/star_spectra.inc` (exact 32-bit values) and `star_colours.inc`.
- `orbit/star_spectra.h`: templates sorted by synthetic B-V (Bessell 1990, SVO Vega zero points). A star of B-V x is two neighbours mixed so the mix's B-V is exactly x. CIE sums run over the spectrum's own 5 Å points. Outside 1150-24950 Å a Planck tail at Mamajek's Teff for the type.
- Black Hole Lab: `starSeen(bv, f)` shifts the spectrum, f^5 S(fλ), instead of a black body at the eq. (14) temperature. `starSeenBucket` reads a table (f 0.9-10, 1025 nodes, within 1e-4). It is built once on a worker at start-up (about 75 ms on 4 cores). `bvTemperatureK` is gone.
- Texts: About (Pickles entry, Ballesteros marked as replaced), Orbit Lab learn text, Black Hole guide, changelog. ROADMAP: the two hot-star lines removed, the audit items and the located sources added.
- GPU: no shader reads star colours. Star dots are drawn by the GPU with colours passed per dot, the same on both paths.

## Tests run
- Written first (they did not compile on 0.114.0): `testStarColours0115` (synthetic B-V recomputed, table and sky buckets against CIE sums written in the test, hot stars bluer than the eq. (14) black body), the new star part of `testCameraShift` (f = 1 identity, f 0.5-8.9 against an independent integration, table within 1e-4).
- orbit_tests 3,610 checks, 0 failed. blackhole_tests 0 failed. check_sources: ok (906 manifest lines, 121 extracts).
- `check.sh job`: quick 19 of 19 (blackhole_physics 512 s), ui_smoke 1 of 1 passed (8.9 min). No UI check reads star colour values, so none was run by hand.

## Not done
- Giant and supergiant spectra: the catalogue has no luminosity class in the app. Dust reddening is not taken out. Both are stated in the app.
- Real-GPU and 255 Hz check: colours only, no new drawing and no new bench scene. pc_tests.ps1 is not needed for this job.
- Doubtful values: the Pickles templates' synthetic B-V is bluer than Mamajek's for the same type: mean -0.047, rms 0.069. O5V -0.413 against -0.323 (and -0.317 for a black body at 41,400 K), B0V -0.374 against -0.301, M5V -0.184, M6V -0.210. Source of the reference values: Mamajek 2022.04.16 (data/stars/eem_dwarf_2022.extract.txt). The paper's own colours could not be read (ROADMAP).
- STScI's README says only about half the types have measured light beyond 10,620 Å. So shifts above f = 1.28 partly use Pickles' infrared fill for those types (said in the app).

## References changed on purpose
- test_orbit.cpp: `testStarColours050` (colours = eq. (14) black body) replaced by `testStarColours0115`. `testStarTemperature097` now checks the Teff the templates carry (Mamajek's rows) and the Planck tails, not eq. (14)'s shortfall.
- test_blackhole.cpp `testCameraShift`: the black-body star checks replaced by the Pickles shift checks. `testStarCutAfterShift0983` calls `starSeen(bucketBV, f)`. `testDiscLight`'s black-body reference is now Planck under CIE 1931 written in the test (the old reference, star_colours.inc's temperature column, is gone).
- eem_dwarf_2022.extract.txt gains the rows M0.5V-M6V (the M templates' Teff).
