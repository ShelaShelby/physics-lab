Sources for the Collider Lab (native 0.104.0, read 8 Dec 2026)
==============================================================
The Particle Data Group's files (copyright PDG; terms of reuse unclear) are NOT in this public repo. They are in the private repo
ShelaShelby/physics-lab-sources at data/collider/pdg2025/ (native/data/SOURCES.md lists each with its reference, URL, date and sha256).
Every PDF is kept as received, with its text made by `pdftotext -layout` and `gzip -9 -n` (the .txt.gz). The extracts here hold the
exact lines src/collider/pdg.cpp uses; tests/test_collider.cpp reads them and checks every compiled number against its line.

All from S. Navas et al. (Particle Data Group), Phys. Rev. D 110, 030001 (2024) and 2025 update:
  pdg2025_mass_width.extract.txt   https://pdg.lbl.gov/2025/mcdata/mass_width_2025.txt
      masses and total widths (GeV) of mu, tau, gamma, W, Z, pi+-, pi0, K+-, K0S, K0L, phi(1020), J/psi(1S), Upsilon(1S).
      Its electron (5.1099895000E-04) and proton (9.3827208816E-01) lines are the CODATA 2018 values. The lab uses CODATA 2022
      for both (below); REPORT 0.104.0 notes the difference.
  pdg2025_leptons.extract.txt      https://pdg.lbl.gov/2025/tables/rpp2025-sum-leptons.pdf
      mean lives of mu and tau; the decay fractions used (mu -> e nu nu, tau -> mu nu nu, e nu nu, pi nu, pi pi0 nu).
  pdg2025_mesons.extract.txt       https://pdg.lbl.gov/2025/tables/rpp2025-sum-mesons.pdf
      mean lives of pi+-, pi0, K+-, K0S (assuming CPT), K0L; decay fractions of those, of phi(1020), J/psi(1S) and Upsilon(1S).
  pdg2025_constants.extract.txt    https://pdg.lbl.gov/2025/reviews/rpp2025-rev-phys-constants.pdf
      G_F = 1.1663785e-5 GeV^-2 and the effective weak mixing angle sin^2 theta_eff (leptonic) = 0.23154 (footnote ††).
  pdg2025_formulae.extract.txt     https://pdg.lbl.gov/2025/reviews/rpp2025-rev-cross-section-formulae.pdf
      Eqs. (51.1) Breit-Wigner, (51.2) e+e- -> f fbar through a photon (with the fermion's mass), (51.8) e+e- -> gamma gamma,
      (51.24) the Z's partial widths, (51.25) f fbar -> Z -> f' fbar' with its (s - M^2)^2 + s Gamma^2 and the Z couplings L, R.
  pdg2025_kinematics.extract.txt   https://pdg.lbl.gov/2025/reviews/rpp2025-rev-kinematics.pdf
      Eq. (49.17) the two-body momentum with the Kallen function; the uniform Dalitz plot of a constant |M|^2 (Sec. 49.4.3.1).
  pdg2025_muon_decay.extract.txt   https://pdg.lbl.gov/2025/reviews/rpp2025-rev-muon-decay-params.pdf
      Eq. (57.3): the Standard Model electron spectrum x^2 (3 - 2x) (rho = 3/4), the check of the lab's V-A decays.
  pdg2025_clebsch.extract.txt      https://pdg.lbl.gov/2025/reviews/rpp2025-rev-clebsch-gordan-coefs.pdf
      Table 45.1, Y_1^1 proportional to sin(theta): e+e- -> phi -> K K goes as sin^2(theta).

Kept here (a US government dataset, NIST):
  codata2022_allascii.txt          https://physics.nist.gov/cuu/Constants/Table/allascii.txt (read 2026-12-08, 40,801 bytes,
      sha256 77fb90e66c40db3e6eb16630bc9c88e4c7c8beddbe5e71be406f2f26e3f67e67)
      The 2022 CODATA values: c, e, hbar in eV s, alpha, m_e and m_p in MeV. tests/test_collider.cpp reads them from this file.

Added in native 0.106.0 (read 8 Dec 2026; the originals are in the private repo, native/data/SOURCES.md lists each):
  pdg2025_detectors.extract.txt    https://pdg.lbl.gov/2025/reviews/rpp2025-rev-particle-detectors-accel.pdf
      Review 35, Sec. 35.5: refractive indices of the RICH radiators the lab offers: C5F12 gas n = 1.0017, C6F14 liquid n = 1.276,
      fused silica n = 1.474. Silica aerogel is given only as a range (about 1.003 to 1.26): the lab leaves it out. C4F10's index is not
      given in this review: the lab leaves it out too.
  pdg2025_passage.extract.txt      https://pdg.lbl.gov/2025/reviews/rpp2025-rev-passage-particles-matter.pdf
      Review 34, Sec. 34.7.1: Eq. (34.41) cos theta_c = 1/(n beta), threshold beta_t = 1/n; Eq. (34.43) photons per length and energy
      proportional to sin^2 theta_c (src/collider/cherenkov.cpp).
  pdg2025_zboson.extract.txt       https://pdg.lbl.gov/2025/reviews/rpp2025-rev-z-boson.pdf
      Review 55, Eq. (55.1): initial-state radiation as the Born cross section convolved with a radiator function.
  benayoun1999_isr.extract.txt     https://arxiv.org/pdf/hep-ph/9910523v1 (Mod. Phys. Lett. A 14, 2605 (1999))
      Eqs. (3), (4), (8): sigma(s) = integral W(s,x) sigma_0(s(1-x)) dx with x = E_gamma / E_beam, L = ln(s/m_e^2),
      W = Delta beta x^(beta-1) - (beta/2)(2 - x) + O(beta^2), Delta = 1 + (alpha/pi)(3L/2 + pi^2/3 - 2) + O(alpha^2),
      beta = (2 alpha/pi)(L - 1) (after Kuraev and Fadin, Sov. J. Nucl. Phys. 41, 466 (1985)). The lab keeps the first-order terms.
  actis2010_isr.extract.txt        https://arxiv.org/pdf/0912.0749 (Eur. Phys. J. C 66, 585 (2010))
      Eq. (34): the same beta, a second source for it.

