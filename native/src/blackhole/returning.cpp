// Black Hole Lab (0.87.0): returning radiation (returning.h; Cunningham 1976 (7a), (8a) written as sums over rays; 0.110.0: (7b), (8b), (8c), (A11), the torque)
#include "blackhole/returning.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include "blackhole/disc.h"
#include "blackhole/kerr.h"
#include "blackhole/spin.h"
#include "blackhole/spin_sky.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;
// 0.109.0: r_ms of the disc's signed spin: BPT (2.21), the upper sign with the spin (as 0.108.0), the lower against it
double rmsOf(double a) { return a >= 0 ? innermostStable(a, true) : innermostStable(-a, false); }
}  // namespace

double returnY(double a, double r) { const double q = horizon(std::fabs(a)) / r; return q * q; }
double returnR(double a, double y) { return horizon(std::fabs(a)) / std::sqrt(y); }
double returnFg(double a, double r) { return discFlux(r, a) / (3 / (8 * kPi * r * r * r)); }

double returnC(double a, double r) { return 1 - 3 / r + 2 * a / (r * std::sqrt(r)); }   // (A7f), M = 1
double returnD(double a, double r) { return 1 - 2 / r + a * a / (r * r); }               // (A7g)
std::vector<double> returnCosPsi(double a, const std::vector<Vec3>& looks) {
    std::vector<double> c;
    c.reserve(looks.size());
    for (const Vec3& N : looks) c.push_back(a < 0 ? -N.z : N.z);         // (the look's part along e_phi: the gas moves along +e_phi with the spin, -e_phi against it)
    return c;
}

double returnShare(double a, double r) {
    const double rms = rmsOf(a);                                       // 0.109.0: the signed spin (PT (15k) = BPT (2.21))
    return std::clamp(std::log(r / rms) / std::log(kReturnFar / rms), 0.0, 1.0);
}
std::vector<Vec3> returnLooks(int nMu, int nPsi, double sh) {
    const double pm = 1 + 3 * sh, pq = 1 + 2 * sh;
    std::vector<Vec3> v;
    v.reserve(static_cast<std::size_t>(nMu) * nPsi);
    for (int i = 0; i < nMu; i++) {
        const double t = (i + 0.5) / nMu, mu = std::pow(t, pm), s = std::sqrt(1 - mu * mu);
        for (int j = 0; j < nPsi; j++) {
            const double w = 2 * (j + 0.5) / nPsi - 1, p = kPi * (1 + w * std::pow(std::fabs(w), pq - 1));   // crowded towards the hole (psi = pi)
            v.push_back(Vec3{s * std::cos(p), -mu, s * std::sin(p)});       // towards where the light comes from, above the disc (-e_theta is up)
        }
    }
    return v;
}

std::vector<double> returnWeights(int nMu, int nPsi, double sh) {
    const double pm = 1 + 3 * sh, pq = 1 + 2 * sh;
    std::vector<double> w;
    w.reserve(static_cast<std::size_t>(nMu) * nPsi);
    for (int i = 0; i < nMu; i++) {
        const double t = (i + 0.5) / nMu, w0 = 2 * pm * std::pow(t, 2 * pm - 1);
        for (int j = 0; j < nPsi; j++) { const double v = 2 * (j + 0.5) / nPsi - 1; w.push_back(w0 * pq * std::pow(std::fabs(v), pq - 1)); }
    }
    return w;
}
double returnNode(double a, int k, int nodes) {
    const double rms = rmsOf(a), x = double(k) / (nodes - 1);
    return rms * std::pow(kReturnFar / rms, x * x);                         // even in (ln(r / r_ms))^(1/2): crowded at r_ms, where f_o bends
}

std::vector<double> returnPsiChi(double a, double r, const std::vector<Vec3>& looks) {
    const KerrMetric m = kerrMetric(std::fabs(a), r, kPi / 2);            // 0.109.0: the hole at |a|, the gas's Omega signed (BPT (2.16))
    const double Om = (a < 0 ? -1.0 : 1.0) / (r * std::sqrt(r) + a), V = (Om - m.omega) * m.varpi / m.alpha;   // the gas's speed against the FIDO, along e_phi
    std::vector<double> pc;
    pc.reserve(2 * looks.size());
    for (const Vec3& N : looks) {
        const Vec3 nF = aberrate(N, V, Vec3{0, 0, 1});                     // the light's direction of motion in the FIDO's frame
        const Vec3 L{-nF.x, -nF.y, -nF.z};                                  // the FIDO's look
        const double psi = std::acos(std::clamp(-L.x, -1.0, 1.0));
        double chi = std::atan2(L.z, L.y);
        if (chi < 0) chi += 2 * kPi;
        pc.push_back(psi); pc.push_back(chi);
    }
    return pc;
}

