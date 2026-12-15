// 0.104.0: see lab.h.
#include "collider/lab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "collider/cherenkov.h"
#include "collider/pdg.h"

namespace collider {

namespace {
const char* const kProcessKeys[static_cast<int>(Process::Count)] = {"natural", "mumu", "tautau", "gammagamma", "phi", "hadrons", "bhabha", "ww"};
bool number(const std::map<std::string, std::string>& in, const char* key, double& out) {
    const auto it = in.find(key);
    if (it == in.end() || it->second.empty()) return false;
    char* e = nullptr;
    const double v = std::strtod(it->second.c_str(), &e);
    if (!e || *e != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}
bool flag(const std::map<std::string, std::string>& in, const char* key, bool& out) {
    const auto it = in.find(key);
    if (it == in.end()) return false;
    if (it->second == "1" || it->second == "on") { out = true; return true; }
    if (it->second == "0" || it->second == "off") { out = false; return true; }
    return false;
}
double segDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0.0;
    t = std::max(0.0, std::min(1.0, t));
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}
}  // namespace

Settings settingsDefaults() { return Settings{}; }

void clampSettings(Settings& s) {
    if (!(s.sqrtS >= kSqrtSMin)) s.sqrtS = std::isfinite(s.sqrtS) && s.sqrtS > 0 ? kSqrtSMin : 91.1880;
    s.sqrtS = std::min(s.sqrtS, kSqrtSMax);
    if (!std::isfinite(s.B)) s.B = 2.0;
    s.B = std::max(0.0, std::min(kBMax, s.B));
    if (!std::isfinite(s.zoom)) s.zoom = 1;
    if (s.radiator < 0 || s.radiator >= static_cast<int>(radiators().size())) s.radiator = 0;   // 0.106.0
    s.zoom = std::max(kZoomMin, std::min(kZoomMax, s.zoom));
    if (!std::isfinite(s.yaw)) s.yaw = 1.15;
    s.yaw = std::remainder(s.yaw, 2 * kPi);
    if (!std::isfinite(s.pitch)) s.pitch = 0.32;
    s.pitch = std::max(-1.5, std::min(1.5, s.pitch));
    if (static_cast<int>(s.process) < 0 || static_cast<int>(s.process) >= static_cast<int>(Process::Count)) s.process = Process::Natural;
    if (s.seed == 0) s.seed = 1;
}

void saveSettings(const Settings& s, std::map<std::string, std::string>& out) {
    const auto num = [](double v) { char b[40]; std::snprintf(b, sizeof b, "%.10g", v); return std::string(b); };
    out["sqrts"] = num(s.sqrtS);
    out["b"] = num(s.B);
    out["process"] = kProcessKeys[static_cast<int>(s.process)];
    out["tracker"] = s.tracker ? "1" : "0";
    out["ecal"] = s.ecal ? "1" : "0";
    out["hcal"] = s.hcal ? "1" : "0";
    out["muon"] = s.muon ? "1" : "0";
    out["neutrinos"] = s.showNeutrinos ? "1" : "0";
    out["met"] = s.showMet ? "1" : "0";
    out["rich"] = radiators()[static_cast<std::size_t>(std::clamp(s.radiator, 0, static_cast<int>(radiators().size()) - 1))].key;
    out["view"] = s.endOn ? "endon" : "3d";
    out["yaw"] = num(s.yaw);
    out["pitch"] = num(s.pitch);
    out["zoom"] = num(s.zoom);
    out["seed"] = std::to_string(s.seed);
    out["detector"] = s.realistic ? "real" : "ideal";             // 0.118.0
}

Settings loadSettings(const std::map<std::string, std::string>& in) {
    Settings s;
    number(in, "sqrts", s.sqrtS);
    number(in, "b", s.B);
    if (const auto it = in.find("process"); it != in.end())
        for (int i = 0; i < static_cast<int>(Process::Count); i++) if (it->second == kProcessKeys[i]) s.process = static_cast<Process>(i);
    flag(in, "tracker", s.tracker); flag(in, "ecal", s.ecal); flag(in, "hcal", s.hcal); flag(in, "muon", s.muon);
    flag(in, "neutrinos", s.showNeutrinos); flag(in, "met", s.showMet);
    if (const auto it = in.find("rich"); it != in.end())
        for (std::size_t i = 0; i < radiators().size(); i++) if (it->second == radiators()[i].key) s.radiator = static_cast<int>(i);
    if (const auto it = in.find("view"); it != in.end()) s.endOn = it->second == "endon";
    if (const auto it = in.find("detector"); it != in.end()) s.realistic = it->second != "ideal";   // 0.118.0
    number(in, "yaw", s.yaw);
    number(in, "pitch", s.pitch);
    number(in, "zoom", s.zoom);
    if (const auto it = in.find("seed"); it != in.end()) { char* e = nullptr; const unsigned long long v = std::strtoull(it->second.c_str(), &e, 10); if (e && *e == '\0' && v > 0) s.seed = v; }
    if (s.process == Process::PhiKaons) s.sqrtS = mass(kPhi);       // the showcase is made at the phi's mass only
    clampSettings(s);
    return s;
}

const EnergyPreset* energyPresets(int& n) {
    static const EnergyPreset p[] = {
        {"jpsi", "J/ψ (3.097 GeV)", 3.096900},          // PDG 2025 mc.443
        {"upsilon", "Υ(1S) (9.460 GeV)", 9.46040},      // PDG 2025 mc.553
        {"z", "Z⁰ (91.19 GeV)", 91.1880},                // PDG 2025 mc.23
        {"high", "High energy (240 GeV)", 240.0},       // the lab's choice
    };
    n = static_cast<int>(sizeof p / sizeof p[0]);
    return p;
}

void setProcess(Settings& s, Process p) {
    s.process = p;
    if (p == Process::PhiKaons) s.sqrtS = mass(kPhi);
}

void collide(Settings& s, State& st) {
    s.seed = s.seed + 1;
    refresh(s, st);
    startFlight(st);
}

double flightEnd(const Reco& r, bool showNeutrinos) {
    double e = r.tEnd;
    if (showNeutrinos)
        for (const Track& t : r.tracks) if (kind(t.id) == Kind::Neutrino) e = std::max(e, t.t1);
    return e;
}
void startFlight(State& st) {
    st.scrubT = -1;
    st.flightWall = 0;
    st.flying = st.event.ok && st.reco.tEnd > 0;
}
void replay(State& st) { startFlight(st); }
void endFlight(State& st) { st.flying = false; st.flightWall = 0; }
void flightTick(State& st, double dt, bool reduceMotion, bool showNeutrinos) {
    if (!st.flying) return;
    if (reduceMotion || !st.event.ok || !(flightEnd(st.reco, showNeutrinos) > 0)) { endFlight(st); return; }
    if (std::isfinite(dt) && dt > 0) st.flightWall += dt;
    if (st.flightWall >= kFlightInWall + kFlightOutWall) endFlight(st);
}
double shownTime(const State& st, bool showNeutrinos) {
    const double end = flightEnd(st.reco, showNeutrinos);
    if (st.flying && end > 0) return (st.flightWall - kFlightInWall) / kFlightOutWall * end;
    if (st.scrubT >= 0) return std::min(st.scrubT, end);
    return std::numeric_limits<double>::infinity();
}

bool refresh(const Settings& s, State& st) {
    bool changed = false;
    if (st.madeProcess != s.process || st.madeSqrtS != s.sqrtS || st.madeSeed != s.seed) {
        st.event = generate(s.process, s.sqrtS, s.seed);
        st.madeProcess = s.process; st.madeSqrtS = s.sqrtS; st.madeSeed = s.seed;
        st.madeB = -1;
        st.selTrack = st.selDeposit = -1;
        st.flying = false; st.scrubT = -1;                               // (0.108.0: a new event by the settings is shown whole)
        changed = true;
    }
    const int model = s.realistic ? 1 : 0;
    if (st.madeB != s.B || st.madeModel != model) {
        // 0.118.0: the material's random numbers (scattering, conversions, showers) follow the event's seed, so the same event looks the same each time
        st.reco = reconstruct(st.event, s.B, DetectorOptions{s.realistic ? DetectorModel::Realistic : DetectorModel::Ideal, s.seed * 0x2545F4914F6CDD1Dull + 7});
        st.madeB = s.B;
        st.madeModel = model;
        if (st.selTrack >= static_cast<int>(st.reco.tracks.size())) st.selTrack = -1;
        if (st.selDeposit >= static_cast<int>(st.reco.deposits.size())) st.selDeposit = -1;
        changed = true;
    }
    return changed;
}

void Projection::toScreen(const V3& w, double& x, double& y, double& depth) const {
    const double x1 = ca * w.x + sa * w.z, z1 = -sa * w.x + ca * w.z;
    const double y2 = cp * w.y - sp * z1, z2 = sp * w.y + cp * z1;
    const double k = scaleAt(z2) / scale;
    x = cx + scale * k * x1;
    y = cy - scale * k * y2;
    depth = z2;
}
double Projection::scaleAt(double depth) const {
    if (!(camDist > 0)) return scale;
    const double dist = std::max(camDist - depth, kNearFrac * camDist);    // (NaN depth: the max gives the near limit)
    return scale * camDist / (std::isfinite(dist) ? dist : kNearFrac * camDist);
}
V3 Projection::viewDir() const { return {sa * cp, -sp, -ca * cp}; }
V3 Projection::toEye(const V3& w) const {
    const V3 v = viewDir();
    if (!(camDist > 0)) return v * -1.0;
    const V3 d = v * -camDist - w;                                        // the eye is at -camDist along the view direction
    const double l = std::sqrt(d.dot(d));
    return l > 0 ? d * (1.0 / l) : v * -1.0;
}

Projection projection(const Settings& s, double w, double h, double cx, double cy) {
    Projection P;
    P.cx = cx; P.cy = cy;
    P.endOn = s.endOn;
    const double fit = s.endOn ? kMuonOut.r : kMuonOut.h;
    P.scale = s.zoom * std::min(w, h) * 0.46 / fit;
    if (!s.endOn) P.scale *= 0.85;                                        // 0.108.0: the pinhole makes the near end larger: the whole detector still fits at zoom 1
    if (!s.endOn) { P.ca = std::cos(s.yaw); P.sa = std::sin(s.yaw); P.cp = std::cos(s.pitch); P.sp = std::sin(s.pitch); P.camDist = kCamDist; }
    return P;
}

int pickTrack(const Reco& r, const Projection& P, double x, double y, double tol) {
    int best = -1;
    double bd = tol;
    for (int i = 0; i < static_cast<int>(r.tracks.size()); i++) {
        const Track& t = r.tracks[static_cast<std::size_t>(i)];
        double ax = 0, ay = 0, d = 0;
        P.toScreen(t.pts.empty() ? t.start : t.pts[0], ax, ay, d);
        const std::size_t n = t.pts.size();
        for (std::size_t k = 1; k < n; k++) {
            double bx = 0, by = 0;
            P.toScreen(t.pts[k], bx, by, d);
            const double dist = segDist(x, y, ax, ay, bx, by);
            if (dist < bd) { bd = dist; best = i; }
            ax = bx; ay = by;
        }
    }
    return best;
}

// 0.108.0: the click's distance to the tower's axis on the screen, less the tower's half width there (inside the tower: 0)
int pickDeposit(const Reco& r, const Projection& P, double x, double y, double tol) {
    int best = -1;
    double bd = tol, bestMid = 0;
    for (int i = 0; i < static_cast<int>(r.deposits.size()); i++) {
        const Tower t = depositTower(r, i);
        double ax = 0, ay = 0, ad = 0, bx = 0, by = 0, bdp = 0;
        P.toScreen(t.base, ax, ay, ad);
        P.toScreen(t.tip, bx, by, bdp);
        const double halfPx = t.half * P.scaleAt(0.5 * (ad + bdp));
        const double dist = std::max(0.0, segDist(x, y, ax, ay, bx, by) - halfPx);
        // 0.118.0: shower slices overlap on the screen. Inside several boxes, the one whose centre is nearest the click wins.
        const double mid = std::hypot(x - 0.5 * (ax + bx), y - 0.5 * (ay + by));
        if (dist < bd || (dist == 0 && (best < 0 || mid < bestMid))) { bd = dist; best = i; bestMid = mid; }
    }
    return best;
}

Tower depositTower(const Reco& r, int i) {
    Tower t;
    if (i < 0 || i >= static_cast<int>(r.deposits.size())) return t;
    const Deposit& dp = r.deposits[static_cast<std::size_t>(i)];
    if (dp.len > 0) {                                                    // 0.118.0: a slice of a shower or of a track's ionisation: a box along its path
        const double top = std::max(1.0, r.sqrtS);
        const double f = std::max(0.15, std::min(1.0, 0.15 + 0.85 * std::log10(1 + dp.E / 0.01) / std::log10(1 + top / 2 / 0.01)));
        t.base = dp.pos - dp.dir * (0.5 * dp.len);
        t.tip = dp.pos + dp.dir * (0.5 * dp.len);
        const V3 a = std::fabs(dp.dir.z) < 0.9 ? V3{0, 0, 1} : V3{1, 0, 0};
        V3 u{dp.dir.y * a.z - dp.dir.z * a.y, dp.dir.z * a.x - dp.dir.x * a.z, dp.dir.x * a.y - dp.dir.y * a.x};
        const double ul = std::sqrt(u.dot(u));
        t.u = ul > 0 ? u * (1.0 / ul) : V3{1, 0, 0};
        t.v = {dp.dir.y * t.u.z - dp.dir.z * t.u.y, dp.dir.z * t.u.x - dp.dir.x * t.u.z, dp.dir.x * t.u.y - dp.dir.y * t.u.x};
        t.half = (dp.layer == Layer::Ecal ? kTowerHalfEcal : kTowerHalfHcal) * f;
        return t;
    }
    const Cyl& in = dp.layer == Layer::Ecal ? kEcalIn : kHcalIn;
    const double depth = dp.layer == Layer::Ecal ? kEcalOut.r - kEcalIn.r : kHcalOut.r - kHcalIn.r;
    const double rho = std::hypot(dp.pos.x, dp.pos.y);
    const bool barrel = std::fabs(dp.pos.z) < in.h - 1e-6 && rho > 0;
    const V3 dir = barrel ? V3{dp.pos.x / rho, dp.pos.y / rho, 0} : V3{0, 0, dp.pos.z > 0 ? 1.0 : -1.0};
    const double top = std::max(1.0, r.sqrtS);
    const double f = std::max(0.12, std::min(1.0, 0.12 + 0.88 * std::log10(1 + dp.E / 0.05) / std::log10(1 + top / 2 / 0.05)));
    t.base = dp.pos;
    t.tip = dp.pos + dir * (f * depth);
    t.u = barrel ? V3{0, 0, 1} : (rho > 0 ? V3{dp.pos.x / rho, dp.pos.y / rho, 0} : V3{1, 0, 0});
    t.v = {dir.y * t.u.z - dir.z * t.u.y, dir.z * t.u.x - dir.x * t.u.z, dir.x * t.u.y - dir.y * t.u.x};   // dir x u
    t.half = dp.layer == Layer::Ecal ? kTowerHalfEcal : kTowerHalfHcal;
    return t;
}

}  // namespace collider