Added in native 0.118.0 (read 13 Dec 2026; the originals are in the private repo, native/data/SOURCES.md lists each):
  pdg2025_qcd.extract.txt          https://pdg.lbl.gov/2025/reviews/rpp2025-rev-qcd.pdf
      Review 9, Eqs. (9.7)-(9.9a): R = N_c sum e_q^2 (1 + alpha_s/pi + ...); Eq. (9.25): alpha_s(M_Z^2) = 0.1180.
  pdg2025_standard_model.extract.txt  https://pdg.lbl.gov/2025/reviews/rpp2025-rev-standard-model.pdf
      Review 10, Eq. (10.20): the running of alpha to M_Z, Delta alpha_had^(5)(M_Z^2) = 0.02760.
  pdg2025_gauge_bosons.extract.txt https://pdg.lbl.gov/2025/tables/rpp2025-sum-gauge-higgs-bosons.pdf
      The Z's fractions (hadrons, invisible, e+e-, mu+mu-, tau+tau-) that the Natural mix at the Z is tested against.
  actis2010_vp.extract.txt         https://arxiv.org/pdf/0912.0749 (Eur. Phys. J. C 66, 585 (2010))
      Eqs. (21), (22), (24), (25): the photon's self-energy from the lepton loops and a narrow resonance; Eq. (61): Bhabha in the s and t channels.
  pdg2025_passage_detector.extract.txt  https://pdg.lbl.gov/2025/reviews/rpp2025-rev-passage-particles-matter.pdf
      Review 34: Bethe (34.4)-(34.6), Highland (34.16), bremsstrahlung (34.29), (34.30), pair production (34.31), (34.32),
      the shower's Gamma profile and t_max (34.35), (34.36), the Moliere radius (34.37), Frank-Tamm (34.44).
  pdg2025_anp_{beryllium,silicon,pbwo4,iron}.extract.txt  https://pdg.lbl.gov/2025/AtomicNuclearProperties/HTML/<material>.html
      D. E. Groom (PDG), Atomic and Nuclear Properties of Materials: density, Z/A, I, minimum ionisation, X_0, lambda_I, E_c, R_M.
      The Sternheimer density-effect parameters are not used: the lab takes the density effect's high-energy form only.
  dispersion_silica_malitson.extract.txt  https://refractiveindex.info/database/data/main/SiO2/nk/Malitson.yml (CC0)
      I. H. Malitson, J. Opt. Soc. Am. 55, 1205 (1965): three-term Sellmeier fit of fused silica, 0.21-6.7 um.
  dispersion_c6f14_chang.extract.txt     https://refractiveindex.info/database/data/organic/C6F14%20-%20perfluorohexane/nk/Chang.yml (CC0)
      H.-J. Chang et al., Opt. Mater. Express 14, 1253 (2024): one-term Sellmeier fit of liquid C6F14. The database gives 0.4-2.0 um as
      the fit's range; the paper's title says it measured from 0.5 um. The lab uses 400-700 nm.
  No dispersion source for C5F12 gas was found and saved: the lab keeps its one index (1.0017) for every colour and says so.

Added in native 0.129.0 (read 15 Dec 2026; the originals are in the private repo, native/data/SOURCES.md lists each):
  ww_beenakker1996.extract.txt     https://arxiv.org/pdf/hep-ph/9602351 (Physics at LEP2, CERN 96-01, Vol. 1, p. 79 (1996))
      Eqs. (9), (11)-(13): the Born amplitude of e+e- -> W+W- (nu_e t channel, gamma and Z s channel); Table 2: its cross sections
      at 161-205 GeV with M_W = 80.26 GeV; Eqs. (43)-(51): the CC03 convolution with Breit-Wigner W masses. Eq. (49) as printed has
      an extra factor s (wrong dimension). The lab uses the amplitude itself, which fixes the three coefficients.
  pdg2025_ckm.extract.txt          https://pdg.lbl.gov/2025/reviews/rpp2025-rev-ckm-matrix.pdf
      Review 12, Eq. (12.27): the magnitudes of the CKM elements (the quark flavours of hadronic W decays).
  pdg2025_w_boson.extract.txt      https://pdg.lbl.gov/2025/tables/rpp2025-sum-gauge-higgs-bosons.pdf
      The W mass, full width and W+ decay fractions.
  pdg2025_qcd.extract.txt (blocks qcd.rge, qcd.match, qcd.c2): Eq. (9.3) the running of alpha_s with b0, b1, b2; Eq. (9.4) the
      matching at the b quark with c20 = -11/(72 pi^2); Eq. (9.9a) c2 = 1.9857 - 0.1152 n_f.
  pdg2025_mass_width.extract.txt (block mc.5): the b quark's MS-bar mass 4.183 GeV, where n_f changes from 4 to 5.
