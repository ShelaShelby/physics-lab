// The automatic benchmark (Performance card -> Benchmark), v2 (0.124.0): three profiles of fixed scenes (Quick, Standard, Full), each moving as a user
// does, VSync off; then the waits for a finished picture and each lab left alone. The numbers, the timing and the text are in app/bench.h, the lists in
// app/bench_scenes.h, the JSON result in app/bench_json.h.
#pragma once

#include <string>
#include <vector>

#include "app/bench.h"
#include "render/renderer2d.h"
#include "ui/orbit_panel.h"

struct SDL_Window;
namespace render { class VkBackend; }

namespace ui {

// The Benchmark button and a note, for the Performance card. Disabled, with a tooltip that says why, while the Learn page covers the lab, during a
// Journey or while a picture is being saved.
void benchmarkButton(AppState& app);
// The benchmark's own windows: the profile picker (Start / Cancel), the live HUD while it runs, the result's tabs. Call every frame.
void benchmarkWindow(AppState& app);
// At the start of every frame, before its physics: sets up the next scene and moves it.
void benchmarkBeginFrame(AppState& app, render::Renderer2D& renderer, int fbW, int fbH);
// 0.124.0: once per frame after its present, with that frame's own record (main.cpp). The frame's id is benchmarkFrameId() of the frame.
void benchmarkFrameRecorded(AppState& app, const app::FrameRecord& r);
long long benchmarkFrameId();
// Around vk.render(): the GPU timestamps of the frame (render/vk_backend.h benchTimer), only while the benchmark runs.
void benchmarkGpuBegin(AppState& app);
void benchmarkGpuEnd(AppState& app);
// the window and the Vulkan backend (null: none, as in tests); set once at start
void benchmarkUse(SDL_Window* window, render::VkBackend* vk);

// For automatic checks, call every frame:
//   PL_BENCH=ask opens the dialog, PL_BENCH=start starts at once (at the fifth frame)
//   PL_BENCH_PROFILE=quick|standard|full (default standard), PL_BENCH_LAB=<lab> (the lab filter), PL_BENCH_REPEATS=1..3
//   PL_BENCH_ONLY=<id>,<id>,...: only those scenes, waits and rests (in the lists' order)
//   PL_BENCH_WARMUP, PL_BENCH_MEASURE: shorter times (s); PL_BENCH_QUIT: the app ends after the result is saved
void benchmarkTestHook(AppState& app);

// 0.56.1: the lab on screen has its finished picture (nothing is being made for it): the start-up time, the waits and the labs left alone use it.
bool benchLabFinished(AppState& app, render::Renderer2D& renderer);

}  // namespace ui
