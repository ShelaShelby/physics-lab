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
    if (!t.ptT.empty() && t.ptT.size() == t.ptS.size()) {               // 0.118.0: the stepped path's own clock (its speed changes)
        for (std::size_t k = 1; k < t.ptT.size(); k++)
            if (time < t.ptT[k]) {
                const double dt = t.ptT[k] - t.ptT[k - 1];
                const double f = dt > 0 ? (time - t.ptT[k - 1]) / dt : 1.0;
                return std::max(0.0, std::min(t.length, t.ptS[k - 1] + f * (t.ptS[k] - t.ptS[k - 1])));
            }
        return t.length;
    }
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
    if (t.stepped) {                                                     // 0.118.0: between the stored steps, a straight piece (steps of 2 cm at most)
        const std::size_t k = out.size();
        if (k == 0 || k >= n) { tip = k == 0 ? t.start : t.pts[n - 1]; if (out.empty()) out.push_back(t.start); out.push_back(tip); return true; }
        const double span = t.ptS[k] - t.ptS[k - 1];
        const double f = span > 0 ? (s - t.ptS[k - 1]) / span : 1.0;
        tip = t.pts[k - 1] + (t.pts[k] - t.pts[k - 1]) * f;
        out.push_back(tip);
        return true;
    }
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
    case End::Convert: return "made an electron-positron pair in the material";
    case End::Stopped: return "stopped in the material";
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
        if (end == End::Ecal || end == End::Hcal) r.deposits.push_back({ti, stopLayer, t.end, t.p1.E, t.t1, V3{}, 0.0});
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


