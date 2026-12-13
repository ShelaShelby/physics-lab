#include "app/realistic.h"
#include "ui/realest.h"
#include "ui/benchmark.h"
#include "orbit/sunspots.h"
#include "orbit/sun_photo.h"
#include "orbit/alphacen.h"
#include "ui/reading.h"
#include "ui/shell.h"
#include "ui/shell_test.h"
#include "ui/style_draw.h"
#include "atom/atom_card_paths.h"
#include "molecule/molecule_card_paths.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "app/gpu_guard.h"
#include "app/bench.h"
#include "app/frame_cost.h"
#include "app/bench_scenes.h"
#include "app/gpu_timer.h"
#include "app/shell.h"
#include "app/shot.h"
#include "atom/atom_bench.h"
#include "blackhole/bench_settings.h"
#include "atom/atom_core.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "molecule/density.h"
#include "molecule/molecule.h"
#include "molecule/vibration.h"
#include "orbit/belts.h"
#include "orbit/comet_tail.h"
#include "orbit/solar_data.h"
#include "orbit/ring_check.h"
#include "orbit/lines_check.h"
#include "molecule/surface_check.h"
#include "atom/classic_check.h"
#include "atom/nucdens_check.h"
#include "orbit/units.h"
#include "render/renderer2d.h"
#include "render/vk_backend.h"
#include "ui/app_pages.h"
#include "ui/changelog.h"
#include "ui/data_panel.h"
#include "ui/celestial_panel.h"
#include "collider/cherenkov.h"
#include "ui/collider_discovery.h"
#include "ui/collider_runner.h"
#include "ui/porkchop_runner.h"
#include "ui/fonts.h"
#include "ui/journey_dates.h"
#include "ui/look.h"
#include "ui/orbit_actions.h"
#include "ui/shot.h"
#include "ui/sysinfo.h"

namespace ui {

// 0.68.1 (test switch): PL_BENCH_CAP seconds instead of the app's 15 s, for a software renderer that fills the clouds in more than 15 s; the app's own value stays 15 s
namespace {
double responseCapS() { static const double v = SDL_getenv("PL_BENCH_CAP") ? std::atof(SDL_getenv("PL_BENCH_CAP")) : app::kBenchResponseCapS; return v; }

constexpr int kStressBeltScale = 8;      // orbit.rocks8: 8 times the rocks of orbit.heaviest
constexpr double kPi = 3.14159265358979323846;
constexpr int64_t kEclipseMs = 1786556760000LL;   // 12 Aug 2026 17:46 UTC: the app's own Moon puts its shadow on Earth (gamma 0.90; tests/test_app.cpp testBenchEclipseDate)

const app::BenchSceneText& sceneText(int i) { return app::benchSceneTexts()[std::size_t(i)]; }
double envNum(const char* name, double def) { const char* v = SDL_getenv(name); return v ? std::atof(v) : def; }
bool envHas(const char* name) { return SDL_getenv(name) != nullptr; }

// ---- 0.56.1: the zoom, distance and field of view of the new scenes (the heaviest of four tried within the controls' range, REPORT 0.56.1) ----
// PL_BENCH_ZOOM (development: the trials) replaces the scene's zoom (the Black Hole Lab's: "distance,fov").
constexpr double kSaturnZoom = 4.1, kEarthZoom = 5.5, kSkyZoom = 0.0;
constexpr double kDensityZoom = 1.6, kSpaceZoom = 4.0;           // the Molecule Lab's zoom factor (its control: 0.3 to 8)
double zoomOr(double z) { return envHas("PL_BENCH_ZOOM") ? envNum("PL_BENCH_ZOOM", z) : z; }

void commonSetup(AppState& app) {
    app.paused = false;
    app.vsync = false;
    app.pane = 0;
    app.learn = 0; app.atomLearn = 0; app.molLearn = 0; app.bhLearn = 0; app.coLearn = 0; app.showSettings = app.showAbout = app.showHistory = false;
    if (app.journey.active) journeyStop(app);
    app.set.realPlanets = false; app.sys.setRealPlanets(false);   // Simple planet physics unless the scene says Real, so the numbers stay comparable
    if (dataOpen()) dataClose();
}

int bodyId(const AppState& app, const char* name) {
    for (const orbit::Body& b : app.sys.bodies) if (b.name == name) return b.id;
    return -1;
}

void orbitHeaviest(AppState& app) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);                                   // the Solar System today
    orbit::ViewSettings& s = app.set;
    s = orbit::ViewSettings();                           // (Planet physics: Simple)
    s.view3D = true; s.trueScale = true; s.fullTrails = true;
    s.moons = s.dwarfs = s.comets = s.belts = s.far = true;
    s.sky = orbit::SkyMode::Full;
    s.cons = orbit::ConsMode::LinesAndNames;
    s.tspeed = units::kTspeedMax;                 // fastest time
    app.view = orbit::OrbitView();
    app.view.yaw = 0.6; app.view.pitch = 1.0; app.view.spin = false;
    setZoom(app, 0.0);
}
void orbitStress(AppState& app) { orbitHeaviest(app); app.sys.belts = orbit::makeBelts(app.sys.epochMs, kStressBeltScale); }

// a planet close up, followed, time stopped: Saturn, or Earth on the eclipse's date
void orbitClose(AppState& app, const char* body, double zoom) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);
    if (std::string(body) == "Earth") jumpToDate(app, kEclipseMs);
    app.set = orbit::ViewSettings();
    app.set.view3D = true; app.set.trueScale = true; app.set.moons = true;
    app.view = orbit::OrbitView();
    app.view.spin = false;
    app.paused = true;
    const int id = bodyId(app, body);
    if (id >= 0) app.view.select({orbit::Selection::Body, id}, true);
    app.view.ox = app.view.oy = 0;
    setZoom(app, zoomOr(zoom));
}
// 0.85.0 (the outside review, R1-R4): True sunlight with Neptune and Earth followed in turn; the Sun close up on a spotted day, then Earth in the Moon's shadow;
// the Oort cloud's model dots zoomed out to 100,000 AU
constexpr int64_t kSpotDayMs = 1715299200000LL;   // 10 May 2024 00:00 UTC: NOAA's Solar Region Summary of that date lists 7 sunspot groups
constexpr double kNeptuneZoom = 3.9, kSunZoom = 2.6, kOortZoom = -4.4;
void orbitTrueLight(AppState& app) { orbitClose(app, "Neptune", kNeptuneZoom); app.set.trueLight = true; }
void orbitSunClose(AppState& app) {
    orbitClose(app, "Saturn", kSaturnZoom);
    jumpToDate(app, kSpotDayMs);
    app.view.select({orbit::Selection::Star}, true);
    app.view.ox = app.view.oy = 0;
    setZoom(app, zoomOr(kSunZoom));
}
// 0.94.0: orbit.sun_surface: the Sun from the closest the camera may come (1.5 radii, as orbitTrueLightStars), 10 May 2024, time running at 1 minute a second,
// NASA's photo held off (the drawn surface, its granulation in every pixel, is the heavier picture)
void orbitSunSurface(AppState& app) {
    orbitClose(app, "Saturn", kSaturnZoom);
    jumpToDate(app, kSpotDayMs);
    app.view.select({orbit::Selection::Star}, true);
    app.view.ox = app.view.oy = 0;
    const double W = app.canvasW > 0 ? app.canvasW : 1280, H = app.canvasH > 0 ? app.canvasH : 800;
    setZoom(app, zoomOr(std::log10(orbit::focalFor(H) / (1.5 * units::kSunRadius) * 34 * units::kSimLength / std::min(W, H)) - 1e-9));
    app.set.tspeed = std::log10(60.0 / units::kSimTime);    // 1 real second = 60 simulated seconds
    app.paused = false;
    orbit::SunPhotoSource::get().hold(true);
}
void orbitOortRegion(AppState& app) { orbitHeaviest(app); setZoom(app, zoomOr(kOortZoom)); }
// 0.86.0: orbit.true_light_stars: True sunlight, Stars Full, Neptune followed from the closest zoom the camera may come (1.5 radii, as orbitFlyby): the exposure
// set for Neptune, the most stars of the planets' exposures (orbit/star_light.h; their number does not depend on the zoom: the 3D camera's focal length is fixed)
void orbitTrueLightStars(AppState& app) {
    orbitClose(app, "Neptune", kNeptuneZoom);
    app.set.trueLight = true;
    app.set.sky = orbit::SkyMode::Full;
    const int id = bodyId(app, "Neptune");
    double R = 0;
    for (const orbit::Body& b : app.sys.bodies) if (b.id == id) R = b.radius;
    const double W = app.canvasW > 0 ? app.canvasW : 1280, H = app.canvasH > 0 ? app.canvasH : 800;
    const double cap = R > 0 ? std::log10(orbit::focalFor(H) / (1.5 * R) * 34 * units::kSimLength / std::min(W, H)) : kNeptuneZoom;
    setZoom(app, zoomOr(cap - 1e-9));               // (PL_BENCH_ZOOM: another zoom, for the trials)
}
// 0.96.0: orbit.jupiter_limb: Jupiter from the closest zoom the camera may come (1.5 radii, as orbitTrueLightStars), True sunlight: the ball fills the picture and
// every pixel goes through Jupiter's own law (render/giant_photometry.h)
void orbitJupiterLimb(AppState& app) {
    orbitClose(app, "Jupiter", 3.4);
    app.set.trueLight = true;
    const int id = bodyId(app, "Jupiter");
    double R = 0;
    for (const orbit::Body& b : app.sys.bodies) if (b.id == id) R = b.radius;
    const double W = app.canvasW > 0 ? app.canvasW : 1280, H = app.canvasH > 0 ? app.canvasH : 800;
    const double cap = R > 0 ? std::log10(orbit::focalFor(H) / (1.5 * R) * 34 * units::kSimLength / std::min(W, H)) : 3.4;
    setZoom(app, zoomOr(cap - 1e-9));               // (PL_BENCH_ZOOM: another zoom, for the trials)
}
// 0.75.0: Saturn from the closest zoom the camera may come (1.5 radii: orbit_view.cpp zoomCapFor), every extra on, time stopped (orbit.flyby)
void orbitFlyby(AppState& app) {
    orbitClose(app, "Saturn", kSaturnZoom);
    orbit::ViewSettings& s = app.set;
    s.fullTrails = true; s.moons = s.dwarfs = s.comets = s.belts = s.far = s.orbits = true;
    s.sky = orbit::SkyMode::Full; s.cons = orbit::ConsMode::LinesAndNames;
    const int id = bodyId(app, "Saturn");
    double R = 0;
    for (const orbit::Body& b : app.sys.bodies) if (b.id == id) R = b.radius;
    const double W = app.canvasW > 0 ? app.canvasW : 1280, H = app.canvasH > 0 ? app.canvasH : 800;
    const double cap = R > 0 ? std::log10(orbit::focalFor(H) / (1.5 * R) * 34 * units::kSimLength / std::min(W, H)) : kSaturnZoom;
    setZoom(app, zoomOr(cap - 1e-9));               // (PL_BENCH_ZOOM: another zoom, for the trials)
}
// 0.78.0: comet Hale-Bopp at its perihelion on the lab's orbit (orbit.comet_tails): followed, 3D, every comet on, time running at 1 day a second; the zoom
// the closest that shows its whole dust tail: the farthest grain (orbit/comet_tail.h, the oldest release of the largest beta) at 0.3 of the picture's
// smaller side from the head (px = min(W, H) / 34 x 10^zoom / kSimLength at the target, orbit_view.cpp)
void orbitCometTails(AppState& app) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);
    const orbit::CometData* hb = nullptr;
    for (std::size_t i = 0; i < orbit::kCometCount; i++) if (std::string(orbit::kComets[i].name) == "Hale\xE2\x80\x93" "Bopp") hb = &orbit::kComets[i];
    const double jd = hb ? hb->perihelionJD : 2450537.134907144;
    jumpToDate(app, static_cast<int64_t>(std::llround((jd - 2440587.5) * 86400000.0)));
    app.set = orbit::ViewSettings();
    app.set.view3D = true; app.set.trueScale = true; app.set.comets = true;
    app.set.tspeed = std::log10(units::kDay / units::kSimTime);          // 1 simulated day a second
    app.view = orbit::OrbitView();
    app.view.spin = false;
    app.paused = false;
    const int id = bodyId(app, "Hale\xE2\x80\x93" "Bopp");
    if (id >= 0) app.view.select({orbit::Selection::Body, id}, true);
    app.view.ox = app.view.oy = 0;
    double reach = 0.2 * units::kAU;
    if (hb) {
        orbit::tail::CometGrains g;
        g.update(*hb, jd);
        orbit::Vec3 far;
        if (g.farthest(far)) reach = orbit::length(far * units::kAU - orbit::cometState(*hb, jd).pos);
    }
    setZoom(app, zoomOr(std::log10(0.3 * 34 * units::kSimLength / reach)));
}
void orbitRealFast(AppState& app) {
    orbitHeaviest(app);
    app.set.realPlanets = true; app.set.relativity = true;   // the main loop switches the Solar System to Real (n-body) from this
}
void orbitSky(AppState& app) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);
    orbit::ViewSettings& s = app.set;
    s = orbit::ViewSettings();
    s.view3D = true; s.sky = orbit::SkyMode::Full; s.cons = orbit::ConsMode::LinesAndNames;
    s.moons = s.dwarfs = s.comets = s.belts = s.far = false;   // the sky is the picture
    app.view = orbit::OrbitView();
    app.view.spin = false;
    app.paused = true;
    setZoom(app, zoomOr(kSkyZoom));
}
// 0.73.0: the Alpha Centauri system (orbit.alphacen): the whole system to Proxima's planets and back, the camera turning (the zooms tried: REPORT 0.73.0)
constexpr double kAcZoomFar = -3.6, kAcZoomNear = 4.0, kAcZoomPeriodS = 8.0;   // (4.0: Proxima fills the picture; the hardest of -3.6, -1, 2 and 4 on the box, REPORT 0.73.0)
void orbitAlphaCen(AppState& app) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);
    orbit::ViewSettings& s = app.set;
    s = orbit::ViewSettings();
    s.alphaCen = true;
    s.view3D = true; s.sky = orbit::SkyMode::Full; s.cons = orbit::ConsMode::LinesAndNames;
    s.tspeed = units::kTspeedMax;
    app.view = orbit::OrbitView();
    app.view.select(orbit::Selection{orbit::Selection::ACen, 0, orbit::acen::Proxima}, true);
    app.paused = false;
    setZoom(app, zoomOr(kAcZoomFar));
}
void orbitJourney(AppState& app) {
    commonSetup(app);
    app.lab = 0;
    resetToToday(app);
    app.set = orbit::ViewSettings();
    app.set.view3D = false;
    app.view = orbit::OrbitView();
    journeyStart(app);
}

// ---- the Molecule Lab ----
int moleculeIndex(const char* id) {
    for (int i = 0; i < molecule::count(); i++) if (molecule::get(i).id == id) return i;
    return 0;
}
int mostAtoms(bool needDensity) {
    int best = 0; std::size_t n = 0;
    for (int i = 0; i < molecule::count(); i++) {
        const molecule::Molecule& m = molecule::get(i);
        std::size_t sz = 0;
        if (needDensity && !molecule::dens::embedded(m.id, sz)) continue;
        if (m.atoms.size() > n) { n = m.atoms.size(); best = i; }
    }
    return best;
}
void moleculeSetup(AppState& app, app::BenchKind k) {
    commonSetup(app);
    app.lab = molecule::kLabIndex;
    molecule::MoleculeLab& M = app.molecule;
    M = molecule::MoleculeLab();
    M.set.spin = false; M.set.labels = true;
    const int which = k == app::BenchKind::MoleculeVibDensity ? moleculeIndex("H2O") : mostAtoms(k == app::BenchKind::MoleculeDensity);
    M.choose(which);
    M.resetView();
    if (k == app::BenchKind::MoleculeSpaceVib) {
        M.setStyle(molecule::Style::SpaceFill);
        M.vibSize = 1; M.vibPlaying = true; M.setVib(0);
    } else {
        M.setStyle(molecule::Style::Realistic);
        M.set.realDots = molecule::kRealDots[3]; M.set.realShow = 0; M.set.realPot = true;
        if (k == app::BenchKind::MoleculeVibDensity) {
            int mode = 0;
            while (mode < int(molecule::vib::modes(M.mol().id).size()) && !molecule::dens::vibDensity(M.mol().id, mode)) mode++;
            M.vibPlaying = true; M.setVib(mode);
        }
    }
    M.set.cam.zoom = zoomOr(k == app::BenchKind::MoleculeSpaceVib ? kSpaceZoom : kDensityZoom);
}

// ---- the Black Hole Lab ----
void blackholeScene(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);       // with the gas disc, 10 degrees above it
    blackhole::setDistance(app.blackhole, 20);
    app.blackhole.pitch = 80 * kPi / 180;
    blackhole::setSpin(app.blackhole, 0.9);                              // the spinning hole (its fine table made first: turning needs no new one)
    app.blackholeView.makeFineNow(app.blackhole);
}
void blackholeExtreme(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
    blackhole::setSpin(app.blackhole, 0);
}

// 0.58.0: blackhole.all_light: Light: All light on the spinning hole; PL_BENCH_ZOOM="distance,fov" to try other views (REPORT 0.58.0)
void blackholeAllLight(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
    app.blackhole.allLight = true;
    double d = 20, f = 90;                                               // the hardest of five views tried (REPORT 0.58.0)
    if (envHas("PL_BENCH_ZOOM")) std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &d, &f);
    blackhole::setDistance(app.blackhole, d); blackhole::setFov(app.blackhole, f);
    app.blackhole.pitch = 80 * kPi / 180;
    blackhole::setSpin(app.blackhole, 0.9);
    app.blackholeView.makeFineNow(app.blackhole);
}

// 0.72.0: blackhole.moving_gas: the moving gas (clump and patches) at the fastest rate, Real, spin 0.9, the hardest view tried (REPORT 0.72.0; closer views
// show more shadow and fewer disc pixels; PL_BENCH_ZOOM="dist,fov" tries another)
void blackholeMovingGas(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
    double d = 10, f = 60;                                               // the hardest of five views tried (REPORT 0.72.0)
    if (envHas("PL_BENCH_ZOOM")) std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &d, &f);
    blackhole::setDistance(app.blackhole, d); blackhole::setFov(app.blackhole, f);
    app.blackhole.pitch = 80 * kPi / 180;
    blackhole::setSpin(app.blackhole, 0.9);
    app.blackhole.gasMoving = true; app.blackhole.gasRun = true; app.blackhole.gasClump = true; app.blackhole.gasPattern = true;
    blackhole::setGasRate(app.blackhole, blackhole::kGasRateMax);
    app.blackholeView.makeFineNow(app.blackhole);
}

