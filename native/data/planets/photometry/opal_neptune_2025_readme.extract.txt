# EXTRACT of a saved original that is NOT in this repository (it is kept in the private repo ShelaShelby/physics-lab-sources, see native/data/SOURCES.md).
# Original: data/maps/opal/hlsp_opal_hst_wfc3-uvis_neptune-2025b_all_v1_readme.txt
# Reference: OPAL (Outer Planet Atmospheres Legacy), Hubble WFC3/UVIS global maps of Neptune, HLSP DOI 10.17909/T9G593 (lead A. Simon), the README of the Cycle 32 (August 2025, 2025b) maps, licence CC BY 4.0
# URL: https://archive.stsci.edu/hlsps/opal/cycle32/neptune/hlsp_opal_hst_wfc3-uvis_neptune-2025b_all_v1_readme.txt
# Date read: 2026-12-12 (saved 2026-12-12)
# sha256 of the original: cfc2649e0242672fe6c78deba174b7572babb6a93ad7b45ec8956fb6c7c08859
# Place in the original: the opening paragraph (the filters of the colour maps) and the table of Minnaert k and I/F scale factors
# Every block between a "#--- begin" line and its "#--- end" line is copied exactly from the original (line ends as LF, trailing blanks dropped);
# native/tools/check_sources.py looks each block up in the original. Lines that begin with "#---" or "# " are not part of the original.
# Used by: native/tests/test_orbit.cpp testMinnaert0112; code comments: src/render/giant_photometry.h
#--- begin the colour maps' filters (paragraph line 5)
Coverage: one global for each filter, covering one full rotations of Neptune. Color map (TIFF only), was generated from the F657N (red), F547M (green), and F467M (blue) filters, with some contrast enhancement.
#--- end
#--- begin the table of Minnaert k and I/F scale factors
Filter	Minnaert k	I/F scale factor (FITS files)
F845M	none	 	0.00131
F467M	0.88			0.00496
F547M	0.80			0.00257
F657N	0.50			0.00413
F763M	none		0.00184
FQ727N	none		0.00206
FQ619N	none		0.00161
#--- end
