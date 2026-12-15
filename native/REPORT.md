# Report: native 0.129.0

## What changed
- Collider: e+e- -> W+W- at Born level, CC03 (Beenakker et al. 1996, hep-ph/9602351), with Breit-Wigner smearing of both W masses (new ww.h/ww.cpp). It is in Natural and can be picked as its own process. Events have four fermions, with decay classes from PDG 2025 W fractions and quark flavours from the CKM fit. Discovery has a W pair window on the CPU and in kColliderCS.
- Collider: Bhabha has the Z in the s and t channels and their interference. alpha_s runs at 3 loops from PDG 2025 alpha_s(M_Z), with b-quark matching. It sets 1 + a/pi + c2 (a/pi)^2 in q qbar and in hadronic W decays.
- Glow shoulder tone curve (render/shading.h glowShoulder, kCloudCompositeFS uTone): monotonic, keeps hue, T(1)=0.85. On in Atom Glow clouds and Molecule Show: Cloud, the same on CPU and GPU.
- Atom Nucleon zoom: a Bjorken-x control ("All x" or "One x" on a log slider from 1e-3 to 0.8) for the dots and the glow (quark_tomo.h pkMeanB2At, pkSharesAt). The readout gives x, rms b and u/d/sea/g shares. A "2D Charge Slice" view draws Miller's rho_ch(b) for the proton and the neutron (asinh colour scale, 1 fm bar, 2 pi b rho profile).
- Molecule: "Cloud shows: Deformation (bonds)" draws Delta rho = rho_mol - rho_promol as warm (+) and cool (-) dots, still and vibrating, on CPU and GPU (kMolDotsCS uNPos).
- Benchmark: Core atom.nucleon_x_sweep and collider.ww_4f_240. Extended atom.nucleon_charge_slice, mol.benzene_deformation_rot and wait.mol_deform_switch. About, changelog, ROADMAP and VERSION 0.129.0 updated. New extracts: ww_beenakker1996, pdg2025_w_boson, pdg2025_ckm.

## Tests run
- Written first: test_collider0129.inc (Beenakker Table 2 at 161-205 GeV for 3 polarisations, the gauge cancellation, 0 below 2 M_W on shell, 4-momentum and charge in 4f events, Bhabha Z parts, alpha_s vs PDG Eqs. 9.3/9.4/9.25), test_atom0129.inc (shoulder, He 1s6p outer lobe level 0 -> 56, <b^2>(x), Miller slice signs and integrals), test_density testDeformation0129 (H2O, N2, C6H6).
- collider_tests 3876/0, atom_tests 12711/0, app_tests 202692/0, density_logic 415/0, molecule_logic 690/0. vk_compare_tests with PL_VK_VALIDATION=1: 1025 checks, 0 failed, 0 validation errors. W pair scan on GPU vs CPU: worst rel. err 1.7e-7. vkShoulder0129 9/0.
- check_shaders.py 53 shaders, 0 failed. New UI part check_molecule.py:cardpicdeform 3/0. check.sh job: quick 19/19, ui_smoke passed.
- check_shell.py (ui_shell) and check_blackhole.py (ui_blackhole, _disc, _sky) passed. ui_screens, ui_molecule passed. ui_atom_card and ui_molecule_card passed but for one part each with 3 groups at once: atom_chip card (jump's first use not logged) and molecule gridlate (stopped at 300 s). Alone: card 19/0, gridlate 4/0 in 198 s (274 s already on GitHub in 0.128.0, near its 300 s limit).

## Not done
- +/- isosurface lobes of Delta rho (dots only). ROADMAP line.
- No saved source for LEP2 measured sigma_WW at 189/200 GeV or a Born value at 240 GeV, so the published W values tested are Beenakker Table 2 (161-205 GeV). At 189 and 240 GeV the table is checked against the convolution and in events.
- Needs the owner's PC (pc_tests.ps1 on this release): fps of the 4 new scenes, 0 validation errors on AMD.

## References changed on purpose
- test_collider "at 2 GeV": running alpha_s changed sigma(q qbar), so the seeded stream drew an open phi(1020) tail channel. The check is now "only open channels, no tau or W pairs".
- test_app roster: 22 Core, 7 Extended, 15 + 3 waits, 53 ids (the new scenes).
- Doubtful values: Beenakker Table 2 at 190 and 205 GeV is 0.5 to 0.8 units of the last digit off our Born (others round exactly). Eq. (49) as printed has an extra factor s. Miller's neutron tail changes sign beyond 2.68 fm (|rho| < 1e-5 e/fm^2). The <b^2>(x) widths are flat below x = 1.2e-3 (the fit's lowest x).
