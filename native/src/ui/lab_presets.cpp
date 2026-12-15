#include "ui/lab_presets.h"
#include "ui/orbit_actions.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "app/bench.h"
#include "app/realistic.h"
#include "atom/atom_card_paths.h"
#include "atom/atom_presets.h"
#include "atom/classic_check.h"
#include "atom/nucdens_check.h"
#include "blackhole/scene_presets.h"
#include "collider/cherenkov.h"
#include "collider/pdg.h"
#include "molecule/density.h"
#include "molecule/molecule.h"
#include "molecule/molecule_card_paths.h"
#include "molecule/surface_check.h"
#include "molecule/vibration.h"
#include "orbit/alphacen.h"
#include "orbit/comet_tail.h"
#include "orbit/lines_check.h"
#include "orbit/ring_check.h"
#include "orbit/solar_data.h"
#include "orbit/sun_photo.h"
#include "orbit/units.h"
#include "ui/celestial_panel.h"
#include "ui/data_panel.h"
#include "ui/journey_dates.h"
#include "ui/realest.h"
#include "ui/shell.h"

namespace ui {

namespace {
constexpr double kPi = 3.14159265358979323846;
// the zoom, distance and field of view of each set-up (the heaviest of four tried within the controls' range, REPORT 0.56.1)
constexpr double kSaturnZoom = 4.1, kEarthZoom = 5.5, kNeptuneZoom = 3.9;
constexpr double kDensityZoom = 1.6;                               // the Molecule Lab's zoom factor (its control: 0.3 to 8)
constexpr double kAcZoomFar = -3.6, kAcZoomNear = 4.0, kAcZoomPeriodS = 8.0;   // (4.0: Proxima fills the picture; REPORT 0.73.0)

int bodyId(const AppState& app, const char* name) {
    for (const orbit::Body& b : app.sys.bodies) if (b.name == name) return b.id;
    return -1;
}
// the closest zoom the camera may come to a body (1.5 of its radii: orbit_view.cpp zoomCapFor)
double closestZoom(const AppState& app, double R, double fallback) {
    const double W = app.canvasW > 0 ? app.canvasW : 1280, H = app.canvasH > 0 ? app.canvasH : 800;
    return R > 0 ? orbit::closestBodyZoom(W,H,R,units::kSimLength) - 1e-9 : fallback;
}
double bodyRadius(const AppState& app, const char* name) {
    const int id = bodyId(app, name);
    for (const orbit::Body& b : app.sys.bodies) if (b.id == id) return b.radius;
    return 0;
}

void orbitHeaviest(AppState& app) {
    labCommonSetup(app);
    app.lab = 0;
    resetToToday(app);                                   // the Solar System today
    orbit::ViewSettings& s = app.set;
    s = orbit::ViewSettings();                           // (Planet physics: Simple)
    s.view3D = true; s.trueScale = true; s.fullTrails = true;
    s.moons = s.dwarfs = s.comets = s.belts = s.far = true;
    s.sky = orbit::SkyMode::Full;
    s.cons = orbit::ConsMode::LinesAndNames;
    s.tspeed = units::kTspeedMax;                        // fastest time
    app.view = orbit::OrbitView();
    app.view.yaw = 0.6; app.view.pitch = 1.0; app.view.spin = false;
    setZoom(app, 0.0);
}
// a planet close up, followed, time stopped: Saturn, or Earth on the eclipse's date
void orbitClose(AppState& app, const char* body, double zoom) {
    labCommonSetup(app);
    app.lab = 0;
    resetToToday(app);
    if (std::string(body) == "Earth") jumpToDate(app, kPresetEclipseMs);
    app.set = orbit::ViewSettings();
    app.set.view3D = true; app.set.trueScale = true; app.set.moons = true;
    app.view = orbit::OrbitView();
    app.view.spin = false;
    app.paused = true;
    const int id = bodyId(app, body);
    if (id >= 0) app.view.select({orbit::Selection::Body, id}, true);
    app.view.ox = app.view.oy = 0;
    setZoom(app, zoom);
}
// Saturn from the closest zoom, every extra on, time stopped
void orbitFlyby(AppState& app) {
    orbitClose(app, "Saturn", kSaturnZoom);
    orbit::ViewSettings& s = app.set;
    s.fullTrails = true; s.moons = s.dwarfs = s.comets = s.belts = s.far = s.orbits = true;
    s.sky = orbit::SkyMode::Full; s.cons = orbit::ConsMode::LinesAndNames;
    setZoom(app, closestZoom(app, bodyRadius(app, "Saturn"), kSaturnZoom));
}
// the Sun from the closest the camera may come, 10 May 2024, time at 1 minute a second, NASA's photo held off (the drawn surface is the heavier picture)
void orbitSunSurface(AppState& app) {
    orbitClose(app, "Saturn", kSaturnZoom);
    jumpToDate(app, kPresetSpotDayMs);
    app.view.select({orbit::Selection::Star}, true);
    app.view.ox = app.view.oy = 0;
    setZoom(app, closestZoom(app, units::kSunRadius, kPresetSunZoom));
    app.set.tspeed = std::log10(60.0 / units::kSimTime);    // 1 real second = 60 simulated seconds
    app.paused = false;
    orbit::SunPhotoSource::get().hold(true);
}
// True sunlight, Stars Full, Neptune followed from the closest zoom: the exposure set for Neptune shows the most stars (orbit/star_light.h)
void orbitNeptuneStars(AppState& app) {
    orbitClose(app, "Neptune", kNeptuneZoom);
    app.set.trueLight = true;
    app.set.sky = orbit::SkyMode::Full;
    setZoom(app, closestZoom(app, bodyRadius(app, "Neptune"), kNeptuneZoom));
}
// comet Hale-Bopp at its perihelion on the lab's orbit, followed, 3D, time at 1 day a second; the zoom that shows its whole dust tail (orbit/comet_tail.h)
void orbitCometTails(AppState& app) {
    labCommonSetup(app);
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
    setZoom(app, std::log10(0.3 * 34 * units::kSimLength / reach));
}
// the Alpha Centauri system from the whole system to Proxima's planets and back
void orbitAlphaCen(AppState& app) {
    labCommonSetup(app);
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
    setZoom(app, kAcZoomFar);
}

int moleculeIndex(const char* id) {
    for (int i = 0; i < molecule::count(); i++) if (molecule::get(i).id == id) return i;
    return 0;
}
int mostAtomsWithDensity() {
    int best = 0; std::size_t n = 0;
    for (int i = 0; i < molecule::count(); i++) {
        const molecule::Molecule& m = molecule::get(i);
        std::size_t sz = 0;
        if (!molecule::dens::embedded(m.id, sz)) continue;
        if (m.atoms.size() > n) { n = m.atoms.size(); best = i; }
    }
    return best;
}
// the Density style (100,000 dots, potential surface): the molecule with the most atoms that has a density, or water vibrating
void moleculeSetup(AppState& app, bool vib, bool deform = false) {
    labCommonSetup(app);
    app.lab = molecule::kLabIndex;
    molecule::MoleculeLab& M = app.molecule;
    M = molecule::MoleculeLab();
    M.set.spin = false; M.set.labels = true;
    M.choose(vib ? moleculeIndex("H2O") : mostAtomsWithDensity());
    M.resetView();
    M.setStyle(molecule::Style::Realistic);
    M.set.realDots = molecule::kRealDots[3]; M.set.realShow = 0; M.set.realPot = true;
    M.set.realDeform = deform;                           // 0.129.0: the deformation density's cloud (molecule_deform)
    if (vib) {
        int mode = 0;
        while (mode < int(molecule::vib::modes(M.mol().id).size()) && !molecule::dens::vibDensity(M.mol().id, mode)) mode++;
        M.vibPlaying = true; M.setVib(mode);
    }
    M.set.cam.zoom = kDensityZoom;
}
void colliderSetup(AppState& app, bool material, bool ww = false) {
    labCommonSetup(app);
    app.lab = collider::kLabIndex;
    app.visited[collider::kLabIndex] = true;
    app.collider = collider::settingsDefaults();
    if (material) {                                      // Z0 -> q qbar, the detector's real material (collider/detector.h), the top field
        app.collider.sqrtS = collider::mass(collider::kZ); app.collider.process = collider::Process::Hadrons; app.collider.realistic = true;
        if (ww) { app.collider.sqrtS = 240.0; app.collider.process = collider::Process::WW; }   // 0.129.0: W pairs at 240 GeV, up to four jets
    } else {                                             // tau pairs at 10 GeV, the most tracks of the lab's processes
        app.collider.sqrtS = 10.0; app.collider.process = collider::Process::TauTau;
    }
    app.collider.B = collider::kBMax; app.collider.seed = 1;
}

bool isOrbitTurning(const std::string& n) {
    return n == "orbit_sandbox_saturn" || n == "orbit_saturn" || n == "orbit_sun_surface" || n == "orbit_neptune_stars" || n == "orbit_comet_tails";
}
}  // namespace

void labCommonSetup(AppState& app) {
    if (app.set.sandbox) setSystem(app,false);
    app.paused = false;
    app.vsync = false;
    app.pane = 0;
    app.learn = 0; app.atomLearn = 0; app.molLearn = 0; app.bhLearn = 0; app.coLearn = 0; app.showSettings = app.showAbout = app.showHistory = false;
    if (app.journey.active) journeyStop(app);
    app.set.realPlanets = false; app.sys.setRealPlanets(false);   // Simple planet physics unless the preset says Real
    if (dataOpen()) dataClose();
    orbit::SunPhotoSource::get().hold(false);           // only orbit_sun_surface holds NASA's photo off
}

void labsToDefaults(AppState& app) {
    labCommonSetup(app);
    resetToToday(app);
    app.set = orbit::ViewSettings();
    app.view = orbit::OrbitView();
    app.atom.p = atom::AtomParams::appDefaults();
    app.atom.restart();
    app.atom.hold = true;
    app.molecule = molecule::MoleculeLab();
    app.blackhole = blackhole::settingsDefaults();
    app.collider = collider::settingsDefaults();
    collider::refresh(app.collider, app.colliderState);
}

void labsToRealistic(AppState& app) {
    labsToDefaults(app);
    app.set = realistic::freshOrbit();
    app.atom.p = realistic::freshAtom();
    app.atom.restart();
    app.atom.hold = true;
    real::applyMolecule(app);
    app.blackhole = realistic::freshBlackHole();
}

bool labPresetKnown(const std::string& n) {
    static const char* const names[] = {"orbit_sandbox", "orbit_sandbox_saturn", "orbit_heaviest", "orbit_real_fast", "orbit_saturn", "orbit_earth_eclipse", "orbit_flyby", "orbit_saturn_real_max", "orbit_sun_surface",
                                        "orbit_neptune_stars", "orbit_comet_tails", "orbit_alphacen", "orbit_porkchop", "molecule_density", "molecule_vib_density", "molecule_deform",
                                        "collider_material", "collider_tau", "collider_ww"};
    for (const char* k : names) if (n == k) return true;
    if (n.rfind("atom:", 0) == 0) return atom::testPresetKnown(n.substr(5));
    if (n.rfind("bh:", 0) == 0) { bool ok = false; blackhole::scenePreset(n.substr(3), ok); return ok; }
    return false;
}

bool labPresetSetup(AppState& app, const std::string& n) {
    if (!labPresetKnown(n)) return false;
    if (n=="orbit_sandbox") {
        labCommonSetup(app);
        app.lab=0;
        openSandbox(app,orbit::sandbox::Rogue);
        app.set.view3D=true;
        app.set.tspeed=.1;
    } else if (n=="orbit_sandbox_saturn") {
        labCommonSetup(app);
        app.lab=0;
        openSandbox(app,orbit::sandbox::Solar);
        app.set.view3D=true;
        app.view.box.world.selected=6;
        app.view.box.tracking=true;
        app.view.follow=true;
        setZoom(app,closestZoom(app,app.view.box.world.bodies[6].radius(),kSaturnZoom));
    } else if (n == "orbit_heaviest") orbitHeaviest(app);
    else if (n == "orbit_real_fast") { orbitHeaviest(app); app.set.realPlanets = true; app.set.relativity = true; }   // the main loop switches to Real (n-body) from this
    else if (n == "orbit_saturn") orbitClose(app, "Saturn", kSaturnZoom);
    else if (n == "orbit_earth_eclipse") orbitClose(app, "Earth", kEarthZoom);
    else if (n == "orbit_flyby") orbitFlyby(app);
    else if (n == "orbit_saturn_real_max") {             // the fly-by with Planet physics Real, relativity and the fastest time
        orbitFlyby(app);
        app.paused = false;
        app.set.realPlanets = true; app.set.relativity = true;
        app.set.tspeed = units::kTspeedMax;
    }
    else if (n == "orbit_sun_surface") orbitSunSurface(app);
    else if (n == "orbit_neptune_stars") orbitNeptuneStars(app);
    else if (n == "orbit_comet_tails") orbitCometTails(app);
    else if (n == "orbit_alphacen") orbitAlphaCen(app);
    else if (n == "orbit_porkchop") {                    // the Data panel's transfer planner, Earth to Mars, the largest grid, over the Solar System today
        labCommonSetup(app);
        app.lab = 0;
        resetToToday(app);
        app.set = orbit::ViewSettings(); app.view = orbit::OrbitView();
        dataBenchOpenTool(app, "cm:transfer");
        celestialBenchPorkchop(app, 0);
    }
    else if (n == "molecule_density") moleculeSetup(app, false);
    else if (n == "molecule_vib_density") moleculeSetup(app, true);
    else if (n == "molecule_deform") moleculeSetup(app, false, true);
    else if (n == "collider_material") colliderSetup(app, true);
    else if (n == "collider_tau") colliderSetup(app, false);
    else if (n == "collider_ww") colliderSetup(app, true, true);
    else if (n.rfind("atom:", 0) == 0) {
        labCommonSetup(app);
        app.lab = 1;
        atom::testPresetSetup(app.atom, n.substr(5), app.canvasW, app.canvasH);
        app.atom.hold = true;                            // the decay clock held: the nucleus stays the one the preset names
        app.tempK = 293.15;                              // the Temperature card's little box: the same temperature every run
        if (n == "atom:h_stark_drag") shellShowAtomSheet("spectrum");   // the Stark card drawn with the cloud
    } else if (n.rfind("bh:", 0) == 0) {
        labCommonSetup(app);
        app.lab = blackhole::kLabIndex;
        bool ok = false;
        app.blackhole = blackhole::scenePreset(n.substr(3), ok);
        if (app.blackhole.spin > 0) app.blackholeView.makeFineNow(app.blackhole);   // its fine table made first: turning needs no new one
    }
    return true;
}

void labPresetFrame(AppState& app, const std::string& n, double u, double dt, int frame, int measureFrame) {
    if (n=="orbit_sandbox") {
        app.view.yaw=.6+.55*u;
        app.view.pitch=.65+.35*std::sin(u);
        auto& world=app.view.box.world;
        if (world.elapsed>3*units::kSimTime) world.reset(orbit::sandbox::Rogue);
        if (app.benchRunning && world.elapsed==0) {
            // Strike a planet while the incoming hole approaches the Sun.
            auto target=world.bodies[3];
            world.add(orbit::sandbox::Earth,target.x,target.v+orbit::Vec3{0,std::sqrt(units::kGMSun/units::kAU),0});
            world.contacts();
            world.selected=-1;
        }
    } else if (isOrbitTurning(n)) {                             // turning 0.5 rad a second, tilting with it
        app.view.yaw = 0.6 + 0.5 * u;
        app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
    } else if (n == "orbit_flyby" || n == "orbit_saturn_real_max") {   // turning, and tilting from 1 to 53 degrees above the ecliptic (through the ring plane)
        app.view.yaw = 0.6 + 0.5 * u;
        app.view.pitch = 1.1 + 0.45 * std::sin(0.9 * u);
    } else if (n == "orbit_alphacen") {                  // the whole system to Proxima's planets and back (log zoom), turning and tilting
        app.view.yaw = 0.6 + 0.5 * u;
        app.view.pitch = 1.0 + 0.3 * std::sin(0.7 * u);
        setZoom(app, 0.5 * (kAcZoomFar + kAcZoomNear) - 0.5 * (kAcZoomNear - kAcZoomFar) * std::cos(2 * kPi * u / kAcZoomPeriodS));
    } else if (n == "orbit_earth_eclipse") {             // turning back and forth round the point where the Moon's shadow axis meets Earth's sunlit side
        orbit::Vec3 nrm{0, 0, 1};
        for (const orbit::Body& e : app.sys.bodies) {
            if (e.name != "Earth") continue;
            const orbit::Vec3 M = e.pos + app.sys.moonGeocentric();
            const orbit::Vec3 ax = M * (1 / length(M));
            const orbit::Vec3 off = ax * dot(ax, e.pos) - e.pos;
            const double h2 = e.radius * e.radius - dot(off, off);
            const orbit::Vec3 p = off - ax * std::sqrt(std::max(0.0, h2));
            nrm = p * (1 / std::max(1.0, length(p)));
        }
        app.view.yaw = std::atan2(nrm.x, nrm.y) + 0.35 * std::sin(0.6 * u);
        app.view.pitch = std::acos(std::clamp(nrm.z, -1.0, 1.0)) + 0.1 * std::sin(0.8 * u);
    } else if (n == "orbit_porkchop") {                  // the departure window dragged back and forth, a new grid each frame
        celestialBenchPorkchop(app, 0.35 * u);
    } else if (n == "molecule_density" || n == "molecule_deform") {
        molecule::spin(app.molecule.set.cam, 0.8 * dt);
    } else if (n == "molecule_vib_density") {
        app.molecule.vibPlaying = false; app.molecule.vibT = u;   // the swing by the caller's clock (the lab's own Play skips frames over 0.25 s)
    } else if (n == "collider_material" || n == "collider_tau" || n == "collider_ww") {   // turning and tilting as a drag does, Collide every 0.4 s (the tau scene: the field swept 0.5 to 4 T)
        collider::Settings& s = app.collider;
        s.yaw = 1.15 + 0.5 * u;
        s.pitch = 0.32 + 0.25 * std::sin(0.7 * u);
        if (n == "collider_tau") s.B = std::round((2.25 + 1.75 * std::sin(1.3 * u)) * 20) / 20;
        if (frame == 0 || std::floor(u / 0.4) != std::floor((u - dt) / 0.4)) {
            collider::collide(s, app.colliderState);
            collider::endFlight(app.colliderState);      // the whole event (every track, hit, slice and tower: the hardest picture), not its flight
            if (n == "collider_tau") s.radiator = (s.radiator + 1) % static_cast<int>(collider::radiators().size());   // the card's Cherenkov ring in each radiator
        }
        collider::refresh(s, app.colliderState);
    } else if (n.rfind("atom:", 0) == 0) {
        const std::string a = n.substr(5);
        app.atom.hold = true;
        atom::testPresetFrame(app.atom, a, frame, measureFrame);
        if (atom::testPresetTurns(a)) app.atom.s.yaw = 0.8 * u;   // turning 0.8 rad a second, as a steady drag
        if (a == "og_nucleus_density" && u > kPresetNucDensStillS) app.atom.s.oyaw = 0.8 * (u - kPresetNucDensStillS);   // still, then turning (the density grid made once, then for each view)
    }
}

std::string labPresetPath(AppState& app, const std::string& n, bool vk) {
    if (n=="orbit_sandbox" || n=="orbit_sandbox_saturn") return app.view.box.gpu?"Vulkan double precision gravity and drawing":"CPU gravity and Vulkan drawing";
    if (n == "orbit_heaviest" || n == "orbit_real_fast")
        return "the belts' rocks: " + std::string(app.rocksOk && app.set.gpuRocks ? "the graphics card (Vulkan rock compute)" : !app.rocksOk ? "the processor (no Vulkan rock compute on this PC)" : "the processor (GPU rocks switched off)") +
               "; " + orbit::linesCardPathText(vk);
    if (n == "orbit_porkchop") return celestialPorkchopPathText(app.computeOk);
    if (n == "orbit_saturn") return orbit::ringCardPathText(vk);
    if (n == "orbit_flyby" || n == "orbit_saturn_real_max") return orbit::ringCardPathText(vk) + "; " + orbit::linesCardPathText(vk);
    if (n == "orbit_alphacen") return "the Alpha Centauri orbits: " + orbit::linesCardPathText(vk);
    if (n == "orbit_comet_tails") return app.view.tailLayer().pathText() + "; " + orbit::linesCardPathText(vk);
    if (n == "molecule_density" || n == "molecule_vib_density" || n == "molecule_deform")
        return molecule::molCardPaths().pathText(app.moleculeView.gpuCloud, app.computeOk) + "; " + (molecule::surfaceCardState() == 1 || vk ? molecule::surfaceCardPathText(vk) :
               std::string("the surface: the processor (its triangles ") + (n == "molecule_vib_density" ? "made again for each new phase of the swing, and sorted and coloured each frame)" : "sorted again and coloured each frame as the camera turns)"));
    if (n == "collider_tau") return "the detector and tracks: the graphics card (the 2D renderer's lines and triangles); each event's tracking on the processor when it changes";
    if (n == "collider_material" || n == "collider_ww") return "the detector, tracks and shower slices: the graphics card (the 2D renderer's lines and triangles); each event's stepping through the material on the processor when it changes";
    if (n.rfind("bh:", 0) == 0) {
        const blackhole::BlackHoleView& v = app.blackholeView;
        if (!v.gpuSky) return "the sky and disc: the processor's table (GPU sky per pixel switched off)";
        if (v.skyState() == 1) return "the sky and disc: the graphics card, every pixel from the closed formulas (its start-up check passed)";
        if (v.skyState() == -1) return "the sky and disc: the processor's table, because " + v.skyWhy();
        return "the sky and disc: not decided yet";
    }
    if (n.rfind("atom:", 0) == 0) {
        const std::string a = n.substr(5);
        const atom::AtomLab& L = app.atom;
        const std::string drawn = atom::classicCardPathText(vk, "drawn");
        if (a == "md_slice_super")
            return L.overlapPair() ? "the Slice's dots: the processor (an overlapping pair: its attempts have no fixed numbering for the card)" : atom::atomCardPaths().pathText(0, L, app.computeOk);
        if (a == "u238_slice_drag") return atom::atomCardPaths().pathText(0, L, app.computeOk) + "; the outline's contour: " + std::string(L.gpuOutline && app.computeOk ? "the graphics card (Vulkan compute)" :
                                                                                                      !app.computeOk ? "the processor (no Vulkan compute on this PC)" : "the processor (GPU outline switched off)");
        if (L.manyOn() && L.p.cstyle == "Glow" && L.s.trans) {   // a jump: the card's buffer only with the card's groups
            const bool card = L.gpuCloud && L.gpuJump && atom::atomCardPaths().state(1) == 1;
            return std::string("the every-electron cloud: ") + (card ? "drawn from a buffer on the graphics card; " : !L.gpuCloud ? "the processor turns, sorts and sends every dot (GPU cloud switched off); "
                                                                     : "the processor turns, sorts and sends every dot of both levels; ") + atom::atomCardPaths().pathText(1, L, app.computeOk);
        }
        if (a == "og_all_classic") return atom::classicCardPathText(vk);
        if (a == "og_nucleus_density") return atom::nucDensCardPathText(vk);
        if (a == "og_side_glow" || a == "og_side_classic") return atom::classicCardPathText(vk, "the side view's dots");
        if (a == "og_slice_all") return "the Slice's dots: made by the processor (the many-electron sampler); " + drawn +
                                        (L.p.outline == "On" ? "; the outline's contour: " + std::string(L.gpuOutline && app.computeOk ? "the graphics card (Vulkan compute)" : "the processor") : std::string());
        if (a == "h_stark_drag") return atom::atomCardPaths().pathText(0, L, app.computeOk) + " (the Stark cloud's sampler); " + drawn;
        if (a == "na_slice_outer") return "the Slice's dots: the outer electron's only, made by the processor (the many-electron sampler); " + drawn;
        if (a == "u238_slice_dirac") return atom::atomCardPaths().pathText(0, L, app.computeOk) + " (the Dirac state's sampler); " + drawn;
        if (a == "u238_slice_glow_ultra" || a == "u238_slice_classic_ultra") return atom::atomCardPaths().pathText(0, L, app.computeOk) + "; " + drawn;
        // 0.124.0: the Rabi mode names its own groups (kGroupsCS uMode 2), not the shared superposition label (ROADMAP fix, docs/hardware/bench_0.114.0.txt)
        if (a == "h_rabi_pulse") return std::string("the Rabi density matrix's groups: ") + (!app.computeOk ? "the processor (no Vulkan compute on this PC)" : L.gpuCompute ?
                                        "the graphics card (Vulkan compute, kGroupsCS uMode 2)" : "the processor (GPU superposition switched off)");
        if (a == "lr266_max_zoom") return "the nucleus's glows: one pass over the picture (Renderer2D::glowField, kBlobFS kind 12)";
        if (L.manyOn() && L.p.cstyle == "Glow") return "the every-electron cloud: " + std::string(L.gpuCloud ? "drawn from a buffer on the graphics card" : "the processor turns, sorts and sends every dot (GPU cloud switched off)");
        if (L.p.super == "On" || L.s.trans) return "the colour groups: " + app::computePathText(app.computeOk, L.gpuCompute);
    }
    return "";
}

std::string labPresetLine(AppState& app, const std::string& n) {
    if (n=="orbit_sandbox_saturn") return "Gravity Sandbox • Saturn close up in 3D";
    if (n=="orbit_sandbox") return "Gravity Sandbox • Rogue black hole in 3D";
    char z[240];
    if (n.rfind("atom:", 0) == 0) return atom::presetShortText(app.atom);
    if (n.rfind("orbit_", 0) == 0) {
        if (n == "orbit_alphacen") {
            std::snprintf(z, sizeof z, "Orbit Lab, Alpha Centauri: zoom %.2f (log10) now, %.1f to %.1f every %.0f s, picture %.0f x %.0f points", app.set.zoom, kAcZoomFar, kAcZoomNear, kAcZoomPeriodS, app.canvasW, app.canvasH);
            return z;
        }
        std::snprintf(z, sizeof z, "Orbit Lab: zoom %.2f (log10), Planet physics %s, relativity %s, picture %.0f x %.0f points", app.set.zoom, app.set.realPlanets ? "Real" : "Simple",
                      app.set.relativity ? "on" : "off", app.canvasW, app.canvasH);
        return z;
    }
    if (n.rfind("molecule_", 0) == 0) {
        std::snprintf(z, sizeof z, "Molecule Lab: %s (%zu atoms), zoom x%.2f%s", app.molecule.mol().id.c_str(), app.molecule.mol().atoms.size(), app.molecule.set.cam.zoom,
                      app.molecule.vibOn() ? (", vibration mode " + std::to_string(app.molecule.vibMode + 1)).c_str() : "");
        return z;
    }
    if (n.rfind("bh:", 0) == 0) {
        std::snprintf(z, sizeof z, "Black Hole Lab: distance %.1f GM/c\xC2\xB2, field of view %.0f\xC2\xB0, pitch %.3f rad, spin %.2f (at the set-up)", app.blackhole.dist, app.blackhole.fovDeg,
                      app.blackhole.pitch, app.blackhole.spin);
        return z;
    }
    if (n.rfind("collider_", 0) == 0) {
        const collider::ViewStats& v = app.colliderView.stats();
        std::snprintf(z, sizeof z, "Collider Lab: %s at %.3g GeV, field %.2f T, %d particles in the first event, %d tracks and %d lines drawn so far, picture %.0f x %.0f points", collider::channelName(app.colliderState.event.channel),
                      app.collider.sqrtS, app.collider.B, static_cast<int>(app.colliderState.event.parts.size()), v.tracks, v.segments, app.canvasW, app.canvasH);
        return z;
    }
    return "";
}

}  // namespace ui
