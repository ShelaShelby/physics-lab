// 0.124.0: the GPU-against-CPU tests keep the old scene numbers in their labels ("scene 13 2p z + 2p x"). This maps such a number to the named Atom
// Lab preset (atom/atom_presets.h). The presets are independent of the benchmark's scene list (app/bench_scenes.cpp).
#pragma once

#include <string>

inline std::string atomPresetOld(int which) {
    static const char* const n[50] = {
        "u238_nucleus", "u238_cloud_classic", "u238_nucleon", "og294_nucleus_large", "u238_cloud_glow", "u238_wheel_3d", "u238_sign_3d", "u238_wheel_2d",
        "u238_jump_held", "u238_jumps", "u238_super_orthogonal", "u238_super_overlap", "u238_super_beats", "u238_outline_first", "u238_slice_drag",
        "og294_outline_nucleus", "chart_flat", "chart_landscape", "chart_binding", "chart_chain", "", "", "", "", "", "", "", "", "", "",
        "lr266_max_zoom", "u238_glow_all_true", "", "og_all_enlarged", "og_all_true_zoomed", "og_all_one_orbital", "og_all_classic", "ra_jump_all",
        "og_nucleus_density", "md_slice_super", "og_slice_all", "u238_slice_dirac", "og_side_glow", "og_side_classic", "u238_slice_glow_ultra",
        "u238_slice_classic_ultra", "ra_emit_all", "na_slice_outer", "h_stark_drag", "h_rabi_pulse"};
    return which >= 0 && which < 50 ? n[which] : "";
}
