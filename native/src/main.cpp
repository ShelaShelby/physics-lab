#include <chrono>
// Physics Lab: the app's start, the window, the frame loop and the input.
//
// One window: the lab's picture (drawn with Vulkan: render/vk_backend.h, render/renderer2d.h), the controls on
// the right (Dear ImGui). The physics runs in fixed steps of 1/240 s of real time, like

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "app/gpu_guard.h"
#include "app/gpu_helper.h"
#include "app/frame_cost.h"
#include "app/app_data.h"
#include "app/bench.h"
#include "app/frame_time.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "orbit/lines_check.h"
#include "orbit/ring_check.h"
#include "molecule/surface_check.h"
#include "orbit/format.h"
#include "orbit/units.h"
#include "render/renderer2d.h"
#include "render/vk_backend.h"
#include "render/vk_card.h"
#include "ui/changelog.h"
#include "ui/fonts.h"
#include "ui/learn.h"
#include "ui/shell_widgets.h"
#include "ui/look.h"
#include "ui/settings.h"
#include "ui/shot.h"
#include "ui/benchmark.h"
#include "ui/test_preset.h"
#include "orbit/sky.h"
#include "ui/app_pages.h"
#include "ui/app_tabs.h"
#include "atom/atom_presets.h"
#include "atom/outline.h"
#include "atom/atom_view.h"
#include "ui/atom_learn.h"
#include "ui/molecule_learn.h"
#include "ui/blackhole_learn.h"
#include "ui/collider_learn.h"
#include "blackhole/blackhole_view.h"
#include "blackhole/gas.h"
#include "ui/power.h"
#include "app/display_scale.h"
#include "atom/atom_tools.h"
#include "ui/atom_panel.h"
#include "ui/orbit_panel.h"
#include "ui/celestial_panel.h"
#include "ui/porkchop_runner.h"
#include "ui/collider_runner.h"
#include "ui/reading.h"
#include "ui/input_log.h"
#include "imgui_internal.h"
#include "ui/shell.h"
#include "ui/shell_test.h"
#include "molecule/molecule.h"
#include "molecule/molecule_view.h"

namespace {

#include "ui/icon_data.inc"      // kIconRgba: the window icon (64 x 64)

SDL_Window* createWindow(float scale, const app::WindowState& ws) {   // 0.59.0: a Vulkan window (0.69.0: the only kind)
    const std::string title = std::string("Physics Lab ") + ui::appVersion() + " — Orbit Lab";
    int w = static_cast<int>(1400 * scale), h = static_cast<int>(860 * scale);          // the first time: 1400 × 860 points
    if (ws.w > 0) { w = ws.w; h = ws.h; }                                              // later: where it was (window-system units)
    if (const char* wh = SDL_getenv("PL_WINDOW")) { int a = 0, b = 0; if (std::sscanf(wh, "%dx%d", &a, &b) == 2) { w = static_cast<int>(a * scale); h = static_cast<int>(b * scale); } }   // for automatic checks: PL_WINDOW=1000x640
    return SDL_CreateWindow(title.c_str(), w, h,
                            SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
}

// line breaks at about 70 characters (not every message box wraps long lines by itself)
std::string wrap70(const std::string& s) {
    std::string out, line;
    std::size_t i = 0;
    while (i <= s.size()) {
        std::size_t e = s.find_first_of(" \n", i);
        if (e == std::string::npos) e = s.size();
        const std::string word = s.substr(i, e - i);
        if (!line.empty() && line.size() + 1 + word.size() > 70) { out += line + "\n"; line = word; } else line += (line.empty() ? "" : " ") + word;
        if (e < s.size() && s[e] == '\n') { out += line + "\n"; line.clear(); }
        i = e + 1;
    }
    return out + line;
}

// A start-up problem: say it in plain words, and what to try. `what` is the short technical name of the problem, kept on the last line.
void fail(const char* what, const char* explain, const char* tryThis) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    if (SDL_getenv("PL_EXIT_AFTER_FRAMES") || SDL_getenv("PL_EXIT_AFTER_SECONDS")) return;    // an automatic check: no window waiting for a click
    const std::string text = std::string(explain) + "\n\nWhat to try:\n" + tryThis + "\n\n(Technical detail: " + what + ": " + SDL_GetError() + ")";
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Physics Lab cannot start", wrap70(text).c_str(), nullptr);
}

// While the window system has the window in its own move / resize loop (Windows: a drag by the title bar or an edge) the normal main
// loop does not run. SDL then sends SDL_EVENT_WINDOW_EXPOSED with data1 = 1 about every 10 ms, from the main thread, straight to the event
// watchers, and asks the app to redraw from there. This is the documented way (see SDL_EVENT_WINDOW_EXPOSED in SDL_events.h); it keeps
// everything, Dear ImGui included, on one thread. `draw` runs one whole frame (physics, picture and panels, without reading events).
struct LiveWatch {
    std::function<void()> draw;
    bool busy = false;                                  // a frame is being built: do not start another inside it
};
bool SDLCALL onLiveExpose(void* userdata, SDL_Event* ev) {
    if (ev->type != SDL_EVENT_WINDOW_EXPOSED || ev->window.data1 != 1 || !SDL_IsMainThread()) return true;
    LiveWatch* w = static_cast<LiveWatch*>(userdata);
    if (!w->busy && w->draw) w->draw();
    return true;
}

// 0.59.0 (Vulkan step 1): the picture area without the lab's picture: one line in its middle (wrapped on a narrow window); 0.60.0: the Black Hole Lab on Vulkan
void pictureNote(ImDrawList* dl, ImVec2 pos, ImVec2 size, app::Rgb c, const char* note) {
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    const float wrap = std::max(40.0f, size.x - 2.0f * fs);
    const ImVec2 ts = font->CalcTextSizeA(fs, wrap, wrap, note);
    const ImVec2 at(std::floor(pos.x + (size.x - ts.x) * 0.5f), std::floor(pos.y + (size.y - ts.y) * 0.5f));
    dl->AddText(font, fs, at, ImGui::ColorConvertFloat4ToU32(ImVec4(c.r, c.g, c.b, 1.0f)), note, nullptr, wrap);
}

const char* const kDriverAdvice =
    "1. Update the graphics driver: get the newest one from the maker of your graphics card (NVIDIA, AMD or Intel), or run Windows Update.\n"
    "2. Restart the computer and try again.\n"
    "3. If you are using Remote Desktop or a virtual machine, run Physics Lab on the computer itself: those often have no 3D graphics.";

}  // namespace

namespace {
// 0.69.0: Vulkan could not start (a step failed now, or its guard switched it off after it stopped the app): one window names what Physics Lab needs and
// what this PC has (why: the step's own words), with Try again (the guard's: its kept record forgotten, then the app starts anew) and Close. The app then
// ends with exit code 1, its settings kept. PL_NOVULKAN_ANSWER=close / again (checks): no window; the text is printed (PLNOVULKAN) and the answer
// taken as given (again: the record forgotten and saved, no new start).
int noVulkan(ui::AppState& app, const std::string& why, char** argv) {
    const std::string text =
        "Physics Lab draws everything with Vulkan, and Vulkan could not start on this PC.\n\n"
        "Needed: a graphics driver with Vulkan 1.3 or newer, or Vulkan 1.2 with the extensions VK_KHR_dynamic_rendering and VK_KHR_synchronization2.\n\n"
        "This PC: " + (why.empty() ? std::string("no reason was given") : why) + "\n\nWhat to try:\n" + kDriverAdvice +
        "\n\nTry again: Vulkan's start is tried once more (the app starts anew). The log of Vulkan's start, " + std::string(app::GpuGuard::kLog) +
        ", is in the folder of the settings file.";
    std::printf("PLNOVULKAN %s\n", why.c_str());
    std::fflush(stdout);
    int button = 0;                                     // 0 Close, 1 Try again
    const char* answer = SDL_getenv("PL_NOVULKAN_ANSWER");
    if (answer || SDL_getenv("PL_EXIT_AFTER_FRAMES") || SDL_getenv("PL_EXIT_AFTER_SECONDS")) {   // (an automatic check: no window waiting for a click)
        button = answer && std::string(answer) == "again" ? 1 : 0;
        std::string one = text;                         // (one line: the checks read it)
        for (char& ch : one) if (ch == '\n') ch = ' ';
        std::printf("PLNOVULKANTEXT %s\n", one.c_str());
    } else {
        const SDL_MessageBoxButtonData buttons[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Close"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Try again"}};
        SDL_MessageBoxData box{};
        box.flags = SDL_MESSAGEBOX_ERROR;
        box.title = "Physics Lab needs Vulkan";
        const std::string wrapped = wrap70(text);
        box.message = wrapped.c_str();
        box.numbuttons = 2;
        box.buttons = buttons;
        if (!SDL_ShowMessageBox(&box, &button)) button = 0;
    }
    std::printf("PLNOVULKANANSWER %s\n", button == 1 ? "again" : "close");
    if (button == 1) {
        app::gpuVulkanGuard().tryAgain();
        ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);
        if (!answer && argv && argv[0]) {   // the app starts anew (its own path and arguments); this one ends
            if (SDL_Process* p = SDL_CreateProcess(argv, false)) SDL_DestroyProcess(p);
        }
    }
    SDL_Quit();
    return 1;
}
}  // namespace

