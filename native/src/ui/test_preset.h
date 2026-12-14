// 0.124.0: PL_TEST_PRESET, the UI checks' own set-ups (ui/lab_presets.h), independent of the benchmark's scene list (app/bench_scenes.cpp) and of
// ui/benchmark.cpp. The GPU-against-CPU picture checks (check_orbit_ui.py, check_atom_chip.py, check_molecule.py, check_6c.py) use it.
//   PL_TEST_PRESET=<name>        the preset (ui/lab_presets.h), set up at frame PL_TEST_PRESET_AT (default 2) once the picture has its size
//   PL_FIXED_DT=<s>              the preset moves by frames of this length (default 1/60 s), so two runs draw the same frames
//   PL_TEST_PRESET_STOP=<n>      nothing moves from the preset's frame n on, the app paused (a still picture)
//   PL_TEST_MEASURE_AT=<n>       the preset's counted part starts at its frame n (an Atom Lab preset that acts then; default 0)
//   PL_TEST_PRESET=a,b,c with PL_TEST_PRESET_EACH=<s>: each preset in turn for s seconds, held while a card program's start-up check is undecided
//                                (at most 3 s each), and the app ends after the last one (testPresetDone)
//   PL_TEST_SHOT_FRAME=<n>       the picture of the preset's frame n saved as <name>.bmp (':' written as '_') in the working folder
// Printed: "PLTEST-PRESET <name> line: ..." after the set-up, and "PLTEST-PATH <name> | <path>" whenever the path that draws it changes.
#pragma once

#include "ui/orbit_panel.h"

namespace render { class VkBackend; }

namespace ui {

bool testPresetActive();
void testPresetBeginFrame(AppState& app);                    // before the frame's physics (the set-up and the movement)
void testPresetEndFrame(AppState& app, render::VkBackend* vk);   // after the frame is drawn (the picture saved, the path printed)
bool testPresetDone();                                       // a list with PL_TEST_PRESET_EACH has shown its last preset: the app ends

}  // namespace ui
