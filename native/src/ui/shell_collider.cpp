// 0.104.0: the Collider Lab's shell: its chip, its Controls panel (the beams' energy, the field, the process, the layers, the model's limits),
// its readout card (the event and the clicked particle) and its bottom bar (Collide, 3D / End-on, Reset view). Every number shown is the physics
// module's (collider/ee_sim.h, detector.h, pdg.h); this file only formats them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "collider/cherenkov.h"
#include "collider/detector.h"
#include "collider/ee_sim.h"
#include "collider/lab.h"
#include "collider/pdg.h"
#include "collider/ww.h"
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

// 0.106.0: a dashed circle (the reference rings of the RICH diagram)
void dashedCircle(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float thick) {
    const int n = std::max(24, static_cast<int>(r * 0.6f)) & ~1;
    for (int i = 0; i < n; i += 2) {
        const float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(n), a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(n);
        dl->PathArcTo(c, r, a0, a1, 6);
        dl->PathStroke(col, 0, thick);
    }
}

const char* hypName(int id) {
    switch (std::abs(id)) {
    case collider::kElectron: return "e";
    case collider::kMuon: return "μ";
    case collider::kPiPlus: return "π";
    case collider::kKPlus: return "K";
    case collider::kProton: return "p";
    default: return "?";
    }
}

