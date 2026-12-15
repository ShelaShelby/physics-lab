#include "ui/benchmark.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "app/bench.h"
#include "app/bench_json.h"
#include "app/bench_scenes.h"
#include "app/frame_cost.h"
#include "app/gpu_guard.h"
#include "app/gpu_timer.h"
#include "app/shell.h"
#include "app/shot.h"
#include "atom/atom_core.h"
#include "atom/atom_presets.h"
#include "blackhole/scene_presets.h"
#include "collider/lab.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "molecule/molecule.h"
#include "orbit/lines_check.h"
#include "orbit/sun_photo.h"
#include "orbit/sunspots.h"
#include "orbit/units.h"
#include "render/renderer2d.h"
#include "render/vk_backend.h"
#include "ui/celestial_panel.h"
#include "ui/changelog.h"
#include "ui/collider_discovery.h"
#include "ui/collider_runner.h"
#include "ui/data_panel.h"
#include "ui/journey_dates.h"
#include "ui/lab_presets.h"
#include "ui/look.h"
#include "ui/orbit_actions.h"
#include "ui/shell.h"
#include "ui/shell_test.h"
#include "ui/shot.h"
#include "ui/style_draw.h"
#include "ui/sysinfo.h"

namespace ui {

namespace {
// 0.68.1 (test switch): PL_BENCH_CAP seconds instead of the app's 15 s, for a software renderer that fills the clouds in more than 15 s
double responseCapS() { static const double v = SDL_getenv("PL_BENCH_CAP") ? std::atof(SDL_getenv("PL_BENCH_CAP")) : app::kBenchResponseCapS; return v; }
constexpr double kPi = 3.14159265358979323846;
const app::BenchSceneText& sceneText(int i) { return app::benchSceneTexts()[std::size_t(i)]; }
const app::BenchWaitText& waitText(int i) { return app::benchWaitTexts()[std::size_t(i)]; }
const app::BenchIdleText& idleText(int i) { return app::benchIdleTexts()[std::size_t(i)]; }
double envNum(const char* name, double def) { const char* v = SDL_getenv(name); return v ? std::atof(v) : def; }
bool envHas(const char* name) { return SDL_getenv(name) != nullptr; }
bool isBh(int idx) { return sceneText(idx).preset.rfind("bh:", 0) == 0; }
double ticksMs(Uint64 from) { return static_cast<double>(SDL_GetPerformanceCounter() - from) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); }

SDL_Window* g_window = nullptr;                  // (the window and the Vulkan backend: benchmarkUse)
render::VkBackend* g_vk = nullptr;
long long g_frameId = 0;                         // 0.124.0: the frames since the start (FrameRecord::frameId; the GPU timestamps' name)

// ui.window_resize_kerr: the window as it was at the scene's start, put back after (also when the run stops)
struct ResizeKeep { bool on = false, maxed = false; int w0 = 0, h0 = 0, nw = 0, nh = 0, x = 0, y = 0, minW = 0, minH = 0, steps = 0; std::string note; };
ResizeKeep g_resize;
void resizeBegin(std::string& line) {
    g_resize = ResizeKeep();
    if (!g_window) { line = "the window could not be resized (no window)"; return; }
    const SDL_WindowFlags fl = SDL_GetWindowFlags(g_window);
    if (fl & SDL_WINDOW_FULLSCREEN) { line = "full screen: the window is not resized (leave full screen to run this scene)"; return; }
    ResizeKeep& r = g_resize;
    SDL_GetWindowSize(g_window, &r.w0, &r.h0);
    r.maxed = (fl & SDL_WINDOW_MAXIMIZED) != 0;
    if (r.maxed) { SDL_RestoreWindow(g_window); SDL_SyncWindow(g_window); }
    SDL_GetWindowSize(g_window, &r.nw, &r.nh);
    SDL_GetWindowPosition(g_window, &r.x, &r.y);
    SDL_GetWindowMinimumSize(g_window, &r.minW, &r.minH);
    if (r.minW <= 0) r.minW = 640;
    if (r.minH <= 0) r.minH = 400;
    r.on = true;
    char b[200];
    std::snprintf(b, sizeof b, "the window from %d x %d (%s) down to %d x %d and back, a new size every 4 frames", r.w0, r.h0, r.maxed ? "maximised" : "normal", r.minW, r.minH);
    line = b;
}
void resizeStep(double phase) {                          // phase 0..1 over one trip down and back
    ResizeKeep& r = g_resize;
    if (!r.on || !g_window) return;
    const double t = 1 - std::fabs(1 - 2 * (phase - std::floor(phase)));   // 0 at the start size, 1 at the smallest
    const int w = static_cast<int>(std::lround(r.w0 + (r.minW - r.w0) * t)), h = static_cast<int>(std::lround(r.h0 + (r.minH - r.h0) * t));
    SDL_SetWindowSize(g_window, w, h);
    r.steps++;
}
void resizeEnd() {
    ResizeKeep& r = g_resize;
    if (!r.on || !g_window) return;
    r.on = false;
    SDL_SetWindowSize(g_window, r.nw, r.nh);
    SDL_SetWindowPosition(g_window, r.x, r.y);
    if (r.maxed) SDL_MaximizeWindow(g_window);
    SDL_SyncWindow(g_window);
    int w = 0, h = 0;
    SDL_GetWindowSize(g_window, &w, &h);
    char b[200];
    std::snprintf(b, sizeof b, "%d new sizes; the window put back to %d x %d (%s at the start: %d x %d)", r.steps, w, h, w == r.w0 && h == r.h0 ? "exactly as" : "NOT as", r.w0, r.h0);
    r.note = b;
    std::printf("PLBENCH-RESIZE %s\n", b);
}

// Is the card's timer believable on this PC? 0.124.0: a known load (a device buffer filled again and again, render/vk_backend.h benchLoad) timed by the
// timestamps and by a clock; three runs, the middle one judged (about 30 ms in all; 0.63.0-0.123.0 drew whole pictures for about a second).
app::GpuVerdict checkGpuTimer() {
    app::GpuVerdict v;
    if (!g_vk) { v.why = "no Vulkan"; return v; }
    std::vector<double> qs, ws;
    for (int rep = 0; rep < 3; rep++) {
        double gq = -1, gw = -1;
        if (!g_vk->benchLoad(gq, gw)) { v.why = "the timestamps gave no result for the known load"; return v; }
        qs.push_back(gq); ws.push_back(gw);
    }
    std::sort(qs.begin(), qs.end()); std::sort(ws.begin(), ws.end());
    return app::judgeGpuTimer(qs[1], ws[1]);
}

struct RunItem { int scene = 0, repeat = 0; };   // a scene of the run and which repeat it is
}  // namespace

// everything the benchmark must give back, and what it gathers
struct BenchState {
    enum class Stage { Closed, Ask, Running, Done } stage = Stage::Closed;
    std::unique_ptr<app::BenchRun> run;
    // ---- the choices of the Ask window ----
    int profile = static_cast<int>(app::BenchProfile::Standard);
    int labFilter = -1;                       // -1 every lab, else an index into app::benchLabs()
    int repeats = 1;
    // ---- the user's state, put back at the end (or when cancelled) ----
    int lab = 0, pane = 0, learnBack = -1;
    bool paused = false, vsync = true;
    int learn = 0, atomLearn = 0, molLearn = 0, bhLearn = 0, coLearn = 0;
    std::string learnJump, atomLearnJump, molLearnJump, bhLearnJump, coLearnJump;
    blackhole::Settings blackhole;
    collider::Settings collider;              // 0.124.0: the Collider Lab's settings and its event, put back too
    std::unique_ptr<collider::State> colliderState;
    bool showSettings = false, showAbout = false, showHistory = false;
    std::unique_ptr<orbit::SolarSystem> sys;
    std::unique_ptr<orbit::OrbitView> view;
    std::unique_ptr<atom::AtomLab> atom;
    std::unique_ptr<atom::AtomView> atomView;
    std::unique_ptr<molecule::MoleculeLab> molecule;
    std::unique_ptr<app::Prefs> prefs;
    std::shared_ptr<DataBenchKeep> data;
    orbit::ViewSettings set;
    Journey journey;
    double tempK = 293.15;
    std::string dateNote;
    char dateText[16] = "", timeText[8] = "";
    // ---- results ----
    app::BenchEnv env;
    std::vector<app::BenchScene> results;
    std::vector<app::BenchResponse> responses;
    std::vector<app::BenchIdle> idle;
    std::string text, summary, note, jsonPath, folder;
    bool noteFailed = false;
    // the Compare tab: the run saved before this one in the same folder
    bool havePrev = false;
    std::string prevPath, prevWhy;
    std::vector<app::BenchDelta> deltas;
    // ---- per scene of the run (index into list) ----
    std::vector<RunItem> list;
    std::vector<std::string> lines, paths, picsBy;
    std::vector<long> pics;                   // new pictures while counted (-1: every frame is one)
    std::vector<double> picsS, lag, ramMB, vramMB;
    std::vector<std::vector<std::string>> notes;
    double bhViewKey[6] = {0, 0, 0, 0, 0, 0};
    long picLast = -1;
    blackhole::CameraMotion bhCam;            // the Black Hole Lab's drag and glide, wheel steps (the app's own is stopped while the benchmark runs)
    int dollyDir = 1;
    double nextPress = 0;                     // the scene's clock of the next wheel notch or Emit / Absorb press
    int presses = 0, jumpsStarted = 0;
    bool pressPending = false;
    long resizeAllocs = -1;                   // ui.window_resize_kerr: the image memory allocations when its counted time began (Renderer2D::lensImageAllocs)
    int resizeRun = -1;
    Uint64 dollyT = 0;
    std::string dataText;
    int sceneFrame = 0, measFrame = -1;       // frames since the scene was set up; counted frames so far (-1: still warming up)
    double lastU = 0, sceneT0 = 0;            // the scene's clock (s since its set-up, by the records' totals)
    double warm = app::kBenchWarmupS, measure = app::kBenchMeasureS;
    int holdScene = -1; double holdS = 0;     // the warm-up held for an undecided card program
    double peakMB = -1;
    render::Renderer2D* R = nullptr;
    bool gpuOn = false, gpuChecked = false;
    app::GpuVerdict gpuCheck;
    std::vector<render::VkBackend::BenchGpuFrame> gpuIn;
    std::vector<double> bhSky, bhGlare;
    // the benchmark's own start, part by part (the report's header)
    double startT0 = -1, beginMs = -1, checkMs = -1, setupMs = -1, toSceneMs = -1;
    int prepFrames = 0;
    bool cancelled = false;
    // ---- after the scenes: the waits, then the labs left alone ----
    int phase = 0;                            // 0 scenes, 1 waits, 2 rest
    std::vector<int> waits, rests;            // the waits and the rests of this run (indexes into the lists), the repeats included
    int wAt = 0, wTry = 0, wStage = 0;        // the wait, its try, and its stage: 0 prepare, 1 settling, 4 act, 2 acted (waiting for the finished picture), 3 pause
    bool wPorkSaid = false, wWarm = false;
    double wStageS = 0, wWorst = 0;
    Uint64 wT0 = 0;
    int wFrames = 0;
    int rAt = 0, rStage = 0;                  // the rest and its stage: 0 prepare, 1 settling, 2 counting
    double rStageS = 0, rCpu0 = 0, rGpuSum = 0;
    Uint64 rT0 = 0;
    long rRedraw0 = 0;
    int rGpuN = 0;
    app::BenchIdle rNow;
    int doneTab = 0;
};

