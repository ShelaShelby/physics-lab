# Report: native 0.118.0

## What changed
- ee_sim and kColliderCS: α(s) runs (Actis 2010 lepton loops plus PDG Review 10's Δα_had). The massive Born keeps β(3−β²)/2 for the vector part and β³ for the axial part. J/ψ and Υ(1S) are coherent in μμ (VMD, Actis Eq. (24)). The φ width grows as p_K³. τ→ππ⁰ν has the ρ(770) shape. New processes: Bhabha (s + t, |cosθ| ≤ 0.95), qq̄ (N_c = 3, 1 + αs/π) and Z→νν̄.
- qq̄ fragmentation is the lab's own sketch. It is exact in 4-momentum and charge.
- detector.cpp: DetectorModel::Realistic, the new default ("Detector material" row). Be pipe, Si layers, PbWO4 ECAL, Fe HCAL and Fe yoke use PDG ANP values. Physics per step: Bethe dE/dx, Highland scattering, brems and conversions in the thin layers, EM showers (Gamma profile, Molière spread), and hadron showers after an exponential first interaction. A 2-zone field: B_yoke = −B·Rs²/(Rout²−Rin²).
- Discovery: smearing gains θ and φ errors, separate ECAL and HCAL terms, and 1/p_T scaled by bRef/B. Scans can add a Gaussian beam spread (64 nodes per point, kColliderCS mode 3). loopF uses a stable form: the old (1−b) lost all digits in float.
- RICH: Sellmeier n(λ) for fused silica (Malitson 1965) and C₆F₁₄ (Chang 2024). Photons are drawn from Frank-Tamm over 400–700 nm. C₅F₁₂ keeps one n, and the app says so.
- New Hard bench scene collider.material and a new wait, response.collider_spread_scan. About, guide, limits, changelog and ROADMAP updated. VERSION is 0.118.0.

## Tests run
- Written first: tests/test_collider0118.inc. A probe run against 0.117.0 sources found 9 behaviours failing: α running, β³ axial, J/ψ dip, φ threshold, 0 % invisible and 0 % hadrons at the Z, ρ peak (mode 0.975 GeV), a single photon deposit, no yoke bend. Four more parts have no API in 0.117.0: n(λ), B in pairMassEvent, beam spread and Bhabha.
- collider_tests: 3799 checks, 0 failed. Realistic Z→qq̄ reconstruct takes 0.61 ms median and 0.99 ms worst. app_tests: 202768 checks, 0 failed.
- vk_compare PL_VK_PART=gpuCollider: 135 checks, 0 failed. These add spread scans, the qq̄, Bhabha and νν bursts, B = 1 T and channel-count χ².
- `check.sh job`: quick 19 of 19 and ui_smoke 1 of 1 passed. check_shell.py collider by hand: 19 checks, 0 failed. check_sources: ok.

## Not done
- Hadron shower profile: no published Gflash parameters are saved, so the e^(−λ) fall-off is the lab's own. There are no Sternheimer parameters (asymptotic density effect only) and no Landau fluctuations.
- No C₅F₁₂ dispersion source was found. Also left out: τ spin correlations and the other τ modes (28.5 %), the Z in Bhabha's t channel, tuned fragmentation and no field in the end-cap iron (all in ROADMAP).
- pc_tests.ps1 on the owner's PC is recommended: kColliderCS changed (mode 3, new uniforms) and so did the Collider 3D drawing (shower slices). The new collider.material scene needs its first hardware numbers.

## References changed on purpose
- test_collider (51.2) and (51.3) now use α(s)², because the coupling runs. The 2 GeV mix allows Bhabha and qq̄.
- φ radiative tail: the mix there is mostly Bhabha (falling as 1/s) and the φ width grows as p_K³, so the Born curve is lower at M + 2Γ. The test now checks ISR/Born there (> 1 and > at M − 2Γ). The 0.108.0 tower pick: overlapping slices pick the nearest centre.
- test_app bench lists: 24 and 79 scenes, 49 waits. vk_compare: the job poll limit was raised to 60 s, because the software driver compiles the larger shader slowly.