// 0.106.0: the Cherenkov light of a charged track in the chosen RICH radiator, with its ring beside the rings of e, mu, pi, K, p of the same
// momentum (collider/cherenkov.h; PDG 2025 Reviews 34 and 35). The ring's radius is drawn in proportion to the angle theta_c (a focusing
// mirror images a cone of angle theta as a ring of radius f theta); the faint outer circle is the largest angle, acos(1/n).
void richSection(AppState& app, Panel& p, const collider::Track& t, bool clicked) {
    collider::Settings& s = app.collider;
    const std::vector<collider::Radiator>& rads = collider::radiators();
    pHeading(p, "Cherenkov light (RICH)");
    std::vector<std::string> labels, names;
    for (const collider::Radiator& rd : rads) { labels.push_back(rd.name); names.push_back(std::string("collider.rich.") + rd.key); }
    int cur = std::clamp(s.radiator, 0, static_cast<int>(rads.size()) - 1);
    if (pSegmented(p, "collider.rich", labels, &cur, &names)) s.radiator = cur;
    const collider::Radiator& rd = rads[static_cast<std::size_t>(cur)];
    const double n = rd.n, pm = t.p0.p(), m = collider::mass(t.id);
    pStat(p, "Radiator", std::string(rd.name) + ", n = " + sig(n, 5) + " (PDG 2025)");
    pStat(p, clicked ? "Clicked particle" : "Fastest charged particle", particleText(t.id) + " at " + energyText(pm) + "/c");
    static collider::RichCache cache;                                        // 0.125.0: made again only when the track, its momentum or the radiator change
    const collider::RichReadout& ro = cache.get(rd, pm, m, t.gen, t.id);
    const double th = ro.theta, thr = ro.threshold;
    if (th > 0) {
        pStat(p, "Cherenkov angle θc", sig(th * 1e3, 4) + " mrad  ·  " + sig(th * 180.0 / collider::kPi, 4) + "°  (cos θc = 1/(nβ))");
        pStat(p, "Light", sig(100.0 * ro.yieldRel, 3) + " % of the most it can give (sin²θc / sin²θmax)");
    } else {
        pStat(p, "Cherenkov angle θc", "none: below threshold");
        pStat(p, "Threshold", "p > " + energyText(thr) + "/c (v > c/n)");
    }
    // the ring diagram. 0.106.1: the caption has its own row above the box, the box is at most 200 px, and every
    // ring label is kept inside the box (at 1280x800 the labels ran past the card's right edge and the caption crossed the outer circle).
    const double thMax = ro.thetaMax;
    pCaption(p, "Ring radius ∝ θc. Outer circle: θmax = " + sig(thMax * 1e3, 3) + " mrad.");
    const float side = std::min(p.w, 200.0f);
    const ImVec2 o = here(p);
    const ImVec2 c(o.x + p.w * 0.5f, o.y + side * 0.5f);
    const float R = side * 0.5f - 10.0f;
    p.dl->AddRectFilled(ImVec2(o.x, o.y), ImVec2(o.x + p.w, o.y + side), cFace(0.35f), 6.0f);
    p.dl->AddCircle(c, R, cHair(), 96, 1.0f);
    p.dl->AddLine(ImVec2(c.x - 3, c.y), ImVec2(c.x + 3, c.y), cMuted());
    p.dl->AddLine(ImVec2(c.x, c.y - 3), ImVec2(c.x, c.y + 3), cMuted());
    const std::vector<collider::Hypothesis>& hyp = ro.hyp;
    std::string dark;
    const float lh = lineH(Type::Caption);
    for (std::size_t i = 0; i < hyp.size(); i++) {
        const collider::Hypothesis& h = hyp[i];
        if (!h.emits) { dark += (dark.empty() ? "" : ", ") + std::string(hypName(h.id)); continue; }
        const float r = static_cast<float>(h.theta / thMax) * R;
        dashedCircle(p.dl, c, r, cMuted(0.8f), 1.0f);
        const float a = -0.35f - 0.42f * static_cast<float>(i);                 // each label at its own angle, so close rings stay readable
        const float tw = width(Type::Caption, false, hypName(h.id));
        const float lx = std::clamp(c.x + std::cos(a) * r + 3.0f, o.x + 4.0f, o.x + p.w - tw - 4.0f);
        const float ly = std::clamp(c.y + std::sin(a) * r - lh * 0.5f, o.y + 2.0f, o.y + side - lh - 2.0f);
        text(p.dl, Type::Caption, false, ImVec2(lx, ly), cMuted(), hypName(h.id));
    }
    if (th > 0) p.dl->AddCircle(c, static_cast<float>(th / thMax) * R, cAccent(0.95f), 128, 2.5f);
    // 0.118.0: the colours. n(lambda): the photons spread between the 400 nm (blue) and 700 nm (red) rings; 48 photons drawn from the Frank-Tamm
    // spectrum, each at its own wavelength's angle and a random azimuth (the same photons each frame: seeded by the track)
    const bool chroma = ro.chroma;
    if (chroma) {
        const auto lamCol = [](double l, float a) {                         // a drawing choice: the visible band from blue to red
            const float f = static_cast<float>(std::clamp((l - collider::kLambdaMin) / (collider::kLambdaMax - collider::kLambdaMin), 0.0, 1.0));
            const float r = std::clamp(2.0f * f - 0.6f, 0.0f, 1.0f), g = std::clamp(1.0f - std::fabs(2.0f * f - 1.0f) * 1.2f, 0.0f, 1.0f), b = std::clamp(1.0f - 2.0f * f, 0.0f, 1.0f);
            return IM_COL32(static_cast<int>(40 + 215 * r), static_cast<int>(40 + 215 * g), static_cast<int>(40 + 215 * b), static_cast<int>(255 * a));
        };
        for (int e = 0; e < 2; e++) {
            const double l = e == 0 ? collider::kLambdaMin : collider::kLambdaMax, tl = e == 0 ? ro.th400 : ro.th700;
            if (tl > 0) p.dl->AddCircle(c, static_cast<float>(std::min(1.0, tl / thMax)) * R, lamCol(l, 0.9f), 128, 1.2f);
        }
        for (const collider::RichPhoton& ph : ro.photons) {                 // (48 photons from the Frank-Tamm spectrum, seeded by the track: collider/cherenkov.h)
            const float rad = static_cast<float>(std::min(1.0, ph.theta / thMax)) * R;
            p.dl->AddCircleFilled(ImVec2(c.x + std::cos(static_cast<float>(ph.azimuth)) * rad, c.y + std::sin(static_cast<float>(ph.azimuth)) * rad), 2.2f, lamCol(ph.lambda, 0.95f), 8);
        }
    }
    p.y += side + 6.0f;
    if (th > 0) {
        const double perCm = ro.perM / 100;
        pStat(p, "Photons, 400-700 nm", sig(perCm, 3) + " per cm (Frank-Tamm, PDG 2025 Eq. (34.44))");
        if (chroma) pStat(p, "θc from 400 to 700 nm", sig(ro.th400 * 1e3, 4) + " to " + sig(ro.th700 * 1e3, 4) +
                                                       " mrad (n " + sig(ro.n400, 5) + " to " + sig(ro.n700, 5) + ", " + rd.dispersionSource + ")");
    }
    pCaption(p, std::string("Solid: this particle's ring. Dashed: e, μ, π, K, p of the same momentum.") + (dark.empty() ? "" : " No light at this momentum: " + dark + ".") +
                " Same track, different mass, different ring." + (chroma ? " Coloured dots: photons by wavelength; coloured circles: 400 and 700 nm." : rd.sellmeierTerms == 0 ? " This radiator: one n for every colour (no published fit saved)." : "") +
                " No scattering in the radiator.");
    char b[260];
    std::snprintf(b, sizeof b, "corich track=%d clicked=%d id=%d rad=%s n=%.9g p=%.12g theta=%.12g yield=%.9g thr=%.12g", t.gen, clicked ? 1 : 0, t.id, rd.key, n, pm, th,
                  ro.yieldRel, thr);
    auditNote(b);
}

}  // namespace

ChipInfo colliderChip(const AppState& app) {
    ChipInfo c;
    c.title = "Collider  ·  e⁺e⁻ at " + energyText(app.collider.sqrtS);
    c.sub = app.collider.realistic ? "A calculated model: lowest order, PDG 2025 data, a modelled detector" : "A calculated model: lowest order, PDG 2025 data, an ideal detector";   // (short: the five lab tabs fit beside it at 1280 points)
    c.play = false;
    auditNote("cochip " + c.title);
    return c;
}