// =====================================================================================================================================================
// 0.118.0: the realistic detector (detector.h)
// =====================================================================================================================================================
namespace {

// PDG 2025 Atomic and Nuclear Properties (data/collider/pdg2025_anp_{beryllium,silicon,pbwo4,iron}.extract.txt): density, <Z/A> (Z over the atomic mass for
// the elements; the <Z/A> row for PbWO4), I, X0 (cm), lambda_I (cm), E_c (for e-), R_M (cm), plasma energy, minimum ionisation (MeV/cm)
const Material kBe{"beryllium", 1.848, 4 / 9.0121831, 63.7, 35.28, 42.10, 113.70, 6.579, 26.10, 2.947};
const Material kSi{"silicon", 2.329, 14 / 28.0855, 173.0, 9.370, 46.52, 40.19, 4.944, 31.05, 3.876};
const Material kPbWO4{"lead tungstate", 8.300, 0.41315, 600.7, 0.8903, 20.27, 9.64, 1.959, 53.36, 10.20};
const Material kFe{"iron", 7.874, 26 / 55.845, 286.0, 1.757, 16.77, 21.68, 1.719, 55.17, 11.43};
constexpr double kBetheK = 0.307075;                                     // MeV mol^-1 cm^2 (Review 34, Table 34.1: pass.K)
constexpr double kHighland = 0.0136;                                     // GeV, and 0.038 (Eq. (34.16): pass.highland)
constexpr double kEmB = 0.5;                                             // the profile's b (Review 34 below Eq. (34.36): b about 0.5)

// (the ideal model's inside() with std::hypot is kept as it was; here the squares: the same test, faster)
inline bool insideR(const V3& x, const Cyl& c) { return x.x * x.x + x.y * x.y < c.r * c.r && std::fabs(x.z) < c.h; }
// helixAt with the square root for p_T (std::hypot is slow; the same helix)
void helixAtR(const V3& x0, const P4& p, int charge, double B, double s, V3& x, P4& ps) {
    const double pt = std::sqrt(p.px * p.px + p.py * p.py), pm = std::sqrt(pt * pt + p.pz * p.pz);
    if (pm <= 0) { x = x0; ps = p; return; }
    const double R = charge == 0 || B == 0 ? 0.0 : pt / (kGeVm * std::fabs(static_cast<double>(charge) * B));
    if (R <= 0 || pt <= 0) { x = x0 + V3{p.px, p.py, p.pz} * (s / pm); ps = p; return; }
    const double h = charge * B > 0 ? -1.0 : 1.0;
    const double c0 = p.px / pt, s0 = p.py / pt, w = h * s * pt / (pm * R);
    const double cw = std::cos(w), sw = std::sin(w);
    const double c1 = c0 * cw - s0 * sw, s1 = s0 * cw + c0 * sw;      // cos and sin of phi0 + w
    x = {x0.x + h * R * (s1 - s0), x0.y - h * R * (c1 - c0), x0.z + s * p.pz / pm};
    ps = {p.E, pt * c1, pt * s1, p.pz};
}
V3 unit(const V3& v) { const double l = std::sqrt(v.dot(v)); return l > 0 ? v * (1.0 / l) : V3{0, 0, 1}; }
V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
void basis(const V3& u, V3& e1, V3& e2) {
    e1 = unit(cross(std::fabs(u.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}, u));
    e2 = cross(u, e1);
}
double gauss(Rng& r) { return std::sqrt(-2 * std::log(r.uniformOpen())) * std::cos(2 * kPi * r.uniform()); }
int poisson(double mu, Rng& r) {
    if (!(mu > 0)) return 0;
    const double L = std::exp(-mu);
    double p = 1;
    int k = 0;
    while (k < 1000) { p *= r.uniformOpen(); if (p <= L) break; k++; }
    return k;
}
// a turn of the direction by two Gaussian projected angles of rms th (small angles; the momentum's size is kept)
V3 scatter(const V3& u, double th, Rng& r) {
    if (!(th > 0)) return u;
    V3 e1, e2;
    basis(u, e1, e2);
    return unit(u + e1 * (th * gauss(r)) + e2 * (th * gauss(r)));
}
End endOfLayer(Layer l) { return l == Layer::Ecal ? End::Ecal : (l == Layer::Hcal ? End::Hcal : End::Stopped); }

struct Job { int gen, id, parentTrack; V3 start; P4 p; double t0; bool material; };

class Stepper {
public:
    Stepper(const Event& e, double B, std::uint64_t seed, Reco& r) : e_(e), B_(B), rng_(seed ^ 0x5DEECE66Dull), r_(r) {}
    void run();
private:
    void track(const Job& job);
    void flushIon(Track& t, int ti);
    void emShower(Track& t, int ti, const V3& x0, const V3& u, double E, bool photon, double time);
    void hadShower(Track& t, int ti, const V3& x0, const V3& u, double E, double time);
    void deposit(Track& t, int ti, Layer lay, const V3& a, const V3& b, double E, double time, double lateral, const V3& u);
    const Event& e_;
    double B_;
    Rng rng_;
    Reco& r_;
    std::vector<Job> todo_;
    // the ionisation of a track crossing a calorimeter: summed over its path through one layer
    Layer ionLay_ = Layer::None;
    V3 ionA_, ionB_;
    double ionE_ = 0, ionT_ = 0;
};

void Stepper::deposit(Track& t, int ti, Layer lay, const V3& a, const V3& b, double E, double time, double lateral, const V3& u) {
    if (!(E > 0)) return;
    const V3 d = b - a;
    const double len = std::sqrt(d.dot(d));
    V3 c = a + d * 0.5;
    if (lateral > 0) {                                                   // 90 % within `lateral`: r = lateral (-ln(1 - u)) / ln 10
        V3 e1, e2;
        basis(u, e1, e2);
        const double rr = lateral * (-std::log(rng_.uniformOpen())) / std::log(10.0), ph = 2 * kPi * rng_.uniform();
        c = c + e1 * (rr * std::cos(ph)) + e2 * (rr * std::sin(ph));
    }
    Deposit dp;
    dp.track = ti; dp.layer = lay; dp.pos = c; dp.E = E; dp.t = time; dp.dir = len > 0 ? d * (1.0 / len) : u; dp.len = len;
    r_.deposits.push_back(dp);
    t.eDep += E;
}

void Stepper::flushIon(Track& t, int ti) {
    if (ionLay_ != Layer::None && ionE_ > 0) deposit(t, ti, ionLay_, ionA_, ionB_, ionE_, ionT_, 0, unit(ionB_ - ionA_));
    ionLay_ = Layer::None; ionE_ = 0;
}

// Eq. (34.35): dE/dt = E b (bt)^(a-1) e^(-bt) / Gamma(a), t in the local material's radiation lengths along the axis; the parameters of the material it starts in
void Stepper::emShower(Track& t, int ti, const V3& x0, const V3& u, double E, bool photon, double time) {
    Layer lay0 = Layer::None;
    const Material* m0 = materialAt(x0 + u * 1e-6, &lay0);
    if (!m0) m0 = &kPbWO4;
    const double a = emShowerA(E, m0->Ec, photon), lat = m0->RM / 100;
    double tx = 0, Pprev = 0, sd = 0;
    Layer sl = Layer::None;
    V3 sa = x0;
    double sE = 0, sX = 0;
    for (int k = 0; k < 4000; k++) {
        Layer ly = Layer::None;
        const Material* m = materialAt(x0 + u * (sd + 0.002), &ly);
        const double ds = m ? std::min(0.02, 0.5 * m->X0 / 100) : 0.02;  // half a radiation length at most
        const V3 xm = x0 + u * (sd + 0.5 * ds);
        if (!insideR(xm, kMuonOut)) break;
        m = materialAt(xm, &ly);
        const double dt = m ? ds * 100 / m->X0 : 0.0;
        const double Pn = gammaP(a, kEmB * (tx + dt));
        const double dE = E * (Pn - Pprev);
        Pprev = Pn; tx += dt;
        const bool rec = m && ly != Layer::Muon;                         // the yoke records nothing
        if (sl != (rec ? ly : Layer::None) || sX >= 2.0) {               // a new slice: another layer, or 2 X0 of depth
            if (sl != Layer::None) deposit(t, ti, sl, sa, x0 + u * sd, sE, time + sd / kC, lat, u);
            sl = rec ? ly : Layer::None; sa = x0 + u * sd; sE = 0; sX = 0;
        }
        if (rec) { sE += dE; sX += dt; } else t.eLost += dE;
        sd += ds;
        if (Pprev > 1 - 1e-9) break;                                     // (the last 1e-9 of it: leakage below)
    }
    if (sl != Layer::None) deposit(t, ti, sl, sa, x0 + u * sd, sE, time + sd / kC, lat, u);
    t.eLost += E * (1 - Pprev);                                          // what leaves the back of the detector
}

// the lab's sketch: from the interaction, the energy falls off as exp(-lambda) along the axis (lambda in the local interaction lengths)
void Stepper::hadShower(Track& t, int ti, const V3& x0, const V3& u, double E, double time) {
    double lam = 0, Pprev = 0, sd = 0;
    Layer sl = Layer::None;
    V3 sa = x0;
    double sE = 0, sL = 0;
    for (int k = 0; k < 2000; k++) {
        Layer ly = Layer::None;
        const Material* m = materialAt(x0 + u * (sd + 0.002), &ly);
        const double ds = m ? std::min(0.02, 0.1 * m->lambdaI / 100) : 0.02;   // a tenth of an interaction length at most
        const V3 xm = x0 + u * (sd + 0.5 * ds);
        if (!insideR(xm, kMuonOut)) break;
        m = materialAt(xm, &ly);
        const double dl = m ? ds * 100 / m->lambdaI : 0.0;
        const double Pn = 1 - std::exp(-(lam + dl));
        const double dE = E * (Pn - Pprev);
        Pprev = Pn; lam += dl;
        const bool rec = m && ly != Layer::Muon;
        if (sl != (rec ? ly : Layer::None) || sL >= 0.25) {              // a new slice: another layer, or a quarter of an interaction length
            if (sl != Layer::None) deposit(t, ti, sl, sa, x0 + u * sd, sE, time + sd / kC, 0, u);
            sl = rec ? ly : Layer::None; sa = x0 + u * sd; sE = 0; sL = 0;
        }
        if (rec) { sE += dE; sL += dl; } else t.eLost += dE;
        sd += ds;
        if (Pprev > 1 - 1e-9) break;
    }
    if (sl != Layer::None) deposit(t, ti, sl, sa, x0 + u * sd, sE, time + sd / kC, 0, u);
    t.eLost += E * (1 - Pprev);
}

void Stepper::run() {
    for (int i = static_cast<int>(e_.parts.size()) - 1; i >= 0; i--)
        if (e_.parts[static_cast<std::size_t>(i)].parent < 0) todo_.push_back({i, e_.parts[static_cast<std::size_t>(i)].id, -1, V3{}, e_.parts[static_cast<std::size_t>(i)].p, 0.0, false});
    while (!todo_.empty()) {
        const Job j = todo_.back();
        todo_.pop_back();
        track(j);
    }
}

void Stepper::track(const Job& job) {
    static const double kMe_ = mass(kElectron);
    const GenParticle* g = job.gen >= 0 ? &e_.parts[static_cast<std::size_t>(job.gen)] : nullptr;
    const int ti = static_cast<int>(r_.tracks.size());
    Track t;
    t.gen = job.gen; t.id = job.id; t.parentTrack = job.parentTrack; t.charge = charge(job.id);
    t.start = job.start; t.p0 = job.p; t.t0 = job.t0; t.stepped = true; t.material = job.material;
    const int q = t.charge;
    const double m = mass(job.id);
    const Kind kd = kind(job.id);
    const bool em = kd == Kind::Electron || kd == Kind::Photon, had = kd == Kind::ChargedHadron || kd == Kind::NeutralHadron;
    const bool decays = g && g->nKids > 0 && g->properLength > 0 && m > 0;
    const double proper = decays ? g->properLength : 0.0;
    V3 x = job.start;
    double pm = job.p.p(), E = job.p.E;
    V3 u = pm > 0 ? job.p.p3() * (1.0 / pm) : V3{0, 0, 1};
    t.radius = helixRadius(job.p.pt(), q, fieldAt(x, B_, DetectorModel::Realistic));
    t.turn = t.radius > 0 ? (q * B_ > 0 ? -1 : 1) : 0;
    t.decayLength = decays && pm > 0 ? pm / m * proper : 0.0;
    const double nLam = had ? -std::log(rng_.uniformOpen()) : 1e30;
    double lamAcc = 0, s = 0, time = job.t0, tau = 0, turn = 0;
    ionLay_ = Layer::None; ionE_ = 0;
    t.pts.push_back(x); t.ptS.push_back(0); t.ptT.push_back(time);
    End end = End::Exit;
    Layer lay0 = Layer::None;
    const Material* mat0 = materialAt(x, &lay0);
    const auto point = [&]() { t.pts.push_back(x); t.ptS.push_back(s); t.ptT.push_back(time); };
    int lastThin = -1;                                                   // the thin layer the step starts on (it ended there): not crossed again
    if (!insideR(x, kMuonOut)) end = End::Exit;
    else if (!(pm > 0)) end = decays ? End::Decay : End::Rest;
    else if (em && mat0) { end = endOfLayer(lay0); emShower(t, ti, x, u, E, kd == Kind::Photon, time); }
    else for (int it = 0; it < 400000; it++) {
        const double Bz = fieldAt(x, B_, DetectorModel::Realistic);
        const P4 pNow{E, u.x * pm, u.y * pm, u.z * pm};
        const double pt = pNow.pt();
        const double R = helixRadius(pt, q, Bz);
        const double k = R > 0 ? pt / (pm * R) : 0.0;                    // turn per metre
        Layer layHere = Layer::None;
        const Material* here = materialAt(x, &layHere);
        double ds = (q != 0 || here) ? 0.02 : 0.1;
        if (k > 0) ds = std::min(ds, 2 * kPi / 96 / k);
        bool decayNow = false;
        if (decays) { const double sRem = (proper - tau) * pm / m; if (sRem <= ds) { ds = std::max(0.0, sRem); decayNow = true; } }
        V3 xn;
        P4 pn;
        helixAtR(x, pNow, q, Bz, ds, xn, pn);
        // what ends the step early: the world's edge, an electron or photon entering thick material, a crossing of a thin layer
        const bool leaves = !insideR(xn, kMuonOut);
        Layer layN = Layer::None;
        const Material* matN = materialAt(xn, &layN);
        bool enters = em && matN && !here;
        double f = 1.0;
        if (leaves || enters) {
            double a = 0, b = ds;
            for (int jj = 0; jj < 50; jj++) {
                const double c = 0.5 * (a + b);
                V3 xc; P4 pc;
                helixAtR(x, pNow, q, Bz, c, xc, pc);
                const bool bad = !insideR(xc, kMuonOut) || (enters && materialAt(xc));
                (bad ? b : a) = c;
            }
            f = b / ds;
        }
        // the first thin layer crossed in [0, f ds]
        const double r0 = std::sqrt(x.x * x.x + x.y * x.y);
        int thin = -1;                                                   // 0: the pipe, 1 + i: silicon layer i
        double fThin = 2;
        {
            V3 xe; P4 pe;
            helixAtR(x, pNow, q, Bz, f * ds, xe, pe);
            const double r1 = std::sqrt(xe.x * xe.x + xe.y * xe.y);
            const auto test = [&](double rl, double hz, int which) {
                if (which != lastThin && (r0 - rl) * (r1 - rl) < 0) {
                    const double ff = (rl - r0) / (r1 - r0) * f;
                    V3 xc; P4 pc;
                    helixAtR(x, pNow, q, Bz, ff * ds, xc, pc);
                    if (std::fabs(xc.z) < hz && ff < fThin) { fThin = ff; thin = which; }
                }
            };
            test(kPipeR, kTracker.h, 0);
            for (int i = 0; i < kSiliconLayers; i++) test(kSiliconR[i], kTracker.h, 1 + i);
        }
        if (thin >= 0) { f = fThin; decayNow = false; }
        lastThin = thin;
        const double sStep = f * ds;
        helixAtR(x, pNow, q, Bz, sStep, xn, pn);
        // the thick material along this step (at its middle)
        V3 xmid; P4 pmid;
        helixAtR(x, pNow, q, Bz, 0.5 * sStep, xmid, pmid);
        Layer layM = Layer::None;
        const Material* mm = materialAt(xmid, &layM);
        // a hadron's interaction
        bool interacts = false;
        double fInt = 1.0;
        if (had && mm) {
            const double dl = sStep * 100 / mm->lambdaI;
            if (lamAcc + dl >= nLam) { interacts = true; fInt = dl > 0 ? (nLam - lamAcc) / dl : 0.0; }
            lamAcc += interacts ? (nLam - lamAcc) : dl;
        }
        const double sUse = interacts ? fInt * sStep : sStep;
        if (interacts) helixAtR(x, pNow, q, Bz, sUse, xn, pn);
        // muon stations and silicon hits (charged)
        if (q != 0) {
            for (const Cyl& st : kMuonStation)
                if (insideR(x, st) != insideR(xn, st)) r_.hits.push_back({ti, xn, true, time + sUse / (pm / E * kC)});
            if (thin >= 1 && !interacts) r_.hits.push_back({ti, xn, false, time + sUse / (pm / E * kC)});
        }
        // the clock, the proper path, the turn
        const double beta = pm / E;
        time += sUse / (beta * kC);
        tau += sUse * m / pm;
        turn += k * sUse;
        s += sUse;
        x = xn;
        u = unit(pn.p3());
        // the thick material's ionisation and scattering over this step
        if (mm && q != 0) {
            const double dE = (kd == Kind::Electron ? mm->mip : betheDedx(*mm, pm / m, m, q)) * sUse * 100 / 1000;   // GeV
            const double lose = std::min(dE, E - m);
            E -= lose;
            const bool rec = layM == Layer::Ecal || layM == Layer::Hcal;
            if (rec) {
                if (ionLay_ != layM) { flushIon(t, ti); ionLay_ = layM; ionA_ = x; }
                ionB_ = x; ionE_ += lose; ionT_ = time;
            } else t.eLost += lose;
            u = scatter(u, highlandTheta0(pm, beta, sUse * 100 / mm->X0, q), rng_);
        } else if (ionLay_ != Layer::None && !mm) flushIon(t, ti);
        // a thin layer: its whole thickness at once, along the path through it
        if (thin >= 0) {
            const Material& M = thin == 0 ? kBe : kSi;
            const double th = thin == 0 ? kPipeThick : kSiliconThick;
            const double rr = std::sqrt(x.x * x.x + x.y * x.y);
            const double cosI = rr > 0 ? std::fabs((x.x * u.x + x.y * u.y) / rr) : 1.0;
            const double xX0 = th / std::max(0.05, cosI) * 100 / M.X0;
            if (kd == Kind::Photon) {
                if (E > 2 * kMe_ && rng_.uniform() < conversionProb(xX0)) {
                    double fx = 0.5;                                     // Eq. (34.31): 1 - 4/3 x (1 - x), both at least m_e
                    for (int tr = 0; tr < 1000; tr++) {
                        fx = rng_.uniform();
                        if (rng_.uniform() <= 1 - 4.0 / 3 * fx * (1 - fx) && fx * E > kMe_ && (1 - fx) * E > kMe_) break;
                        fx = 0.5;
                    }
                    for (int sgn : {1, -1}) {
                        const double Ee = (sgn > 0 ? fx : 1 - fx) * E, pe = std::sqrt(std::max(0.0, Ee * Ee - kMe_ * kMe_));
                        todo_.push_back({-1, sgn > 0 ? kElectron : -kElectron, ti, x, P4{Ee, u.x * pe, u.y * pe, u.z * pe}, time, true});
                    }
                    point();
                    end = End::Convert;
                    break;
                }
            } else if (q != 0) {
                const double dE = (kd == Kind::Electron ? M.mip : betheDedx(M, pm / m, m, q)) * th / std::max(0.05, cosI) * 100 / 1000;
                const double lose = std::min(dE, E - m);
                E -= lose; t.eLost += lose;
                u = scatter(u, highlandTheta0(pm, pm / E, xX0, q), rng_);
                if (kd == Kind::Electron) {                              // Eq. (34.29)-(34.30): photons with y = k / E in [kBremsYMin, 1]
                    const int n = poisson(bremsCount(xX0, kBremsYMin), rng_);
                    for (int i = 0; i < n; i++) {
                        double y = kBremsYMin;
                        for (int tr = 0; tr < 1000; tr++) {
                            y = std::pow(kBremsYMin, 1 - rng_.uniform());
                            if (rng_.uniform() * 4.0 / 3 <= 4.0 / 3 - 4.0 / 3 * y + y * y) break;
                        }
                        const double kph = y * (E - m);                  // (the kinetic energy: the electron keeps its mass)
                        if (!(kph > 0)) continue;
                        E -= kph;
                        todo_.push_back({-1, kPhoton, ti, x, P4{kph, u.x * kph, u.y * kph, u.z * kph}, time, true});
                    }
                }
            }
        }
        pm = std::sqrt(std::max(0.0, E * E - m * m));
        point();
        if (interacts) { flushIon(t, ti); end = endOfLayer(layM); hadShower(t, ti, x, u, E, time); break; }
        if (enters && f < 1.0 && thin < 0) {                             // an electron or a photon at thick material: its shower
            flushIon(t, ti);
            Layer ly = Layer::None;
            materialAt(x + u * 1e-6, &ly);
            end = endOfLayer(ly);
            emShower(t, ti, x, u, E, kd == Kind::Photon, time);
            break;
        }
        if (leaves && f < 1.0 && thin < 0) { end = End::Exit; break; }
        if (E - m < kStopKinetic || !(pm > 0)) {                         // it has stopped in the material
            pm = 0; E = m;
            if (decays) { time += std::max(0.0, proper - tau) / kC; tau = proper; end = End::Decay; }
            else end = End::Stopped;
            break;
        }
        if (decayNow && tau >= proper * (1 - 1e-12)) { end = End::Decay; break; }
        if (turn >= kMaxTurns * 2 * kPi) { end = End::Looper; break; }
    }
    flushIon(t, ti);
    t.end = x;
    t.p1 = P4{E, u.x * pm, u.y * pm, u.z * pm};
    t.length = s; t.end_ = end; t.t1 = time;
    if (t.ptT.back() != time) { t.pts.push_back(x); t.ptS.push_back(s); t.ptT.push_back(time); }
    t.final_ = end != End::Decay;
    t.visible = t.final_ && kd != Kind::Neutrino;
    if (end == End::Decay && g)
        for (int c = g->nKids - 1; c >= 0; c--) {
            const int kid = g->kids[c];
            todo_.push_back({kid, e_.parts[static_cast<std::size_t>(kid)].id, ti, t.end, boostFromRest(e_.parts[static_cast<std::size_t>(kid)].p, t.p1, m), t.t1, false});
        }
    r_.tracks.push_back(std::move(t));
}

double incGammaSeries(double a, double x) {                              // Numerical Recipes 6.2: the series, for x < a + 1
    double ap = a, sum = 1 / a, del = sum;
    for (int n = 0; n < 500; n++) { ap += 1; del *= x / ap; sum += del; if (std::fabs(del) < std::fabs(sum) * 1e-15) break; }
    return sum * std::exp(-x + a * std::log(x) - std::lgamma(a));
}
double incGammaCf(double a, double x) {                                  // Numerical Recipes 6.2: the continued fraction (modified Lentz), Q(a, x)
    double b = x + 1 - a, c = 1 / 1e-300, d = 1 / b, h = d;
    for (int i = 1; i < 500; i++) {
        const double an = -i * (i - a);
        b += 2;
        d = an * d + b; if (std::fabs(d) < 1e-300) d = 1e-300;
        c = b + an / c; if (std::fabs(c) < 1e-300) c = 1e-300;
        d = 1 / d;
        const double del = d * c;
        h *= del;
        if (std::fabs(del - 1) < 1e-15) break;
    }
    return std::exp(-x + a * std::log(x) - std::lgamma(a)) * h;
}

}  // namespace

