# Report: native 0.107.2

## What changed
- C1 Collider: reconstruct takes each decaying charged parent's magnetic impulse p1 - p0 out of the transverse balance. Feasibility: by momentum conservation this equals the neutrinos' p_T, so the two forms asked for agree. The test finds them within 1e-10 GeV (phi -> K+ K- at 2 T, tau chains at 2 and 4 T), and MET below 1e-12 GeV with no neutrino. The impulse form keeps MET a detector quantity.
- C2 Black Hole: in all four shader copies, cardExposure keeps the card's scale (inv) and 2^stops (gEvF) apart, and applies the stops last. toneRGB returns white for an infinite luminance or one at or past L_white. tone.cpp toneScaled has the same guard (identical for finite light).
- M10 Black Hole: Radial::Ipm uses the exact E-integral form where r4 = r+- (derived in the comment). The threshold is 2e-6 r43, not the 1e-5 asked. Measured against quadrature, the E form's error grows as about 0.06 r4_/r43, and the old form loses about 1e-13 r43/r4_. At 1e-5 the error would be 6e-7. At 2e-6 the worst is 1.5e-7.
- M11 Black Hole: kKerrSkyTracePart counts the pole passages at the hit's own amplitude j - phiS/pi. M8 Orbit: moonDrawnAxes applies the IAU model only when realMoon(). M9 Orbit: planetElementsAt clamps e to [0, 0.999999] and a to at least 1e-6 AU.
- M13-M15 Calculator: overflowing parts are no longer zeroed as rounding (cleanParts, matProduct, complexOut). assoclegendre with m < 0 and l + |m| > 170 goes through lgamma and log|P|. 1/200! is below the smallest double, so the ratio alone would still give 0. mb, μb, ub, nb, pb and fb are known (SI Brochure Table 8). M16: FitResult::sigmaEff holds the sigma used in chi^2, and the Data panel's residual plot divides by it.
- M12 vk_cards (vkBlackHole01072): the camera curve from 1e-3 to 1e67 (infinite inputs included), lambda = 0 rays to the thick disc at spin 0.99 from 8 and 172 degrees, and the glare veil at 2^50. All are compact, 5.6 s for the whole blackhole part on lavapipe. LensSky::toneDecades (default 7) sets the probe's tone strip.

## Tests run
- On 0.107.1 (worktree with the new tests): collider_tests 3 failed (MET off by up to 1.66 GeV). calc_tests 14 failed (0 for exp(800 + i), the matrices and assoclegendre; nb and mb unknown). blackhole_tests 2 failed (I- off by a factor 3583, closedStateOf gave no finite state). orbit_tests and analysis_tests did not compile (no planetElementsAt, moonDrawnAxes, sigmaEff). vk_cards with the 0.107.1 shaders: C2 failed (784 NaN pixels of 1920).
- Now: collider_tests 3597 checks, calc_tests 1062, orbit_tests 3578, analysis_tests 800, PL_BH_ONLY=audit01072 blackhole_tests 5. 0 failed in each. PL_VK_PART=vulkanTwins:blackhole vk_compare_tests: 28 checks, 0 failed, 0 Vulkan validation errors.
- check.sh job: quick 19 of 19 passed (346 s), ui_smoke passed (20 s).

## Not done
- M11's check passes on 0.107.1 too. These hits have phiS < pi/2, where both pole counts agree. No view tried reached phiS > pi/2.
- The thickest disc (1e11 Suns, L/L_Edd 0.3) differs by up to 0.9 % in t on the card at any lambda, before and after this job. It is in ROADMAP, not in the check.
- kExpSumFS and the card's whole exposure path have no vk_compare check. The four cardExposure and toneRGB copies are checked to be one text (test_blackhole.cpp testTone01072). In ROADMAP.
- No new drawing, so no new benchmark scene. The owner's PC run (pc_tests.ps1) is not needed for this job.

## References changed on purpose
- None. No existing expected value changed.