namespace {

BenchState& st(AppState& app) {
    if (!app.bench) app.bench = std::make_shared<BenchState>();
    return *app.bench;
}

app::BenchProfile profileOf(const BenchState& b) { return static_cast<app::BenchProfile>(b.profile); }
std::string labFilterOf(const BenchState& b) { return b.labFilter >= 0 && b.labFilter < int(app::benchLabs().size()) ? app::benchLabs()[std::size_t(b.labFilter)] : std::string(); }

// PL_BENCH_ONLY="atom.og_slice_cut_drag,wait.switch_atom_to_mol" (the checks and development): only those ids, whatever the profile
bool onlyHas(const std::string& id) {
    const char* only = SDL_getenv("PL_BENCH_ONLY");
    return !only || ("," + std::string(only) + ",").find("," + id + ",") != std::string::npos;
}

// ---- the scenes' set-up and their frames (0.124.0: from the labs' named set-ups, ui/lab_presets.h) ----
void setupScene(AppState& app, BenchState& b, int idx, std::string& line) {
    const app::BenchSceneText& t = sceneText(idx);
    labPresetSetup(app, t.preset);
    b.bhCam = blackhole::CameraMotion();
    b.nextPress = 0; b.presses = b.jumpsStarted = 0; b.pressPending = false; b.dollyDir = 1;
    if (t.preset.rfind("collider_", 0) == 0) {           // the first event made, so the line names the scene's process and its tracks
        collider::collide(app.collider, app.colliderState); collider::endFlight(app.colliderState); collider::refresh(app.collider, app.colliderState);
    }
    line = labPresetLine(app, t.preset);
    if (t.id == "atom.og_slice_cut_drag") app.atom.setParam("outline", std::string("On"));   // the 90 % outline with the Slice's dots
    else if (t.id == "ui.settings_over_kerr") app.showSettings = true;
    else if (t.id == "ui.window_resize_kerr") resizeBegin(line);
    else if (t.id == "ui.data_plot_nuclides") { b.dataText = "Data panel over the Atom Lab: " + dataBenchShow(app); line = b.dataText + "; " + line; }
}

// the scene's frame: what moves (u: s since its set-up by the frames' own times; dt: the step since the last frame)
void frameScene(AppState& app, BenchState& b, int idx, double u, double dt) {
    app.benchSceneFrames++;                              // 0.85.2: a scene moved this frame (main.cpp: not a frame at rest)
    const app::BenchSceneText& t = sceneText(idx);
    const double warm = b.warm;
    if (t.preset.rfind("bh:", 0) != 0) {                 // every lab but the Black Hole Lab: the preset's own movement
        labPresetFrame(app, t.preset, u, dt, b.sceneFrame, b.measFrame);
        if (t.id == "atom.ra_jump_emit_cycle") {         // Emit and Absorb pressed in turn every 0.5 s; a flight still going is ended first
            atom::AtomLab& L = app.atom;
            if (u >= b.nextPress) {
                b.nextPress += 0.5;
                b.pressPending = true;
                if (L.s.photon) L.s.photon.reset();
                if (L.s.trans) L.s.trans->t = L.s.trans->dur;   // it lands in the next step
            }
            if (b.pressPending && !L.s.trans && !L.s.photon) {
                if (b.presses % 2 == 0) L.emit(); else L.absorb();   // as the buttons atom.emit and atom.absorb
                if (L.s.photon && L.s.photon->kind == "absorb") L.s.photon->t = L.s.photon->dur;   // the absorbed photon lands at once: its jump starts in the next step
                if (L.s.trans || L.s.photon) b.jumpsStarted++;
                b.presses++;
                b.pressPending = false;
                if (b.run->scene() < int(b.notes.size()))
                    b.notes[std::size_t(b.run->scene())] = {"Emit and Absorb: " + std::to_string(b.presses) + " presses, " + std::to_string(b.jumpsStarted) + " jumps started"};
            }
        }
        return;
    }
    blackhole::Settings& s = app.blackhole;
    blackhole::CameraMotion& c = b.bhCam;
    const double m = u - warm;
    if (t.id == "bh.kerr_spin_orbit" || t.id == "bh.kerr_equations_ink") {
        // dragged round 2 rad a second and through the disc's plane for 0.6 s, then let go to glide 0.6 s (kerr_spin_orbit: down onto the surface first)
        const int stroke = static_cast<int>(std::max(0.0, u) / 1.2);
        if (u - 1.2 * stroke < 0.6) {
            if (!c.pressed) blackhole::grab(c);
            const bool downFirst = t.id == "bh.kerr_spin_orbit";
            blackhole::dragTurn(s, c, 200 * dt, ((stroke % 2 == 0) != downFirst ? -35.0 : 35.0) * dt);
        } else if (c.pressed) blackhole::release(c, false);
        blackhole::cameraTick(s, c, dt, false);
    } else if (t.id == "bh.kerr_horizon_360") {
        blackhole::turn(s, 0.15 * dt, 0.0);              // turning 0.15 rad a second round the axis
    } else if (t.id == "bh.kerr_dolly_radii") {          // the wheel a notch every 0.06 s, in eased steps from the farthest to the closest and back
        if (u >= b.nextPress) {
            b.nextPress += 0.06;
            const double target = c.zoomOn ? c.zoomTo : s.dist;
            if (b.dollyDir > 0 && target <= blackhole::kDistMin * 1.0000001) b.dollyDir = -1;
            else if (b.dollyDir < 0 && target >= blackhole::kDistMax * 0.9999999) b.dollyDir = 1;
            blackhole::stepDistance(s, c, b.dollyDir, false);
        }
        blackhole::cameraTick(s, c, dt, false);
    } else if (t.id == "bh.kerr_all_light") {            // turning, and tilting through the disc's plane and back
        blackhole::turn(s, 0.3 * dt, 0.0);
        s.pitch = kPi / 2 + 12 * kPi / 180 * std::sin(1.3 * std::max(0.0, m));
        blackhole::keepOutsideDisc(s);                   // 0.94.1: the camera stays outside the disc's thickness
    } else if (t.id == "ui.settings_over_kerr") {
        blackhole::turn(s, 0.15 * dt, 0.0);
        if (ImGuiWindow* w = ImGui::FindWindowByName("###settings")) ImGui::SetScrollY(w, static_cast<float>((0.5 - 0.5 * std::cos(2 * kPi * u / 2.6)) * w->ScrollMax.y));
    } else if (t.id == "ui.window_resize_kerr") {
        blackhole::turn(s, 0.15 * dt, 0.0);
        if (b.sceneFrame % 4 == 0) resizeStep(u / 2.6);   // down to the smallest window and back every 2.6 s
    }
}

// new pictures: a counter that goes up with each new picture, for the scenes whose picture can be older than the frame; -1: every frame draws one
long pictureCounter(AppState& app, const render::Renderer2D& R, int idx) {
    if (!isBh(idx)) return -1;
    const blackhole::ViewStats& s = app.blackholeView.stats();
    return s.skyCard ? R.skyStats().draws : static_cast<long>(s.picture);   // the card's sky and disc, else the worker's finished pictures
}

std::string scenePath(AppState& app, int idx) { return labPresetPath(app, sceneText(idx).preset, g_vk != nullptr); }

// ---- the waits. Each is done its tries: prepare (the state before), wait until its picture is finished, act, then time until the lab's picture is
// finished again (benchLabFinished), at the end of the frame that draws it ----
int moleculeIndex(const char* id) {
    for (int i = 0; i < molecule::count(); i++) if (molecule::get(i).id == id) return i;
    return 0;
}
constexpr int64_t kSpotDayMs = 1715299200000LL;   // 10 May 2024 00:00 UTC (ui/lab_presets.h kPresetSpotDayMs)

void waitPrepare(AppState& app, int w, int t) {
    const std::string id = waitText(w).id;
    atom::AtomLab& L = app.atom;
    static const char* const mols[4] = {"H2O", "C6H6", "CH3OH", "C2H4"};
    if (id.rfind("wait.switch_", 0) == 0) {              // every lab at the settings a first start opens with (the Most realistic list), then the lab to leave
        labsToRealistic(app);
        app.lab = id == "wait.switch_orbit_to_atom" ? 0 : id == "wait.switch_atom_to_mol" ? 1 : id == "wait.switch_mol_to_bh" ? molecule::kLabIndex
                : id == "wait.switch_bh_to_collider" ? blackhole::kLabIndex : collider::kLabIndex;
        if (app.lab == collider::kLabIndex) { app.visited[collider::kLabIndex] = true; collider::refresh(app.collider, app.colliderState); }
    } else if (id == "wait.atom_c_to_og_ultra") {
        labsToDefaults(app);
        app.lab = 1;
        L.p = atom::AtomParams::appDefaults(); L.p.elec = "All"; L.p.cdens = "Ultra"; L.p.view = "Cloud 3D";
        L.setParam("Z", 6.0); L.restart(); L.hold = true;
    } else if (id == "wait.mol_switch_density" || id == "wait.mol_deform_switch") {
        labsToDefaults(app);
        app.lab = molecule::kLabIndex;
        app.molecule.setStyle(molecule::Style::Realistic); app.molecule.set.realDots = molecule::kRealDots[3]; app.molecule.set.realShow = 0;
        app.molecule.set.realDeform = id == "wait.mol_deform_switch";   // 0.129.0
        app.molecule.choose(moleculeIndex(mols[t % 3]));
    } else if (id.rfind("wait.bh_", 0) == 0) {
        labsToDefaults(app);
        app.lab = blackhole::kLabIndex;
        blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
        if (id == "wait.bh_spin_distance_jump") { blackhole::setSpin(app.blackhole, 0.5); blackhole::setDistance(app.blackhole, 20); }
        else {
            blackhole::setSpin(app.blackhole, 0.9); blackhole::setDistance(app.blackhole, 20); app.blackhole.pitch = 80 * kPi / 180;
            if (id == "wait.bh_radii_recompute") { app.blackhole.discRetro = true; app.blackhole.showRadii = true; }
        }
    } else if (id == "wait.orbit_sunspot_load" || id == "wait.orbit_sun_photo_cache") {   // the Sun's close view on 10 May 2024, the table (or the photo in memory) dropped
        labsToDefaults(app);
        app.lab = 0;
        jumpToDate(app, kSpotDayMs);
        app.set = orbit::ViewSettings(); app.set.view3D = true;
        app.view = orbit::OrbitView();
        app.paused = true;
        if (id == "wait.orbit_sunspot_load") { orbit::SunPhotoSource::get().hold(true); orbit::sunspotTableReset(); }
        else { orbit::SunPhotoSource& ps = orbit::SunPhotoSource::get(); ps.hold(false); ps.dropMemory(); }
    } else if (id == "wait.orbit_porkchop_solve") {      // the transfer planner open, its first grid made
        labsToDefaults(app);
        app.lab = 0;
        app.paused = true;
        dataBenchOpenTool(app, "cm:transfer");
        celestialBenchPorkchop(app, 0);
    } else if (id.rfind("wait.collider_", 0) == 0) {     // the Collider Lab at Z0 with Discovery Mode open
        labsToDefaults(app);
        app.lab = collider::kLabIndex;
        app.visited[collider::kLabIndex] = true;
        collider::refresh(app.collider, app.colliderState);
        colliderDiscoverySetOpen(true);
    } else if (id == "wait.orbit_far_date_nbody") {
        labsToDefaults(app);
        app.lab = 0;
        app.set = orbit::ViewSettings(); app.set.realPlanets = true;
        app.paused = true;
    }
}

void waitAct(AppState& app, int w, int t) {
    const std::string id = waitText(w).id;
    static const char* const mols[4] = {"H2O", "C6H6", "CH3OH", "C2H4"};
    if (id == "wait.switch_orbit_to_atom") app.lab = 1;
    else if (id == "wait.switch_atom_to_mol") app.lab = molecule::kLabIndex;
    else if (id == "wait.switch_mol_to_bh") app.lab = blackhole::kLabIndex;
    else if (id == "wait.switch_bh_to_collider") { app.lab = collider::kLabIndex; app.visited[collider::kLabIndex] = true; }
    else if (id == "wait.switch_collider_to_orbit") app.lab = 0;
    else if (id == "wait.atom_c_to_og_ultra") app.atom.setParam("Z", double(atom::heaviestAll()));
    else if (id == "wait.mol_switch_density" || id == "wait.mol_deform_switch") app.molecule.choose(moleculeIndex(mols[t % 3 + 1]));
    else if (id == "wait.bh_spin_distance_jump") { blackhole::setSpin(app.blackhole, 0.8 + 0.05 * t); blackhole::setDistance(app.blackhole, 15 + 3 * t); }
    else if (id == "wait.bh_tilt_sharp") blackhole::turn(app.blackhole, 0.1, 0.1);   // (each try starts from waitPrepare)
    else if (id == "wait.bh_radii_recompute") blackhole::setSpin(app.blackhole, 0.95 - 0.02 * t);   // a new spin each try: new radii and a new table
    else if (id == "wait.orbit_sunspot_load" || id == "wait.orbit_sun_photo_cache") {
        app.view.select({orbit::Selection::Star}, true); app.view.ox = app.view.oy = 0; setZoom(app, kPresetSunZoom);
    }
    else if (id == "wait.orbit_porkchop_solve") celestialBenchPorkchop(app, 40.0 * (t + 1) / 900.0);   // the departure window 40 days on for each try
    else if (id == "wait.collider_discovery_burst") colliderDiscoveryBenchStart(app);       // the 10,000-event Z0 burst
    else if (id == "wait.collider_isr_scan") colliderDiscoveryBenchScanIsr(app);
    else if (id == "wait.collider_spread_scan") colliderDiscoveryBenchScanSpread(app);
    else if (id == "wait.orbit_far_date_nbody") {
        static const int64_t dates[3] = {-3773779200000LL, 3944678400000LL, -5201798400000LL};   // 1850-06-01, 2095-01-01, 1805-03-01 (00:00 UTC)
        jumpToDate(app, dates[t % 3], true);             // (as the Go button: a far date walked on a worker)
    }
}

void restPrepare(AppState& app, int r) {
    const app::BenchIdleText& t = idleText(r);
    labsToDefaults(app);
    if (t.id == "idle.orbit_paused") { app.lab = 0; app.paused = true; }
    else if (t.id == "idle.atom_still") app.lab = 1;
    else if (t.id == "idle.molecule_still") app.lab = molecule::kLabIndex;
    else if (t.id == "idle.collider_still") { app.lab = collider::kLabIndex; app.visited[collider::kLabIndex] = true; collider::refresh(app.collider, app.colliderState); }
    else {
        app.lab = blackhole::kLabIndex;
        bool ok = false;
        app.blackhole = blackhole::scenePreset(t.id == "idle.bh_static_spin" ? "static_spin" : "live_gas", ok);
    }
    app.vsync = true;                                    // as the user has it
}

const char* whyNot(const AppState& app) {
    if (app.pane) return "Learn is open: close it first.";
    if (app.journey.active) return "A Journey is running: stop it first.";
    if (app.shot.requested) return "A picture is being saved: wait a moment.";
    if (app.bench && app.bench->stage == BenchState::Stage::Running) return "The benchmark is already running.";
    return nullptr;
}

void restore(AppState& app, BenchState& b) {
    if (app.journey.active) { app.journey.active = false; app.view.journey = false; app.view.caption.clear(); }
    app.sys = *b.sys; app.view = *b.view; app.atom = *b.atom; app.atomView = *b.atomView; app.molecule = *b.molecule;
    app.set = b.set; app.journey = b.journey; app.tempK = b.tempK;
    app.lab = b.lab; app.pane = b.pane; app.learnBack = b.learnBack; app.paused = b.paused; app.vsync = b.vsync;
    app.learn = b.learn; app.atomLearn = b.atomLearn; app.molLearn = b.molLearn; app.bhLearn = b.bhLearn; app.coLearn = b.coLearn;
    app.learnJump = b.learnJump; app.atomLearnJump = b.atomLearnJump; app.molLearnJump = b.molLearnJump; app.bhLearnJump = b.bhLearnJump; app.coLearnJump = b.coLearnJump;
    app.blackhole = b.blackhole;
    app.collider = b.collider;                           // 0.124.0: the Collider Lab too (0.104.0-0.123.0 left the benchmark's event and settings)
    if (b.colliderState) app.colliderState = *b.colliderState;
    colliderDiscoverySetOpen(false);
    app.showSettings = b.showSettings; app.showAbout = b.showAbout; app.showHistory = b.showHistory;
    app.prefs = *b.prefs;
    dataBenchRestore(b.data);
    celestialBenchRestore();
    orbit::SunPhotoSource::get().hold(false);
    app.dateNote = b.dateNote;
    std::snprintf(app.dateText, sizeof app.dateText, "%s", b.dateText); std::snprintf(app.timeText, sizeof app.timeText, "%s", b.timeText);
    b.sys.reset(); b.view.reset(); b.atom.reset(); b.atomView.reset(); b.molecule.reset(); b.prefs.reset(); b.data.reset(); b.colliderState.reset();
    app.benchRunning = false;
}

std::string whenText(SDL_DateTime& dt) {
    char b[64];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    return b;
}

// (the checks: what the benchmark must give back, as one line: the lab, the pages and panels, every lab's settings)
std::string stateLine(AppState& app) {
    std::map<std::string, std::string> bh, co;
    blackhole::saveSettings(app.blackhole, bh);
    collider::saveSettings(app.collider, co);
    std::string t = "lab=" + std::to_string(app.lab) + " pane=" + std::to_string(app.pane) + " settings=" + std::to_string(app.showSettings) + " about=" + std::to_string(app.showAbout) +
                    " learn=" + std::to_string(app.learn) + "," + std::to_string(app.atomLearn) + "," + std::to_string(app.molLearn) + "," + std::to_string(app.bhLearn) + "," + std::to_string(app.coLearn) +
                    " data=" + std::to_string(dataOpen()) + " panels=" + app.prefs.shellPanels + " vsync=" + std::to_string(app.vsync) + " paused=" + std::to_string(app.paused) +
                    " mol=" + molecule::saveSettings(app.molecule.set) + " vib=" + std::to_string(app.molecule.vibMode) +
                    " atom=" + atom::presetShortText(app.atom) + "," + app.atom.p.elec + "," + app.atom.p.cdens + " journey=" + std::to_string(app.journey.active) +
                    " orbit=" + std::to_string(app.set.view3D) + "," + std::to_string(app.set.zoom) + "," + std::to_string(app.set.realPlanets) + "," + std::to_string(int(app.set.sky)) + "," + std::to_string(app.view.sel.kind) + " bh=";
    for (const auto& kv : bh) t += kv.first + ":" + kv.second + ";";
    t += " collider=";
    for (const auto& kv : co) t += kv.first + ":" + kv.second + ";";
    t += "event:" + std::to_string(app.colliderState.event.parts.size()) + "," + collider::channelName(app.colliderState.event.channel);
    return t;
}

void begin(AppState& app) {
    BenchState& b = st(app);
    const double t0 = app::frameCostNowMs();
    b.startT0 = t0; b.checkMs = b.setupMs = b.toSceneMs = -1; b.prepFrames = 0;
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-STATE before %s\n", stateLine(app).c_str());
    // the environment, as it is when it starts (the window is not changed meanwhile)
    app::BenchEnv& e = b.env = app::BenchEnv();
    e.version = appVersion();
    SDL_Time now = 0; SDL_DateTime dt{};
    SDL_GetCurrentTime(&now); SDL_TimeToDateTime(now, &dt, true);
    e.when = whenText(dt);
    e.api = "Vulkan";
    if (g_vk) { e.gpu = g_vk->deviceName(); e.glVersion = g_vk->apiText() + ", " + g_vk->presentText(); e.vendor = g_vk->driverText(); }
    e.rocksPath = app::rocksPathText(app.rocksOk, true);
    e.outlinePath = app::outlinePathText(app.computeOk, true);
    e.computePath = app::computePathText(app.computeOk, true);
    if (g_vk) {                                          // a card program its guard switched off says so
        const auto off = [](const app::GpuGuard& g) { return g.started() && !g.allowed() ? (g.offText().empty() ? std::string("switched off by its guard") : g.offText()) : std::string(); };
        if (const std::string w = off(app::gpuVkOutlineGuard()); !w.empty()) e.outlinePath = "Vulkan: GPU outline off by its guard: " + w;
        if (const std::string w = off(app::gpuVkRocksGuard()); !w.empty()) e.rocksPath = "Vulkan: GPU rocks off by its guard: " + w;
        if (const std::string w = off(app::gpuVkGroupsGuard()); !w.empty()) e.computePath = "Vulkan: GPU superposition off by its guard: " + w;
        double used = -1, budget = -1;
        if (g_vk->memoryBudget(used, budget)) e.vramBudgetMB = budget;
    }
    const ImGuiIO& io = ImGui::GetIO();
    const float sc = ImGui::GetStyle().FontScaleDpi;
    e.windowW = int(io.DisplaySize.x * io.DisplayFramebufferScale.x + 0.5f); e.windowH = int(io.DisplaySize.y * io.DisplayFramebufferScale.y + 0.5f);
    e.pictureW = int(app.canvasW * sc * io.DisplayFramebufferScale.x + 0.5); e.pictureH = int(app.canvasH * sc * io.DisplayFramebufferScale.y + 0.5);
    if (SDL_Window* w = g_window) {
        e.fullscreen = (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0;
        if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(w))) e.refreshHz = m->refresh_rate;
    }
    e.textSize = app.prefs.textSize; e.theme = app.prefs.theme;
    e.power = app.powerNote;
    const SysInfo si = sysInfo();
    e.cpu = si.cpu; e.cores = si.cores; e.threads = si.threads; e.memoryMB = si.memoryMB;
    e.startupMs = app.startupMs;
    e.profile = profileOf(b); e.labFilter = labFilterOf(b); e.repeats = std::clamp(b.repeats, 1, 3);
    b.peakMB = processMemoryMB();
    b.warm = envNum("PL_BENCH_WARMUP", app::kBenchWarmupS);          // for automatic checks: shorter times
    b.measure = envNum("PL_BENCH_MEASURE", app::kBenchMeasureS);
    e.warmupS = b.warm; e.measureS = b.measure;
    // keep everything the user has
    b.lab = app.lab; b.pane = app.pane; b.learnBack = app.learnBack; b.paused = app.paused; b.vsync = app.vsync;
    b.learn = app.learn; b.atomLearn = app.atomLearn; b.molLearn = app.molLearn; b.bhLearn = app.bhLearn; b.coLearn = app.coLearn;
    b.learnJump = app.learnJump; b.atomLearnJump = app.atomLearnJump; b.molLearnJump = app.molLearnJump; b.bhLearnJump = app.bhLearnJump; b.coLearnJump = app.coLearnJump;
    b.blackhole = app.blackhole;
    b.collider = app.collider;
    b.colliderState = std::make_unique<collider::State>(app.colliderState);
    b.showSettings = app.showSettings; b.showAbout = app.showAbout; b.showHistory = app.showHistory;
    b.sys = std::make_unique<orbit::SolarSystem>(app.sys);
    b.view = std::make_unique<orbit::OrbitView>(app.view);
    b.atom = std::make_unique<atom::AtomLab>(app.atom);
    b.atomView = std::make_unique<atom::AtomView>(app.atomView);
    b.molecule = std::make_unique<molecule::MoleculeLab>(app.molecule);
    b.prefs = std::make_unique<app::Prefs>(app.prefs);
    b.data = dataBenchSave();
    celestialBenchSave();
    b.set = app.set; b.journey = app.journey; b.tempK = app.tempK;
    b.dateNote = app.dateNote;
    std::snprintf(b.dateText, sizeof b.dateText, "%s", app.dateText); std::snprintf(b.timeText, sizeof b.timeText, "%s", app.timeText);
    app.prefs.motion = "off";                            // the scenes move whatever Reduced motion says (a held jump or swing measures nothing); put back at the end
    // the run's lists: the profile with its lab filter, each repeated (PL_BENCH_ONLY: only those ids)
    const std::string lf = labFilterOf(b);
    const bool only = envHas("PL_BENCH_ONLY");
    std::vector<int> sc0, wt0, id0;
    if (only) {
        for (int i = 0; i < int(app::benchSceneTexts().size()); i++) if (onlyHas(sceneText(i).id)) sc0.push_back(i);
        for (int i = 0; i < int(app::benchWaitTexts().size()); i++) if (onlyHas(waitText(i).id)) wt0.push_back(i);
        for (int i = 0; i < int(app::benchIdleTexts().size()); i++) if (onlyHas(idleText(i).id)) id0.push_back(i);
    } else {
        sc0 = app::benchProfileScenes(profileOf(b), lf); wt0 = app::benchProfileWaits(profileOf(b), lf); id0 = app::benchProfileIdle(profileOf(b), lf);
    }
    b.list.clear(); b.waits.clear(); b.rests.clear();
    for (int r = 0; r < e.repeats; r++) {
        for (int i : sc0) b.list.push_back({i, r});
        for (int i : wt0) b.waits.push_back(i);
        for (int i : id0) b.rests.push_back(i);
    }
    b.phase = 0; b.wAt = b.wTry = b.wStage = 0; b.rAt = b.rStage = 0;
    const std::size_t n = b.list.size();
    b.lines.assign(n, std::string()); b.paths.assign(n, std::string()); b.picsBy.assign(n, std::string());
    b.pics.assign(n, -1); b.picsS.assign(n, -1.0); b.lag.assign(n, -1.0); b.ramMB.assign(n, -1.0); b.vramMB.assign(n, -1.0); b.notes.assign(n, {});
    b.results.clear(); b.responses.clear(); b.idle.clear(); b.text.clear(); b.summary.clear(); b.note.clear(); b.jsonPath.clear(); b.folder.clear();
    b.deltas.clear(); b.havePrev = false; b.prevPath.clear(); b.prevWhy.clear();
    b.cancelled = false; b.gpuChecked = false; b.gpuCheck = app::GpuVerdict(); b.doneTab = 0;
    b.gpuOn = g_vk && g_vk->benchTimer(true);
    if (b.R) b.R->bhPassTiming(b.gpuOn);
    b.run = std::make_unique<app::BenchRun>(int(n), b.warm, b.measure);
    b.run->setRefreshHz(e.refreshHz);
    b.stage = BenchState::Stage::Running;
    app.benchRunning = true;
    b.beginMs = app::frameCostNowMs() - t0;
}