std::string colliderSubject(const AppState& app) { return "e⁺e⁻ at " + energyText(app.collider.sqrtS); }

void colliderCard(AppState& app, Panel& p) {
    stateUpToDate(app);
    const collider::Settings& s = app.collider;
    collider::State& st = app.colliderState;
    const collider::Reco& r = st.reco;
    const double now=collider::shownTime(st,s.showNeutrinos);
    if (st.selTrack>=0) {
        const auto& t=r.tracks[std::size_t(st.selTrack)];
        if (now<t.t0 || (!s.showNeutrinos && collider::kind(t.id)==collider::Kind::Neutrino)) st.selTrack=-1;
    }
    if (st.selDeposit>=0) {
        const auto& d=r.deposits[std::size_t(st.selDeposit)];
        if (now<d.t || (d.layer==collider::Layer::Ecal?!s.ecal:!s.hcal)) st.selDeposit=-1;
    }
    pStat(p, "Collision energy √s", energyText(s.sqrtS) + "  ·  each beam " + energyText(s.sqrtS / 2));
    pStat(p, "Magnetic field", sig(s.B, 3) + " T along the beam" + (s.realistic ? " inside the coil, " + sig(collider::yokeField(s.B), 3) + " T in the iron yoke" : std::string()));
    if (!st.event.ok) {
        if (s.process==collider::Process::WW) pCaption(p,"The W-pair model covers 140 to 250 GeV.",false);
        else pCaption(p, std::string("No event: ") + collider::processName(s.process) + " is closed at this energy (below its threshold, or off the resonance's peak).", false);
        auditNote("coevent ok=0");
        return;
    }
    pStat(p, "Process", collider::channelName(st.event.channel));
    if (st.event.channel == collider::Channel::WW && st.event.wMode[0] >= 0 && st.event.wMode[1] >= 0) {   // 0.129.0: the four-fermion event
        const auto wText = [&](int w) {
            const int m = st.event.wMode[w];
            if (m == 3) {
                static const char* const kQ[6] = {"", "d", "u", "s", "c", "b"};
                const auto q = [](int id) { const int a = std::abs(id); return std::string(a >= 1 && a <= 5 ? kQ[a] : "?") + (id < 0 ? "\xCC\x84" : ""); };   // (U+0304, as in "q q̄")
                return q(st.event.wQuarks[w][0]) + " " + q(st.event.wQuarks[w][1]) + " quarks (two jets)";
            }
            const int lep = m == 0 ? collider::kElectron : (m == 1 ? collider::kMuon : collider::kTau);
            return w == 0 ? particleText(-lep) + " + neutrino" : particleText(lep) + " + antineutrino";
        };
        pStat(p, "Final state", collider::wwFinalName(static_cast<collider::WMode>(st.event.wMode[0]), static_cast<collider::WMode>(st.event.wMode[1])));
        pStat(p, "W⁺ decayed to", wText(0) + ", mass " + energyText(st.event.wMass[0]) + "/c²");
        pStat(p, "W⁻ decayed to", wText(1) + ", mass " + energyText(st.event.wMass[1]) + "/c²");
    }
    pStat(p, "Visible energy", energyText(r.visibleE) + " of " + energyText(s.sqrtS));
    pStat(p, "Missing pT", r.met > 1e-9 ? energyText(r.met) + "/c (transverse imbalance)" : std::string("none"));
    if (r.pairA >= 0) pStat(p, "Invariant mass", energyText(r.pairMass) + "/c² of the two most energetic visible particles");
    const int sel = st.selTrack;
    if (sel >= 0 && sel < static_cast<int>(r.tracks.size())) {
        const collider::Track& t = r.tracks[static_cast<std::size_t>(sel)];
        const double m = collider::mass(t.id), pm = t.p0.p();
        pHeading(p, "Clicked particle");
        pStat(p, "Particle", particleText(t.id));
        const auto swatch=collider::particleColor(t.id,look().c);
        const auto at=here(p);
        pStat(p,"Track colour"," ");
        p.dl->AddCircleFilled({at.x+p.w-px(Type::Body),at.y+px(Type::Body)*.5f},px(Type::Body)*.32f,ImGui::ColorConvertFloat4ToU32({swatch.r,swatch.g,swatch.b,1.f}));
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
            // 0.106.2: an undecayed one says where it really ended (until 0.106.1 always "it left the detector first", also for one stopped in a calorimeter)
            if (t.end_ == collider::End::Decay) pStat(p, "This one flew", lengthText(t.decayLength) + " and decayed");
            else pStat(p, "This one flew", lengthText(t.length) + " of its drawn " + lengthText(t.decayLength) + " (it " + collider::endName(t.end_) + " first)");
        }
        pStat(p, "Ended", collider::endName(t.end_));
        if (t.stepped && (t.eDep > 0 || t.eLost > 0))                     // 0.118.0: the realistic detector's energy account
            pStat(p, "Energy left", energyText(t.eDep) + " in the calorimeters, " + energyText(t.eLost) + " in uninstrumented material or out of the back");
        if (t.material) pCaption(p, "Made in the detector's material (a bremsstrahlung photon or a photon conversion's electron), not in the collision.");
        if (t.charge != 0) richSection(app, p, t, true);
        else pCaption(p, "Neutral: no Cherenkov light (only charged particles make it).");
    } else if (st.selDeposit >= 0 && st.selDeposit < static_cast<int>(r.deposits.size())) {
        const collider::Deposit& d = r.deposits[static_cast<std::size_t>(st.selDeposit)];
        pHeading(p, "Clicked deposit");
        pStat(p, "Layer", collider::layerName(d.layer));
        pStat(p, "Energy", energyText(d.E));
        pCaption(p,d.len>0 ? "Slice width grows logarithmically with deposited energy. Side marks the slice axis." : "Tower height grows logarithmically with deposited energy.");
        if (d.track >= 0) pStat(p, "From", particleText(r.tracks[static_cast<std::size_t>(d.track)].id));
    } else pCaption(p, "Click a track or a deposit to read its numbers.");
    if (sel < 0 || sel >= static_cast<int>(r.tracks.size())) {                // nothing clicked: the ring of the fastest charged track
        int best = -1;
        for (int i = 0; i < static_cast<int>(r.tracks.size()); i++)
            if (r.tracks[static_cast<std::size_t>(i)].charge != 0 && r.tracks[static_cast<std::size_t>(i)].final_ && (best < 0 || r.tracks[static_cast<std::size_t>(i)].p0.p() > r.tracks[static_cast<std::size_t>(best)].p0.p())) best = i;
        if (best >= 0) richSection(app, p, r.tracks[static_cast<std::size_t>(best)], false);
    }
    char b[300];
    std::snprintf(b, sizeof b, "coevent ok=1 channel=%d tracks=%zu deposits=%zu vis=%.9g met=%.9g pair=%.9g sel=%d dep=%d r0=%.12g px0=%.12g", static_cast<int>(st.event.channel), r.tracks.size(), r.deposits.size(),
                  r.visibleE, r.met, r.pairMass, st.selTrack, st.selDeposit, r.tracks.empty() ? 0.0 : r.tracks[0].radius, r.tracks.empty() ? 0.0 : r.tracks[0].p0.px);
    auditNote(b);
}

