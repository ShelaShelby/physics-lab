Comets (0.78.0): the sources of the calculated comet tails (src/orbit/comet_tail.h).

Saved originals are in the private repo ShelaShelby/physics-lab-sources at data/comets/ (listed in native/data/SOURCES.md):
- msfc_solarwind_2026-11-24.html: NASA Marshall Space Flight Center, "The Solar Wind", https://solarscience.msfc.nasa.gov/SolarWind.shtml, read 2026-11-24.
  Used: the solar wind's speed, about 400 km/s (300 km/s over streamers, 800 km/s over coronal holes). Extract: msfc_solarwind_2026-11-24.extract.txt.

Not saved: M. L. Finson and R. F. Probstein, "A theory of dust comets. I. Model and equations", ApJ 154, 327-352 (1968), doi:10.1086/149761.
The ADS scan (https://articles.adsabs.harvard.edu/pdf/1968ApJ...154..327F) answered "500 Internal Server Error" on 2026-11-24. The model the lab uses
(grains on Kepler orbits around a Sun of GM (1 - beta) GM, syndynes and synchrones) is checked against conservation laws and the Kepler solution, not
against a figure of the paper.

0.121.0, the dust's ejection, production and drag (saved originals in the private repo at data/comets/, extracts here):
- arxiv2405.15351_liu_2024.pdf (+ .txt.gz): B. Liu, X. Liu (2024), comet C/2022 E3 (ZTF). Used: vej ~ 139 beta^1/2 m/s. Extract: liu_2024_ejection.extract.txt.
- arxiv1703.00928_sekanina_kracht_2017.pdf (+ .txt.gz): the form of the water-ice sublimation law g(r), Eq. (1). Extract: sekanina_kracht_2017_gice.extract.txt.
- horizons_manual_2026-12-13.html: JPL Horizons manual, the law's default constants R0, ALN, NM, NN, NK. Extract: horizons_manual_gice.extract.txt.
- arxiv1203.0005_moro_martin_2012.pdf (+ .txt.gz): Eq. (3), gravity, radiation pressure and Poynting-Robertson drag. Extract: moro_martin_2012_pr.extract.txt.
Not found: a formula for the Parker spiral of the field the ion tail drapes over. The Wikipedia pages "Parker spiral" and "Interplanetary magnetic field"
(read 2026-12-13) give no formula, and no other source was saved. The ion tail stays along the aberrated solar wind (ROADMAP.md).
