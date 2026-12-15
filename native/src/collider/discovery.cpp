// 0.105.0: see discovery.h.
#include "collider/discovery.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <cstdio>

#include "collider/detector.h"
#include "collider/pdg.h"

namespace collider {

namespace {

double gaussian(Rng& r) {
    const double u1 = std::max(1e-15, r.uniformOpen());
    const double u2 = r.uniform();
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2);
}

std::uint32_t samplePoisson(double mu, Rng& r) {
    if (!(mu > 0.0) || !std::isfinite(mu)) return 0u;
    if (mu < 30.0) {
        const double L = std::exp(-mu);
        double p = 1.0;
        std::uint32_t k = 0;
        do {
            k++;
            p *= r.uniformOpen();
        } while (p > L && k < 1000u);
        return k - 1u;
    }
    const double x = mu + std::sqrt(mu) * gaussian(r);
    return x > 0.0 ? static_cast<std::uint32_t>(std::llround(x)) : 0u;
}

// 0.118.0: the field scales the tracker's terms (bRef / B, B at least 0.01 T), photons take the ECAL's terms and neutral hadrons the HCAL's, then the
// direction is turned by Gaussian errors in theta (kept in [0, pi]) and phi
P4 smearParticle(int id, const P4& p, const ResolutionParams& rp, double B, Rng& r) {
    const int q = charge(id);
    const double m = mass(id);
    P4 o;
    if (q != 0) {
        const double k = rp.bRef / std::max(0.01, std::fabs(B));
        const double relSig = std::hypot(rp.trackA * p.pt(), rp.trackB) * k;
        const double f = std::max(0.05, 1.0 + gaussian(r) * relSig);
        const double px = p.px * f, py = p.py * f, pz = p.pz * f;
        o = {std::sqrt(px * px + py * py + pz * pz + m * m), px, py, pz};
    } else {
        const bool em = kind(id) == Kind::Photon;
        const double st = em ? rp.calStoch : rp.hadStoch, co = em ? rp.calConst : rp.hadConst;
        const double E0 = std::max(1e-9, p.E);
        const double relSig = std::hypot(st / std::sqrt(std::max(0.01, E0)), co);
        const double E = std::max(m, E0 * std::max(0.05, 1.0 + gaussian(r) * relSig));
        const double pm0 = p.p();
        const double pm = std::sqrt(std::max(0.0, E * E - m * m));
        const double f = pm0 > 0.0 ? pm / pm0 : 0.0;
        o = {E, p.px * f, p.py * f, p.pz * f};
    }
    const double pm = o.p();
    if (!(pm > 0.0)) return o;
    double th = std::acos(std::max(-1.0, std::min(1.0, o.pz / pm))) + rp.sigTheta * gaussian(r);
    th = std::fabs(th);
    if (th > kPi) th = 2 * kPi - th;
    const double ph = std::atan2(o.py, o.px) + rp.sigPhi * gaussian(r);
    const double sn = std::sin(th);
    return {o.E, pm * sn * std::cos(ph), pm * sn * std::sin(ph), pm * std::cos(th)};
}

}  // namespace

const char* scanWindowName(ScanWindow w) {
    switch (w) {
    case ScanWindow::Phi: return "φ(1020)";
    case ScanWindow::Jpsi: return "J/ψ";
    case ScanWindow::Upsilon: return "Υ(1S)";
    case ScanWindow::Z: return "Z⁰";
    case ScanWindow::WW: return "W⁺W⁻ threshold";
    default: return "";
    }
}

const char* resolutionName(Resolution r) {
    return r == Resolution::Measured ? "Measured resolution" : "Ideal detector";
}

void windowRange(ScanWindow w, int& pdgId, double& M, double& G, double& eMin, double& eMax) {
    switch (w) {
    case ScanWindow::Phi: pdgId = kPhi; break;
    case ScanWindow::Jpsi: pdgId = kJpsi; break;
    case ScanWindow::Upsilon: pdgId = kUpsilon; break;
    case ScanWindow::Z:
    default: pdgId = kZ; break;
    }
    const Particle* P = find(pdgId);
    M = P ? P->mass : 91.1880;
    G = P ? P->width : 2.4955;
    eMin = std::max(0.01, M - 4.0 * G);
    eMax = M + 4.0 * G;
    if (w == ScanWindow::WW) { pdgId = kW; M = 2 * mass(kW); G = find(kW)->width; eMin = kWWScanMin; eMax = kSqrtSMax; }
}

