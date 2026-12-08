// 0.104.0: the Collider Lab's shell: its chip, its Controls panel (the beams' energy, the field, the process, the layers, the model's limits),
// its readout card (the event and the clicked particle) and its bottom bar (Collide, 3D / End-on, Reset view). Every number shown is the physics
// module's (collider/ee_sim.h, detector.h, pdg.h); this file only formats them.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "collider/detector.h"
#include "collider/ee_sim.h"
#include "collider/lab.h"
#include "collider/pdg.h"
#include "imgui.h"
#include "orbit/format.h"
#include "ui/collider_discovery.h"
#include "ui/look.h"
#include "ui/shell_internal.h"
#include "ui/shell_test.h"
#include "ui/style_draw.h"

namespace ui::shellimpl {

using namespace sh;
using app::shell::Metrics;
using app::shell::Rect;

namespace {

std::string sig(double v, int digits) { return fmt::precision(v, digits); }
std::string energyText(double gev) {                                   // GeV, MeV or keV
    const double a = std::fabs(gev);
    if (a >= 1 || a == 0) return sig(gev, 4) + " GeV";
    if (a >= 1e-3) return sig(gev * 1e3, 4) + " MeV";
    return sig(gev * 1e6, 4) + " keV";
}
std::string lengthText(double m) {
    const double a = std::fabs(m);
    if (a >= 1000) return sig(m / 1000, 4) + " km";
    if (a >= 1) return sig(m, 4) + " m";
    if (a >= 0.01) return sig(m * 100, 3) + " cm";
    if (a >= 1e-3) return sig(m * 1000, 3) + " mm";
    if (a >= 1e-6) return sig(m * 1e6, 3) + " µm";
    return sig(m * 1e9, 3) + " nm";
}
std::string timeText(double s) {
    const double a = std::fabs(s);
    if (a >= 1e-3) return sig(s * 1e3, 4) + " ms";
    if (a >= 1e-6) return sig(s * 1e6, 4) + " µs";
    if (a >= 1e-9) return sig(s * 1e9, 4) + " ns";
    if (a >= 1e-12) return sig(s * 1e12, 4) + " ps";
    return sig(s * 1e15, 4) + " fs";
}
std::string xsText(double gev2) {                                      // a cross section in nb, pb or fb (natural units GeV^-2 times (hbar c)^2)
    const double nb = gev2 * collider::kGeV2mb * 1e6;
    if (nb >= 1) return sig(nb, 3) + " nb";
    if (nb >= 1e-3) return sig(nb * 1e3, 3) + " pb";
    return sig(nb * 1e6, 3) + " fb";
}
std::string particleText(int id) {
    std::string n = collider::name(id);
    return n + " (" + collider::symbol(id) + ")";
}
// the slider's position for sqrt(s): logarithmic between kSqrtSMin and kSqrtSMax
float energyToSlider(double e) { return static_cast<float>(std::log(e / collider::kSqrtSMin) / std::log(collider::kSqrtSMax / collider::kSqrtSMin)); }
double sliderToEnergy(float t) { return collider::kSqrtSMin * std::pow(collider::kSqrtSMax / collider::kSqrtSMin, static_cast<double>(t)); }

void stateUpToDate(AppState& app) { collider::refresh(app.collider, app.colliderState); }

}  // namespace

ChipInfo colliderChip(const AppState& app) {
    ChipInfo c;
    c.title = "Collider  ·  e⁺e⁻ at " + energyText(app.collider.sqrtS);
    c.sub = "A calculated model: lowest order, PDG 2025 data, an ideal detector";   // (short: the five lab tabs fit beside it at 1280 points)
    c.play = false;
    auditNote("cochip " + c.title);
    return c;
}

std::string colliderSubject(const AppState& app) { return "e⁺e⁻ at " + energyText(app.collider.sqrtS); }

void colliderCard(AppState& app, Panel& p) {
    stateUpToDate(app);
    const collider::Settings& s = app.collider;
    const collider::State& st = app.colliderState;
    const collider::Reco& r = st.reco;
    pStat(p, "Collision energy √s", energyText(s.sqrtS) + "  ·  each beam " + energyText(s.sqrtS / 2));
    pStat(p, "Magnetic field", sig(s.B, 3) + " T along the beam");
    if (!st.event.ok) {
        pCaption(p, std::string("No event: ") + collider::processName(s.process) + " is closed at this energy (below its threshold, or off the resonance's peak).", false);
        auditNote("coevent ok=0");
        return;
    }
    pStat(p, "Process", collider::channelName(st.event.channel));
    pStat(p, "Visible energy", energyText(r.visibleE) + " of " + energyText(s.sqrtS));
    pStat(p, "Missing pT", r.met > 1e-9 ? energyText(r.met) + " (carried off unseen by neutrinos)" : std::string("none"));
    if (r.pairA >= 0) pStat(p, "Invariant mass", energyText(r.pairMass) + " of the two most energetic visible particles");
    const int sel = st.selTrack;
    if (sel >= 0 && sel < static_cast<int>(r.tracks.size())) {
        const collider::Track& t = r.tracks[static_cast<std::size_t>(sel)];
        const double m = collider::mass(t.id), pm = t.p0.p();
        pHeading(p, "Clicked particle");
        pStat(p, "Particle", particleText(t.id));
        pStat(p, "Charge", t.charge == 0 ? std::string("0") : (t.charge > 0 ? "+" : "−") + std::to_string(std::abs(t.charge)) + " e");
        pStat(p, "Mass", m > 0 ? energyText(m) + "/c²" : std::string(collider::kind(t.id) == collider::Kind::Neutrino ? "taken as 0 (only upper limits are measured)" : "0"));
        pStat(p, "Energy E", energyText(t.p0.E));
        pStat(p, "Momentum p", energyText(pm) + "/c  ·  across the beam pT " + energyText(t.p0.pt()) + "/c");
        if (t.charge != 0) pStat(p, "Helix radius", t.radius > 0 ? lengthText(t.radius) + " (R = pT / (0.2998 |q| B))" : std::string("straight: no field"));
        pStat(p, "Speed v/c", m > 0 ? sig(pm / t.p0.E, 8) : std::string("1"));
        if (m > 0) pStat(p, "Lorentz factor γ", sig(t.p0.E / m, 5));
        const double tau = collider::meanLife(t.id);
        if (tau > 0 && !collider::stable(t.id)) {
            pStat(p, "Mean life τ", timeText(tau) + "  ·  cτ " + lengthText(collider::cTau(t.id)));
            pStat(p, "Mean flight βγcτ", lengthText(pm / m * collider::cTau(t.id)) + " (time dilation: γ = " + sig(t.p0.E / m, 4) + ")");
            pStat(p, "This one flew", lengthText(t.decayLength) + (t.end_ == collider::End::Decay ? std::string(" and decayed") : std::string(" (it left the detector first)")));
        }
        pStat(p, "Ended", collider::endName(t.end_));
    } else if (st.selDeposit >= 0 && st.selDeposit < static_cast<int>(r.deposits.size())) {
        const collider::Deposit& d = r.deposits[static_cast<std::size_t>(st.selDeposit)];
        pHeading(p, "Clicked deposit");
        pStat(p, "Layer", collider::layerName(d.layer));
        pStat(p, "Energy", energyText(d.E));
        if (d.track >= 0) pStat(p, "From", particleText(r.tracks[static_cast<std::size_t>(d.track)].id));
    } else pCaption(p, "Click a track or a deposit to read its numbers.");
    char b[300];
    std::snprintf(b, sizeof b, "coevent ok=1 channel=%d tracks=%zu deposits=%zu vis=%.9g met=%.9g pair=%.9g sel=%d dep=%d r0=%.12g px0=%.12g", static_cast<int>(st.event.channel), r.tracks.size(), r.deposits.size(),
                  r.visibleE, r.met, r.pairMass, st.selTrack, st.selDeposit, r.tracks.empty() ? 0.0 : r.tracks[0].radius, r.tracks.empty() ? 0.0 : r.tracks[0].p0.px);
    auditNote(b);
}

Rect colliderBar(AppState& app, const app::shell::Frame& fr, const Metrics& m) {
    collider::Settings& s = app.collider;
    const double W = fr.window.w, H = fr.window.h;
    const auto widthOf = [&](const std::string& t) { return sh::width(Type::Body, false, t) + 2.0 * m.s12; };
    const char* collideName = "Collide";
    const char* burstName = "Burst";
    const char* discName = "Discovery";
    const char* endName = "End-on";
    const char* resetName = "Reset view";
    const double cw = widthOf(collideName), bw = widthOf(burstName), dw = widthOf(discName), ew = widthOf(endName), rw = widthOf(resetName);
    const double total = 2.0 * m.s8 + cw + m.s8 + bw + m.s8 + dw + m.s12 + ew + m.s8 + rw;
    const double freeW = fr.freeW > 0 ? fr.freeW : W;
    const double x = std::max<double>(m.s12, std::min(freeW / 2 - total / 2, freeW - m.s12 - total));
    const Rect r{x, H - m.s12 - m.toolbarH, total, static_cast<double>(m.toolbarH)};
    Panel p;
    if (beginPanel("##colliderBar", r, p, Shape::Pill, false)) {
        float bx = p.origin.x + m.s8;
        const float by = p.origin.y + (m.toolbarH - m.control) / 2.0f, ch = static_cast<float>(m.control);
        if (button("collider.bar.collide", ImVec2(bx, by), ImVec2(static_cast<float>(cw), ch), collideName, Face::Primary)) collider::collide(s, app.colliderState);
        if (ImGui::IsItemHovered()) ui::SetTooltip("A new collision at this energy (Space)");
        bx += static_cast<float>(cw + m.s8);
        if (button("collider.bar.burst", ImVec2(bx, by), ImVec2(static_cast<float>(bw), ch), burstName, Face::Secondary)) ui::colliderDiscoveryFireBurst(app);
        if (ImGui::IsItemHovered()) ui::SetTooltip("Fire a batch of collisions into the live Discovery sample");
        bx += static_cast<float>(bw + m.s8);
        if (toolToggle("collider.bar.discovery", ImVec2(bx, by), ImVec2(static_cast<float>(dw), ch), discName, ui::colliderDiscoveryOpen())) ui::colliderDiscoveryToggle();
        if (ImGui::IsItemHovered()) ui::SetTooltip("Open or close Discovery Mode (invariant-mass histogram and resonance energy scan)");
        bx += static_cast<float>(dw + m.s12);
        if (toolToggle("collider.bar.endon", ImVec2(bx, by), ImVec2(static_cast<float>(ew), ch), endName, s.endOn)) s.endOn = !s.endOn;
        if (ImGui::IsItemHovered()) ui::SetTooltip("%s", s.endOn ? "Looking along the beam (on). Click for the 3D view." : "Look along the beam: the field bends the tracks in this plane.");
        bx += static_cast<float>(ew + m.s8);
        if (button("collider.bar.reset", ImVec2(bx, by), ImVec2(static_cast<float>(rw), ch), resetName, Face::Quiet)) { const collider::Settings d; s.yaw = d.yaw; s.pitch = d.pitch; s.zoom = d.zoom; }
        if (ImGui::IsItemHovered()) ui::SetTooltip("Back to the first view: direction and zoom (key R)");
        endPanel(p);
    }
    char b[340];
    std::snprintf(b, sizeof b, "collider sqrts=%.9g b=%.6g process=%d view=%s yaw=%.6f pitch=%.6f zoom=%.6g seed=%llu tracker=%d ecal=%d hcal=%d muon=%d neutrinos=%d met=%d", s.sqrtS, s.B, static_cast<int>(s.process),
                  s.endOn ? "endon" : "3d", s.yaw, s.pitch, s.zoom, static_cast<unsigned long long>(s.seed), s.tracker ? 1 : 0, s.ecal ? 1 : 0, s.hcal ? 1 : 0, s.muon ? 1 : 0, s.showNeutrinos ? 1 : 0, s.showMet ? 1 : 0);
    auditNote(b);
    return r;
}

void colliderControls(AppState& app, Panel& p, const SectionFn& section) {
    collider::Settings& s = app.collider;
    if (section("beams", "Beams", true)) {
        pStat(p, "Collision energy √s", energyText(s.sqrtS) + "  ·  each beam " + energyText(s.sqrtS / 2));
        float t = energyToSlider(s.sqrtS);
        if (pSlider(p, "collider.energy", &t, 0.0f, 1.0f)) {
            const double v = sliderToEnergy(t), q = std::pow(10.0, std::floor(std::log10(v)) - 2);   // three significant digits
            s.sqrtS = std::max(collider::kSqrtSMin, std::min(collider::kSqrtSMax, std::round(v / q) * q));
            if (s.process == collider::Process::PhiKaons) s.process = collider::Process::Natural;
        }
        int n = 0;
        const collider::EnergyPreset* ps = collider::energyPresets(n);
        for (int i = 0; i < n; i++) {
            const std::string id = std::string("collider.preset.") + ps[i].key;
            if (pRow(p, id.c_str(), ps[i].name, std::fabs(s.sqrtS - ps[i].sqrtS) < 1e-9)) { s.sqrtS = ps[i].sqrtS; if (s.process == collider::Process::PhiKaons) s.process = collider::Process::Natural; }
        }
        pCaption(p, "Electrons and positrons meet head on: their whole energy is free to make new particles. On a resonance's peak (J/ψ, Υ, Z) it is made far more often.");
    }
    if (section("field", "Magnetic field", true)) {
        pStat(p, "Field B", sig(s.B, 3) + " T");
        float b = static_cast<float>(s.B);
        if (pSlider(p, "collider.field", &b, 0.0f, static_cast<float>(collider::kBMax))) s.B = std::round(static_cast<double>(b) * 20) / 20;   // 0.05 T steps
        pCaption(p, "Along the beam, the same everywhere. A charged particle circles with radius R = pT / (0.2998 |q| B) (R in m, pT in GeV/c, B in tesla). "
                    "Change it and the same event curves again at once; at 0 T the tracks are straight.");
    }
    if (section("process", "Process", true)) {
        for (int i = 0; i < static_cast<int>(collider::Process::Count); i++) {
            const collider::Process pr = static_cast<collider::Process>(i);
            const std::string id = std::string("collider.process.") + std::to_string(i);
            if (pRow(p, id.c_str(), collider::processName(pr), s.process == pr)) collider::setProcess(s, pr);
        }
        if (s.process == collider::Process::PhiKaons) pCaption(p, "At the φ(1020)'s mass. The K⁰S flies a few centimetres before it decays: its two pions start away from the collision point.");
        // the cross sections at this energy (the natural mix picks among them in proportion)
        pHeading(p, "Cross sections here");
        int shown = 0;
        for (int i = 0; i < static_cast<int>(collider::Channel::Count); i++) {
            const double x = collider::sigma(static_cast<collider::Channel>(i), s.sqrtS);
            if (x <= 0 || x * collider::kGeV2mb * 1e12 < 1e-3) continue;      // below 0.001 fb: not listed
            pStat(p, collider::channelName(static_cast<collider::Channel>(i)), xsText(x));
            shown++;
        }
        if (!shown) pCaption(p, "None of the lab's processes is open at this energy.");
        pCaption(p, "e⁺e⁻ → γγ is counted for photons more than 18° from the beams (|cos θ| < 0.95).");
    }
    if (section("layers", "Detector layers & visibility", true)) {
        if (pRow(p, "collider.show.neutrinos", "Invisible neutrino paths", s.showNeutrinos)) s.showNeutrinos = !s.showNeutrinos;
        if (pRow(p, "collider.show.met", "Missing pT arrow", s.showMet)) s.showMet = !s.showMet;
        if (pRow(p, "collider.layer.tracker", "Tracker (silicon layers)", s.tracker)) s.tracker = !s.tracker;
        if (pRow(p, "collider.layer.ecal", "Electromagnetic calorimeter", s.ecal)) s.ecal = !s.ecal;
        if (pRow(p, "collider.layer.hcal", "Hadron calorimeter", s.hcal)) s.hcal = !s.hcal;
        if (pRow(p, "collider.layer.muon", "Muon chambers", s.muon)) s.muon = !s.muon;
        pCaption(p, "Real neutrinos leave no track in a detector; turn on Invisible neutrino paths as a teaching aid. "
                    "Solid lines: charged particles. Dashed: neutral ones. Bars: energy left in a calorimeter. Pink arrow: missing pT.");
        pCaption(p, "Drag to turn the detector. The wheel or + − zoom in on the collision point.");
    }
    if (section("limits", "Model limits", false)) {
        pCaption(p, "Lowest order only: no radiation from the beams or the products, no running of α. Electron-positron pairs come only from the J/ψ and Υ; "
                    "Bhabha scattering, W pairs, the Higgs and quark jets are not made.", false);
        pCaption(p, "The Z, the photon and their interference are exact at this order, with PDG 2025's mass and width, G_F and sin²θ_eff (Review 51). "
                    "Resonances follow a Breit-Wigner of fixed width.", false);
        pCaption(p, "Decays use measured branching fractions, only those listed; τ and μ decays follow the V-A law, others even phase space. "
                    "Lifetimes are exact and every vertex conserves energy and momentum.", false);
        pCaption(p, "The detector is idealised: no energy loss, no scattering, no showers, a uniform field, perfect measurements. "
                    "Discovery Mode's Measured resolution option adds a simple parametric Gaussian smearing model, not a Geant4 simulation.", false);
    }
}

void colliderSearch(AppState& app, const SearchAdd& add) {
    add("Collider", "Collide (a new event)", "cocollide", [&app] { collider::collide(app.collider, app.colliderState); });
    add("Collider", "Discovery Mode (histogram & energy scan)", "codiscovery", [] { ui::colliderDiscoveryToggle(); });
    add("Collider", "Fire collision burst", "coburst", [&app] { ui::colliderDiscoveryFireBurst(app); });
    int n = 0;
    const collider::EnergyPreset* ps = collider::energyPresets(n);
    for (int i = 0; i < n; i++) { const double e = ps[i].sqrtS; add("Beam energy", std::string(ps[i].name), std::string("coenergy:") + ps[i].key, [&app, e] { app.collider.sqrtS = e; if (app.collider.process == collider::Process::PhiKaons) app.collider.process = collider::Process::Natural; }); }
    for (int i = 0; i < static_cast<int>(collider::Process::Count); i++) {
        const collider::Process pr = static_cast<collider::Process>(i);
        add("Process", collider::processName(pr), "coprocess:" + std::to_string(i), [&app, pr] { collider::setProcess(app.collider, pr); });
    }
    add("View", "View: 3D", "coview:3d", [&app] { app.collider.endOn = false; });
    add("View", "View: end-on (along the beam)", "coview:endon", [&app] { app.collider.endOn = true; });
    add("Field", "Magnetic field: off (straight tracks)", "cofield:0", [&app] { app.collider.B = 0; });
    add("Field", "Magnetic field: 2 T", "cofield:2", [&app] { app.collider.B = 2; });
}

}  // namespace ui::shellimpl