// the newest saved run before `name` in `folder` (the files' names sort by their time): its path, or ""
std::string previousJson(const std::string& folder, const std::string& name) {
    int n = 0;
    std::string best;
    if (char** files = SDL_GlobDirectory(folder.c_str(), "physics-lab-benchmark-*.json", 0, &n)) {
        for (int i = 0; i < n; i++) {
            const std::string f = files[i];
            if (f < name && f > best) best = f;
        }
        SDL_free(files);
    }
    return best.empty() ? std::string() : app::joinPath(folder, best);
}

app::BenchReport reportOf(const BenchState& b) {
    app::BenchReport r;
    r.env = b.env; r.scenes = b.results; r.waits = b.responses; r.idle = b.idle;
    return r;
}

// 0.124.0: the .txt first, then the .json written to a temporary name and renamed (a watcher of the .json sees both files whole: tools/pc_tests.ps1)
void saveAndCopy(AppState& app, BenchState& b) {
    b.text = app::benchResultText(b.env, b.results, b.responses, b.idle);
    b.summary = app::benchSummaryText(b.env, b.results, b.responses, b.idle);
    {   // the report ends with the last 40 lines of the graphics card's light paths' log (app/gpu_guard.h)
        const std::vector<std::string> tail = app::gpuGuard().logTail(40);
        b.text += "\nThe graphics card's light paths, the last " + std::to_string(tail.size()) + " lines of " + (app::gpuGuard().logPath().empty() ? std::string("their log") : app::gpuGuard().logPath()) + ":\n";
        for (const std::string& l : tail) b.text += l + "\n";
        if (tail.empty()) b.text += "(no log)\n";
    }
    {   // the card programs' guards and their states
        const auto state = [](const app::GpuGuard& g) {
            if (!g.started()) return std::string("not started in this run");
            if (!g.allowed()) return "off: " + (g.offText().empty() ? std::string("switched off by its guard") : g.offText());
            return std::string(g.guarded() ? "allowed, guarded (it has not passed yet with this version and driver)" : "passed (ok)");
        };
        std::vector<std::pair<std::string, app::GpuGuard*>> gs;
        gs.push_back({"vulkan", &app::gpuVulkanGuard()});
        for (const auto& x : app::vulkanCardGuards()) gs.push_back(x);
        b.text += "\nThe card programs' guards (Vulkan):\n";
        for (const auto& [name, g] : gs) b.text += "  " + name + ": " + state(*g) + "\n";
    }
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-RESULT-BEGIN\n%s\nPLBENCH-RESULT-END\n", b.text.c_str());   // (for automatic runs: the result on stdout)
    SDL_SetClipboardText(b.text.c_str());
    SDL_Time now = 0; SDL_DateTime dt{};
    SDL_GetCurrentTime(&now); SDL_TimeToDateTime(now, &dt, true);
    const std::string name = app::benchFileName({dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second});
    const std::string jname = name.substr(0, name.size() - 4) + ".json";
    const std::string json = app::jsonWrite(app::benchToJson(reportOf(b)));
    std::string why;
    b.noteFailed = true;
    b.note = "The result could not be saved to a file.";
    for (const std::string& folder : shotFolders()) {
        SDL_CreateDirectory(folder.c_str());
        const std::string path = app::joinPath(folder, name), jpath = app::joinPath(folder, jname), tmp = jpath + ".tmp";
        if (!SDL_SaveFile(path.c_str(), b.text.data(), b.text.size())) { why = SDL_GetError(); continue; }
        b.folder = folder;
        b.note = "Saved to " + path + ". It is also on the clipboard.";
        b.noteFailed = false;
        std::printf("Benchmark result: %s\n", path.c_str());
        if (SDL_SaveFile(tmp.c_str(), json.data(), json.size()) && SDL_RenamePath(tmp.c_str(), jpath.c_str())) {
            b.jsonPath = jpath;
            std::printf("Benchmark json: %s\n", jpath.c_str());
        } else {
            b.note += " The .json could not be saved (" + std::string(SDL_GetError()) + ").";
            SDL_RemovePath(tmp.c_str());
        }
        break;
    }
    if (b.noteFailed) std::printf("Benchmark result: not saved (%s)\n", why.empty() ? "no folder to save to" : why.c_str());
    if (b.noteFailed && !why.empty()) b.note += " (" + why + ") It is on the clipboard.";
    // the Compare tab: the newest run saved before this one in the same folder
    if (!b.folder.empty()) {
        b.prevPath = previousJson(b.folder, jname);
        if (b.prevPath.empty()) b.prevWhy = "No earlier run saved in " + b.folder + ".";
        else {
            std::size_t size = 0;
            std::string err;
            if (void* data = SDL_LoadFile(b.prevPath.c_str(), &size)) {
                app::Json j;
                app::BenchReport prev;
                const std::string text(static_cast<const char*>(data), size);
                SDL_free(data);
                if (app::jsonParse(text, j, &err) && app::benchFromJson(j, prev, &err)) {
                    b.deltas = app::benchCompare(prev, reportOf(b));
                    b.havePrev = true;
                } else b.prevWhy = b.prevPath + " could not be read: " + err;
            } else b.prevWhy = b.prevPath + " could not be opened.";
        }
    }
    (void)app;
}