const Material& materialBe() { return kBe; }
const Material& materialSi() { return kSi; }
const Material& materialPbWO4() { return kPbWO4; }
const Material& materialFe() { return kFe; }
const Material* materialAt(const V3& x, Layer* layer) {
    Layer l = Layer::None;
    const Material* m = nullptr;
    if (insideR(x, kEcalOut) && !insideR(x, kEcalIn)) { m = &kPbWO4; l = Layer::Ecal; }
    else if (insideR(x, kHcalOut) && !insideR(x, kHcalIn)) { m = &kFe; l = Layer::Hcal; }
    else if (insideR(x, kMuonOut) && !insideR(x, kMuonIn)) { m = &kFe; l = Layer::Muon; }
    if (layer) *layer = l;
    return m;
}
double yokeField(double B) { return -B * kSolenoidR * kSolenoidR / (kMuonOut.r * kMuonOut.r - kMuonIn.r * kMuonIn.r); }
double fieldAt(const V3& x, double B, DetectorModel m) {
    if (m == DetectorModel::Ideal) return B;
    const double r = std::sqrt(x.x * x.x + x.y * x.y);
    if (r < kSolenoidR && std::fabs(x.z) < kSolenoidH) return B;
    if (r > kMuonIn.r && r < kMuonOut.r && std::fabs(x.z) < kMuonOut.h) return yokeField(B);
    return 0;
}
double betheDedx(const Material& M, double bg, double mass_, int z) {
    if (!(bg > 0) || !(mass_ > 0)) return 0;
    static const double me = mass(kElectron);                          // GeV
    const double b2 = bg * bg / (1 + bg * bg), g = std::sqrt(1 + bg * bg);
    const double wmax = 2 * me * bg * bg / (1 + 2 * g * me / mass_ + (me / mass_) * (me / mass_));   // (34.4), GeV
    const double I = M.I * 1e-9;                                         // GeV
    const double halfDelta = std::max(0.0, std::log(M.plasma / M.I) + std::log(bg) - 0.5);   // (34.6)
    const double L = 0.5 * std::log(2 * me * bg * bg * wmax / (I * I)) - b2 - halfDelta;
    return kBetheK * z * z * M.ZA / b2 * L * M.density;                  // (34.5), MeV/cm
}
double highlandTheta0(double p, double beta, double x, int z) {
    if (!(p > 0) || !(beta > 0) || !(x > 0)) return 0;
    const double zz = static_cast<double>(z) * z;
    return kHighland / (beta * p) * std::fabs(static_cast<double>(z)) * std::sqrt(x) * std::max(0.0, 1 + 0.038 * std::log(x * zz / (beta * beta)));
}
double bremsCount(double x, double y0) {                                 // (34.30) with k_max = E, k_min = y0 E
    if (!(x > 0) || !(y0 > 0) || y0 >= 1) return 0;
    return x * (4.0 / 3 * std::log(1 / y0) - 4.0 / 3 * (1 - y0) + 0.5 * (1 - y0 * y0));
}
double conversionProb(double x) { return x > 0 ? 1 - std::exp(-7.0 / 9 * x) : 0.0; }
double emShowerA(double E, double Ec, bool photon) {
    const double tmax = std::log(E * 1000 / Ec) + (photon ? 0.5 : -0.5);   // (34.36), E in GeV, E_c in MeV
    return 1 + kEmB * std::max(0.0, tmax);
}
double gammaP(double a, double x) {
    if (!(x > 0)) return 0;
    if (x < a + 1) return incGammaSeries(a, x);
    return 1 - incGammaCf(a, x);
}