double sigmaProcessNb(Process p, double sqrtS) {
    double sum = 0.0;
    switch (p) {
    case Process::MuMu: sum = sigma(Channel::MuMu, sqrtS); break;
    case Process::TauTau: sum = sigma(Channel::TauTau, sqrtS); break;
    case Process::GammaGamma: sum = sigma(Channel::GammaGamma, sqrtS); break;
    case Process::PhiKaons: sum = sigma(Channel::PhiKK, sqrtS) + sigma(Channel::PhiKSKL, sqrtS); break;
    case Process::Hadrons: sum = sigma(Channel::QQbar, sqrtS); break;
    case Process::Bhabha: sum = sigma(Channel::Bhabha, sqrtS); break;
    case Process::WW: sum = sigma(Channel::WW, sqrtS); break;
    case Process::Natural:
    default:
        for (int i = 0; i < static_cast<int>(Channel::Count); i++)
            if (inNaturalMix(static_cast<Channel>(i))) sum += sigma(static_cast<Channel>(i), sqrtS);
        break;
    }
    return sum * kGeV2mb * 1e6;
}

void defaultMassRange(Process p, double sqrtS, double& massMin, double& massMax) {
    const double s = std::max(0.1, sqrtS);
    const bool hasTau = (p == Process::TauTau) || (p == Process::Natural && s > 2.0 * mass(kTau));
    // 0.107.1: the kaons decay (K0S -> pi pi, K+- -> mu nu, ...), so the two most energetic visible particles have a mass well below sqrt(s).
    // From 0.85 sqrt(s), about 98 % of phi -> kaons events fell below the histogram.
    int id = 0;
    double M = 0, G = 0, e0 = 0, e1 = 0;
    windowRange(ScanWindow::Phi, id, M, G, e0, e1);
    const bool hasKaons = (p == Process::PhiKaons) || (p == Process::Natural && s <= e1);
    if (hasTau || hasKaons) {
        massMin = 0.0;
        massMax = 1.15 * s;
    } else {
        massMin = 0.85 * s;
        massMax = 1.15 * s;
    }
}

std::string energyText(double gev) {
    const double a = std::fabs(gev);
    double v = gev;
    const char* unit = " GeV";
    if (a > 0 && a < 1e-3) { v = gev * 1e6; unit = " keV"; }
    else if (a > 0 && a < 1) { v = gev * 1e3; unit = " MeV"; }
    char b[64];
    std::snprintf(b, sizeof b, "%.4g", v);
    return std::string(b) + unit;
}

std::vector<std::string> axisTickLabels(double lo, double hi, int n) {
    std::vector<std::string> out;
    if (n < 1) n = 1;
    const double step = (hi - lo) / n;
    int d = 0;
    while (d < 9 && 0.5 * std::pow(10.0, -d) > std::fabs(step) / 20.0) d++;     // the rounding error at most a twentieth of a step
    char b[64];
    for (int i = 0; i <= n; i++) {
        std::snprintf(b, sizeof b, "%.*f", d, lo + (hi - lo) * i / n);
        out.push_back(b);
    }
    return out;
}

double isrL(double s) { return std::log(s / (kMe * kMe)); }
double isrBeta(double s, double alpha) { return 2.0 * alpha / kPi * (isrL(s) - 1.0); }
double isrDelta(double s, double alpha) { return 1.0 + alpha / kPi * (1.5 * isrL(s) + kPi * kPi / 3.0 - 2.0); }

