// 0.104.0: see detector.h.
#include "collider/detector.h"

#include <algorithm>
#include <cmath>

#include "collider/pdg.h"

namespace collider {

namespace {

bool inside(const V3& x, const Cyl& c) { return std::hypot(x.x, x.y) < c.r && std::fabs(x.z) < c.h; }

// where a particle of this kind stops: e and photons at the ECAL, hadrons at the HCAL, everything else leaves the detector
const Cyl& stopOf(int id, End& end, Layer& layer) {
    switch (kind(id)) {
    case Kind::Electron:
    case Kind::Photon: end = End::Ecal; layer = Layer::Ecal; return kEcalIn;
    case Kind::ChargedHadron:
    case Kind::NeutralHadron: end = End::Hcal; layer = Layer::Hcal; return kHcalIn;
    default: end = End::Exit; layer = Layer::None; return kMuonOut;
    }
}

}  // namespace

double helixRadius(double pt, int charge, double B) {
    if (charge == 0 || B == 0) return 0;
    return pt / (kGeVm * std::fabs(static_cast<double>(charge) * B));
}

// The transverse turn psi = s p_T / (p R); the direction phi = phi0 + h psi with h = -sign(q B):
// x = x0 + h R (sin phi - sin phi0), y = y0 - h R (cos phi - cos phi0), z = z0 + s p_z / p.
void helixAt(const V3& x0, const P4& p, int charge, double B, double s, V3& x, P4& ps) {
    const double pm = p.p();
    const double pt = p.pt();
    const double R = helixRadius(pt, charge, B);
    if (pm <= 0) { x = x0; ps = p; return; }
    if (R <= 0 || pt <= 0) {
        x = x0 + V3{p.px, p.py, p.pz} * (s / pm);
        ps = p;
        return;
    }
    const double h = charge * B > 0 ? -1.0 : 1.0;
    const double phi0 = std::atan2(p.py, p.px);
    const double phi = phi0 + h * s * pt / (pm * R);
    x = {x0.x + h * R * (std::sin(phi) - std::sin(phi0)), x0.y - h * R * (std::cos(phi) - std::cos(phi0)), x0.z + s * p.pz / pm};
    ps = {p.E, pt * std::cos(phi), pt * std::sin(phi), p.pz};
}

double speed(const Track& t) {
    const double pm = t.p0.p();
    return pm > 0 && t.p0.E > 0 ? pm / t.p0.E : 0.0;
}

double flightS(const Track& t, double time) {
    if (!(time >= t.t0)) return -1;
    if (time >= t.t1) return t.length;
    const double v = speed(t) * kC;
    return std::max(0.0, std::min(t.length, v * (time - t.t0)));
}

bool flightPath(const Track& t, double B, double time, std::vector<V3>& out, V3& tip) {
    out.clear();
    const double s = flightS(t, time);
    if (s < 0 || t.pts.empty()) return false;
    if (s >= t.length) {                                                 // the whole stored path (its last point is the end)
        out = t.pts;
        tip = t.pts.back();
        return true;
    }
    const std::size_t n = std::min(t.pts.size(), t.ptS.size());
    for (std::size_t k = 0; k < n && t.ptS[k] < s; k++) out.push_back(t.pts[k]);
    P4 ps;
    helixAt(t.start, t.p0, t.charge, B, s, tip, ps);
    if (out.empty()) out.push_back(t.start);
    out.push_back(tip);
    return true;
}

const char* layerName(Layer l) {
    switch (l) {
    case Layer::Ecal: return "electromagnetic calorimeter";
    case Layer::Hcal: return "hadron calorimeter";
    case Layer::Muon: return "muon chambers";
    default: return "";
    }
}
const char* endName(End e) {
    switch (e) {
    case End::Decay: return "decayed";
    case End::Ecal: return "stopped in the electromagnetic calorimeter";
    case End::Hcal: return "stopped in the hadron calorimeter";
    case End::Exit: return "left the detector";
    case End::Looper: return "curls in the tracker";
    case End::Rest: return "at rest (no momentum: it does not move)";
    default: return "";
    }
}

Reco reconstruct(const Event& e, double B) {
    Reco r;
    r.B = B;
    if (!e.ok) return r;
    r.sqrtS = e.sqrtS;
    struct Todo { int gen, parentTrack; V3 start; P4 p; double t0; };
    std::vector<Todo> todo;
    for (int i = static_cast<int>(e.parts.size()) - 1; i >= 0; i--)
        if (e.parts[static_cast<std::size_t>(i)].parent < 0) todo.push_back({i, -1, V3{}, e.parts[static_cast<std::size_t>(i)].p, 0.0});
    while (!todo.empty()) {
        const Todo td = todo.back();
        todo.pop_back();
        const GenParticle& g = e.parts[static_cast<std::size_t>(td.gen)];
        Track t;
        t.gen = td.gen; t.id = g.id; t.parentTrack = td.parentTrack; t.charge = charge(g.id);
        t.start = td.start; t.p0 = td.p;
        t.t0 = td.t0;
        const double m = mass(g.id), pm = td.p.p();
        const double vel = pm > 0 && td.p.E > 0 ? pm / td.p.E * kC : 0.0;   // 0.108.0: v = (p / E) c, m/s (fixed on a helix)
        const auto timeAt = [&](double sAt) { return vel > 0 ? t.t0 + sAt / vel : t.t0; };
        t.radius = helixRadius(td.p.pt(), t.charge, B);
        t.turn = t.radius > 0 ? (t.charge * B > 0 ? -1 : 1) : 0;
        const bool decays = g.nKids > 0 && g.properLength > 0 && m > 0;
        t.decayLength = decays ? pm / m * g.properLength : 0.0;
        End stopEnd = End::Exit;
        Layer stopLayer = Layer::None;
        const Cyl* stopP = &stopOf(g.id, stopEnd, stopLayer);
        // 0.106.2: a daughter born already outside its layer's inner surface (an electron from a muon that decayed in the HCAL or in the muon chambers)
        // stops where it really is: in the ECAL's material it stops there at once (it showers there); in the gap before the HCAL it flies on to the HCAL;
        // in the HCAL's material it stops there at once; beyond the HCAL it leaves the detector. A hadron alike with the HCAL. Until 0.106.1 every e or
        // photon born outside the ECAL's inner surface was marked stopped in the ECAL at its birth point.
        if (!inside(td.start, *stopP)) {
            if (stopEnd == End::Ecal && !inside(td.start, kEcalOut)) { stopP = &kHcalIn; stopEnd = End::Hcal; stopLayer = Layer::Hcal; }
            if (stopEnd == End::Hcal && !inside(td.start, kHcalIn) && !inside(td.start, kHcalOut)) { stopP = &kMuonOut; stopEnd = End::Exit; stopLayer = Layer::None; }
        }
        const Cyl& stop = *stopP;
        // the step: at most 2 cm, and at most 1/96 of a turn on a helix
        const double k = t.radius > 0 ? td.p.pt() / (pm * t.radius) : 0.0;   // turn per metre of path
        double ds = 0.02;
        if (k > 0) ds = std::min(ds, 2 * kPi / 96 / k);
        const double sMax = k > 0 ? kMaxTurns * 2 * kPi / k : 1e9;
        const double sDec = decays ? t.decayLength : 1e30;
        t.pts.push_back(t.start);
        t.ptS.push_back(0.0);
        double s = 0;
        V3 x = t.start;
        P4 px = td.p;
        End end = End::Exit;
        if (!inside(x, stop)) end = stopEnd;
        else if (!(pm > 0)) end = decays ? End::Decay : End::Rest;      // 0.107.3: no momentum, so no path: it decays where it is, or stays (until 0.107.2 a stable one ran all 200,000 steps on the spot and was called "left the detector")
        else for (int it = 0; it < 200000; it++) {
            double sn = std::min(s + ds, sDec);
            V3 xn;
            P4 pn;
            helixAt(t.start, td.p, t.charge, B, sn, xn, pn);
            const bool leaves = !inside(xn, stop);
            if (leaves) {                                                // the exact crossing of the stop surface
                double a = s, b = sn;
                for (int j = 0; j < 60; j++) { const double c = 0.5 * (a + b); V3 xc; P4 pc; helixAt(t.start, td.p, t.charge, B, c, xc, pc); (inside(xc, stop) ? a : b) = c; }
                sn = b;
                helixAt(t.start, td.p, t.charge, B, sn, xn, pn);
            }
            if (t.charge != 0) {                                         // silicon and muon-station hits
                const double r0 = std::hypot(x.x, x.y), r1 = std::hypot(xn.x, xn.y);
                for (double rl : kSiliconR)
                    if ((r0 - rl) * (r1 - rl) < 0) {
                        const double f = (rl - r0) / (r1 - r0);
                        const V3 hp = x + (xn - x) * f;
                        if (std::fabs(hp.z) < kTracker.h) r.hits.push_back({static_cast<int>(r.tracks.size()), hp, false, timeAt(s + (sn - s) * f)});
                    }
                for (const Cyl& st : kMuonStation)
                    if (inside(x, st) != inside(xn, st)) r.hits.push_back({static_cast<int>(r.tracks.size()), xn, true, timeAt(sn)});
            }
            s = sn; x = xn; px = pn;
            if (k > 0 || leaves || s >= sDec || s >= sMax) { t.pts.push_back(x); t.ptS.push_back(s); }
            if (leaves) { end = stopEnd; break; }
            if (s >= sDec) { end = End::Decay; break; }
            if (s >= sMax) { end = End::Looper; break; }
        }
        t.end = x; t.p1 = px; t.length = s; t.end_ = end;
        t.t1 = timeAt(s);
        t.final_ = end != End::Decay;
        t.visible = t.final_ && kind(g.id) != Kind::Neutrino;
        const int ti = static_cast<int>(r.tracks.size());
        if (end == End::Ecal || end == End::Hcal) r.deposits.push_back({ti, stopLayer, t.end, t.p1.E, t.t1});
        if (end == End::Decay)
            for (int c = g.nKids - 1; c >= 0; c--) {
                const int kid = g.kids[c];
                todo.push_back({kid, ti, t.end, boostFromRest(e.parts[static_cast<std::size_t>(kid)].p, t.p1, m), t.t1});   // (0.108.0: born at the parent's decay time)
            }
        r.tracks.push_back(std::move(t));
    }
    // 0.108.0: the event's end time (a neutrino's path is drawn only on request: it does not set it)
    for (const Track& t : r.tracks) if (kind(t.id) != Kind::Neutrino) r.tEnd = std::max(r.tEnd, t.t1);
    for (const Deposit& d : r.deposits) r.tEnd = std::max(r.tEnd, d.t);
    // the event summary
    int a = -1, b = -1;
    for (int i = 0; i < static_cast<int>(r.tracks.size()); i++) {
        const Track& t = r.tracks[static_cast<std::size_t>(i)];
        if (!t.final_) continue;
        if (!t.visible) { r.invisible = r.invisible + t.p0; continue; }
        r.visible = r.visible + t.p0;
        if (t.end_ == End::Ecal || t.end_ == End::Hcal) r.visibleE += t.p1.E;
        else r.visibleE += t.p0.E;                                       // a muon (or a track curling in the tracker): its energy from the track
        if (a < 0 || t.p0.E > r.tracks[static_cast<std::size_t>(a)].p0.E) { b = a; a = i; }
        else if (b < 0 || t.p0.E > r.tracks[static_cast<std::size_t>(b)].p0.E) b = i;
    }
    // 0.107.2 (3rd PhD audit C1): the field turns a charged parent before it decays (its p1 differs from its p0), and its daughters start along p1. The
    // magnet takes that impulse p1 - p0; it is not carried off by anything unseen. So minus the visible p_T sum, less every decaying charged parent's
    // impulse, is the missing p_T: by momentum conservation (beams with no p_T, each decay conserving four-momentum) it is the neutrinos' p_T sum.
    // Until 0.107.1 the impulse counted as missing p_T: at 2 T a phi -> K+ K- event with no neutrino showed some.
    double impX = 0, impY = 0;
    for (const Track& t : r.tracks)
        if (t.end_ == End::Decay && t.charge != 0) { impX += t.p1.px - t.p0.px; impY += t.p1.py - t.p0.py; }
    r.metX = -(r.visible.px - impX); r.metY = -(r.visible.py - impY); r.met = std::hypot(r.metX, r.metY);
    if (a >= 0 && b >= 0) { r.pairA = a; r.pairB = b; r.pairMass = (r.tracks[static_cast<std::size_t>(a)].p0 + r.tracks[static_cast<std::size_t>(b)].p0).m(); }
    return r;
}

}  // namespace collider
