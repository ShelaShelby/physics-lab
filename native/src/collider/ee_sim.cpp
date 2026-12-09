// 0.104.0: see ee_sim.h. Formulas: PDG 2025 Review 51 (native/data/collider/pdg2025_formulae.extract.txt).
#include "collider/ee_sim.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "collider/pdg.h"

namespace collider {

namespace {

struct Pair { int a, b; int res; double bout; int shape; };   // shape 0: fermion pair through the photon and Z; 1: vector (51.2) shape; 2: sin^2; 3: gamma gamma

Pair pairOf(Channel c) {
    switch (c) {
    case Channel::MuMu: return {kMuon, -kMuon, 0, 1, 0};
    case Channel::TauTau: return {kTau, -kTau, 0, 1, 0};
    case Channel::GammaGamma: return {kPhoton, kPhoton, 0, 1, 3};
    case Channel::JpsiEE: return {kElectron, -kElectron, kJpsi, 0.05971, 1};          // jpsi.br.ee
    case Channel::JpsiMuMu: return {kMuon, -kMuon, kJpsi, 0.05961, 1};               // jpsi.br.mumu
    case Channel::UpsEE: return {kElectron, -kElectron, kUpsilon, 0.0239, 1};         // ups.br.ee
    case Channel::UpsMuMu: return {kMuon, -kMuon, kUpsilon, 0.0248, 1};              // ups.br.mumu
    case Channel::UpsTauTau: return {kTau, -kTau, kUpsilon, 0.0260, 1};              // ups.br.tautau
    case Channel::PhiKK: return {kKPlus, -kKPlus, kPhi, 0.499, 2};                   // phi.br.KK
    case Channel::PhiKSKL: return {kKS, kKL, kPhi, 0.336, 2};                        // phi.br.KLKS
    default: return {kMuon, -kMuon, 0, 1, 0};
    }
}
double beeOf(int res) { return res == kJpsi ? 0.05971 : res == kUpsilon ? 0.0239 : res == kPhi ? kPhiBee : 0; }   // B(R -> e+ e-)

double betaOf(double sqrtS, double m) { const double q = 1 - 4 * m * m / (sqrtS * sqrtS); return q > 0 ? std::sqrt(q) : 0.0; }

// e+e- -> f fbar through the photon and the Z, massless fermions: dsigma/dcos (GeV^-2). Helicity amplitudes A_ij = 4 pi alpha Qe Qf / s +
// k^2 g_i^e g_j^f / (s - M^2 + i sqrt(s) Gamma), k^2 = 8 G_F M^2 / sqrt 2, g_L = T3 - sin^2 Q, g_R = - sin^2 Q (PDG (51.25) with its
// (s - M^2)^2 + s Gamma^2, and its L, R); dsigma/dOmega = s / (256 pi^2) [ (|A_LL|^2 + |A_RR|^2)(1 + c)^2 + (|A_LR|^2 + |A_RL|^2)(1 - c)^2 ].
// This is (51.25) for the Z alone and (51.2) at beta = 1 for the photon alone.
double bornMassless(double s, double c, double Qf, double T3f, bool photon, bool z) {
    const double Qe = -1, T3e = -0.5;
    const double M = mass(kZ), G = find(kZ)->width;
    const std::complex<double> D(s - M * M, std::sqrt(s) * G);
    const double k2 = z ? 8 * kGF * M * M / std::sqrt(2.0) : 0.0;
    const double qed = photon ? 4 * kPi * kAlpha * Qe * Qf / s : 0.0;
    const double ge[2] = {T3e - kSin2Eff * Qe, -kSin2Eff * Qe}, gf[2] = {T3f - kSin2Eff * Qf, -kSin2Eff * Qf};
    double sum = 0;
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++) {
            const std::complex<double> A = std::complex<double>(qed, 0) + k2 * ge[i] * gf[j] / D;
            const double ang = i == j ? (1 + c) * (1 + c) : (1 - c) * (1 - c);
            sum += std::norm(A) * ang;
        }
    return 2 * kPi * s / (256 * kPi * kPi) * sum;
}

// the fermion's mass kept exactly in the photon part ((51.2)); the parts with the Z massless times beta
double bornMassive(double sqrtS, double c, double mf, double Qf, double T3f, bool photon, bool z) {
    const double s = sqrtS * sqrtS, b = betaOf(sqrtS, mf);
    const double qed0 = photon ? 2 * kPi * kAlpha * kAlpha * Qf * Qf / (4 * s) * (1 + c * c) : 0.0;
    const double qed = photon ? 2 * kPi * kAlpha * kAlpha * Qf * Qf / (4 * s) * b * (1 + c * c + (1 - b * b) * (1 - c * c)) : 0.0;
    return qed + b * (bornMassless(s, c, Qf, T3f, photon, z) - qed0);
}

}  // namespace