double isrConvolve(double sqrtS, const std::function<double(double)>& sigma0, double alpha, int nodes) {
    const double s = sqrtS * sqrtS;
    const double b = isrBeta(s, alpha), d = isrDelta(s, alpha);
    if (!(b > 0.0) || nodes < 1) return sigma0(sqrtS);
    const double uMax = std::pow(kIsrXMax, b), h = uMax / nodes, invB = 1.0 / b;
    double sum = 0.0;
    for (int k = 0; k < nodes; k++) {
        const double u = (k + 0.5) * h;
        const double x = std::pow(u, invB);
        const double w = d - 0.5 * (2.0 - x) * (x / u);          // W(s,x) dx = [Delta - (1/2)(2 - x) x^(1 - beta)] du, x^(1 - beta) = x / u
        sum += w * sigma0(sqrtS - sqrtS * x / (1.0 + std::sqrt(1.0 - x)));   // sqrt(s (1 - x)), written as a shift as the GPU does
    }
    return sum * h;
}

double sigmaProcessIsrNb(Process p, double sqrtS, double alpha, int nodes) {
    return isrConvolve(sqrtS, [p](double e) { return sigmaProcessNb(p, e); }, alpha, nodes);
}

void spreadNode(double E, double sigmaE, double M, double G, int k, double& Ek, double& wk, bool uniform) {
    if (uniform) {
        const double dz = 2 * kSpreadSigmas / kSpreadNodes, z = -kSpreadSigmas + (k + 0.5) * dz;
        Ek = E + sigmaE * z;
        wk = std::exp(-0.5 * z * z) / std::sqrt(2 * kPi) * dz;
        return;
    }
    const double hw = 0.5 * G;
    const double v0 = std::asinh((E - kSpreadSigmas * sigmaE - M) / hw), v1 = std::asinh((E + kSpreadSigmas * sigmaE - M) / hw);
    const double dv = (v1 - v0) / kSpreadNodes, v = v0 + (k + 0.5) * dv;
    const double sh = std::sinh(v);
    Ek = M + hw * sh;
    const double z = (Ek - E) / sigmaE;
    wk = std::exp(-0.5 * z * z) / (sigmaE * std::sqrt(2 * kPi)) * hw * std::cosh(v) * dv;
}
double spreadConvolve(double E, double sigmaE, double M, double G, const std::function<double(double)>& sigma0, bool uniform) {
    if (!(sigmaE > 0.0)) return sigma0(E);
    double sum = 0;
    for (int k = 0; k < kSpreadNodes; k++) { double Ek = 0, wk = 0; spreadNode(E, sigmaE, M, G, k, Ek, wk, uniform); if (Ek > 0.0) sum += wk * sigma0(Ek); }
    return sum;
}

namespace {
// the straight path (m) from x0 along the unit direction d to the surface of the closed cylinder c (0 if x0 is not inside)
double pathToSurface(const V3& x0, const V3& d, const Cyl& c) {
    const double r2 = x0.x * x0.x + x0.y * x0.y;
    if (r2 >= c.r * c.r || std::fabs(x0.z) >= c.h) return 0.0;
    double t = 1e30;
    const double a = d.x * d.x + d.y * d.y;
    if (a > 0.0) {                                               // the barrel: |x0_T + t d_T| = r
        const double bh = x0.x * d.x + x0.y * d.y;
        t = (-bh + std::sqrt(std::max(0.0, bh * bh + a * (c.r * c.r - r2)))) / a;
    }
    if (d.z > 0.0) t = std::min(t, (c.h - x0.z) / d.z);         // the end caps
    else if (d.z < 0.0) t = std::min(t, (-c.h - x0.z) / d.z);
    return t;
}
}  // namespace