ReturnHit returnHitOf(double a, double rO, double b, const double* u, int nU) {
    ReturnHit h;
    int k = 0;                                                              // the start on the plane itself, where a path reports it (at a/M = 0.99 the
    while (k < nU && u[k] > 0 && std::fabs(1 / u[k] - rO) < 1e-7 * rO) k++;   // closed forms do for some rays): left out (a true return to r_o has no measure)
    if (k >= nU || !(u[k] > 0)) return h;
    const double r = 1 / u[k];
    if (!(r >= rmsOf(a)) || !std::isfinite(r)) return h;               // inside r_ms: absorbed by the falling gas, not sent again (returning.h)
    const double aH = std::fabs(a);                                         // 0.109.0: a < 0, the gas against the hole's spin |a| (spin.h discShiftGas)
    const double g = discShiftGas(r, b, aH, a < 0) / discShiftGas(rO, b, aH, a < 0);
    h.rE = r; h.g4 = g * g * g * g;
    return h;
}

std::vector<ReturnHit> returnRaysCpu(double a, double rO, int nMu, int nPsi) {
    const std::vector<double> pc = returnPsiChi(a, rO, returnLooks(nMu, nPsi, returnShare(a, rO)));
    const Camera cam{rO, kPi / 2, 0};
    std::vector<ReturnHit> out(pc.size() / 2);
    const int nT = std::max(1u, std::thread::hardware_concurrency());
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (;;) {
            const std::size_t k = next.fetch_add(64);
            if (k >= out.size()) return;
            for (std::size_t i = k; i < std::min(out.size(), k + 64); i++) {
                const SpinHit h = spinRayClosed(std::fabs(a), cam, pc[2 * i], pc[2 * i + 1], 1e-10);
                out[i] = returnHitOf(a, rO, h.b, h.u, kSpinCross);
            }
        }
    };
    std::vector<std::thread> th;
    for (int t = 1; t < nT; t++) th.emplace_back(work);
    work();
    for (std::thread& t : th) t.join();
    return out;
}

double ReturnFlux::foAt(double r) const {
    if (lr.empty()) return 0;
    const double l = std::log(r);
    if (l <= lr.front()) return fo.front();
    if (l >= lr.back()) return fo.back();
    const auto it = std::upper_bound(lr.begin(), lr.end(), l);
    const std::size_t i = static_cast<std::size_t>(it - lr.begin()) - 1;
    const double t = (l - lr[i]) / (lr[i + 1] - lr[i]);
    return fo[i] + t * (fo[i + 1] - fo[i]);
}
double ReturnFlux::fluxAt(double r) const {
    if (!(r >= rms) || lr.empty()) return 0;
    return foAt(r) * 3 / (8 * kPi * r * r * r);
}
double ReturnFlux::sAt(double r) const {
    if (lr.empty() || s.size() != lr.size()) return 0;
    const double l = std::log(r);
    if (l <= lr.front()) return s.front();
    if (l >= lr.back()) return s.back();
    const auto it = std::upper_bound(lr.begin(), lr.end(), l);
    const std::size_t i = static_cast<std::size_t>(it - lr.begin()) - 1;
    const double t = (l - lr[i]) / (lr[i + 1] - lr[i]);
    return s[i] + t * (s[i + 1] - s[i]);
}
double ReturnFlux::dfgAt(double r) const {
    if (dfg.empty() || !(r >= rIn)) return 0;
    const double x = (std::log(r) - dfgL0) / dfgDl;
    if (x >= static_cast<double>(dfg.size() - 1)) return dfg.back();
    const std::size_t i = static_cast<std::size_t>(std::max(x, 0.0));
    const double t = x - static_cast<double>(i);
    return dfg[i] + t * (dfg[i + 1] - dfg[i]);
}
double ReturnFlux::fgAt(double r) const { return r >= rIn ? returnFg(a, r) + dfgAt(r) : 0.0; }
double ReturnFlux::addedAt(double r) const {
    if (!(r >= rms) || lr.empty()) return 0;
    if (r < rIn) return -discFlux(r, a);                                    // (the falling gas between r_ms and r_in: dark)
    return (foAt(r) + dfgAt(r)) * 3 / (8 * kPi * r * r * r);
}

