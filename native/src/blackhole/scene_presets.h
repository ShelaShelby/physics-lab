// 0.124.0: the Black Hole Lab's fixed set-ups by name (they replace the old benchmark ids of bench_settings.h). No graphics, so tests/test_app.cpp
// can read them back. The benchmark (ui/benchmark.cpp) and the UI checks (PL_TEST_PRESET, ui/test_preset.cpp) set the lab from these and then
// move the camera themselves.
#pragma once

#include <string>
#include <vector>

#include "blackhole/lab.h"
#include "blackhole/spin_sky.h"   // kSpinTop

namespace blackhole {

// kerr_spin_orbit: spin 0.99, the disc on at its thickness, the eye's glare on, the camera at 2.2 GM/c^2 just above the disc's surface, 360 degrees
// kerr_horizon_360: spin 0.99, the disc out to 2000 GM/c^2, the moving gas and the clump at the fastest rate, 2.2 GM/c^2, 360 degrees, the glare on
// kerr_dolly_radii: spin 0.99, the disc against the spin, the special radii shown, the moving gas on, the camera at the farthest distance (1000)
// kerr_equations_ink: the Equations paper skin, spin 0.9, 10 GM/c^2, 60 degrees, 80 degrees from the axis, the moving gas at the fastest rate
// kerr_all_light: Light: All light, spin 0.9, 20 GM/c^2, 90 degrees, 80 degrees from the axis
// kerr_moving_gas: spin 0.9, 10 GM/c^2, 60 degrees, 80 degrees from the axis, the moving gas and the clump at the fastest rate
// kerr_resize: spin 0.9, the disc on, the moving gas and the clump
// static_spin: spin 0.9, the disc and the glare on, the moving gas off (a still picture)
// live_gas: spin 0.9, the disc and the glare on, the moving gas on (it is drawn anew each frame)
const std::vector<std::string>& scenePresetNames();
Settings scenePreset(const std::string& name, bool& ok);   // ok false: no such preset (the defaults are returned)

}  // namespace blackhole
