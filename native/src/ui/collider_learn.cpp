// 0.106.0: see collider_learn.h.
#include "collider_learn.h"

#include <cmath>
#include <cstdlib>

#include "collider/cherenkov.h"
#include "collider/detector.h"
#include "collider/discovery.h"
#include "collider/pdg.h"
#include "html_view.h"
#include "imgui.h"
#include "orbit/format.h"
#include "orbit_panel.h"
#include "rich_text.h"
#include "ui/reading.h"
#include "ui/shell_test.h"

namespace ui {

namespace {
std::string p(const std::string& s) { return "<p class=\"lrnP\">" + s + "</p>"; }
std::string muted(const std::string& s) { return "<p class=\"lrnP lrnMuted\">" + s + "</p>"; }
std::string num(double v, int digits) { return fmt::precision(v, digits); }
std::string m(double metres) { return num(metres, 3) + " m"; }
std::string mrad(double rad) { return num(rad * 1e3, 3) + " mrad"; }

std::vector<CoLearnSection> build() {
    using namespace collider;
    std::vector<CoLearnSection> v;
    v.push_back({"big", "🔎 What am I looking at?",
        p("One collision of an electron and a positron, worked out by the laws of particle physics at lowest order, inside a model detector drawn to scale. "
          "The two beams meet head on in the middle, so their whole energy (√s, set in Controls › Beams) is free to turn into new particles. Each line is one "
          "particle leaving the collision point; the bars are energy it left in a calorimeter.") +
        p("Every number the lab uses is measured: the masses, lifetimes and decay fractions of PDG 2025 (the Particle Data Group's Review of Particle Physics), "
          "and the constants of CODATA 2022. Click a line to read its particle's numbers on the card.")});
    v.push_back({"layers", "🧅 How the detector's layers tell particles apart",
        p("A real detector is built like an onion, and each kind of particle stops in its own layer. The lab's layers are cylinders round the beam:") +
        p("<b>Tracker</b> (silicon, out to " + m(kTracker.r) + "): charged particles leave a dotted trail of hits, so their paths are seen. Neutral particles leave nothing here.") +
        p("<b>Electromagnetic calorimeter</b> (from " + m(kEcalIn.r) + "): electrons, positrons and photons stop here and give up all their energy. "
          "A photon is an ECAL deposit with no track pointing to it; an electron is a deposit with a track.") +
        p("<b>Hadron calorimeter</b> (from " + m(kHcalIn.r) + "): pions, kaons and protons pass the ECAL and stop here.") +
        p("<b>Muon chambers</b> (out to " + m(kMuonOut.r) + "): muons are about 200 times heavier than electrons and do not feel the strong force, so they pass through "
          "everything and are the only charged particles seen out here.") +
        p("<b>Neutrinos</b> pass through the whole detector untouched. They are found by what is missing: the beams carry no momentum across the beam axis, "
          "so the momenta of everything seen should add up to zero across it. When they do not, the shortfall is the <b>missing pT</b> (the pink arrow), "
          "carried off by neutrinos. Turn on Invisible neutrino paths to see where they went (a teaching aid: no detector can see them).")});
    const double mu = mass(kMuon);
    const double pt = 1.0, B = 2.0;
    v.push_back({"curve", "🧲 Why the tracks curve",
        p("The detector sits in a magnetic field along the beam (Controls › Magnetic field). A moving charge in a magnetic field is pushed sideways, so its "
          "path bends into a circle seen along the beam (a helix in 3D). The radius is R = pT / (0.2998 |q| B): R in metres, pT (the momentum across the beam) "
          "in GeV/c, B in tesla. A particle with pT = " + num(pt, 2) + " GeV/c in " + num(B, 2) + " T circles with R = " + m(helixRadius(pt, 1, B)) + ".") +
        p("<b>Positive and negative</b> charges bend opposite ways: that is how the detector tells μ⁺ from μ⁻. <b>Fast and slow</b>: a fast particle has "
          "a large momentum and a nearly straight track; a slow one curls tightly and may never leave the tracker. Measuring the curvature is how the "
          "momentum is measured. Halve the field and every radius doubles; at 0 T the tracks are straight.")});
    const double tauMu = cTau(kMuon), gZ = 0.5 * mass(kZ) / mu;
    const double bgZ = std::sqrt(gZ * gZ - 1.0);
    v.push_back({"relativity", "⏱ Seeing relativity live",
        p("An unstable particle lives, on average, its mean life τ in its own frame. Moving fast, its clock runs slow by the Lorentz factor γ, so in the "
          "lab it flies on average βγcτ before it decays. The lab draws each decay where this law puts it.") +
        p("A muon has cτ = " + m(tauMu) + ". A muon from a Z (√s = " + num(mass(kZ), 6) + " GeV, so each muon carries half of it) has γ = " + num(gZ, 4) +
          " and flies on average " + num(bgZ * tauMu / 1000.0, 3) + " km: it leaves the detector long before it decays. Lower the energy and the same "
          "particles decay sooner; the card's \"Mean flight βγcτ\" and \"This one flew\" show it for the clicked particle. The K⁰S at the φ(1020) "
          "(cτ = " + num(cTau(kKS) * 100.0, 3) + " cm) is short-lived enough that its two pions visibly start away from the collision point.")});
    double isrDrop = 0;
    {
        const double M = mass(kZ);
        const double b = sigmaProcessNb(Process::MuMu, M);
        if (b > 0) isrDrop = 1.0 - sigmaProcessIsrNb(Process::MuMu, M) / b;
    }
    v.push_back({"discovery", "🌀 How Discovery Mode finds hidden particles",
        p("A short-lived particle such as the Z or the J/ψ lives far too briefly to leave a track. It shows up as a <b>resonance</b>: when the collision "
          "energy matches its mass it is made far more often, so the rate of collisions rises into a peak. Its shape is a <b>Breit-Wigner</b> curve: its "
          "centre is the particle's mass M, its full width at half height is its total width Γ, and Γ = ħ/τ. A wide peak means a short life.") +
        p("<b>Energy scan</b> steps √s across the peak and counts events at each energy; the counts follow Poisson statistics, so each point has an error "
          "bar √N. <b>Invariant-mass histogram</b> does the opposite: it keeps √s fixed and works out the mass of the two most energetic particles seen in "
          "each event, so the decay products of a particle pile up at its mass.") +
        p("<b>Why real detectors broaden narrow peaks.</b> No detector measures energy perfectly. Measured resolution smears every particle's momentum or "
          "energy by a few per cent, so a peak narrower than the detector's resolution (the J/ψ is " + num(find(kJpsi)->width * 1e6, 3) + " keV wide) comes out "
          "as wide as the resolution, never as narrow as nature made it.") +
        p("<b>The radiative tail (initial-state radiation, ISR).</b> Before they collide, the electron or positron may shine off a photon, so they meet with "
          "less energy than the beams have. Above the mass, they can fall back onto the peak (\"radiative return\"), which gives the curve a tail on the "
          "high-energy side; on the peak itself some collisions are pushed off it, so the peak drops. At the Z, the lab's radiator lowers the μ⁺μ⁻ peak by " +
          num(100 * isrDrop, 3) + " % (PDG 2025 says the effect is about 25 %). Switch on Initial-state radiation (ISR) in an energy scan to see both.")});
    const std::vector<Radiator>& rads = radiators();
    std::string cher;
    if (!rads.empty()) {
        const double n = rads.front().n, pp = 10.0;
        const double tPi = cherenkovAngle(pp, mass(kPiPlus), n), tK = cherenkovAngle(pp, mass(kKPlus), n);
        cher = p("<b>An example</b> in " + std::string(rads.front().name) + " (n = " + num(n, 5) + ") at " + num(pp, 2) + " GeV/c: a pion shines at " + mrad(tPi) +
                 ", a kaon at " + mrad(tK) + ", and a proton (threshold " + num(cherenkovThreshold(mass(kProton), n), 3) + " GeV/c) not at all.");
    }
    v.push_back({"cherenkov", "💍 Cherenkov rings: telling particles of the same momentum apart",
        p("Two particles with the same charge and momentum curve exactly the same way in the field, so the tracker cannot tell a pion from a kaon. Their "
          "speeds differ, though: the heavier one is slower. In a clear material light travels slower than c (c/n, n the refractive index), and a charged "
          "particle faster than that emits <b>Cherenkov light</b>, a cone at the angle cos θ = 1/(nβ) (PDG 2025, Review 34). A ring-imaging Cherenkov "
          "detector (RICH) catches the cone as a ring: the faster particle makes the wider ring.") +
        p("Below the speed c/n there is no light at all: the <b>threshold</b> momentum is m/√(n² − 1). The amount of light grows as sin²θ. "
          "Click a charged track: the card shows its ring, with dashed rings for an electron, muon, pion, kaon and proton of the same momentum, and the "
          "radiator can be changed (gas, liquid or fused silica, with the refractive indices given in PDG 2025, Review 35).") + cher});
    v.push_back({"limits", "⚠️ What this model leaves out",
        p("<b>Lowest order.</b> No radiation from the final particles, no running of the coupling α, no Bhabha scattering, W pairs, Higgs bosons, quark jets or hadronisation. "
          "Resonances have a fixed width.") +
        p("<b>ISR</b> (energy scans only, when switched on): the leading-logarithm radiator to first order (Kuraev and Fadin 1985, as written by Benayoun "
          "et al. 1999), with the photon taking at most 75 % of one beam's energy (37.5 % of √s, so √s′ ≥ √s / 2). No second-order terms, no radiated electron pairs, no beam-energy spread.") +
        p("<b>An ideal detector.</b> No energy loss, scattering or showers, a uniform field, every calorimeter stopping its particles at its inner surface. "
          "Measured resolution in Discovery Mode is a simple Gaussian smearing model, not a full detector simulation.") +
        p("<b>Ideal Cherenkov rings.</b> One fixed refractive index per radiator (real ones change with the light's colour), a perfectly thin ring (no "
          "scattering of the particle, no counting of single photons), the particle's ring drawn at its exact angle.") +
        muted("The sources are listed with their addresses in About › Where the facts come from.")});
    return v;
}
}  // namespace

std::vector<CoLearnSection> colliderLearnSections() {
    static const std::vector<CoLearnSection> v = build();   // the numbers do not change while the app runs (the ISR sum is worked out once)
    return v;
}

void colliderLearnWindow(AppState& app) {
    if (app.coLearn != 1) return;
    auditNote("colearn open=1 sections=" + std::to_string(colliderLearnSections().size()));
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->WorkSize.x * 0.6f, 44 * ImGui::GetFontSize()), vp->WorkSize.y * 0.85f), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.4f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (pageBegin("What am I looking at?###colearn", &open)) {
        if (app.coLearnJump == "top") { ImGui::SetScrollY(0); app.coLearnJump.clear(); }
        if (const char* sc = std::getenv("PL_LEARN_SCROLL")) ImGui::SetScrollY(float(std::atof(sc)));   // for automatic checks
        ImGui::PushTextWrapPos(0);
        const auto secs = colliderLearnSections();
        for (std::size_t i = 0; i < secs.size(); i++) {
            if (i) { ImGui::Spacing(); ImGui::Separator(); }
            richHeading(secs[i].title);
            htmlView(secs[i].html);
        }
        ImGui::PopTextWrapPos();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape) && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) open = false;
    }
    pageEnd();
    if (!open) app.coLearn = 0;
}

}  // namespace ui