// 0.79.0: blackhole.disc_streaks: the feeding disc's surface and streaks (Real, spin 0: kLensFS's surface steps and the streaks per crossing), the camera at the
// closest distance the control allows (2.2 GM/c^2, inside the disc's inner edge) with the widest view (360 degrees: every crossing on the screen), 10 degrees
// below the disc (the starting tilt), the streaks at the fastest rate; turning round the axis as moving_gas. PL_BENCH_ZOOM="dist,fov" tries another view.
void blackholeDiscStreaks(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
    double d = blackhole::kDistMin, f = blackhole::kFovMax;
    if (envHas("PL_BENCH_ZOOM")) std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &d, &f);
    blackhole::setDistance(app.blackhole, d); blackhole::setFov(app.blackhole, f);
    app.blackhole.gasMoving = true; app.blackhole.gasRun = true; app.blackhole.gasClump = true; app.blackhole.gasPattern = true;
    blackhole::setGasRate(app.blackhole, blackhole::kGasRateMax);
    app.blackholeView.makeFineNow(app.blackhole);
}

// 0.82.0: blackhole.circle_spin: a feeding hole (the disc on) spinning at 0.9, Real, the starting 45-degree view, 10 degrees above the disc, at the closest
// distance where the shadow leaves part of the picture (lab.h shadowFillsPicture, checked at the tilts the scene reaches: 80 to 100 degrees from the axis). The
// shadow fills the picture closer in, and there is nothing to circle but black. PL_BENCH_ZOOM="dist,fov" tries another view.
void blackholeCircleSpin(AppState& app) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    app.blackhole = blackhole::settingsDefaults();
    blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
    blackhole::setSpin(app.blackhole, 0.9);
    const double cx = app.bhFreeW > 0 ? app.bhFreeX + app.bhFreeW / 2 : app.canvasW / 2, cy = app.bhFreeH > 0 ? app.bhFreeY + app.bhFreeH / 2 : app.canvasH / 2;
    double d = blackhole::kDistMin;
    for (; d < 100; d *= 1.02) {
        blackhole::Settings t = app.blackhole;
        blackhole::setDistance(t, d);
        bool fills = false;
        for (double deg : {80.0, 90.0, 100.0}) { t.pitch = deg * kPi / 180; fills = fills || blackhole::shadowFillsPicture(t, app.canvasW, app.canvasH, cx, cy); }
        if (!fills) break;
    }
    blackhole::setDistance(app.blackhole, d);
    if (envHas("PL_BENCH_ZOOM")) { double z = 0, f = 0; if (std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &z, &f) == 2) { blackhole::setDistance(app.blackhole, z); blackhole::setFov(app.blackhole, f); } }
    app.blackhole.pitch = 80 * kPi / 180;
    app.blackholeView.makeFineNow(app.blackhole);
}

SDL_Window* g_window = nullptr;                  // (the window and the Vulkan backend: benchmarkUse)
render::VkBackend* g_vk = nullptr;

// ---- 0.83.0: the new hard scenes (the owner's job of 24 Nov 2026) ----
bool isBlackHoleKind(app::BenchKind k) {
    using K = app::BenchKind;
    return k == K::BlackHole || k == K::BlackHoleExtreme || k == K::BlackHoleAllLight || k == K::BlackHoleMovingGas ||
           k == K::BlackHoleDiscStreaks || k == K::BlackHoleCircleSpin || k == K::BlackHoleDolly || k == K::BlackHoleOverPoles ||
           k == K::BlackHoleEverything || k == K::BlackHoleEdgeOn || k == K::UiSettingsOverBlackHole || k == K::UiResizeBlackHole || k == K::BlackHoleCloseSpin || k == K::BlackHoleThickSpin || k == K::BlackHoleEquations || k == K::BlackHoleRetroRadii;
}
// blackhole.dolly_spin, over_poles, everything, edge_on, ui.resize_blackhole: the lab's settings from blackhole/bench_settings.h (tested in test_app);
// frameScene then moves the camera. PL_BENCH_LIGHT=all: blackhole.everything with All light; PL_BENCH_ZOOM="dist,fov": another view (the trials)
void blackholeBench(AppState& app, const char* id) {
    commonSetup(app);
    app.lab = blackhole::kLabIndex;
    bool ok = false;
    app.blackhole = blackhole::benchSettings(id, envHas("PL_BENCH_LIGHT") && std::string(SDL_getenv("PL_BENCH_LIGHT")) == "all", ok);
    double d = 0, f = 0;
    if (envHas("PL_BENCH_ZOOM") && std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &d, &f) == 2) { blackhole::setDistance(app.blackhole, d); blackhole::setFov(app.blackhole, f); }
    if (app.blackhole.spin > 0) app.blackholeView.makeFineNow(app.blackhole);
}
// orbit.saturn_real_fast: orbit.flyby with Planet physics Real, relativity and the fastest time
void orbitSaturnRealFast(AppState& app) {
    orbitFlyby(app);
    app.paused = false;
    app.set.realPlanets = true; app.set.relativity = true;   // the main loop switches the Solar System to Real (n-body) from this
    app.set.tspeed = units::kTspeedMax;
}
// molecule.live_hot: the molecule with the most atoms among those with vibrations, Live at 1,500 K (molecule.live.hot), Space-filling (Density does not
// offer Live: MoleculeLab::liveOn); PL_BENCH_STYLE=ball tries Ball and stick
void moleculeLiveHot(AppState& app) {
    commonSetup(app);
    app.lab = molecule::kLabIndex;
    molecule::MoleculeLab& M = app.molecule;
    M = molecule::MoleculeLab();
    M.set.spin = false; M.set.labels = true;
    int best = 0; std::size_t n = 0;
    for (int i = 0; i < molecule::count(); i++) {
        const molecule::Molecule& m = molecule::get(i);
        if (!molecule::vib::modes(m.id).empty() && m.atoms.size() > n) { n = m.atoms.size(); best = i; }
    }
    M.choose(best);
    M.resetView();
    const bool ball = envHas("PL_BENCH_STYLE") && std::string(SDL_getenv("PL_BENCH_STYLE")) == "ball";
    M.setStyle(ball ? molecule::Style::BallStick : molecule::Style::SpaceFill);
    M.setLive();
    M.liveK = 1500; M.moveLive();                       // as the button molecule.live.hot
    M.set.cam.zoom = zoomOr(kSpaceZoom);
}
// ui.resize_blackhole: the window as it was at the scene's start, put back after (also when the run stops)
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

// 0.55.5: blackhole.real_move, by the run's clock: in turn turning round the axis, tilting, coming closer, each followed by a rest, at spin 0.9, then the
// same at spin 0 going back. 0.56.1: the slots are 0.65 of 0.55.8's (the counted time is 0.65 of 8 s).
constexpr double kBhK = app::kBenchMeasureS / 8.0;
constexpr double kBhRest = 1.4 * kBhK;
constexpr double kBhMove[6] = {1 * kBhK, 1 * kBhK, 1 * kBhK, 0.5 * kBhK, 0.5 * kBhK, 0.5 * kBhK};
constexpr double kBhSlotEnd[6] = {4.0 / 3 * kBhK, (4.0 / 3 + 1 + 1.4) * kBhK, (4.0 / 3 + 2 * 2.4) * kBhK, (4.0 / 3 + 2 * 2.4 + 0.6) * kBhK, (4.0 / 3 + 2 * 2.4 + 1.2) * kBhK,
                                  (4.0 / 3 + 2 * 2.4 + 1.8) * kBhK};
static_assert(kBhSlotEnd[5] <= app::kBenchMeasureS, "the Black Hole Lab's slots fit into the counted time");

// ---- the GPU timer ----
// For every measured frame two numbers: the time the card was busy on it and the span from its first to its last command, waiting included. They come
// from timestamp queries (0.63.0, render/vk_backend.h benchTimer): the frame's command buffer and the card batches submitted for it, their times summed
// (busy), and the span from the first start to the last end; a frame or two late.
int g_checkLoads = 0;                            // 0.63.1: the known loads the timer check drew (the report's start line)

struct GpuTimer {
    static constexpr int kSlots = 8;
    int active = -1;
    bool ok = false, made = false;
    long framesSkipped = 0;                      // frames whose slots were all still waiting (not measured)
    void make() {
        if (made) return;
        made = true;
        ok = g_vk && g_vk->benchTimer(true);              // (0.63.0)
    }
    void destroy() {
        if (!made) return;
        made = false;
        if (g_vk) g_vk->benchTimer(false);
    }
};

struct GpuSample { double busyMs, spanMs; long tag; };   // 0.75.1: tag: the frame it timed (BenchState::gpuFrameNo), so a frame left out of the count is left out of the card's times too

// Is the card's timer believable on this PC? A known heavy load (many see-through full-picture rectangles) is drawn a few times; the timer
// and a clock (up to the end of the wait) must roughly agree. The load is doubled until it takes about 2 ms.
app::GpuVerdict checkGpuTimer(render::Renderer2D& r, double wPts, double hPts, int fbW, int fbH) {
    if (g_vk) {                                          // 0.63.0: a known load drawn into an image of its own: timestamps against a clock
        double qMed = 0, wMed = 0;
        for (int n = 16; n <= 16384; n *= 2) {
            std::vector<double> qs, ws;
            for (int rep = 0; rep < 9; rep++) {
                r.begin(wPts, hPts);
                for (int k = 0; k < n; k++) r.rect(0, 0, wPts, hPts, render::Color{0.5f, 0.5f, 0.5f, 0.02f});
                double gq = -1, gw = -1;
                g_checkLoads++;
                if (!g_vk->benchLoad(r, fbW, fbH, gq, gw)) { app::GpuVerdict v; v.why = "the timestamps gave no result for the known load"; return v; }
                if (rep >= 2) { qs.push_back(gq); ws.push_back(gw); }
            }
            std::sort(qs.begin(), qs.end()); std::sort(ws.begin(), ws.end());
            qMed = qs[qs.size() / 2]; wMed = ws[ws.size() / 2];
            if (wMed >= 2.0) break;
        }
        return app::judgeGpuTimer(qMed, wMed);
    }
    app::GpuVerdict v; v.why = "no Vulkan";
    return v;
}

}  // namespace

// everything the benchmark must give back, and what it gathers
struct BenchState {
    int holdScene = -1; double holdS = 0;      // 0.92.0: the warm-up held for an undecided card program (BenchRun::frame hold)
    enum class Stage { Closed, Ask, Running, Done } stage = Stage::Closed;
    std::unique_ptr<app::BenchRun> run;
    // ---- the user's state, put back at the end (or when cancelled) ----
    int lab = 0, pane = 0, learnBack = -1;
    bool paused = false, vsync = true;
    int learn = 0, atomLearn = 0, molLearn = 0, bhLearn = 0, coLearn = 0;
    std::string learnJump, atomLearnJump, molLearnJump, bhLearnJump, coLearnJump;
    blackhole::Settings blackhole;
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
    std::string text, note;
    std::vector<std::string> lines, paths;   // per scene: its own line (the Atom Lab's settings); the path that ran
    std::vector<long> pics;                  // per scene: new pictures while counted (-1: every frame is one)
    std::vector<double> picsS;               // 0.67.0: per scene: the counted seconds the view moved (the Black Hole Lab's: its view settings changed that frame)
    double bhViewKey[6] = {0, 0, 0, 0, 0, 0};
    std::vector<std::string> picsBy;
    std::vector<std::vector<std::string>> notes;
    long picLast = -1;
    // the Black Hole Lab's real_move: its clock, the movement of the frame being drawn (0 turn, 1 tilt, 2 distance; moving or at rest), the counters of the last frame
    double bhLastU = -1e9, bhRestS = -1;
    int bhKind = -1;
    bool bhMoving = false, bhHave = false;
    long bhCount[6] = {0, 0, 0, 0, 0, 0};
    double bhMoveS[6] = {0, 0, 0, 0, 0, 0};
    std::uint64_t bhPic = 0;
    long bhCard = 0, bhSkyPics = 0, bhDiscFills = 0;
    std::map<int, app::BenchBlackHole> bhByScene;
    std::vector<double> lag;                  // 0.83.0: per scene, a Black Hole Lab scene's worst time the picture was behind the settings while counted (ms; -1 none)
    int dollyDir = 1, polesDir = 1;           // 0.83.0: blackhole.dolly_spin's wheel (+1 closer), blackhole.over_poles's drag (up or down)
    double nextPress = 0;                     //   the scene's clock of the next wheel notch or Emit / Absorb press
    int presses = 0, jumpsStarted = 0;        //   atom.emit_all: the presses and the jumps they started
    bool pressPending = false;
    long resizeAllocs = -1;                   // 0.111.0: the image memory allocations when its counted time began (Renderer2D::lensImageAllocs)
    int resizeRun = -1;                       //   ui.resize_blackhole: the run's scene index while the window is resized
    Uint64 dollyT = 0;                        //   response.blackhole_dolly: the last frame's clock (the eased step's ticks)
    blackhole::CameraMotion bhCam;            // 0.82.0: blackhole.circle_spin's drag and glide (the app's own is stopped while the benchmark runs)
    int shotFor = -1, shotK = 0;
    int wFrames = 0;                         // frames since the wait's action
    bool grabSkip = false;                   // a development picture was saved this frame (not counted)
    // the scene's own clock (s from its set-up, by the run's clock) and phase counters
    double lastU = 0;
    double split[2][3] = {{0, 0, 0}, {0, 0, 0}};   // atom.nucleus_density: per half (still, turning): frames, ms, cpu ms
    long gridsAt[2] = {0, 0};
    std::string pickedGuide, dataText;
    double peakMB = -1, lastMemS = -1;
    render::Renderer2D* R = nullptr;
    bool noteFailed = false;
    GpuTimer gpu;
    std::vector<GpuSample> gpuReady;          // the card's results that have come back and wait for their frame's decision (counted or left out)
    long gpuFrameNo = 0, gpuFrameMarked = -1; // 0.75.1: the frames named so far, and the one marked this frame
    std::vector<std::pair<long, bool>> frameCounted;   // the last frames' decisions (tag, counted)
    app::GpuVerdict gpuCheck;
    bool gpuChecked = false;
    // 0.63.1: the benchmark's own start (the owner's PC: 5-7 s that looked frozen): measured part by part for the report's header
    double startT0 = -1, beginMs = -1, checkMs = -1, setupMs = -1, swapMs = 0, toSceneMs = -1;
    int prepFrames = 0, checkLoads = 0;
    bool grabPrev = false;                    // 0.63.1: the frame before read the picture back
    std::vector<int> ownLeft;                 // 0.68.1: per scene, the counted-time frames left out because the benchmark's own numbers took over 1 ms of them
    std::vector<double> ownLeftMs;            //   and those milliseconds
    bool allScenes = false;                   // the checkbox "All scenes"
    std::vector<int> list;                    // the scenes of this run (indexes into benchSceneTexts()), fixed when it starts
    int sceneFrame = 0, measFrame = -1;       // frames since the scene was set up; counted frames so far (-1: still warming up)
    double warm = app::kBenchWarmupS, measure = app::kBenchMeasureS;
    bool cancelled = false;
    // ---- 0.56.1, Parts 2 and 3: after the scenes, the waits, then the labs left alone ----
    int phase = 0;                            // 0 scenes, 1 waits, 2 rest
    int scenePhase = 0;                       // 0.85.0: which part of a scene in parts is on (orbit.true_light, orbit.sun_edge)
    std::vector<int> waits, rests;            // the waits and the rests of this run (indexes into waitDefs() / restDefs())
    int wAt = 0, wTry = 0, wStage = 0;        // the wait (index into waits), its try, and its stage: 0 prepare, 1 settling, 2 acted (waiting for the finished picture), 3 pause
    bool wPorkSaid = false;                  // 0.98.1: the PLBENCH-PREP line for a left-over porkchop grid printed
    bool wWarm = false;                      // 0.98.2: a switch into the Orbit Lab: the Orbit Lab shown first until it is finished (preparation, not timed)
    double wStageS = 0, wWorst = 0;           // seconds in the stage (the frames' times summed); the worst frame since the action
    Uint64 wT0 = 0;
    int rAt = 0, rStage = 0;                  // the rest (index into rests) and its stage: 0 prepare, 1 settling, 2 counting
    double rStageS = 0, rCpu0 = 0, rGpuSum = 0;
    Uint64 rT0 = 0;
    long rRedraw0 = 0;
    int rGpuN = 0;
    app::BenchIdle rNow;
};