void colliderPanes(AppState& app,double dpi,const Metrics& m) {
    using collider::View;
    auto& s=app.collider;
    auto panes=collider::layout(s,app.coFreeX,app.coFreeY,app.coFreeW,app.coFreeH);
    auto* dl=ImGui::GetBackgroundDrawList();
    for (int i=0;i<panes.count;++i) {
        const auto& q=panes.p[i];
        const auto proj=q.camera(s);
        const float x=float(q.x*dpi),y=float(q.y*dpi),w=float(q.w*dpi),h=float(q.h*dpi);
        const bool xy=q.view==View::XY,space=q.view==View::Space;
        const char* name=xy?"End-on  ·  XY":space?"3D":"Side  ·  RZ";
        std::string id=xy?"xy":space?"space":"rz";
        auditRect("co."+id,x,y,w,h);
        dl->PushClipRect({x,y},{x+w,y+h},true);
        dl->AddRect({x,y},{x+w,y+h},cMuted(.32f));
        text(dl,Type::Caption,true,{x+m.s12,y+m.s8},cText(),name);
        if (!space) {
            const float ox=float(proj.cx*dpi),oy=float(proj.cy*dpi);
            dl->AddLine({x,oy},{x+w,oy},cMuted(.22f));
            dl->AddLine({ox,y},{ox,y+h},cMuted(.22f));
            text(dl,Type::Caption,false,{x+w-m.s24,oy-m.s24},cMuted(),xy?"x":"z");
            text(dl,Type::Caption,false,{ox+m.s8,y+m.s8},cMuted(),xy?"y":"±R");
            const double unit=std::pow(10.,std::floor(std::log10(90./proj.scale)));
            const double length=unit*(5*unit*proj.scale<=90 ? 5 : 2*unit*proj.scale<=90 ? 2 : 1);
            const float left=x+m.s12,base=y+h-m.s12,right=left+float(length*proj.scale*dpi);
            dl->AddLine({left,base},{right,base},cText(),1.5f);
            for (float tick:{left,right}) dl->AddLine({tick,base-4},{tick,base+2},cText());
            text(dl,Type::Caption,false,{left,base-m.s24},cText(),lengthText(length));
        }
        dl->PopClipRect();
        const float bw=width(Type::Caption,false,"Reset")+m.s24;
        Rect box{x+w-bw-m.s4,y+m.s4,bw,double(m.control)};
        Panel p;
        if (beginPanel(("##coReset"+id).c_str(),box,p,Shape::Pill,false)) {
            if (button(("collider.reset."+id).c_str(),p.origin,{bw,float(m.control)},"Reset",Face::Quiet)) collider::resetView(s,q.view);
            if (ImGui::IsItemHovered()) ui::SetTooltip("%s",space?"Fit 3D. Drag to rotate, right or middle drag to pan. Wheel to zoom.":"Fit this pane. Drag to pan, wheel to zoom, double-click a track to focus.");
            endPanel(p);
        }
    }
}