double pairMassEvent(const Event& e, Resolution res, const ResolutionParams& rp, Rng& r, double B) {
    if (!e.ok || e.parts.empty()) return 0.0;
    const auto stopCyl = [](int id) -> const Cyl& {              // as detector.cpp's stopOf
        switch (kind(id)) {
        case Kind::Electron:
        case Kind::Photon: return kEcalIn;
        case Kind::ChargedHadron:
        case Kind::NeutralHadron: return kHcalIn;
        default: return kMuonOut;
        }
    };
    std::vector<P4> labP(e.parts.size());
    std::vector<V3> vertex(e.parts.size(), V3{0, 0, 0});
    std::vector<bool> decayed(e.parts.size(), false);
    std::vector<std::pair<int, P4>> vis;
    vis.reserve(e.parts.size());
    for (std::size_t i = 0; i < e.parts.size(); i++) {
        const GenParticle& g = e.parts[i];
        if (g.parent < 0) {
            labP[i] = g.p;
        } else {
            const std::size_t par = static_cast<std::size_t>(g.parent);
            if (!decayed[par]) continue;
            const double pm = mass(e.parts[par].id);
            labP[i] = pm > 0.0 ? boostFromRest(g.p, labP[par], pm) : g.p;
            const GenParticle& gp = e.parts[par];
            const double pp = labP[par].p();
            const double parLen = pm > 0.0 ? pp / pm * gp.properLength : 0.0;
            if (pp > 0.0) vertex[i] = {vertex[par].x + labP[par].px / pp * parLen, vertex[par].y + labP[par].py / pp * parLen, vertex[par].z + labP[par].pz / pp * parLen};
            else vertex[i] = vertex[par];
        }
        const double m = mass(g.id);
        const double dLen = (g.nKids > 0 && g.properLength > 0.0 && m > 0.0) ? (labP[i].p() / m * g.properLength) : 1e30;
        const double pAbs = labP[i].p();
        const double stop = pAbs > 0.0 ? pathToSurface(vertex[i], V3{labP[i].px / pAbs, labP[i].py / pAbs, labP[i].pz / pAbs}, stopCyl(g.id)) : 0.0;
        if (g.nKids > 0 && dLen < stop) {
            decayed[i] = true;
            continue;
        }
        if (kind(g.id) != Kind::Neutrino) {
            P4 p = labP[i];
            if (res == Resolution::Measured) p = smearParticle(g.id, p, rp, B, r);
            vis.push_back({g.id, p});
        }
    }
    if (vis.size() < 2) return 0.0;
    int a = -1, b = -1;
    for (int i = 0; i < static_cast<int>(vis.size()); i++) {
        if (a < 0 || vis[static_cast<std::size_t>(i)].second.E > vis[static_cast<std::size_t>(a)].second.E) { b = a; a = i; }
        else if (b < 0 || vis[static_cast<std::size_t>(i)].second.E > vis[static_cast<std::size_t>(b)].second.E) b = i;
    }
    return (vis[static_cast<std::size_t>(a)].second + vis[static_cast<std::size_t>(b)].second).m();
}

BurstResult runBurstCpu(const BurstInput& in) {
    BurstResult out;
    out.in = in;
    out.nBins = std::max(4, std::min(512, in.nBins));
    if (in.massMax > in.massMin) {
        out.massMin = in.massMin;
        out.massMax = in.massMax;
    } else {
        defaultMassRange(in.process, in.sqrtS, out.massMin, out.massMax);
    }
    out.bins.assign(static_cast<std::size_t>(out.nBins), 0u);
    const double span = out.massMax - out.massMin;
    const int n = std::max(0, in.count);
    for (int i = 0; i < n; i++) {
        const std::uint64_t evSeed = in.seed + static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ull + 1ull;
        const Event ev = generate(in.process, in.sqrtS, evSeed, false);   // (0.129.0: no W pairs in the pair-mass histogram)
        if (!ev.ok) continue;
        out.channelCounts[static_cast<int>(ev.channel)]++;
        Rng smearRng(evSeed ^ 0xD1B54A32D192ED03ull);
        const double m = pairMassEvent(ev, in.resolution, in.resParams, smearRng, in.B);
        out.total++;
        const double delta = m - out.meanMass;
        out.meanMass += delta / static_cast<double>(out.total);
        out.m2 += delta * (m - out.meanMass);
        if (m < out.massMin) out.underflow++;
        else if (m >= out.massMax) out.overflow++;
        else {
            const int b = std::min(out.nBins - 1, std::max(0, static_cast<int>((m - out.massMin) / span * out.nBins)));
            out.bins[static_cast<std::size_t>(b)]++;
        }
    }
    if (out.total > 0) {
        out.stdMass = std::sqrt(std::max(0.0, out.m2 / static_cast<double>(out.total)));
    }
    out.usedGpu = false;
    return out;
}