namespace {

// the scene's clock: seconds from its set-up by the run's own clock (the frames' times summed), the warm-up included
double sceneU(const BenchState& b) { return b.run->measuring() ? b.run->warmupS() + b.run->sceneElapsedS() : b.run->sceneElapsedS(); }

void blackholeFrame(AppState& app, BenchState& b) {
    // 0.55.8: by the run's own clock; the warm-up at rest; then six slots: turning, tilting, distance at spin 0.9, then the same at spin 0 going back
    const double u = b.run->measuring() ? b.run->sceneElapsedS() : b.run->sceneElapsedS() - b.run->warmupS();
    const double dt = std::clamp(u - b.bhLastU, 0.0, 0.1);
    b.bhLastU = u;
    if (u < 0) { b.bhKind = -1; b.bhMoving = false; return; }
    int k = 0;
    while (k < 5 && u >= kBhSlotEnd[k]) k++;
    const double start = k == 0 ? 0 : kBhSlotEnd[k - 1];
    b.bhKind = k;
    b.bhMoving = u - start < kBhMove[k] && u < kBhSlotEnd[5];
    b.bhRestS = b.bhMoving ? -1 : u - start - kBhMove[k];
    const double spin = k < 3 ? 0.9 : 0.0;
    if (app.blackhole.spin != spin) blackhole::setSpin(app.blackhole, spin);
    if (!b.bhMoving) return;
    b.bhMoveS[k] += dt;
    const double dir = k < 3 ? 1 : -1, back = k < 3 ? 1.0 : kBhMove[k - 3] / kBhMove[k];   // (the way back at spin 0 in its shorter time)
    if (k % 3 == 0) blackhole::turn(app.blackhole, 0.2 * dir * back * dt, 0);    // 0.2 rad a second round the axis
    else if (k % 3 == 1) blackhole::turn(app.blackhole, 0, 0.1 * dir * back * dt);   // 0.1 rad a second up or down
    else blackhole::setDistance(app.blackhole, app.blackhole.dist * std::exp(-0.05 * dir * back * dt));   // 5 % a second closer or farther
}

// 0.55.5: the Black Hole Lab's numbers of the frame just drawn, while the scene is counted (the counters follow during the warm-up too)
void sampleBlackHole(AppState& app, BenchState& b, const render::Renderer2D& R) {
    const blackhole::ViewStats& s = app.blackholeView.stats();
    const long c[6] = {s.spinCoarseFills + s.tableFills, s.spinBins, s.starFills, s.lookFills, R.glareStats().made, s.spinFineFills};
    if (b.bhHave && b.bhKind >= 0 && b.run->measuring()) {
        app::BenchBlackHole& h = b.bhByScene[b.run->scene()];
        app::BenchBhMove& m = h.move[b.bhKind];
        if (s.picture != b.bhPic && b.bhMoving) m.pictures++;            // 0.55.6: new pictures while moving
        if (s.skyCard && R.skyStats().draws != b.bhSkyPics) {             // 0.56.0: the card's new pictures of sky and disc (this frame's), the pass's time, the resolution
            if (b.bhMoving) { m.skyPictures++; m.scaleMin = std::min(m.scaleMin, R.skyStats().scale); if (R.skyStats().scale >= 1) m.fullPictures++; }
            if (R.skyStats().fullMs >= 0) h.skyGpu.add(R.skyStats().fullMs);
        }
        if (s.discFills != b.bhDiscFills) m.disc.add(s.discMs);
        m.seconds = b.bhMoveS[b.bhKind];
        m.restS = (b.bhKind == 0 ? kBhSlotEnd[0] : kBhSlotEnd[b.bhKind] - kBhSlotEnd[b.bhKind - 1]) - kBhMove[b.bhKind];
        if (s.cardFills != b.bhCard) h.card.add(s.cardMs);
        if (b.bhMoving) {
            m.frames++;
            m.frameSum += s.frameMs;
            m.frameWorst = std::max(m.frameWorst, s.frameMs);
            if (s.behind) m.behindFrames++;
        }
        m.behindWorst = std::max(m.behindWorst, s.behindMs);
        // 0.55.8: at rest after moving at spin: the first frame that shows the fine table of the settings (not behind): its time after the stop
        if (!b.bhMoving && b.bhRestS >= 0 && app.blackhole.spin > 0 && m.sharpMs < 0 && s.spinFine && !s.behind) m.sharpMs = 1000 * b.bhRestS;
        if (c[0] != b.bhCount[0]) m.coarse.add(app.blackhole.spin > 0 && app.blackhole.bend ? s.spinCoarseMs : s.tableMs);
        if (c[1] != b.bhCount[1]) m.bins.add(s.spinStarsMs);
        if (c[2] != b.bhCount[2]) m.stars.add(s.starsMs);
        if (c[3] != b.bhCount[3]) m.look.add(s.lookMs);
        if (c[4] != b.bhCount[4]) { h.glare.add(R.glareStats().veilMs); h.glareWaitWorst = std::max(h.glareWaitWorst, R.glareStats().waitMs); }
        if (c[5] != b.bhCount[5] && !s.spinCard) h.fine.add(s.spinFineMs);   // (0.55.6: a table the card filled is counted as the card's fill, not the fine table)
    }
    std::copy(c, c + 6, b.bhCount);
    b.bhPic = s.picture; b.bhCard = s.cardFills; b.bhSkyPics = R.skyStats().draws; b.bhDiscFills = s.discFills;
    {   app::BenchBlackHole& h = b.bhByScene[b.run->scene()];               // 0.55.6: which path filled the spinning hole's table, and its start-up check
        const blackhole::BlackHoleView& v = app.blackholeView;
        const blackhole::CardCheck& ck = v.cardCheck();
        char buf[320];
        if (!v.gpuPaths) h.path = "the processor (GPU light paths switched off)";
        else if (v.cardState() == 1) { std::snprintf(buf, sizeof buf, "the graphics card (start-up check passed: %d edges, %d rays against the processor's; largest differences: direction %.1e rad, b %.1e, u %.1e; %.0f ms)",
                                                     ck.edges, ck.rays, ck.dir, ck.b, ck.u, ck.ms); h.path = buf; }
        else if (v.cardState() == -1) h.path = "the processor, because " + v.cardWhy();
        else h.path = "not decided yet";
        const blackhole::SkyCheck& sk = v.skyCheck();                     // 0.56.0: who drew the sky and disc, and why
        if (!v.gpuSky) h.skyPath = "the processor's table (GPU sky per pixel switched off)";
        else if (v.skyState() == 1) { std::snprintf(buf, sizeof buf, "the graphics card, every pixel from the closed formulas (start-up check passed: far direction %.1e / %.1e rad, disc r %.1e / %.1e, benchmark / far view)",
                                                    sk.m[0].dir, sk.m[1].dir, sk.m[0].r, sk.m[1].r); h.skyPath = buf; }
        else if (v.skyState() == -1) h.skyPath = "the processor's table, because " + v.skyWhy();
        else h.skyPath = "not decided yet";
        h.lookPath = s.lookCard ? "the graphics card (reduced in the same frame)" : "the processor's scan";
    }
    b.bhHave = true;
}

// ---- the scenes' set-up, their frames, their new pictures and paths (0.56.1) ----
void setupScene(AppState& app, BenchState& b, int idx) {
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    orbit::SunPhotoSource::get().hold(false);   // 0.94.0: only orbit.sun_surface holds NASA's photo off
    switch (t.kind) {
        case K::OrbitHeaviest: orbitHeaviest(app); break;
        case K::OrbitRocks8: orbitStress(app); break;
        case K::OrbitHeaviestCpuRocks: orbitHeaviest(app); app.set.gpuRocks = false; break;
        case K::OrbitRocks8CpuRocks: orbitStress(app); app.set.gpuRocks = false; break;
        case K::OrbitSaturn: orbitClose(app, "Saturn", kSaturnZoom); break;
        case K::OrbitEarth: orbitClose(app, "Earth", kEarthZoom); break;
        case K::OrbitEarthClouds: orbitClose(app, "Earth", kEarthZoom); break;   // 0.77.0
        case K::OrbitRealFast: orbitRealFast(app); break;
        case K::OrbitSky: orbitSky(app); break;
        case K::OrbitJourney: orbitJourney(app); break;
        case K::OrbitAlphaCen: orbitAlphaCen(app); break;
        case K::OrbitFlyby: orbitFlyby(app); break;
        case K::OrbitCometTails: orbitCometTails(app); break;   // 0.78.0
        case K::OrbitTrueLight: orbitTrueLight(app); b.scenePhase = 0; break;   // 0.85.0
        case K::OrbitSunEdge: orbitSunClose(app); b.scenePhase = 0; break;
        case K::OrbitSunSurface: orbitSunSurface(app); break;   // 0.94.0
        case K::OrbitJupiterLimb: orbitJupiterLimb(app); break;   // 0.96.0
        case K::OrbitOortRegion: orbitOortRegion(app); break;
        case K::OrbitTrueLightStars: orbitTrueLightStars(app); break;   // 0.86.0
        case K::OrbitPorkchop:                                               // 0.92.0: the Data panel open on the transfer planner, Earth to Mars, the largest grid
            commonSetup(app);
            app.lab = 0;
            resetToToday(app);                                               // 0.100.3: behind the panel, the Orbit Lab's default view of the Solar System today (it was whatever
            app.set = orbit::ViewSettings(); app.view = orbit::OrbitView();  // the scene before left: after orbit.true_light_stars, True sunlight and every star, 3 ms a frame more)
            dataBenchOpenTool(app, "cm:transfer");
            celestialBenchPorkchop(app, 0);
            break;
        case K::Atom:
            commonSetup(app);
            app.lab = 1;
            atom::benchSetup(app.atom, t.atomWhich, app.canvasW, app.canvasH);
            b.nextPress = 0; b.presses = b.jumpsStarted = 0; b.pressPending = false;   // (0.83.0: atom.emit_all)
            app.atom.hold = true;
            if (envHas("PL_BENCH_ZOOM") && t.atomWhich >= atom::kBenchAllEnlarged) app.atom.setParam("zoom", envNum("PL_BENCH_ZOOM", 0) + (t.atomWhich == atom::kBenchNucleusDensity ? app.atom.zoomForNucleus() : 0));
            app.tempK = 293.15;                          // the Temperature card's little box is drawn every frame: the same temperature for every run
            if (t.atomWhich == atom::kBenchStarkDrag) shellShowAtomSheet("spectrum");   // 0.93.0: the Stark card drawn with the cloud
            break;
        case K::MoleculeDensity: case K::MoleculeVibDensity: case K::MoleculeSpaceVib: moleculeSetup(app, t.kind); break;
        case K::BlackHole: blackholeScene(app); break;
        case K::BlackHoleExtreme: blackholeExtreme(app); break;
        case K::BlackHoleAllLight: blackholeAllLight(app); break;
        case K::BlackHoleMovingGas: blackholeMovingGas(app); break;
        case K::BlackHoleDiscStreaks: blackholeDiscStreaks(app); break;
        case K::BlackHoleCircleSpin: blackholeCircleSpin(app); b.bhCam = blackhole::CameraMotion(); break;   // 0.82.0
        case K::BlackHoleDolly: blackholeBench(app, "blackhole.dolly_spin"); b.bhCam = blackhole::CameraMotion(); b.dollyDir = 1; b.nextPress = 0; break;   // 0.83.0
        case K::BlackHoleOverPoles: blackholeBench(app, "blackhole.over_poles"); b.bhCam = blackhole::CameraMotion(); b.polesDir = 1; break;
        case K::BlackHoleEverything: blackholeBench(app, "blackhole.everything"); break;
        case K::BlackHoleEdgeOn: blackholeBench(app, "blackhole.edge_on"); break;
        case K::OrbitSaturnRealFast: orbitSaturnRealFast(app); break;
        case K::MoleculeLiveHot: moleculeLiveHot(app); break;
        case K::UiSettingsOverBlackHole: blackholeMovingGas(app); app.showSettings = true; break;
        case K::UiResizeBlackHole: blackholeBench(app, "ui.resize_blackhole"); break;
        case K::BlackHoleCloseSpin: blackholeBench(app, "blackhole.close_spin"); b.bhCam = blackhole::CameraMotion(); break;   // 0.84.0
        case K::BlackHoleThickSpin: blackholeBench(app, "blackhole.thick_spin"); b.bhCam = blackhole::CameraMotion(); break;   // 0.95.0
        case K::BlackHoleEquations: blackholeBench(app, "blackhole.equations"); break;   // 0.101.0
        case K::BlackHoleRetroRadii: blackholeBench(app, "blackhole.retro_radii"); b.bhCam = blackhole::CameraMotion(); break;   // 0.109.0
        case K::ColliderOrbit: {                                                 // 0.104.0: tau pairs at 10 GeV, 3D, every layer, the top field
            commonSetup(app);
            app.lab = collider::kLabIndex;
            app.visited[collider::kLabIndex] = true;
            app.collider = collider::settingsDefaults();
            app.collider.sqrtS = 10.0; app.collider.process = collider::Process::TauTau; app.collider.B = collider::kBMax; app.collider.seed = 1;
            b.nextPress = 0;
            break;
        }
        case K::ColliderMaterial: {                                              // 0.118.0: Z0 -> q qbar, the real detector, 3D, every layer, the top field
            commonSetup(app);
            app.lab = collider::kLabIndex;
            app.visited[collider::kLabIndex] = true;
            app.collider = collider::settingsDefaults();
            app.collider.sqrtS = collider::mass(collider::kZ); app.collider.process = collider::Process::Hadrons; app.collider.B = collider::kBMax; app.collider.seed = 1;
            app.collider.realistic = true;
            b.nextPress = 0;
            break;
        }
        case K::UiGuideScroll: {
            commonSetup(app);
            // the longest Learn guide (measured in 0.56.1 at 1280 x 800: the Orbit Lab's timeline, 7,157 px of scrolling; the next the Orbit Lab's "What am I looking
            // at?", 6,221; PL_BENCH_GUIDE="lab:guide" measures another)
            int lab = 0, g = 3;
            if (const char* s = SDL_getenv("PL_BENCH_GUIDE")) std::sscanf(s, "%d:%d", &lab, &g);
            app.lab = lab;
            if (lab == 0) app.learn = g; else if (lab == 1) app.atomLearn = g; else if (lab == molecule::kLabIndex) app.molLearn = g; else if (lab == collider::kLabIndex) app.coLearn = g; else app.bhLearn = g;
            b.pickedGuide = std::to_string(lab) + ":" + std::to_string(g);
            break;
        }
        case K::UiDataPlot: {
            commonSetup(app);
            app.atom.p = atom::AtomParams::appDefaults();
            app.atom.restart();
            int bestLab = 0, bestRows = -1;
            for (int lab = 0; lab < 3; lab++) { app.lab = lab; const int r = dataBenchLargest(app, nullptr, nullptr); if (r > bestRows) { bestRows = r; bestLab = lab; } }   // the largest table of the labs' tables
            app.lab = bestLab;
            b.dataText = std::string("Data panel over the ") + app::labName(bestLab) + ": " + dataBenchShow(app);
            break;
        }
        case K::UiSettingsOpen:
            orbitHeaviest(app);
            app.showSettings = true;
            app.prefs.shellPanels = app::shell::withPanelState(app.prefs.shellPanels, std::string(app::labKey(app.lab)) + ".controls", false);
            app.prefs.shellPanels = app::shell::withPanelState(app.prefs.shellPanels, std::string(app::labKey(app.lab)) + ".ctl.pick", false);
            break;
    }
}

// the scene's frame: what moves (by the scene's clock u, s since its set-up; dt the step since the last frame)
void frameScene(AppState& app, BenchState& b, int idx, double u, double dt) {
    app.benchSceneFrames++;                                             // 0.85.2: a scene moved this frame (main.cpp: not a frame at rest)
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    const double warm = b.run->warmupS(), meas = b.measure;
    switch (t.kind) {
        case K::OrbitTrueLight: {                                                // 0.85.0: Neptune and Earth followed in turn every 1.6 s (a new exposure each time)
            const int ph = static_cast<int>(u / 1.6) % 2;
            if (ph != b.scenePhase) {
                b.scenePhase = ph;
                const int id = bodyId(app, ph ? "Earth" : "Neptune");
                if (id >= 0) app.view.select({orbit::Selection::Body, id}, true);
                app.view.ox = app.view.oy = 0;
                setZoom(app, zoomOr(ph ? kEarthZoom : kNeptuneZoom));
            }
            app.view.yaw = 0.6 + 0.5 * u;
            app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
            break;
        }
        case K::OrbitSunEdge:                                                    // 0.85.0: the Sun close up, then (after half the time) Earth in the Moon's shadow
            if (b.scenePhase == 0 && u >= 0.5 * (warm + meas)) { b.scenePhase = 1; orbitClose(app, "Earth", kEarthZoom); }
            app.view.yaw = 0.6 + 0.5 * u;
            app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
            break;
        case K::OrbitPorkchop:                                                   // 0.92.0: the departure window dragged back and forth (a triangle wave over 5.7 s), a new grid each frame
            celestialBenchPorkchop(app, 0.35 * u);
            break;
        case K::OrbitOortRegion: case K::OrbitTrueLightStars: case K::OrbitSunSurface: case K::OrbitJupiterLimb:
        case K::OrbitSaturn: case K::OrbitSky: case K::OrbitEarthClouds: case K::OrbitCometTails:
            app.view.yaw = 0.6 + 0.5 * u;                                        // turning 0.5 rad a second, tilting with it
            app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
            break;
        case K::OrbitFlyby:                                                      // 0.75.0: turning, and tilting from 1 to 53 degrees above the ecliptic (through the ring plane)
            app.view.yaw = 0.6 + 0.5 * u;
            app.view.pitch = 1.1 + 0.45 * std::sin(0.9 * u);
            break;
        case K::OrbitAlphaCen:                                                   // 0.73.0: the whole system to Proxima's planets and back (log zoom), turning and tilting
            app.view.yaw = 0.6 + 0.5 * u;
            app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
            if (!envHas("PL_BENCH_ZOOM")) setZoom(app, 0.5 * (kAcZoomFar + kAcZoomNear) - 0.5 * (kAcZoomNear - kAcZoomFar) * std::cos(2 * kPi * u / kAcZoomPeriodS));
            break;
        case K::OrbitEarth: {                                                    // turning back and forth round the sunlit side, where the Moon's shadow falls
            // the camera on the line from Earth's centre towards the Moon (the shadow falls near its foot): orbit_view.cpp's viewer sits along
            // (sin yaw sin pitch, cos yaw sin pitch, cos pitch)
            // aimed at the point where the Moon's shadow axis (the line from the Sun's centre through the Moon's) meets Earth's sunlit side
            orbit::Vec3 n{0, 0, 1};
            for (const orbit::Body& e : app.sys.bodies) {
                if (e.name != "Earth") continue;
                const orbit::Vec3 M = e.pos + app.sys.moonGeocentric();
                const orbit::Vec3 ax = M * (1 / length(M));
                const orbit::Vec3 off = ax * dot(ax, e.pos) - e.pos;              // from Earth's centre to the axis, at right angles to it
                const double h2 = e.radius * e.radius - dot(off, off);
                const orbit::Vec3 p = off - ax * std::sqrt(std::max(0.0, h2));     // the axis's foot on the side facing the Sun
                n = p * (1 / std::max(1.0, length(p)));
            }
            app.view.yaw = std::atan2(n.x, n.y) + 0.35 * std::sin(0.6 * u);
            app.view.pitch = std::acos(std::clamp(n.z, -1.0, 1.0)) + 0.1 * std::sin(0.8 * u);
            break;
        }
        case K::OrbitJourney:
            if (!app.journey.active) journeyStart(app);                         // round again
            if (!app.journey.moving) app.journey.t = 1e9;                       // the holds at the stops are skipped: the next frame flies on
            else for (double left = 3 * dt; left > 1e-9; left -= 0.1) journeyTick(app, std::min(0.1, left));   // 4 times its own speed (with the main loop's tick)
            break;
        case K::Atom:
            app.atom.hold = true;                                               // the decay clock held: the nucleus stays the one the scene names (oganesson-294 lives about a millisecond)
            atom::benchFrame(app.atom, t.atomWhich, b.sceneFrame, b.measFrame);
            if ((t.atomWhich >= atom::kBenchAllEnlarged && t.atomWhich <= atom::kBenchJumpAll) || t.atomWhich == atom::kBenchEmitAll || t.atomWhich == atom::kBenchStarkDrag || t.atomWhich == atom::kBenchRabiPulse) app.atom.s.yaw = 0.8 * u;   // turning 0.8 rad a second, as a steady drag
            if (t.atomWhich == atom::kBenchEmitAll) {                        // 0.83.0: Emit and Absorb pressed in turn every 0.5 s; a flight still going is ended first
                atom::AtomLab& L = app.atom;
                if (u >= b.nextPress) {
                    b.nextPress += 0.5;
                    b.pressPending = true;
                    if (L.s.photon) L.s.photon.reset();
                    if (L.s.trans) L.s.trans->t = L.s.trans->dur;               // it lands in the next step
                }
                if (b.pressPending && !L.s.trans && !L.s.photon) {
                    if (b.presses % 2 == 0) L.emit(); else L.absorb();          // as the buttons atom.emit and atom.absorb
                    if (L.s.photon && L.s.photon->kind == "absorb") L.s.photon->t = L.s.photon->dur;   // the absorbed photon lands at once: its jump starts in the next step
                    if (L.s.trans || L.s.photon) b.jumpsStarted++;
                    b.presses++;
                    b.pressPending = false;
                    if (b.run->scene() < int(b.notes.size()))
                        b.notes[std::size_t(b.run->scene())] = {"Emit and Absorb: " + std::to_string(b.presses) + " presses, " + std::to_string(b.jumpsStarted) + " jumps started"};
                }
            }
            if (t.atomWhich == atom::kBenchNucleusDensity) {
                const double half = warm + 0.5 * meas;
                if (u > half) app.atom.s.oyaw = 0.8 * (u - half);              // still for the first half of the counted time, then turning
            }
            break;
        case K::MoleculeDensity: case K::MoleculeSpaceVib: case K::MoleculeVibDensity:
            if (t.kind != K::MoleculeVibDensity) molecule::spin(app.molecule.set.cam, 0.8 * dt);
            if (t.kind != K::MoleculeDensity) { app.molecule.vibPlaying = false; app.molecule.vibT = u; }   // the swing by the scene's clock (the lab's own Play skips frames over 0.25 s)
            break;
        case K::BlackHole: blackholeFrame(app, b); break;
        case K::BlackHoleExtreme: {
            const double m = u - warm, half = 0.4 * meas;
            blackhole::Settings& s = app.blackhole;
            if (m < 0) break;
            if (m < half) blackhole::setSpin(s, blackhole::kSpinTop * std::sin(kPi * m / half));      // the spin dragged from 0 to its top and back
            else {
                blackhole::setSpin(s, blackhole::kSpinTop);
                double d = blackhole::kDistMin, f = blackhole::kFovMax;
                if (envHas("PL_BENCH_ZOOM")) std::sscanf(SDL_getenv("PL_BENCH_ZOOM"), "%lf,%lf", &d, &f);
                blackhole::setDistance(s, d); blackhole::setFov(s, f);
                blackhole::turn(s, 0.3 * dt, 0.15 * std::cos(1.3 * (m - half)) * dt);   // turning and tilting
            }
            break;
        }
        case K::ColliderOrbit: {                                                 // 0.104.0: turning and tilting as a drag does, the field dragged, Collide every 0.4 s
            collider::Settings& s = app.collider;
            s.yaw = 1.15 + 0.5 * u;
            s.pitch = 0.32 + 0.25 * std::sin(0.7 * u);
            s.B = std::round((2.25 + 1.75 * std::sin(1.3 * u)) * 20) / 20;
            if (u >= b.nextPress) {
                b.nextPress += 0.4;
                collider::collide(s, app.colliderState);
                collider::endFlight(app.colliderState);                 // 0.108.0: the whole event (every track, hit and tower: the hardest picture), not its flight
                s.radiator = (s.radiator + 1) % static_cast<int>(collider::radiators().size());   // 0.106.0: the card's Cherenkov ring in each radiator
            }
            collider::refresh(s, app.colliderState);
            break;
        }
        case K::ColliderMaterial: {                                              // 0.118.0: turning and tilting as a drag does, Collide every 0.4 s, the field at the top
            collider::Settings& s = app.collider;
            s.yaw = 1.15 + 0.5 * u;
            s.pitch = 0.32 + 0.25 * std::sin(0.7 * u);
            if (u >= b.nextPress) {
                b.nextPress += 0.4;
                collider::collide(s, app.colliderState);
                collider::endFlight(app.colliderState);                 // the whole event: every slice and track
            }
            collider::refresh(s, app.colliderState);
            break;
        }
        case K::BlackHoleMovingGas: case K::BlackHoleDiscStreaks: case K::BlackHoleEquations: {   // 0.72.0: turning slowly round the axis (0.15 rad a second), as a user looks round
            if (u - warm < 0) break;
            blackhole::turn(app.blackhole, 0.15 * dt, 0.0);
            break;
        }
        case K::BlackHoleCircleSpin: case K::BlackHoleCloseSpin: case K::BlackHoleThickSpin: case K::BlackHoleRetroRadii: {            // 0.82.0 (0.95.0: thick_spin too: its first stroke goes down onto the surface): dragged 0.6 s, then let go to glide 0.6 s, through the lab's own camera motion (0.84.0: close_spin too)
            const double m = u - warm;
            if (m < 0) break;
            const int stroke = static_cast<int>(m / 1.2);
            blackhole::CameraMotion& c = b.bhCam;
            if (m - 1.2 * stroke < 0.6) {
                if (!c.pressed) blackhole::grab(c);
                blackhole::dragTurn(app.blackhole, c, 200 * dt, ((stroke % 2 == 0) != (t.kind == K::BlackHoleThickSpin) ? -35.0 : 35.0) * dt);   // round the hole, and up (then down) through the disc's plane (thick_spin: down onto the surface first)
            } else if (c.pressed) blackhole::release(c, false);
            blackhole::cameraTick(app.blackhole, c, dt, false);
            break;
        }
        case K::BlackHoleDolly: {                                             // 0.83.0: a wheel notch every 0.06 s, in to the closest and out to the farthest, with the eased steps
            blackhole::CameraMotion& c = b.bhCam;
            if (u >= b.nextPress) {
                b.nextPress += 0.06;
                const double target = c.zoomOn ? c.zoomTo : app.blackhole.dist;
                if (b.dollyDir > 0 && target <= blackhole::kDistMin * 1.0000001) b.dollyDir = -1;
                else if (b.dollyDir < 0 && target >= blackhole::kDistMax * 0.9999999) b.dollyDir = 1;
                blackhole::stepDistance(app.blackhole, c, b.dollyDir, false);
            }
            blackhole::cameraTick(app.blackhole, c, dt, false);
            break;
        }
        case K::BlackHoleOverPoles: {                                         // 0.83.0: dragged up and down between the pitch limits, 1.2 rad a second (120 points a second)
            blackhole::CameraMotion& c = b.bhCam;
            if (!c.pressed) blackhole::grab(c);
            const double before = app.blackhole.pitch;
            blackhole::dragTurn(app.blackhole, c, 0, b.polesDir * 120.0 * dt);
            blackhole::cameraTick(app.blackhole, c, dt, false);
            if (dt > 0 && std::fabs(app.blackhole.pitch - before) < 1e-12) b.polesDir = -b.polesDir;   // at a limit: back the other way
            break;
        }
        case K::BlackHoleEverything: case K::BlackHoleEdgeOn: case K::UiResizeBlackHole:   // 0.83.0: turning slowly round the axis, as moving_gas
            blackhole::turn(app.blackhole, 0.15 * dt, 0.0);
            if (t.kind == K::UiResizeBlackHole && b.sceneFrame % 4 == 0) resizeStep(u / 2.6);   // down to the smallest window and back every 2.6 s
            break;
        case K::UiSettingsOverBlackHole:                                     // 0.83.0: the gas's view turning, Settings scrolled down and up every 2.6 s
            if (u - warm >= 0) blackhole::turn(app.blackhole, 0.15 * dt, 0.0);
            if (ImGuiWindow* w = ImGui::FindWindowByName("###settings")) ImGui::SetScrollY(w, static_cast<float>((0.5 - 0.5 * std::cos(2 * kPi * u / 2.6)) * w->ScrollMax.y));
            break;
        case K::OrbitSaturnRealFast:                                         // 0.83.0: as orbit.flyby
            app.view.yaw = 0.6 + 0.5 * u;
            app.view.pitch = 1.1 + 0.45 * std::sin(0.9 * u);
            break;
        case K::MoleculeLiveHot:                                             // 0.83.0: turning; the live motion by the scene's clock (the lab's own skips frames over 0.25 s)
            molecule::spin(app.molecule.set.cam, 0.8 * dt);
            app.molecule.vibPlaying = false; app.molecule.liveT = u;
            break;
        case K::BlackHoleAllLight: {                                          // 0.58.0: turning 0.3 rad a second, tilting 12 degrees each way through the disc's plane
            const double m = u - warm;
            if (m < 0) break;
            blackhole::turn(app.blackhole, 0.3 * dt, 0.0);
            app.blackhole.pitch = kPi / 2 + 12 * kPi / 180 * std::sin(1.3 * m);
            blackhole::keepOutsideDisc(app.blackhole);                       // 0.94.1: the camera stays outside the disc's thickness (it now jumps it at the plane)
            break;
        }
        case K::UiGuideScroll: {
            ImGuiWindow* w = ImGui::FindWindowByName("##reading");               // (the page drawn last frame: its scroll range)
            const float mx = w ? w->ScrollMax.y : 0;
            if (envHas("PL_BENCH_SLOW") && b.sceneFrame % 20 == 0) std::printf("PLBENCH-GUIDE %s scroll range %.0f px (window %d, frame %d)\n", b.pickedGuide.c_str(), mx, w ? 1 : 0, b.sceneFrame);   // (which guide is longest)
            if (mx > 0) {
                const double f = u < warm ? 1 - u / warm : std::clamp((u - warm) / meas, 0.0, 1.0);   // back to the top in the warm-up, then down at a steady rate
                readingScrollTo(static_cast<float>(f * mx));
            }
            break;
        }
        case K::UiDataPlot:
            if (app.lab == 1) app.atom.s.yaw = 0.8 * u;                         // the lab's picture turning behind the panel, as a drag does
            else if (app.lab == molecule::kLabIndex) molecule::spin(app.molecule.set.cam, 0.8 * dt);
            break;
        case K::UiSettingsOpen:
            if (ImGuiWindow* w = ImGui::FindWindowByName("##shellControls")) {
                const double f = 0.5 - 0.5 * std::cos(2 * kPi * u / 2.6);      // down and up every 2.6 s
                ImGui::SetScrollY(w, static_cast<float>(f * w->ScrollMax.y));
            }
            break;
        default: break;
    }
}

// new pictures: a counter that goes up with each new picture, for the scenes whose picture can be older than the frame; -1: every frame draws one
long pictureCounter(AppState& app, const render::Renderer2D& R, int idx) {
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    if (isBlackHoleKind(t.kind)) {
        const blackhole::ViewStats& s = app.blackholeView.stats();
        return s.skyCard ? R.skyStats().draws : static_cast<long>(s.picture);   // the card's sky and disc, else the worker's finished pictures
    }
    if (t.kind == K::Atom && (t.atomWhich == 14 || t.atomWhich == 27)) return app.atomView.sliceContoursMade();   // the Slice view's contour
    return -1;
}
std::string picturesBy(AppState& app, int idx) {
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    if (isBlackHoleKind(t.kind)) return app.blackholeView.stats().skyCard ? "graphics card" : "processor";
    if (t.kind == K::Atom) return app.atom.gpuOutline && app.computeOk ? "graphics card" : "processor";
    return "";
}
std::string scenePath(AppState& app, BenchState& b, int idx, int runIdx) {
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    switch (t.kind) {
        case K::OrbitHeaviest: case K::OrbitRocks8: case K::OrbitHeaviestCpuRocks: case K::OrbitRocks8CpuRocks: case K::OrbitRealFast: case K::UiSettingsOpen:
            return "the belts' rocks: " + std::string(app.rocksOk && app.set.gpuRocks ? "the graphics card (Vulkan rock compute)" :   // (0.63.1: the API in use)
                                                      !app.rocksOk ? "the processor (no Vulkan rock compute on this PC)" : "the processor (GPU rocks switched off for this scene)") +
                   "; " + orbit::linesCardPathText(g_vk != nullptr);   // 0.68.0
        case K::OrbitPorkchop: return celestialPorkchopPathText(app.computeOk);   // 0.92.0
        case K::OrbitSaturn: return orbit::ringCardPathText(g_vk);   // 0.64.0
        case K::OrbitFlyby: return orbit::ringCardPathText(g_vk) + "; " + orbit::linesCardPathText(g_vk != nullptr);   // 0.75.0
        case K::OrbitAlphaCen: return "the Alpha Centauri orbits: " + orbit::linesCardPathText(g_vk != nullptr);   // 0.73.0
        case K::OrbitCometTails: return app.view.tailLayer().pathText() + "; " + orbit::linesCardPathText(g_vk != nullptr);   // 0.78.0
        case K::Atom: {
            const atom::AtomLab& L = app.atom;
            if (t.atomWhich == atom::kBenchSliceSuper)                      // 0.64.0: the Slice's card program takes an orthogonal superposition too (an overlapping pair: the processor)
                return L.overlapPair() ? "the Slice's dots: the processor (an overlapping pair: its attempts have no fixed numbering for the card)" : atom::atomCardPaths().pathText(0, L, app.computeOk);
            if (t.atomWhich == 14 || t.atomWhich == 27) return atom::atomCardPaths().pathText(0, L, app.computeOk) + "; the outline's contour: " + std::string(L.gpuOutline && app.computeOk ? "the graphics card (Vulkan compute)" :
                                                                                                                               !app.computeOk ? "the processor (no Vulkan compute on this PC)" : "the processor (GPU outline switched off for this scene)");
            if (L.manyOn() && L.p.cstyle == "Glow" && L.s.trans) {         // 0.57.0: a jump: the card's buffer only with the card's groups
                const bool card = L.gpuCloud && L.gpuJump && atom::atomCardPaths().state(1) == 1;
                return std::string("the every-electron cloud: ") + (card ? "drawn from a buffer on the graphics card; " : !L.gpuCloud ? "the processor turns, sorts and sends every dot (GPU cloud switched off for this scene); "
                                                                         : "the processor turns, sorts and sends every dot of both levels; ") + atom::atomCardPaths().pathText(1, L, app.computeOk);
            }
            if (t.atomWhich == atom::kBenchAllClassic) return atom::classicCardPathText(g_vk != nullptr);   // 0.64.0
            if (t.atomWhich == atom::kBenchNucleusDensity) return atom::nucDensCardPathText(g_vk != nullptr);   // 0.67.0
            if (t.atomWhich == atom::kBenchSideAll || t.atomWhich == atom::kBenchSideAllClassic) return atom::classicCardPathText(g_vk != nullptr, "the side view's dots");   // 0.65.0
            if (t.atomWhich == atom::kBenchSliceAll)                        // 0.65.0
                return "the Slice's dots: made by the processor (the many-electron sampler); " + atom::classicCardPathText(g_vk != nullptr, "drawn");
            if (t.atomWhich == atom::kBenchStarkDrag)                       // 0.93.0: the parabolic state's sampler on the card (the Slice's program)
                return atom::atomCardPaths().pathText(0, L, app.computeOk) + " (the Stark cloud's sampler); " + atom::classicCardPathText(g_vk != nullptr, "drawn");
            if (t.atomWhich == atom::kBenchSliceDense)                      // 0.91.0
                return "the Slice's dots: the outer electron's only, made by the processor (the many-electron sampler); " + atom::classicCardPathText(g_vk != nullptr, "drawn");
            if (t.atomWhich == atom::kBenchSliceDirac)                      // 0.91.0: the Dirac state's sampler on the card too (the Slice's program)
                return atom::atomCardPaths().pathText(0, L, app.computeOk) + " (the Dirac state's sampler); " + atom::classicCardPathText(g_vk != nullptr, "drawn");
            if (t.atomWhich == atom::kBenchSliceGlowUltra || t.atomWhich == atom::kBenchSliceClassicUltra)
                return atom::atomCardPaths().pathText(0, L, app.computeOk) + "; " + atom::classicCardPathText(g_vk != nullptr, "drawn");
            if (L.manyOn() && L.p.cstyle == "Glow") return "the every-electron cloud: " + std::string(L.gpuCloud ? "drawn from a buffer on the graphics card" : "the processor turns, sorts and sends every dot (GPU cloud switched off for this scene)");
            if (L.p.super == "On" || L.s.trans) return "the colour groups: " + app::computePathText(app.computeOk, L.gpuCompute);
            return "";
        }
        case K::MoleculeDensity: case K::MoleculeVibDensity:          // 0.57.1
            return molecule::molCardPaths().pathText(app.moleculeView.gpuCloud, app.computeOk) + "; " + (molecule::surfaceCardState() == 1 || g_vk ? molecule::surfaceCardPathText(g_vk != nullptr) :   // 0.68.0
                   std::string("the surface: the processor (its triangles ") + (t.kind == K::MoleculeVibDensity ? "made again for each new phase of the swing, and sorted and coloured each frame)" : "sorted again and coloured each frame as the camera turns)"));
        case K::BlackHole: case K::BlackHoleExtreme: case K::BlackHoleAllLight: case K::BlackHoleMovingGas: case K::BlackHoleDiscStreaks: case K::BlackHoleCircleSpin:
        case K::BlackHoleDolly: case K::BlackHoleOverPoles: case K::BlackHoleEverything: case K::BlackHoleEdgeOn: case K::UiSettingsOverBlackHole: case K::UiResizeBlackHole: case K::BlackHoleCloseSpin: case K::BlackHoleThickSpin: case K::BlackHoleEquations: case K::BlackHoleRetroRadii: {
            const auto it = b.bhByScene.find(runIdx);
            if (it != b.bhByScene.end() && !it->second.skyPath.empty()) return "the sky and disc: " + it->second.skyPath;
            const blackhole::BlackHoleView& v = app.blackholeView;
            if (!v.gpuSky) return "the sky and disc: the processor's table (GPU sky per pixel switched off)";
            if (v.skyState() == 1) return "the sky and disc: the graphics card, every pixel from the closed formulas (its start-up check passed)";
            if (v.skyState() == -1) return "the sky and disc: the processor's table, because " + v.skyWhy();
            return "the sky and disc: not decided yet";
        }
        case K::ColliderOrbit: return "the detector and tracks: the graphics card (the 2D renderer's lines and triangles); each event's tracking on the processor when it changes";   // 0.104.0
        case K::ColliderMaterial: return "the detector, tracks and shower slices: the graphics card (the 2D renderer's lines and triangles); each event's stepping through the material on the processor when it changes";   // 0.118.0
        default: return "";
    }
}
std::string sceneLine(AppState& app, BenchState& b, int idx) {
    const app::BenchSceneText& t = sceneText(idx);
    using K = app::BenchKind;
    char z[200];
    switch (t.kind) {
        case K::Atom: return atom::benchShortText(app.atom);
        case K::OrbitSaturn: case K::OrbitEarth: case K::OrbitEarthClouds: case K::OrbitSky: case K::OrbitFlyby: case K::OrbitCometTails:
        case K::OrbitTrueLight: case K::OrbitSunEdge: case K::OrbitOortRegion: case K::OrbitTrueLightStars: case K::OrbitSunSurface: case K::OrbitJupiterLimb:
            std::snprintf(z, sizeof z, "Orbit Lab: zoom %.2f (log10), picture %.0f x %.0f points", app.set.zoom, app.canvasW, app.canvasH);
            return z;
        case K::OrbitAlphaCen:
            std::snprintf(z, sizeof z, "Orbit Lab, Alpha Centauri: zoom %.2f (log10) now, %.1f to %.1f every %.0f s, picture %.0f x %.0f points", app.set.zoom, kAcZoomFar, kAcZoomNear, kAcZoomPeriodS, app.canvasW, app.canvasH);
            return z;
        case K::MoleculeDensity: case K::MoleculeVibDensity: case K::MoleculeSpaceVib:
            std::snprintf(z, sizeof z, "Molecule Lab: %s (%zu atoms), zoom x%.2f%s", app.molecule.mol().id.c_str(), app.molecule.mol().atoms.size(), app.molecule.set.cam.zoom,
                          app.molecule.vibOn() ? (", vibration mode " + std::to_string(app.molecule.vibMode + 1)).c_str() : "");
            return z;
        case K::BlackHoleExtreme: case K::BlackHoleAllLight: case K::BlackHoleMovingGas: case K::BlackHoleDiscStreaks: case K::BlackHoleCircleSpin:
        case K::BlackHoleDolly: case K::BlackHoleOverPoles: case K::BlackHoleEverything: case K::BlackHoleEdgeOn: case K::UiSettingsOverBlackHole: case K::BlackHoleCloseSpin: case K::BlackHoleThickSpin: case K::BlackHoleEquations: case K::BlackHoleRetroRadii:
            std::snprintf(z, sizeof z, "Black Hole Lab: distance %.1f GM/c\xC2\xB2, field of view %.0f\xC2\xB0, pitch %.3f rad (at the set-up)", app.blackhole.dist, app.blackhole.fovDeg, app.blackhole.pitch);
            return z;
        case K::ColliderOrbit: case K::ColliderMaterial: {
            const collider::ViewStats& v = app.colliderView.stats();
            std::snprintf(z, sizeof z, "Collider Lab: %s at %.3g GeV, field %.2f T, %d tracks, %d lines, picture %.0f x %.0f points", collider::channelName(app.colliderState.event.channel),
                          app.collider.sqrtS, app.collider.B, v.tracks, v.segments, app.canvasW, app.canvasH);
            return z;
        }
        case K::UiGuideScroll: return "Learn guide " + b.pickedGuide + " (lab:guide)";
        case K::UiResizeBlackHole: { std::string l; resizeBegin(l); return l; }   // 0.83.0: the window's size at the start kept here (sceneLine runs once, after the set-up)
        case K::OrbitSaturnRealFast:
            std::snprintf(z, sizeof z, "Orbit Lab: zoom %.2f (log10), Planet physics %s, relativity %s, picture %.0f x %.0f points", app.set.zoom, app.set.realPlanets ? "Real" : "Simple", app.set.relativity ? "on" : "off", app.canvasW, app.canvasH);
            return z;
        case K::MoleculeLiveHot:
            std::snprintf(z, sizeof z, "Molecule Lab: %s (%zu atoms), %s, Live at %.0f K, zoom x%.2f", app.molecule.mol().id.c_str(), app.molecule.mol().atoms.size(),
                          app.molecule.set.style == molecule::Style::SpaceFill ? "Space-filling" : "Ball and stick", app.molecule.liveK, app.molecule.set.cam.zoom);
            return z;
        case K::OrbitJourney:
            std::snprintf(z, sizeof z, "Orbit Lab: the Journey started at Earth, zoom %.2f", app.set.zoom);
            return z;
        case K::UiDataPlot: return b.dataText;
        default: return "";
    }
}

// ---- 0.56.1, Part 2: the waits. Each is done app::kBenchResponseRepeats times: prepare (the state before), wait until its picture is finished, act, then time
// until the lab's picture is finished again (benchLabFinished), at the end of the frame that draws it. ----
struct WaitDef { const char* id; const char* name; const char* what; int tries = app::kBenchResponseRepeats; };   // (0.87.0: tries, per line)
int waitTries(int w);
const std::vector<WaitDef>& waitDefs() {
    static const std::vector<WaitDef> v = {
        {"response.lab_switch.orbit_atom", "From the Orbit Lab to the Atom Lab", "each lab at its defaults, the Most realistic settings a first start opens with (0.96.0); the time to the new lab's first finished picture (the Molecule Lab's: its Density cloud and surface made)"},
        {"response.lab_switch.atom_molecule", "From the Atom Lab to the Molecule Lab", ""},
        {"response.lab_switch.molecule_blackhole", "From the Molecule Lab to the Black Hole Lab", ""},
        {"response.lab_switch.blackhole_orbit", "From the Black Hole Lab to the Orbit Lab", ""},
        {"response.atom_element", "Carbon to the heaviest atom, every electron", "Cloud 3D, every electron, Ultra: from carbon to oganesson; until its cloud has all its dots"},
        {"response.atom_density", "Cloud density Normal to Ultra, every electron", "oganesson, Cloud 3D, every electron: Cloud density from Normal (60,000 dots) to Ultra (240,000); until the cloud is complete"},
        {"response.molecule_pick", "Another molecule in the Density style", "Density style, 100,000 dots, cloud and surface: water to benzene, benzene to methanol, methanol to ethylene; until its cloud and surface are made"},
        {"response.blackhole_spin", "A new spin and distance typed in", "a feeding hole, Real look: from spin 0.5 at 20 GM/c\xC2\xB2 to 0.8, 0.85, 0.9 at 15, 18, 21 GM/c\xC2\xB2; until the sharp picture"},
        {"response.blackhole_return", "The returning light at a new spin", "a feeding hole, Real look, spin 0.9 at 20 GM/c\xC2\xB2: the spin typed in as 0.95 (0.87.0: the "
                                                                     "light the disc sends back to itself is worked out once per spin, on the card's light paths or the processor, and "
                                                                     "kept; so done once, a spin new to the run); until the picture with it", 1},
        {"response.blackhole_streaks", "The disc's streaks made", "a feeding hole, Real look, the streaks off: their field (gas.h, made once at start-up on a worker) made again from "
                                                                 "nothing and the streaks turned on; until the picture with them"},
        {"response.blackhole_tilt", "The fine picture after a tilt", "a feeding hole spinning at 0.9 (the disc on), from 20 GM/c\xC2\xB2, 10\xC2\xB0 above the disc: "
                                                                  "the camera turned and tilted 0.1 rad, as a drag leaves it (0.82.0); until the fine picture of the new tilt"},
        {"response.blackhole_dolly", "The sharp picture after a wheel step", "a feeding hole spinning at 0.9 (the disc on), at 20 GM/c\xC2\xB2: one wheel notch closer, "
                                                                        "with the eased step (0.83.0); until the sharp picture of the new distance"},
        {"response.blackhole_radii", "The special radii after a tilt", "a feeding hole spinning at 0.9, the disc against the spin, Show special radii on, from 20 GM/c\xC2\xB2, 10\xC2\xB0 above the disc: "
                                                                  "the camera turned and tilted 0.1 rad (0.109.0: the five curves are found on a worker for each view); until the picture with the new view's curves"},
        {"response.sunspot_table", "The Sun's first close view (the sunspot table read)", "the Orbit Lab at its defaults, the built-in sunspot table not read yet "
                                                                    "(orbit/sunspots.h, 255,250 rows): the Sun picked, close up on 10 May 2024; until the picture with its spots (0.94.0: filled)"},
        {"response.sun_photo.network", "NASA's photo of the Sun, downloaded", "the Orbit Lab at its defaults on 10 May 2024, that day's photo removed from the cache and "
                                                                     "from memory: the Sun picked, close up; until NASA SDO/HMI's photo is downloaded on its worker, read and drawn "
                                                                     "(a build or a PC without the download: until the drawn surface is settled)", 1},
        {"response.sun_photo.cache", "NASA's photo of the Sun, from the cache", "the same, the photo saved by the line above: the Sun picked, close up; until it is read "
                                                                     "from the disk on its worker and drawn", 1},
        {"response.porkchop_grid", "A new porkchop grid", "the Data panel on the transfer planner, Earth to Mars, the largest grid (65,536 cells): the departure window moved 40 days; until the new grid is solved and drawn (the card once its start-up check has passed)", 1},
        {"response.collider_burst", "A Collider Discovery burst (10,000 events)", "the Collider Lab at the Z0 peak, Discovery Mode open: a 10,000-event burst fired into the invariant-mass histogram; until the burst finishes and draws (GPU once its start-up check has passed, else CPU fallback)", 1},
        {"response.collider_isr_scan", "A Collider energy scan with initial-state radiation", "the Collider Lab, Discovery Mode open: a 41-point Z0 energy scan with ISR (2,048 radiator points per energy); until the scan finishes and draws (GPU once its start-up check has passed, else CPU fallback)", 1},   // 0.106.0
        {"response.collider_spread_scan", "A Collider energy scan with beam-energy spread", "the Collider Lab, Discovery Mode open: the 41-point Z0 energy scan with ISR and the widest beam-energy spread (10 MeV; 64 energies averaged per point, each with ISR); until the scan finishes and draws (GPU once its start-up check has passed, else CPU fallback)", 1},   // 0.118.0
        {"response.orbit_date", "A jump to a far date in Real physics", "Planet physics Real: from today to 1850-06-01, 2095-01-01 and 1805-03-01; until the picture of that date is drawn"},
    };
    return v;
}
// ---- Part 3: each lab left alone (VSync on, nothing moving) ----
struct RestDef { const char* id; const char* name; };
const std::vector<RestDef>& restDefs() {
    static const std::vector<RestDef> v = {
        {"rest.orbit", "Orbit Lab at its defaults, time stopped"}, {"rest.atom", "Atom Lab at its defaults"}, {"rest.molecule", "Molecule Lab at its defaults"},
        {"rest.blackhole", "Black Hole Lab at its defaults"}, {"rest.blackhole_spin", "Black Hole Lab, the hole spinning at 0.9"},
        {"rest.blackhole_glare", "Black Hole Lab, a feeding hole with the eye's glare"}};
    return v;
}

// every lab at its defaults (the waits and the rests start from them, so the numbers do not depend on the user's settings)
void labsToDefaults(AppState& app) {
    commonSetup(app);
    resetToToday(app);
    app.set = orbit::ViewSettings();
    app.view = orbit::OrbitView();
    app.atom.p = atom::AtomParams::appDefaults();
    app.atom.restart();
    app.atom.hold = true;
    app.molecule = molecule::MoleculeLab();
    app.blackhole = blackhole::settingsDefaults();
}

// 0.96.0: every lab at the settings a first start opens with, the Most realistic list (app/realistic.h; the owner, 28 Nov 2026). The lab switches (the
// first-start waits) start from it. The scenes and the rests keep labsToDefaults' bare defaults: their numbers stay comparable with earlier runs.
void labsToRealistic(AppState& app) {
    labsToDefaults(app);
    app.set = realistic::freshOrbit();
    app.atom.p = realistic::freshAtom();
    app.atom.restart();
    app.atom.hold = true;
    real::applyMolecule(app);
    app.blackhole = realistic::freshBlackHole();
}

void waitPrepare(AppState& app, int w, int t) {
    const std::string id = waitDefs()[std::size_t(w)].id;
    atom::AtomLab& L = app.atom;
    const auto atomAll = [&](int Z, const char* dens) {
        L.p = atom::AtomParams::appDefaults(); L.p.elec = "All"; L.p.cdens = dens; L.p.view = "Cloud 3D";
        L.setParam("Z", double(Z)); L.restart(); L.hold = true;
    };
    static const char* const mols[4] = {"H2O", "C6H6", "CH3OH", "C2H4"};
    if (id.rfind("response.lab_switch.", 0) == 0) labsToRealistic(app);
    if (id.rfind("response.lab_switch.", 0) == 0) app.lab = id == "response.lab_switch.orbit_atom" ? 0 : id == "response.lab_switch.atom_molecule" ? 1 : id == "response.lab_switch.molecule_blackhole" ? molecule::kLabIndex : blackhole::kLabIndex;
    else if (id == "response.atom_element") { app.lab = 1; atomAll(6, "Ultra"); }
    else if (id == "response.atom_density") { app.lab = 1; atomAll(atom::heaviestAll(), "Normal"); }
    else if (id == "response.molecule_pick") {
        app.lab = molecule::kLabIndex;
        app.molecule.setStyle(molecule::Style::Realistic); app.molecule.set.realDots = molecule::kRealDots[3]; app.molecule.set.realShow = 0;
        app.molecule.choose(moleculeIndex(mols[t]));
    } else if (id.rfind("response.blackhole", 0) == 0) {
        app.lab = blackhole::kLabIndex;
        app.blackhole = blackhole::settingsDefaults();
        blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey);
        if (id == "response.blackhole_spin") { blackhole::setSpin(app.blackhole, 0.5); blackhole::setDistance(app.blackhole, 20); }
        if (id == "response.blackhole_return") { blackhole::setSpin(app.blackhole, 0.9); blackhole::setDistance(app.blackhole, 20); }
        if (id == "response.blackhole_streaks") app.blackhole.gasPattern = false;
        if (id == "response.blackhole_dolly") { blackhole::setSpin(app.blackhole, 0.9); blackhole::setDistance(app.blackhole, 20); }
        if (id == "response.blackhole_tilt") { blackhole::setSpin(app.blackhole, 0.9); blackhole::setDistance(app.blackhole, 20); app.blackhole.pitch = 80 * kPi / 180; }
        if (id == "response.blackhole_radii") {   // 0.109.0
            blackhole::setSpin(app.blackhole, 0.9); blackhole::setDistance(app.blackhole, 20); app.blackhole.pitch = 80 * kPi / 180;
            app.blackhole.discRetro = true; app.blackhole.showRadii = true;
        }
    } else if (id == "response.sunspot_table") {                // 0.85.0: the table is dropped; the Sun's close view reads it again
        app.lab = 0;
        resetToToday(app);
        jumpToDate(app, kSpotDayMs);
        app.set = orbit::ViewSettings(); app.set.view3D = true;
        app.view = orbit::OrbitView();
        app.paused = true;
        orbit::sunspotTableReset();
    } else if (id == "response.sun_photo.network" || id == "response.sun_photo.cache") {   // 0.94.0: the photo dropped (and for the first, its saved files)
        app.lab = 0;
        resetToToday(app);
        jumpToDate(app, kSpotDayMs);
        app.set = orbit::ViewSettings(); app.set.view3D = true;
        app.view = orbit::OrbitView();
        app.paused = true;
        orbit::SunPhotoSource& ps = orbit::SunPhotoSource::get();
        ps.hold(false);
        ps.dropMemory();
        if (id == "response.sun_photo.network") ps.dropCacheDay(orbit::photoDayKey(orbit::photoDayJD("2024-05-10")));
    } else if (id == "response.porkchop_grid") {                 // 0.92.0: the transfer planner open, its first grid made
        app.lab = 0;
        resetToToday(app);
        app.set = orbit::ViewSettings();
        app.paused = true;
        dataBenchOpenTool(app, "cm:transfer");
        celestialBenchPorkchop(app, 0);
    } else if (id == "response.collider_burst" || id == "response.collider_isr_scan" || id == "response.collider_spread_scan") {   // 0.105.0: Collider Lab at Z0 with Discovery Mode open (0.106.0: + the ISR scan)
        app.lab = collider::kLabIndex;
        app.collider = collider::settingsDefaults();
        collider::refresh(app.collider, app.colliderState);
        colliderDiscoverySetOpen(true);
    } else if (id == "response.orbit_date") {
        app.lab = 0;
        resetToToday(app);
        app.set = orbit::ViewSettings(); app.set.realPlanets = true;
        app.paused = true;
    }
}
int waitTries(int w) { return waitDefs()[std::size_t(w)].tries; }
void waitAct(AppState& app, int w, int t) {
    const std::string id = waitDefs()[std::size_t(w)].id;
    static const char* const mols[4] = {"H2O", "C6H6", "CH3OH", "C2H4"};
    if (id == "response.lab_switch.orbit_atom") app.lab = 1;
    else if (id == "response.lab_switch.atom_molecule") app.lab = molecule::kLabIndex;
    else if (id == "response.lab_switch.molecule_blackhole") app.lab = blackhole::kLabIndex;
    else if (id == "response.lab_switch.blackhole_orbit") app.lab = 0;
    else if (id == "response.atom_element") app.atom.setParam("Z", double(atom::heaviestAll()));
    else if (id == "response.atom_density") app.atom.setParam("cdens", std::string("Ultra"));
    else if (id == "response.molecule_pick") app.molecule.choose(moleculeIndex(mols[t + 1]));
    else if (id == "response.blackhole_spin") { blackhole::setSpin(app.blackhole, 0.8 + 0.05 * t); blackhole::setDistance(app.blackhole, 15 + 3 * t); }
    else if (id == "response.blackhole_return") blackhole::setSpin(app.blackhole, 0.95);
    else if (id == "response.blackhole_streaks") { blackhole::streakFieldRemake(); app.blackhole.gasPattern = true; }
    else if (id == "response.blackhole_tilt" || id == "response.blackhole_radii") blackhole::turn(app.blackhole, 0.1, 0.1);   // (from 80 to 85.7 degrees from the axis; each try starts from waitPrepare)
    else if (id == "response.sunspot_table") { app.view.select({orbit::Selection::Star}, true); app.view.ox = app.view.oy = 0; setZoom(app, kSunZoom); }
    else if (id == "response.sun_photo.network" || id == "response.sun_photo.cache") { app.view.select({orbit::Selection::Star}, true); app.view.ox = app.view.oy = 0; setZoom(app, kSunZoom); }
    else if (id == "response.porkchop_grid") celestialBenchPorkchop(app, 40.0 / 900.0);   // the departure window 40 days on
    else if (id == "response.collider_burst") colliderDiscoveryBenchStart(app);          // 0.105.0: 10,000-event Z0 burst
    else if (id == "response.collider_isr_scan") colliderDiscoveryBenchScanIsr(app);     // 0.106.0: Z0 energy scan with ISR
    else if (id == "response.collider_spread_scan") colliderDiscoveryBenchScanSpread(app);   // 0.118.0: the same with the widest beam spread
    else if (id == "response.orbit_date") {
        static const int64_t dates[3] = {-3773779200000LL, 3944678400000LL, -5201798400000LL};   // 1850-06-01, 2095-01-01, 1805-03-01 (00:00 UTC)
        jumpToDate(app, dates[t], true);   // (as the Go button: 0.67.0 walks a far date on a worker)
    }
}
void restPrepare(AppState& app, int r) {
    const std::string id = restDefs()[std::size_t(r)].id;
    labsToDefaults(app);
    if (id == "rest.orbit") { app.lab = 0; app.paused = true; }
    else if (id == "rest.atom") app.lab = 1;
    else if (id == "rest.molecule") app.lab = molecule::kLabIndex;
    else {
        app.lab = blackhole::kLabIndex;
        if (id == "rest.blackhole_spin") blackhole::setSpin(app.blackhole, 0.9);
        if (id == "rest.blackhole_glare") { blackhole::applyPreset(app.blackhole, blackhole::kFeedingKey); if (SDL_getenv("PL_BH_REST_NOGAS")) app.blackhole.gasMoving = false; }   // (0.75.1, development: the moving gas off, to see what the rest line says without it)
    }
    app.vsync = true;                                     // as the user has it
}
bool onlyHas(const char* id) {
    const char* only = SDL_getenv("PL_BENCH_ONLY");
    return !only || ("," + std::string(only) + ",").find("," + std::string(id) + ",") != std::string::npos;
}

