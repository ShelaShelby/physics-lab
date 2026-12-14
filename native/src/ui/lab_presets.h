// 0.124.0: the labs' fixed set-ups by name, shared by the benchmark (ui/benchmark.cpp) and the UI checks (PL_TEST_PRESET, ui/test_preset.cpp).
// Neither depends on the other: a benchmark scene id (app/bench_scenes.cpp) can change while the checks keep their presets.
//
// Names:
//   orbit_heaviest, orbit_real_fast, orbit_saturn, orbit_earth_eclipse, orbit_flyby, orbit_saturn_real_max, orbit_sun_surface, orbit_neptune_stars,
//   orbit_comet_tails, orbit_alphacen, orbit_porkchop, molecule_density, molecule_vib_density, collider_material, collider_tau,
//   atom:<an Atom Lab preset of atom/atom_presets.h>, bh:<a Black Hole Lab preset of blackhole/scene_presets.h>
#pragma once

#include <string>

#include "ui/orbit_panel.h"

namespace ui {

bool labPresetKnown(const std::string& name);
// Sets the lab up (the app's pages and panels closed, Simple planet physics, VSync left as it is). False: no such preset.
bool labPresetSetup(AppState& app, const std::string& name);
// What the preset moves: u the seconds since the set-up (by the caller's clock), dt the step since the last frame, frame the frames since the set-up.
// measureFrame: -1 before the counted part, then 0, 1, 2 ... (the Atom Lab's presets that act at the counted part's start).
void labPresetFrame(AppState& app, const std::string& name, double u, double dt, int frame, int measureFrame);
// Which path drew it (the graphics card or the processor, and why), as the Performance card says it. vk: Vulkan is up.
std::string labPresetPath(AppState& app, const std::string& name, bool vk);
// One short line of what the lab really ran with (zoom, distance, the atom's settings)
std::string labPresetLine(AppState& app, const std::string& name);

// every lab at its defaults (the benchmark's waits and rests start from them)
void labsToDefaults(AppState& app);
// every lab at the settings a first start opens with (the Most realistic list, app/realistic.h)
void labsToRealistic(AppState& app);
// the pages and panels closed, VSync off, Simple planet physics (each preset starts from this)
void labCommonSetup(AppState& app);

constexpr int64_t kPresetEclipseMs = 1786556760000LL;   // 12 Aug 2026 17:46 UTC: the app's own Moon puts its shadow on Earth (tests/test_app.cpp testBenchEclipseDate)
constexpr int64_t kPresetSpotDayMs = 1715299200000LL;   // 10 May 2024 00:00 UTC: NOAA's Solar Region Summary of that date lists 7 sunspot groups
constexpr double kPresetSunZoom = 2.6;
// atom:og_nucleus_density stands still for this long (seconds of its own clock), then turns 0.8 rad a second
constexpr double kPresetNucDensStillS = 3.5;

}  // namespace ui