const char* channelName(Channel c) {
    switch (c) {
    case Channel::MuMu: return "e⁺e⁻ → μ⁺μ⁻";
    case Channel::TauTau: return "e⁺e⁻ → τ⁺τ⁻";
    case Channel::GammaGamma: return "e⁺e⁻ → γγ";
    case Channel::JpsiEE: return "e⁺e⁻ → J/ψ → e⁺e⁻";
    case Channel::JpsiMuMu: return "e⁺e⁻ → J/ψ → μ⁺μ⁻";
    case Channel::UpsEE: return "e⁺e⁻ → Υ(1S) → e⁺e⁻";
    case Channel::UpsMuMu: return "e⁺e⁻ → Υ(1S) → μ⁺μ⁻";
    case Channel::UpsTauTau: return "e⁺e⁻ → Υ(1S) → τ⁺τ⁻";
    case Channel::PhiKK: return "e⁺e⁻ → φ → K⁺K⁻";
    case Channel::PhiKSKL: return "e⁺e⁻ → φ → K⁰S K⁰L";
    default: return "";
    }
}
const char* processName(Process p) {
    switch (p) {
    case Process::Natural: return "Natural mix at this energy";
    case Process::MuMu: return "e⁺e⁻ → μ⁺μ⁻";
    case Process::TauTau: return "e⁺e⁻ → τ⁺τ⁻";
    case Process::GammaGamma: return "e⁺e⁻ → γγ";
    case Process::PhiKaons: return "Displaced decays: φ → kaons (K⁰S)";
    default: return "";
    }
}
int channelResonance(Channel c) { return pairOf(c).res; }

double bwShape(double s, double M, double G) { const double d = s - M * M; return M * M * G * G / (d * d + M * M * G * G); }

double dsigmaDcos(Channel ch, double sqrtS, double c) {
    const Pair P = pairOf(ch);
    const double s = sqrtS * sqrtS;
    const double m = mass(P.a);
    if (sqrtS <= m + mass(P.b)) return 0;
    if (P.shape == 3) {                                                 // (51.8): dsigma/dOmega = alpha^2/(2s) (u^2 + t^2)/(t u) = alpha^2/s (1 + c^2)/(1 - c^2); halved: each pair once
        if (std::fabs(c) > kGammaCosMax) return 0;
        return kPi * kAlpha * kAlpha / s * (1 + c * c) / (1 - c * c);
    }
    if (P.shape == 0) return bornMassive(sqrtS, c, m, -1, -0.5, true, true);
    const double sig = sigma(ch, sqrtS);
    if (P.shape == 2) return sig * 0.75 * (1 - c * c);                  // |Y_1^1|^2 ~ sin^2: normalised on [-1, 1]
    const double b = betaOf(sqrtS, m);
    const double norm = 8.0 / 3.0 + (1 - b * b) * 4.0 / 3.0;
    return sig * (1 + c * c + (1 - b * b) * (1 - c * c)) / norm;         // (51.2)'s vector shape
}

double sigmaBorn(double sqrtS, double mf, double Qf, double T3f, bool photon, bool z) {
    if (sqrtS <= 2 * mf) return 0;
    // every term is a quadratic in c: Simpson's rule on [-1, 1] is exact
    const auto f = [&](double c) { return bornMassive(sqrtS, c, mf, Qf, T3f, photon, z); };
    return (f(-1) + 4 * f(0) + f(1)) / 3.0;
}

double sigma(Channel ch, double sqrtS) {
    const Pair P = pairOf(ch);
    if (sqrtS <= mass(P.a) + mass(P.b)) return 0;
    const double s = sqrtS * sqrtS;
    if (P.shape == 3) { const double cm = kGammaCosMax; return kPi * kAlpha * kAlpha / s * (2 * std::log((1 + cm) / (1 - cm)) - 2 * cm); }
    if (P.shape == 0) return sigmaBorn(sqrtS, mass(P.a), -1, -0.5, true, true);
    const Particle* R = find(P.res);
    const double k2 = s / 4 - kMe * kMe;                                 // the beams' c.m. momentum squared
    return 3 * kPi / k2 * beeOf(P.res) * P.bout * bwShape(s, R->mass, R->width);   // (51.1): (2J+1)/((2S1+1)(2S2+1)) 4 pi / k^2 = 3 pi / k^2
}

bool farOffPeak(Channel ch, double sqrtS) {
    const int res = pairOf(ch).res;
    if (!res) return false;
    const double M = mass(res);
    return std::fabs(sqrtS - M) > kFarOffPeak * M;
}

double interferenceBound(Channel cont, Channel res, double sqrtS) { return 2 * std::sqrt(std::max(0.0, sigma(cont, sqrtS)) * std::max(0.0, sigma(res, sqrtS))); }