// which scenes run: the Hard ones, or All. PL_BENCH_ONLY="atom.slice_drag,blackhole.extreme" (development and the UI checks): only those ids
std::vector<int> sceneList(const BenchState& b) {
    std::vector<int> v;
    const char* only = SDL_getenv("PL_BENCH_ONLY");
    const int n = b.allScenes || only ? app::kBenchAllScenes : app::kBenchHardScenes;
    for (int i = 0; i < n; i++) {
        if (only && ("," + std::string(only) + ",").find("," + sceneText(i).id + ",") == std::string::npos) continue;
        v.push_back(i);
    }
    return v;
}
int activeScenes(const BenchState& b) { return int(sceneList(b).size()); }

BenchState& st(AppState& app) {
    if (!app.bench) app.bench = std::make_shared<BenchState>();
    return *app.bench;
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
    app.showSettings = b.showSettings; app.showAbout = b.showAbout; app.showHistory = b.showHistory;
    app.prefs = *b.prefs;
    dataBenchRestore(b.data);
    celestialBenchRestore();   // 0.92.0
    app.dateNote = b.dateNote;
    std::snprintf(app.dateText, sizeof app.dateText, "%s", b.dateText); std::snprintf(app.timeText, sizeof app.timeText, "%s", b.timeText);
    b.sys.reset(); b.view.reset(); b.atom.reset(); b.atomView.reset(); b.molecule.reset(); b.prefs.reset(); b.data.reset();
    app.benchRunning = false;
}