// ui.window_resize_kerr's window put back, and what was done said under its scene
void resizeDone(BenchState& b) {
    if (!g_resize.on) return;
    resizeEnd();
    if (b.resizeRun >= 0 && b.resizeRun < int(b.notes.size())) {
        b.notes[std::size_t(b.resizeRun)].push_back(g_resize.note);
        if (b.R && b.resizeAllocs >= 0) b.notes[std::size_t(b.resizeRun)].push_back("New picture memory (1 MB or more) asked for while counted: " + std::to_string(b.R->lensImageAllocs() - b.resizeAllocs) + " times");
    }
    b.resizeAllocs = -1;
    b.resizeRun = -1;
}

void finish(AppState& app, BenchState& b, bool cancelled) {
    resizeDone(b);
    if (b.run) {
        const int n = cancelled ? b.run->doneScenes() : b.run->sceneCount();
        b.results.clear();
        for (int i = 0; i < n; i++) {
            const RunItem& it = b.list[std::size_t(i)];
            const app::BenchSceneText& t = sceneText(it.scene);
            app::BenchScene r = b.run->result(i);
            r.id = t.id; r.name = t.name; r.what = t.what; r.lab = t.lab; r.repeat = it.repeat;
            r.line = b.lines[std::size_t(i)]; r.path = b.paths[std::size_t(i)]; r.pictures = b.pics[std::size_t(i)]; r.picturesS = b.picsS[std::size_t(i)]; r.picturesBy = b.picsBy[std::size_t(i)];
            r.notes = b.notes[std::size_t(i)];
            r.ramMB = b.ramMB[std::size_t(i)]; r.vramMB = b.vramMB[std::size_t(i)];
            if (isBh(it.scene)) r.lagMs = std::max(0.0, b.lag[std::size_t(i)]);
            const app::BenchPassStats& g = r.gpu[app::kPassTotal];   // the bottleneck again, now that the new pictures a second are known
            r.bottleneck = app::benchBottleneck(r.frames.avgMs, r.cpuAvgMs, g.samples && r.gpuProblem.empty() ? g.avgMs : -1, r.presentWaitAvgMs, r.offFrame());
            b.results.push_back(r);
        }
    }
    b.env.cancelled = cancelled;
    b.env.peakMB = b.peakMB;
    b.env.gpuTimer = b.gpuOn && std::any_of(b.results.begin(), b.results.end(), [](const app::BenchScene& s) { return s.gpu[app::kPassTotal].samples > 0; });
    b.env.gpuReliable = b.env.gpuTimer && b.gpuChecked && b.gpuCheck.reliable;
    b.env.gpuCheck = b.gpuChecked ? b.gpuCheck.why : std::string();
    if (g_vk && g_vk->benchRejected() > 0) b.env.gpuCheck += "; " + std::to_string(g_vk->benchRejected()) + " frame(s) whose timestamps were thrown away (a zero, or over 10 s)";
    if (b.toSceneMs >= 0) {
        char s[300];
        std::snprintf(s, sizeof s, "%.0f ms from Start to the first scene's warm-up (settings kept and the run made %.0f ms; the GPU timer's check %.0f ms; the first scene set up %.0f ms)",
                      b.toSceneMs, b.beginMs, b.checkMs, b.setupMs);
        b.env.startParts = s;
    }
    restore(app, b);
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-STATE after %s\n", stateLine(app).c_str());
    if (g_vk) g_vk->benchTimer(false);
    if (b.R) b.R->bhPassTiming(false);
    b.gpuOn = false;
    b.cancelled = cancelled;
    if (cancelled) { b.stage = BenchState::Stage::Closed; b.run.reset(); return; }
    saveAndCopy(app, b);
    b.stage = BenchState::Stage::Done;
    b.run.reset();
    if (envHas("PL_BENCH_QUIT")) { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }   // (automatic runs: the app ends with the report)
}