static const std::chrono::steady_clock::time_point g_appStart = std::chrono::steady_clock::now();   // 0.56.1: the start of the app (static initialisation, before main), for the start-up time
static double g_viewMs = 0;   // (PL_TIMESTAT)
// 0.66.0 (PL_SECTSTAT, measuring in development): the frame thread's time in the frame's parts, averaged over 60 frames, printed as PLSECTSTAT
namespace {
const char* const kSectNames[] = {"physics", "shell", "picture", "panels", "draw", "rest"};
double g_sectMs[6] = {}, g_sectT = 0;
int g_sectFrames = 0;
double sectNow() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void sectMark(int i) {   // the part i ends now (the next part starts)
    static const bool on = SDL_getenv("PL_SECTSTAT") != nullptr;
    if (!on) return;
    const double t = sectNow();
    if (i >= 0 && g_sectT > 0) g_sectMs[i] += t - g_sectT;
    g_sectT = t;
    if (i == 5 && ++g_sectFrames == 60) {
        std::printf("PLSECTSTAT");
        for (int k = 0; k < 6; k++) std::printf(" %s=%.3f", kSectNames[k], g_sectMs[k] / 60);
        std::printf("\n"); std::fflush(stdout);
        for (double& m : g_sectMs) m = 0;
        g_sectFrames = 0;
    }
}
}  // namespace
// 0.67.0: the Orbit Lab at rest keeps its picture: while OrbitView::pictureKey (and the picture's place, scale, grey choice and the font's texture) stay the
// same, the picture is not drawn again (Renderer2D::keepLast: Vulkan shows the window's kept picture; Save image draws the kept lists again, without the work of
// making them) and its labels are the kept vertices of the last drawing. PL_ORBIT_NOKEEP=1 (checks): always drawn, to compare.
namespace {
struct OrbitKeep {
    std::uint64_t key = 0;
    bool have = false, textOk = false;
    std::vector<ImDrawVert> vtx;
    std::vector<ImDrawIdx> idx;                        // (from the slice's first vertex)
    long kept = 0, drawn = 0;
};
OrbitKeep g_orbitKeep;
// 0.75.1: the key's parts, each named: when the picture is drawn anew for kKeyRunFrames frames in a row with time stopped and no mouse button down (the Orbit Lab at
// rest should keep its picture), the first frame of the run says which parts changed, once to gpu-paths-log.txt, and app.orbitKeyWhy keeps the latest note (the
// benchmark's rest line reads it).
// 0.108.0: the Collider Lab at rest keeps its picture too (Renderer2D::keepLast). Its picture is made only of the renderer's lists (no text), so its
// key is what it is drawn from: the settings, the event, the selection, the flight's clock, the place and size, the theme's colours. A frame of any
// other lab or page in between breaks the chain (the kept lists would be that frame's). PL_CO_NOKEEP=1 (checks): always drawn.
struct ColliderKeep { std::uint64_t key = 0; int frame = -10; long kept = 0, drawn = 0; };
ColliderKeep g_coKeep;
std::uint64_t colliderFrameKey(const ui::AppState& app, double scale, bool gray) {
    std::uint64_t k = 1469598103934665603ull;
    const auto mixIn = [&k](double v) { std::uint64_t b = 0; std::memcpy(&b, &v, sizeof b); k = (k ^ b) * 1099511628211ull; };
    const collider::Settings& s = app.collider;
    const collider::State& st = app.colliderState;
    const app::ThemeColors& c = ui::look().c;
    for (double v : {s.sqrtS, s.B, double(int(s.process)), double(s.tracker), double(s.ecal), double(s.hcal), double(s.muon), double(s.showNeutrinos), double(s.showMet),
                     double(int(s.view)),double(s.realistic),s.xy.zoom,s.xy.x,s.xy.y,s.rz.zoom,s.rz.x,s.rz.y,s.space.x,s.space.y,s.yaw, s.pitch, s.zoom, double(s.seed), double(st.madeSeed), st.madeB, st.madeSqrtS, double(int(st.madeProcess)), double(st.event.ok),
                     double(st.selTrack), double(st.selDeposit), double(st.flying), st.flightWall, st.scrubT, app.canvasW, app.canvasH, app.coFreeX, app.coFreeY, app.coFreeW,
                     app.coFreeH, scale, double(gray), double(c.light), double(st.reco.tracks.size())})
        mixIn(v);
    k ^= s.seed;
    for (const app::Rgb* q : {&c.bg, &c.fg, &c.muted, &c.line, &c.accent}) { mixIn(q->r); mixIn(q->g); mixIn(q->b); }
    return k;
}
std::string g_orbitKeyChange;                           // 0.85.2: this frame's changed key parts, by name (empty: none)
std::uint64_t orbitFrameKey(ui::AppState& app, const render::Renderer2D& R, double headerH, double scale, bool gray) {
    constexpr int kV = orbit::OrbitView::kKeyParts, kExtra = 6, kMore = 3, kN = kV + kExtra + kMore;
    std::uint64_t part[kN] = {};
    const char* name[kN];
    for (int i = 0; i < kV; i++) name[i] = orbit::OrbitView::kPictureKeyParts[i];
    std::uint64_t k = app.view.pictureKey(app.sys, app.set, 0, headerH, scale, app.canvasW, app.canvasH, part);
    std::uint64_t maps = 1469598103934665603ull;
    for (int m = 0; m < int(render::Map::Count); m++) maps = (maps ^ (R.hasMap(render::Map(m)) ? 2u * unsigned(m) + 1u : 2u * unsigned(m))) * 1099511628211ull;   // (a map loaded later)
    k = (k ^ maps) * 1099511628211ull;
    const ImFontAtlas* fa = ImGui::GetIO().Fonts;
    const double extra[8] = {gray ? 1.0 : 0.0, double(reinterpret_cast<std::uintptr_t>(ImGui::GetFont())), ImGui::GetFontSize(), double(reinterpret_cast<std::uintptr_t>(fa->TexData)),
                             fa->TexData ? double(fa->TexData->Width) : 0.0, fa->TexData ? double(fa->TexData->Height) : 0.0, fa->TexUvScale.x, fa->TexUvScale.y};
    std::uint64_t ext[8];
    for (int i = 0; i < 8; i++) { std::uint64_t b = 0; std::memcpy(&b, &extra[i], sizeof b); ext[i] = b; k = (k ^ b) * 1099511628211ull; }
    // 0.68.0: while the card's lines are being made and checked (their steps run as the picture is drawn) a new key each frame; then their path is in the key
    static std::uint64_t unsettled = 0;
    std::uint64_t settling = 0;
    if (!orbit::linesCardSettled(R.vulkan())) {
        k = (k ^ ++unsettled) * 1099511628211ull;
        settling = unsettled;
        static bool said = false;                       // 0.68.1: the reason the picture is drawn anew each frame is in gpu-paths-log.txt, once
        if (!said) { said = true; app::gpuVkLinesGuard().log("the Orbit Lab's picture is drawn anew each frame until the card's lines are decided: " + orbit::linesCardPathText(R.vulkan())); }
    }
    const std::uint64_t lstate = std::uint64_t(orbit::linesCardState() + 2);
    k = (k ^ lstate) * 1099511628211ull;
    // (the checks, PL_ORBIT_KEYNOISE=1: the system's time part changes every frame, so the note below must name it)
    static const bool keyNoise = SDL_getenv("PL_ORBIT_KEYNOISE") != nullptr;
    static std::uint64_t noise = 0;
    if (keyNoise) { ++noise; part[3] ^= noise * 0x9E3779B97F4A7C15ull; k = (k ^ noise) * 1099511628211ull; }
    // the named parts of this frame (the extra's eight values joined into three: the grey choice, the font, the atlas)
    part[kV + 0] = maps; part[kV + 1] = ext[0]; part[kV + 2] = ext[1] ^ (ext[2] * 31);
    part[kV + 3] = ext[3] ^ (ext[4] * 31) ^ (ext[5] * 131) ^ (ext[6] * 1031) ^ (ext[7] * 10031);
    part[kV + 4] = settling; part[kV + 5] = lstate;
    name[kV + 0] = "a map loaded"; name[kV + 1] = "the grey choice"; name[kV + 2] = "the font (its pointer or size)"; name[kV + 3] = "the font atlas (its texture, size or scale)";
    name[kV + 4] = "the card's lines still being decided (a new number each frame)"; name[kV + 5] = "the card's lines state (card or processor)";
    // the run of changing keys
    static std::uint64_t prev[kN] = {}, prevKey = 0;
    static int run = 0;
    static long changedCount[kN] = {};
    static bool have = false;
    const ImGuiIO& io = ImGui::GetIO();
    static long sceneFrames = -1;                       // 0.85.2: a benchmark scene that moved the view this frame is not "at rest" (the owner's log named the camera in
    const bool sceneMoved = app.benchSceneFrames != sceneFrames;   // 30 of 30 frames: that run was a scene's, not the rest's)
    sceneFrames = app.benchSceneFrames;
    const bool still = !sceneMoved && app.paused && !io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2] && io.MouseWheel == 0 && io.MouseDelta.x == 0 && io.MouseDelta.y == 0;
    if (have && prevKey != k && still) {
        run++;
        for (int i = 0; i < kN; i++) if (prev[i] != part[i]) changedCount[i]++;
        static const int kKeyRunFrames = SDL_getenv("PL_ORBIT_KEYRUN") ? std::atoi(SDL_getenv("PL_ORBIT_KEYRUN")) : 30;   // (30; the checks may ask for a shorter run)
        if (run == kKeyRunFrames) {
            std::string t = "the Orbit Lab's picture was drawn anew for " + std::to_string(kKeyRunFrames) + " frames in a row at rest; the key's parts that changed (frames of " + std::to_string(kKeyRunFrames) + "): ";
            bool any = false;
            for (int i = 0; i < kN; i++) if (changedCount[i] > 0) { t += (any ? "; " : "") + std::string(name[i]) + " " + std::to_string(changedCount[i]); any = true; }
            if (!any) t += "none of the named parts (the labels' kept vertices were not kept: more than 60,000 vertices, or a second clip or texture)";
            static bool logged = false;
            if (!logged) { logged = true; app::gpuVkLinesGuard().log(t); }
            app.orbitKeyWhy = t;
        }
    } else { run = 0; for (long& c : changedCount) c = 0; }
    g_orbitKeyChange.clear();                           // 0.85.2: the parts that changed since the last frame, still or not (the rest line counts them)
    if (have) for (int i = 0; i < kN; i++) if (prev[i] != part[i]) { if (!g_orbitKeyChange.empty()) g_orbitKeyChange += "; "; g_orbitKeyChange += name[i]; }
    for (int i = 0; i < kN; i++) prev[i] = part[i];
    prevKey = k; have = true;
    return k;
}
}  // namespace
// 0.55.5 (automatic checks and measuring): PL_BH_MOVE="kind:first:count" moves the Black Hole Lab's view every frame from frame first for count frames
// (turn: round the axis; tilt: up; dist: closer by 1 % a frame; spin: +0.005 a frame); PL_BH_FRAMETIME prints, per frame, the frame thread's time in the lab
static double g_bhDrawMs = 0;
static void bhMoveStep(blackhole::Settings& s, const char* spec, int frame) {   // (a list: "turn:20:20,tilt:60:20")
    for (const char* q = spec; q && *q; q = std::strchr(q, ',') ? std::strchr(q, ',') + 1 : nullptr) {
        char kind[16] = {0};
        int first = 0, count = 0;
        if (std::sscanf(q, "%15[a-z]:%d:%d", kind, &first, &count) != 3 || frame < first || frame >= first + count) continue;
        const std::string k = kind;
        if (k == "turn") blackhole::turn(s, 0.01, 0);
        else if (k == "tilt") blackhole::turn(s, 0, -0.01);
        else if (k == "dist") blackhole::setDistance(s, s.dist * 0.99);
        else if (k == "spin") blackhole::setSpin(s, s.spin + 0.005);
    }
}
int main(int argc, char** argv) {
    // 0.67.0: the crash-safe helper (app/gpu_helper.h): the same exe, no window, makes one card program's pipelines and exits
    if (argc > 5 && std::strcmp(argv[1], "--gpu-helper") == 0) return app::gpuHelperMain(argc, argv);
    app::gpuGuardFrameThread();                         // 0.63.0: the guards never make this thread wait (app/gpu_guard.h)
    if (!SDL_Init(SDL_INIT_VIDEO)) { fail("Could not start the window system", "Physics Lab could not start its window system, so it has nothing to draw on.", "Restart the computer and try again. If it still fails, please report it with your Windows version."); return 1; }

    // 0.15 stage 2 (C3): ask Windows not to power-throttle the app (the owner saw the frame rate fall a lot when the window merely lost focus on his second monitor)
    const std::string powerNote = ui::requestNoPowerThrottling();
    std::printf("%s\n", powerNote.c_str());
    // the first reading is the primary monitor's scale (the window does not exist yet); it is read again from the window's own monitor right after the window is made,
    // and whenever SDL says the scale changed (0.15 stage 2, C4)
    // PL_SCALE=1.25 stands in for a Windows scale of 125 % (automatic checks of the text sizes at 1.0, 1.25, 1.5 and 2.0; the cloud session has no Windows)
    const float scaleOverride = SDL_getenv("PL_SCALE") ? static_cast<float>(std::atof(SDL_getenv("PL_SCALE"))) : 0.0f;
    app::DisplayScale displayScale(scaleOverride > 0 ? scaleOverride : SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));   // 1.5 on a Windows screen at 150 %
    float scale = displayScale.scale();
    // the saved settings come first: they say where the window was
    ui::AppState app;
    ui::resetToToday(app);
    app.atom.p = atom::AtomParams::appDefaults(); app.atom.restart();   // the app starts with the glowing, denser cloud
    ui::loadSettings(app);                              // the theme, text size, font, motion, units and the labs' settings, and the window
    std::vector<app::ScreenRect> screens;
    {
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        for (int i = 0; ids && i < n; i++) { SDL_Rect r; if (SDL_GetDisplayBounds(ids[i], &r)) screens.push_back({r.x, r.y, r.w, r.h}); }
        SDL_free(ids);
    }
    app::WindowState start;                             // size 0: the default
    if (app.prefs.window) start = app::fitWindow(*app.prefs.window, screens);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();                             // (0.59.0: before the window: Vulkan's start makes Dear ImGui's Vulkan pipeline)
    // 0.59.0: Vulkan's start, each step guarded (app/gpu_guard.h gpuVulkanGuard, log lines "[vulkan] ..."): a step that fails or crashes is kept.
    // Vulkan is the only drawing system: when Vulkan cannot start, or its guard switched it off after a crash, one window says
    // what is needed and what this PC has, with Try again (the guard's), and the app ends (noVulkan below). PL_VK_FAIL=<step> (checks): that step fails.
    SDL_Window* window = nullptr;
    render::VkBackend vk;
    render::Renderer2D renderer;                        // (0.60.0: before Vulkan's start, whose last steps make the labs' pictures on Vulkan)
    bool useVulkan = false;
    std::string vulkanWhy;
    app::gpuGuardSetApp(ui::appVersion());               // 0.63.1: each marker names the app version that wrote it
    {
        app::GpuGuard& V = app::gpuVulkanGuard();
        V.start(ui::settingsFolder(), std::string("vulkan ") + ui::appVersion(), "any", app.prefs.gpuVulkan,
                {std::string("Physics Lab ") + ui::appVersion() + ": the log of Vulkan's start and of the graphics card's paths; overwritten at each start",
                 "Graphics: Vulkan (the only drawing system): its own guard, its lines start [vulkan]"});
        if (!V.allowed()) vulkanWhy = V.offText();
        else if (!(window = createWindow(scale, start))) { V.failed("window", std::string("SDL_CreateWindow: ") + SDL_GetError()); vulkanWhy = V.offText(); }
        else {
            render::VkBackend::Options o;
            o.validation = SDL_getenv("PL_VK_VALIDATION") != nullptr;
            if (const char* f = SDL_getenv("PL_VK_FAIL")) o.failAt = f;   // for automatic checks: that step fails, as on a PC whose driver says no
            std::string why;
            // 0.60.0 (step 2): then the labs' pictures (renderer2d on Vulkan: its pipelines, the maps, a start-up check of a tiny known picture), guarded too;
            // PL_NO_MSAA (checks): one sample; PL_VK_CHECK=break (checks): the start-up check's picture drawn wrong on purpose
            const char* chk = SDL_getenv("PL_VK_CHECK");
            if (vk.init(window, V, o, why) && vk.initPicture(renderer, !SDL_getenv("PL_NO_MSAA"), chk && std::string(chk) == "break", why)) useVulkan = true;
            else { renderer.useVulkan(nullptr); vk.shutdown(); SDL_DestroyWindow(window); window = nullptr; vulkanWhy = why.empty() ? V.offText() : why; }
        }
        if (!useVulkan) { V.log("Vulkan could not start: " + vulkanWhy); app::gpuGuard().appendToLog(); }
        if (V.saved() != app.prefs.gpuVulkan) ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);   // kept at once (a crash later must not lose it)
        else V.settingsWritten();
    }
    if (!useVulkan) return noVulkan(app, vulkanWhy, argv);
    {
        app.vulkanDevice = vk.deviceName(); app.vulkanDriver = vk.driverText();
        std::printf("Vulkan: %s | driver %s | Vulkan %s | %s\n", vk.deviceName().c_str(), vk.driverText().c_str(), vk.apiText().c_str(), vk.presentText().c_str());
        std::printf("Vulkan picture: %s\n", vk.pictureText().c_str());   // 0.60.0
        // 0.61.0 (step 3): the card programs on Vulkan, each under a guard of its own (their markers, the settings lines "gpuvk<name>=", the log's lines
        // "[vulkan] [<name>] "): the groups, the outline, the rocks and the Glow dots are made now; the Slice, the jump and the Density cloud by their labs'
        // paths when first shown. A program that fails takes the processor's path; the rest of Vulkan stays on.
        bool cardsChanged = false;
        // (checks: PL_GPU_DRIVER another driver's text, PL_GPU_SHADER / SKYSHADER / SLICESHADER / JUMPSHADER / MOLSHADER another program's text,
        // as the guards had them)
        const std::map<std::string, const char*> fakeShader = {{"lightpaths", "PL_GPU_SHADER"}, {"sky", "PL_GPU_SKYSHADER"}, {"slice", "PL_GPU_SLICESHADER"},
                                                              {"jump", "PL_GPU_JUMPSHADER"}, {"molcloud", "PL_GPU_MOLSHADER"}};
        const char* fakeDriver = SDL_getenv("PL_GPU_DRIVER");
        for (const auto& [name, g] : app::vulkanCardGuards()) {
            const auto fs = fakeShader.find(name);
            const char* fake = fs != fakeShader.end() ? SDL_getenv(fs->second) : nullptr;
            g->start(ui::settingsFolder(), fake ? std::string("vulkan ") + fake : render::vkCardVersion(name), fakeDriver ? std::string(fakeDriver) : vk.deviceName() + " / " + vk.driverText(),
                     app.prefs.gpuVk[name], {});
            cardsChanged = cardsChanged || g->saved() != app.prefs.gpuVk[name];
        }
        if (cardsChanged) ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);   // kept at once (a crash later must not lose it)
        else for (const auto& [name, g] : app::vulkanCardGuards()) g->settingsWritten();
        // 0.67.0: the programs whose first steps have not passed with this driver and that the helper knows are made first by helper processes (one at a
        // time, while the app shows its first pictures); their guards hold those steps until their helper has finished. While the light paths are off on
        // this driver, the helpers' detective work on kKerrTableCS (once per driver). PL_NO_GPU_HELPER=1 (tests): no helper, as before.
        if (!SDL_getenv("PL_NO_GPU_HELPER") || std::string(SDL_getenv("PL_NO_GPU_HELPER")) == "0") {
            std::vector<std::pair<std::string, app::GpuGuard*>> helped;
            for (const auto& [name, g] : app::vulkanCardGuards()) if (app::gpuHelperKnows(name) && g->allowed() && g->guarded()) helped.push_back({name, g});
            app::gpuHelperQueue(helped, ui::settingsFolder(), vk.deviceName(), vk.driverText());
            app::GpuGuard& lp = app::gpuGuard();
            if (lp.started() && !lp.allowed()) app::gpuHelperVariants(&lp, ui::settingsFolder(), vk.deviceName(), vk.driverText());
            // 0.110.2: opening into the Black Hole Lab (the saved lab, or PL_BLACKHOLE), its lens and sky follow the start-up four at once (the frame's
            // gpuHelperPreferList keeps them first; the last pump of the wait below starts the lens, not the Slice)
            const bool bhFirst = SDL_getenv("PL_BLACKHOLE") || (app.lab == blackhole::kLabIndex && !SDL_getenv("PL_ATOM") && !SDL_getenv("PL_MOLECULE") && !SDL_getenv("PL_COLLIDER"));
            if (bhFirst) app::gpuHelperPreferList({"groups", "outline", "rocks", "cloud", "lens", "sky"});
            // 0.68.0: the four programs made at this start (the groups, the outline, the rocks, the Glow dots: their steps run in vk.initCards below, not
            // through hold()) wait here for their helpers, which are first in the queue (only while not passed with this driver: a known driver waits for none)
            const double helpT0 = SDL_GetTicks() / 1000.0;
            while ((app::gpuHelperPending("groups") || app::gpuHelperPending("outline") || app::gpuHelperPending("rocks") || app::gpuHelperPending("cloud")) &&
                   SDL_GetTicks() / 1000.0 - helpT0 < 60) {
                app::gpuHelperPump();
                SDL_Delay(5);
            }
        }
        std::vector<std::string> cardsWhy;
        vk.initCards(renderer, cardsWhy);
        for (const std::string& w : cardsWhy) { app::gpuVulkanGuard().log("card program on the processor: " + w); std::printf("Vulkan card program on the processor: %s\n", w.c_str()); }
        // 0.110.2: each helper that finishes from now on has its pipelines merged into the Black Hole Lab's cache before its program counts as finished
        // (app/gpu_helper.h gpuHelperOnFinished): the app does not make them again (native/docs/hardware/pc_0.110.0.md, 16.8 s on a cold AMD driver cache)
        app::gpuHelperOnFinished([&renderer] { return renderer.mergeHelperCache(app::gpuHelperFinishedCount()); });
        if (SDL_getenv("PL_NO_COMPUTE")) renderer.disableCompute();   // (checks: the processor's paths, to compare)
        ui::porkchopSetRenderer(&renderer);                                  // 0.92.0: the porkchop grid's card program is made on it (ui/porkchop_runner.h)
        ui::colliderSetRenderer(&renderer);                                  // 0.105.0: Collider Discovery Mode GPU compute (ui/collider_runner.h)
        app.computeOk = renderer.compute() != nullptr; app.rocksOk = renderer.rockCompute() != nullptr; app.rocksWhy = renderer.rocksWhy();
        atom::setOutlineCompute(renderer.outlineCompute());
        std::printf("Vulkan card programs: %zu bytes of SPIR-V; double precision in shaders: %s\n", vk.cardSpirvBytes(), vk.float64() ? "yes" : "no");
        std::printf("Atom Lab superposition and jumps: %s\n", app::computePathText(app.computeOk, true).c_str());
        std::printf("Orbit Lab rocks: %s\n", app::rocksPathText(app.rocksOk, true, app.rocksWhy).c_str());
    }
    if (const char* c = SDL_getenv("PL_ATOM_CARD")) if (std::string(c) == "0") { app.atom.gpuSlice = false; app.atom.gpuJump = false; }   // 0.57.0 (tests: the processor for both, to compare)
    if (const char* c = SDL_getenv("PL_MOL_CARD")) if (std::string(c) == "0") app.moleculeView.gpuCloud = false;   // 0.57.1 (tests: the processor's Density cloud, to compare)
    if (SDL_Surface* icon = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_RGBA32, const_cast<unsigned char*>(kIconRgba), 64 * 4)) {   // the window's icon (title bar, taskbar)
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
    if (start.w > 0 && start.hasPos) SDL_SetWindowPosition(window, start.x, start.y);
    else SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);   // the first time, or the saved place is off every screen now
    SDL_ShowWindow(window);
    Uint64 maximizeUntil = 0;                           // the window system maximises a moment later: do not record the old state meanwhile
    if (start.w > 0 && start.maximized) { SDL_MaximizeWindow(window); maximizeUntil = SDL_GetTicks() + 1500; }

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;                           // nothing saved next to the .exe
    if (SDL_getenv("PL_FIXED_DT")) io.ConfigInputTextCursorBlink = false;       // for automatic checks: a text field's cursor does not blink (its phase follows the real clock), so two runs draw the same picture
    io.ConfigDebugHighlightIdConflicts = false;         // never show ImGui's red "conflicting ID" box to a user (the conflicts themselves are fixed)
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    const ImGuiStyle unscaledStyle = style;             // kept so a changed display scale can be applied from scratch (ScaleAllSizes only multiplies)
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    style.WindowRounding = 0;
    std::printf("Font: %s\n", ui::loadFonts(16.0f));
    ImGui_ImplSDL3_InitForVulkan(window);               // (Dear ImGui's Vulkan backend was started with the device: render/vk_backend.cpp)

    if (SDL_getenv("PL_IMPERIAL")) fmt::setImperial(true);   // for automatic checks
    if (const char* t = SDL_getenv("PL_THEME")) app.prefs.theme = t;   // for automatic checks
    if (const char* t = SDL_getenv("PL_TEXTSIZE")) app.prefs.textSize = t;
    if (const char* t = SDL_getenv("PL_FONT")) app.prefs.font = t;
    if (const char* t = SDL_getenv("PL_FACTS")) app.prefs.facts = t;                  // for automatic checks: the fact line "on" / "off"
    if (SDL_getenv("PL_FACT_LONGEST")) {                 // for automatic checks (0.15 stage 5d): show the longest fact first
        int best = 0;
        for (int i = 0; i < ui::factCount(); i++) if (ui::factTextAt(i).size() > ui::factTextAt(best).size()) best = i;
        ui::factShow(app, best);
    }
    if (const char* t = SDL_getenv("PL_MOTION")) app.prefs.motion = t;
    if (const char* sp = SDL_getenv("PL_PANELS")) app.prefs.shellPanels = sp;   // 0.22 stage 6, for automatic checks: the floating cards' open / folded state ("atom.card=o"), so a check does not depend on the size-based default
    auto systemLight = [] { return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_LIGHT || SDL_getenv("PL_LIGHT"); };   // Windows' light/dark setting
    ui::updateLook(app.prefs, systemLight(), ui::systemReducedMotion());
    if (ui::look().reduced) app.paused = true;          // reduced motion: the lab starts still, with a ▶ Play button
    app.visited[app.lab] = true;

    // 0.15 stage 2, C4: read the scale of the monitor the window is on; when it differs from the one in use, redo the sizes (spacing, text) and the smallest window
    const auto applyScale = [&](float s) {
        scale = s;
        ImGuiStyle& st = ImGui::GetStyle();
        st = unscaledStyle;
        st.ScaleAllSizes(scale);
        st.FontScaleDpi = scale;
        st.WindowRounding = 0;                          // (the theme's colours and roundings are put back by ui::updateLook, whose key includes the scale)
        ui::invalidateLook();
        int mw = 0, mh = 0;
        displayScale.minimumWindow(mw, mh);
        if (!SDL_getenv("PL_WINDOW")) SDL_SetWindowMinimumSize(window, mw, mh);   // (automatic picture checks choose their own window size)
    };
    const auto rereadScale = [&] {
        const float s = scaleOverride > 0 ? scaleOverride : SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window));
        if (s > 0 && displayScale.update(s)) applyScale(displayScale.scale());
    };
    applyScale(scale);                                  // the smallest window, and the window's own monitor's scale (it may not be the primary one)
    rereadScale();
    app.powerNote = powerNote;
    double acc = 0;                                     // real time not yet simulated, s
    Uint64 last = SDL_GetPerformanceCounter();
    bool vsyncOn = true;
    double fps = -1, fpsTime = 0;                      // fps < 0: not measured yet
    int fpsFrames = 0;
    int coDrag=-1;
    bool mouseDown = false, dragging = false, rightDrag = false;
    float downX = 0, downY = 0, lastX = 0, lastY = 0;
    // For automatic checks (no effect in normal use): PL_EXIT_AFTER_FRAMES=n quits after n frames,
    // PL_SCREENSHOT=file.bmp saves the last frame, PL_SELECT=Earth selects and follows a body, PL_ZOOM=2.3 sets the zoom.
    const int maxFrames = SDL_getenv("PL_EXIT_AFTER_FRAMES") ? std::atoi(SDL_getenv("PL_EXIT_AFTER_FRAMES")) : 0;
    const char* screenshot = SDL_getenv("PL_SCREENSHOT");
    if (const char* name = SDL_getenv("PL_SELECT")) {
        for (const auto& b : app.sys.bodies)
            if (b.name == name) app.view.select({orbit::Selection::Body, b.id}, true);
        if (std::string(name).rfind("moon:", 0) == 0) {   // for automatic checks: "moon:Earth" selects Earth's Moon (its card); 0.77.0: "moon:Jupiter:1" a planet's moon by its index
            const std::string rest = std::string(name).substr(5);
            const std::size_t colon = rest.find(':');
            const std::string planet = rest.substr(0, colon);
            const int idx = colon == std::string::npos ? 0 : std::atoi(rest.c_str() + colon + 1);
            for (const auto& b : app.sys.bodies)
                if (b.name == planet) { app.set.moons = true; app.view.select({orbit::Selection::Moon, b.id, idx}, true); }
        }
        if (std::string(name) == "Sun") app.view.select({orbit::Selection::Star}, true);   // 0.85.0, for automatic checks: the Sun followed
        if (std::string(name).rfind("far:", 0) == 0) { app.set.far = true; app.view.select({orbit::Selection::Far, 0, orbit::farIndexOf(std::string(name).substr(4))}, true); }   // e.g. far:sgra
    }
    if (const char* z = SDL_getenv("PL_ZOOM")) { ui::setZoom(app, std::atof(z)); app.fitStart = -1; }
    if (SDL_getenv("PL_3D")) app.set.view3D = true;
    if (const char* tl = SDL_getenv("PL_TILT")) { double yw = 0, pt = 0; if (std::sscanf(tl, "%lf,%lf", &yw, &pt) == 2) { app.view.yaw = yw; app.view.pitch = pt; } }   // for automatic checks: PL_TILT=yaw,pitch (radians) of the 3D view
    if (const char* ph = SDL_getenv("PL_PHYSICS")) { bool r = false; if (orbit::planetPhysicsFromText(ph, r)) app.set.realPlanets = r; }   // for automatic checks: Planet physics Simple / Real
    if (const char* g = SDL_getenv("PL_GR")) app.set.relativity = std::atoi(g) != 0;   // for automatic checks: General relativity (1PN) on (1) / off (0)
    if (const char* tl = SDL_getenv("PL_TRUELIGHT")) app.set.trueLight = std::atoi(tl) != 0;   // 0.85.0, for automatic checks: Lighting True sunlight (1) / Even (0)
    if (const char* d = SDL_getenv("PL_DATE")) { int64_t ms; if (ui::parseDateTime(d, SDL_getenv("PL_TIME") ? SDL_getenv("PL_TIME") : "12:00", ms)) std::printf("%s\n", ui::jumpToDate(app, ms).c_str()); else std::printf("not a date\n"); }
    if (SDL_getenv("PL_PAUSED")) { app.paused = true; app.set.paused = true; }   // for automatic checks and pictures (0.51.2): time stands still at the date given
    if (SDL_getenv("PL_JOURNEY")) ui::journeyStart(app);
    if (const char* pn = SDL_getenv("PL_PANE")) app.pane = std::atoi(pn) == 1 ? 1 : 0;     // for automatic checks: open the Learn tab (1)
    if (const char* l = SDL_getenv("PL_LEARN")) app.learn = std::atoi(l);     // open a Learn guide (1, 2 or 3)
    if (const char* o = SDL_getenv("PL_OPEN")) { const std::string w = o; app.showSettings = w == "settings"; app.showAbout = w == "about"; app.showHistory = w == "history";   // for automatic checks: open a window
                                              if (w.rfind("settings:", 0) == 0) ui::settingsGoto(app, w.substr(9).c_str()); }   // (0.55.7: "settings:<row>": at that row)
    if (SDL_getenv("PL_CONS")) app.set.cons = orbit::ConsMode::LinesAndNames;
    // Atom Lab checks: PL_ATOM=1 opens the Atom Lab, PL_ATOM_SET="Z=26;view=Cloud;zoom=4.5" sets its settings,
    // PL_ATOM_DO="absorb" presses Emit / Absorb / Auto photons (or ⌕ Nucleus / ⌕ Nucleon: "nucleus", "nucleon"), PL_ATOM_FOCUS=n dives into nucleon n
    if (SDL_getenv("PL_ATOM")) app.lab = 1;
    if (const char* mv = SDL_getenv("PL_MOLECULE")) {   // 0.18: PL_MOLECULE=<id> opens the Molecule Lab on that molecule; PL_MOLECULE_STYLE=fill, PL_MOLECULE_PICK=atom,bond (automatic checks)
        app.lab = molecule::kLabIndex;
        if (molecule::findId(mv) >= 0) app.molecule.choose(molecule::findId(mv));
        if (const char* st = SDL_getenv("PL_MOLECULE_STYLE")) app.molecule.setStyle(std::string(st) == "fill" ? molecule::Style::SpaceFill : std::string(st) == "real" ? molecule::Style::Realistic : molecule::Style::BallStick);
        if (const char* rs = SDL_getenv("PL_MOLECULE_REAL")) {   // 0.21: the Realistic options as in the settings line, e.g. "rdots=60000 riso=0.002 rcol=pot rshow=surface"
            const molecule::Settings t = molecule::loadSettings(std::string("v1 ") + rs);
            app.molecule.set.realDots = t.realDots; app.molecule.set.realIso = t.realIso; app.molecule.set.realPot = t.realPot; app.molecule.set.realShow = t.realShow; app.molecule.set.realDeform = t.realDeform;   // (0.129.0: rcloud=deform)
        }
        if (const char* pk = SDL_getenv("PL_MOLECULE_PICK")) std::sscanf(pk, "%d,%d", &app.molecule.sel.atom, &app.molecule.sel.bond);
        app.visited[molecule::kLabIndex] = true;
    }
    // 0.55.5: the Black Hole Lab works out its pictures on worker threads (the frame never waits for the processor); the automatic checks keep the
    // synchronous path (PL_BH_SPINWAIT, or PL_DRAWSTAT without PL_BH_ASYNC): their pictures are of the settings of the frame they are taken in
    app.blackholeView.async = !SDL_getenv("PL_BH_SPINWAIT") && (!SDL_getenv("PL_DRAWSTAT") || SDL_getenv("PL_BH_ASYNC"));
    blackhole::streakFieldReady();                      // 0.79.0: the disc's streaks' field, made once on a worker from the start (gas.h)
    blackhole::starSeenWarm();                          // 0.115.0: the shifted stars' table (lab.h starSeenBucket), made once on a worker from the start
    if (const char* g = SDL_getenv("PL_BH_GAST")) app.bhGasT = std::atof(g);   // 0.72.0 (tests): the moving gas's far time at the start (GM/c^3)
    if (SDL_getenv("PL_BH_GLARENOW")) app.blackholeView.glareNow = true;   // 0.62.0 (checks): the eye's glare made at once in its frame, on both APIs
    if (const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window))) if (dm->refresh_rate > 0) app.blackholeView.refreshHz = dm->refresh_rate;   // 0.56.0
    if (SDL_getenv("PL_COLLIDER")) {                    // 0.104.0: PL_COLLIDER=1 opens the Collider Lab; PL_CO_SET="sqrts=91.188;b=2;process=mumu;view=endon;seed=7;zoom=3" (automatic checks)
        app.lab = collider::kLabIndex;
        app.visited[collider::kLabIndex] = true;
        if (const char* cs = SDL_getenv("PL_CO_SET")) {
            std::map<std::string, std::string> m;
            collider::saveSettings(app.collider, m);
            const std::string list = cs;
            for (std::size_t i = 0; i < list.size();) {
                std::size_t e = list.find(';', i);
                if (e == std::string::npos) e = list.size();
                const std::string item = list.substr(i, e - i);
                const std::size_t q = item.find('=');
                if (q != std::string::npos) m[item.substr(0, q)] = item.substr(q + 1);
                i = e + 1;
            }
            if (m["view"]=="endon" && list.find("zoom=")!=std::string::npos && list.find("xyzoom=")==std::string::npos) m["xyzoom"]=m["zoom"];
            app.collider = collider::loadSettings(m);
        }
    }
    if (SDL_getenv("PL_BLACKHOLE")) {                   // 0.55.0: PL_BLACKHOLE=1 opens the Black Hole Lab; PL_BH_SET="preset=m87;dist=3;bend=off;sky=black;fov=120;mass=1e6;yaw=..;pitch=..;disc=on;feed=0.1;outer=30;exposure=auto" (automatic checks)
        app.lab = blackhole::kLabIndex;
        app.visited[blackhole::kLabIndex] = true;
        if (const char* bs = SDL_getenv("PL_BH_SET")) {
            std::map<std::string, std::string> m;
            blackhole::saveSettings(app.blackhole, m);
            const std::string list = bs;
            bool mass = false, preset = false, disc = false;
            for (std::size_t i = 0; i < list.size();) {
                std::size_t e = list.find(';', i);
                if (e == std::string::npos) e = list.size();
                const std::string item = list.substr(i, e - i);
                const std::size_t q = item.find('=');
                if (q != std::string::npos) { m[item.substr(0, q)] = item.substr(q + 1); mass |= item.substr(0, q) == "mass"; preset |= item.substr(0, q) == "preset"; disc |= item.substr(0, q) == "disc"; }
                i = e + 1;
            }
            if (preset && !mass) m.erase("mass");
            if (preset && !disc) m.erase("disc");                       // (0.55.1: the preset sets the disc unless it is given)
            app.blackhole = blackhole::loadSettings(m);
        }
    }
    if (const char* l = SDL_getenv("PL_CO_LEARN")) app.coLearn = std::atoi(l);   // 0.106.0: open the Collider Lab guide (1)
    if (const char* l = SDL_getenv("PL_BH_LEARN")) app.bhLearn = std::atoi(l);   // 0.55.0: open the Black Hole Lab guide (1)
    if (const char* a = SDL_getenv("PL_ATOM_SET")) {
        std::string list = a;
        std::size_t i = 0;
        while (i < list.size()) {
            std::size_t e = list.find(';', i);
            if (e == std::string::npos) e = list.size();
            const std::string item = list.substr(i, e - i), key = item.substr(0, item.find('=')), val = item.substr(item.find('=') + 1);
            char* end = nullptr;
            const double v = std::strtod(val.c_str(), &end);
            if (end && *end == 0 && !val.empty()) app.atom.setParam(key, v); else app.atom.setParam(key, val);
            i = e + 1;
        }
    }
    if (const char* f = SDL_getenv("PL_ATOM_FOCUS")) app.atom.s.focus = std::atoi(f);
    if (const char* v = SDL_getenv("PL_ATOM_VALENCE")) {   // 0.47.2, for checks and pictures: "n,l,2J" puts the outer electron of Li..Fr in that level (e.g. "3,1,1": sodium 3p 2P1/2)
        int n = 0, l = 0, j2 = 0;
        if (std::sscanf(v, "%d,%d,%d", &n, &l, &j2) == 3) { app.atom.setValence(n, l); app.atom.s.valJ2 = j2; }
    }
    if (const char* v = SDL_getenv("PL_ATOM_LEVEL")) {     // 0.47.3, for checks and pictures: a level atom's level (an index into atom::jumpLevels); "r" after it: the round view
        app.atom.s.lvl = std::atoi(v); if (std::strchr(v, 'r')) app.atom.s.round = true;
    }
    if (const char* g = SDL_getenv("PL_ATOM_OFFVIEW")) app.atom.skipOffViewCloud = std::string(g) != "draw";   // 0.128.0: "draw": the off-picture cloud at Quarks zoom made as before (checks)
    if (const char* g = SDL_getenv("PL_GPU_CLOUD")) app.atom.gpuCloud = std::string(g) != "off";   // 0.46: for automatic checks: the CPU cloud path, to compare with the GPU one
    const char* atomDo = SDL_getenv("PL_ATOM_DO");
    const int atomDoFrame = SDL_getenv("PL_ATOM_DO_FRAME") ? std::atoi(SDL_getenv("PL_ATOM_DO_FRAME")) : 0;   // PL_ATOM_DO_FRAME=n: press it at frame n (after the cloud has filled), not at the start
    const auto doAtom = [&] { if (!atomDo) return; const std::string a = atomDo; if (a == "emit") app.atom.emit(); else if (a == "absorb") app.atom.absorb(); else if (a == "auto") app.atom.toggleAuto();
                                               else if (a == "nucleus") app.atom.zoomNucleus(); else if (a == "nucleon") app.atom.zoomNucleon();
                                               else if (a == "rabipi") app.atom.rabiPulse(3.14159265358979323846); else if (a == "rabifire") app.atom.rabiFire(true); };   // (0.114.0: the Rabi mode's pi pulse, the laser held on)
    if (atomDoFrame == 0) doAtom();
    if (const char* l = SDL_getenv("PL_MOL_LEARN")) app.molLearn = std::atoi(l);     // 0.25: open the Molecule Lab guide (1)
    if (const char* l = SDL_getenv("PL_ATOM_LEARN")) { app.atomLearn = std::atoi(l); if (const char* t = SDL_getenv("PL_ATOM_TAB")) { app.scaleTab = t; app.massTab = t; } }   // open an Atom Lab guide (1–4), on a tab
    if (const char* j = SDL_getenv("PL_ATOM_JUMP")) app.atomLearnJump = j;   // 0.19: ... scrolled to a section ("scale": the "monochrome" word)
    int frame = 0;
    ui::benchmarkUse(window, &vk);                      // 0.63.0 (Vulkan step 5): the benchmark's timer and pictures on Vulkan
    blackhole::testShot() = [&vk](render::Renderer2D& R, int W, int H, std::vector<unsigned char>& rgba) {   // 0.69.0: compareHook's pictures (tests)
        std::vector<std::uint8_t> rgb;
        const float clear[4] = {0, 0, 0, 1};
        if (!vk.renderToImage(nullptr, W, H, clear, rgb, &R) || rgb.size() != std::size_t(W) * std::size_t(H) * 3) return false;
        rgba.assign(std::size_t(W) * std::size_t(H) * 4, 255);
        for (int y = 0; y < H; y++)                     // (rows from the bottom; alpha 255)
            for (int x = 0; x < W; x++)
                for (int k = 0; k < 3; k++) rgba[(std::size_t(y) * std::size_t(W) + std::size_t(x)) * 4 + std::size_t(k)] = rgb[(std::size_t(H - 1 - y) * std::size_t(W) + std::size_t(x)) * 3 + std::size_t(k)];
        return true;
    };
    int vkFirst = 0;                                    // 0.59.0: Vulkan's first frame: 0 not begun, 1 begun (guarded), 2 shown, 3 a call failed (kept)
    const bool pictureOff = SDL_getenv("PL_NO_PICTURE") != nullptr;   // 0.59.0: no lab picture (PL_NO_PICTURE, for the checks)
    bool running = true;

    LiveWatch live;
    int normalFrames = 0;
    double maxPhysicsDt = 0;                            // the biggest time step any frame gave the simulation (PL_LIVE_REPORT prints it)
    const double fakeModalS = SDL_getenv("PL_FAKE_MODAL") ? std::atof(SDL_getenv("PL_FAKE_MODAL")) : 0;   // for automatic checks: pretend the window system holds the loop for n seconds
    const bool fakeResize = SDL_getenv("PL_FAKE_MODAL_RESIZE") != nullptr;
    // One frame. live: drawn from the event watch while the window system holds the loop (no events are read then).
    int atomDoCount = 0;
    const double atomSpin = SDL_getenv("PL_ATOM_SPIN") ? std::atof(SDL_getenv("PL_ATOM_SPIN")) : 0;
    int helperLab = -1;                                 // 0.110.2: the lab whose helpers were last put first
    const auto runFrame = [&](bool isLive) {
        // 0.110.2: the lab shown asks for its helpers first: the Black Hole Lab's lens, then its sky, ahead of the other labs' (they ran after the
        // start-up four, slice, collider, jump, molcloud and the light paths: native/docs/hardware/pc_0.110.0.md)
        if (app.lab != helperLab) {
            helperLab = app.lab;
            app::gpuHelperPreferList(app.lab == blackhole::kLabIndex ? std::vector<std::string>{"lens", "sky"} : std::vector<std::string>{});
        }
        // 0.67.0: a helper finished: its guard's record kept at once. 0.110.2: its pipelines are merged into the Black Hole Lab's cache in the pump,
        // before its program counts as finished (gpuHelperOnFinished; the cache's lock keeps the merge apart from pipelines being made on the workers)
        if (app::gpuHelperPump()) ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);
        app.liveFrame = isLive;
        if (atomDoFrame > 0 && ++atomDoCount == atomDoFrame) doAtom();
        if (atomSpin != 0) app.atom.s.oyaw += atomSpin;   // PL_ATOM_SPIN=0.15: the camera turns every frame as a fast drag does (0.16 stage 5, automatic checks)
        int winW = 0, winH = 0, fbW = 0, fbH = 0;
        float canvasWinW = 1, headerH = 0, pictureWinH = 1;
        const auto measure = [&] {                      // the window as it is now (it can change while the window system has the loop)
            SDL_GetWindowSize(window, &winW, &winH);
            SDL_GetWindowSizeInPixels(window, &fbW, &fbH);
            canvasWinW = std::max(1.0f, float(winW));   // the picture's width in window coordinates
            pictureWinH = std::max(1.0f, float(winH));   // the picture fills the window in both labs; the bars float over it
        };
        measure();

        // ---- input ----
        if (!isLive && fakeModalS > 0 && ++normalFrames == 60) {   // automatic check: what the window system does during a drag, from inside the event loop
            const Uint64 t0 = SDL_GetTicks();
            int w0 = 0, h0 = 0, i = 0;
            SDL_GetWindowSize(window, &w0, &h0);
            while ((SDL_GetTicks() - t0) / 1000.0 < fakeModalS) {
                SDL_Delay(10);
                if (fakeResize) { i++; SDL_SetWindowSize(window, w0 + (i % 40) * 8, h0 + (i % 40) * 4); }   // a live resize
                SDL_Event ex; SDL_zero(ex);
                ex.type = SDL_EVENT_WINDOW_EXPOSED; ex.window.windowID = SDL_GetWindowID(window); ex.window.data1 = 1;
                SDL_PushEvent(&ex);                     // the event watchers see it at once, like SDL's own timer in the window system's loop
            }
        }
        if (!isLive) { static int scriptFrame = 0; ui::runScript(app, scriptFrame++, window); }   // PL_SCRIPT: automatic checks press things through the real input path
        SDL_Event e;
        const double ev0 = app::frameCostNowMs();         // 0.63.1: the events' time (the benchmark's worst frames)
        while (!isLive && SDL_PollEvent(&e)) {
            ImGui_ImplSDL3_ProcessEvent(&e);
            if (e.type == SDL_EVENT_MOUSE_WHEEL) ui::inputNoteWheel(e.wheel.y, e.wheel.mouse_x, e.wheel.mouse_y);
            if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) ui::inputNoteKey(static_cast<int>(e.key.key), e.type == SDL_EVENT_KEY_DOWN);
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F12 && !e.key.repeat && (e.key.mod & SDL_KMOD_CTRL) && (e.key.mod & SDL_KMOD_SHIFT)) {   // 5k: the hidden input log
                const std::string path = ui::inputLogWrite(app);
                app.shot.note = path.empty() ? "The input log could not be written." : "Input log written to " + path;
                app.shot.failed = path.empty();
                app.shot.noteUntil = ImGui::GetTime() + 30.0;
            }
            switch (e.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: if (e.window.windowID == SDL_GetWindowID(window)) running = false; break;
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:           // the window moved to another monitor, or the monitor's scale changed (Windows' scale setting)
            case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED: rereadScale(); break;
            case SDL_EVENT_KEY_DOWN:
                if (!app::labInputAllowed(app.benchRunning)) break;      // the benchmark is running: only Cancel and Esc do anything
                if (e.key.key == SDLK_F11 && !e.key.repeat) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));   // F11: full screen on / off
                if (!io.WantCaptureKeyboard && e.key.key == SDLK_SPACE) { ui::shellSpace(app, io.WantTextInput); }
                if (!io.WantCaptureKeyboard && !io.WantTextInput && !ui::readingShown() && !app.pane && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {   // 0.22: 1 2 3 open a lab; + and − zoom; R or Home resets the view
                    const SDL_Keycode k = e.key.key;
                    if (k == SDLK_1 || k == SDLK_2 || k == SDLK_3 || k == SDLK_4 || k == SDLK_5 || k == SDLK_KP_1 || k == SDLK_KP_2 || k == SDLK_KP_3 || k == SDLK_KP_4 || k == SDLK_KP_5) {   // (0.55.0: 4, the Black Hole Lab; 0.104.0: 5, the Collider Lab)
                        const int lab = (k == SDLK_1 || k == SDLK_KP_1) ? 0 : (k == SDLK_2 || k == SDLK_KP_2) ? 1 : (k == SDLK_3 || k == SDLK_KP_3) ? molecule::kLabIndex : (k == SDLK_4 || k == SDLK_KP_4) ? blackhole::kLabIndex : collider::kLabIndex;
                        if (app.journey.active && lab != app.lab) ui::journeyStop(app);
                        ui::openLab(app, lab);
                    }
                    const int dz = (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) ? 1 : (k == SDLK_MINUS || k == SDLK_KP_MINUS) ? -1 : 0;
                    const bool reset = (k == SDLK_R || k == SDLK_HOME) && !(app.lab == 1 && app.atom.chartOn() && k == SDLK_HOME);
                    if (app.lab == collider::kLabIndex) {       // 0.104.0: + − zoom about the collision point (25 % a step); R / Home the first view
                        const auto& panes=app.colliderView.panes;
                        const int i=panes.at(io.MousePos.x/scale,(io.MousePos.y-headerH)/scale);
                        const auto& pane=panes.p[std::max(0,i)];
                        if (dz) pane.zoomAt(app.collider,pane.x+pane.w/2,pane.y+pane.h/2,std::pow(1.25,dz));
                        if (reset) collider::resetView(app.collider,collider::View::Split);
                    } else if (app.lab == molecule::kLabIndex) {
                        if (dz) app.molecule.wheel(dz);           // one wheel notch (15 %)
                        if (reset) app.molecule.resetView();
                    } else if (app.lab == blackhole::kLabIndex) {   // 0.55.0: + closer, − farther (15 % of the distance a step, as a wheel notch); R / Home the first view
                        if (dz) blackhole::stepDistance(app.blackhole, app.bhCam, dz, ui::look().reduced);   // 0.82.0: eased, as the Orbit Lab's
                        if (reset) { blackhole::resetView(app.blackhole); blackhole::stopMotion(app.bhCam); }
                    } else if (app.lab == 1) {
                        if (dz && app.atom.chartOn()) app.atom.chartZoomAt(std::pow(1.15, dz), (app.canvasW - app.set.insetRight) / 2, app.canvasH / 2);   // about the middle of the free picture
                        else if (dz) app.atom.setParam("zoom", app.atom.p.zoom + dz * 0.4);   // one wheel notch
                        if (reset) atom::pressTool(app.atom, atom::Tool::ResetView);
                    } else {
                        if ((dz || reset) && app.journey.active) ui::journeyStop(app);
                        if (dz) ui::zoomBy(app, dz * 0.14);       // two wheel notches (0.74.0: eased, as the wheel)
                        if (reset) ui::resetViewAction(app);
                    }
                }
                if (app.lab == 1 && app.atom.chartOn() && !io.WantCaptureKeyboard && !ui::readingShown() && !ui::sh::sliderHoveredRecently()) {   // (0.50.3 outside review: a hovered slider takes the arrows; both moved)   // (5k: with a page open the arrow keys scroll the page)   // the chart of nuclides: arrow keys walk one proton or one neutron (up = more protons, right = more neutrons)
                    const int dZ = e.key.key == SDLK_UP ? 1 : e.key.key == SDLK_DOWN ? -1 : 0, dN = e.key.key == SDLK_RIGHT ? 1 : e.key.key == SDLK_LEFT ? -1 : 0;
                    if (dZ || dN) app.atom.chartStep(dZ, dN);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (!app::labInputAllowed(app.benchRunning)) break;
                if (app.lab == molecule::kLabIndex) {   // Molecule Lab: 15 % a notch (design)
                    if (!io.WantCaptureMouse && !ui::readingShown() && e.wheel.mouse_x < canvasWinW && e.wheel.mouse_y >= headerH) app.molecule.wheel(e.wheel.y);
                    break;
                }
                if (app.lab == collider::kLabIndex) {   // 0.104.0: the wheel zooms about the collision point, 25 % a notch
                    const double x=e.wheel.mouse_x/scale,y=(e.wheel.mouse_y-headerH)/scale;
                    const auto& panes=app.colliderView.panes;
                    const int i=panes.at(x,y);
                    if (i>=0 && !io.WantCaptureMouse && !ui::readingShown() && !app.pane)
                        panes.p[i].zoomAt(app.collider,x,y,std::pow(1.25,e.wheel.y));
                    break;
                }
                if (app.lab == blackhole::kLabIndex) {  // 0.55.0: the wheel moves the camera closer (up) or farther (down), 15 % of the distance a notch (0.82.0: eased over 0.15 s, as the Orbit Lab's)
                    if (!io.WantCaptureMouse && !ui::readingShown() && e.wheel.mouse_x < canvasWinW && e.wheel.mouse_y >= headerH) blackhole::stepDistance(app.blackhole, app.bhCam, e.wheel.y, ui::look().reduced);
                    break;
                }
                if (app.lab == 1) {                     // Atom Lab: zoom −= deltaY × 0.004, 0.4 per wheel notch
                    if (!io.WantCaptureMouse && !ui::readingShown() && e.wheel.mouse_x < canvasWinW && e.wheel.mouse_y >= headerH && e.wheel.mouse_y < headerH + pictureWinH) {   // (5k: with a page open the wheel scrolls the page, never zooms the picture behind it)
                        if (app.atom.chartOn()) app.atom.chartZoomAt(std::pow(1.15, e.wheel.y), e.wheel.mouse_x / scale, (e.wheel.mouse_y - headerH) / scale);   // the chart of nuclides: zoom about the pointer
                        else app.atom.setParam("zoom", app.atom.p.zoom + e.wheel.y * 0.4);
                    }
                    break;
                }
                if (!io.WantCaptureMouse && !ui::readingShown() && e.wheel.mouse_x < canvasWinW && e.wheel.mouse_y >= headerH) {
                    if (app.journey.active) ui::journeyStop(app);   // touching the picture stops a Journey (and brings your settings back)
                    else ui::zoomBy(app, e.wheel.y * 0.07);   // 0.74.0: eased over 0.15 s (Reduce motion: at once)
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (!app::labInputAllowed(app.benchRunning)) break;
                if (app.lab >= 1) {                     // (Atom and Molecule Lab: a press on the picture starts a drag or a click)
                    if (!io.WantCaptureMouse && e.button.x < canvasWinW && e.button.y >= headerH && e.button.y < headerH + pictureWinH) {
                        if (app.lab==collider::kLabIndex) {
                            coDrag=app.colliderView.panes.at(e.button.x/scale,(e.button.y-headerH)/scale);
                            if (coDrag<0 || ui::readingShown() || app.pane) break;
                        }
                        mouseDown = true; dragging = false; rightDrag = e.button.button != SDL_BUTTON_LEFT; downX = lastX = e.button.x; downY = lastY = e.button.y;
                        if (app.lab == blackhole::kLabIndex) blackhole::grab(app.bhCam);   // 0.82.0: a press stops a coasting turn (as the Orbit Lab's)
                    }
                    break;
                }
                if (!io.WantCaptureMouse && e.button.x < canvasWinW && e.button.y >= headerH && app.journey.active) { ui::journeyStop(app); break; }
                if (!io.WantCaptureMouse && e.button.x < canvasWinW && e.button.y >= headerH) { mouseDown = true; dragging = false; rightDrag = e.button.button != SDL_BUTTON_LEFT; downX = lastX = e.button.x; downY = lastY = e.button.y; app.view.grab(); }   // (0.74.0: a press stops a coasting turn)
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (mouseDown && app::labInputAllowed(app.benchRunning)) {
                    if (!dragging && std::hypot(e.motion.x - downX, e.motion.y - downY) > 4 * scale) { dragging = true; ui::shellNoteDrag(); }
                    // 3D: dragging turns the view, unless "Drag moves the view" is on, or with the right button or Shift held
                    const bool rotate = app.set.view3D && !app.view.panMode && !rightDrag && !(SDL_GetModState() & SDL_KMOD_SHIFT);
                    if (dragging && app.lab == collider::kLabIndex) {   // 0.104.0: drag turns the detector (3D view); end-on it stays along the beam
                        if (coDrag>=0 && coDrag<app.colliderView.panes.count) {
                            const auto& pane=app.colliderView.panes.p[coDrag];
                            const double dx=(e.motion.x-lastX)/scale,dy=(e.motion.y-lastY)/scale;
                            if (!rightDrag && pane.view==collider::View::Space) {
                                app.collider.yaw-=dx*.008; app.collider.pitch+=dy*.008;
                                collider::clampSettings(app.collider);
                            } else pane.pan(app.collider,dx,dy);
                        }
                    }
                    else if (dragging && app.lab == blackhole::kLabIndex)   // 0.82.0: drag circles the camera round the hole as the Orbit Lab's round a planet (any button: nothing to slide here)
                        blackhole::dragTurn(app.blackhole, app.bhCam, (e.motion.x - lastX) / scale, (e.motion.y - lastY) / scale);
                    else if (dragging && app.lab == molecule::kLabIndex) app.molecule.drag((e.motion.x - lastX) / scale, (e.motion.y - lastY) / scale, rightDrag || (SDL_GetModState() & SDL_KMOD_SHIFT));   // 0.18: turn; Shift / right / middle: move
                    else if (dragging && app.lab == 1) app.atom.drag((e.motion.x - lastX) / scale, (e.motion.y - lastY) / scale, rightDrag || (SDL_GetModState() & SDL_KMOD_SHIFT));
                    else if (dragging) app.view.drag((e.motion.x - lastX) / scale, (e.motion.y - lastY) / scale, rotate);
                    lastX = e.motion.x; lastY = e.motion.y;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (mouseDown && !dragging && app::labInputAllowed(app.benchRunning) && e.button.button == SDL_BUTTON_LEFT) {
                    if (app.lab == collider::kLabIndex) {        // 0.104.0: a track or a deposit (within 8 points), else nothing
                        const double px = e.button.x / scale, py = (e.button.y - headerH) / scale;
                        auto& panes=app.colliderView.panes;
                        if (coDrag>=0 && panes.at(px,py)==coDrag && !io.WantCaptureMouse && !app.pane && !ui::readingShown()) {
                            const auto& pane=panes.p[coDrag];
                            auto& cs=app.colliderState;
                            auto& settings=app.collider;
                            auto P=pane.camera(settings);
                            auto hit=collider::pickVisible(cs,settings,P,px,py,8);
                            cs.selTrack=hit.track; cs.selDeposit=hit.deposit;
                            if (e.button.clicks>=2 && (hit.track>=0 || hit.deposit>=0)) {
                                pane.zoomAt(settings,px,py,2.);
                                pane.pan(settings,pane.x+pane.w/2-px,pane.y+pane.h/2-py);
                            }
                        }
                    }
                    else if (app.lab == blackhole::kLabIndex) {}       // 0.55.0: nothing to pick
                    else if (app.lab == molecule::kLabIndex) app.molecule.click(e.button.x / scale, (e.button.y - headerH) / scale);
                    else if (app.lab == 1) {
                        const atom::MarksDrawn& md = atom::marksDrawn();   // 0.20: a click on the folded info text opens it (and folds it again)
                        const double px = e.button.x / scale, py = (e.button.y - headerH) / scale;
                        if (md.infoFoldable && md.info[2] > 0 && px >= md.info[0] && px <= md.info[0] + md.info[2] && py >= md.info[1] && py <= md.info[1] + md.info[3]) app.atom.infoOpen = !app.atom.infoOpen;
                        else app.atom.click(px, py);
                    }
                    else app.view.click(e.button.x / scale, (e.button.y - headerH) / scale);
                }
                if (mouseDown && app.lab == 0) app.view.release();   // 0.74.0: a turning drag keeps a little momentum (orbit_view.h)
                if (mouseDown && app.lab == blackhole::kLabIndex) blackhole::release(app.bhCam, ui::look().reduced);   // 0.82.0: the same (blackhole/lab.h)
                mouseDown = dragging = false;
                break;
            default: break;
            }
        }
        app::frameCostAdd(app::FrameCostKind::Events, app::frameCostNowMs() - ev0);
        measure();                                      // a drag may have changed the window while the events were read
        if (!isLive) {   // remember the window: its size and place when it is a normal window, and whether it is maximised
            const SDL_WindowFlags fl = SDL_GetWindowFlags(window);
            if (fl & SDL_WINDOW_MAXIMIZED) maximizeUntil = 0;
            if (!(fl & SDL_WINDOW_MINIMIZED) && SDL_GetTicks() >= maximizeUntil) {
                app::WindowState ws = app.prefs.window ? *app.prefs.window : app::WindowState{};
                if (!(fl & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN))) {
                    SDL_GetWindowSize(window, &ws.w, &ws.h);
                    SDL_GetWindowPosition(window, &ws.x, &ws.y);
                    ws.hasPos = true;
                    ws.maximized = false;
                } else if (!(fl & SDL_WINDOW_FULLSCREEN)) ws.maximized = true;
                if (ws.w > 0) app.prefs.window = ws;
            }
        }
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) { SDL_Delay(20); last = SDL_GetPerformanceCounter(); return; }
        struct Busy { bool& f; explicit Busy(bool& x) : f(x) { f = true; } ~Busy() { f = false; } } busyGuard(live.busy);

        orbit::linesFrameEnd(renderer); molecule::surfaceFrameEnd(renderer);   // 0.68.0
        orbit::ringsFrame(renderer, app.lab == 0);      // 0.111.0: Saturn's rings' start-up, before you get there
        ui::benchmarkTestHook(app);
        ui::testPresetBeginFrame(app);                  // 0.124.0: PL_TEST_PRESET (the UI checks' set-ups, ui/test_preset.h)
        if (frame == 0) if (const char* bc = SDL_getenv("PL_BH_COMPARE")) blackhole::compareHook(renderer, bc);   // 0.55.0: the Black Hole Lab's card against its reference (tests; 0.69.0: on Vulkan)
        if (const char* at = SDL_getenv("PL_SAVE_IMAGE")) { static int n = 0; if (++n == std::atoi(at)) app.shot.requested = true; }   // for automatic checks: press 📷 Save image at frame n
        { app::FrameCostSpan step(app::FrameCostKind::BenchStep, false);   // (0.63.1: before the frame's clock)
          ui::benchmarkBeginFrame(app, renderer, fbW, fbH); }   // a benchmark scene is set up here, before the frame
        app.sys.setRelativity(app.set.relativity);          // Real: General relativity (1PN) on / off (does nothing when it has not changed)
        app.sys.setRealPlanets(app.set.realPlanets);        // Planet physics: Simple / Real (does nothing when it has not changed)
        // ---- time and physics ----
        const Uint64 now = SDL_GetPerformanceCounter();   // the frame starts here
        static const double fixedDt = SDL_getenv("PL_FIXED_DT") ? std::atof(SDL_getenv("PL_FIXED_DT")) : 0.0;   // for automatic checks: every frame lasts exactly this many seconds, so two runs draw the same pictures
        const double frameDt = fixedDt > 0 ? fixedDt : static_cast<double>(now - last) / SDL_GetPerformanceFrequency();
        last = now;
        static double fixedClockMs = 0;                  // with PL_FIXED_DT the Atom Lab's own clock (glides, messages, decay) follows the frames too
        if (fixedDt > 0) { fixedClockMs += fixedDt * 1000; app.atom.nowMs = [] { return fixedClockMs; }; }
        const double dt = app::stepSeconds(frameDt, units::kMaxFrameDt);   // a slow frame counts as at most 0.05 s, a stall (window held by the system) as nothing: no jump, no catching up
        maxPhysicsDt = std::max(maxPhysicsDt, dt);
        sectMark(5);                                    // (PL_SECTSTAT: the frame's parts from here)
        if (app.pane) {                                 // the Learn tab is open: the lab waits
        } else if (app.lab == collider::kLabIndex) {    // 0.104.0: the event follows the settings (a changed field re-curves it); nothing moves by itself
            collider::refresh(app.collider, app.colliderState);
            collider::flightTick(app.colliderState, dt, ui::look().reduced, app.collider.showNeutrinos);   // 0.108.0: Collide's flight (Reduce motion: the whole event at once)
        } else if (app.lab == blackhole::kLabIndex) {   // 0.55.0: the camera hovers; 0.72.0: the moving gas's clock runs (blackhole/lab.h gasTick)
            static const char* gasEnv = SDL_getenv("PL_BH_GAS");       // (checks that need a still picture: PL_BH_GAS=off keeps the gas still)
            if (gasEnv) app.blackhole.gasMoving = std::string(gasEnv) != "off";
            if (app.benchRunning) blackhole::stopMotion(app.bhCam);              // 0.82.0: the benchmark moves the camera itself
            else blackhole::cameraTick(app.blackhole, app.bhCam, dt, ui::look().reduced);   // a released turn coasts; the wheel's eased step
            blackhole::gasTickClocks(app.blackhole, dt, app.bhGasT, app.bhClocks);
            app.blackholeView.gasT = app.bhGasT;
        } else if (app.lab == molecule::kLabIndex) {
            app.molecule.update(frameDt, ui::look().reduced, app.pane != 0);   // (0.23: not app.paused: this lab has no clock, and a pause made in another lab stopped its spin with no way to start it here; 0.56.1: not while the benchmark runs either: its molecule scenes play a vibration)
        } else if (app.lab == 1) {                      // Atom Lab: tick every frame (decay clock, glides), fixed steps while running
            app.atom.paused = app.paused;
            app.atom.dotBudgetMs = fixedDt > 0 ? 0.0 : atom::AtomLab::kDotBudgetMs;   // 0.66.0: the Slice's new dots on a time budget a frame (owed by the steps, made after them); PL_FIXED_DT (checks that compare two runs): made at once, as before
            app.atom.tick(dt);
            if (!app.paused) {
                acc += dt;
                while (acc >= units::kPhysicsStep) { app.atom.step(units::kPhysicsStep); acc -= units::kPhysicsStep; }
            }
            app.atom.makeOwedDots();
            app.atom.dotBudgetMs = 0;
        } else {
            app.view.reduceMotion = ui::look().reduced;   // 0.74.0: no glide, no momentum
            app.view.tick(dt, app.set);
            ui::journeyTick(app, dt);
            ui::cameraTick(app, dt);                    // 0.74.0: the wheel's and a pick's eased zoom
            ui::jumpTick(app);                          // 0.67.0: a far jump in Real, once its walk on a worker is taken in
            if (!app.paused) {
                acc += dt;
                while (acc >= units::kPhysicsStep) { app.sys.step(units::kPhysicsStep, app.set.tspeed); acc -= units::kPhysicsStep; }
            }
        }
        ui::celestialTick(app);                         // 0.94.1: the porkchop grid's worker and card polled each frame, not only while the Data panel draws
        ui::colliderRunner().poll(app.lab == collider::kLabIndex);                    // 0.105.0: Collider Discovery Mode GPU/CPU bursts and scans polled each frame
        fpsFrames++; fpsTime += frameDt;
        sectMark(0);
        if (fpsTime >= 0.5) { fps = fpsFrames / fpsTime; fpsFrames = 0; fpsTime = 0; }

        // ---- build the frame ----
        ui::updateLook(app.prefs, systemLight(), ui::systemReducedMotion());   // theme, text size, font, motion
        ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, app.benchRunning ? 0.0f : 0.45f);   // the benchmark's input lock is a modal that must not dim the picture
        if (static int shownLab = -1; shownLab != app.lab) {   // the window title follows the lab on screen
            shownLab = app.lab;
            SDL_SetWindowTitle(window, (std::string("Physics Lab ") + ui::appVersion() + " — " + app::labName(app.lab)).c_str());
        }
        app.atom.reducedMotion = ui::look().reduced;
        vk.newFrame();
        ImGui_ImplSDL3_NewFrame();
        {   // for automatic checks: PL_MOUSE=x,y puts the pointer there every frame (a hovered button, a tooltip); a mouse that is really used is not affected
            static const char* mouse = SDL_getenv("PL_MOUSE");
            float mx = 0, my = 0;
            if (mouse && std::sscanf(mouse, "%f,%f", &mx, &my) == 2) ImGui::GetIO().AddMousePosEvent(mx, my);
        }
        ImGui::NewFrame();
        app.atom.shellUi = true;                        // the picture's own "More / Less info" button is left out (the subject card has it)
        ui::shellFrame(app, winW, winH, app.prefs.fps == "on" ? fps : -1, frameDt);  // bars and panels over the full-window picture, in both labs
        sectMark(1);
        headerH = 0.0f;
        pictureWinH = std::max(1.0f, float(winH));
        app.atom.insetTop = ui::shellTopBarH() / scale + 4; app.atom.insetBottom = app.set.reserveBottom; app.atom.insetRight = app.set.insetRight; app.atom.reserveRight = app.set.reserveRight;   // (points; after shellFrame, so the first frame already has the bars' size)
        app.canvasW = canvasWinW / scale;               // picture size in points (like CSS pixels)
        app.canvasH = pictureWinH / scale;
        app.set.lightTheme = ui::look().c.light;
        app.set.theme = ui::look().c;
        app.set.textScale = ui::look().textScale;
        if (app.pane) ui::paneWindow(app, ui::shellTopBarH());
        bool orbitKept = false;                         // 0.67.0: the Orbit Lab at rest keeps its picture (OrbitKeep above)
        std::uint64_t orbitKey = 0;
        if (!pictureOff && !app.pane && app.lab == 0) {
            // (the checks' shell log, PL_LOG_SHELL, reads what each drawing notes: kept only when a check asks for it, PL_ORBIT_KEEP=1)
            static const bool noKeep = SDL_getenv("PL_ORBIT_NOKEEP") != nullptr || (ui::shellLogOn() && !SDL_getenv("PL_ORBIT_KEEP"));
            app.set.paused = app.paused;
            orbitKey = orbitFrameKey(app, renderer, headerH, scale, ui::look().grayscale);
            const OrbitKeep& K = g_orbitKeep;
            orbitKept = !noKeep && K.have && K.textOk && K.key == orbitKey && frame > 0;
            // 0.75.1: the key held still but the labels could not be kept (more than 60,000 vertices, or a second clip or texture): drawn anew each frame, said once
            static int notKept = 0;
            if (!noKeep && K.have && !K.textOk && K.key == orbitKey && app.paused) {
                if (++notKept == 30) {
                    app.orbitKeyWhy = "the Orbit Lab's picture was drawn anew for 30 frames in a row at rest with its key unchanged: its labels could not be kept (more than 60,000 vertices, or a second clip or texture)";
                    static bool logged = false;
                    if (!logged) { logged = true; app::gpuVkLinesGuard().log(app.orbitKeyWhy); }
                }
            } else notKept = 0;
        } else g_orbitKeep.have = false;
        bool coGpu=false;
        bool coKept = false;                            // 0.108.0: the Collider Lab at rest keeps its picture (ColliderKeep above)
        if (!pictureOff && !app.pane && app.lab == collider::kLabIndex) {
            static const bool coNoKeep = SDL_getenv("PL_CO_NOKEEP") != nullptr;
            if (ui::look().reduced) collider::endFlight(app.colliderState);   // (a Collide made in this frame's panels: no flight with Reduce motion)
            collider::refresh(app.collider, app.colliderState);
            coGpu=molecule::surfaceOnCard(renderer);
            const std::uint64_t ck = colliderFrameKey(app, scale, ui::look().grayscale);
            coKept = coGpu==app.colliderView.onCard && !coNoKeep && g_coKeep.key == ck && g_coKeep.frame == frame - 1 && frame > 0 && !ui::colliderRunner().busy();
            g_coKeep.key = ck; g_coKeep.frame = frame;
            (coKept ? g_coKeep.kept : g_coKeep.drawn)++;
            if (!coKept) app.colliderPictures++;
            if (ui::shellLogOn()) ui::auditNote("cokeep kept=" + std::to_string(g_coKeep.kept) + " drawn=" + std::to_string(g_coKeep.drawn) + " frame=" + std::to_string(frame) + " thiskept=" + (coKept ? "1" : "0"));
        }
        if (!pictureOff) { if (orbitKept || coKept) renderer.keepLast(); else renderer.begin(app.canvasW, app.canvasH); }
        ImDrawList* text = ImGui::GetBackgroundDrawList();
        text->PushClipRect(ImVec2(0, headerH), ImVec2(canvasWinW, headerH + pictureWinH));
        if (app.pane) text->PopClipRect();              // a tab page covers the lab: nothing to draw
        else if (pictureOff) {                          // PL_NO_PICTURE (0.62.0: the Black Hole Lab is drawn on Vulkan too)
            pictureNote(text, ImVec2(0, headerH), ImVec2(canvasWinW, pictureWinH), ui::look().c.muted, "Test: the lab's picture is left out (PL_NO_PICTURE)");
            text->PopClipRect();
        }
        else if (app.lab == molecule::kLabIndex) {
            app.moleculeView.draw(renderer, text, scale, app.molecule, app.canvasW, app.canvasH, ui::look().c);
            text->PopClipRect();
        } else if (app.lab == collider::kLabIndex) {    // 0.104.0: the collision point in the middle of the free part of the picture
            const auto panes=collider::layout(app.collider,app.coFreeX,app.coFreeY,app.coFreeW,app.coFreeH);
            if (!coKept) app.colliderView.draw(renderer,app.collider,app.colliderState,panes,ui::look().c,coGpu);
            if (ui::shellLogOn()) ui::auditNote("codisplay panes="+std::to_string(panes.count)+" gpu="+std::to_string(int(app.colliderView.onCard)));
            text->PopClipRect();
        } else if (app.lab == blackhole::kLabIndex) {   // 0.55.0: the hole in the middle of the free part of the picture
            const double cx = app.bhFreeW > 0 ? app.bhFreeX + app.bhFreeW / 2 : app.canvasW / 2, cy = app.bhFreeH > 0 ? app.bhFreeY + app.bhFreeH / 2 : app.canvasH / 2;
            static const char* bhMove = SDL_getenv("PL_BH_MOVE");
            if (bhMove) bhMoveStep(app.blackhole, bhMove, frame);
            const auto tb0 = std::chrono::steady_clock::now();
            app.blackholeView.draw(renderer, blackhole::shown(app.blackhole), app.canvasW, app.canvasH, cx, cy);
            g_bhDrawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tb0).count();
            text->PopClipRect();
        } else if (app.lab == 1) {
            const auto tv0 = std::chrono::steady_clock::now();
            app.atomView.draw(renderer, text, 0, headerH, scale, app.atom, app.canvasW, app.canvasH, ui::look().c, ui::look().textScale);
            g_viewMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tv0).count();   // (PL_TIMESTAT: the processor's time to build the Atom Lab picture, no GL)
            text->PopClipRect();
        } else {
            app.set.paused = app.paused;
            if (SDL_getenv("PL_SKYOFF") && frame == 0) app.set.sky = orbit::SkyMode::Off;
            OrbitKeep& K = g_orbitKeep;
            if (orbitKept) {                            // the kept labels (the same vertices, after this frame's own)
                K.kept++;
                const int nv = int(K.vtx.size()), ni = int(K.idx.size());
                if (ni > 0) {
                    text->PrimReserve(ni, nv);
                    std::memcpy(text->_VtxWritePtr, K.vtx.data(), K.vtx.size() * sizeof(ImDrawVert));
                    const unsigned base = text->_VtxCurrentIdx;
                    for (int i = 0; i < ni; i++) text->_IdxWritePtr[i] = static_cast<ImDrawIdx>(base + K.idx[std::size_t(i)]);
                    text->_VtxWritePtr += nv; text->_IdxWritePtr += ni; text->_VtxCurrentIdx += unsigned(nv);
                }
            } else {
                const int v0 = text->VtxBuffer.Size, i0 = text->IdxBuffer.Size, c0 = std::max(0, text->CmdBuffer.Size - 1);
                const unsigned base = text->_VtxCurrentIdx;
                const ImDrawCmdHeader hdr = text->_CmdHeader;
                // 0.85.2: why this picture was drawn anew, counted (the benchmark's rest line names the reasons of its 3 s)
                {   std::string why = !g_orbitKeyChange.empty() ? g_orbitKeyChange
                                    : !K.have ? std::string("the key unchanged: no kept picture yet")
                                    : SDL_getenv("PL_ORBIT_NOKEEP") || (ui::shellLogOn() && !SDL_getenv("PL_ORBIT_KEEP")) ? std::string("the key unchanged: the keep is off (a test switch)")
                                    : !K.textOk ? std::string("the key unchanged: the labels could not be kept (over 60,000 vertices, or a second clip or texture)")
                                    : std::string("the key unchanged: the kept picture not used");
                    bool found = false;
                    for (auto& w : app.orbitDrawnWhy) if (w.first == why) { w.second++; found = true; break; }
                    if (!found && app.orbitDrawnWhy.size() < 32) app.orbitDrawnWhy.push_back({why, 1}); }
                app.view.draw(renderer, text, 0, headerH, scale, app.sys, app.set, app.canvasW, app.canvasH);
                K.drawn++; app.orbitPictures++;
                K.have = true; K.key = orbitKey;
                // the labels are kept when they are one run of vertices with one clip and texture (the picture's own, as here), under 60,000 vertices
                K.textOk = text->_CmdHeader.VtxOffset == hdr.VtxOffset && text->VtxBuffer.Size - v0 < 60000;
                for (int c = c0; c < text->CmdBuffer.Size && K.textOk; c++) {
                    const ImDrawCmd& cmd = text->CmdBuffer[c];
                    if (cmd.ElemCount == 0) continue;
                    K.textOk = std::memcmp(&cmd.ClipRect, &hdr.ClipRect, sizeof hdr.ClipRect) == 0 && std::memcmp(&cmd.TexRef, &hdr.TexRef, sizeof hdr.TexRef) == 0 &&
                               cmd.VtxOffset == hdr.VtxOffset && cmd.UserCallback == nullptr;
                }
                if (K.textOk) {
                    K.vtx.assign(text->VtxBuffer.Data + v0, text->VtxBuffer.Data + text->VtxBuffer.Size);
                    K.idx.resize(std::size_t(text->IdxBuffer.Size - i0));
                    for (int i = i0; i < text->IdxBuffer.Size; i++) K.idx[std::size_t(i - i0)] = static_cast<ImDrawIdx>(text->IdxBuffer[i] - base);
                }
            }
            text->PopClipRect();
        }
        sectMark(2);
        ui::aboutWindow(app);
        ui::historyWindow(app);
        if (app.lab == 1) ui::atomLearnWindow(app);
        else if (app.lab == molecule::kLabIndex) ui::moleculeLearnWindow(app);
        else if (app.lab == blackhole::kLabIndex) ui::blackholeLearnWindow(app);
        else if (app.lab == collider::kLabIndex) ui::colliderLearnWindow(app);   // 0.106.0
        else ui::learnWindow(app);
        ui::settingsWindow(app);
        ui::benchmarkWindow(app);                       // the benchmark: what it will do, the progress, the result
        ui::appTabsFrame(app);                          // a guide opened from Learn goes back to its lab
        if (ui::shellLogOn()) {                         // 5k: the windows from back to front (the test of the handle's place)
            std::string order = "worder";
            for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && !(w->Flags & ImGuiWindowFlags_ChildWindow)) order += std::string(" ") + w->Name;
            ui::auditNote(order);
        }
        ui::readingFrameEnd();                          // 5k: the open page scrolls by the wheel and keys whichever window Dear ImGui calls hovered or focused
        ImGui::Render();

        // ---- draw: the picture first, then the panels and text on top ----
        const app::Rgb pageBg = ui::look().c.bg;           // the theme's page colour
        const int canvasFbW = static_cast<int>(std::lround(canvasWinW * fbW / std::max(1, winW)));
        const int pictureFbH = static_cast<int>(std::lround(pictureWinH * fbH / std::max(1, winH)));
        const int headerFbH = static_cast<int>(std::lround(headerH * fbH / std::max(1, winH)));
        sectMark(3);
        const auto te0 = std::chrono::steady_clock::now();   // (0.63.0: before either API's drawing: the diagnostics below print on both)
        const long glareMade0 = renderer.glareStats().made;
        {                                               // 0.59.0: cleared to the page colour, the picture area filled with it (step 2: the labs' pictures), the panels on top
            const float bgc[4] = {pageBg.r, pageBg.g, pageBg.b, 1.0f};
            if (vkFirst == 0 && app::gpuVulkanGuard().hold()) { app::gpuVulkanGuard().begin("first frame"); vkFirst = 1; }   // (0.63.0: its turn first)
            const bool drawPicture = !pictureOff && !app.pane;   // 0.60.0: the lab's picture (renderer2d on Vulkan; 0.62.0: the Black Hole Lab's too)
            if (drawPicture) renderer.setGrayscale(ui::look().grayscale, {pageBg.r, pageBg.g, pageBg.b, 1});
            ui::benchmarkGpuBegin(app);                 // 0.63.0: the GPU time of this frame on Vulkan (timestamps; only while the benchmark runs)
            // Picture tests can compare the complete disc before the floating UI covers it.
            const bool pictureOnly = screenshot && SDL_getenv("PL_PICTURE_ONLY");
            vk.render(pictureOnly ? nullptr : ImGui::GetDrawData(), bgc, bgc, 0, headerFbH, canvasFbW, pictureFbH, drawPicture ? &renderer : nullptr);
            ui::benchmarkGpuEnd(app);
            ui::testPresetEndFrame(app, &vk);
            if (drawPicture) { app.drawCalls = renderer.lastDrawCalls(); app.drawInstances = renderer.lastInstances(); }
        }
        sectMark(4);
        {   // the checks' diagnostics (PL_BH_FRAMETIME, PL_TIMESTAT, PL_DRAWSTAT ...): 0.63.0: printed on Vulkan too
        static const bool bhTime = SDL_getenv("PL_BH_FRAMETIME") != nullptr;
        if (bhTime && app.lab == blackhole::kLabIndex && !app.pane) {
            const render::Renderer2D::GlareStats& g = renderer.glareStats();
            const double glareMs = g.frameMs, glareVeil = g.made != glareMade0 ? g.veilMs : 0, glareWait = g.made != glareMade0 ? g.waitMs : 0;
            const double endMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - te0).count();
            const blackhole::ViewStats& bs = app.blackholeView.stats();
            const blackhole::Settings& sk = app.blackholeView.shownSettings();
            const blackhole::Settings wk = blackhole::shown(app.blackhole);
            std::printf("PLBHFRAME f=%d draw=%.3f glare=%.3f glareveil=%.3f glarewait=%.3f end=%.3f redraws=%ld coarse=%ld fine=%ld stars=%ld behind=%d coarsems=%.3f binms=%.3f starms=%.3f lookms=%.3f finems=%.3f discms=%.3f pic=%llu sky=%.6f,%.6f,%.6f,%.6f made=%.6f,%.6f,%.6f,%.6f behindms=%.1f want=%.6f,%.6f,%.6f,%.6f card=%d cardstate=%d cardfills=%ld cardms=%.1f finethread=%d skycard=%d skystate=%d skyms=%.3f skyscale=%.3f skypics=%ld starpics=%ld lookcard=%d white=%.6g\n", frame, g_bhDrawMs, glareMs, glareVeil, glareWait, endMs, renderer.lensRedraws(),
                        bs.spinCoarseFills + bs.tableFills, bs.spinFineFills, bs.starFills, bs.behind ? 1 : 0, blackhole::shown(app.blackhole).spin > 0 ? bs.spinCoarseMs : bs.tableMs, bs.spinStarsMs, bs.starsMs, bs.lookMs, bs.spinFineMs, bs.discMs,
                        static_cast<unsigned long long>(bs.picture), sk.yaw, sk.pitch, sk.dist, sk.spin > 0 && sk.bend ? sk.spin : 0.0, bs.made[0], bs.made[1], bs.made[2], bs.made[3], bs.behindMs,
                        wk.yaw, wk.pitch, wk.dist, wk.spin > 0 && wk.bend ? wk.spin : 0.0, bs.spinCard ? 1 : 0, app.blackholeView.cardState(), bs.cardFills, bs.cardMs, app.blackholeView.fineThreadBusy() ? 1 : 0,
                        bs.skyCard ? 1 : 0, app.blackholeView.skyState(), renderer.skyStats().fullMs, renderer.skyStats().scale, renderer.skyStats().draws, bs.starPictures, bs.lookCard ? 1 : 0, bs.look.white);   // 0.55.6: want, the card; 0.56.0: the card's sky
        }
        static const bool timeStat = SDL_getenv("PL_TIMESTAT") != nullptr;   // for measuring in development (0.46): the Atom Lab picture's build time and the renderer's end(), averaged over 60 frames
        if (timeStat && app.lab == 1) {
            static double sv = 0, se = 0; static int nf = 0;
            sv += g_viewMs; se += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - te0).count();
            if (++nf == 60) { std::printf("PLTIME view=%.3f end=%.3f ms (60 frames)\n", sv / 60, se / 60); sv = se = 0; nf = 0; }
        }
        static const bool gridStat = SDL_getenv("PL_GRIDSTATS") != nullptr;   // 0.90.0 (automatic checks): the exposure grids so far: from the frame before, waited for, the frame's own
        if (gridStat) { const render::Renderer2D::GridStats& g = renderer.gridStats(); std::printf("PLGRIDSTATS late=%ld waited=%ld own=%ld waitms=%.3f\n", g.late, g.waited, g.own, g.waitMs); }
        static const bool drawStat = SDL_getenv("PL_DRAWSTAT") != nullptr;   // for automatic checks (0.16 stage 3): what the picture cost this frame, in counts (not time)
        if (drawStat && app.lab == molecule::kLabIndex) { const molecule::ViewStats& ms = app.moleculeView.stats();
                        std::printf("PLMOLSTAT calls=%d instances=%d atoms=%d sticks=%d blobs=%d labels=%d stubs=%d drawus=%ld mol=%s mode=%s dots=%d tris=%d resorted=%d verts=%ld card=%d made=%d\n", renderer.lastDrawCalls(), renderer.lastInstances(), ms.atoms, ms.sticks, ms.blobs, ms.labels, ms.stubs, long(ms.cpuMs * 1000), app.molecule.mol().id.c_str(), ms.mode, ms.dots, ms.triangles, ms.resorted ? 1 : 0, renderer.lastVertices(), ms.cloudCard ? 1 : 0, ms.surfaceMade ? 1 : 0);
                        for (std::size_t i = 0; i < app.moleculeView.projected().size(); i++) { const molecule::Proj& q = app.moleculeView.projected()[i]; std::printf("PLMOLATOM i=%zu x=%.1f y=%.1f r=%.1f\n", i, q.x * scale, q.y * scale, q.r * scale); } }
        if (drawStat && app.lab == blackhole::kLabIndex) { const blackhole::ViewStats& bs = app.blackholeView.stats();   // 0.55.0
                        std::printf("PLBHSTAT redraws=%ld tablefills=%ld starfills=%ld stars=%d images=%d extra=%d capped=%d shadowpx=%.3f cx=%.2f cy=%.2f spinfills=%ld\n", renderer.lensRedraws(), bs.tableFills, bs.starFills, bs.stars, bs.images, bs.extraImages, bs.capped, bs.shadowPx * scale, bs.cx * scale, bs.cy * scale, bs.spinCoarseFills + bs.spinFineFills); }
        if (drawStat && app.lab == blackhole::kLabIndex && blackhole::shown(app.blackhole).spin > 0 && SDL_getenv("PL_BH_SPINEDGE")) {   // 0.55.2: the module's shadow edge on the picture
            const blackhole::ViewStats& bs = app.blackholeView.stats();
            std::vector<double> e;
            app.blackholeView.spinEdgePoints(blackhole::shown(app.blackhole), app.canvasW, app.canvasH, bs.cx, bs.cy, 24, e);
            std::printf("PLBHSPINEDGE fine=%d pts=", bs.spinFine ? 1 : 0);
            for (std::size_t q = 0; q + 3 < e.size(); q += 4) std::printf("%s%.2f,%.2f,%.5f,%.5f", q ? ";" : "", e[q] * scale, e[q + 1] * scale, e[q + 2], e[q + 3]);
            std::printf("\n");
        }
        if (drawStat && app.lab == blackhole::kLabIndex && SDL_getenv("PL_BH_DISCPTS")) {   // 0.55.1: where the module puts the disc (taken as on), in window pixels
            const blackhole::ViewStats& bs = app.blackholeView.stats();
            std::vector<double> on, off;
            app.blackholeView.discSamples(blackhole::shown(app.blackhole), app.canvasW, app.canvasH, bs.cx, bs.cy, 400, on, off);
            std::printf("PLBHDISCPT on=");
            for (std::size_t q = 0; q + 1 < on.size(); q += 2) std::printf("%s%.1f,%.1f", q ? ";" : "", on[q] * scale, on[q + 1] * scale);
            std::printf(" off=");
            for (std::size_t q = 0; q + 1 < off.size(); q += 2) std::printf("%s%.1f,%.1f", q ? ";" : "", off[q] * scale, off[q + 1] * scale);
            std::printf(" grid=%d hidden=%d white=%.6g bright=%.6g lw=%.6g\n", app.blackholeView.discGridOn(), bs.hidden, bs.look.white, bs.look.brightY, bs.look.lw);   // (0.70.0: lw, Real's burn-out white)
        }
        if (drawStat) { const atom::NucleusStats& ns = atom::nucleusStats();
                        std::printf("PLDRAWSTAT calls=%d instances=%d vertices=%ld nblobs=%ld nruns=%ld nlines=%ld nrings=%ld nucus=%ld ncover=%ld nlayers=%d nucruns=%ld\n", renderer.lastDrawCalls(), renderer.lastInstances(), renderer.lastVertices(),
                                    ns.blobs, ns.blobRuns, ns.lines, ns.ringCalls, long(ns.cpuMs * 1000), long(ns.cover), ns.layers, renderer.nucDensRuns()); }   // (0.67.0: nucruns, the nucleus density's card runs)
        }
        if (app.shot.requested) {                       // 📷 Save image: the picture area as it is on screen now, readout included
            app.shot.requested = false;
            ui::takeShotVulkan(app, vk, !pictureOff && !app.pane ? &renderer : nullptr, {fbW, fbH, winW, winH, canvasFbW, pictureFbH, headerH});
        }
        static const double maxSeconds = SDL_getenv("PL_EXIT_AFTER_SECONDS") ? std::atof(SDL_getenv("PL_EXIT_AFTER_SECONDS")) : 0;   // for automatic checks
        static int bhSettleFrom = -1, bhSettleN = 0, bhSettled = 0;          // 0.55.5 (automatic checks): PL_BH_SETTLE="from:n": the run ends once the Black Hole Lab
        if (bhSettleFrom < 0) {                                              // has had nothing to do for n frames after frame from (or at PL_EXIT_AFTER_FRAMES)
            bhSettleFrom = 0;
            if (const char* q = SDL_getenv("PL_BH_SETTLE")) std::sscanf(q, "%d:%d", &bhSettleFrom, &bhSettleN);
        }
        // (0.63.0: and no card program's guarded step open or waiting for its turn; 0.99.8: and the lens pipeline compiled, skyLensState != 0, 1)
        bhSettled = bhSettleN > 0 && frame >= bhSettleFrom && app.lab == blackhole::kLabIndex && app.blackholeView.settled() && !renderer.glareBusy() && !app::gpuGuardBusy() && renderer.skyLensState() != 0 && renderer.skyLensState() != 1 ? bhSettled + 1 : 0;
        // 0.96.0 (automatic checks): PL_ATOM_SETTLE="from:n": the run ends once the Atom Lab's cloud has all its dots for n frames after frame from (or at
        // PL_EXIT_AFTER_FRAMES). 0.99.8: also wait for any guarded GPU startup/check (!gpuGuardBusy) so loaded runners do not snap mid-startup.
        static int atomSettleFrom = -1, atomSettleN = 0, atomSettled = 0;
        if (atomSettleFrom < 0) {
            atomSettleFrom = 0;
            if (const char* q = SDL_getenv("PL_ATOM_SETTLE")) std::sscanf(q, "%d:%d", &atomSettleFrom, &atomSettleN);
        }
        atomSettled = atomSettleN > 0 && frame >= atomSettleFrom && app.lab == 1 && app.atom.s.k >= app.atom.cloudCap() && !app::gpuGuardBusy() ? atomSettled + 1 : 0;
        // 0.100.0 (automatic checks): PL_BH_GLARE_RUN="v:n": the run ends n frames after the glare veils made reach v (check_blackhole.py gasrow: on a
        // loaded runner the sky's first pictures and veils came after the fixed 400 frames, so no frame was counted)
        static int glareRunV = -1, glareRunN = 0, glareRunAt = -1;
        if (glareRunV < 0) { glareRunV = 0; if (const char* q = SDL_getenv("PL_BH_GLARE_RUN")) std::sscanf(q, "%d:%d", &glareRunV, &glareRunN); }
        if (glareRunN > 0 && glareRunAt < 0 && renderer.glareStats().made >= glareRunV) glareRunAt = frame;
        // 0.102.1 (automatic checks): PL_PORKCHOP_SETTLE="from:n": end n frames after the porkchop card's start-up check finishes (state 1 or -1)
        // and no guard step is open, from frame `from` (check_5k.py celestial: on a loaded runner Orbit Lab's own startup guards held the turn past 200 frames).
        static int pcSettleFrom = -1, pcSettleN = 0, pcSettled = 0;
        if (pcSettleFrom < 0) { pcSettleFrom = 0; if (const char* q = SDL_getenv("PL_PORKCHOP_SETTLE")) std::sscanf(q, "%d:%d", &pcSettleFrom, &pcSettleN); }
        const int pcSt = ui::porkchopRunner().state();
        pcSettled = pcSettleN > 0 && frame >= pcSettleFrom && (pcSt == 1 || pcSt == -1) && !app::gpuGuardBusy() ? pcSettled + 1 : 0;
        // 0.102.1 (automatic checks): PL_VK_SETTLE="from:n": end n frames after Vulkan's guarded first frame finishes (vkFirst >= 2),
        // from frame `from` (check_shell.py vulkan: on a loaded runner with validation on, background lens pipeline compilation held the turn past 40 frames).
        static int vkSettleFrom = -1, vkSettleN = 0, vkSettled = 0;
        if (vkSettleFrom < 0) { vkSettleFrom = 0; if (const char* q = SDL_getenv("PL_VK_SETTLE")) std::sscanf(q, "%d:%d", &vkSettleFrom, &vkSettleN); }
        vkSettled = vkSettleN > 0 && frame >= vkSettleFrom && vkFirst >= 2 ? vkSettled + 1 : 0;
        // 0.111.0 (automatic checks): PL_GUARD_SETTLE="from:n": end once no card program's start-up step is open or waiting for n frames in a row, from frame
        // `from` (pc_tests.ps1 smoke: with an empty driver cache the programs were still being made at frame 30, so the picture was half drawn).
        static int gdSettleFrom = -1, gdSettleN = 0, gdSettled = 0;
        if (gdSettleFrom < 0) { gdSettleFrom = 0; if (const char* q = SDL_getenv("PL_GUARD_SETTLE")) std::sscanf(q, "%d:%d", &gdSettleFrom, &gdSettleN); }
        gdSettled = gdSettleN > 0 && frame >= gdSettleFrom && vkFirst >= 2 && !app::gpuGuardBusy() ? gdSettled + 1 : 0;
        // 0.85.3: the frame counter counts always. It counted only with PL_EXIT_AFTER_FRAMES, so outside tests frame stayed 0 and the Orbit Lab
        // never used its kept picture, which needs frame > 0 (native/docs/hardware/pc_0.85.2.md C3). It stops at its largest value.
        if (frame < std::numeric_limits<int>::max()) ++frame;
        // 0.119.0, for automatic checks: PL_HELPERS_SETTLE=1 keeps the app open past PL_EXIT_AFTER_FRAMES until the GPU helpers' queue is empty (check_shell.py
        // gpuhelper_two: on the software driver the Collider's helper alone takes about 19 s, so 300 frames could end before the last helper had its turn)
        static const bool helpersSettle = SDL_getenv("PL_HELPERS_SETTLE") != nullptr;
        if ((maxFrames && frame >= maxFrames && !(helpersSettle && app::gpuHelperBusy())) || ui::testPresetDone() || (maxSeconds > 0 && SDL_GetTicks() / 1000.0 >= maxSeconds) || (bhSettleN > 0 && bhSettled >= bhSettleN) || (atomSettleN > 0 && atomSettled >= atomSettleN) || (glareRunAt >= 0 && frame >= glareRunAt + glareRunN) || (pcSettleN > 0 && pcSettled >= pcSettleN) || (gdSettleN > 0 && gdSettled >= gdSettleN) || (vkSettleN > 0 && vkSettled >= vkSettleN)) {
            running = false;
            if (screenshot) {                           // 0.59.0: read back from the swapchain's image (RGBA, top row first)
                std::vector<uint8_t> px;
                int sw = 0, sh = 0;
                SDL_Surface* shot = vk.readback(px, sw, sh) ? SDL_CreateSurface(sw, sh, SDL_PIXELFORMAT_ABGR8888) : nullptr;
                if (shot) {
                    for (int y = 0; y < sh; y++) std::memcpy(static_cast<uint8_t*>(shot->pixels) + std::size_t(y) * std::size_t(shot->pitch), px.data() + std::size_t(y) * std::size_t(sw) * 4, std::size_t(sw) * 4);
                    SDL_SaveBMP(shot, screenshot);
                    SDL_DestroySurface(shot);
                } else SDL_Log("PL_SCREENSHOT: no picture (Vulkan: the swapchain could not be read)");
            }
        }
        static const bool bhWhite = SDL_getenv("PL_BH_WHITECOUNT") != nullptr;   // 0.70.0 (checks: the white-outs): every frame's share of pure-white pixels
        if (bhWhite && app.lab == blackhole::kLabIndex && !app.pane) {          // (all three channels 255) in the middle of the picture (60 % of its width
            std::vector<uint8_t> px;                                             // and height: clear of the panels), read back from the swapchain's image
            int sw = 0, sh = 0;
            if (vk.readback(px, sw, sh) && sw > 0 && sh > 0) {
                long n = 0, w = 0;
                for (int y = sh / 5; y < sh - sh / 5; y++)
                    for (int x = sw / 5; x < sw - sw / 5; x++, n++) {
                        const uint8_t* q = px.data() + (std::size_t(y) * std::size_t(sw) + std::size_t(x)) * 4;
                        w += q[0] == 255 && q[1] == 255 && q[2] == 255;
                    }
                std::printf("PLBHWHITE f=%d share=%.4f\n", frame, n ? double(w) / double(n) : 0.0);
            }
        }
        // 0.99.9 (checks: the moving gas's smoothness): every frame's mean of the brightest channel in the middle 60 % and the mean and largest change of a
        // pixel from the frame before, with the gas's clock, the card's white and the glare veils made so far
        static const bool bhLum = SDL_getenv("PL_BH_FRAMELUM") != nullptr;
        if (bhLum && app.lab == blackhole::kLabIndex && !app.pane) {
            static std::vector<uint8_t> prev;
            std::vector<uint8_t> px;
            int sw = 0, sh = 0;
            if (vk.readback(px, sw, sh) && sw > 0 && sh > 0) {
                long n = 0;
                double sum = 0, dsum = 0;
                int dmax = 0;
                const bool have = prev.size() == px.size();
                for (int y = sh / 5; y < sh - sh / 5; y++)
                    for (int x = sw / 5; x < sw - sw / 5; x++, n++) {
                        const std::size_t at = (std::size_t(y) * std::size_t(sw) + std::size_t(x)) * 4;
                        sum += std::max(px[at], std::max(px[at + 1], px[at + 2]));
                        if (have) {
                            int d = 0;
                            for (int k = 0; k < 3; k++) d = std::max(d, std::abs(int(px[at + std::size_t(k)]) - int(prev[at + std::size_t(k)])));
                            dsum += d;
                            dmax = std::max(dmax, d);
                        }
                    }
                std::printf("PLBHLUM f=%d mean=%.3f dmean=%.4f dmax=%d gasT=%.6f white=%.6g glares=%ld\n", frame, n ? sum / double(n) : 0.0, n && have ? dsum / double(n) : -1.0, dmax,
                            app.blackholeView.gasT, renderer.skyStats().white, renderer.glareStats().made);
                prev = std::move(px);
            }
        }
        // 0.63.1: the frame thread's own work: its waits for the card (the swapchain image's fence, the acquire, batches waited for) counted apart
        const double workMs = std::max(0.0, static_cast<double>(SDL_GetPerformanceCounter() - now) * 1000.0 / SDL_GetPerformanceFrequency() - app::frameCostPeek().waitMs());
        app.stats.add(frameDt * 1000.0, workMs);
        if (SDL_getenv("PL_TIMESTAT") && app.lab==collider::kLabIndex && !app.pane)
            std::printf("PLCOFRAME f=%d panes=%d gpu=%d frame=%.3f work=%.3f\n",frame,app.colliderView.panes.count,int(app.colliderView.onCard),frameDt*1000.,workMs);
        static const bool bhMs = SDL_getenv("PL_BH_FRAMETIME") != nullptr;   // 0.62.0 (measuring, both APIs): the frame's time and the sky pass's time on the card
        if (bhMs && app.lab == blackhole::kLabIndex && !app.pane) std::printf("PLBHMS f=%d frame=%.2f sky=%.3f scale=%.3f\n", frame, frameDt * 1000.0, renderer.skyStats().fullMs, renderer.skyStats().scale);
        app.live.frame(isLive, frameDt * 1000.0);
        {
            vk.present();
            if (vkFirst == 1 && vk.ok()) { app::gpuVulkanGuard().end("first frame", "shown"); app::gpuVulkanGuard().finished(true); vkFirst = 2; }
            if (!vk.ok() && vkFirst != 3) {             // a call failed after the start (the device lost, say): kept (the next start says so: noVulkan)
                app::gpuVulkanGuard().failed(vkFirst == 1 ? "first frame" : "a frame", "a Vulkan call failed (the log has it)");
                vkFirst = 3;
                ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);
            }
        }
        {   // 0.124.0: the frame's one record for the benchmark, after its present, every part from this same frame (0.63.1-0.123.0 paired a frame's time with the
            // frame before's costs). The frame runs from the last record to this one; the costs are those added since then (app/frame_cost.h).
            static Uint64 recLast = 0;
            const Uint64 recNow = SDL_GetPerformanceCounter();
            const app::FrameCost fc = app::frameCostTake();
            using K = app::FrameCostKind;
            app::FrameRecord rec;
            rec.frameId = ui::benchmarkFrameId();
            rec.totalMs = recLast ? static_cast<double>(recNow - recLast) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()) : frameDt * 1000.0;
            recLast = recNow;
            rec.cpuWorkMs = workMs;
            rec.cardWaitMs = fc.get(K::CardWait); rec.acquireMs = fc.get(K::Acquire); rec.presentMs = fc.get(K::Present);
            rec.pipelineMs = fc.get(K::Pipeline); rec.pipelines = fc.count(K::Pipeline); rec.readbackMs = fc.get(K::Readback); rec.readbacks = fc.count(K::Readback);
            rec.swapchainMs = fc.get(K::Swapchain); rec.swapchains = fc.count(K::Swapchain); rec.workerWaitMs = fc.get(K::WorkerWait); rec.workerWaits = fc.count(K::WorkerWait);
            rec.deferred = fc.count(K::GuardDeferred); rec.beforeMs = fc.get(K::BenchStep);
            rec.eventsMs = fc.get(K::Events); rec.bookMs = fc.get(K::Bookkeeping); rec.settingsMs = fc.get(K::Settings);
            const double bk0 = app::frameCostNowMs();
            ui::benchmarkFrameRecorded(app, rec);      // (its own time counted as the next record's bookkeeping: it lies in that record's span)
            app::frameCostAdd(app::FrameCostKind::Bookkeeping, app::frameCostNowMs() - bk0);
        }
        if (app.startupMs < 0)      // 0.56.1: the start-up time for the benchmark report (to the first finished picture)
            app.startupMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_appStart).count();
        static const double paceMs = SDL_getenv("PL_FRAME_MS") ? std::atof(SDL_getenv("PL_FRAME_MS")) : 0;   // 0.55.5 (automatic checks, measuring): a frame takes at
        if (paceMs > 0) {                                                                                       // least this long, as with VSync on a real screen
            const double usedMs = static_cast<double>(SDL_GetPerformanceCounter() - now) * 1000.0 / SDL_GetPerformanceFrequency();
            if (usedMs < paceMs) SDL_Delay(static_cast<Uint32>(paceMs - usedMs));
        }
        {   const double sv0 = app::frameCostNowMs();
            ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0);
            app::frameCostAdd(app::FrameCostKind::Settings, app::frameCostNowMs() - sv0); }
        if (app.vsync != vsyncOn) { vsyncOn = app.vsync; vk.setVsync(vsyncOn); }
    };

    live.draw = [&] { runFrame(true); };
    SDL_AddEventWatch(onLiveExpose, &live);
    while (running) runFrame(false);
    if (g_orbitKeep.kept + g_orbitKeep.drawn > 0) std::printf("PLORBITKEEP kept=%ld drawn=%ld\n", g_orbitKeep.kept, g_orbitKeep.drawn);   // 0.67.0 (checks): the Orbit Lab's frames kept and drawn
    SDL_RemoveEventWatch(onLiveExpose, &live);
    ui::saveSettingsWhenChanged(app, SDL_GetTicks() / 1000.0, true);   // 0.21: a change in the last quarter second before closing was lost (seen in molecule_pictures on a fast run)
    ui::logFontAtlas();                              // PL_LOG_ATLAS=1 (stage 5j memory check): once, at the end
    {   // PL_LOG_SHELL: what the new UI drew (text sizes, rectangles), for the automatic checks
        int w = 0, h = 0;
        SDL_GetWindowSize(window, &w, &h);
        ui::shellReport(w, h, scale, ui::look().textScale);
    }
    if (SDL_getenv("PL_LIVE_REPORT"))
        std::printf("Live frames: %ld in %d drags, worst gap %.1f ms, lead-in %.1f ms, biggest physics step %.4f s\n", app.live.frames, app.live.drags, app.live.worstGapMs, app.live.leadInMs, maxPhysicsDt);
    if (SDL_getenv("PL_LOG_DRAWKINDS")) std::printf("PLDRAWKINDS %s\n", renderer.drawKindsText().c_str());   // 0.60.0 (checks: which drawing calls this run made)

    app::gpuHelperStop();                               // 0.68.0: no more helpers (a worker waiting for one goes on, and is then stopped)
    app::gpuGuardEndAll();                              //   nor for the guards' turn (a frame guard may hold it while the app ends)
    if (SDL_getenv("PL_VK_VALIDATION")) std::printf("PLVK validation errors=%d warnings=%d\n", vk.validationErrors(), vk.validationWarnings());
    renderer.useVulkan(nullptr);                        // 0.60.0 (its Vulkan objects go with the backend)
    vk.shutdown();                                      // (Dear ImGui's Vulkan backend too)
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    atom::setOutlineCompute(nullptr);
    app.blackholeView.stopWork();                    // 0.55.6: its worker may read the card's memory, which the renderer frees
    app::gpuGuard().closing();
    app::gpuSliceGuard().closing(); app::gpuJumpGuard().closing();   // 0.57.0
    app::gpuMolCloudGuard().closing();                               // 0.57.1
    app::gpuVulkanGuard().closing();                 // 0.59.0
    for (const auto& [name, g] : app::vulkanCardGuards()) g->closing();   // 0.63.1: all ten (0.62.0 and 0.63.0 closed only the lens:
                                                     // the outline's, groups', rocks' and cloud's markers of a step still open stayed after a normal end)
    app::gpuSkyGuard().closing();                    // 0.56.0                       // 0.55.7: the app ends normally: a marker of a step still open (the path not finished) is removed
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