std::string whenText(SDL_DateTime& dt) {
    char b[64];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    return b;
}

// (the checks: what the benchmark must give back, as one line: the lab, the pages and panels, every lab's settings)
std::string stateLine(AppState& app) {
    std::map<std::string, std::string> bh;
    blackhole::saveSettings(app.blackhole, bh);
    std::string t = "lab=" + std::to_string(app.lab) + " pane=" + std::to_string(app.pane) + " settings=" + std::to_string(app.showSettings) + " about=" + std::to_string(app.showAbout) +
                    " learn=" + std::to_string(app.learn) + "," + std::to_string(app.atomLearn) + "," + std::to_string(app.molLearn) + "," + std::to_string(app.bhLearn) + "," + std::to_string(app.coLearn) +
                    " data=" + std::to_string(dataOpen()) + " panels=" + app.prefs.shellPanels + " vsync=" + std::to_string(app.vsync) + " paused=" + std::to_string(app.paused) +
                    " mol=" + molecule::saveSettings(app.molecule.set) + " vib=" + std::to_string(app.molecule.vibMode) +
                    " atom=" + atom::benchShortText(app.atom) + "," + app.atom.p.elec + "," + app.atom.p.cdens + " journey=" + std::to_string(app.journey.active) +
                    " orbit=" + std::to_string(app.set.view3D) + "," + std::to_string(app.set.zoom) + "," + std::to_string(app.set.realPlanets) + "," + std::to_string(int(app.set.sky)) + "," + std::to_string(app.view.sel.kind) + " bh=";
    for (const auto& kv : bh) t += kv.first + ":" + kv.second + ";";
    return t;
}