Reco reconstruct(const Event& e, double B, const DetectorOptions& o) {
    if (o.model == DetectorModel::Ideal) return reconstruct(e, B);
    Reco r;
    r.B = B;
    r.model = DetectorModel::Realistic;
    if (!e.ok) return r;
    r.sqrtS = e.sqrtS;
    Stepper(e, B, o.seed, r).run();
    for (const Track& t : r.tracks) if (kind(t.id) != Kind::Neutrino) r.tEnd = std::max(r.tEnd, t.t1);
    for (const Deposit& d : r.deposits) r.tEnd = std::max(r.tEnd, d.t);
    // the summary: the event's own particles as made (the material's photons and pairs are not added again); the energy seen is the calorimeters'
    // deposits plus the energy of the charged tracks that leave or curl
    int a = -1, b = -1;
    for (const Deposit& d : r.deposits) r.visibleE += d.E;
    for (int i = 0; i < static_cast<int>(r.tracks.size()); i++) {
        const Track& t = r.tracks[static_cast<std::size_t>(i)];
        if (!t.final_ || t.material) continue;
        if (!t.visible) { r.invisible = r.invisible + t.p0; continue; }
        r.visible = r.visible + t.p0;
        if (t.end_ == End::Exit || t.end_ == End::Looper) r.visibleE += t.p1.E;
        if (a < 0 || t.p0.E > r.tracks[static_cast<std::size_t>(a)].p0.E) { b = a; a = i; }
        else if (b < 0 || t.p0.E > r.tracks[static_cast<std::size_t>(b)].p0.E) b = i;
    }
    double impX = 0, impY = 0;
    for (const Track& t : r.tracks)
        if (t.end_ == End::Decay && t.charge != 0) { impX += t.p1.px - t.p0.px; impY += t.p1.py - t.p0.py; }
    r.metX = -(r.visible.px - impX); r.metY = -(r.visible.py - impY); r.met = std::hypot(r.metX, r.metY);
    if (a >= 0 && b >= 0) { r.pairA = a; r.pairB = b; r.pairMass = (r.tracks[static_cast<std::size_t>(a)].p0 + r.tracks[static_cast<std::size_t>(b)].p0).m(); }
    return r;
}

}  // namespace collider