bool labFinishedNow(AppState& app, BenchState& b);
}  // namespace
std::string benchLabWaitingFor(AppState& app, render::Renderer2D& R);
namespace {

// after the scenes: the waits (phase 1), then the labs left alone (phase 2), then the end
void nextPhase(AppState& app, BenchState& b) {
    if (b.phase == 0) {
        b.phase = 1; b.wAt = 0; b.wTry = 0; b.wStage = 0; b.wStageS = 0;
        if (!b.waits.empty()) { labsToDefaults(app); return; }
    }
    if (b.phase == 1) {
        b.phase = 2; b.rAt = 0; b.rStage = 0; b.rStageS = 0;
        if (!b.rests.empty()) return;
    }
    finish(app, b, false);
}

void partsBeginFrame(AppState& app, BenchState& b) {
    if (b.phase == 1) {
        if (b.wAt >= int(b.waits.size())) { nextPhase(app, b); return; }
        const int w = b.waits[std::size_t(b.wAt)];
        if (b.wStage == 0) {
            waitPrepare(app, w, b.wTry); b.bhCam = blackhole::CameraMotion(); b.wStage = 1; b.wStageS = 0;
            // 0.98.2: the switch into the Orbit Lab: its one-time card work is done in the preparation (the Orbit Lab shown first until finished), so the
            // timed switch measures the switch
            b.wWarm = waitText(w).id == "wait.switch_collider_to_orbit";
            if (b.wWarm) app.lab = 0;
        } else if (b.wStage == 4) {                      // settled: the action, timed from here
            b.wT0 = SDL_GetPerformanceCounter();
            waitAct(app, w, b.wTry);
            b.wStage = 2; b.wStageS = 0; b.wWorst = 0; b.wFrames = 0;
        }
        app.vsync = true;                                // as the user waits: VSync on
    } else if (b.phase == 2) {
        if (b.rAt >= int(b.rests.size())) { nextPhase(app, b); return; }
        if (b.rStage == 0) { restPrepare(app, b.rests[std::size_t(b.rAt)]); b.rStage = 1; b.rStageS = 0; }
        if (b.rStage == 2 && envHas("PL_BENCH_BUSY")) {  // (the UI check: a lab made busy on purpose: 20 ms of the processor every frame)
            const Uint64 t = SDL_GetPerformanceCounter();
            while (ticksMs(t) < 20) {}
        }
        app.vsync = true;
    }
}

void partsEndFrame(AppState& app, BenchState& b, double frameMs) {
    if (b.phase == 1 && b.wAt < int(b.waits.size())) {
        const int w = b.waits[std::size_t(b.wAt)];
        b.wStageS += frameMs / 1000;
        // the state before is finished: act next frame; no porkchop grid left over from an earlier scene still being solved (that wait is preparation)
        const bool porkIdle = celestialIdle();
        if (b.wStage == 1 && b.wWarm) {                  // the Orbit Lab first, until finished (up to 60 s), then the lab to leave
            if ((labFinishedNow(app, b) && porkIdle && b.wStageS >= 0.3) || b.wStageS > 60) {
                std::printf("PLBENCH-PREP %s: the Orbit Lab shown first for %.1f s%s%s\n", waitText(w).id.c_str(), b.wStageS, labFinishedNow(app, b) ? "" : ", not finished: ",
                            labFinishedNow(app, b) || !b.R ? "" : benchLabWaitingFor(app, *b.R).c_str());
                b.wWarm = false; app.lab = collider::kLabIndex; b.wStageS = 0;
            }
            return;
        }
        if (b.wStage == 1 && !porkIdle && b.wStageS > 0.3 && !b.wPorkSaid) { b.wPorkSaid = true; std::printf("PLBENCH-PREP %s waits for a porkchop grid left from an earlier scene\n", waitText(w).id.c_str()); }
        if (b.wStage == 1 && ((labFinishedNow(app, b) && b.wStageS >= 0.3 && porkIdle) || (b.wStageS > responseCapS() && (porkIdle || b.wStageS > 60)))) { b.wStage = 4; b.wPorkSaid = false; }
        else if (b.wStage == 2) {
            b.wWorst = std::max(b.wWorst, frameMs);
            b.wFrames++;
            const bool done = labFinishedNow(app, b), capped = !done && b.wStageS > responseCapS();
            if (done || capped) {
                // one result per wait id (the repeats of the run add tries to it)
                auto it = std::find_if(b.responses.begin(), b.responses.end(), [&](const app::BenchResponse& r) { return r.id == waitText(w).id; });
                if (it == b.responses.end()) {
                    app::BenchResponse r;
                    r.id = waitText(w).id; r.name = waitText(w).name; r.what = waitText(w).what; r.repeats = 0;
                    b.responses.push_back(r);
                    it = b.responses.end() - 1;
                }
                app::BenchResponse& r = *it;
                r.ms.push_back(capped ? responseCapS() * 1000 : ticksMs(b.wT0));
                r.worstFrameMs.push_back(b.wWorst);
                r.repeats++;
                if (capped) r.capped++;
                std::printf("PLBENCH-WAIT %s %.1f ms frames=%d%s%s\n", r.id.c_str(), r.ms.back(), b.wFrames, capped ? " (capped) waiting for: " : "", capped && b.R ? benchLabWaitingFor(app, *b.R).c_str() : "");
                b.wStage = 3; b.wStageS = 0;
            }
        } else if (b.wStage == 3 && b.wStageS >= 0.2) {  // a short pause, then the next try
            if (++b.wTry >= waitText(w).repeats) { b.wTry = 0; b.wAt++; }
            b.wStage = 0;
        }
    } else if (b.phase == 2 && b.rAt < int(b.rests.size())) {
        const app::BenchIdleText& d = idleText(b.rests[std::size_t(b.rAt)]);
        b.rStageS += frameMs / 1000;
        const bool bh = app.lab == blackhole::kLabIndex;
        if (b.rStage == 1) {
            const bool fin = labFinishedNow(app, b) || d.animated;   // (the moving gas is never finished: an animated rest counts from 0.5 s)
            // the Orbit Lab's card lines are decided by guarded steps: up to a minute for them, so the rest is not counted while the lab is still deciding how to draw
            const double capS = app.lab == 0 && !orbit::linesCardSettled(b.R ? b.R->vulkan() : false) ? 60.0 : app::kBenchIdleSettleCapS;
            if ((fin && b.rStageS >= 0.5) || b.rStageS > capS) {
                b.rNow = app::BenchIdle();
                b.rNow.id = d.id; b.rNow.name = d.name; b.rNow.animated = d.animated; b.rNow.threads = b.env.threads; b.rNow.keepsPicture = bh || app.lab == 0 || app.lab == collider::kLabIndex; b.rNow.settled = fin;
                b.rCpu0 = processCpuSeconds(); b.rT0 = SDL_GetPerformanceCounter(); b.rRedraw0 = app.lab == 0 ? app.orbitPictures : app.lab == collider::kLabIndex ? app.colliderPictures : b.R ? b.R->lensRedraws() : 0; b.rGpuSum = 0; b.rGpuN = 0;
                app.orbitKeyWhy.clear(); app.orbitDrawnWhy.clear();
                b.rStage = 2; b.rStageS = 0;
            }
        } else if (b.rStage == 2) {
            b.rNow.frames++;
            if (bh && b.R && ((!d.animated && !app.blackholeView.settled()) || b.R->glareBusy() || app.blackholeView.fineThreadBusy())) b.rNow.workerBusy = true;
            if (b.rStageS >= app::kBenchIdleS) {
                const double wall = ticksMs(b.rT0) / 1000, cpu = processCpuSeconds();
                b.rNow.cpuShare = b.rCpu0 >= 0 && cpu >= 0 && wall > 0 && b.env.threads > 0 ? (cpu - b.rCpu0) / wall / b.env.threads : -1;
                b.rNow.redraws = app.lab == 0 ? app.orbitPictures - b.rRedraw0 : app.lab == collider::kLabIndex ? app.colliderPictures - b.rRedraw0 : b.R ? b.R->lensRedraws() - b.rRedraw0 : 0;
                b.rNow.gpuMs = b.rGpuN > 0 && b.gpuChecked && b.gpuCheck.reliable ? b.rGpuSum / b.rGpuN : -1;
                if (app.lab == 0 && b.rNow.redraws > 3) {
                    b.rNow.why = app.orbitKeyWhy.empty() ? "no run of 30 frames in a row was seen" : app.orbitKeyWhy;
                    std::string by;
                    for (const auto& x : app.orbitDrawnWhy) by += (by.empty() ? "" : "; ") + x.first + " " + std::to_string(x.second);
                    if (!by.empty()) b.rNow.why += ". Drawn anew because (pictures): " + by;
                }
                b.idle.push_back(b.rNow);
                std::printf("PLBENCH-REST %s %s cpu=%.3f redraws=%ld worker=%d frames=%d%s%s\n", b.rNow.id.c_str(), app::benchIdleBusy(b.rNow) ? "busy" : "quiet", b.rNow.cpuShare, b.rNow.redraws, b.rNow.workerBusy ? 1 : 0,
                            b.rNow.frames, b.rNow.why.empty() ? "" : " why: ", b.rNow.why.c_str());
                b.rAt++; b.rStage = 0;
                if (b.rAt >= int(b.rests.size())) nextPhase(app, b);
            }
        }
    }
}
}  // namespace