void begin(AppState& app) {
    BenchState& b = st(app);
    const double t0 = app::frameCostNowMs();                         // 0.63.1: the start, part by part
    b.startT0 = t0; b.checkMs = b.setupMs = b.toSceneMs = -1; b.swapMs = 0; b.prepFrames = 0; b.checkLoads = 0;
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-STATE before %s\n", stateLine(app).c_str());
    // the environment, as it is when it starts (the window is not changed meanwhile)
    app::BenchEnv& e = b.env = app::BenchEnv();
    e.version = appVersion();
    SDL_Time now = 0; SDL_DateTime dt{};
    SDL_GetCurrentTime(&now); SDL_TimeToDateTime(now, &dt, true);
    e.when = whenText(dt);
    e.api = "Vulkan";                                    // 0.63.0: the report's "Graphics:" line (0.69.0: Vulkan is the only drawing system)
    if (g_vk) { e.gpu = g_vk->deviceName(); e.glVersion = g_vk->apiText() + ", " + g_vk->presentText(); e.vendor = g_vk->driverText(); }
    e.rocksPath = app::rocksPathText(app.rocksOk, true);          // (the benchmark's own settings start from the defaults: On)
    e.outlinePath = app::outlinePathText(app.computeOk, true);
    e.computePath = app::computePathText(app.computeOk, true);
    if (g_vk) {                                          // 0.63.1: a card program its guard switched off says so (0.63.0 said "GPU outline on" with the outline off)
        const auto off = [](const app::GpuGuard& g) { return g.started() && !g.allowed() ? (g.offText().empty() ? std::string("switched off by its guard") : g.offText()) : std::string(); };
        if (const std::string w = off(app::gpuVkOutlineGuard()); !w.empty()) e.outlinePath = "Vulkan: GPU outline off by its guard: " + w;
        if (const std::string w = off(app::gpuVkRocksGuard()); !w.empty()) e.rocksPath = "Vulkan: GPU rocks off by its guard: " + w;
        if (const std::string w = off(app::gpuVkGroupsGuard()); !w.empty()) e.computePath = "Vulkan: GPU superposition off by its guard: " + w;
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
    e.allScenes = b.allScenes;
    b.peakMB = processMemoryMB(); b.lastMemS = -1;
    b.warm = envNum("PL_BENCH_WARMUP", app::kBenchWarmupS);          // for automatic checks: shorter times
    b.measure = envNum("PL_BENCH_MEASURE", app::kBenchMeasureS);
    e.warmupS = b.warm; e.measureS = b.measure;
    // keep everything the user has
    b.lab = app.lab; b.pane = app.pane; b.learnBack = app.learnBack; b.paused = app.paused; b.vsync = app.vsync;
    b.learn = app.learn; b.atomLearn = app.atomLearn; b.molLearn = app.molLearn; b.bhLearn = app.bhLearn; b.coLearn = app.coLearn;
    b.learnJump = app.learnJump; b.atomLearnJump = app.atomLearnJump; b.molLearnJump = app.molLearnJump; b.bhLearnJump = app.bhLearnJump; b.coLearnJump = app.coLearnJump;
    b.blackhole = app.blackhole;
    b.showSettings = app.showSettings; b.showAbout = app.showAbout; b.showHistory = app.showHistory;
    b.sys = std::make_unique<orbit::SolarSystem>(app.sys);
    b.view = std::make_unique<orbit::OrbitView>(app.view);
    b.atom = std::make_unique<atom::AtomLab>(app.atom);
    b.atomView = std::make_unique<atom::AtomView>(app.atomView);
    b.molecule = std::make_unique<molecule::MoleculeLab>(app.molecule);
    b.prefs = std::make_unique<app::Prefs>(app.prefs);
    b.data = dataBenchSave();
    celestialBenchSave();   // 0.92.0
    b.set = app.set; b.journey = app.journey; b.tempK = app.tempK;
    b.dateNote = app.dateNote;
    std::snprintf(b.dateText, sizeof b.dateText, "%s", app.dateText); std::snprintf(b.timeText, sizeof b.timeText, "%s", app.timeText);
    app.prefs.motion = "off";                                       // the scenes move whatever Reduced motion says (a held jump or swing measures nothing); put back at the end
    b.list = sceneList(b);
    b.waits.clear(); b.rests.clear();
    for (int k = 0; k < int(waitDefs().size()); k++) if (onlyHas(waitDefs()[std::size_t(k)].id) || (SDL_getenv("PL_BENCH_ONLY") && onlyHas("response"))) b.waits.push_back(k);
    for (int k = 0; k < int(restDefs().size()); k++) if (onlyHas(restDefs()[std::size_t(k)].id) || (SDL_getenv("PL_BENCH_ONLY") && onlyHas("rest"))) b.rests.push_back(k);
    b.phase = 0; b.wAt = b.wTry = b.wStage = 0; b.rAt = b.rStage = 0;
    b.lines.assign(b.list.size(), std::string()); b.paths.assign(b.list.size(), std::string());
    b.lag.assign(b.list.size(), -1.0);
    b.pics.assign(b.list.size(), -1); b.picsS.assign(b.list.size(), -1.0); b.picsBy.assign(b.list.size(), std::string()); b.notes.assign(b.list.size(), {});
    b.results.clear(); b.responses.clear(); b.idle.clear(); b.text.clear(); b.note.clear(); b.cancelled = false; b.gpuChecked = false; b.gpuCheck = app::GpuVerdict(); b.gpuReady.clear();
    b.bhByScene.clear();
    b.gpu.make();
    b.run = std::make_unique<app::BenchRun>(activeScenes(b), b.warm, b.measure);
    b.stage = BenchState::Stage::Running;
    app.benchRunning = true;
    b.beginMs = app::frameCostNowMs() - t0;
}

void saveAndCopy(AppState& app, BenchState& b) {
    b.text = app::benchResultText(b.env, b.results, b.responses, b.idle);
    {   // 0.55.7: the report ends with the last 40 lines of the graphics card's light paths' log (app/gpu_guard.h), so one paste carries both
        const std::vector<std::string> tail = app::gpuGuard().logTail(40);
        b.text += "\nThe graphics card's light paths, the last " + std::to_string(tail.size()) + " lines of " + (app::gpuGuard().logPath().empty() ? std::string("their log") : app::gpuGuard().logPath()) + ":\n";
        for (const std::string& l : tail) b.text += l + "\n";
        if (tail.empty()) b.text += "(no log)\n";
    }
    {   // 0.63.0 (Vulkan step 5): the card programs' guards of this start's API and their states
        const auto state = [](const app::GpuGuard& g) {
            if (!g.started()) return std::string("not started in this run");
            if (!g.allowed()) return "off: " + (g.offText().empty() ? std::string("switched off by its guard") : g.offText());
            return std::string(g.guarded() ? "allowed, guarded (it has not passed yet with this version and driver)" : "passed (ok)");
        };
        std::vector<std::pair<std::string, app::GpuGuard*>> gs;
        if (g_vk) { gs.push_back({"vulkan", &app::gpuVulkanGuard()}); for (const auto& x : app::vulkanCardGuards()) gs.push_back(x); }
        else gs = {{"lightpaths", &app::gpuGuard()}, {"sky", &app::gpuSkyGuard()}, {"slice", &app::gpuSliceGuard()}, {"jump", &app::gpuJumpGuard()}, {"molcloud", &app::gpuMolCloudGuard()}};
        b.text += std::string("\nThe card programs' guards (") + "Vulkan" + "):\n";
        for (const auto& [name, g] : gs) b.text += "  " + name + ": " + state(*g) + "\n";
    }
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-RESULT-BEGIN\n%s\nPLBENCH-RESULT-END\n", b.text.c_str());   // (for automatic runs: the result on stdout)
    SDL_SetClipboardText(b.text.c_str());
    SDL_Time now = 0; SDL_DateTime dt{};
    SDL_GetCurrentTime(&now); SDL_TimeToDateTime(now, &dt, true);
    const std::string name = app::benchFileName({dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second});
    std::string why;
    b.noteFailed = true;
    b.note = "The result could not be saved to a file.";
    for (const std::string& folder : shotFolders()) {
        SDL_CreateDirectory(folder.c_str());
        const std::string path = app::joinPath(folder, name);
        if (SDL_SaveFile(path.c_str(), b.text.data(), b.text.size())) { b.note = "Saved to " + path + ". It is also on the clipboard."; b.noteFailed = false; std::printf("Benchmark result: %s\n", path.c_str()); break; }
        why = SDL_GetError();
    }
    if (b.noteFailed && !why.empty()) b.note += " (" + why + ") It is on the clipboard.";
    (void)app;
}

// 0.83.0: ui.resize_blackhole's window put back, and what was done said under its scene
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
            const app::BenchSceneText& t = sceneText(b.list[std::size_t(i)]);
            app::BenchScene r = b.run->result(i);
            r.id = t.id; r.name = t.name; r.what = t.what;
            r.line = b.lines[std::size_t(i)]; r.path = b.paths[std::size_t(i)]; r.pictures = b.pics[std::size_t(i)]; r.picturesS = b.picsS[std::size_t(i)]; r.picturesBy = b.picsBy[std::size_t(i)];
            r.notes = b.notes[std::size_t(i)];
            if (std::size_t(i) < b.lag.size() && isBlackHoleKind(t.kind)) r.lagMs = std::max(0.0, b.lag[std::size_t(i)]);   // 0.83.0
            if (std::size_t(i) < b.ownLeft.size() && b.ownLeft[std::size_t(i)] > 0) {
                char lo[200];
                std::snprintf(lo, sizeof lo, "%d frame%s left out of the counted frames: the benchmark's own numbers (a result read, a picture comparison) took %.1f ms of them", b.ownLeft[std::size_t(i)], b.ownLeft[std::size_t(i)] == 1 ? "" : "s", b.ownLeftMs[std::size_t(i)]);
                r.notes.push_back(lo);
            }
            const auto bh = b.bhByScene.find(i);
            if (bh != b.bhByScene.end() && t.kind == app::BenchKind::BlackHole) { const std::vector<std::string> l = app::benchBlackHoleLines(bh->second); r.notes.insert(r.notes.end(), l.begin(), l.end()); }
            b.results.push_back(r);
        }
    }
    b.bhByScene.clear();
    b.env.cancelled = cancelled;
    b.env.peakMB = b.peakMB;
    b.env.gpuTimer = b.gpu.ok && std::any_of(b.results.begin(), b.results.end(), [](const app::BenchScene& s) { return s.gpuSamples > 0; });
    b.env.gpuReliable = b.env.gpuTimer && b.gpuChecked && b.gpuCheck.reliable;
    b.env.gpuCheck = b.gpuChecked ? b.gpuCheck.why : std::string();
    if (g_vk && g_vk->benchRejected() > 0) b.env.gpuCheck += "; " + std::to_string(g_vk->benchRejected()) + " frame(s) whose timestamps were thrown away (a zero, an end before its start, or over 10 s)";   // 0.63.1
    if (b.toSceneMs >= 0) {                              // 0.63.1: the start, part by part
        char s[400];
        std::snprintf(s, sizeof s, "%.0f ms from Start to the first scene's warm-up (settings kept and the run made %.0f ms; two frames showing \"Preparing the benchmark ...\"; "
                      "the GPU timer's check %.0f ms, %d known loads; the first scene set up %.0f ms); then the swapchain made again for VSync off %.0f ms",
                      b.toSceneMs, b.beginMs, b.checkMs, b.checkLoads, b.setupMs, b.swapMs);
        b.env.startParts = s;
    }
    restore(app, b);
    if (SDL_getenv("PL_BENCH")) std::printf("PLBENCH-STATE after %s\n", stateLine(app).c_str());
    b.gpu.destroy();
    b.cancelled = cancelled;
    orbit::SunPhotoSource::get().hold(false);   // 0.94.0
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
double ticksMs(Uint64 from) { return static_cast<double>(SDL_GetPerformanceCounter() - from) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); }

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
            // 0.98.2: the switch into the Orbit Lab: its one-time card work (the lines' start-up check and first full use, lines_check.cpp; the card programs its
            // helper processes make first) is done in the preparation, so the timed switch measures the switch. On GitHub's software Vulkan the first try after
            // orbit.porkchop hit the 15 s cap in 0.98.0 and 0.98.1 ([15000, 519.1, 7.5] ms) while the later tries took milliseconds. Tries 2 and 3 were warm anyway.
            b.wWarm = std::string(waitDefs()[std::size_t(w)].id) == "response.lab_switch.blackhole_orbit";
            if (b.wWarm) app.lab = 0;
        }
        else if (b.wStage == 4) {                                    // settled: the action, timed from here
            b.wT0 = SDL_GetPerformanceCounter();
            waitAct(app, w, b.wTry);
            if (std::string(waitDefs()[std::size_t(w)].id) == "response.blackhole_dolly") {   // 0.83.0: one notch, eased as the wheel does (main.cpp stops app.bhCam while the benchmark runs)
                b.bhCam = blackhole::CameraMotion();
                blackhole::stepDistance(app.blackhole, b.bhCam, 1, false);
                b.dollyT = SDL_GetPerformanceCounter();
            }
            b.wStage = 2; b.wStageS = 0; b.wWorst = 0; b.wFrames = 0;
        }
        if (b.wStage == 2 && blackhole::cameraMoving(b.bhCam)) {      // 0.83.0: response.blackhole_dolly's eased step, by the clock
            const Uint64 t = SDL_GetPerformanceCounter();
            const double dt = std::clamp(static_cast<double>(t - b.dollyT) / static_cast<double>(SDL_GetPerformanceFrequency()), 0.0, 0.1);
            b.dollyT = t;
            blackhole::cameraTick(app.blackhole, b.bhCam, dt, false);
        }
        app.vsync = true;                                             // as the user waits: VSync on (with it off the frame loop takes a whole core and the
                                                                      // workers below normal priority wait for it on a PC with few cores)
    } else if (b.phase == 2) {
        if (b.rAt >= int(b.rests.size())) { nextPhase(app, b); return; }
        if (b.rStage == 0) { restPrepare(app, b.rests[std::size_t(b.rAt)]); b.rStage = 1; b.rStageS = 0; }
        if (b.rStage == 2 && envHas("PL_BENCH_BUSY")) {           // (the UI check: a lab made busy on purpose: 20 ms of the processor every frame)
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
        // the state before is finished: act next frame. 0.98.1: and no porkchop grid left over from an earlier scene (orbit.porkchop) still being solved or
        // its card's steps under way: it kept the Orbit Lab unfinished after the action (and the guards held the lines card's steps behind it), so the first
        // response.lab_switch.blackhole_orbit after orbit.porkchop hit the cap on GitHub (0.98.0: [15000, 485.9, 3.3] ms). That wait is preparation, not
        // the response: up to 60 s for it (as the rests wait for the lines card), then the wait goes on as before.
        const bool porkIdle = celestialIdle();
        if (b.wStage == 1 && b.wWarm) {                           // 0.98.2: the Orbit Lab first, until finished (up to 60 s, as the rests wait for the lines card)
            if ((labFinishedNow(app, b) && porkIdle && b.wStageS >= 0.3) || b.wStageS > 60) {
                std::printf("PLBENCH-PREP %s: the Orbit Lab shown first for %.1f s%s%s\n", waitDefs()[std::size_t(w)].id, b.wStageS, labFinishedNow(app, b) ? "" : ", not finished: ",
                            labFinishedNow(app, b) || !b.R ? "" : benchLabWaitingFor(app, *b.R).c_str());
                b.wWarm = false; app.lab = blackhole::kLabIndex; b.wStageS = 0;
            }
            return;
        }
        if (b.wStage == 1 && !porkIdle && b.wStageS > 0.3 && !b.wPorkSaid) { b.wPorkSaid = true; std::printf("PLBENCH-PREP %s waits for a porkchop grid left from an earlier scene\n", waitDefs()[std::size_t(w)].id); }
        if (b.wStage == 1 && ((labFinishedNow(app, b) && b.wStageS >= 0.3 && porkIdle) || (b.wStageS > responseCapS() && (porkIdle || b.wStageS > 60)))) { b.wStage = 4; b.wPorkSaid = false; }
        else if (b.wStage == 2) {
            b.wWorst = std::max(b.wWorst, frameMs);
            b.wFrames++;
            const bool done = labFinishedNow(app, b) && !blackhole::cameraMoving(b.bhCam), capped = !done && b.wStageS > responseCapS();
            if (done || capped) {
                if (b.responses.size() <= std::size_t(b.wAt)) {
                    const WaitDef& d = waitDefs()[std::size_t(w)];
                    app::BenchResponse r; r.id = d.id; r.name = d.name; r.what = d.what;
                    b.responses.push_back(r);
                }
                app::BenchResponse& r = b.responses[std::size_t(b.wAt)];
                r.ms.push_back(capped ? responseCapS() * 1000 : ticksMs(b.wT0));
                r.worstFrameMs.push_back(b.wWorst);
                if (capped) r.capped++;
                std::printf("PLBENCH-WAIT %s %.1f ms frames=%d%s%s\n", r.id.c_str(), r.ms.back(), b.wFrames, capped ? " (capped) waiting for: " : "", capped && b.R ? benchLabWaitingFor(app, *b.R).c_str() : "");
                b.wStage = 3; b.wStageS = 0;
            }
        } else if (b.wStage == 3 && b.wStageS >= 0.2) {             // a short pause, then the next try
            if (++b.wTry >= waitTries(b.waits[std::size_t(b.wAt)])) { b.wTry = 0; b.wAt++; }
            b.wStage = 0;
        }
    } else if (b.phase == 2 && b.rAt < int(b.rests.size())) {
        const RestDef& d = restDefs()[std::size_t(b.rests[std::size_t(b.rAt)])];
        b.rStageS += frameMs / 1000;
        const bool bh = app.lab == blackhole::kLabIndex;
        if (b.rStage == 1) {
            const bool fin = labFinishedNow(app, b);
            // 0.75.1: the Orbit Lab's card lines are decided by guarded steps, one a frame, behind the helper processes that make each card program first (about 8 s here with
            // LP_NUM_THREADS=1 at 2560 x 1369): the cap is a minute for them, so the rest is not counted while the lab is still deciding how to draw (each frame of it is a new picture)
            const double capS = app.lab == 0 && !orbit::linesCardSettled(b.R ? b.R->vulkan() : false) ? 60.0 : app::kBenchIdleSettleCapS;
            if ((fin && b.rStageS >= 0.5) || b.rStageS > capS) {   // finished (or waited long enough): count from here
                b.rNow = app::BenchIdle();
                // (0.67.0: the Orbit Lab keeps its picture too: its pictures drawn anew count as redraws)
                b.rNow.id = d.id; b.rNow.name = d.name; b.rNow.threads = b.env.threads; b.rNow.keepsPicture = bh || app.lab == 0; b.rNow.settled = fin;
                b.rCpu0 = processCpuSeconds(); b.rT0 = SDL_GetPerformanceCounter(); b.rRedraw0 = app.lab == 0 ? app.orbitPictures : b.R ? b.R->lensRedraws() : 0; b.rGpuSum = 0; b.rGpuN = 0;
                app.orbitKeyWhy.clear(); app.orbitDrawnWhy.clear();
                b.rStage = 2; b.rStageS = 0;
            }
        } else if (b.rStage == 2) {
            b.rNow.frames++;
            if (bh && b.R && (!app.blackholeView.settled() || b.R->glareBusy() || app.blackholeView.fineThreadBusy())) b.rNow.workerBusy = true;
            if (b.rStageS >= app::kBenchIdleS) {
                const double wall = ticksMs(b.rT0) / 1000, cpu = processCpuSeconds();
                b.rNow.cpuShare = b.rCpu0 >= 0 && cpu >= 0 && wall > 0 && b.env.threads > 0 ? (cpu - b.rCpu0) / wall / b.env.threads : -1;
                b.rNow.redraws = app.lab == 0 ? app.orbitPictures - b.rRedraw0 : b.R ? b.R->lensRedraws() - b.rRedraw0 : 0;
                b.rNow.gpuMs = b.rGpuN > 0 && b.gpuChecked && b.gpuCheck.reliable ? b.rGpuSum / b.rGpuN : -1;
                if (app.lab == 0 && b.rNow.redraws > 3) {
                    b.rNow.why = app.orbitKeyWhy.empty() ? "no run of 30 frames in a row was seen" : app.orbitKeyWhy;
                    // 0.85.2: every picture drawn anew in the 3 s, by why (main.cpp): on the owner's PC no run of 30 still frames was seen, so the line above named nothing
                    std::string by;
                    for (const auto& w : app.orbitDrawnWhy) by += (by.empty() ? "" : "; ") + w.first + " " + std::to_string(w.second);
                    if (!by.empty()) b.rNow.why += ". Drawn anew because (pictures): " + by;
                }
                b.idle.push_back(b.rNow);
                std::printf("PLBENCH-REST %s %s cpu=%.3f redraws=%ld worker=%d frames=%d%s%s\n", b.rNow.id.c_str(), app::benchIdleBusy(b.rNow) ? "busy" : "quiet", b.rNow.cpuShare, b.rNow.redraws, b.rNow.workerBusy ? 1 : 0, b.rNow.frames, b.rNow.why.empty() ? "" : " why: ", b.rNow.why.c_str());
                b.rAt++; b.rStage = 0;
                if (b.rAt >= int(b.rests.size())) nextPhase(app, b);
            }
        }
    }
}
}  // namespace