Rect colliderBar(AppState& app, const app::shell::Frame& fr, const Metrics& m) {
    collider::Settings& s = app.collider;
    const double W = fr.window.w, H = fr.window.h;
    const bool narrow=fr.freeW<m.em(42);
    const auto widthOf = [&](const std::string& t) { return sh::width(Type::Body, false, t) + 2.0 * (narrow ? m.s4 : m.s12); };
    const char* collideName = "Collide";
    const char* replayName = "Replay";                                   // 0.108.0
    const char* burstName = "Burst";
    const char* discName = "Discovery";
    const char* labels[]={"Split","XY","RZ","3D"};
    const char* keys[]={"split","endon","side","3d"};
    const char* resetName = narrow ? "Fit" : "Reset all";
    const double cw = widthOf(collideName), pw = widthOf(replayName), bw = widthOf(burstName), dw = widthOf(discName), ew = widthOf("Split")+widthOf("XY")+widthOf("RZ")+widthOf("3D"), rw = widthOf(resetName);
    const double total = 2.0 * m.s8 + cw + m.s8 + pw + m.s8 + bw + m.s8 + dw + m.s12 + ew + m.s8 + rw;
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
        if (button("collider.bar.replay", ImVec2(bx, by), ImVec2(static_cast<float>(pw), ch), replayName, Face::Secondary)) collider::replay(app.colliderState);
        if (ImGui::IsItemHovered()) ui::SetTooltip("Play this collision again, slowed down: each particle at its true speed");
        bx += static_cast<float>(pw + m.s8);
        if (button("collider.bar.burst", ImVec2(bx, by), ImVec2(static_cast<float>(bw), ch), burstName, Face::Secondary)) ui::colliderDiscoveryFireBurst(app);
        if (ImGui::IsItemHovered()) ui::SetTooltip("Fire a batch of collisions into the live Discovery sample");
        bx += static_cast<float>(bw + m.s8);
        if (toolToggle("collider.bar.discovery", ImVec2(bx, by), ImVec2(static_cast<float>(dw), ch), discName, ui::colliderDiscoveryOpen())) ui::colliderDiscoveryToggle();
        if (ImGui::IsItemHovered()) ui::SetTooltip("Open or close Discovery Mode (invariant-mass histogram and energy scan)");
        bx += static_cast<float>(dw + m.s12);
        for (int j=0;j<4;++j) {
            const float tw=float(widthOf(labels[j]));
            if (toolToggle((std::string("collider.bar.")+keys[j]).c_str(),{bx,by},{tw,ch},labels[j],int(s.view)==j)) {
                s.view=static_cast<collider::View>(j); s.endOn=j==1;
            }
            if (ImGui::IsItemHovered()) ui::SetTooltip("%s",j==0?"Restore all three views when space permits":j==1?"Maximize End-on (XY)":j==2?"Maximize Side (signed radius against z)":"Maximize the perspective view");
            bx+=tw;
        }
        bx+=m.s8;
        if (button("collider.bar.reset", ImVec2(bx, by), ImVec2(static_cast<float>(rw), ch), resetName, Face::Quiet)) collider::resetView(s,collider::View::Split);
        if (ImGui::IsItemHovered()) ui::SetTooltip("Fit all three cameras (R or Home)");
        endPanel(p);
    }
    char b[340];
    std::snprintf(b, sizeof b, "collider sqrts=%.9g b=%.6g process=%d view=%s yaw=%.6f pitch=%.6f zoom=%.6g seed=%llu tracker=%d ecal=%d hcal=%d muon=%d neutrinos=%d met=%d material=%d", s.sqrtS, s.B, static_cast<int>(s.process),
                  keys[int(s.view)], s.yaw, s.pitch, s.zoom, static_cast<unsigned long long>(s.seed), s.tracker ? 1 : 0, s.ecal ? 1 : 0, s.hcal ? 1 : 0, s.muon ? 1 : 0, s.showNeutrinos ? 1 : 0, s.showMet ? 1 : 0,
                  s.realistic ? 1 : 0);
    auditNote(b);
    {   const collider::State& st = app.colliderState;                    // 0.108.0: the flight's clock (checks)
        char f[200];
        const double T = collider::shownTime(st, s.showNeutrinos);
        std::snprintf(f, sizeof f, "coflight flying=%d wall=%.6f t=%.9g tend=%.9g scrub=%.9g", st.flying ? 1 : 0, st.flightWall, std::isinf(T) ? -1.0 : T, st.reco.tEnd, st.scrubT);
        auditNote(f); }
    return r;
}

