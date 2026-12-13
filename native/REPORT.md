# Report: native 0.114.0

## What changed
- New Atom Lab mode "Laser pulse (Rabi)" (hydrogen 1s <-> 2p0, Cloud 3D): exact optical Bloch equations (Steck, Rubidium 87 D Line Data rev 2.3.4, eq. 46) in `atom/rabi.h`. Γ = 0: exact rotation. Γ > 0: exact 4x4 matrix exponential. Γ = 6.2647e8 /s from `lifetime.h` (NIST ASD), 1/Γ shown as 2 s at speed 5.
- Dots by the density matrix: ρ = |r| pure + (1 − |r|) I/2. The mixed part is a new grey group 24 (CIELAB chroma 0). The pure part keeps its phase bin. No resampling. Pure states give exactly superGroup's dots.
- GPU: `kGroupsCS` uMode 2 (same buffer, same uniforms), `IGroupCompute::rabiGroups`, CPU `rabiGroups` as reference and fallback. Glow and Classic palettes take 25 groups.
- Panel: Fire laser, π/2, π, 2π pulses, Ω/Γ and Δ/Γ sliders, decay toggle, Ground/Excited/Coherence/Purity/steady state, a v–w Bloch plot with trail, guide text with limits. About lists Steck and the ASD rate.
- Hard bench scene `atom.rabi_pulse` (Ω dragged 0 → 20 Γ and back, laser on, Glow, Ultra). It needs the owner's PC benchmark run (pc_tests.ps1).

## Tests run
- `testRabi01140` (written first; it did not compile on 0.113.0): sin²(Ωt/2) to 1e-10, π/π2/2π, detuned frequency and peak, pure decay e^-Γt and e^-Γt/2, Steck eq. 47 steady state, positivity over stiff sweeps, rabiGroup = superGroup for pure states, lab pulses and decay. atom_tests 12,600 checks, app_tests 202,705, 0 failed.
- vk_compare_tests (all parts) with PL_VK_VALIDATION=1: 923 checks, 0 failed, 0 validation errors. New part gpuRabiScenes: 7 states, 0 differing dots, 3 pictures 0 pixels over 8 levels. Grey swatches 0 diff.
- New UI part `check_atom_chip.py rabi` (ui_atom_card), validation on: 12 checks, 0 failed, ρ22 = 1/3.25 at steady state, 0 of 256,000 pixels over 8 levels, 89 s.
- `check.sh job`: quick 19 of 19, ui_smoke 1 of 1 passed (6.5 min).

## Not done
- Multi-level states, dark states, AC Stark shift, fine and hyperfine 2p: out of scope (ROADMAP).
- Real GPU and 255 Hz check of atom.rabi_pulse: needs the owner's PC.

## References changed on purpose
- test_app.cpp bench counts: Hard 22 → 23, all 77 → 78, kBenchAtomScenes 49 → 50, ids list adds atom.rabi_pulse. A new scene, the job asked for it.