ReturnFlux returnSolve(double a, const std::vector<std::vector<ReturnHit>>& hits, const std::vector<std::vector<double>>& weights,
                       const std::vector<std::vector<double>>& cosPsi, double tol) {
    ReturnFlux F;
    F.a = a; F.rp = horizon(std::fabs(a)); F.rms = rmsOf(a); F.rIn = F.rms;
    const int n = static_cast<int>(hits.size());
    struct W { double w, c, r, fg; };
    std::vector<std::vector<W>> rays(hits.size());
    std::vector<double> r3(hits.size());
    for (int k = 0; k < n; k++) {
        const double r = returnNode(a, k, n);
        F.lr.push_back(std::log(r));
        r3[std::size_t(k)] = r * r * r / std::max<std::size_t>(1, hits[std::size_t(k)].size());   // r_o^3 / N
        const std::vector<ReturnHit>& H = hits[std::size_t(k)];
        const std::vector<double>* C = std::size_t(k) < cosPsi.size() && cosPsi[std::size_t(k)].size() == H.size() ? &cosPsi[std::size_t(k)] : nullptr;
        for (std::size_t q = 0; q < H.size(); q++)
            if (H[q].rE > 0) rays[std::size_t(k)].push_back(W{weights[std::size_t(k)][q] * H[q].g4 / (H[q].rE * H[q].rE * H[q].rE), C ? (*C)[q] : 0.0, H[q].rE, returnFg(a, H[q].rE)});
    }
    F.fo.assign(hits.size(), 0.0);
    F.s.assign(hits.size(), 0.0);
    // 0.110.0: (8b) on the fine grid from r_in (A11) with the current s: f_g - f_g0 = -f_g0(r_in) - (3/2) r^-1/2 C^-1 Int_rin^r D^1/2 s d ln r' (trapezoids)
    const double lTop = std::log(1e5);
    const auto torque = [&] {
        const double sMs = F.s.empty() ? 0.0 : F.s.front();
        // (A11); s(r_ms) < 0 would put the edge inside the last stable orbit, where no circular orbit holds: the edge stays at r_ms then
        F.rIn = F.rms + std::max(0.0, 1.5 * std::sqrt(F.rms) * std::sqrt(std::max(returnD(a, F.rms), 0.0)) * sMs);
        F.dfgL0 = std::log(F.rIn); F.dfgDl = (lTop - F.dfgL0) / (kReturnDfgN - 1);
        F.dfg.assign(kReturnDfgN, 0.0);
        const double fIn = returnFg(a, F.rIn);
        double I = 0, prev = 0;
        for (int i = 0; i < kReturnDfgN; i++) {
            const double r = std::exp(F.dfgL0 + i * F.dfgDl), g = std::sqrt(std::max(returnD(a, r), 0.0)) * F.sAt(r);
            if (i > 0) I += 0.5 * (prev + g) * F.dfgDl;
            prev = g;
            F.dfg[std::size_t(i)] = -fIn - 1.5 / (std::sqrt(r) * returnC(a, r)) * I;
        }
    };
    torque();
    for (int it = 0; it < 500; it++) {
        std::vector<double> nx(hits.size(), 0.0), ns(hits.size(), 0.0);
        double ch = 0;
        for (int k = 0; k < n; k++) {
            double s = 0, sc = 0;
            for (const W& w : rays[std::size_t(k)]) {
                if (!(w.r >= F.rIn)) continue;                              // (0.110.0: the falling gas inside r_in sends nothing back)
                const double x = w.w * (w.fg + F.dfgAt(w.r) + F.foAt(w.r));
                s += x; sc += w.c * x;
            }
            nx[std::size_t(k)] = r3[std::size_t(k)] * s;
            ns[std::size_t(k)] = r3[std::size_t(k)] * sc;
            ch = std::max({ch, std::fabs(nx[std::size_t(k)] - F.fo[std::size_t(k)]), std::fabs(ns[std::size_t(k)] - F.s[std::size_t(k)])});
        }
        F.fo = nx; F.s = ns;
        torque();
        F.iterations = it + 1;
        if (ch < tol) break;
    }
    return F;
}

ReturnFlux returnFluxCpu(double a, int nodes, int nMu, int nPsi) {
    std::vector<std::vector<ReturnHit>> hits(static_cast<std::size_t>(nodes));
    std::vector<std::vector<double>> w(static_cast<std::size_t>(nodes)), c(static_cast<std::size_t>(nodes));
    for (int k = 0; k < nodes; k++) {
        const double r = returnNode(a, k, nodes);
        hits[std::size_t(k)] = returnRaysCpu(a, r, nMu, nPsi);
        w[std::size_t(k)] = returnWeights(nMu, nPsi, returnShare(a, r));
        c[std::size_t(k)] = returnCosPsi(a, returnLooks(nMu, nPsi, returnShare(a, r)));
    }
    return returnSolve(a, hits, w, c);
}

namespace {
std::mutex g_storeMx;
std::deque<ReturnFlux> g_store;
std::map<double, const ReturnFlux*> g_bySpin;
}  // namespace

const ReturnFlux* returnFluxFor(double a) {
    std::lock_guard<std::mutex> lk(g_storeMx);
    const auto it = g_bySpin.find(a);
    return it != g_bySpin.end() ? it->second : nullptr;
}
void returnFluxStore(const ReturnFlux& f) {
    std::lock_guard<std::mutex> lk(g_storeMx);
    if (g_bySpin.count(f.a)) return;
    g_store.push_back(f);
    g_bySpin[f.a] = &g_store.back();
}
const ReturnFlux* returnFluxNow(double a) {
    if (const ReturnFlux* f = returnFluxFor(a)) return f;
    returnFluxStore(returnFluxCpu(a));
    return returnFluxFor(a);
}

}  // namespace blackhole
