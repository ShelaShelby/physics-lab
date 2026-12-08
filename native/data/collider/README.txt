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
