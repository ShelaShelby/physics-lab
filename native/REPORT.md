# 0.99.0: Black Hole Lab tone gamut, black-body table, linear sky, spinning shadow height (29 Nov 2026)

## What changed
- Tone curve (tone.cpp toneScaled, toneRGB in kLensFS, kKerrFS, kKerrSkyFS, kGlareAddFS): past the gamut the colour moves towards D65 white at its shown luminance min(L_d, 1). The shown luminance no longer depends on colour. 0.98.3 divided by the largest channel: 10^7 K stayed at 0.449 of the white.
- Black body (disc.cpp blackBodyLinear): a negative channel is removed by moving towards D65 white at the same luminance, not by clipping (+58 % light at 300 K before).
- The card's colour table (disc.h cardColourTable, moved from sky_card.cpp, with cardColour): 2048 nodes of (channels / Y, ln Y), read by kDiscLightPart bbAt as blackBodyLinearFast does. 512 raw RGB nodes were 49 % off at 303 K. 512 nodes of the new form were 0.51 % off, so 2048 (0.044 %).
- Sky (kLensFS, kKerrFS, kKerrSkyFS; CPU twin tone.h skyBehind): decS(c) * uBright * cover. No texture format change, so the Orbit Lab's Map::Sky is untouched.
- Spinning shadow height (lab.cpp makeSpinShadow): highest to lowest edge point on the picture (128 azimuths, then golden-section search). The chord at chi = 0, pi was 9 % low at spin 0.99 side-on.
- kKerrSkyFS size: the uMode 12 probe now uses the picture's own toneRGB call (one inlined copy). 101,080 bytes, 121 under the limit (89 before).

## Tests run
- New testBlackHole0990 (16 checks): 12 failed on 0.98.3's rules (cardColour and skyBehind first written in the old rules). Now blackhole 1273 checks, 0 failed.
- check_shaders.py: 47 shaders, 0 failed. `check.sh job`: 18 quick tests and ui_smoke passed.
- By hand: check_blackhole.py open (8), spin (19), disc (30), sky (26), precisioncard (23) passed. toneCompare GPU against CPU: worst 0.09 % of pixels over 8 levels (closespin; limit 1 %). The light check (new table): 0 bad of 3840 + 3840.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.99.0 release. kKerrSkyFS, kKerrFS, kLensFS and kGlareAddFS changed. The readout's height adds about 50 edge searches on its worker.

## Not done
- tools/star_colour.py still clips at 0 (ROADMAP). The spinning sky's uMode 11 probe still inlines a second lightOfT (1,288 bytes, ROADMAP).
- The sky map is still filtered in encoded values before decoding (textureGrad on a UNORM map). An sRGB view of Map::Sky would change the Orbit Lab too.

## References changed on purpose
- testTone "chromaticity kept": now only for outputs inside the gamut (13 colours, two more scales). Past it the hue's line is kept, not the chromaticity.
- testSpinLab: shadowHighDeg was the chi = 0, pi chord. It is now at least that chord. testBlackHole0990 checks it against 4096 azimuths.
- sky_card.cpp skyLightCompare: the reference is the new table form. Its limit adds ln Y's mix and exp error ((7 + 5 |ln Y|) u, derived before running).
