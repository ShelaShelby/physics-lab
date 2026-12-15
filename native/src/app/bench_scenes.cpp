#include "app/bench_scenes.h"

#include <algorithm>

namespace app {

namespace {
const char* const kDeg = "\xC2\xB0";
const char* const kGM = "GM/c\xC2\xB2";
std::string s(const char* a) { return a; }
}  // namespace

const std::vector<BenchSceneText>& benchSceneTexts() {
    static const std::vector<BenchSceneText> v = [] {
        std::vector<BenchSceneText> v;
        const auto add = [&](BenchGroup g, bool quick, const char* id, const char* lab, const char* preset, const std::string& name, const std::string& what) {
            BenchSceneText t;
            t.id = id; t.lab = lab; t.preset = preset; t.name = name; t.what = what; t.group = g; t.quick = quick;
            v.push_back(t);
        };
        const BenchGroup C = BenchGroup::Core, X = BenchGroup::Extended;
        // ---- Core (the Standard profile), each a single workload that moves as a user does ----
        add(C, false, "orbit.solar_real_max", "orbit", "orbit_saturn_real_max", "Orbit Lab, a fly-by of Saturn with Real physics at the fastest time",
            "Saturn followed from the closest the camera may come (1.5 of its radii), every extra on (moons, dwarfs, comets, belts, the far objects, orbits, full "
            "trails), Stars Full with constellations, Planet physics Real with relativity, the fastest time. The camera turns 0.5 rad a second and tilts through the ring plane.");
        add(C, false, "orbit.earth_twilight_eclipse", "orbit", "orbit_earth_eclipse", "Orbit Lab, Earth on 12 Aug 2026 with the Moon's shadow on it",
            "Earth close up, 3D, true scale, 12 Aug 2026 17:46 UTC (the Moon's shadow on Earth's sunlit side), time stopped: the camera turns back and forth "
            "round the point where the shadow's axis meets the ground, so the day side, the twilight band and the shadow are drawn every frame.");
        add(C, false, "orbit.sun_granulation", "orbit", "orbit_sun_surface", "Orbit Lab, the Sun's surface at the closest zoom, turning, time running",
            "The Sun in 3D at true scale from 1.5 of its radii, 10 May 2024 (NOAA's 7 sunspot groups of that day filled), the granulation in every pixel "
            "(NASA's photo held off), time at 1 minute a second, the camera turning 0.5 rad a second.");
        add(C, true, "orbit.neptune_star_exposure", "orbit", "orbit_neptune_stars", "Orbit Lab, True sunlight with the stars on Neptune's exposure, turning",
            "Lighting True sunlight, Stars Full, Neptune followed from 1.5 of its radii: the exposure set for Neptune shows the most stars, each by its true light. "
            "The camera turns 0.5 rad a second.");
        add(C, true, "orbit.porkchop_live_drag", "orbit", "orbit_porkchop", "Orbit Lab, the Data panel's porkchop plot, the dates dragged",
            "The Data panel's transfer planner over the Solar System today, Earth to Mars, the largest grid (256 x 256 = 65,536 cells, each one Lambert's problem): "
            "the departure window slides back and forth as a drag moves it, so a new grid is solved every frame (on the graphics card once its start-up check has passed).");
        add(C, false, "atom.og_cloud_glow_3d", "atom", "atom:og_all_enlarged", "Atom Lab, oganesson-294 with every electron, Glow, turning",
            "Oganesson-294, every electron, Whole atom, Shells enlarged, Cloud 3D, Glow, Ultra (240,000 dots), the camera turning 0.8 rad a second.");
        add(C, false, "atom.og_slice_cut_drag", "atom", "atom:og_slice_all", "Atom Lab, oganesson-294's Slice with the 90 % outline, the cut swept",
            "Oganesson-294, every electron, Slice, the 90 % outline On, the cut swept back and forth as a slider drag (the Slice's dots and the outline made anew each step).");
        add(C, false, "atom.ra_jump_emit_cycle", "atom", "atom:ra_emit_all", "Atom Lab, Emit and Absorb in turn with every electron",
            "Radium-226 (the heaviest atom with level clouds), Cloud 3D, every electron, Shells enlarged, Glow, Ultra: Emit and Absorb pressed in turn every 0.5 s, "
            "each press starting a jump. The camera turning 0.8 rad a second.");
        add(C, false, "atom.h_stark_field_drag", "atom", "atom:h_stark_drag", "Atom Lab, the electric field dragged at n = 5",
            "Hydrogen-1, Cloud 3D, 5s as the parabolic state (4, 0, 0), Glow, Ultra, levels up to n = 5: the field slider moves from 0 to its top and back every "
            "240 frames; the data sheet open on Spectrum draws the Stark levels and lines each frame. The camera turning 0.8 rad a second.");
        add(C, false, "atom.h_rabi_pulse_sweep", "atom", "atom:h_rabi_pulse", "Atom Lab, Laser pulse (Rabi) on hydrogen, the laser's strength dragged",
            "Hydrogen-1, Cloud 3D, Laser pulse (Rabi) on 1s - 2p (m = 0), Glow, Spontaneous decay on: Omega moves from 0 to its top (20 Gamma) and back every 240 "
            "frames. Every frame a new density matrix colours every dot (kGroupsCS uMode 2 on the graphics card where its check passed).");
        add(C, true, "atom.lr_nucleus_quarks_zoom", "atom", "atom:lr266_max_zoom", "Atom Lab, the nucleus at full zoom, the camera turning",
            "Lawrencium-266, Orbit view, Accurate quarks, + Sea, the largest zoom (x10,000,000): the nucleus's glows in one pass over the picture (kBlobFS kind 12), "
            "the camera turning 0.15 rad every frame as a fast drag does.");
        add(C, false, "atom.nucleon_x_sweep", "atom", "atom:u238_nucleon_x_sweep", "Atom Lab, a nucleon's partons at one Bjorken x, the x slider dragged",
            "Uranium-238 zoomed into one nucleon, + Sea, Momentum fraction: One x: the x slider dragged from 0.001 to 0.8 and back every 240 frames (every dot's place and the glow made "
            "anew at each x), the camera turning 0.8 rad a second.");
        add(C, false, "mol.benzene_density_rot", "molecule", "molecule_density", "Molecule Lab, the Density style on the largest molecule with a density, turning",
            "The molecule with the most atoms among those with a calculated density, Density style (100,000 dots) with the potential surface, zoom x1.6, turning 0.8 rad a second.");
        add(C, false, "mol.h2o_vib_lagrangian", "molecule", "molecule_vib_density", "Molecule Lab, water vibrating in the Density style",
            "Water, its first vibration with a calculated density playing, Density style (100,000 dots) with the potential surface (made on the graphics card for each "
            "new phase where its check passed, kSurfaceMakeCS), zoom x1.6.");
        add(C, true, "bh.kerr_spin_orbit", "blackhole", "bh:kerr_spin_orbit", "Black Hole Lab, the top spin's thick disc from the closest place at its surface",
            s("A feeding hole at spin 0.99, the disc at its calculated thickness, the eye's glare on, the camera at 2.2 ") + kGM + " just above the disc's surface, a 360" + kDeg +
            " view: dragged round 2 rad a second and down onto the surface and up for 0.6 s, then let go to glide 0.6 s.");
        add(C, true, "bh.kerr_horizon_360", "blackhole", "bh:kerr_horizon_360", "Black Hole Lab, every heavy option at once, turning",
            s("A feeding hole at spin 0.99, the disc out to 2000 ") + kGM + ", the moving gas and the clump at the fastest rate, the camera at 2.2 " + kGM + " with a 360" + kDeg +
            " view, the eye's glare on: turning 0.15 rad a second round the axis.");
        add(C, true, "bh.kerr_dolly_radii", "blackhole", "bh:kerr_dolly_radii", "Black Hole Lab, the wheel moving the camera in and out, the disc against the spin",
            s("Spin 0.99, the disc against the spin, the special radii shown, the moving gas on: the wheel turned a notch every 0.06 s, the camera moving in eased steps "
              "from 1000 ") + kGM + " to 2.2 and back, over and over. Every step needs new light paths.");
        add(C, true, "bh.kerr_equations_ink", "blackhole", "bh:kerr_equations_ink", "Black Hole Lab, the Equations paper skin with the moving ink disc",
            s("The Equations paper skin, spin 0.9, 10 ") + kGM + ", a 60" + kDeg + " view, 80" + kDeg + " from the axis, the moving gas at the fastest rate: dragged round 2 rad a second and up or down for 0.6 s, then let go to glide 0.6 s.");
        add(C, false, "collider.z_jets_material", "collider", "collider_material", "Collider Lab, Z0 to quark jets in the detector's material, turned",
            "Z0 to quark pairs at 91.19 GeV in the realistic detector (the particles stepped through its material: showers, the iron yoke's returned field), 4 T: "
            "a new event every 0.4 s, the whole event drawn, the view turning and tilting.");
        add(C, false, "collider.tau_field_rich", "collider", "collider_tau", "Collider Lab, tau pairs at 10 GeV, the field swept, each radiator in turn",
            "e+ e- to tau+ tau- at 10 GeV: the field swept from 0.5 to 4 T, a new event every 0.4 s, the Cherenkov radiator changed at each event (the ring drawn "
            "from the radiator's dispersion), the view turning and tilting.");
        add(C, false, "collider.ww_4f_240", "collider", "collider_ww", "Collider Lab, W pairs at 240 GeV in the detector's material, turned",
            "e+ e- to W+ W- to four fermions at 240 GeV (up to four quark jets) in the realistic detector, 4 T: a new event every 0.4 s, the whole event drawn, "
            "the view turning and tilting.");
        add(C, true, "ui.settings_over_kerr", "ui", "bh:kerr_moving_gas", "Panels, Settings over the Black Hole Lab's moving gas, scrolled",
            s("Spin 0.9, the moving gas and the clump at the fastest rate, 10 ") + kGM + ", 60" + kDeg + ", turning, with the Settings page open over it and scrolled down and "
            "up every 2.6 s. The picture keeps drawing behind Settings.");
        add(C, false, "orbit.sandbox_chaos", "orbit", "orbit_sandbox", "Gravity Sandbox, a rogue black hole",
            "The 3D camera turns around the planets during repeated encounters with trails, debris and merger waves.");
        add(C, false, "orbit.sandbox_saturn", "orbit", "orbit_sandbox_saturn", "Gravity Sandbox, Saturn close up",
            "Follow Saturn at the closest 3D zoom while the camera turns through its ring plane.");
        // ---- Extended (the Full profile) ----
        add(X, false, "bh.kerr_all_light", "blackhole", "bh:kerr_all_light", "Black Hole Lab, Light: All light on the spinning hole while the view moves",
            s("Spin 0.9, Light: All light, 20 ") + kGM + ", a 90" + kDeg + " view: the camera turns round the axis and tilts through the disc's plane and back.");
        add(X, false, "orbit.comet_pr_drag", "orbit", "orbit_comet_tails", "Orbit Lab, comet Hale-Bopp at perihelion with its calculated tails, turning",
            "Hale-Bopp followed at its perihelion, 3D, true scale, time at 1 day a second, the zoom that shows its whole dust tail (the grains under the Sun's "
            "gravity and light pressure), the camera turning 0.5 rad a second.");
        add(X, false, "orbit.alphacen_claret_zoom", "orbit", "orbit_alphacen", "Orbit Lab, Alpha Centauri from the whole system to Proxima's planets and back",
            "The Alpha Centauri system, Stars Full with constellations, the fastest time: the zoom swept from the whole system to Proxima's planets and back every 8 s, "
            "turning and tilting.");
        add(X, false, "ui.window_resize_kerr", "ui", "bh:kerr_resize", "Panels, the window resized over the Black Hole Lab",
            "Spin 0.9, the disc on, the moving gas and the clump: the window's size changed every 4 frames down to the smallest window and back, as a corner is "
            "dragged. Each size makes the swapchain and the pictures again. The window is put back after.");
        add(X, false, "ui.data_plot_nuclides", "ui", "atom:og_all_enlarged", "Panels, the Data panel's largest table plotted over the turning Atom Lab",
            "The Data panel open on its largest built-in table, plotted, over oganesson-294 with every electron, Glow, turning 0.8 rad a second.");
        add(X, false, "atom.nucleon_charge_slice", "atom", "atom:u238_charge_slice", "Atom Lab, the 2D charge slice of the proton and the neutron",
            "Uranium-238 zoomed into one nucleon, Nucleon view: 2D Charge Slice: both discs (19,200 triangles each) and their radial profiles drawn every frame over the nucleon picture.");
        add(X, false, "mol.benzene_deformation_rot", "molecule", "molecule_deform", "Molecule Lab, the deformation density on the largest molecule with a density, turning",
            "The molecule with the most atoms among those with a calculated density, Density style, Cloud shows: Deformation (bonds), 100,000 dots in two colours, with the potential "
            "surface, zoom x1.6, turning 0.8 rad a second.");
        return v;
    }();
    return v;
}

const std::vector<BenchWaitText>& benchWaitTexts() {
    static const std::vector<BenchWaitText> v = [] {
        std::vector<BenchWaitText> v;
        const auto add = [&](const char* id, const char* name, const char* what, int repeats, BenchGroup g) {
            BenchWaitText t;
            t.id = id; t.name = name; t.what = what; t.repeats = repeats; t.group = g;
            v.push_back(t);
        };
        const BenchGroup C = BenchGroup::Core, X = BenchGroup::Extended;
        add("wait.switch_orbit_to_atom", "Orbit Lab to Atom Lab", "The lab switched, every lab at its first-start settings: until the Atom Lab's picture is finished.", 3, C);
        add("wait.switch_atom_to_mol", "Atom Lab to Molecule Lab", "The lab switched: until the Molecule Lab's picture is finished.", 3, C);
        add("wait.switch_mol_to_bh", "Molecule Lab to Black Hole Lab", "The lab switched: until the Black Hole Lab's picture is finished.", 3, C);
        add("wait.switch_bh_to_collider", "Black Hole Lab to Collider Lab", "The lab switched: until the Collider Lab's picture is finished.", 3, C);
        add("wait.switch_collider_to_orbit", "Collider Lab to Orbit Lab", "The lab switched: until the Orbit Lab's picture is finished.", 3, C);
        add("wait.atom_c_to_og_ultra", "Atom Lab, carbon to oganesson at Ultra", "Every electron, Glow, Ultra: the element changed from carbon to oganesson, until its cloud is drawn.", 3, C);
        add("wait.mol_switch_density", "Molecule Lab, a new molecule in the Density style", "Density style: another molecule picked, until its cloud and surface are drawn.", 3, C);
        add("wait.bh_spin_distance_jump", "Black Hole Lab, a new spin and distance", "The spin and the distance changed at once, until the new picture with its glare is finished.", 3, C);
        add("wait.bh_tilt_sharp", "Black Hole Lab, a tilt at spin, until sharp", "At spin 0.9 the camera tilted, until the picture is sharp again (the fine table).", 3, C);
        add("wait.bh_radii_recompute", "Black Hole Lab, the special radii at a new spin", "Spin 0.9, the disc against the spin, the special radii on: the spin changed, until the radii and the picture are drawn again.", 3, C);
        add("wait.orbit_porkchop_solve", "Orbit Lab, a new porkchop grid", "The transfer planner's window moved by 40 days, until the new grid is solved and drawn.", 3, C);
        add("wait.orbit_far_date_nbody", "Orbit Lab, a far date with Real physics", "Planet physics Real: the date moved far, until the bodies are there and drawn.", 3, C);
        add("wait.collider_discovery_burst", "Collider Lab, a 10,000-event Discovery burst", "The Discovery burst: until its 10,000 events are made and the histogram drawn.", 1, C);
        add("wait.collider_isr_scan", "Collider Lab, an ISR scan", "The initial-state-radiation scan: until every energy point is made and drawn.", 1, C);
        add("wait.collider_spread_scan", "Collider Lab, the beam-energy spread scan", "The beam-energy spread scan: until every point is made and drawn.", 1, C);
        add("wait.orbit_sunspot_load", "Orbit Lab, a date's sunspot table", "The Sun close up, the date moved to another day: until that day's spots are read and drawn.", 1, X);
        add("wait.orbit_sun_photo_cache", "Orbit Lab, NASA's photo of the Sun from the cache", "The Sun close up with the photo on: until the cached photo is read and shown.", 1, X);
        add("wait.mol_deform_switch", "Molecule Lab, a new molecule with the deformation density", "Density style, Cloud shows: Deformation (bonds): another molecule picked, until its two-colour cloud and surface are drawn.", 3, X);
        return v;
    }();
    return v;
}

const std::vector<BenchIdleText>& benchIdleTexts() {
    static const std::vector<BenchIdleText> v = {
        {"idle.orbit_paused", "Orbit Lab, paused", "orbit", false},
        {"idle.atom_still", "Atom Lab, standing still", "atom", false},
        {"idle.molecule_still", "Molecule Lab, standing still", "molecule", false},
        {"idle.collider_still", "Collider Lab, standing still", "collider", false},
        {"idle.bh_static_spin", "Black Hole Lab, spin 0.9, disc and glare on, the moving gas off", "blackhole", false},
        {"idle.bh_live_gas_budget", "Black Hole Lab, the moving gas on (drawn anew by design)", "blackhole", true},
    };
    return v;
}

namespace {
template <class T> int indexOf(const std::vector<T>& v, const std::string& id) {
    for (std::size_t i = 0; i < v.size(); i++) if (v[i].id == id) return static_cast<int>(i);
    return -1;
}
// a scene's lab for the filter: a panel scene counts as its own lab "ui"
bool labMatches(const std::string& lab, const std::string& filter) { return filter.empty() || lab == filter; }
// the lab a wait belongs to (by its id: wait.<lab>_...; the switches belong to the lab they go to)
std::string waitLab(const std::string& id) {
    if (id.rfind("wait.switch_", 0) == 0) {
        const std::string to = id.substr(id.rfind('_') + 1);
        return to == "mol" ? "molecule" : to == "bh" ? "blackhole" : to;
    }
    const std::string r = id.substr(5, id.find('_') - 5);
    return r == "mol" ? "molecule" : r == "bh" ? "blackhole" : r;
}
}  // namespace

int benchSceneIndex(const std::string& id) { return indexOf(benchSceneTexts(), id); }
int benchWaitIndex(const std::string& id) { return indexOf(benchWaitTexts(), id); }
int benchIdleIndex(const std::string& id) { return indexOf(benchIdleTexts(), id); }

const std::vector<std::string>& benchLabs() {
    static const std::vector<std::string> v = {"orbit", "atom", "molecule", "blackhole", "collider", "ui"};
    return v;
}

std::vector<int> benchProfileScenes(BenchProfile p, const std::string& labFilter) {
    std::vector<int> out;
    const std::vector<BenchSceneText>& v = benchSceneTexts();
    for (std::size_t i = 0; i < v.size(); i++) {
        const bool in = p == BenchProfile::Full || (p == BenchProfile::Standard && v[i].group == BenchGroup::Core) || (p == BenchProfile::Quick && v[i].quick);
        if (in && labMatches(v[i].lab, labFilter)) out.push_back(static_cast<int>(i));
    }
    return out;
}

std::vector<int> benchProfileWaits(BenchProfile p, const std::string& labFilter) {
    std::vector<int> out;
    if (p == BenchProfile::Quick) return out;
    const std::vector<BenchWaitText>& v = benchWaitTexts();
    for (std::size_t i = 0; i < v.size(); i++)
        if ((p == BenchProfile::Full || v[i].group == BenchGroup::Core) && labMatches(waitLab(v[i].id), labFilter)) out.push_back(static_cast<int>(i));
    return out;
}

std::vector<int> benchProfileIdle(BenchProfile p, const std::string& labFilter) {
    std::vector<int> out;
    if (p == BenchProfile::Quick) return out;
    const std::vector<BenchIdleText>& v = benchIdleTexts();
    for (std::size_t i = 0; i < v.size(); i++) if (labMatches(v[i].lab, labFilter)) out.push_back(static_cast<int>(i));
    return out;
}

double benchPlannedS(BenchProfile p, const std::string& labFilter, int repeats) {
    double t = 0;
    t += static_cast<double>(benchProfileScenes(p, labFilter).size()) * (kBenchWarmupS + kBenchMeasureS);
    for (int w : benchProfileWaits(p, labFilter)) t += benchWaitTexts()[static_cast<std::size_t>(w)].repeats * kBenchResponsePlanS;
    t += static_cast<double>(benchProfileIdle(p, labFilter).size()) * kBenchIdlePlanS;
    return t * std::max(1, repeats);
}

}  // namespace app