void mergeBurst(BurstResult& accum, const BurstResult& batch) {
    if (accum.total == 0 || accum.nBins != batch.nBins || accum.massMin != batch.massMin || accum.massMax != batch.massMax) {
        accum = batch;
        return;
    }
    for (int i = 0; i < accum.nBins; i++) accum.bins[static_cast<std::size_t>(i)] += batch.bins[static_cast<std::size_t>(i)];
    accum.underflow += batch.underflow;
    accum.overflow += batch.overflow;
    const double nA = static_cast<double>(accum.total);
    const double nB = static_cast<double>(batch.total);
    accum.total += batch.total;
    for (int i = 0; i < static_cast<int>(Channel::Count); i++) accum.channelCounts[i] += batch.channelCounts[i];
    if (nA > 0.0 && nB > 0.0) {
        const double delta = batch.meanMass - accum.meanMass;
        const double n = nA + nB;
        accum.m2 = accum.m2 + batch.m2 + delta * delta * nA * nB / n;
        accum.meanMass = (accum.meanMass * nA + batch.meanMass * nB) / n;
        accum.stdMass = std::sqrt(std::max(0.0, accum.m2 / n));
    }
    accum.usedGpu = batch.usedGpu;
}

ScanResult runScanCpu(const ScanInput& in) {
    ScanResult out;
    out.in = in;
    double eMin = 0.0, eMax = 0.0;
    windowRange(in.window, out.resonanceId, out.pdgMass, out.pdgWidth, eMin, eMax);
    const int nPts = std::max(5, std::min(256, in.nPoints));
    const double peakSig = sigmaProcessNb(in.process, out.pdgMass);
    const int target = std::max(10, in.targetPeakCounts);
    out.lumiNbInv = peakSig > 0.0 ? static_cast<double>(target) / peakSig : 1.0;
    out.points.resize(static_cast<std::size_t>(nPts));
    // 0.123.0: each point's cross section first, the points shared among a few threads when ISR or the beam spread makes them costly (a Z0 scan with ISR of the
    // natural mix: 41 x 2,048 Born sums, about 0.7 s on one core of the build machine; response.collider_isr_scan runs it before the card's check has passed).
    // Each point is still worked out whole by one thread, and the counts are drawn afterwards in the old order from the one generator: bit for bit the same.
    std::vector<double> sigs(static_cast<std::size_t>(nPts), 0.0);
    const auto sigAt = [&](int i) {
        const double f = static_cast<double>(i) / static_cast<double>(nPts - 1);
        const double E = eMin + (eMax - eMin) * f;
        const auto born = [&](double e) { return in.isr ? sigmaProcessIsrNb(in.process, e) : sigmaProcessNb(in.process, e); };
        sigs[static_cast<std::size_t>(i)] = in.beamSpread > 0.0 ? spreadConvolve(E, in.beamSpread, out.pdgMass, out.pdgWidth, born, in.window == ScanWindow::WW) : born(E);
    };
    const int threads = (in.isr || in.beamSpread > 0.0) ? std::max(1, std::min(nPts, static_cast<int>(std::thread::hardware_concurrency()))) : 1;
    if (threads <= 1) for (int i = 0; i < nPts; i++) sigAt(i);
    else {
        std::vector<std::thread> pool;
        for (int t = 1; t < threads; t++) pool.emplace_back([&, t] { for (int i = t; i < nPts; i += threads) sigAt(i); });
        for (int i = 0; i < nPts; i += threads) sigAt(i);
        for (std::thread& th : pool) th.join();
    }
    Rng r(in.seed ^ 0x517CC1B727220A95ull);
    for (int i = 0; i < nPts; i++) {
        const double f = static_cast<double>(i) / static_cast<double>(nPts - 1);
        const double E = eMin + (eMax - eMin) * f;
        const double sig = sigs[static_cast<std::size_t>(i)];
        const double mu = sig * out.lumiNbInv;
        const std::uint32_t k = samplePoisson(mu, r);
        ScanPoint pt;
        pt.sqrtS = E;
        pt.sigmaTheoryNb = sig;
        pt.counts = k;
        pt.sigmaMeasNb = static_cast<double>(k) / out.lumiNbInv;
        pt.sigmaErrNb = std::sqrt(std::max(1.0, static_cast<double>(k))) / out.lumiNbInv;
        out.points[static_cast<std::size_t>(i)] = pt;
        out.totalCounts += k;
    }
    out.usedGpu = false;
    return out;
}

}  // namespace collider
