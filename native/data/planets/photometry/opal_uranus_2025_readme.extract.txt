# EXTRACT of a saved original that is NOT in this repository (it is kept in the private repo ShelaShelby/physics-lab-sources, see native/data/SOURCES.md).
# Original: data/maps/opal/hlsp_opal_hst_wfc3-uvis_uranus-2025_all_v1_readme.txt
# Reference: OPAL (Outer Planet Atmospheres Legacy), Hubble WFC3/UVIS global maps of Uranus, HLSP DOI 10.17909/T9G593 (lead A. Simon), the README of the Cycle 33 (October 2025) maps, licence CC BY 4.0
# URL: https://archive.stsci.edu/hlsps/opal/cycle33/uranus/hlsp_opal_hst_wfc3-uvis_uranus-2025_all_v1_readme.txt
# Date read: 2026-12-12 (saved 2026-12-12)
# sha256 of the original: 52cfb90ecff487fb9b821ce1cce8a680c9705c001fc217319bc5b8c8865d96da
# Place in the original: the opening paragraph (the filters of the colour maps) and the table of Minnaert k and I/F scale factors
# Every block between a "#--- begin" line and its "#--- end" line is copied exactly from the original (line ends as LF, trailing blanks dropped);
# native/tools/check_sources.py looks each block up in the original. Lines that begin with "#---" or "# " are not part of the original.
# Used by: native/tests/test_orbit.cpp testMinnaert0112; code comments: src/render/giant_photometry.h
#--- begin the colour maps' filters (paragraph line 5)
Images were navigated using an ellipsoid limb fitting technique with equatorial and polar radii of 25559 and 24973 km, respectively.  The FQ727N data were fringe corrected post-pipeline, resulting in an ~1.1% correction. Each map was generated at the sub-earth longitude +/-90 at 2 pixels/deg resolution, between -90 and +90 deg planetographic latitude; this oversamples the data.  Maps were mosaicked to cover 360 deg of longitude (right edge = 0 deg E. longitude, increasing to the left) and seams between maps were interpolated to smooth, where needed.  The table below lists the Minnaert correction (ratio of cosines of incidence and emission angles to the k power) applied to remove limb darkening for each map.  The mosaics are available in TIF (arbitrarily scaled) and FITS.  The FITS values can be converted to I/F by multiplying by the values in the table below.  Two global maps exist for each filter, covering two full rotations of Uranus. Color maps (TIFF only), are generated from the F657N (red), F547M (green), and F467M (blue) filters, with slight contrast enhancement.  In addition, northpolar maps were generated in the F845M and FQ619N filters.  In these maps, 0 deg longitude is to the right.
#--- end
#--- begin the table of Minnaert k and I/F scale factors
Filter	Minnaert k	I/F scale factor (FITS files)
F845M	none	 	0.00056
F467M	0.85			0.00317
F547M	0.80			0.00266
F657N	0.57			0.00440
F763M	0.54			0.00118
FQ619N	none		0.00171
FQ727N	none		0.00044
#--- end