namespace { bool labFinishedNow(AppState& app, BenchState& b) { return b.R ? benchLabFinished(app, *b.R) : true; } }
// 0.98.1: what keeps the lab from counting as finished (printed with a capped wait, so a stall names its cause in the UI check's log)
std::string benchLabWaitingFor(AppState& app, render::Renderer2D& R) {
    if (app.pane) return "";
    if (app.lab == 0) {
        if (celestialBusy()) return "a porkchop grid being solved";
        if (orbit::SunPhotoSource::get().busy()) return "the Sun's photo";
        if (app.jumpWaiting) return "a far jump";
        if (!orbit::linesCardSettled(R.vulkan())) return "the card's lines being made and checked";
        return "";
    }
    if (app.lab == collider::kLabIndex && (colliderRunner().busy() || colliderRunner().stepping())) return "a Collider Discovery burst";
    return benchLabFinished(app, R) ? "" : "the lab's picture";
}
bool benchLabFinished(AppState& app, render::Renderer2D& R) {
    if (app.pane) return true;
    if (app.lab == collider::kLabIndex) return !colliderRunner().busy() && !colliderRunner().stepping();
    if (app.lab == blackhole::kLabIndex)
        return app.blackholeView.settled() && !R.glareBusy() && (!(blackhole::gasOn(app.blackhole) && app.blackhole.gasPattern) || blackhole::streakFieldReady()) &&
               (!(app.blackhole.showRadii && blackhole::shown(app.blackhole).bend) || blackhole::specialRadiiReady(blackhole::shown(app.blackhole)));
    if (app.lab == 1) {
        const atom::AtomLab& L = app.atom;
        if (L.p.view == "Orbit" || L.chartOn()) return true;
        return L.s.k >= L.cloudCap() && !L.s.trans;
    }
    if (app.lab == 0 && celestialBusy()) return false;
    if (app.lab == 0 && orbit::SunPhotoSource::get().busy()) return false;
    if (app.lab == 0 && app.jumpWaiting) return false;
    if (app.lab == 0 && !orbit::linesCardSettled(R.vulkan())) return false;
    if (app.lab == molecule::kLabIndex) {
        const molecule::MoleculeLab& M = app.molecule;
        if (!M.realOn()) return true;
        return M.real.dotsId == M.mol().id && M.real.dotsN == M.set.realDots && M.real.meshId == M.mol().id;
    }
    return true;
}

void benchmarkButton(AppState& app) {
    const char* why = whyNot(app);
    if (why) ImGui::BeginDisabled();
    if (ImGui::Button("Benchmark...")) { st(app).stage = BenchState::Stage::Ask; }
    if (why) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ui::SetTooltip("%s", why ? why : "Runs the scenes that are hard to draw and says plainly what is slow");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("Quick, Standard or Full: about %.0f, %.0f or %.0f minutes. It measures the scenes that are hard to draw, how long you wait for a picture, and whether each lab is quiet at rest.",
                       std::ceil(app::benchPlannedS(app::BenchProfile::Quick) / 60), std::ceil(app::benchPlannedS(app::BenchProfile::Standard) / 60), std::ceil(app::benchPlannedS(app::BenchProfile::Full) / 60));
    ImGui::PopStyleColor();
}

void benchmarkTestHook(AppState& app) {
    static int frames = 0;
    const char* v = SDL_getenv("PL_BENCH");
    if (!v) return;
    if (++frames != 5) return;
    BenchState& b = st(app);
    app::BenchProfile p = app::BenchProfile::Standard;
    if (const char* pr = SDL_getenv("PL_BENCH_PROFILE")) app::benchProfileFromName(pr, p);
    b.profile = static_cast<int>(p);
    b.labFilter = -1;
    if (const char* lf = SDL_getenv("PL_BENCH_LAB"))
        for (std::size_t i = 0; i < app::benchLabs().size(); i++) if (app::benchLabs()[i] == lf) b.labFilter = int(i);
    b.repeats = std::clamp(static_cast<int>(envNum("PL_BENCH_REPEATS", 1)), 1, 3);
    if (std::string(v) == "start") begin(app); else b.stage = BenchState::Stage::Ask;
}

long long benchmarkFrameId() { return g_frameId; }

void benchmarkBeginFrame(AppState& app, render::Renderer2D& renderer, int fbW, int fbH) {
    (void)fbW; (void)fbH;
    if (!app.bench || app.bench->stage != BenchState::Stage::Running) return;
    BenchState& b = *app.bench;
    if (b.R != &renderer) { b.R = &renderer; renderer.bhPassTiming(b.gpuOn); }
    if (app.liveFrame) { std::printf("Benchmark stopped: the window was moved or resized\n"); finish(app, b, true); return; }   // the numbers would be wrong
    if (app.pane || app.shot.requested) { finish(app, b, true); return; }        // something got in the way: stop and give everything back
    if (!b.gpuChecked) {                                 // once, before the first scene (about 30 ms)
        if (b.prepFrames++ < 1) return;                  // one frame first, so the box shows "Preparing the benchmark ..."
        b.gpuChecked = true;
        const double c0 = app::frameCostNowMs();
        b.gpuCheck = checkGpuTimer();
        b.checkMs = app::frameCostNowMs() - c0;
        std::printf("GPU timer check: %s: %s (%.0f ms)\n", b.gpuCheck.reliable ? "reliable" : "NOT reliable", b.gpuCheck.why.c_str(), b.checkMs);
    }
    if (b.phase == 0 && b.run->sceneCount() == 0) nextPhase(app, b);
    if (b.phase >= 1) { if (b.stage == BenchState::Stage::Running) partsBeginFrame(app, b); return; }
    const int i = b.run->sceneToSetUp();
    if (i >= 0) {
        const int idx = b.list[std::size_t(i)].scene;
        resizeDone(b);                                   // the window back before the next scene
        const double s0 = app::frameCostNowMs();
        std::string line;
        setupScene(app, b, idx, line);
        b.lines[std::size_t(i)] = line;
        if (g_resize.on) b.resizeRun = i;
        b.run->setUpDone();
        if (i == 0) { b.setupMs = app::frameCostNowMs() - s0; b.toSceneMs = app::frameCostNowMs() - b.startT0; }
        b.sceneFrame = 0; b.measFrame = -1; b.picLast = -1; b.lastU = 0; b.sceneT0 = 0;
        std::printf("PLBENCH-SCENE %s%s\n", sceneText(idx).id.c_str(), b.list[std::size_t(i)].repeat ? (" (repeat " + std::to_string(b.list[std::size_t(i)].repeat + 1) + ")").c_str() : "");
    }
    if (b.run->sceneToSetUp() < 0 && b.run->scene() < int(b.list.size())) {      // what moves in the scene
        const int idx = b.list[std::size_t(b.run->scene())].scene;
        b.measFrame = b.run->measuring() ? b.measFrame + 1 : -1;
        if (g_resize.on && b.measFrame == 0) b.resizeAllocs = renderer.lensImageAllocs();
        const double u = b.sceneT0, dt = std::clamp(u - b.lastU, 0.0, 0.1);
        b.lastU = u;
        if (isBh(idx) && b.run->measuring()) {           // the lag (how old the shown picture is: blackhole_view.h lagMs)
            double& l = b.lag[std::size_t(b.run->scene())];
            l = std::max(l, app.blackholeView.stats().lagMs);
        }
        frameScene(app, b, idx, u, dt);
        b.sceneFrame++;
    }
    app.vsync = false;
}

void benchmarkUse(SDL_Window* window, render::VkBackend* vk) { g_window = window; g_vk = vk; }

void benchmarkGpuBegin(AppState& app) {
    if (!app.bench || app.bench->stage != BenchState::Stage::Running || !app.bench->gpuOn || !g_vk) return;
    g_vk->benchMark(g_frameId);                          // this frame's timestamps (the result comes a few frames late, by its id)
}

void benchmarkGpuEnd(AppState& app) { (void)app; }