// 0.56.1: the lab on screen has its finished picture (nothing being made for it): the start-up time, the waits and the rest use it
bool benchLabFinished(AppState& app, render::Renderer2D& R);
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
    if (app.lab == collider::kLabIndex) return !colliderRunner().busy() && !colliderRunner().stepping();   // 0.105.0
    if (app.lab == blackhole::kLabIndex)                     // 0.79.0: and the streaks' field made (gas.h streakFieldReady)
        return app.blackholeView.settled() && !R.glareBusy() && (!(blackhole::gasOn(app.blackhole) && app.blackhole.gasPattern) || blackhole::streakFieldReady()) &&
               (!(app.blackhole.showRadii && blackhole::shown(app.blackhole).bend) || blackhole::specialRadiiReady(blackhole::shown(app.blackhole)));   // 0.109.0: the special radii made
    if (app.lab == 1) {
        const atom::AtomLab& L = app.atom;
        if (L.p.view == "Orbit" || L.chartOn()) return true;
        return L.s.k >= L.cloudCap() && !L.s.trans;
    }
    if (app.lab == 0 && celestialBusy()) return false;     // 0.92.0: a porkchop grid being solved
    if (app.lab == 0 && orbit::SunPhotoSource::get().busy()) return false;   // 0.94.0: NASA's photo of the Sun being downloaded or read
    if (app.lab == 0 && app.jumpWaiting) return false;     // 0.67.0: a far jump's walk under way (its picture is not drawn yet)
    if (app.lab == 0 && !orbit::linesCardSettled(R.vulkan())) return false;   // 0.68.0: the card's lines still being made and checked (drawn anew each frame)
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
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("A test of about %d minutes: it measures the scenes that are hard to draw, how long you wait for a picture, and whether each lab is quiet at rest.", int(std::lround(app::benchPlannedS() / 60)));
    ImGui::PopStyleColor(2);
}

void benchmarkTestHook(AppState& app) {
    static int frames = 0;
    // 0.68.0 (checks: the pictures of the card's programs against the processor's): PL_BENCH_SETUP=<id> sets up that scene as the benchmark does
    // (orbit.heaviest, orbit.real_fast, orbit.earth, orbit.saturn, molecule.density, molecule.vib_density) at the third frame; the app then runs on as
    // usual (PL_FIXED_DT: the same frames each run; the camera is not turned)
    static const char* orbitScene = SDL_getenv("PL_BENCH_SETUP");
    if (orbitScene && frames == 2) {
        const std::string id = orbitScene;
        if (id == "orbit.heaviest") orbitHeaviest(app);
        else if (id == "orbit.real_fast") orbitRealFast(app);
        else if (id == "orbit.earth") orbitClose(app, "Earth", kEarthZoom);
        else if (id == "orbit.saturn") orbitClose(app, "Saturn", kSaturnZoom);
        else if (id == "molecule.density") moleculeSetup(app, app::BenchKind::MoleculeDensity);
        else if (id == "molecule.vib_density") moleculeSetup(app, app::BenchKind::MoleculeVibDensity);
    }
    const char* v = SDL_getenv("PL_BENCH");
    if (!v) { if (orbitScene) frames++; return; }
    if (++frames != 5) return;
    st(app).allScenes = SDL_getenv("PL_BENCH_RISK") != nullptr || SDL_getenv("PL_BENCH_ALL") != nullptr;   // for automatic checks: ticks "All scenes"
    if (std::string(v) == "start") begin(app); else st(app).stage = BenchState::Stage::Ask;
}

