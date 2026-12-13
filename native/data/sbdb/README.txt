Small bodies: the belts' rocks and their colours (src/orbit/asteroid_data.inc, src/orbit/belt_colour.inc).

NASA/JPL Small-Body Database Query API replies, saved as received (US government data):
- main.json, trojan.json, kuiper.json: the drawn rocks' osculating elements (tools/make_asteroids.py writes asteroid_data.inc; its header has the queries).
- main_taxonomy.json, trojan_taxonomy.json, kuiper_taxonomy.json (0.121.0, downloaded 2026-12-13): the same classes' name, H, albedo, Bus (spec_B) and
  Tholen (spec_T) classes, B-V and U-B. Query: https://ssd-api.jpl.nasa.gov/sbdb_query.api?fields=full_name,H,albedo,spec_B,spec_T,BV,UB&sb-kind=a&sb-ns=n
  &sb-class=<MBA,IMB,OMB | TJN | TNO>&sort=H&limit=<1805 | 305 | 905>&full-prec=1. Used by tools/make_belt_colours.py.

Extracts of originals kept in the private repo ShelaShelby/physics-lab-sources at data/sbdb/ (listed in native/data/SOURCES.md):
- busdemeo_meanspectra.extract.txt: the Bus-DeMeo mean spectra (DeMeo et al. 2009), every Mean column of busdemeo-meanspectra.xlsx (MIT SMASS).
- hainaut_2012_table7.extract.txt: Hainaut, Boehnhardt & Protopapa 2012, Table 7, the TNO classes' spectral gradients.
- muller_2020_table1.extract.txt: Mueller, Lellouch & Fornasier 2020, Table 1, the median albedo of 170 TNOs and Centaurs (0.083).