// 0.124.0: once per frame after its present: the frame's own record (main.cpp), the GPU results that have come back, the scene's bookkeeping
void benchmarkFrameRecorded(AppState& app, const app::FrameRecord& rec) {
    const long long id = g_frameId++;
    (void)id;
    if (!app.bench || app.bench->stage != BenchState::Stage::Running) return;
    BenchState& b = *app.bench;
    if (b.gpuOn && g_vk) {                               // the GPU results that are ready now, oldest first (never waits)
        g_vk->benchCollect(b.gpuIn);
        for (const render::VkBackend::BenchGpuFrame& g : b.gpuIn) {
            const double ms[app::kBenchPasses] = {g.computeMs, g.pictureMs, g.copyUiMs, g.totalMs, -1, -1};
            if (b.run) b.run->gpuSample(g.frameId, ms);
            if (b.phase == 2 && b.rStage == 2) { b.rGpuSum += g.totalMs; b.rGpuN++; }
        }
        if (b.R) {
            b.R->bhPassTimes(b.bhSky, b.bhGlare);
            for (std::size_t k = 0; k < std::max(b.bhSky.size(), b.bhGlare.size()); k++)
                if (b.run) b.run->bhPassSample(k < b.bhSky.size() ? b.bhSky[k] : -1, k < b.bhGlare.size() ? b.bhGlare[k] : -1);
        }
    }
    if (b.phase >= 1) { partsEndFrame(app, b, rec.totalMs); return; }
    if (SDL_Window* w = g_window) {                      // a scene during which the window lost focus or was minimised is flagged in the report
        const SDL_WindowFlags fl = SDL_GetWindowFlags(w);
        b.run->noteWindow((fl & SDL_WINDOW_INPUT_FOCUS) != 0, (fl & SDL_WINDOW_MINIMIZED) != 0);
    }
    const int sc = b.run->scene();
    if (sc < int(b.list.size()) && b.run->sceneToSetUp() < 0 && b.R) {
        const int idx = b.list[std::size_t(sc)].scene;
        const long c = pictureCounter(app, *b.R, idx);  // new pictures while counted
        if (c >= 0) {
            if (b.run->measuring()) { if (b.pics[std::size_t(sc)] < 0) b.pics[std::size_t(sc)] = 0; if (b.picLast >= 0) b.pics[std::size_t(sc)] += std::clamp(c - b.picLast, 0L, 1L); }   // (at most one new picture a frame: the one shown)
            const blackhole::Settings v = blackhole::shown(app.blackhole);   // the time of the frames whose view changed (they needed a new picture)
            const double key[6] = {v.yaw, v.pitch, v.dist, v.spin, v.fovDeg, double(static_cast<int>(v.look))};
            const bool moved = !std::equal(key, key + 6, b.bhViewKey);
            std::copy(key, key + 6, b.bhViewKey);
            if (b.run->measuring() && moved) { double& m = b.picsS[std::size_t(sc)]; m = std::max(m, 0.0) + rec.totalMs / 1000; }
            b.picLast = c;
            b.picsBy[std::size_t(sc)] = app.blackholeView.stats().skyCard ? "graphics card" : "processor";
        }
    }
    // a card program that has not passed or failed its start-up check by the end of the warm-up: the warm-up goes on until it is decided, at most kBenchHoldMaxS
    bool hold = false;
    if (sc < int(b.list.size()) && !b.run->measuring() && b.run->sceneToSetUp() < 0 && b.run->sceneElapsedS() + rec.totalMs / 1000 >= b.run->warmupS()) {
        if (b.holdScene != sc) { b.holdScene = sc; b.holdS = 0; }
        const int idx = b.list[std::size_t(sc)].scene;
        const bool skyWait = isBh(idx) && app.blackholeView.stats().skyPending;
        if (b.holdS < app::kBenchHoldMaxS && (skyWait || [&] { const std::string pt = scenePath(app, idx); return pt.find(app::kPathUndecidedCloud) != std::string::npos || pt.find(app::kPathUndecidedSurface) != std::string::npos; }())) {
            hold = true; b.holdS += rec.totalMs / 1000;
        }
        if (!hold && sc < int(b.paths.size())) b.paths[std::size_t(sc)] = scenePath(app, idx);   // the path, once, at the end of the warm-up (never in the counted frames)
    }
    b.sceneT0 += rec.totalMs / 1000;
    const bool wasMeasuring = b.run->measuring();
    b.run->frame(rec, hold);
    if (wasMeasuring && (b.run->scene() != sc || b.run->finished()) && sc < int(b.list.size())) {   // the scene's end: its memory (never in its counted frames)
        b.ramMB[std::size_t(sc)] = processMemoryMB();
        b.peakMB = std::max(b.peakMB, b.ramMB[std::size_t(sc)]);
        double used = -1, budget = -1;
        if (g_vk && g_vk->memoryBudget(used, budget)) b.vramMB[std::size_t(sc)] = used;
        if (b.paths[std::size_t(sc)].empty()) b.paths[std::size_t(sc)] = scenePath(app, b.list[std::size_t(sc)].scene);
    }
    if (b.run->finished()) nextPhase(app, b);
}

