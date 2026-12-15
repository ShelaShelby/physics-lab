// The Atom Lab's fixed set-ups (0.124.0: named presets; they replace the old numbered benchmark scenes of atom_bench.h).
// Each preset is the same every run: fixed random numbers, a fixed camera, no animation to wait for. The benchmark (app/bench_scenes.cpp), the
// tests (vk_compare, vk_cards, test_app) and the UI checks (PL_TEST_PRESET, ui/test_preset.cpp) use them by name. A name is never reused.
#pragma once

#include <string>
#include <vector>

#include "atom/atom_sim.h"

namespace atom {

// The presets, by name (what each sets is in atom_presets.cpp, beside its code):
//   u238_nucleus, u238_cloud_classic, u238_nucleon, og294_nucleus_large, u238_cloud_glow,
//   u238_wheel_3d, u238_sign_3d, u238_wheel_2d, u238_jump_held, u238_jumps,
//   u238_super_orthogonal, u238_super_overlap, u238_super_beats, u238_outline_first, u238_slice_drag, og294_outline_nucleus,
//   chart_flat, chart_landscape, chart_binding, chart_chain, lr266_max_zoom, u238_glow_all_true,
//   og_all_enlarged, og_all_true_zoomed, og_all_one_orbital, og_all_classic, ra_jump_all, og_nucleus_density, md_slice_super,
//   og_slice_all, u238_slice_dirac, og_side_glow, og_side_classic, u238_slice_glow_ultra, u238_slice_classic_ultra,
//   ra_emit_all, na_slice_outer, h_stark_drag, h_rabi_pulse, u238_nucleon_x_sweep, u238_charge_slice
const std::vector<std::string>& testPresetNames();
bool testPresetKnown(const std::string& name);
// Sets the lab up as the preset says (width, height: the picture in points). Every preset starts from the lab's defaults. False: no such preset.
bool testPresetSetup(AtomLab& L, const std::string& name, double width, double height);
// What the preset moves every frame (a jump held half way, the cut dragged, the field dragged ...). frame: 0, 1, 2 ... from the set-up;
// measureFrame: -1 before the counted part, then 0, 1, 2 ... It does nothing for a preset that moves nothing.
void testPresetFrame(AtomLab& L, const std::string& name, int frame, int measureFrame);
// The preset's camera turns as a steady drag does (0.8 rad a second, set by the caller's clock)
bool testPresetTurns(const std::string& name);

int heaviestAll();                                   // the heaviest Z with every-electron (Dirac-Hartree-Fock) tables
int heaviestLevelAtom();                             // the heaviest Z with level clouds and a jump on offer (levels.h levelJumps)
// (tests): the atom Z in the Glow Cloud 3D at Ultra, zoom 0, its cloud filled: every electron (Shells enlarged), or hydrogen's one
void glowAtomPreset(AtomLab& L, int Z, double width, double height);
// "view Orbit, Orbit style Modern, quark style Accurate, ..." as the lab is now
std::string presetSettingsText(const AtomLab& L);
// the same in one short line ("Atom Lab: U-238, Cloud 3D, every electron, Whole atom, True scale, Glow, 240000 dots, zoom 0.15")
std::string presetShortText(const AtomLab& L);

}  // namespace atom
