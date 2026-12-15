#include "atom/atom_presets.h"
#include "atom/quark_tomo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <string>

#include "atom/hf.h"
#include "atom/levels.h"
#include "atom/outline.h"

namespace atom {

namespace {
// the presets' own numbers (private: the presets are named, atom_presets.h). The old benchmark's CPU twins (20 to 29, 32) are gone with it (0.124.0).
enum : int { kBenchChartScene = 16, kBenchLandscapeScene = 17, kBenchBindingScene = 18, kBenchChainScene = 19, kBenchFirstRisk = 5, kBenchFullZoomScene = 30, kBenchGlowAllScene = 31,
             kBenchAllEnlarged = 33, kBenchAllTrueZoomed = 34, kBenchAllOneOrbital = 35, kBenchAllClassic = 36, kBenchJumpAll = 37, kBenchNucleusDensity = 38, kBenchSliceSuper = 39,
             kBenchSliceAll = 40, kBenchSliceDirac = 41, kBenchSideAll = 42, kBenchSideAllClassic = 43, kBenchSliceGlowUltra = 44, kBenchSliceClassicUltra = 45, kBenchEmitAll = 46,
             kBenchSliceDense = 47, kBenchStarkDrag = 48, kBenchRabiPulse = 49,
             kBenchNucleonX = 50, kBenchChargeSlice = 51 };
struct Named { const char* name; int which; };
const Named kNamed[] = {
    {"u238_nucleus", 0}, {"u238_cloud_classic", 1}, {"u238_nucleon", 2}, {"og294_nucleus_large", 3}, {"u238_cloud_glow", 4},
    {"u238_wheel_3d", 5}, {"u238_sign_3d", 6}, {"u238_wheel_2d", 7}, {"u238_jump_held", 8}, {"u238_jumps", 9},
    {"u238_super_orthogonal", 10}, {"u238_super_overlap", 11}, {"u238_super_beats", 12}, {"u238_outline_first", 13}, {"u238_slice_drag", 14}, {"og294_outline_nucleus", 15},
    {"chart_flat", 16}, {"chart_landscape", 17}, {"chart_binding", 18}, {"chart_chain", 19}, {"lr266_max_zoom", 30}, {"u238_glow_all_true", 31},
    {"og_all_enlarged", 33}, {"og_all_true_zoomed", 34}, {"og_all_one_orbital", 35}, {"og_all_classic", 36}, {"ra_jump_all", 37}, {"og_nucleus_density", 38},
    {"md_slice_super", 39}, {"og_slice_all", 40}, {"u238_slice_dirac", 41}, {"og_side_glow", 42}, {"og_side_classic", 43}, {"u238_slice_glow_ultra", 44},
    {"u238_slice_classic_ultra", 45}, {"ra_emit_all", 46}, {"na_slice_outer", 47}, {"h_stark_drag", 48}, {"h_rabi_pulse", 49},
    {"u238_nucleon_x_sweep", 50}, {"u238_charge_slice", 51}};
int whichOf(const std::string& name) { for (const Named& n : kNamed) if (name == n.name) return n.which; return -1; }
void fresh(AtomLab& L, int Z, int N, double w, double h) {
    seedRandom(20260101);                                // the same random numbers every run
    L.p = AtomParams::appDefaults();                                // the Atom Lab's own defaults (what "Defaults" gives): no setting of the user's can leak in (Orbit style Bohr 1913 hid the nucleons)
    L.p.elec = "Hydrogen-like";                          // 0.46: the default became All; the old scenes are one electron, so their numbers stay comparable (the new cloud scenes set All)
    L.p.hrel = "Non-relativistic";                       // 0.49.3: the old scenes are the non-relativistic one-electron cloud (Auto would draw uranium as a Dirac cloud), so their numbers stay comparable
    L.p.super = "Off";                                   // no superposition in the benchmark (its dots would be thinned and coloured every frame): the old numbers stay comparable
    L.p.outline = "Off";                                 // the 90 % outline is never drawn in the benchmark, so the old numbers stay comparable
    L.moreStored.reset();                                // the ⓘ More / Less choice changes the readout in the picture
    L.chain.clear(); L.paused = false; L.hold = false;
    L.gpuColours = true;                                 // the default (0.13 stage 1); the scenes that compare with the CPU way switch it off themselves
    L.gpuOutline = true;                                 // the default (the outline's grid and the Slice's contour values from compute shaders, where the GPU can)
    L.gpuChart = true;                                   // the default (0.13 stage 4 part B: the chart's tiles and blocks in a GPU buffer)
    L.gpuCloud = true;                                   // the default (0.46: the Glow cloud from a GPU buffer)
    L.gpuCompute = true;                                 // the default (the superposition and jump colour groups from a compute shader, where the GPU can)
    L.viewW = w; L.viewH = h;
    L.setParam("Z", double(Z)); L.setParam("N", double(N));
    L.restart();
    L.s.nucSeed = 1;
    L.s.spin = false;
}
void nucleus(AtomLab& L) {   // (0.116.0: no quark style to choose: Accurate is the only one)
    L.setParam("view", std::string("Orbit")); L.setParam("ostyle", std::string("Modern")); L.setParam("detail", std::string("+ Sea")); L.setParam("style", std::string("Nucleons"));
    L.ensureNucleus();
    L.setParam("zoom", L.zoomForNucleus());
}
// Cloud 3D, the 4f orbital, the cloud filled the same way every time. style / density: the cloud's look and number of dots.
void cloud3D(AtomLab& L, const char* style, const char* density, const char* view = "Cloud 3D") {
    L.p.cstyle = style; L.p.cdens = density;     // set explicitly, so the old scene 3 stays comparable; set directly (the next setParam rebuilds the cloud to this size) so the random numbers are used exactly as before
    L.setParam("view", std::string(view)); L.setParam("orb", std::string("4f")); L.setParam("zoom", 0.0);
    L.resetView();
    for (int i = 0; i < 40000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);   // fill the cloud, the same way every time
}
// A superposition of two orbitals, Cloud 3D, Classic dots, all 48,000 dots, 50 / 50, the cloud filled the same way every time.
void superScene(AtomLab& L, const char* a, const char* axA, const char* b, const char* axB) {
    L.p.cstyle = "Classic"; L.p.cdens = "Ultra";
    L.setParam("view", std::string("Cloud 3D")); L.setParam("zoom", 0.0);
    L.setParam("orb", std::string(a)); L.setParam(std::string(a) == "2p" ? "pAx" : "dAx", std::string(axA));
    L.setParam("orb2", std::string(b)); L.setParam(std::string(b) == "2p" ? "pAx2" : "dAx2", std::string(axB));
    L.setParam("mix", 50.0); L.setParam("super", std::string("On"));
    L.resetView();
    for (int i = 0; i < 40000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);
}
void still(AtomLab& L) { L.s.zoomTo.reset(); L.s.panTo.reset(); L.s.pan = Vec3d{}; }   // no camera glide to wait for
}  // namespace

int heaviestAll() {
    static const int z = [] { for (int Z = 118; Z > 1; Z--) if (hf::find(Z, 0, true)) return Z; return 2; }();
    return z;
}
int heaviestLevelAtom() {
    static const int z = [] { for (int Z = 118; Z > 1; Z--) if (levelJumps(Z)) return Z; return 2; }();
    return z;
}
namespace {
double benchZoom(int which) {
    // 0.56.1: chosen from four zooms tried in the lab's own range (REPORT 0.56.1): the heaviest a user reaches with the cloud filling the picture
    switch (which) {
        case kBenchAllEnlarged: return 0.5;        // tried 0, 0.5, 1.0, 1.5: 0 leaves the cloud a third of the picture; 0.5 fills it and is the heaviest
        case kBenchAllTrueZoomed: return 2.5;      // tried 0.8 to 4.0: below 2.5 the inner shells are a dot; from 3.0 the view passes into the nucleus
        case kBenchAllOneOrbital: return 0.3;      // tried 0, 0.3, 0.6, 0.9
        case kBenchAllClassic: return 0.5;         // tried 0, 0.5, 1.0, 1.5: 0 does not fill the picture
        case kBenchJumpAll: case kBenchEmitAll: return 0.0;   // (0.83.0: atom.emit_all as jump_all)
                  // tried 0, 0.3, 0.6, 0.9 (Shells enlarged: at True scale the cloud is a dot at all four)
        case kBenchNucleusDensity: return 0.3;     // (0.56.1-0.68.0, relative to zoomForNucleus(): 0.3; not used since 0.68.1, which sets the zoom from the nucleon's size in points, see the scene)
        case kBenchSliceAll: return -0.5;          // 0.64.0: each tried at -0.5, 0, 0.5, 1.0 (1 % low here, REPORT 0.64.0): the slowest kept
        case kBenchSliceDirac: return 0.0;
        case kBenchSideAll: case kBenchSideAllClassic: return -0.5;   // (zoomed from there to +0.5 and back while it runs: benchFrame)
        case kBenchSliceGlowUltra: case kBenchSliceClassicUltra: return -0.5;
        case kBenchSliceDense: return 0.0;         // 0.91.0: zoom 0 only (other zooms not tried)
        case kBenchStarkDrag: return 0.0;          // 0.93.0: zoom 0 only (other zooms not tried)
        case kBenchRabiPulse: return 0.0;          // 0.114.0: zoom 0 only (other zooms not tried): the whole 2p cloud in view
        case kBenchSliceSuper: return 0.0;         // 0.63.0: tried -0.5, 0, 0.5, 1.0, 1.5 (1 % low 2.70, 2.70, 2.95, 3.35, 2.86 fps here): 0 and -0.5 the slowest
        default: return 0.0;
    }
}
}  // namespace

namespace {
// One orbital keeps the same number of dots whichever orbital it is (cloudCap), and the view fits the orbital, so every one has all its dots on screen: the scene
// takes the orbital of the lab's list (1s .. 4f) with the most lobes that the atom fills (the largest l, then the largest n), the most work per dot for phase colours
std::string oneOrbitalPick(int Z) {
    const hf::Atom* a = hf::find(Z, 0, true);
    std::string best = "1s"; int bl = -1, bn = -1;
    for (const Orbital& o : orbitals()) {
        const int i = a ? hf::subshellIndex(*a, o.n, o.l) : -1;
        if (i < 0 || a->sub[std::size_t(i)].occ <= 0) continue;
        if (o.l > bl || (o.l == bl && o.n > bn)) { bl = o.l; bn = o.n; best = o.shell; }
    }
    return best;
}
void fill(AtomLab& L, int most = 2000000) { for (int i = 0; i < most && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240); }
// the every-electron scenes of 0.56.1
void manyScene(AtomLab& L, int which, double w, double h) {
    const int Z = which == kBenchJumpAll || which == kBenchEmitAll ? heaviestLevelAtom() : heaviestAll();
    fresh(L, Z, defaultN(Z), w, h);
    L.p.elec = "All"; L.p.mrel = "Relativistic"; L.p.show = "Whole atom"; L.p.cdens = "Ultra"; L.p.cstyle = "Glow";
    L.p.rscale = which == kBenchAllTrueZoomed ? "True scale" : "Shells enlarged";   // (the jump's cloud at True scale is a dot of a few pixels at every zoom tried: REPORT 0.56.1)
    if (which == kBenchAllClassic) { L.p.cstyle = "Classic"; L.p.phase = "Wheel"; }
    if (which == kBenchAllOneOrbital) { L.p.show = "One orbital"; L.p.orb = oneOrbitalPick(Z); }
    if (which == kBenchJumpAll || which == kBenchEmitAll) {   // the atom put in the upper level of its first line on offer; the jump starts in benchFrame
        const std::vector<JLine>& ln = jumpLines(Z);
        for (int k = 0; k < int(ln.size()); k++) if (jumpOffered(Z, k)) { L.s.lvl = ln[std::size_t(k)].hi; break; }
    }
    L.setParam("view", std::string("Cloud 3D"));
    L.setParam("zoom", benchZoom(which));
    L.resetView();
    L.setParam("zoom", benchZoom(which));
    fill(L);
}
}  // namespace

void glowAtomPreset(AtomLab& L, int Z, double w, double h) {
    fresh(L, Z, defaultN(Z), w, h);
    if (Z > 1) { L.p.elec = "All"; L.p.mrel = "Relativistic"; L.p.show = "Whole atom"; L.p.rscale = "Shells enlarged"; }
    L.p.cdens = "Ultra"; L.p.cstyle = "Glow";
    L.setParam("view", std::string("Cloud 3D"));
    L.resetView();
    L.setParam("zoom", 0.0);
    fill(L);
    still(L);
}

namespace {
void setupWhich(AtomLab& L, int which, double w, double h) {
    if ((which >= kBenchAllEnlarged && which <= kBenchJumpAll) || which == kBenchEmitAll) { manyScene(L, which, w, h); still(L); return; }
    if (which >= kBenchSliceAll && which <= kBenchSliceClassicUltra) {   // 0.64.0: the heavy views the benchmark missed (atom_bench.h)
        const bool many = which == kBenchSliceAll || which == kBenchSideAll || which == kBenchSideAllClassic;
        const int Z = many ? heaviestAll() : 92;
        fresh(L, Z, many ? defaultN(Z) : 146, w, h);
        if (many) { L.p.elec = "All"; L.p.mrel = "Relativistic"; L.p.show = "Whole atom"; L.p.rscale = "Shells enlarged"; }
        else L.p.orb = "4f";
        if (which == kBenchSliceDirac) L.p.hrel = "Dirac";
        L.p.cdens = "Ultra";
        L.p.cstyle = which == kBenchSideAll || which == kBenchSliceGlowUltra ? "Glow" : "Classic";
        L.setParam("view", std::string(which == kBenchSideAll || which == kBenchSideAllClassic ? "Cloud" : "Slice"));
        L.resetView();
        L.setParam("zoom", benchZoom(which));
        fill(L);
        still(L);
        return;
    }
    if (which == kBenchSliceDense) {                    // 0.91.0: the Slice's "Outer electron alone" (Part B): sodium's outer electron in 3d, every dot its own
        fresh(L, 11, 12, w, h);
        L.p.elec = "All"; L.p.mrel = "Relativistic"; L.p.show = "Whole atom"; L.p.rscale = "Shells enlarged";
        L.p.cdens = "Ultra"; L.p.cstyle = "Glow";
        L.setParam("view", std::string("Slice"));
        L.placeValence(3, 2);
        L.setParam("sdots", std::string("Outer electron alone"));
        L.resetView();
        L.setParam("zoom", benchZoom(which));
        fill(L);
        still(L);
        return;
    }
    if (which == kBenchRabiPulse) {                     // 0.114.0: Laser pulse (Rabi): every frame a new density matrix, its groups on the card (kGroupsCS uMode 2)
        fresh(L, 1, 0, w, h);                            // hydrogen-1 (the mode is hydrogen's 1s <-> 2p)
        L.p.cdens = "Ultra"; L.p.cstyle = "Glow";
        L.setParam("view", std::string("Cloud 3D"));
        L.setParam("rabi", std::string("On"));
        L.setParam("rabiDecay", std::string("On"));
        L.rabiFire(true);
        L.resetView();
        L.setParam("zoom", benchZoom(which));
        fill(L);
        still(L);
        return;
    }
    if (which == kBenchStarkDrag) {                     // 0.93.0: the electric field's slider dragged at the highest n shown (5), the cloud of a parabolic state of n = 5
        fresh(L, 1, 0, w, h);                            // hydrogen-1 (the Stark section is offered for Z = 1, N = 0 alone)
        L.p.cdens = "Ultra"; L.p.cstyle = "Glow";
        L.setParam("view", std::string("Cloud 3D"));
        L.setParam("orb", std::string("5s"));
        L.setParam("starkN", 5.0);
        L.setParam("pstate", std::string("4 0 0"));
        L.resetView();
        L.setParam("zoom", benchZoom(which));
        fill(L);
        still(L);
        return;
    }
    if (which == kBenchNucleonX || which == kBenchChargeSlice) {   // 0.129.0: the nucleon zoom of u238_nucleon (+ Sea) at one Bjorken x (swept in frameWhich), or Miller's charge slice
        fresh(L, 92, 146, w, h);
        nucleus(L);
        L.s.focus = 0;
        L.setParam("zoom", L.zoomForNucleon());
        if (which == kBenchNucleonX) { L.setParam("bjmode", std::string("One x")); L.setParam("bjlog", -3.0); }
        else L.setParam("nview", std::string("2D Charge Slice"));
        still(L);
        return;
    }
    if (which == kBenchSliceSuper) {                    // 0.63.0: the owner's view at 5 fps (the Slice of a superposition is the processor's work on both APIs)
        fresh(L, 101, 157, w, h);                        // mendelevium-258
        L.p.cstyle = "Classic"; L.p.cdens = "Ultra";
        L.setParam("dirac", std::string("On")); L.setParam("phase", std::string("Wheel"));
        L.setParam("view", std::string("Slice")); L.setParam("orb", std::string("2p")); L.setParam("orb2", std::string("5f"));
        L.setParam("mix", 50.0); L.setParam("super", std::string("On"));
        L.resetView();
        L.setParam("zoom", benchZoom(which));
        for (int i = 0; i < 40000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);
        still(L);
        return;
    }
    if (which == kBenchNucleusDensity) {                // 0.56.1: the biggest nucleus in the Density look (the 0.50.3 review suspected its grid is made again while nothing changes)
        fresh(L, 118, 176, w, h);
        L.setParam("view", std::string("Orbit")); L.setParam("ostyle", std::string("Modern")); L.setParam("style", std::string("Density"));
        L.ensureNucleus();
        // 0.68.1: the Density look gives way to the nucleons at a nucleon radius of 40 points (atom_view kDensityLookRn). 0.56.1-0.68.0 zoomed 0.3 closer than the whole
        // nucleus, which is 40 points only in a small window: at the owner's 2560 x 1369 the scene drew the nucleons and the density grid was made 0 times. The hardest view
        // a user can reach in the Density look is just under that radius, in any window: 36 points (0.9 of 40)
        L.setParam("zoom", L.zoomForNucleonRadius(36.0));
        still(L);
        return;
    }
    const int base0 = which;
    if (base0 == kBenchChartScene || base0 == kBenchLandscapeScene || base0 == kBenchBindingScene || base0 == kBenchChainScene) {   // the chart of nuclides: the whole map (flat) or the landscape (full tilt), U-238 chosen (the marker is drawn), nothing to wait for
        fresh(L, 92, 146, w, h);
        L.chartReset();
        L.gpuChart = true;        // scenes 33 and 34 (which 28, 29) are scenes 19 and 20 with the chart drawn the old way
        L.setParam("view", std::string(kChartView));
        L.s.chartView.height = which == kBenchBindingScene ? ChartHeightMode::Binding : ChartHeightMode::HalfLife;   // (the scene says what the height means: no choice of the user's leaks in)
        if (base0 != kBenchChartScene) L.setChartTilt(1);
        L.s.showChain = base0 == kBenchChainScene;       // the three older chart scenes draw no chain, so they cost what they cost in 0.11; the benchmark's scene 22 (which 19) draws it
        if (base0 == kBenchChainScene) {                 // the chain of uranium-238, walked five steps with a fixed seed (the same trail and the same walker every run); the walk does not move by itself
            seedRandom(20241004);
            L.walkRestart();
            for (int i = 0; i < 5; i++) L.walkOnce();
            L.s.walkAuto = false;
        }
        still(L);
        return;
    }
    if (base0 == kBenchGlowAllScene) {                   // 0.46: the whole uranium atom, every electron, Glow, Ultra, True scale; which 32: the same with the CPU building every dot (GPU cloud Off)
        fresh(L, 92, 146, w, h);
        L.gpuCloud = true;
        L.p.elec = "All"; L.p.show = "Whole atom"; L.p.rscale = "True scale"; L.p.cstyle = "Glow"; L.p.cdens = "Ultra";
        L.setParam("view", std::string("Cloud 3D")); L.setParam("zoom", 0.0);
        L.resetView();
        for (int i = 0; i < 400000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);
        still(L);
        return;
    }
    if (which == kBenchFullZoomScene) {                  // 0.16 stage 3: the owner's slow case, the nucleus at the largest zoom with the camera turning (benchFrame turns it)
        fresh(L, 103, 163, w, h);                        // lawrencium-266
        nucleus(L);
        L.setParam("zoom", 7.0);                         // the largest zoom (x10,000,000; AtomLab::setParam clamps the zoom to kZoomMin..7)
        still(L);
        return;
    }
    if (which >= kBenchFirstRisk) {                      // the speed-risk scenes: U-238 like the benchmark's scene 3 (scene 18, which 15: oganesson-294), every setting named, nothing animated by itself
        const int sc = which;
        const bool og = sc == 15;
        fresh(L, og ? 118 : 92, og ? 176 : 146, w, h);
        if (sc <= 7) { L.setParam("phase", std::string(sc == 6 ? "Sign" : "Wheel")); cloud3D(L, "Classic", "Ultra", sc == 7 ? "Cloud" : "Cloud 3D"); }
        else if (sc <= 9) cloud3D(L, "Classic", "Ultra");                        // the jump itself starts in benchFrame
        else if (sc == 10) superScene(L, "2p", "z", "2p", "x");
        else if (sc == 11) superScene(L, "2p", "x", "2p", "m+1");
        else if (sc == 12) superScene(L, "2p", "z", "3d", "z2");
        else if (sc == 13) { cloud3D(L, "Classic", "Normal"); clearOutlineCache(); }   // the outline is switched on at the first counted frame, in benchFrame
        else if (sc == 14) { L.setParam("outline", std::string("On")); cloud3D(L, "Classic", "Normal", "Slice"); }
        else { nucleus(L); }
        still(L);
        return;
    }
    if (which == 4) {                                    // stress: the same cloud as the benchmark's scene 3 (which 1), drawn as Glow with 48,000 dots
        fresh(L, 92, 146, w, h);
        cloud3D(L, "Glow", "Ultra");
        still(L);
        return;
    }
    if (which == 3) {                                    // stress: the biggest nucleus, every nucleon drawn large
        fresh(L, 118, 176, w, h);
        nucleus(L);
        L.setParam("zoom", L.zoomForNucleus() + 0.6);
        still(L);
        return;
    }
    fresh(L, 92, 146, w, h);
    if (which == 0) { nucleus(L); still(L); }
    else if (which == 1) {
        cloud3D(L, "Classic", "Normal");                 // exactly the cloud of the older versions
        still(L);
    } else {
        nucleus(L);
        L.s.focus = 0;
        L.setParam("zoom", L.zoomForNucleon());
        still(L);
    }
}

void frameWhich(AtomLab& L, int which, int sceneFrame, int measureFrame) {
    if (which == kBenchNucleonX) {                       // 0.129.0: the x slider dragged from 0.001 to 0.8 and back every 240 frames (log scale, as the slider)
        const double lo = std::log10(kBjMin), hi = std::log10(kBjMax), ph = 0.5 - 0.5 * std::cos(6.283185307179586 * (sceneFrame % 240) / 240.0);
        L.setParam("bjlog", lo + (hi - lo) * ph);
        return;
    }
    if (which == kBenchEmitAll) return;                  // 0.83.0: atom.emit_all presses Emit and Absorb by the scene's clock (ui/benchmark.cpp)
    if (which == kBenchJumpAll) {                        // 0.56.1: a jump between two levels held half way in flight (the emitted photon is not part of it)
        if (L.s.trans) { L.s.trans->t = std::min(L.s.trans->t, 0.5 * L.s.trans->dur); return; }
        if (L.s.photon) { L.s.photon.reset(); return; }
        const std::vector<JLine>& ln = jumpLines(L.p.Z);
        for (int k = 0; k < int(ln.size()); k++) if (jumpOffered(L.p.Z, k)) { L.emitLevelLine(k); break; }
        return;
    }
    if (which == 8 || which == 9) {
        if (L.s.trans) { if (which == 8) L.s.trans->t = std::min(L.s.trans->t, 0.6); return; }       // 8: held half way (the jump lasts 1.2 s)
        if (L.s.photon && L.s.photon->kind == "emit") L.s.photon.reset();                               // the emitted photon is not part of the measurement
        if (L.s.photon) return;                                                                         // an absorbed photon is flying in
        const int cur = L.curLevel(), start = orbIndex("4f|z3");
        if (cur == start || which == 8) { const std::vector<int> t = L.targets(-1); if (!t.empty()) L.startJump("emit", t.front()); }
        else {
            const std::vector<int> up = L.targets(1);
            int to = up.empty() ? -1 : up.front();
            for (int k : up) if (orbitals()[k].shell == "4f") { to = k; break; }
            if (to >= 0) L.startJump("absorb", to);
        }
    } else if (which == kBenchFullZoomScene) {
        L.s.oyaw += 0.15;                                // turning as a fast drag does: 15 points of mouse movement a frame (the Orbit view turns 0.01 rad per point, AtomLab "turn")
    } else if (which == 13) {
        if (measureFrame < 0) return;
        if (measureFrame == 0) L.setParam("outline", std::string("On"));
        if (measureFrame % 120 == 0) clearOutlineCache();
    } else if (which == 14 || which == kBenchSliceSuper || which == kBenchSliceAll || which == kBenchSliceDirac || which == kBenchSliceGlowUltra || which == kBenchSliceClassicUltra || which == kBenchSliceDense) {   // (0.63.0: the superposition's Slice dragged the same way)
        const int k = sceneFrame % 360, tri = k <= 180 ? k : 360 - k;                                   // up from -0.90 to +0.90 and back, 0.01 a frame
        L.setParam("cut", std::round((-0.9 + 0.01 * tri) * 100) / 100);
    } else if (which == kBenchRabiPulse) {              // 0.114.0: the laser's strength from 0 to its top (20 Gamma) and back in 240 frames, as a slider drag, the laser held on
        const int k = sceneFrame % 240, tri = k <= 120 ? k : 240 - k;
        L.setParam("rabiOmega", 20.0 * tri / 120.0);
        if (!L.rabiLaserOn()) L.rabiFire(true);
    } else if (which == kBenchStarkDrag) {              // 0.93.0: the field from 0 to the top (the saddle-point field of n = 5) and back in 240 frames, as a slider drag
        const int k = sceneFrame % 240, tri = k <= 120 ? k : 240 - k;
        L.setParam("efield", L.starkTopVm() * tri / 120.0);
    } else if (which == kBenchSideAll || which == kBenchSideAllClassic) {   // 0.64.0: the side view zoomed in and out as a user's wheel does, -0.5 to +0.5 and back
        const int k = sceneFrame % 50, tri = k <= 25 ? k : 50 - k;
        L.setParam("zoom", -0.5 + 0.04 * tri);
    }
}

}  // namespace

std::string presetShortText(const AtomLab& L) {
    std::string t = std::string("Atom Lab: ") + symbol(L.p.Z) + "-" + std::to_string(L.p.Z + L.p.N) + ", " + L.p.view;
    if (L.chartOn()) return t + ", tilt " + std::to_string(int(std::lround(L.s.chartView.tilt * 100))) + " %";
    char z[32]; std::snprintf(z, sizeof z, ", zoom %.2f", L.p.zoom);
    if (L.p.view == "Orbit") return t + ", " + L.p.style + (L.p.style == "Nucleons" ? ", Accurate, " + L.p.detail : std::string()) + z;
    t += L.manyOn() ? ", every electron, " + L.p.show + (L.manySub() >= 0 ? " " + L.p.orb : std::string()) + ", " + L.p.rscale : ", one electron, " + L.p.orb;
    t += ", " + L.p.cstyle + ", " + std::to_string(L.cloudCap()) + " dots" + (L.p.phase == "Wheel" ? ", phase Wheel" : "") + z;
    if (L.p.outline == "On") t += ", outline On";
    if (L.p.super == "On") t += ", superposition " + L.p.orb + " + " + L.p.orb2;
    if (L.sliceAlone()) t += ", outer electron alone";   // 0.91.0
    for (const auto& sw : {std::make_pair(L.gpuColours, "GPU colours"), std::make_pair(L.gpuCompute, "GPU superposition"), std::make_pair(L.gpuOutline, "GPU outline"), std::make_pair(L.gpuCloud, "GPU cloud")})
        if (!sw.first) t += std::string(", ") + sw.second + " Off";
    return t;
}

std::string presetSettingsText(const AtomLab& L) {
    if (L.chartOn()) return "view " + L.p.view + ", " + std::to_string(chartTiles().size()) + " squares, tilt " + std::to_string(int(std::lround(L.s.chartView.tilt * 100))) + " %, GPU chart cache " + (L.gpuChart ? "On" : "Off") + ", height " + (L.s.chartView.height == ChartHeightMode::Binding ? "binding energy per nucleon" : "half-life") + ", zoom " + std::to_string(int(std::lround(L.s.chartView.zoom * 100))) + " %, chosen Z " + std::to_string(L.p.Z) + " N " + std::to_string(L.p.N) + ", decay chain " + (L.s.showChain ? "drawn, walked " + std::to_string(L.s.walk.steps.size()) + " steps" : std::string("not drawn"));
    std::string t = "view " + L.p.view + ", Orbit style " + L.p.ostyle + ", quark style Accurate, detail " + L.p.detail + ", " + L.p.style + " nucleons";
    if (L.p.view != "Orbit") {                           // the cloud views: what the cost depends on
        t += ", orbital " + L.p.orb + ", cloud style " + L.p.cstyle + ", " + std::to_string(L.cloudCap()) + " dots, phase " + L.p.phase + ", GPU colours " + (L.gpuColours ? "On" : "Off") + ", GPU superposition " + (L.gpuCompute ? "On" : "Off") + ", GPU outline " + (L.gpuOutline ? "On" : "Off") + ", electrons " + L.p.elec + (L.manyOn() ? ", " + L.p.show + ", " + L.p.rscale : std::string()) + ", GPU cloud " + (L.gpuCloud ? "On" : "Off");   // (0.46: electrons and GPU cloud)
        if (L.p.super == "On") t += ", superposition " + L.p.orb + " + " + L.p.orb2 + " (" + std::to_string(int(L.p.mix)) + " %)";
        if (L.p.outline == "On") t += ", 90 % outline On";
    }
    return t;
}

const std::vector<std::string>& testPresetNames() {
    static const std::vector<std::string> v = [] { std::vector<std::string> r; for (const Named& n : kNamed) r.push_back(n.name); return r; }();
    return v;
}
bool testPresetKnown(const std::string& name) { return whichOf(name) >= 0; }
bool testPresetSetup(AtomLab& L, const std::string& name, double w, double h) {
    const int which = whichOf(name);
    if (which < 0) return false;
    setupWhich(L, which, w, h);
    return true;
}
void testPresetFrame(AtomLab& L, const std::string& name, int frame, int measureFrame) {
    const int which = whichOf(name);
    if (which >= 0) frameWhich(L, which, frame, measureFrame);
}
bool testPresetTurns(const std::string& name) {
    const int w = whichOf(name);
    return (w >= kBenchAllEnlarged && w <= kBenchJumpAll) || w == kBenchEmitAll || w == kBenchStarkDrag || w == kBenchRabiPulse || w == kBenchNucleonX;
}

}  // namespace atom