Channel pickChannel(Process p, double sqrtS, Rng& r, bool& ok) {
    ok = true;
    switch (p) {
    case Process::MuMu: ok = sigma(Channel::MuMu, sqrtS) > 0; return Channel::MuMu;
    case Process::TauTau: ok = sigma(Channel::TauTau, sqrtS) > 0; return Channel::TauTau;
    case Process::GammaGamma: return Channel::GammaGamma;
    case Process::PhiKaons: {
        const double a = sigma(Channel::PhiKK, sqrtS), b = sigma(Channel::PhiKSKL, sqrtS);
        ok = a + b > 0;
        return r.uniform() * (a + b) < a ? Channel::PhiKK : Channel::PhiKSKL;
    }
    default: break;
    }
    double tot = 0, w[static_cast<int>(Channel::Count)];
    for (int i = 0; i < static_cast<int>(Channel::Count); i++) { w[i] = sigma(static_cast<Channel>(i), sqrtS); tot += w[i]; }
    if (!(tot > 0)) { ok = false; return Channel::GammaGamma; }
    double u = r.uniform() * tot;
    for (int i = 0; i < static_cast<int>(Channel::Count); i++) { if (u < w[i]) return static_cast<Channel>(i); u -= w[i]; }
    return Channel::GammaGamma;
}

void decayAll(Event& e, Rng& r) {
    for (std::size_t i = 0; i < e.parts.size(); i++) {
        const int id = e.parts[i].id;
        const Particle* P = find(id);
        if (!P || P->modes.empty()) continue;
        e.parts[i].properLength = cTau(id) * -std::log(r.uniformOpen());
        double u = r.uniform() * P->modesShare;
        const Mode* md = &P->modes.back();
        for (const Mode& m : P->modes) { if (u < m.br) { md = &m; break; } u -= m.br; }
        int ids[3];
        double ms[3];
        for (int k = 0; k < md->n; k++) { ids[k] = id < 0 ? conjugate(md->d[k]) : md->d[k]; ms[k] = mass(ids[k]); }
        P4 out[3];
        if (md->n == 2) twoBodyAtRest(P->mass, ms[0], ms[1], randomDirection(r), out[0], out[1]);
        else if (md->me == 1) { if (!vaDecayAtRest(P->mass, ms, r, out)) continue; }
        else if (!threeBodyAtRest(P->mass, ms, r, out)) continue;
        for (int k = 0; k < md->n; k++) {
            GenParticle g;
            g.id = ids[k]; g.parent = static_cast<int>(i); g.p = out[k];
            e.parts[i].kids[e.parts[i].nKids++] = static_cast<int>(e.parts.size());
            e.parts.push_back(g);
        }
    }
}

Event generate(Channel ch, double sqrtS, std::uint64_t seed) {
    Event e;
    e.sqrtS = sqrtS; e.channel = ch; e.seed = seed;
    Rng r(seed);
    const Pair P = pairOf(ch);
    const double m1 = mass(P.a), m2 = mass(P.b);
    if (sqrtS <= m1 + m2) return e;
    // the angle by accept-reject under the exact maximum of dsigma/dcos
    const double lim = P.shape == 3 ? kGammaCosMax : 1.0;
    double fmax = 0;
    if (P.shape == 3) fmax = dsigmaDcos(ch, sqrtS, lim);
    else {                                                              // a quadratic A + B c + C c^2: its largest value on [-1, 1]
        const double fm = dsigmaDcos(ch, sqrtS, -1), f0 = dsigmaDcos(ch, sqrtS, 0), fp = dsigmaDcos(ch, sqrtS, 1);
        const double B = (fp - fm) / 2, C = (fp + fm) / 2 - f0;
        fmax = std::max(fm, fp);
        if (C < 0) { const double cv = -B / (2 * C); if (cv > -1 && cv < 1) fmax = std::max(fmax, f0 + B * cv + C * cv * cv); }
    }
    double c = 0;
    for (int t = 0; t < 1000000; t++) { c = lim * (2 * r.uniform() - 1); if (dsigmaDcos(ch, sqrtS, c) >= fmax * r.uniform()) break; }
    const double ph = 2 * kPi * r.uniform(), sn = std::sqrt(std::max(0.0, 1 - c * c));
    P4 a, b;
    twoBodyAtRest(sqrtS, m1, m2, V3{sn * std::cos(ph), sn * std::sin(ph), c}, a, b);
    GenParticle ga, gb;
    ga.id = P.a; ga.p = a; gb.id = P.b; gb.p = b;
    e.parts = {ga, gb};
    decayAll(e, r);
    e.ok = true;
    return e;
}

Event generate(Process p, double sqrtS, std::uint64_t seed) {
    Rng r(seed ^ 0xA5A5A5A55A5A5A5Aull);
    bool ok = false;
    const Channel ch = pickChannel(p, sqrtS, r, ok);
    if (!ok) { Event e; e.sqrtS = sqrtS; e.seed = seed; e.channel = ch; return e; }
    return generate(ch, sqrtS, seed);
}

Event single(int id, const V3& p, std::uint64_t seed) {
    Event e;
    e.seed = seed;
    Rng r(seed);
    GenParticle g;
    g.id = id; g.p = fromMomentum(p, mass(id));
    e.parts = {g};
    e.sqrtS = g.p.E;
    decayAll(e, r);
    e.ok = true;
    return e;
}

}  // namespace collider