namespace {
const ImVec4 kPassCol(0.30f, 0.72f, 0.40f, 1.0f);       // reaches the screen's rate / better
ImVec4 failCol() { return vec(look().w.danger); }
ImVec4 mutedCol() { return vec(look().w.muted); }
std::string fpsText(double v) { char b[32]; std::snprintf(b, sizeof b, v >= 100 ? "%.0f" : "%.1f", v); return b; }
std::string msText(double v) { if (v < 0) return "-"; char b[32]; std::snprintf(b, sizeof b, "%.2f", v); return b; }

void doneScenes(const BenchState& b) {
    if (!ImGui::BeginTable("##benchScenes", 9, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) return;
    for (const char* h : {"Scene", "p50 fps", "1 % low", "0.1 % low", "Missed refresh", "CPU ms", "GPU ms", "Limited by", "Reaches"}) ImGui::TableSetupColumn(h);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const app::BenchScene* s : app::benchSlowestFirst(b.results)) {
        const int reach = app::benchSceneReaches(*s, b.env.refreshHz);
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted((s->id + (s->repeat ? " #" + std::to_string(s->repeat + 1) : std::string())).c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(fpsText(s->frames.p50Ms > 0 ? 1000.0 / s->frames.p50Ms : 0).c_str());
        ImGui::TableNextColumn(); ImGui::TextColored(reach > 0 ? kPassCol : reach == 0 ? failCol() : mutedCol(), "%s", fpsText(s->frames.low1Fps).c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(fpsText(s->frames.low01Fps).c_str());
        ImGui::TableNextColumn(); ImGui::Text("%.1f %%", s->frames.missedRefreshPct);
        ImGui::TableNextColumn(); ImGui::TextUnformatted(msText(s->cpuAvgMs).c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(msText(s->gpu[app::kPassTotal].samples ? s->gpu[app::kPassTotal].p50Ms : -1).c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(s->bottleneck.c_str());
        ImGui::TableNextColumn(); ImGui::TextColored(reach > 0 ? kPassCol : reach == 0 ? failCol() : mutedCol(), "%s", reach > 0 ? "yes" : reach == 0 ? "no" : "not known");
    }
    ImGui::EndTable();
}

void doneWaits(const BenchState& b) {
    if (b.responses.empty()) { ImGui::TextDisabled("No waits in this run."); return; }
    if (!ImGui::BeginTable("##benchWaits", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) return;
    for (const char* h : {"Wait", "Middle", "Worst", "Worst frame"}) ImGui::TableSetupColumn(h);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const app::BenchResponse& r : b.responses) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(r.id.c_str());
        ImGui::TableNextColumn(); ImGui::Text("%.0f ms", app::benchMiddle(r.ms));
        ImGui::TableNextColumn(); ImGui::TextColored(r.capped ? failCol() : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.0f ms%s", app::benchWorst(r.ms), r.capped ? " (capped)" : "");
        ImGui::TableNextColumn(); ImGui::Text("%.1f ms", app::benchWorst(r.worstFrameMs));
    }
    ImGui::EndTable();
}

void doneIdle(const BenchState& b) {
    if (b.idle.empty()) { ImGui::TextDisabled("No rests in this run."); return; }
    if (!ImGui::BeginTable("##benchIdle", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
    for (const char* h : {"At rest", "Processor", "Redraws", "Worker", "Verdict"}) ImGui::TableSetupColumn(h);
    ImGui::TableHeadersRow();
    for (const app::BenchIdle& i : b.idle) {
        const bool busy = app::benchIdleBusy(i);
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(i.id.c_str());
        ImGui::TableNextColumn(); if (i.cpuShare >= 0) ImGui::Text("%.0f %% of a thread", 100.0 * i.cpuShare * std::max(1, i.threads)); else ImGui::TextUnformatted("-");
        ImGui::TableNextColumn(); ImGui::Text("%ld%s", i.redraws, i.animated ? " (moving by design)" : "");
        ImGui::TableNextColumn(); ImGui::TextUnformatted(i.workerBusy ? "busy" : "idle");
        ImGui::TableNextColumn(); ImGui::TextColored(busy ? failCol() : kPassCol, "%s", busy ? "busy" : "quiet");
    }
    ImGui::EndTable();
}

void donePasses(const BenchState& b) {
    if (!b.env.gpuTimer) { ImGui::TextDisabled("No GPU times in this run (%s).", b.env.gpuCheck.empty() ? "the timer was not available" : b.env.gpuCheck.c_str()); return; }
    if (!b.env.gpuReliable) ImGui::TextColored(failCol(), "The GPU timer's check failed: %s", b.env.gpuCheck.c_str());
    if (!ImGui::BeginTable("##benchPasses", 1 + app::kBenchPasses, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("Scene (p50 / p99 ms)");
    for (int p = 0; p < app::kBenchPasses; p++) ImGui::TableSetupColumn(app::benchPassName(p));
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const app::BenchScene& s : b.results) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(s.id.c_str());
        for (int p = 0; p < app::kBenchPasses; p++) {
            ImGui::TableNextColumn();
            if (s.gpu[p].samples > 0) ImGui::Text("%s / %s", msText(s.gpu[p].p50Ms).c_str(), msText(s.gpu[p].p99Ms).c_str()); else ImGui::TextDisabled("-");
        }
    }
    ImGui::EndTable();
}

void doneCompare(const BenchState& b) {
    if (!b.havePrev) { ImGui::TextWrapped("%s", b.prevWhy.empty() ? "No earlier run to compare with." : b.prevWhy.c_str()); return; }
    ImGui::TextWrapped("Against %s. + is better. WARN from %.0f %% worse, REGRESS from %.0f %% worse.", b.prevPath.c_str(), app::kBenchWarnPct, app::kBenchRegressPct);
    if (!ImGui::BeginTable("##benchCompare", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) return;
    for (const char* h : {"Item", "Measure", "Before", "Now", "Change"}) ImGui::TableSetupColumn(h);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const app::BenchDelta& d : b.deltas) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(d.id.c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(d.metric.c_str());
        ImGui::TableNextColumn(); ImGui::Text("%.2f", d.before);
        ImGui::TableNextColumn(); ImGui::Text("%.2f", d.after);
        ImGui::TableNextColumn();
        const ImVec4 c = d.verdict == app::BenchVerdict::Regress ? failCol() : d.betterPct >= 0 ? kPassCol : ImGui::GetStyleColorVec4(ImGuiCol_Text);
        ImGui::TextColored(c, "%+.1f %% %s", d.betterPct, app::benchVerdictName(d.verdict));
    }
    ImGui::EndTable();
}

void doneGuards(const BenchState& b) {
    const std::size_t at = b.text.find("\nThe card programs' guards");
    ImGui::TextWrapped("%s", at == std::string::npos ? "No guards listed." : b.text.substr(at + 1).c_str());
    if (!b.env.startParts.empty()) ImGui::TextWrapped("Start: %s", b.env.startParts.c_str());
    ImGui::TextWrapped("GPU timer: %s", b.env.gpuCheck.empty() ? "not checked" : b.env.gpuCheck.c_str());
}
}  // namespace

void benchmarkWindow(AppState& app) {
    if (!app.bench) return;
    auditNote(std::string("benchstage ") + std::to_string(static_cast<int>(app.bench->stage)) + " running=" + std::to_string(app.benchRunning ? 1 : 0));
    BenchState& b = *app.bench;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float fs = ImGui::GetFontSize();
    const ImGuiWindowFlags fl = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    const bool esc = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    // The live HUD is a small modal box in the corner: while it is open ImGui ignores every other window. The picture is not ImGui, so main.cpp also drops
    // its wheel, drag, click and key handling (app::labInputAllowed). The dim behind a modal is clear there, so the picture stays as it is.
    static const char* const kRunBox = "##benchrun";
    const bool running = b.stage == BenchState::Stage::Running;
    bool cancel = running && esc;
    if (running || ImGui::IsPopupOpen(kRunBox)) {
        if (running && !ImGui::IsPopupOpen(kRunBox)) ImGui::OpenPopup(kRunBox);
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 12 * fs / 16, vp->WorkPos.y + 12 * fs / 16), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.80f);
        if (ImGui::BeginPopupModal(kRunBox, nullptr, fl | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav)) {
            panelDecor(app::PanelKind::Floating);
            if (running) {
                const app::BenchRun& r = *b.run;
                if (b.phase == 0 && !b.gpuChecked) ImGui::TextUnformatted("Preparing the benchmark ...");
                else if (b.phase == 0 && r.sceneCount() > 0) {
                    const int k = std::min(r.scene(), r.sceneCount() - 1);
                    ImGui::Text("Scene %d of %d: %s", k + 1, r.sceneCount(), sceneText(b.list[std::size_t(k)].scene).id.c_str());
                    ImGui::Text("%s  %.1f s", r.measuring() ? "Counting" : "Warming up", r.sceneElapsedS());
                    const double p50 = r.liveP50Ms(), cpu = r.liveCpuMs(), gpu = r.liveGpuMs();
                    ImGui::Text("p50 %s fps   CPU %s ms   GPU %s ms", p50 > 0 ? fpsText(1000.0 / p50).c_str() : "-", msText(cpu).c_str(), msText(gpu).c_str());
                } else if (b.phase == 1 && b.wAt < int(b.waits.size())) {
                    ImGui::Text("Wait %d of %d: %s", b.wAt + 1, int(b.waits.size()), waitText(b.waits[std::size_t(b.wAt)]).id.c_str());
                    ImGui::Text("Try %d of %d", b.wTry + 1, waitText(b.waits[std::size_t(b.wAt)]).repeats);
                } else if (b.phase == 2 && b.rAt < int(b.rests.size())) {
                    ImGui::Text("At rest %d of %d: %s", b.rAt + 1, int(b.rests.size()), idleText(b.rests[std::size_t(b.rAt)]).id.c_str());
                    ImGui::TextUnformatted(b.rStage == 2 ? "Counting" : "Waiting for the finished picture");
                }
                {   int allTries = 0, doneTries = b.wTry;
                    for (std::size_t q = 0; q < b.waits.size(); q++) { allTries += waitText(b.waits[q]).repeats; if (int(q) < b.wAt) doneTries += waitText(b.waits[q]).repeats; }
                    const double total = r.totalS() + allTries * app::kBenchResponsePlanS + double(b.rests.size()) * app::kBenchIdlePlanS;
                    const double done = r.doneS() + (b.phase >= 1 ? doneTries * app::kBenchResponsePlanS : 0) + (b.phase >= 2 ? b.rAt * app::kBenchIdlePlanS : 0);
                    ImGui::ProgressBar(float(total > 0 ? std::min(1.0, done / total) : 1.0), ImVec2(22 * fs, 0)); }
                ImGui::TextDisabled("Locked until the test ends. Esc stops it.");
                if (ImGui::Button("Cancel")) cancel = true;
            }
            if (cancel || !running) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    if (cancel) { finish(app, b, true); return; }
    if (b.stage == BenchState::Stage::Closed) return;
    if (b.stage == BenchState::Stage::Ask) {
        {   // centred in the part below the top bar and never taller than it
            const float top = shellTopBarH(), room = vp->WorkSize.y - top - 16 * fs / 16;
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + top + (vp->WorkSize.y - top) * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(std::min(34 * fs, vp->WorkSize.x * 0.95f), 0), ImGuiCond_Always);
            ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, std::max(100.0f, room)));
        }
        bool open = true;
        pushFloatStyle();
        const bool shown = ImGui::Begin("Benchmark###bench", &open, fl);
        popFloatStyle();
        if (shown) {
            panelDecor(app::PanelKind::Floating);
            const app::BenchProfile p = profileOf(b);
            const std::string lf = labFilterOf(b);
            ImGui::TextUnformatted("Profile");
            static const char* const names[3] = {"Quick", "Standard", "Full"};
            for (int k = 0; k < 3; k++) {
                if (k) ImGui::SameLine();
                ImGui::RadioButton(names[k], &b.profile, k);
                const std::string pid = std::string("bench.profile.") + app::benchProfileName(static_cast<app::BenchProfile>(k));
                noteItem(pid.c_str());
                auditRect(pid.c_str(), ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y, ImGui::GetItemRectSize().x, ImGui::GetItemRectSize().y);
            }
            {   const std::vector<std::string>& labs = app::benchLabs();
                const std::string cur = b.labFilter < 0 ? std::string("Every lab") : labs[std::size_t(b.labFilter)];
                ImGui::SetNextItemWidth(12 * fs);
                if (ui::BeginCombo("Lab", cur.c_str())) {
                    if (ImGui::Selectable("Every lab", b.labFilter < 0)) b.labFilter = -1;
                    for (std::size_t i = 0; i < labs.size(); i++) if (ImGui::Selectable(labs[i].c_str(), b.labFilter == int(i))) b.labFilter = int(i);
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(6 * fs);
                ImGui::SliderInt("Repeats", &b.repeats, 1, 3, "%dx"); }
            const std::vector<int> sc = app::benchProfileScenes(p, lf), wt = app::benchProfileWaits(p, lf), id = app::benchProfileIdle(p, lf);
            const double planned = app::benchPlannedS(p, lf, b.repeats);
            ImGui::TextWrapped("%d scenes (%.1f s of warm-up that is not counted, then %.1f s counted, each moving as you would move it), %d waits for a finished picture "
                               "and %d labs left alone for %.0f s. About %.1f minutes%s.", int(sc.size()), app::kBenchWarmupS, app::kBenchMeasureS, int(wt.size()), int(id.size()), app::kBenchIdleS,
                               planned / 60, b.repeats > 1 ? (", " + std::to_string(b.repeats) + " times").c_str() : "");
            static float bodyH = 0;
            const float buttonsH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
            const float room = std::max(60.0f, std::min(vp->WorkSize.y * 0.92f, vp->Size.y - std::max(0.0f, shellTopBarH()) - 2 * 8.0f) - ImGui::GetCursorPosY() - buttonsH - ImGui::GetStyle().ItemSpacing.y);
            ImGui::BeginChild("##benchBody", ImVec2(0, bodyH > 0 ? std::min(bodyH, room) : room), ImGuiChildFlags_None);
            for (int i : sc) { ImGui::Bullet(); ImGui::TextWrapped("%s  %s", sceneText(i).id.c_str(), sceneText(i).name.c_str()); }   // 0.125.0: wrapped (long names ran past the right edge)
            ImGui::Spacing();
            ImGui::TextWrapped("VSync is off during the scenes (on for the waits and the rest), and the picture is drawn at the size it has now. Close other programs for the "
                               "most useful number. Do not move or resize the window: that stops the test. Your settings, the labs, the pages and the panels are put back when it ends, and Esc stops it.");
            bodyH = ImGui::GetCursorPosY();
            ImGui::EndChild();
            const char* blocked = whyNot(app);
            if (blocked) ImGui::BeginDisabled();
            const bool startClicked = ImGui::Button("Start");
            if (blocked) ImGui::EndDisabled();
            if (blocked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ui::SetTooltip("%s", blocked);
            noteItem("bench.start");
            auditRect("bench.start", ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y, ImGui::GetItemRectSize().x, ImGui::GetItemRectSize().y);
            if (startClicked && !blocked) begin(app);
            if (blocked) { ImGui::SameLine(); ImGui::TextDisabled("%s", blocked); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || esc) b.stage = BenchState::Stage::Closed;
            auditRect("win.benchmark", ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowWidth(), ImGui::GetWindowHeight());
        }
        ImGui::End();
        if (!open) b.stage = BenchState::Stage::Closed;
    } else if (b.stage == BenchState::Stage::Done) {
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(60 * fs, vp->WorkSize.x * 0.97f), std::min(36 * fs, vp->WorkSize.y * 0.92f)), ImGuiCond_Appearing);
        bool open = true;
        pushFloatStyle();
        const bool shown = ImGui::Begin("Benchmark result###bench", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        popFloatStyle();
        if (shown) {
            panelDecor(app::PanelKind::Floating);
            ImGui::TextWrapped("%s, %s, Vulkan %s; %s", b.env.gpu.c_str(), b.env.vendor.c_str(), b.env.glVersion.c_str(), b.env.cpu.empty() ? "processor not available" : b.env.cpu.c_str());
            ImGui::TextWrapped("Profile %s%s, window %d x %d, picture %d x %d pixels%s, screen %.0f Hz", app::benchProfileName(b.env.profile), b.env.labFilter.empty() ? "" : (", " + b.env.labFilter).c_str(),
                               b.env.windowW, b.env.windowH, b.env.pictureW, b.env.pictureH, b.env.fullscreen ? ", full screen" : "", b.env.refreshHz);
            const float footH = 2 * ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing();
            ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, vec(look().w.line));
            if (ImGui::BeginTabBar("##benchTabs")) {
                const auto tab = [&](const char* name, void (*draw)(const BenchState&)) {
                    if (ImGui::BeginTabItem(name)) {
                        ImGui::BeginChild("##tabBody", ImVec2(0, -footH), ImGuiChildFlags_None);
                        draw(b);
                        ImGui::EndChild();
                        ImGui::EndTabItem();
                    }
                };
                tab("Scenes", doneScenes);
                tab("Waits", doneWaits);
                tab("At Rest", doneIdle);
                tab("GPU Passes", donePasses);
                tab("Compare", doneCompare);
                tab("Guards", doneGuards);
                ImGui::EndTabBar();
            }
            ImGui::PopStyleColor();
            ImGui::PushStyleColor(ImGuiCol_Text, b.noteFailed ? vec(look().w.danger) : vec(look().w.muted));
            ImGui::TextWrapped("%s", b.note.c_str());
            ImGui::PopStyleColor();
            if (ImGui::Button("Copy Summary")) SDL_SetClipboardText(b.summary.c_str());
            ImGui::SameLine();
            if (ImGui::Button("Copy full result")) SDL_SetClipboardText(b.text.c_str());
            ImGui::SameLine();
            if (b.folder.empty()) ImGui::BeginDisabled();
            if (ImGui::Button("Open Folder")) {
                std::string f = b.folder;
                for (char& ch : f) if (ch == '\\') ch = '/';
                const std::string url = (f.rfind("/", 0) == 0 ? "file://" : "file:///") + f;
                SDL_OpenURL(url.c_str());
            }
            if (b.folder.empty()) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Close") || esc) open = false;
        }
        ImGui::End();
        if (!open) { b.stage = BenchState::Stage::Closed; b.text.clear(); b.summary.clear(); }
    }
}

}  // namespace ui