void colliderControls(AppState& app, Panel& p, const SectionFn& section) {
    collider::Settings& s = app.collider;
    if (pButton(p, "collider.guide", "What am I looking at?")) { app.coLearn = 1; app.coLearnJump = "top"; }   // 0.106.0: the guide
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
        if (s.realistic)
            pCaption(p, "Along the beam inside the solenoid's coil (radius 3 m). The iron return yoke outside carries the coil's flux back: there the field is "
                        "B × (3 m)² / ((5.5 m)² − (3.2 m)²) = " + sig(collider::yokeField(s.B), 3) + " T, the other way, so a muon bends back in the muon chambers. "
                        "None between them, and none in the end caps (left out). A charged particle circles with radius R = pT / (0.2998 |q| B) (R in m, pT in GeV/c, B in tesla).");
        else
            pCaption(p, "Ideal detector: along the beam, the same everywhere. A charged particle circles with radius R = pT / (0.2998 |q| B) (R in m, pT in GeV/c, B in tesla). "
                        "Change it and the same event curves again at once; at 0 T the tracks are straight.");
    }
    if (section("process", "Process", true)) {
        for (int i = 0; i < static_cast<int>(collider::Process::Count); i++) {
            const collider::Process pr = static_cast<collider::Process>(i);
            const std::string id = std::string("collider.process.") + std::to_string(i);
            if (pRow(p, id.c_str(), collider::processName(pr), s.process == pr)) collider::setProcess(s, pr);
        }
        if (s.process == collider::Process::WW)
            pCaption(p, "e⁺e⁻ → W⁺W⁻ at lowest order: the νₑ exchange and the photon and Z in the s channel. Each alone grows without limit with energy; "
                        "their sum does not (the gauge cancellation). The W masses follow a Breit-Wigner (the CC03 diagrams), so the cross section starts below 2 M_W. "
                        "Each W decays by PDG 2025's fractions, its quarks by the CKM matrix, with the V−A angles. Left out: radiation from the beams in the event, "
                        "single-W and Z-pair diagrams with the same four fermions, and QCD between the two W's jets. Open from 140 to 250 GeV in the lab.");
        if (s.process == collider::Process::PhiKaons) pCaption(p, "At the φ(1020)'s mass. The K⁰S flies a few centimetres before it decays: its two pions start away from the collision point.");
        // the cross sections at this energy (the natural mix picks among them in proportion)
        pHeading(p, "Cross sections here");
        int shown = 0, far = 0;
        static collider::SigmaCache sigmas;                                  // 0.126.0: made again only when the energy changes
        const auto& sg = sigmas.at(s.sqrtS);
        for (int i = 0; i < static_cast<int>(collider::Channel::Count); i++) {
            const double x = sg[static_cast<std::size_t>(i)];
            if (x <= 0 || x * collider::kGeV2mb * 1e12 < 1e-3) continue;      // below 0.001 fb: not listed
            if (collider::farOffPeak(static_cast<collider::Channel>(i), s.sqrtS)) { far++; continue; }   // 0.107.1: a fixed-width tail this far out is not physics
            pStat(p, collider::channelName(static_cast<collider::Channel>(i)), xsText(x));
            shown++;
        }
        if (!shown) pCaption(p, "None of the lab's processes is open at this energy.");
        if (far) pCaption(p, "Resonances more than 10 % of their mass away from this energy are not listed: so far from the peak a fixed-width Breit-Wigner is no longer a real cross section.");
        if (s.process == collider::Process::Natural)
            pCaption(p, "Natural mix: these modelled processes, in proportion. At the Z most events are quark jets (about 70 %) or invisible neutrino pairs (about 20 %); away from it Bhabha scattering leads.");
        pCaption(p, "e⁺e⁻ → γγ and Bhabha scattering are counted for particles more than 18° from the beams (|cos θ| < 0.95).");
    }
    if (section("layers", "Detector layers & visibility", true)) {
        if (pRow(p, "collider.detector.material", "Detector material (energy loss, scattering, showers)", s.realistic)) s.realistic = !s.realistic;   // 0.118.0
        if (pRow(p, "collider.show.neutrinos", "Invisible neutrino paths", s.showNeutrinos)) s.showNeutrinos = !s.showNeutrinos;
        if (pRow(p, "collider.show.met", "Missing pT arrow", s.showMet)) s.showMet = !s.showMet;
        if (pRow(p, "collider.layer.tracker", "Tracker (silicon layers)", s.tracker)) s.tracker = !s.tracker;
        if (pRow(p, "collider.layer.ecal", "Electromagnetic calorimeter", s.ecal)) s.ecal = !s.ecal;
        if (pRow(p, "collider.layer.hcal", "Hadron calorimeter", s.hcal)) s.hcal = !s.hcal;
        if (pRow(p, "collider.layer.muon", "Muon chambers", s.muon)) s.muon = !s.muon;
        pCaption(p, "Real neutrinos leave no track in a detector; turn on Invisible neutrino paths as a teaching aid. "
                    "Solid lines: charged particles. Dashed: neutral ones. Blocks: energy left in a calorimeter (with the material on: one block per slice of a shower or of a track's path, wider for more). Pink arrow: missing pT.");
        pCaption(p, "Split shows one event in three views when space permits. XY looks along the beam. RZ plots radius signed by y against z, losing azimuth. Paths break at the seam. Drag to pan. In 3D drag to turn and right-drag to pan. Wheel or + − zoom. Double-click to focus. R fits all views.");
    }
    if (section("replay", "Collision replay", false)) {                      // 0.108.0: the flight's clock
        collider::State& st = app.colliderState;
        stateUpToDate(app);
        const double end = collider::flightEnd(st.reco, s.showNeutrinos);
        const double T = collider::shownTime(st, s.showNeutrinos);
        if (!st.event.ok || !(end > 0)) pStat(p, "Time since the collision", "no flight (nothing moves)");
        else if (std::isinf(T)) pStat(p, "Time since the collision", "the whole event (last particle at " + sig(end * 1e9, 4) + " ns)");
        else if (T < 0) pStat(p, "Time since the collision", "the beams are meeting");
        else pStat(p, "Time since the collision", sig(T * 1e9, 4) + " ns of " + sig(end * 1e9, 4) + " ns");
        if (st.event.ok && end > 0) {
            float u = std::isinf(T) ? 1.0f : static_cast<float>(std::max(0.0, T) / end);
            if (pSlider(p, "collider.time", &u, 0.0f, 1.0f)) { collider::endFlight(st); st.scrubT = static_cast<double>(u) * end; }
            if (st.scrubT >= 0 && pButton(p, "collider.time.whole", "Show the whole event")) st.scrubT = -1;
        }
        pCaption(p, "Collide and Replay play the collision slowed down: the lab clock from t = 0 to the last particle, every particle at its true speed v = (p / E) c. "
                    "The bunches before t = 0 are a sketch. After t = 0 each step of a path takes its own time (a particle slows as it loses energy in the material). "
                    "Settings › Motion: Reduce shows the whole event at once.");
    }
    if (section("rich", "Cherenkov radiator (RICH)", false)) {                   // 0.106.0
        for (int i = 0; i < static_cast<int>(collider::radiators().size()); i++) {
            const collider::Radiator& rd = collider::radiators()[static_cast<std::size_t>(i)];
            const std::string id = std::string("collider.radiator.") + rd.key;
            if (pRow(p, id.c_str(), std::string(rd.name) + "  ·  n = " + sig(rd.n, 5), s.radiator == i)) s.radiator = i;
        }
        pCaption(p, "The card shows the Cherenkov ring of the clicked charged track (or the fastest one) in this radiator. Refractive indices: PDG 2025, Review 35. "
                    "Silica aerogel is left out: the review gives only its range (about 1.003 to 1.26).");
        pCaption(p, "Colour: n depends on the wavelength. Fused silica (Malitson 1965) and liquid C₆F₁₄ (Chang et al. 2024) by their published Sellmeier fits, over 400-700 nm; "
                    "blue light leaves at a larger angle than red. C₅F₁₂ gas: no published fit saved, so one n for every colour.");
    }
    if (section("limits", "Model limits", false)) {
        pCaption(p, "Lowest order, with the running of α (the photon's vacuum polarisation: leptons at one loop, the hadronic part from PDG 2025 Review 10's input at the Z): "
                    "no radiation from the products. Radiation from the beams (ISR) only in Discovery Mode's energy scans, when switched on. The W-pair model covers 140 to 250 GeV. Higgs production is omitted.", false);
        pCaption(p, "The Z, the photon and their interference are exact at this order with the fermion's mass in every term (the vector part goes as β(3 − β²)/2, the axial part as β³), "
                    "with PDG 2025's mass and width, G_F and sin²θ_eff (Review 51).", false);
        pCaption(p, "In μ⁺μ⁻ the J/ψ and Υ(1S) are added to the photon's amplitude (vector-meson dominance, Actis et al. 2010): the cross section dips just below each peak and is raised just above it. "
                    "Their e⁺e⁻ peaks and φ(1020) → kaons are added without interference. The φ's kaon widths grow as the kaon momentum cubed (P wave); its other widths are held fixed.", false);
        pCaption(p, "Quark jets (u, d, s, c, b with three colours and the factor 1 + αs/π, PDG 2025 Review 9) are made by the lab's own simple fragmentation: "
                    "new quark pairs u:d:s = 1:1:0.3, each meson taking a share z of what is left with (1 − z), 0.35 GeV of transverse momentum per direction; "
                    "c and b are made as light quarks (no charmed or bottom hadrons), no gluon radiation, no baryons. Each event keeps energy, momentum and charge exactly. It is a sketch, not tuned to data.", false);
        pCaption(p, "Bhabha scattering: the s- and t-channel photons with α at each one's own q², and the Z in the s channel (its t-channel exchange is left out), for |cos θ| ≤ 0.95.", false);
        pCaption(p, "τ decays are unpolarised, and the τ⁺ and τ⁻ decay independently: no spin correlations between them. τ → π π⁰ ν follows the ρ(770)'s Breit-Wigner; "
                    "the lab makes the listed modes only (their fractions renormalised).", false);
        pCaption(p, "Decays use measured branching fractions, only those listed; τ and μ decays follow the V-A law, others even phase space. "
                    "Lifetimes are exact and every vertex conserves energy and momentum.", false);
        if (s.realistic)
            pCaption(p, "Detector material (PDG 2025 Atomic and Nuclear Properties): a beryllium beam pipe, silicon layers, a lead tungstate ECAL, iron for the HCAL and the return yoke (a real HCAL samples; here it is solid iron). "
                        "Mean energy loss by the Bethe equation (its density effect in the high-energy form only: up to 4 % high near minimum ionisation; electrons at minimum ionisation), "
                        "Highland's multiple scattering, bremsstrahlung and photon conversions in the thin layers (complete screening), electromagnetic showers by the Gamma profile of Review 34. "
                        "Hadron showers start after an exponential number of interaction lengths and then fall off as e^(−λ) along the axis: the lab's sketch, not a fitted profile. "
                        "No Landau fluctuations, no δ-rays, no muon bremsstrahlung, no field in the end caps.", false);
        else
            pCaption(p, "The ideal detector: no energy loss, no scattering, no showers, a uniform field. Every calorimeter takes a particle's whole energy at its inner surface.", false);
        pCaption(p, "Discovery Mode's Measured resolution option adds a Gaussian smearing model with illustrative numbers chosen by the lab (not measured data, not a Geant4 simulation).", false);
        pCaption(p, "Cherenkov rings: no multiple scattering in the radiator, no detector resolution. n(λ) from published Sellmeier fits for fused silica and C₆F₁₄; C₅F₁₂ one fixed n.", false);
        pCaption(p, "The flight: before t = 0 the beams' bunches are a sketch. From t = 0 each particle moves at v = (p / E) c; a daughter starts "
                    "when its parent decays. The calorimeter blocks' sizes are drawing choices.", false);
    }
}

