# Roadmap

What is planned or worth doing. No dates, no promises beyond this list. Done work is in `native/src/ui/changelog.cpp` and git, never here.

## Rules for updating this file
- One item = one line: what to do, and why if it is not obvious. No version history.
- A job that does an item deletes its line in the same commit. A partly done item is rewritten to what is left.
- New ideas and found problems go under their lab as one line, marked **fix** (wrong now), **source needed** (a number or file must be found first) or **owner decides**.
- Items waiting for the owner go under "Waiting for the owner".
- Keep it short: one line per item, merge or remove stale ones. Order = priority (top first). The owner may reorder; a session does not.
- Use standard terms: GPU, CPU, shader, build machine.

## Atom Lab
- **source needed**: valence-only multipoles D_k of the GRASP2018 levels (tools/grasp). "Outer electron alone" in the Slice uses the whole atom's D_k / D_0, so near the core its shape is too round. Needs a new GRASP run that stores them.
- Slice samplers on the GPU: the many-electron sampler (hf::samplePlane with the level clouds' aligned shape and the outer electron alone). The Dirac and one-electron samplers are there.
- atom.nucleon on the GPU: its quark dots use a double-precision sine hash. A GPU version needs an integer hash on both sides (the dots then change).
- The nucleus views at full zoom fill about 16 pictures of pixels a frame (one glow quad per nucleon). One pass over the picture for all glows would fill one.
- The Slice of an overlapping superposition on the GPU: a kept point takes one more random number, so attempts have no fixed numbering.
- **fix**: levels with no cloud (0.91.0 tried up to 11 starts per orbital, with damping and highest-J blocks): Ca 3d4s ³D and Ba 6s5d (6-10 % low: core-core correlation is left out), Ca 4p² ¹D (not identified, 0.30 of its weight). ns(n+1)s levels come out 7-42 % high (Hg 6s7s, Ra 7s8s 7s9s, Cd 5s6s, Ba 6s7s): the RCI spreads them over the correlation s orbitals. No Dirac-Fock orbital with the right node count for Hg 7p 6d 8p 5f, Cd 5d 6d 7d, Ra 8p. Ra 7s5f is +7.1 %.
- **source needed**: charge profiles for He-4, Li, Be, B, N-14 (de Vries 1987). Ra pear shapes (Butler et al. 2020), alpha clusters in Be-8, C-12, O-16, the deuteron's nucleon centres (Forest et al. 1996).
- **source needed**: measured B(E2) for unstable even-even nuclei (Pritychenko et al. 2016) and measured signs for the 29 nuclei on FRDM's sign and the 16 with none.
- **source needed**: Ga-73 ground-state spin (IAEA 3/2-, NUBASE2020 1/2-): Cheal et al., PRL 104, 252502 (2010).
- **source needed**: Geiger and Marsden's "about 1 in 8,000" may be platinum, not gold (Proc. R. Soc. A 82, 495, 1909).
- **source needed**: measured Landé g for Li, Rb, Cs, Fr, He, Be, Mg, Ca, Sr, Cd, Ra (NIST ASD lists none; Na 3P is checked against Arimondo et al. 1977 via Steck since 0.96.0).
- **fix**: the benchmark's Path line for atom.rabi_pulse says "Vulkan: GPU superposition on" (the shared groups label). It should name the Rabi mode's groups (kGroupsCS uMode 2). Seen in docs/hardware/bench_0.114.0.txt.
- Laser pulse (Rabi): more than two levels (the other 2p sublevels, 2s, dark states with a second laser) and the AC Stark shift of the levels. The 0.114.0 mode is two levels only.
- Laser pulse (Rabi): fine and hyperfine structure of 2p (2p1/2 and 2p3/2 as separate lines, polarisation choices). The mode uses one Γ for 2p and no splitting.
- One-electron atom: **source needed** the Lamb shift for n >= 3. Dirac clouds: 90 % outline, superpositions, m != j. Hyperfine beyond 1s.
- Hyperfine A for l > 0 (hfs.cpp) leaves out the electron anomaly and the Dirac p and d factors, as hfs.h documents. Only 1s is shown now; add both before any l > 0 level is shown.
- Ions between neutral and one-electron (tools/dhf). Clouds for the 7s and 7p shells of the heaviest atoms. More than 240,000 dots for heavy atoms.
- The photon's dipole pattern for the many-electron atoms (the lab does not follow m or M there) and the light's polarisation.
- Atoms in fields (rest): a broadened synthetic spectrum, a Boltzmann-plot temperature, the cloud of one M sublevel.
- Data tables: <r>, <1/r>, <r²>, P(r), Q(r) of the DHF orbitals (**source needed**: Desclaux's tables), higher alkali Rydberg levels (new ASD fetch), Q-values (AME2020).
- Labels drawn in depth order (needs a renderer change).
- Benchmark: atom.bfield_drag was dropped in 0.83.0. The field slider remakes nothing heavy (only the readout, the spectrum's lines and the Zeeman tables).

- The Atom Lab decay lines' new placement (0.107.1: off the nuclide label) has no automatic check: no decay fires in a headless run (the decay clock did not start for Be-8 or Po-212 in 150 frames). Find why, then add the check to check_atom_chip.py.

## Molecule Lab
- The Density surface: each new level's 60,000 dots are sampled once on the CPU.
- The Density surface is drawn in two passes since 0.98.3 (far side, then cloud and nuclei, then near side). A fold whose far side lies in front of a nucleus is still drawn behind it: sorting dots, nuclei and triangles together would fix it.
- **fix**: the vibrating density is blended on the still molecule's fixed grid (Eulerian). A grid that moves with the nuclei needs the calculation at more phases (tools/make_vib_density.py).
- **fix**: the Density cloud alone (Show: cloud) clips the nuclei's cores white. **source needed**: Bader et al. 1987 (JACS 109, 7968) for the surface's cut-off.
- **source needed**: HCl's reference dipole 1.093 D looks like mu_e (mu_0 is 1.1086 D). Check what CCCBDB means.
- **source needed**: measured band origins of H2, N2, O2 for Birge-Sponer and levels above the fitted range (O2: Creek & Nicholls 1975).
- Rotation of non-linear molecules, the IR bands of CO2, C2H2, HCN, Raman lines, O2's triplet splitting. **source needed**: water's pure-rotation band (HITRAN or JPL).
- Moving density for the other molecules, point groups with their axes, HOMO and LUMO. More molecules with S, F, P (CCCBDB route).
- The look of the bonds (Ball-and-stick fills a third of the picture). Vibrations as a coherent state.
- Thermochemistry from partition functions (**source needed**: NIST-JANAF), equilibrium constants, isotope substitution, Franck-Condon factors.
- Ortho and para over time (the lab shows only kept or in balance). **source needed**: a measured uncatalysed conversion rate in the gas (Woolley et al. 1948 give only the liquid's, 0.0114 per hour).

## Orbit Lab
- In 3D the Sun's ball, the hit areas, the far markers and the moons' backing disc still take the round orthographic outline (the planets and moons are drawn through the pinhole since 0.99.3).
- Alpha Centauri with True sunlight: the stars use the Solar System's exposure with nothing followed (1 au from the Sun). An exposure set by A's or B's light at the followed body is not made.
- The belts' rocks on the True sunlight exposure: since 0.99.2 their dots are hidden while a body or the Sun is followed (they are markers). Each real rock's light from its JPL absolute magnitude H (**source needed**: H and slope G per rock, saved from SBDB) and its phase would let the GPU draw them exposed. Following the Sun, the planets keep the 1 au exposure (only the stars take the Sun's).
- The stars on the exposure (0.86.0) in the Alpha Centauri scene too (it keeps its own lighting and the stars' zoom rule). The Milky Way under True sunlight: **source needed** a calibrated surface brightness of the Milky Way (the Gaia map has none), then draw it on the same exposure. 0.96.0 search: GAMBONS (Masana et al. 2021, arXiv:2101.01500, Gaia and Hipparcos integrated starlight in V and other bands; abstract saved in data/stars) is the candidate: get its maps and their terms.
- **source needed**: the penumbra's contrast against wavelength (0.94.0 uses Mathew et al. 2007's one wavelength, 676.8 nm, in every channel; 4 searches, REPORT 0.94.0). Candidates not reachable: Kjeldseth-Moe & Maltby 1969 (ADS 504), Allen's Astrophysical Quantities.
- The Greenwich rows of 1874-1976 carry each group's measured umbral area: pack it into the sunspot table and use it in place of Jha et al.'s mean split for those years.
- The umbra is drawn at the dark core of large spots (Maltby et al. 1986): Mathew et al. 2007 Table 2 gives the mean umbra against umbral radius at 676.8 nm (a size-dependent umbra needs its wavelength shape: **source needed**).
- **fix**: Io's GPU picture is darker than the CPU twin from r = 0.90 of the outline outward (check_orbit_ui planets: 2979 of 383136 pixels over 8 levels, 0.78 %, limit 1 %). The other bodies match to the smooth edge. Cause not yet narrowed. Suspect the mip level at grazing angles (kPlanetFS takes dFdx in its 2x2 block, the twin takes forward differences).
- NASA's photo of the Sun: no download on Linux (no HTTP library in the build). The granulation's centre-to-limb change of contrast is not drawn (**source needed**).
- **owner decides**: the brightest granules near the Sun's middle are past the screen's white and are clipped (the disc centre is set at the white since 0.85.0).
- **source needed**: a measured intergranular lane width or granulation intensity histogram. The lanes' width (sun_surface.h kGranLane, 0.25 grid spacings since 0.98.3) is a drawing choice, and the pattern's skewness (-0.31) is not checked against data.
- **source needed**: the Oort cloud model's inner part as numbers (its lean towards the ecliptic: Vokrouhlicky et al. 2019 give it only as Fig. 7). Duncan, Quinn & Tremaine 1987 (ADS refused: 500, 504). Until then the dots' directions are spread evenly (the card says so).
- **source needed**: the Debrecen Photoheliographic Data (DPD, 1974 on) for the spots' layout inside each group (each spot's position and area). The row format is saved (0.96.0, data/sun/debrecen); the catalogue files (NOAA NCEI or fenyi.solarobs.unideb.hu) are not.
- The sunspot groups turn as one body within the half day to the shown time; differential rotation and the spots' evolution are not drawn. NOAA's SRS after the last saved date needs a new fetch (the table ends 24 Nov 2026).
- **source needed**: what the NSSDC ring fact sheet's albedo means (since 0.98.0 the app takes it as an opaque ring's reflectance lit and seen face-on; the sheet does not say; Cuzzi et al. or Cassini ISS I/F tables would settle it).
- Alpha Centauri's stars: their edge is the grey Eddington law since 0.98.0. **source needed**: per-band limb-darkening coefficients for A (G2V), B (K1V) and Proxima (M5.5V) (Claret's tables), then per channel as the Sun's.
- **source needed**: a measured phase law for each main ring (A, B, C, Cassini Division; brightness against phase angle up to the forward-scattering side), to replace the rings' even scattering (0.78.0 item 2, skipped after 2 tries: Déau et al. 2009, arXiv:0902.0289, has the opposition surge only; the UVIS power law is far-UV only; the 0.96.0 search found only Déau again and Hedman & Stark 2015, arXiv:1508.00261, for the dusty G and D68 rings).
- **source needed**: a published syndyne or synchrone with readable numbers (Finson & Probstein 1968: the ADS scan did not load on 2026-11-24) to check one dust tail curve. The comets' dust: grain ejection speeds (the tail's width) and the gas tail's length are not modelled.
- **source needed**: JPL's table (read 2026-11-23) is far from Horizons for Rhea and Titan (mean longitude 157 deg, node 134 and 54 deg), Enceladus (mean longitude 5.9 deg), Triton (inclination 0.5 deg, period 5.8792 d against 5.8766) and Deimos (period 1.2625 d against 1.262441). Check against a newer table or the SAT and URA kernels. Details in REPORT 0.88.0.
- Outside 1800-2100 the big moons cast no shadow on their planet (satState has none there): add them from satPlace.
- A Field of view setting for the 3D camera (45 degrees now, orbit/camera.h). A pick of a closer body lowers the zoom to its cap at once.
- Alpha Centauri (PLAN_ALPHACEN.md): the Sun's pick looking back in 2D, A and B seen from Proxima b, Fit planets with the card open, Proxima's orbit time on its card and a faster time choice, A and B as one label when close.
- Real mode: the belts' mass is not in the model (Neptune 1,436 km off). Belt asteroids ignore Jupiter far from 2026.
- **source needed**: the comets' 4 AU dust switch-on (a choice since 0.78.0; a distance where water ice starts to sublimate), Haumea's shape, the belt cards' counts and masses, the Sun card's frost line and lifetime, comets active far out (Hale-Bopp, C/2017 K2).
- **source needed**: ring spectra, Pluto, the grey moons and their maps, McEwen 1996's lunar phase polynomial, photometric functions for Mercury and Pluto. Uranus's and Neptune's limb law at large phase angles (OPAL's Minnaert k, used now, were fitted from Earth near full phase only).
- **source needed**: the full papers for the rotation periods (Lamy et al. 2025 Uranus, Karkoschka 2011 Neptune: only abstract or news saved).
- Spin axes and 3D drop lines are still drawn by the CPU's LinePen (about 0.006 ms a frame). They are drawn between the balls, so the GPU needs about 20 more draws.
- **fix**: Saturn's ring shadow (saturn_profile.h) uses exp(-mean tau / mu0) per 61 km bin, not the mean of exp(-tau / mu0): up to 0.44 too dark at mu0 0.45 and 0.71 at mu0 0.05 in single bins (0.004 and 0.008 on average). The exact form needs a table made for each Sun height (0.106.2 audit, skipped).
- Close-up maps: Saturn, Uranus and Neptune stay 2048 x 1024 (OPAL's own maps are 1800 x 900 and 721 x 361). Earth's clouds are NASA's 2048 x 1024 layer read onto the 4096 grid: a sharper cloud layer with a source is wanted. The ten moon maps stay 1024 x 512. Larger maps by tiles or compressed textures (BC7) if the start time or memory matters on the slow cards (six 4096 x 2048 maps: about 270 MB of the graphics card's memory with mip levels).
- Saturn close up, the night sky as a retained GPU mesh, Delta T after the last leap second and UT1 - UTC.
- Eclipses: **source needed** a check against NASA's Five Millennium Canon. The red eclipsed Moon, shadows on and of moons, the giants' flattened shadows.
- Earth's air (the owner wants it close up): multiple scattering, the glow beyond the edge, twilight. Ozone and aerosol (sources saved: PLAN_REVIEW.md R13). **source needed**: a measured ocean colour, a standard ozone column and profile.
- **fix**: Earth fully lit is drawn at 0.21 of the measured 0.434 (0.77.0: the ground 0.06, clouds as white cover, single-scattering air). Missing: the clouds' own measured albedo and depth, multiple scattering. **source needed**: a cloud albedo or optical-depth map (0.96.0 search: NASA Earth Observations has MODIS monthly cloud FRACTION maps, page saved in data/planets/earth; CERES is the next place to look).
- **source needed** (arXiv's search timed out from the cloud, 12 Dec 2026): a published Venus cloud reflectance or limb-darkening law (e.g. Minnaert/Hapke or Mallama et al. cloud phase parameters) so Venus reaches its measured 0.689 geometric albedo instead of appearing ~33.5 % dim under Lambert.
- **source needed**: a published ocean sunglint model (Cox & Munk 1954 slope distribution) for Earth's ocean specular reflection. The paper's abstract page (opg.optica.org, JOSA 44, 838) loads from the cloud, the full text is behind a captcha (doi.org). Also needed: a land/water mask on the Blue Marble grid and a wind speed with a source.
- **source needed**: calibrated reflectance maps for the moons, Pluto and the Moon (the USGS mosaics and the Moon Kit are display pictures: only their mean brightness is measured since 0.77.0) and phase functions beyond the opposition surge (Europa, Rhea and Triton are brighter than any matte ball can be; the surge near opposition: Deau et al. 2009, saved, PLAN_REVIEW.md R14).
- The far markers are hidden by balls and rings since 0.77.0, but drawn over the orbit lines and trails in front of them.
- Celestial mechanics, what is left (0.92.0): Lambert with one or more revolutions, and the planets on the Real ephemeris (the grid uses Simple). Capture and escape orbits at the planets (patched conics stop at v-infinity). Lagrange points: the pairs among dwarf planets (Pluto - Charon, no named GM saved yet), the points drawn for the Real Moon's true place. Kirkwood: the resonances of the other planets' belts; the Kuiper belt's Neptune resonances. Ephemeris table: moons, dwarf planets, comets. Drift check: the accurate step with the Earth-Moon split (its energy is not conserved by design).
- **source needed**: Tatum's Celestial Mechanics ch. 16 prints n = 0.080 464 5 w for the Sun and Jupiter (16.2.27 with q = 1047.35 gives 0.0804641): a second printing or the book itself. Murray and Dermott 1999 (ch. 3) was not reachable: its equation numbers are not cited.
- **owner decides**: the colours of B and O stars. Eq. (14) of Ballesteros 2012 gives 16,640 K at B-V -0.301 (B0V), and a black body at 16,640 K has B-V -0.129. A black body with the star's own B-V would be 36,300 K (tools/bv_blackbody.py, 0.97.0). Keep the colours, or draw each star as the black body of its own B-V.

## Black Hole Lab
- Owner's wish, 12 Dec 2026: a 1 % low of 1,000 fps in the Black Hole Lab. First goal: the screen's rate (255 fps) in every scene. It is 21 to 88 fps now and one sky pass alone takes about 5.4 ms of the 3.9 ms a frame has. In order: find the single slow frames that set the 1 % low; while the view moves, reuse the last picture (reprojected) and trace only a share of the pixels, then all of them at rest; spread the glare over frames. The picture at rest stays exact. (1,000 fps is 1 ms a frame: not reachable by tracing on this card.)
- The resting picture of a spinning hole on the slowest cards (owner decision 12 Dec 2026: a GeForce GT 1030 DDR4 and Intel UHD Graphics 600 must run the app; neither was tested). The sky pass (kKerrSkyFS) draws it in one piece: 0.22-0.32 s at 2560 x 1369 on the two-core Radeon chip in the owner's processor (pc_0.110.3.md). Windows resets a card after 2 s in one piece; a UHD 600 may come near it in a large window. Next: draw the resting picture in strips where the moving picture's time says a whole one would take long.
- **fix**: faint grey bars, a ragged shadow edge and small loops in the table pass's first picture very close to a fast-spinning hole (spin 0.99, 2.2 GM/c^2, under the disc), shown for about 5 s after an update while the driver makes the sky pass: table rows go from a disc crossing at r about 11 to none within one row. A finer table there, or the sky pass sooner. The picture at rest is clean.
- Speedups left (2560 x 1369, the widest view, pc_0.111.0.md): the sky pass (5.4 ms, the largest), the glare sums (coarse 1.7 ms, finest 1.6 ms; the aim was 1 ms together), the glare levels (0.6 ms) and the exposure pass (0.44 ms). Tried without a gain: a compute version of the sums (0.100.3), exposure blocks of 16 x 16 in fewer passes (0.72 ms, slower), a spread term without its root (0 %). Next idea: the coarse sums' three light and spread textures in fewer fetches.
- The clump's distance (gas.cpp Clump::density, kGasPart) is the thin disc's, also at the thick disc's surface: BL06 (5) there adds g_thth dtheta^2 (about 1,108 bytes in kKerrSkyFS).
- The disc's thickness h(r) is Zhu's balance of the generated flux. The returning light's push on the surface and the surface layer it heats need a vertical structure with irradiation (disc.cpp, 0.99.1).
- **fix**: the degenerate ray lambda = a, eta = 0 (R = r^4, a ray in the plane along the principal null direction) has no closed-form case: traceClosed returns Lost and spin_sky falls back to mino.h.
- The disc's real light (0.87.0), what is left: the falling gas inside r_in shining by the light it gets back, and the rim's walls (lit with the emission angle of the face next to them since 0.110.0).
- **fix**: ui.resize_blackhole: still 87 to 116 fps, 1 % low 15 to 23, on the owner's PC (68 to 80 and 15 to 20 in 0.110.3; pc_0.111.0.md). What is left is the swapchain made again at every new size (about 15 ms, at most 50 to 100 ms, in the driver). Next idea: keep presenting the old swapchain scaled (VK_EXT_swapchain_maintenance1) while the window is dragged.
- **source needed**: a colour temperature (or spectrum) for each pixel of the Gaia sky map, so the held camera's own shift can change the map's colour and light as it does the stars' (0.84.0: the map is not shifted; shown only with Sky beside the disc: Shown).
- **owner decides**: rest.blackhole_glare with the moving gas counts as busy only because the gas is drawn anew each frame (0.85.5: 1.6 % CPU, 754 redraws; gas off: quiet). Keep it in the rest list, or rest it with the gas off.
- **fix**: the spinning hole's sky per pixel (kKerrSkyFS) is still the limit on the owner's PC. On the RX 9060 XT at 2560 x 1369: 4.9 ms without moving gas and 6.0-6.8 ms with it in 0.110.3 (7.5 and 8.8-10.0 ms in 0.110.2; 255 Hz needs 3.92 ms for the whole frame; pc_0.110.3.md). It needs 191 VGPRs: above 192 the card runs three waves at a time instead of four (the step from 0.100.0's 5.5 ms to 7.5 ms came with 0.106.3's registers), so count them after every change. Left: the sets' arithmetic (the 20 sets are nearly the whole cost), the surface search, the moving gas's timed crossings, the timed crossings behind an opaque front disc (skipping them changes the neighbours' gas footprint), the frame's other card work. Tried and not kept: 0.100.0: live-only SPIR-V (-3 to -5 %), one sfRoot call site, one AGM array, cached complete integrals (+50 %); 0.110.3: 32-pixel waves (no gain), a polynomial arcsine (-1.5 %), the integrals D and Pi folded into the first two sets (-3 to -5 % with gas, +3.6 % without), the ray's end before the gas loop and a split gas loop (no gain).
- **fix**: the CPU spin table (the fallback) is off on the far disc nearly edge on: the exposure's log-average 1.4 % at spin 0.9, up to 33 of 3871 pixels another image at spin 0.99.
- **fix**: the CPU spin table's disc surface (the fallback, and kKerrFS) is the line through each crossing with its slope interpolated over the table: against the exact surface of the sky pass, 1.3 % of the disc's pixels over 8 levels at spins 0.5 and 0.99 from 20 GM/c^2, 5 degrees above (toneCompare thick05, thick99 with the table as the reference; 0.95.0). Since 0.99.7 it takes the line's first root (no folds), but has no last stretch (rays that meet the disc without crossing its plane) and its node grid shows as steps along a 30 % Eddington disc's edges close up. Storing each node's surface hit needs the table per feeding rate and mass.
- **fix**: the CPU path seen nearly edge on still changes the disc at the stop (largest patch up to 132 px). Next try: more columns inside the shadow only.
- The ring round the shadow: the sky in the gap is drawn at the map's brightness beside a disc on its exposure. Say so in the guide, or dim that sky by the disc's exposure.
- The Milky Way looks grainy close in (Gaia's map is 4000 x 2000). **source needed**: ESA's larger Gaia map and its terms.
- The stars' images on the GPU (they trail the sky while moving). Needs the tables sent per picture, analytic derivatives and its own limits.
- Quality levels High and Ultra (only Basic exists).
- Real light: the stars' own glare, colour and adaptation in the glare, a calibrated sky map (**source needed**).
- The realistic gas disc (native/PLAN_DISC.md section 9, the owner's order): Sagittarius A*'s hot flow waits (the **source needed** line below).
- After 0.83.0 (the owner, 24 Nov 2026): a research job for Sagittarius A*'s hot flow: the missing source (BL06's definition, or another fitted model), tested against the 1.3 mm and 2.2 um checks; drawn only if both pass.
- Moving gas, what is left: the streaks and the clump on the CPU path (the fallback draws the surface but no moving gas), a check of the clump's light curve against a published curve.
- **owner decides**: the dotted curve of the 0.93.0 screenshots (27 Nov 2026). 0.94.1 found one thin dotted curve near the plane: the disc's images of order 1 and 2 along the shadow's edge, thinner than a pixel, in the CPU reference too (real, explained in the guide). If his curve is another one (a third of the shadow's width), the owner sends its settings: distance, tilt, spin, look. The look is the pixel grid (one ray per pixel; the guide says so since 0.97.0). Averaging the thin rings near the shadow over each pixel on the GPU would draw a smooth, faint line: the owner decides. The spinning-sky shader is the slowest pass on the owner's PC.
- **source needed**: Sagittarius A*'s hot flow (src/blackhole/hot.h, 0.80.0: tested, nothing drawn). BL06 as printed passes both checks (1.3 mm 3 Jy +- 30 %, Broderick et al. 2011; 2.2 um 0.28-6.9 mJy, GRAVITY 2020) under no reading (0.97.3, chi over the whole screen): lengths in M, 0.3 of the energy 4.74 Jy and 0.161 mJy, of the field 2.23 Jy and 0.0416 mJy; lengths in r_S 21.7 Jy and 2.88 mJy, 14.3 Jy and 0.733 mJy. Its near infrared is 20 times below BL06 Fig. 1's own curve; Yuan, Quataert & Narayan 2003 and Broderick & Loeb 2005a do not close the gap. Needed: BL06's definition of its non-thermal electrons or its spectrum in numbers (Broderick & Blandford 2004, Broderick's 2006 thesis). The GPU table, the Hard scene blackhole.hot_flow and the guide text wait for a model that passes both checks.
- **source needed**: a semi-analytic model of M87*'s flow with fitted numbers (Broderick & Loeb 2009, ApJ 697, 1164, is a candidate). T_eff inside the ISCO at 0.1 L_Edd. The hot flow's structure strength (to measure from the Illinois GRMHD data, CC BY 4.0).
- Next, after the moving gas: moving cameras (orbiting, falling in; **source needed** the ray equations in ingoing Kerr coordinates). A "1979 paper" view of Luminet's figures.
- **source needed**: L79 Fig. 10's 2.62 F_S max at 10 degrees (the lab gives 2.81). The disc's total light needs Thorne 1974 (ApJ 191, 507).
- Spin, what is left: spins above 0.99, a tilted or warped disc, the sky's turning for the dragged camera.
- Idea, not planned: a "radio picture" look at 1.3 mm.
- **source needed**: measured spectra of hot stars (a named library, e.g. Pickles 1998, PASP 110, 863, to check) to shift their light exactly. Today each star is shifted as a black body at eq. (14)'s temperature, far below a B or O star's Teff (0.97.0).

## Collider Lab
- Single-event helix stepping in detector.cpp runs on the CPU (about 0.2 ms mean, 1.3 ms worst on the build machine, only when the event or field changes); Discovery Mode bursts and resonance energy scans run on the GPU (kColliderCS).
- The 3D picture's projection and far-to-near sort (0.108.0: a few thousand walls, track pieces and tower faces) run on the CPU each frame the view moves or a flight plays. A GPU depth buffer in Renderer2D would take the sort.
- New processes: W+W- pair production and 4-fermion events, QCD corrections to quark pairs, hadronisation into jets.
- ISR beyond the first order (Benayoun et al. 1999 Eq. (8)'s beta^2 and delta_2 terms, pair emission), ISR in the histogram's generated events, the beam-energy spread.
- **source needed**: coherent resonance-background interference for phi(1020), J/psi and Upsilon(1S) on the CPU and the GPU (kColliderCS). The saved PDG Review 51 lines give no phase convention or hadronic vacuum polarisation for the gamma + V amplitude. Until then the app states the omission and its bound 2 sqrt(sigma_bg sigma_res).
- tau pairs: tau polarisation and the spin correlations between tau+ and tau- (now unpolarised and independent, said in the app).
- Measured resolution: named detector numbers (one experiment's tracker and calorimeter, from its own paper) in place of the illustrative ones. PDG 2025 Review 35 gives only per-experiment tables.
- **source needed**: a single refractive index for silica aerogel and for C4F10 (PDG 2025 Review 35 gives aerogel only as a range and no C4F10 value). Chromatic dispersion and photon counting in the RICH view.

## Whole app
- Benchmark: confirm on GitHub ui-1 that response.lab_switch.blackhole_orbit after orbit.porkchop is no longer capped (0.98.2 shows the Orbit Lab first in the preparation). If it still is, check_6b prints the PLBENCH-WAIT and PLBENCH-PREP lines with the blocker.
- **fix**: vk_compare_tests on the owner's Radeon: "card fill on its own queue" has a frame batch of 9 to 14.5 ms (limit 7.8) among about 2,600 in about every second run (pc_0.111.0.md). The CPU is not the cause: the test's thread never stopped for more than 0.03 ms. The delay is in the driver or the GPU's queue scheduling. Next: a GPU trace (Radeon GPU Profiler) of one late batch.
- **fix**: on the owner's Radeon the shader's double sine, cosine and exp are 1.7e-14 to 4.0e-14 off the C++ library's (check_blackhole `precisioncard`, limits 1e-15 and 4e-15; the same in 0.110.3). Find whether the driver contracts the terms (`precise`).
- **owner decides**: the benchmark's lag is the age of the shown picture (blackhole_view.h lagMs), not behindWorst. behindWorst counts from the first frame behind and grows for the whole movement (REPORT 0.83.0).
- The crash-safe helper: the sky's, lens's and light paths' first runs still happen in the app first. The start still waits for the four start-up programs' helpers (groups, outline, rocks, Glow dots) when another lab opens: they are made at the start, and the Black Hole, Molecule and Collider Labs read app.computeOk from them. Making them later would need those labs to follow a late change.
- Graphics quality presets, Low to Ultra, for older PCs.
- Data panel: typed data kept between runs, a fit to the user's own formula, a setup as a file, leaving out a point, asymmetric errors, Poisson fits, AIC/BIC, Voigt, York's r, a teaching mode, BibTeX. Hydrogen against Dirac levels, Birge-Sponer from measured band origins.

## Calculator
- Matrices: eigenvectors, inverse, exponential, non-Hermitian eigenvalues, sizes above 4x4, a bare 0 beside entries with a unit.
- Uncertainties carried through, °C and °F, complex ln and sin, units like GF's in base units.
- **owner decides**: the notes under the unit chips (the ħ/ω note, "too small", a formula's note) push the line and the keys down for the lines that have them. A fixed notes area would keep the keys still.
- **owner decides**: at 880 x 560 the calculator panel is about 360 px tall, so the keys are reached by scrolling (0.106.3 cut its last key row there too). A smaller keypad or a side-by-side layout would fit.
- Measuring tools on the picture (ruler, angle, stopwatch, probe). A calculator curve sent to the Data panel.
- Worked calculations: the mass formula against AME2020, heat capacity against NIST-JANAF, a Bateman decay chain. IR absorption beside measured spectra (**source needed**).

## Waiting for the owner
- 0.99.8: check the 360-degree camera over both poles and through the thick disc, the spin-0.99 outer rim and close-up shadow edge, steady GPU glare while dragging, and smooth zooming at 255 Hz on the Radeon.
- 0.99.7: look at the 30 % Eddington thick disc close up and nearly edge on (spin 0.36, 100 billion Suns, moving gas off and on) on the Radeon; optionally pc_tests.ps1 for the sky pass's frame time.
- Camera part 3, free flight (WASD or arrows, mouse look, speed scaling with distance). Not now (23 Nov 2026).
- After the owner's 0.63.1 benchmark: the worst frames of orbit.heaviest (20.7 ms) and atom.nucleus_zoom (19.1 ms).
- Paused (14 Nov 2026): element jumps with every electron for the other atoms (native/PLAN_JUMPS.md).
- "Far labels" in the Orbit Lab: the owner describes what is wrong. Photon jumps from a complex state: the owner picks an option.
- **owner decides**: Most realistic opens the Atom Lab at the Fixed scale (since 0.96.0 every lab opens most realistic), where a small atom's cloud is drawn small. Keep it, or open at Auto.
- **owner decides**: methanol's torsion is 118 cm^-1 (aug-cc-pVTZ) but 177i (aug-cc-pVDZ) at the measured shape. Calculate at the TZ minimum, or show no value.
- **owner decides**: a tone curve for the Glow core so a whole atom's outer shells show beside its core.
- Molecule realism: one fixed charge-colour scale, a deformation-density view. Maybe a fog-style cloud.
- Files the owner saves (the cloud is refused): Alpha Centauri papers (Damasso et al. 2020, Benedict & McArthur 2020, Dumusque et al. 2012, the IAU WGSN list, the IAU constellation boundaries), the island of stability, halo radii, Bardeen 1973 and Novikov & Thorne 1973, Chandrasekhar 1950 (Radiative Transfer, Table XXIV: the exact electron-scattering limb darkening), the Debrecen Photoheliographic Data (individual spots 1974-2018; the site refused, 2 tries), Shettle & Fenn 1979 (AFGL-TR-79-0214; DTIC refused twice) and OPAC (Hess, Koepke & Schult 1998, BAMS; refused once).
