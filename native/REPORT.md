# Report: native 0.117.0

## What changed
- Atom Lab nucleus: Density look now covers the whole Nucleus layer (`AtomLab::nucLook`). H-2 to Ca-40 drew nucleons there before. Dived into a nucleon of a big nucleus, neighbours drop to faint context (`nucleonContext`: glow 0.15/0.10, dots 0.08/none). Info plate: many-electron atoms give the nucleon/quark lines at Nucleon zoom (`nucleonLines`). H-1/H-2 lose the electron phase line there. The proton line says its rest-frame density is frame dependent.
- Glow under the quark dots: Gaussians cut at 3 sigma with the e^-9 pedestal removed, widened by 1/0.994996 so the drawn <b^2> equals w (was 0.839 w). New shader kind 11 for the PL_NUC_OLDGLOW reference. Exposure uses the drawn profile. Cull share is srgbDecode(0.5/255). Culls use the 2.4 fm dot reach. Dots are drawn from the truncated Gaussian (no ring at 2.4 fm). fuzz table: 65 samples, edge value 0.0047 removed. Antiquark rings (kind 7) anti-aliased. Gluon grey neutral (226 / 92).
- make_parton_tomography.py: true trapezoid. The table was regenerated from the saved ABM11 grid. The cumulative shares drop by 0.0575 % and now equal the script's fine-grid integrals (u_v 0.2967, g 0.4046).
- Stark: `stark::fineSet` diagonalises fine structure + Lamb shift (dirac.h) + F z + the other n's F^2 term inside each n, per m_j. Stark card: the diagram uses these levels. A new n = 2 weak-field panel shows the quadratic-to-linear turn, with the old lines dashed.
- Zeeman: the diamagnetic term (mu_B B)^2/(2 E_h) <r^2 sin^2 theta> for the one-electron atom inside each term (Term::r2). Limits, Learn and About texts updated.

## Tests run
- Written first: tests/test_atom0117.inc. On 0.116.0 behaviour (stubs giving the old results): 33 of 12,669 atom checks failed (Density look 5, glow moment 3, isolation 6, info plate 6, Stark Lamb 2, Zeeman 11). After the fixes: 0 failed.
- `check.sh job`: quick 19 of 19 passed, ui_smoke 1 of 1 passed, check_sources ok (on the build before two last small edits: a skip in the exposure sum and the About text).
- By hand: ui_atom (check_atom_chip, check_atom_toolbar, check_022 honest, classicsliceglow) and ui_atom_card (card, carddirac, cardstark, rabi, check_6c nucdens, nucdenscard: the Density look GPU against CPU, limit 1 % of pixels over 8 levels): both passed (258 s and 557 s) on the final build. quick was run again on the final build: 19 of 19 passed.

## Not done
- Stark line components stay without fine structure (said in the app and in ROADMAP). Lamb shift for n >= 3: no source, as before.
- Zeeman diamagnetic: l / l +- 2 mixing within n and many-electron atoms left out (ROADMAP).
- No new bench scene. The Density look on light nuclei uses the same grid as atom.nucleus_density (capped at 256 cells; the biggest nucleus stays the hardest view). The glow quads are wider (3 sigma). pc_tests.ps1 on the owner's PC is recommended for atom.nucleus_zoom and atom.nucleon (shader kinds 7, 10 and 11 changed).
- check_6c.py nucglow no longer exists, so the stack-against-blobs check was not run.

## References changed on purpose
- test_zeeman.inc (Paschen-Back slopes, linear trace per M block): these check the linear part, so their terms set r2 = 0. The B^2 term is tested in test_atom0117.inc.
- quark_tomo_data.h kTxCum_*: the corrected trapezoid. test_qcd044 still passes.
- vk_compare testFuzzTable01021: the reference is now (x K1(x) - v_end) / (1 - v_end) at all 63 interior samples of the 65 (the deliberate edge taper). It failed in the first GitHub Linux run of this job (vk_cards). Fixed in a second commit: 923 Vulkan checks, 0 failed here.
