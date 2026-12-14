# Report: native 0.122.0

## What changed
- Molecule density: blendVib now uses Lagrangian promolecule nuclear-cusp advection (H 1s analytic + HF atomic tables from atom::hf) plus quadratic interpolation of the smooth deformation density delta_rho = rho - rho_pro (exact at s = -1, 0, +1, single cusp at moving R_A(s), conserving N_e); kSurfaceMakeCS matches on the GPU. sampleDots uses trilinear rejection sampling inside each coarse and fine voxel.
- Molecule spectra & geometry: rotation.cpp extends hasRotation and line generation to symmetric and asymmetric tops via A, B, C constants and Jacobi/Wang diagonalization across all 15 molecules, adds HCl Herman-Wallis F(m) (Ogilvie, Rodwell & Tipping 1980 Table IV), and adds O2 3Sigma_g- spin-spin / spin-rotation triplet splitting (Johns & Lepard 1975; checked vs JPL 32001). morse.cpp adds curveD0 constrained to saved ATcT 1.228 / Altmann-Hölsch 2019 D0. Ball-and-stick atoms use linear-light Lambert spheres (kBlobFS kind 9) and curvilinear bend coordinates preserve terminal bond lengths in non-Realistic modes.
- Black Hole Lab: spin-0 thick-disc surface hits (discRayTable and kLensFS) use spherical radius hypot(R, z) in discShift (keeping cylindrical R for slab bounds and height). Clump::density (gas.cpp) and kGasPart / kLensFS / kKerrSkyFS add the polar metric term g_thth dtheta^2 = rc^2 asin(|cos theta|)^2 on thick-disc hits with zero extra uniforms or texture fetches.
- About links: one-time HTTP audit of all 335 URLs in app_text.inc fixed 3 confirmed dead/broken links (Nature DOI s41586-023-05730-4, CDS viz-bin/cat/VI/79, CCCBDB expgeom1x.asp) and added JPL 18003/32001 and Ogilvie 1980 citations. Sources pushed to the private repo (JPL H2O 18003, JPL O2 32001, Ogilvie 1980) with 3 new extracts and O2 footnote 70.

## Tests run
- Written first (failed on 0.121.0 before fixes): test_density.cpp (blendVib s=0.5 cusp & electron count, exact endpoints, sampleDots steep-gradient bias), test_rotation.cpp (H2O JPL 18003 levels, HCl Herman-Wallis ratio, O2 triplet splitting, Morse D0), test_blackhole.cpp (audit0122: spherical-radius discRayTable, Clump::density polar metric factor).
- density_tests 392/0 (dots chi-square 217.1 / 220 dof, z = -0.14), rotation_tests 746/0, blackhole_tests (PL_BH_ONLY=audit0122) 26/0, check_shaders.py 50/0, vk_compare_tests 987/0 (0 validation errors), check_sources.py ok (961 manifest lines, 152 extracts).
- Quick CTest suite + ui_smoke passed; ui_molecule (main, spheres, rotation, anharm, card, cardpiclight), ui_molecule_card (cardpic, cardpicbenzene, cardsurface 0 px over 8 levels, gridlate), and ui_blackhole_disc (gasrow 18/0, edgeon, precision 74/0) all passed.

## Not done
- Black Hole plunging-region emission inside r_ISCO: skipped per stop rule. Computing plunging-gas redshift requires radial velocity u^r in kKerrSkyFS (already at 191/192 VGPRs for 255 Hz on Radeon) and no saved T_eff profile inside ISCO at 0.1 L_Edd is in the sources repo; left in ROADMAP.md.
- pc_tests.ps1 on the owner's PC is recommended: Molecule shaders (kSurfaceMakeCS, kBlobFS kind-9 usage) and Black Hole shaders (kLensFS, kGasPart, kKerrSkyFS) changed — verify kKerrSkyFS VGPR count and frame time did not regress.

## References changed on purpose
- test_density.cpp (testPlainWaste0571): updated for Lagrangian promolecule blendVib.
- test_rotation.cpp (testWeights): 15 molecules now have rotational spectra (was 7 linear).
- check_molecule.py: H2O Ball-and-stick now emits 15 blobs (3 kind-9 spheres + 4*3 bond blobs, was 18) and H2O now exposes asymmetric-top rotation controls.