void benchmarkBeginFrame(AppState& app, render::Renderer2D& renderer, int fbW, int fbH) {
    if (!app.bench || app.bench->stage != BenchState::Stage::Running) return;
    BenchState& b = *app.bench;
    b.R = &renderer;
    if (app.liveFrame) { std::printf("Benchmark stopped: the window was moved or resized\n"); finish(app, b, true); return; }   // the numbers would be wrong
    if (app.pane || app.shot.requested) { finish(app, b, true); return; }        // something got in the way: stop and give everything back (a Journey is the benchmark's own)
    if (!b.gpuChecked) {                                 // once, before the first scene
        if (b.prepFrames++ < 2) return;                  // 0.63.1: two frames first, so the box shows "Preparing the benchmark ..." before the check
        b.gpuChecked = true;
        const double c0 = app::frameCostNowMs();
        g_checkLoads = 0;
        b.gpuCheck = checkGpuTimer(renderer, app.canvasW, app.canvasH, fbW, fbH);
        b.checkMs = app::frameCostNowMs() - c0; b.checkLoads = g_checkLoads;
        std::printf("GPU timer check: %s: %s\n", b.gpuCheck.reliable ? "reliable" : "NOT reliable", b.gpuCheck.why.c_str());
    }
    if (b.phase == 0 && b.run->sceneCount() == 0) nextPhase(app, b);
    if (b.phase >= 1) { if (b.stage == BenchState::Stage::Running) partsBeginFrame(app, b); return; }
    const int i = b.run->sceneToSetUp();
    if (i >= 0) {
        const int idx = b.list[std::size_t(i)];
        resizeDone(b);                                   // 0.83.0: the window back before the next scene
        b.bhLastU = -1e9; b.bhRestS = -1; b.bhKind = -1; b.bhHave = false;
        for (double& x : b.bhMoveS) x = 0;
        b.lastU = 0; for (auto& r : b.split) for (double& x : r) x = 0;
        const double s0 = app::frameCostNowMs();
        setupScene(app, b, idx);
        b.lines[std::size_t(i)] = sceneLine(app, b, idx);
        if (g_resize.on) b.resizeRun = i;
        b.run->setUpDone();
        if (i == 0) { b.setupMs = app::frameCostNowMs() - s0; b.toSceneMs = app::frameCostNowMs() - b.startT0; }   // 0.63.1
        b.sceneFrame = 0; b.measFrame = -1; b.picLast = -1;
        if (sceneText(idx).kind == app::BenchKind::BlackHole) b.bhByScene[i].fineStartMs = app.blackholeView.fineFillMs();   // 0.55.8
        std::printf("PLBENCH-SCENE %s\n", sceneText(idx).id.c_str());
    }
    if (b.run->sceneToSetUp() < 0 && b.run->scene() < int(b.list.size())) {      // what moves in the scene
        const int idx = b.list[std::size_t(b.run->scene())];
        b.measFrame = b.run->measuring() ? b.measFrame + 1 : -1;
        if (g_resize.on && b.measFrame == 0) b.resizeAllocs = renderer.lensImageAllocs();
        // 0.84.0: the checks that compare two runs at a frame (PL_BENCH_SHOT_FRAME with PL_FIXED_DT): the moves follow the frame count, not the frames' real
        // times. By the real times the card's run and the processor's turned atom.all_classic to different angles by frame 30 on a loaded machine (0.83.0's
        // full run on GitHub: 5402 of 256000 pixels over 8 levels).
        static const double shotFixedDt = SDL_getenv("PL_BENCH_SHOT_FRAME") && SDL_getenv("PL_FIXED_DT") ? std::atof(SDL_getenv("PL_FIXED_DT")) : 0.0;
        const double u = shotFixedDt > 0 ? b.sceneFrame * shotFixedDt : sceneU(b), dt = std::clamp(u - b.lastU, 0.0, 0.1);
        b.lastU = u;
        if (sceneText(idx).kind == app::BenchKind::BlackHole) sampleBlackHole(app, b, renderer);   // 0.55.5
        if (isBlackHoleKind(sceneText(idx).kind) && b.run->measuring() && std::size_t(b.run->scene()) < b.lag.size()) {   // 0.83.0: the lag (how old the shown picture is: blackhole_view.h lagMs)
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
    if (!app.bench || app.bench->stage != BenchState::Stage::Running) return;
    GpuTimer& g = app.bench->gpu;
    if (!g.ok || g.active >= 0) return;
    if (g_vk) {                                          // 0.63.0: the next vk.render() is timed
        // 0.63.1: only frames that are counted (a scene's counted time, a lab at rest being counted): a warm-up frame's result, a frame or two late, was
        // counted in the scene before (here a slow scene's card time came out above its frame time)
        BenchState& bs_ = *app.bench;
        const BenchState& bs = bs_;
        const bool counted = (bs.phase == 0 && bs.run && bs.run->measuring()) || (bs.phase == 2 && bs.rStage == 2);
        if (!counted) return;
        bs_.gpuFrameNo++;
        if (!g_vk->benchMark(bs_.gpuFrameNo)) g.framesSkipped++; else bs_.gpuFrameMarked = bs_.gpuFrameNo;
    }
}

void benchmarkGpuEnd(AppState& app) {
    if (!app.bench) return;
    BenchState& b = *app.bench;
    GpuTimer& g = b.gpu;
    (void)g;                                             // (Vulkan: each frame waits for its slot's fence: PL_BENCH_FINISH needs nothing more)
    // (development and the checks: PL_BENCH_SHOT="a" or "a,b": each scene's picture saved as <id>.bmp a s into its counted time, and as <id>_2.bmp at b s)
    static double shotAt[2] = {-1, -1};
    static const bool shotRead = [] { if (const char* v = SDL_getenv("PL_BENCH_SHOT")) std::sscanf(v, "%lf,%lf", &shotAt[0], &shotAt[1]); return true; }();
    (void)shotRead;
    // 0.80.1: PL_BENCH_SHOT_FRAME="n" (the checks that compare two runs, check_atom_chip.py classic): the picture saved at the scene's n-th frame instead.
    // A scene that moves by its frame count (the side view's zoom, the Slice's cut: atom_bench.cpp benchFrame) is then at the same place in both runs;
    // by the clock, a slower run (the CPU's) was caught some frames earlier (ROADMAP fix of 0.75.2: the scale bar 319 px against 350)
    static const int shotFrame = SDL_getenv("PL_BENCH_SHOT_FRAME") ? std::atoi(SDL_getenv("PL_BENCH_SHOT_FRAME")) : 0;
    const bool scenesNow = b.stage == BenchState::Stage::Running && b.run && b.phase == 0;
    const int shotK = !scenesNow || b.shotFor != b.run->scene() ? 0 : b.shotK;
    const bool shotDue = shotFrame > 0 ? shotK == 0 && b.sceneFrame >= shotFrame && b.run->sceneToSetUp() < 0
                                       : shotK < 2 && shotAt[shotK] >= 0 && b.run->measuring() && b.run->sceneElapsedS() >= shotAt[shotK];
    if (scenesNow && shotDue && b.run->scene() < int(b.list.size())) {
        b.shotFor = b.run->scene(); b.shotK = shotK + 1;
        const ImGuiIO& io = ImGui::GetIO();
        const int W = int(io.DisplaySize.x * io.DisplayFramebufferScale.x + 0.5f), H = int(io.DisplaySize.y * io.DisplayFramebufferScale.y + 0.5f);
        std::vector<uint8_t> vpx;                       // 0.63.0: Vulkan: the frame just drawn, read back (RGBA, top row first)
        int vw = 0, vh = 0;
        const bool vok = g_vk && g_vk->readback(vpx, vw, vh) && vw == W && vh == H;
        if (SDL_Surface* shot = W > 0 && H > 0 && vok ? SDL_CreateSurface(W, H, SDL_PIXELFORMAT_ABGR8888) : nullptr) {
            for (int y = 0; y < H; y++) std::memcpy(static_cast<uint8_t*>(shot->pixels) + std::size_t(y) * std::size_t(shot->pitch), vpx.data() + std::size_t(y) * std::size_t(W) * 4, std::size_t(W) * 4);
            SDL_SaveBMP(shot, (sceneText(b.list[std::size_t(b.run->scene())]).id + (shotK ? "_2" : "") + ".bmp").c_str());
            SDL_DestroySurface(shot);
        }
        b.grabSkip = true;
    }
}

void benchmarkEndFrame(AppState& app, double frameMs, double cpuMs, const app::BenchFrameCost* last) {
    if (!app.bench || app.bench->stage != BenchState::Stage::Running) return;
    BenchState& b = *app.bench;
    // the GPU results that are ready now (they come a frame or two late), oldest first: kept with their frame's tag until the frame's decision is known (below)
    GpuTimer& g = b.gpu;
    (void)g;
    if (g_vk) {                                          // 0.63.0: Vulkan's timestamps
        std::vector<std::pair<double, double>> v;
        std::vector<long> tags;
        g_vk->benchCollect(v, &tags);
        for (std::size_t i = 0; i < v.size(); i++) b.gpuReady.push_back(GpuSample{v[i].first, v[i].second, i < tags.size() ? tags[i] : -1});
    }
    // 0.75.1: a result goes to the run when its frame was counted and is dropped when the frame was left out of the count (a result comes back a frame or two after its
    // frame, untagged until now: 0.75.0 counted the card's time of frames whose own time was left out: blackhole.moving_gas under LP_NUM_THREADS=1 read 1.25-1.45 x its frame time)
    const auto settle = [&](bool counted) {
        if (b.gpuFrameMarked >= 0) { b.frameCounted.push_back({b.gpuFrameMarked, counted}); b.gpuFrameMarked = -1; if (b.frameCounted.size() > 64) b.frameCounted.erase(b.frameCounted.begin()); }
        for (std::size_t i = 0; i < b.gpuReady.size();) {
            const GpuSample r = b.gpuReady[i];
            const auto it = std::find_if(b.frameCounted.begin(), b.frameCounted.end(), [&](const std::pair<long, bool>& e) { return e.first == r.tag; });
            if (it == b.frameCounted.end()) {            // (its frame is not decided yet, or too old to be known: waits, at most 64 frames)
                if (r.tag < b.gpuFrameNo - 64) b.gpuReady.erase(b.gpuReady.begin() + std::ptrdiff_t(i)); else i++;
                continue;
            }
            if (it->second) {
                if (b.run) b.run->gpuSample(r.busyMs, r.spanMs);     // (the run may be gone: the last rest ended the benchmark in this frame)
                if (b.phase == 2 && b.rStage == 2) { b.rGpuSum += r.busyMs; b.rGpuN++; }
            }
            b.gpuReady.erase(b.gpuReady.begin() + std::ptrdiff_t(i));
        }
    };
    if (SDL_Window* w = g_window) {   // 0.15 stage 2: a scene during which the window lost focus or was minimised is flagged in the report
        const SDL_WindowFlags fl = SDL_GetWindowFlags(w);
        b.run->noteWindow((fl & SDL_WINDOW_INPUT_FOCUS) != 0, (fl & SDL_WINDOW_MINIMIZED) != 0);
    }
    {   // the app's memory, four times a second
        const double now = SDL_GetTicks() / 1000.0;
        if (now - b.lastMemS >= 0.25) { b.lastMemS = now; b.peakMB = std::max(b.peakMB, processMemoryMB()); }
    }
    if (b.phase >= 1) { partsEndFrame(app, b, frameMs); settle(true); return; }
    const int sc = b.run->scene();
    // (0.63.1: the frame after a read-back is not counted either: its time, from the frame before's start, holds the read-back; 0.63.0 counted it)
    // 0.68.1: the benchmark's own measuring must not land in a counted frame (the owner's 0.68.0 run: 19.6 ms of "the benchmark's numbers" in a film_tilt frame, the picture
    // comparison; this box: 220 ms of a result read). The frame whose time holds more than 1 ms of the benchmark's numbers is left out of the counted frames, and the report
    // says how many and how long (no other special case)
    const bool ownLeftOut = last && last->bookMs > 1.0 && b.run->measuring() && sc < int(b.list.size());
    if (ownLeftOut) {
        if (b.ownLeft.size() < b.list.size()) { b.ownLeft.assign(b.list.size(), 0); b.ownLeftMs.assign(b.list.size(), 0.0); }
        b.ownLeft[std::size_t(sc)]++; b.ownLeftMs[std::size_t(sc)] += last->bookMs;
    }
    const bool grabbed = b.grabSkip || b.grabPrev || ownLeftOut;   // (0.100.2: film_tilt's read-backs gone with the Film look)
    b.grabPrev = b.grabSkip;
    b.grabSkip = false;
    if (sc < int(b.list.size()) && b.run->sceneToSetUp() < 0 && b.R) {
        const int idx = b.list[std::size_t(sc)];
        // new pictures while counted (0.56.1)
        const long c = pictureCounter(app, *b.R, idx);
        if (c >= 0) {
            if (b.run->measuring()) { if (b.pics[std::size_t(sc)] < 0) b.pics[std::size_t(sc)] = 0; if (b.picLast >= 0) b.pics[std::size_t(sc)] += std::clamp(c - b.picLast, 0L, 1L); }   // (at most one new picture a frame: the one shown)
            // 0.67.0: the Black Hole Lab's scenes: the time of the frames whose view changed (they needed a new picture; a frame at rest does not)
            if (app.lab == blackhole::kLabIndex) {
                const blackhole::Settings v = blackhole::shown(app.blackhole);
                const double key[6] = {v.yaw, v.pitch, v.dist, v.spin, v.fovDeg, double(static_cast<int>(v.look))};
                const bool moved = !std::equal(key, key + 6, b.bhViewKey);
                std::copy(key, key + 6, b.bhViewKey);
                if (b.run->measuring() && moved) { double& m = b.picsS[std::size_t(sc)]; m = std::max(m, 0.0) + frameMs / 1000; }
            }
            b.picLast = c;
            b.picsBy[std::size_t(sc)] = picturesBy(app, idx);
        }
        // atom.nucleus_density: the two halves apart (still, turning) and the density grids made in each
        const app::BenchSceneText& t = sceneText(idx);
        if (t.kind == app::BenchKind::Atom && t.atomWhich == atom::kBenchNucleusDensity && b.run->measuring()) {
            const int h = b.run->sceneElapsedS() < 0.5 * b.measure ? 0 : 1;
            if (b.split[h][0] == 0) b.gridsAt[h] = app.atomView.densityGridsMade();
            b.split[h][0] += 1; b.split[h][1] += frameMs; b.split[h][2] += cpuMs;
            const long made = app.atomView.densityGridsMade();
            char l[300];
            std::vector<std::string>& nt = b.notes[std::size_t(sc)];
            nt.clear();
            if (!app.atom.s.densityDrawn) nt.push_back("WARNING: this frame is not the Density look (the nucleons are drawn): the numbers below are not the Density look's");   // 0.68.1 (0.66.0-0.68.0 measured the nucleons at the owner's window size)
            for (int k = 0; k < 2; k++) if (b.split[k][0] > 0) {
                const long grids = (k == 0 ? (b.split[1][0] > 0 ? b.gridsAt[1] : made) : made) - b.gridsAt[k];
                std::snprintf(l, sizeof l, "%s: %.0f frames, %.2f ms a frame (%.1f fps), CPU work %.2f ms; the density grid made %ld times", k == 0 ? "Standing still" : "Turning",
                              b.split[k][0], b.split[k][1] / b.split[k][0], 1000.0 * b.split[k][0] / b.split[k][1], b.split[k][2] / b.split[k][0], grids);
                nt.push_back(l);
            }
        }
        // (0.63.1: once: 0.63.0 compared the two whole pictures again in every frame after the one at rest, in the counted time)
        if (b.run->measuring()) b.paths[std::size_t(sc)] = scenePath(app, b, idx, sc);
    }
    static const bool slowLog = envHas("PL_BENCH_SLOW");                  // (development: the frames over 250 ms, with their scene)
    if (slowLog && frameMs > 250 && sc < int(b.list.size())) std::printf("PLBENCH-SLOW %s %.0f ms %s at %.2f s\n", sceneText(b.list[std::size_t(sc)]).id.c_str(), frameMs, b.run->measuring() ? "counted" : "warm-up", b.run->sceneElapsedS());
    if (last && sc == 0 && !b.run->measuring()) b.swapMs += last->swapchainMs;   // 0.63.1: the swapchain made again for VSync off (the first scene's warm-up)
    // 0.92.0: a card program that has not passed or failed its start-up check by the end of the warm-up would have the scene measured on the processor with a report that
    // says "once its start-up check has passed" (the loaded GitHub runner of 0.91.0's full tests: check_molecule.py card). The warm-up goes on until it is decided, at most kBenchHoldMaxS.
    bool hold = false;
    if (!b.run->measuring() && sc < int(b.list.size()) && b.run->sceneElapsedS() + frameMs / 1000 >= b.run->warmupS()) {
        if (b.holdScene != sc) { b.holdScene = sc; b.holdS = 0; }
        // 0.111.0: the same for the Black Hole Lab's exact sky: until the driver has made its program the picture is a coarse one that costs far less
        const bool skyWait = isBlackHoleKind(sceneText(b.list[std::size_t(sc)]).kind) && app.blackholeView.stats().skyPending;
        if (b.holdS < app::kBenchHoldMaxS && (skyWait || [&] { const std::string pt = scenePath(app, b, b.list[std::size_t(sc)], sc); return pt.find(app::kPathUndecidedCloud) != std::string::npos || pt.find(app::kPathUndecidedSurface) != std::string::npos; }())) { hold = true; b.holdS += frameMs / 1000; }
    }
    b.run->frame(frameMs, cpuMs, !grabbed, last, hold);
    settle(!grabbed);
    if (b.run->finished()) nextPhase(app, b);
}

void benchmarkWindow(AppState& app) {
    if (!app.bench) return;
    auditNote(std::string("benchstage ") + std::to_string(static_cast<int>(app.bench->stage)) + " running=" + std::to_string(app.benchRunning ? 1 : 0));
    BenchState& b = *app.bench;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float fs = ImGui::GetFontSize();
    const ImGuiWindowFlags fl = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    const bool esc = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    // The running box is a modal pop-up: while it is open ImGui ignores every other window (panels, header, tabs, settings). The picture is not ImGui,
    // so main.cpp also drops its wheel / drag / click / key handling (app::labInputAllowed). The dim behind a modal is made clear there, so the picture stays as it is.
    static const char* const kRunBox = "##benchrun";
    const bool running = b.stage == BenchState::Stage::Running;
    bool cancel = running && esc;
    if (running || ImGui::IsPopupOpen(kRunBox)) {
        if (running && !ImGui::IsPopupOpen(kRunBox)) ImGui::OpenPopup(kRunBox);
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 12 * fs / 16, vp->WorkPos.y + 12 * fs / 16), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.85f);
        if (ImGui::BeginPopupModal(kRunBox, nullptr, fl | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav)) {
            panelDecor(app::PanelKind::Floating);
            if (running) {
                const app::BenchRun& r = *b.run;
                if (b.phase == 0 && !b.gpuChecked) {    // 0.63.1: the timer's check and the first scene's set-up (seconds on some PCs)
                    ImGui::Text("Preparing the benchmark ...");
                    ImGui::TextDisabled("Checking the GPU timer, then setting up the first scene.");
                } else if (b.phase == 0 && r.sceneCount() > 0) {
                    const int shown = std::min(r.scene() + 1, r.sceneCount());
                    const app::BenchSceneText& t = sceneText(b.list[std::size_t(std::min(r.scene(), r.sceneCount() - 1))]);
                    ImGui::Text("Scene %d of %d: %s", shown, r.sceneCount(), t.id.c_str());
                    ImGui::Text("%s  %.1f s", r.measuring() ? "Counting" : "Warming up", r.sceneElapsedS());
                } else if (b.phase == 1 && b.wAt < int(b.waits.size())) {
                    ImGui::Text("Wait %d of %d: %s", b.wAt + 1, int(b.waits.size()), waitDefs()[std::size_t(b.waits[std::size_t(b.wAt)])].id);
                    ImGui::Text("Try %d of %d", b.wTry + 1, waitTries(b.waits[std::size_t(b.wAt)]));
                } else if (b.phase == 2 && b.rAt < int(b.rests.size())) {
                    ImGui::Text("At rest %d of %d: %s", b.rAt + 1, int(b.rests.size()), restDefs()[std::size_t(b.rests[std::size_t(b.rAt)])].id);
                    ImGui::Text("%s", b.rStage == 2 ? "Counting" : "Waiting for the finished picture");
                }
                const double fps = app.stats.avgFrame() > 0 ? 1000.0 / app.stats.avgFrame() : 0;
                ImGui::Text("Live: %.0f fps", fps);
                {   int allTries = 0, doneTries = b.wTry;
                    for (std::size_t q = 0; q < b.waits.size(); q++) { allTries += waitTries(b.waits[q]); if (int(q) < b.wAt) doneTries += waitTries(b.waits[q]); }
                    const double total = r.totalS() + allTries * app::kBenchResponsePlanS + b.rests.size() * app::kBenchIdlePlanS;
                    const double done = r.doneS() + (b.phase >= 1 ? doneTries * app::kBenchResponsePlanS : 0) + (b.phase >= 2 ? b.rAt * app::kBenchIdlePlanS : 0);
                    ImGui::ProgressBar(float(total > 0 ? std::min(1.0, done / total) : 1.0), ImVec2(24 * fs, 0)); }
                ImGui::TextDisabled("Everything else is locked until the test ends.");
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
        const bool benchShown = ImGui::Begin("Benchmark###bench", &open, fl);
        popFloatStyle();
        if (benchShown) {
            panelDecor(app::PanelKind::Floating);
            const std::vector<int> list = sceneList(b);
            const int count = int(list.size());
            const double planned = count * (app::kBenchWarmupS + app::kBenchMeasureS) + app::kBenchResponseActions * app::kBenchResponsePlanS + app::kBenchIdleEntries * app::kBenchIdlePlanS;
            ImGui::TextWrapped("This runs %d scenes that are hard to draw, each moving as you would move it (%.1f s of warm-up that is not counted, then %.1f s counted), then times %d waits "
                               "for a finished picture and leaves each lab alone for %.0f s. About %.0f minutes in all.",
                               count, app::kBenchWarmupS, app::kBenchMeasureS, app::kBenchResponseActions, app::kBenchIdleS, std::ceil(planned / 60));
            ImGui::Spacing();
            // everything between here and the buttons scrolls INSIDE the window, so Start / Cancel are always in view (the body's height is measured the frame before)
            static float bodyH = 0;
            const float buttonsH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
            const float room = std::max(60.0f, std::min(vp->WorkSize.y * 0.92f, vp->Size.y - std::max(0.0f, shellTopBarH()) - 2 * 8.0f) - ImGui::GetCursorPosY() - buttonsH - ImGui::GetStyle().ItemSpacing.y);
            const float childH = bodyH > 0 ? std::min(bodyH, room) : room;
            ImGui::BeginChild("##benchBody", ImVec2(0, childH), ImGuiChildFlags_None);
            for (int i = 0; i < count; i++) ImGui::BulletText("%s  %s", sceneText(list[std::size_t(i)]).id.c_str(), sceneText(list[std::size_t(i)]).name.c_str());
            ImGui::Checkbox("All scenes", &b.allScenes);
            if (ImGui::IsItemHovered()) ui::SetTooltip("Adds %d scenes: the easy ones and the old processor paths (the work done by the processor the way older versions did it). "
                                                          "Off by default; it makes the test longer.", app::kBenchAllScenes - app::kBenchHardScenes);
            ImGui::Spacing();
            ImGui::TextWrapped("VSync is switched off during the scenes (on for the waits and the rest), and the picture is drawn at the size it has now. "
                               "Close other programs for the most useful number. Do not move or resize the window: that stops the test. Your settings, the labs, the pages and the panels are put back when it ends, and Esc stops it. "
                               "Before the first scene the graphics card's timer is checked with a known load (about a second).");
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
        ImGui::SetNextWindowSize(ImVec2(std::min(52 * fs, vp->WorkSize.x * 0.97f), std::min(34 * fs, vp->WorkSize.y * 0.92f)), ImGuiCond_Appearing);
        bool open = true;
        pushFloatStyle();
        const bool resultShown = ImGui::Begin("Benchmark result###bench", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        popFloatStyle();
        if (resultShown) {
            panelDecor(app::PanelKind::Floating);
            ImGui::TextWrapped("%s, %s, Vulkan %s; %s", b.env.gpu.c_str(), b.env.vendor.c_str(), b.env.glVersion.c_str(), b.env.cpu.empty() ? "processor not available" : b.env.cpu.c_str());
            ImGui::TextWrapped("Window %d x %d, picture %d x %d pixels%s, screen %.0f Hz", b.env.windowW, b.env.windowH, b.env.pictureW, b.env.pictureH, b.env.fullscreen ? ", full screen" : "", b.env.refreshHz);
            ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, vec(look().w.line));      // the header row in the theme's colours (the default is dark on every theme)
            if (ImGui::BeginTable("##benchtable", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {   // 0.56.1: the summary, slowest first
                for (const char* h : {"Scene", "fps", "1 % low", "Pictures/s", "Lag", "Reaches", "Limited by"}) ImGui::TableSetupColumn(h);
                ImGui::TableHeadersRow();
                for (const app::BenchSummaryRow& r : app::benchSummary(b.results, b.env.refreshHz, b.env.gpuReliable)) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextWrapped("%s", r.id.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", r.avgFps);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", r.low1Fps);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", r.picsPerS);
                    ImGui::TableNextColumn(); if (r.lagMs >= 0) ImGui::Text("%.1f ms", r.lagMs); else ImGui::TextUnformatted("-");   // 0.83.0
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(r.reaches > 0 ? "yes" : r.reaches == 0 ? "no" : "not known");
                    ImGui::TableNextColumn(); ImGui::TextWrapped("%s", r.limitedBy.c_str());
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, b.noteFailed ? vec(look().w.danger) : vec(look().w.muted));
            ImGui::TextWrapped("%s", b.note.c_str());
            ImGui::PopStyleColor();
            ImGui::Spacing();
            if (ImGui::Button("Copy result")) SDL_SetClipboardText(b.text.c_str());
            ImGui::SameLine();
            if (ImGui::Button("Close") || esc) open = false;
            ImGui::TextDisabled("To send it: paste the result into your message to Claude.");
        }
        ImGui::End();
        if (!open) { b.stage = BenchState::Stage::Closed; b.text.clear(); }
    }
}

}  // namespace ui
