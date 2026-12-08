// 0.104.0: see lab.h.
#include "collider/lab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "collider/cherenkov.h"
#include "collider/pdg.h"

namespace collider {

namespace {
const char* const kProcessKeys[static_cast<int>(Process::Count)] = {"natural", "mumu", "tautau", "gammagamma", "phi"};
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
}

bool refresh(const Settings& s, State& st) {
    bool changed = false;
    if (st.madeProcess != s.process || st.madeSqrtS != s.sqrtS || st.madeSeed != s.seed) {
        st.event = generate(s.process, s.sqrtS, s.seed);
        st.madeProcess = s.process; st.madeSqrtS = s.sqrtS; st.madeSeed = s.seed;
        st.madeB = -1;
        st.selTrack = st.selDeposit = -1;
        changed = true;
    }
    if (st.madeB != s.B) {
        st.reco = reconstruct(st.event, s.B);
        st.madeB = s.B;
        if (st.selTrack >= static_cast<int>(st.reco.tracks.size())) st.selTrack = -1;
        if (st.selDeposit >= static_cast<int>(st.reco.deposits.size())) st.selDeposit = -1;
        changed = true;
    }
    return changed;
}

void Projection::toScreen(const V3& w, double& x, double& y, double& depth) const {
    const double x1 = ca * w.x + sa * w.z, z1 = -sa * w.x + ca * w.z;
    const double y2 = cp * w.y - sp * z1, z2 = sp * w.y + cp * z1;
    x = cx + scale * x1;
    y = cy - scale * y2;
    depth = z2;
}
V3 Projection::viewDir() const { return {sa * cp, -sp, -ca * cp}; }

Projection projection(const Settings& s, double w, double h, double cx, double cy) {
    Projection P;
    P.cx = cx; P.cy = cy;
    P.endOn = s.endOn;
    const double fit = s.endOn ? kMuonOut.r : kMuonOut.h;
    P.scale = s.zoom * std::min(w, h) * 0.46 / fit;
    if (!s.endOn) { P.ca = std::cos(s.yaw); P.sa = std::sin(s.yaw); P.cp = std::cos(s.pitch); P.sp = std::sin(s.pitch); }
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

int pickDeposit(const Reco& r, const Projection& P, double x, double y, double tol) {
    int best = -1;
    double bd = tol;
    for (int i = 0; i < static_cast<int>(r.deposits.size()); i++) {
        double sx = 0, sy = 0, d = 0;
        P.toScreen(r.deposits[static_cast<std::size_t>(i)].pos, sx, sy, d);
        const double dist = std::hypot(sx - x, sy - y);
        if (dist < bd) { bd = dist; best = i; }
    }
    return best;
}

}  // namespace collider
