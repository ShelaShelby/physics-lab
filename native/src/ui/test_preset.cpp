#include "ui/test_preset.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "render/vk_backend.h"
#include "ui/lab_presets.h"
#include "ui/orbit_panel.h"
#include "orbit/nbody.h"

namespace ui {

namespace {
struct TestPreset {
    std::string name;
    std::vector<std::string> list;                       // PL_TEST_PRESET=a,b,c: each in turn, PL_TEST_PRESET_EACH seconds each
    double each = 0, since = 0;
    std::size_t at_ = 0;
    int at = 2, stop = 0, measureAt = 0, shotFrame = -1;
    double dt = 1.0 / 60;
    int appFrame = 0, frame = -1;                        // frames of the app; frames since the set-up (-1: not set up yet)
    std::string lastPath;
    bool shot = false, done = false;
};
TestPreset& tp() {
    static TestPreset t = [] {
        TestPreset r;
        if (const char* v = SDL_getenv("PL_TEST_PRESET")) {
            std::string all = v, one;
            for (char c : all + ",") {
                if (c == ',') { if (!one.empty()) r.list.push_back(one); one.clear(); }
                else one += c;
            }
            if (!r.list.empty()) r.name = r.list[0];
        }
        if (const char* v = SDL_getenv("PL_TEST_PRESET_EACH")) r.each = std::atof(v);
        if (const char* v = SDL_getenv("PL_TEST_PRESET_AT")) r.at = std::atoi(v);
        if (const char* v = SDL_getenv("PL_TEST_PRESET_STOP")) r.stop = std::atoi(v);
        if (const char* v = SDL_getenv("PL_TEST_MEASURE_AT")) r.measureAt = std::atoi(v);
        if (const char* v = SDL_getenv("PL_TEST_SHOT_FRAME")) r.shotFrame = std::atoi(v);
        if (const char* v = SDL_getenv("PL_FIXED_DT")) { const double d = std::atof(v); if (d > 0) r.dt = d; }
        for (const std::string& n : r.list)
            if (!labPresetKnown(n)) { std::printf("PLTEST-PRESET %s: no such preset\n", n.c_str()); r.name.clear(); r.list.clear(); break; }
        return r;
    }();
    return t;
}
std::string fileName(std::string n) {
    for (char& c : n) if (c == ':' || c == '/' || c == '\\') c = '_';
    return n + ".bmp";
}
}  // namespace

bool testPresetActive() { return !tp().name.empty(); }
bool testPresetDone() { return tp().done; }

void testPresetBeginFrame(AppState& app) {
    TestPreset& t = tp();
    if (t.name.empty()) return;
    t.appFrame++;
    const double now = double(SDL_GetTicksNS()) * 1e-9;
    // the next preset of the list: after PL_TEST_PRESET_EACH seconds, once the path is decided (no card program still waiting for its start-up check,
    // as the benchmark's warm-up holds), at most three times as long
    const bool undecided = t.lastPath.find("once its start-up check has passed") != std::string::npos;
    const bool next = t.frame >= 0 && t.each > 0 && now - t.since >= t.each && (!undecided || now - t.since >= 3 * t.each);
    if (next && t.at_ + 1 >= t.list.size()) t.done = true;
    if (next && t.at_ + 1 < t.list.size()) {
        t.name = t.list[++t.at_];
        t.frame = -1;
        t.lastPath.clear();
    }
    if (t.frame < 0) {
        if (t.appFrame < t.at || app.canvasW <= 1) return;
        app.prefs.motion = "off";                        // the presets move whatever Reduced motion says (a held jump measures nothing), as the benchmark's scenes
        const bool vsync = app.vsync;
        labPresetSetup(app, t.name);
        app.vsync = vsync;                               // (the benchmark measures with VSync off; a check keeps the app's own, as its pictures were made with it)
        // an Atom Lab preset held still at the end starts paused: its cloud is then made by the paused frames only (each fills the moved plane), the same on the
        // card and on the processor. (The checks' Atom Lab started paused under Reduced motion before 0.124.0, PL_ATOM_BENCHSCENE.)
        if (t.stop > 0 && t.name.rfind("atom:", 0) == 0) app.paused = true;
        t.frame = 0;
        t.since = now;
        std::printf("PLTEST-PRESET %s line: %s\n", t.name.c_str(), labPresetLine(app, t.name).c_str());
    }
    if (t.stop > 0 && t.frame == t.stop) app.paused = true;   // still from the stop on: the app paused too, so the picture fills once and stays (a still picture to compare)
    if (t.stop <= 0 || t.frame < t.stop) {
        const double u = t.frame * t.dt;
        if (t.name=="orbit_sandbox" && t.frame==26) {
            // The UI test launches Earth and presses the middle mass button through SDL.
            const auto& w=app.view.box.world;
            const bool spawned=w.bodies.size()==11 && w.selected==10 && w.bodies.back().kind==orbit::sandbox::Earth;
            const bool edited=spawned && w.bodies.back().gm==2*orbit::kRealGMEarthAlone;
            std::printf("PLSANDBOX spawned=%d edited=%d stepped=%d\n",int(spawned),int(edited),int(w.elapsed>0));
        }
        labPresetFrame(app, t.name, u, t.frame > 0 ? t.dt : 0.0, t.frame, t.frame - t.measureAt);
    }
    if (t.name.rfind("atom:", 0) == 0) app.atom.hold = true;   // the decay clock held after the stop too (the nucleus stays the one the preset names)
    if (t.stop <= 0 || t.frame < t.stop) app.benchSceneFrames++;   // (main.cpp: a frame that moved, not a frame at rest)
}

void testPresetEndFrame(AppState& app, render::VkBackend* vk) {
    TestPreset& t = tp();
    if (t.name.empty() || t.frame < 0) return;
    const std::string p = labPresetPath(app, t.name, vk != nullptr);
    if (t.name == "atom:og_nucleus_density")             // the still and the turning half apart: the density grids made so far, whether the Density look drew
        std::printf("PLTEST-NUCDENS u=%.3f turning=%d grids=%ld density=%d\n", t.frame * t.dt, t.frame * t.dt > kPresetNucDensStillS ? 1 : 0,
                    app.atomView.densityGridsMade(), app.atom.s.densityDrawn ? 1 : 0);
    if (t.name=="orbit_sandbox" && (t.frame==100 || t.frame==122)) {
        const auto& box=app.view.box;
        const auto& w=box.world;
        const bool held=app.set.view3D && box.tracking && w.selected==10 && w.bodies.size()==11 &&
                        w.bodies.back().kind==orbit::sandbox::Earth && !app.view.gliding();
        if (t.frame==100) std::printf("PLSANDBOX following=%d\n",int(held));
        else std::printf("PLSANDBOX deleted=%d\n",int(w.selected<0 && !box.tracking && w.bodies.size()==10));
    }
    if (p != t.lastPath) { t.lastPath = p; std::printf("PLTEST-PATH %s | %s\n", t.name.c_str(), p.c_str()); std::fflush(stdout); }
    if (!t.shot && t.shotFrame >= 0 && t.frame >= t.shotFrame && vk) {
        t.shot = true;
        std::vector<uint8_t> px;
        int w = 0, h = 0;
        if (vk->readback(px, w, h) && w > 0 && h > 0) {
            if (SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ABGR8888)) {
                for (int y = 0; y < h; y++) std::memcpy(static_cast<uint8_t*>(s->pixels) + std::size_t(y) * std::size_t(s->pitch), px.data() + std::size_t(y) * std::size_t(w) * 4, std::size_t(w) * 4);
                SDL_SaveBMP(s, fileName(t.name).c_str());
                SDL_DestroySurface(s);
                std::printf("PLTEST-SHOT %s frame %d %s\n", t.name.c_str(), t.frame, fileName(t.name).c_str());
            }
        }
    }
    t.frame++;
}

}  // namespace ui