void colliderSearch(AppState& app, const SearchAdd& add) {
    add("Collider", "Collide (a new event)", "cocollide", [&app] { collider::collide(app.collider, app.colliderState); });
    add("Collider", "Replay the collision", "coreplay", [&app] { collider::replay(app.colliderState); });   // 0.108.0
    add("Collider", "Discovery Mode (histogram & energy scan)", "codiscovery", [] { ui::colliderDiscoveryToggle(); });
    add("Collider", "Fire collision burst", "coburst", [&app] { ui::colliderDiscoveryFireBurst(app); });
    add("Guides", "What am I looking at? (Collider Lab)", "coguide:1", [&app] { app.coLearn = 1; app.coLearnJump = "top"; });   // 0.106.0
    int n = 0;
    const collider::EnergyPreset* ps = collider::energyPresets(n);
    for (int i = 0; i < n; i++) { const double e = ps[i].sqrtS; add("Beam energy", std::string(ps[i].name), std::string("coenergy:") + ps[i].key, [&app, e] { app.collider.sqrtS = e; if (app.collider.process == collider::Process::PhiKaons) app.collider.process = collider::Process::Natural; }); }
    for (int i = 0; i < static_cast<int>(collider::Process::Count); i++) {
        const collider::Process pr = static_cast<collider::Process>(i);
        add("Process", collider::processName(pr), "coprocess:" + std::to_string(i), [&app, pr] { collider::setProcess(app.collider, pr); });
    }
    add("View", "View: 3D", "coview:3d", [&app] { app.collider.view=collider::View::Space; app.collider.endOn=false; });
    add("View", "View: Split", "coview:split", [&app] { app.collider.view=collider::View::Split; app.collider.endOn=false; });
    add("View", "View: Side", "coview:side", [&app] { app.collider.view=collider::View::RZ; app.collider.endOn=false; });
    add("View", "View: end-on (along the beam)", "coview:endon", [&app] { app.collider.endOn = true; app.collider.view=collider::View::XY; });
    add("Field", "Magnetic field: off (straight tracks)", "cofield:0", [&app] { app.collider.B = 0; });
    add("Field", "Magnetic field: 2 T", "cofield:2", [&app] { app.collider.B = 2; });
}

}  // namespace ui::shellimpl
