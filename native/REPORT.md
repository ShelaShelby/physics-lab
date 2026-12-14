# Report: native 0.123.0

## What changed
- Orbit accurate step (nbody.cpp): accurateAccel computes each pair's distance, 1/r^3 and the EIH potentials once. The five GBS stages run on up to 3 helper threads. Each thread takes the next free stage, so a thread the system has not woken never holds the step back. The stages are combined in the old order. Results are bit-identical. The step takes 40 µs instead of 119 µs on the build machine (3x, 4 cores).
- Atom Stark mode (stark.cpp, atom_panel.cpp): fineSet keeps the field-free fine-structure matrix and field terms per (n, 2mj, N) and uses a Jacobi solver without eigenvectors. lineComponents keeps the field-free components per line. The weak-field diagram is cached per (mu, N). Bit-identical to the old functions (kept as fineSetDirect and lineComponentsDirect for the tests).
- Atom nucleus glows: one pass over the picture (Renderer2D::glowField, kBlobFS kind 12). Each 128-pixel tile sums the profiles of the stacks that reach it (at most 64 per draw). The old one-quad-per-stack path stays behind PL_NUC_STACKGLOW=1.
- Collider 3D view (collider_view.cpp): each tower projects its 8 corners once. The parts are sorted with a radix sort that gives the same order as before. Circles and lines reuse their buffers.
- Collider Discovery: the CPU scan computes its points on all cores, then draws the Poisson counts in the old order (same numbers). The peak-pair statistic is computed off the frame.

## Tests run
- Written first: test_orbit0123.inc (the 0.122.0 accurate step copied verbatim, 400 days forward and back, GR on and off, memcmp of the state) and test_atom0123.inc (fineSet and lineComponents against the 0.122.0 functions bit for bit, n = 1..5, every 2mj, N = 0 and 1, two reduced masses).
- nbody_tests 75/0, atom_tests 12671/0, collider_tests 3799/0, jpl_tests 62/0, vk_compare_tests 987/0 (0 validation errors), glsl_shaders passed.
- Glow pictures (1280x800, scenes atom.nucleus_zoom, atom.nucleon, glow-all): one pass against the old path at most 30 pixels over 8 levels (0.003 %). The only other differences are the frame-time text.
- check.sh job: quick 19/19 and ui_smoke passed. A first run had orbit_physics time out (600 s) under parallel load. The fixed stage split was the cause, fixed as above (now 98 s). ui_atom_card passed, check_shell.py collider 19/0.

## Not done
- The build machine has no real GPU. pc_tests.ps1 on the owner's PC is required after the push to confirm all four scenes are over 255 Hz again.
- collider.material: the draw still takes about 2.5 ms of CPU on the build machine (20,000 parts). Drawing the detector on the GPU is in ROADMAP.md.
- response.collider_isr_scan: on the build machine the card is not ready in time and the CPU scan runs (225 ms instead of 700 ms on 4 cores). The card's readback was already polled without waiting.

## References changed on purpose
- None.
