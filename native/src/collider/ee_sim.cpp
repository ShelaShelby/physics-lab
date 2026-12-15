// 0.104.0: see ee_sim.h. Formulas: PDG 2025 Review 51 (native/data/collider/pdg2025_formulae.extract.txt).
#include "collider/ee_sim.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "collider/pdg.h"
#include "collider/ww.h"

namespace collider {

namespace {

struct Pair { int a, b; int res; double bout; int shape; };   // shape 0: fermion pair through the photon and Z; 1: vector (51.2) shape; 2: sin^2; 3: gamma gamma;
                                                                  // 0.118.0: 4 Bhabha, 5 q qbar, 6 nu nubar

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
    case Channel::Bhabha: return {kElectron, -kElectron, 0, 1, 4};                   // 0.118.0
    case Channel::QQbar: return {0, 0, 0, 1, 5};                                     // 0.118.0: hadrons (fragment)
    case Channel::NuNu: return {kNuMu, -kNuMu, 0, 1, 6};                             // 0.118.0: the kind is picked per event
    case Channel::WW: return {kW, -kW, 0, 1, 7};                                     // 0.129.0: collider/ww.h
    default: return {kMuon, -kMuon, 0, 1, 0};
    }
}
double beeOf(int res) { return res == kJpsi ? 0.05971 : res == kUpsilon ? 0.0239 : res == kPhi ? kPhiBee : 0; }   // B(R -> e+ e-)

double betaOf(double sqrtS, double m) { const double q = 1 - 4 * m * m / (sqrtS * sqrtS); return q > 0 ? std::sqrt(q) : 0.0; }

// 0.118.0: the vector and axial parts of the final current with the mass kept (see bornVA in ee_sim.h). Per electron helicity i (L, R):
// V_i = e^2 Qe Qf / s (1 + R_J/psi + R_Upsilon) + k^2 g_i^e v_f / D, A_i = k^2 g_i^e a_f / D, v_f = (g_L^f + g_R^f) / 2, a_f = (g_L^f - g_R^f) / 2,
// e^2 = 4 pi alpha(s). For massless f this is the helicity sum above (V +- A = the L, R amplitudes). With the mass:
// dsigma/dOmega = s beta / (256 pi^2) sum_i [ 2 |V_i|^2 (2 - beta^2 + beta^2 c^2) + 2 |A_i|^2 beta^2 (1 + c^2) +- 8 beta c Re(V_i A_i*) ] (+ for L, - for R):
// the photon alone gives (51.2), dsigma/dOmega = alpha^2 / 4s beta [1 + c^2 + (1 - beta^2) sin^2]; integrated, the vector part goes as beta (3 - beta^2) / 2
// and the axial part as beta^3.
// R_V (vmd): a narrow vector meson in the photon's self-energy, from R_res = (9 pi / alpha^2) M Gamma_ee delta(z - M^2) (Actis et al. 2010, Eq. (24))
// in the dispersion integral (21): R_V(s) = (3 s / (alpha M)) sqrt(Gamma_ee Gamma_mumu) / (s - M^2 + i M Gamma). Its square alone at s = M^2 is (51.1)'s
// peak; below the peak Re R_V < 0 (the dip), above it > 0.
std::complex<double> vmdTerm(double s, int res, double bmumu) {
    const Particle* R = find(res);
    const double M = R->mass, G = R->width;
    const double gee = beeOf(res) * G, gmm = bmumu * G;
    return std::complex<double>(3 * s / (kAlpha * M) * std::sqrt(gee * gmm), 0) / std::complex<double>(s - M * M, M * G);
}
double bornVAc(double sqrtS, double c, double mf, double Qf, double T3f, double Nc, bool photon, bool z, bool vmd) {
    const double s = sqrtS * sqrtS, b = betaOf(sqrtS, mf);
    if (!(b > 0)) return 0;
    const double Qe = -1, T3e = -0.5;
    const double M = mass(kZ), G = find(kZ)->width;
    const std::complex<double> D(s - M * M, sqrtS * G);
    const double k2 = z ? 8 * kGF * M * M / std::sqrt(2.0) : 0.0;
    std::complex<double> qed = photon ? std::complex<double>(4 * kPi * alphaQED(s) * Qe * Qf / s, 0) : 0.0;
    if (photon && vmd) qed *= 1.0 + vmdTerm(s, kJpsi, 0.05961) + vmdTerm(s, kUpsilon, 0.0248);   // jpsi.br.mumu, ups.br.mumu
    const double ge[2] = {T3e - kSin2Eff * Qe, -kSin2Eff * Qe};
    const double gL = T3f - kSin2Eff * Qf, gR = -kSin2Eff * Qf, vf = 0.5 * (gL + gR), af = 0.5 * (gL - gR);
    double sum = 0;
    for (int i = 0; i < 2; i++) {
        const std::complex<double> V = qed + k2 * ge[i] * vf / D, A = k2 * ge[i] * af / D;
        sum += 2 * std::norm(V) * (2 - b * b + b * b * c * c) + 2 * std::norm(A) * b * b * (1 + c * c) + (i == 0 ? 8.0 : -8.0) * b * c * std::real(V * std::conj(A));
    }
    return Nc * 2 * kPi * s * b / (256 * kPi * kPi) * sum;
}

// u = 1 / (1 - c) turns the t channel's 1 / (1 - c)^2 into a flat integrand: 20-point Gauss-Legendre in u (nodes: the positive half, symmetric)
const double kGlX[10] = {0.076526521133497338, 0.22778585114164507, 0.37370608871541955, 0.51086700195082713, 0.63605368072651502,
                         0.7463319064601508, 0.83911697182221878, 0.91223442825132595, 0.96397192727791381, 0.993128599185095};
const double kGlW[10] = {0.15275338713072628, 0.14917298647260424, 0.1420961093183824, 0.13168863844917689, 0.11819453196151861,
                         0.10193011981724071, 0.083276741576704713, 0.06267204833410879, 0.040601429800386446, 0.017614007139150893};
double sigmaBhabha(double sqrtS) {
    const double u0 = 1 / (1 + kBhabhaCosMax), u1 = 1 / (1 - kBhabhaCosMax), m = 0.5 * (u0 + u1), h = 0.5 * (u1 - u0);
    double sum = 0;
    for (int k = 0; k < 10; k++)
        for (int sg = -1; sg <= 1; sg += 2) {
            const double u = m + sg * h * kGlX[k];
            sum += kGlW[k] * bhabhaDsdc(sqrtS, 1 - 1 / u) / (u * u);
        }
    return sum * h;
}

// the quarks (PDG numbers 1 d, 2 u, 3 s, 4 c, 5 b): charge, T3
const double kQq[6] = {0, -1.0 / 3, 2.0 / 3, -1.0 / 3, 2.0 / 3, -1.0 / 3};
const double kT3q[6] = {0, -0.5, 0.5, -0.5, 0.5, -0.5};
const double kQcd = 1 + kAlphaS / kPi;   // (the quark loops of alpha's running, hadPert: alpha_s held at its M_Z value there)

// the one-loop F(q^2, m) of deltaAlphaLoop (ee_sim.h); small |q^2| / m^2: its series -q^2 / (5 m^2) (no loss of digits)
double loopF(double q2, double m) {
    if (m <= 0) return q2 != 0 ? std::log(std::fabs(q2)) : 0.0;   // massless: ln|q^2| + const (only differences are used)
    const double m2 = m * m;
    if (std::fabs(q2) < 1e-4 * m2) return -q2 / (5 * m2);
    const double r = 4 * m2 / q2;
    // (1 - b = r / (1 + b): |(1 + b) / (1 - b)| = (1 + b)^2 / |r| and b^2 = 1 - r, the same function without 1 - b's loss of digits at small r)
    if (r < 1) { const double b = std::sqrt(1 - r); return -8.0 / 3 + (1 - r) + 0.5 * b * (2 + r) * std::log((1 + b) * (1 + b) / std::fabs(r)); }
    const double b = std::sqrt(r - 1);
    return -8.0 / 3 - b * b + b * (3 + b * b) * std::atan(1 / b);
}
double hadPert(double q2) {                                  // the quark loops' part of Delta alpha_had at q2 minus at M_Z^2 (|q2| >= kQQMinSqrtS^2)
    const double MZ2 = mass(kZ) * mass(kZ);
    double sum = 0;
    for (int q = 1; q <= kQuarkKinds; q++) sum += 3 * kQq[q] * kQq[q] * kQcd * (loopF(q2, quarkMass(q)) - loopF(MZ2, quarkMass(q)));
    return kAlpha / (3 * kPi) * sum;
}

}  // namespace

double deltaAlphaLoop(double q2, double m) { return kAlpha / (3 * kPi) * loopF(q2, m); }
double deltaAlphaLep(double q2) { return deltaAlphaLoop(q2, kMe) + deltaAlphaLoop(q2, mass(kMuon)) + deltaAlphaLoop(q2, mass(kTau)); }
double deltaAlphaHad(double q2) {
    const double q0 = kQQMinSqrtS * kQQMinSqrtS;
    if (std::fabs(q2) >= q0) return kDeltaAlphaHadMZ + hadPert(q2);
    return (kDeltaAlphaHadMZ + hadPert(q2 < 0 ? -q0 : q0)) * std::fabs(q2) / q0;
}
double alphaQED(double q2) {
    thread_local double lastQ2 = 0, lastA = kAlpha;            // (the same q^2 is asked for by several channels in a row)
    if (q2 == lastQ2) return lastA;
    lastQ2 = q2;
    lastA = kAlpha / (1 - deltaAlphaLep(q2) - deltaAlphaHad(q2));
    return lastA;
}
double quarkCharge(int q) { return q >= 1 && q <= kQuarkKinds ? kQq[q] : 0.0; }
double quarkMass(int q) { return q == 4 ? mass(kD0) : q == 5 ? mass(kBPlus) : 0.0; }
double bornVA(double sqrtS, double c, double mf, double Qf, double T3f, double Nc, bool photon, bool z, bool vmd) {
    return bornVAc(sqrtS, c, mf, Qf, T3f, Nc, photon, z, vmd);
}
double sigmaVA(double sqrtS, double mf, double Qf, double T3f, double Nc, bool photon, bool z, bool vmd) {
    if (sqrtS <= 2 * mf) return 0;
    // a quadratic in c: Simpson's rule on [-1, 1] is exact
    const auto g = [&](double c) { return bornVAc(sqrtS, c, mf, Qf, T3f, Nc, photon, z, vmd); };
    return (g(-1) + 4 * g(0) + g(1)) / 3.0;
}
double sigmaQuark(int q, double sqrtS) {
    if (q < 1 || q > kQuarkKinds || sqrtS < kQQMinSqrtS) return 0;
    return sigmaVA(sqrtS, quarkMass(q), kQq[q], kT3q[q], 3 * qcdFactor(sqrtS), true, true);
}
double bhabhaQedDsdc(double sqrtS, double c, double aS, double aT) {
    // Actis et al. (61) at z1 = z2 = 1 (a = 2): dsigma/dOmega = (alpha^2 / s) [ (4 + (1 + c)^2) / (2 (1 - c)^2) |t chan|^2 + (1 + c^2) / 4 |s chan|^2
    // - (1 + c)^2 / (2 (1 - c)) Re(t s*) ], each channel's alpha its own; 2 pi in phi
    const double s = sqrtS * sqrtS;
    return 2 * kPi / s * (aT * aT * (4 + (1 + c) * (1 + c)) / (2 * (1 - c) * (1 - c)) + aS * aS * (1 + c * c) / 4 - aT * aS * (1 + c) * (1 + c) / (2 * (1 - c)));
}
// 0.129.0: massless Bhabha at tree level, the photon and the Z in the s and t channels. With F_ij(q^2) = 4 pi alpha(q^2) / q^2 + k^2 g_i g_j / D_Z(q^2)
// (i, j the helicities L, R of the two electron lines; g_L = T3 - sin^2 theta_eff Q, g_R = -sin^2 theta_eff Q (Q = -1); k^2 = 8 G_F M_Z^2 / sqrt 2 as in
// bornVAc; D_Z(s) = s - M_Z^2 + i sqrt(s) Gamma_Z, D_Z(t) = t - M_Z^2), the spin-averaged square is
//   |M|^2 = u^2 (|F_LL(s) + F_LL(t)|^2 + |F_RR(s) + F_RR(t)|^2) + t^2 (|F_LR(s)|^2 + |F_RL(s)|^2) + s^2 (|F_LR(t)|^2 + |F_RL(t)|^2),
// dsigma/dOmega = |M|^2 / (64 pi^2 s). With the photon alone it is Actis (61) (2 e^4 [(s^2 + u^2) / t^2 + 2 u^2 / (s t) + (t^2 + u^2) / s^2]); with the
// s channel alone it is bornVAc's photon and Z in the massless limit (the tests check both). The electron's mass is left out here (m_e^2 / |t| < 1e-8
// inside kBhabhaCosMax from 1 GeV up). parts: see ee_sim.h.
double bhabhaFullDsdc(double sqrtS, double c, int parts) {
    const double s = sqrtS * sqrtS, t = -0.5 * s * (1 - c), u = -0.5 * s * (1 + c);
    const double M = mass(kZ), G = find(kZ)->width, k2 = 8 * kGF * M * M / std::sqrt(2.0);
    const double g[2] = {-0.5 + kSin2Eff, kSin2Eff};
    const std::complex<double> Ds(s - M * M, sqrtS * G), Dt(t - M * M, 0);
    const double es = (parts & 1) ? 4 * kPi * alphaQED(s) / s : 0.0, et = (parts & 4) ? 4 * kPi * alphaQED(t) / t : 0.0;
    const double zs = (parts & 2) ? k2 : 0.0, zt = (parts & 8) ? k2 : 0.0;
    std::complex<double> Fs[2][2], Ft[2][2];
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++) {
            Fs[i][j] = es + zs * g[i] * g[j] / Ds;
            Ft[i][j] = et + zt * g[i] * g[j] / Dt;
        }
    const double m2 = u * u * (std::norm(Fs[0][0] + Ft[0][0]) + std::norm(Fs[1][1] + Ft[1][1])) + t * t * (std::norm(Fs[0][1]) + std::norm(Fs[1][0])) +
                      s * s * (std::norm(Ft[0][1]) + std::norm(Ft[1][0]));
    return 2 * kPi * m2 / (64 * kPi * kPi * s);
}
double bhabhaDsdc(double sqrtS, double c) {
    if (std::fabs(c) > kBhabhaCosMax || sqrtS <= 2 * kMe) return 0;
    return bhabhaFullDsdc(sqrtS, c);
}
double alphaS(double q2) {
    thread_local double lastQ2 = -1, lastA = kAlphaS;
    q2 = std::max(1.0, q2);
    if (q2 == lastQ2) return lastA;
    const double MZ2 = mass(kZ) * mass(kZ), mb2 = kMbMSbar * kMbMSbar;
    const auto beta = [](double a, int nf) {
        const double b0 = (33.0 - 2 * nf) / (12 * kPi), b1 = (153.0 - 19 * nf) / (24 * kPi * kPi);
        const double b2 = (2857.0 - 5033.0 / 9 * nf + 325.0 / 27 * nf * nf) / (128 * kPi * kPi * kPi);
        return -(b0 * a * a + b1 * a * a * a + b2 * a * a * a * a);
    };
    const auto run = [&](double a, double l0, double l1, int nf) {       // RK4 in l = ln mu^2, steps of at most 0.02
        const int n = std::max(1, int(std::ceil(std::fabs(l1 - l0) / 0.02)));
        const double h = (l1 - l0) / n;
        for (int i = 0; i < n; i++) {
            const double k1 = beta(a, nf), k2 = beta(a + 0.5 * h * k1, nf), k3 = beta(a + 0.5 * h * k2, nf), k4 = beta(a + h * k3, nf);
            a += h * (k1 + 2 * k2 + 2 * k3 + k4) / 6;
        }
        return a;
    };
    double a;
    if (q2 >= mb2) a = run(kAlphaS, std::log(MZ2), std::log(q2), 5);
    else {
        const double a5 = run(kAlphaS, std::log(MZ2), std::log(mb2), 5), c20 = -11.0 / (72 * kPi * kPi);
        double a4 = a5;
        for (int it = 0; it < 50; it++) a4 = a5 / (1 + c20 * a4 * a4);   // Eq. (9.4) at mu = m_b, solved for alpha^(4)
        a = run(a4, std::log(mb2), std::log(q2), 4);
    }
    lastQ2 = q2; lastA = a;
    return a;
}
int activeFlavours(double q2) { return q2 >= kMbMSbar * kMbMSbar ? 5 : 4; }
double qcdFactor(double sqrtS) {
    const double q2 = sqrtS * sqrtS, a = alphaS(q2) / kPi, c2 = 1.9857 - 0.1152 * activeFlavours(q2);
    return 1 + a + c2 * a * a;
}
// the bound of g(u) = dsigma/dcos (1 - c)^2 on the Bhabha range (u = 1/(1 - c)): each term's largest size added. The t term (4 + (1 + c)^2) alpha(t)^2 / 2
// <= 4 alpha_t^2 (alpha(t) largest at the largest |t|, c = -cmax); the s term (1 + c^2) / 4 (1 - c)^2 alpha_s^2 <= (1 - c)^2 alpha_s^2 / 2 <= 2 alpha_s^2;
// the interference (1 + c)^2 (1 - c) / 2 alpha_t alpha_s <= (16/27) alpha_t alpha_s; the Z's terms (a quadratic in c) times (1 - c)^2 <= 4: 4 max|Z|. All
// times 2 pi / s.
double bhabhaBound(double sqrtS) {
    thread_local double lastE = -1, lastB = 0;   // (0.129.0: kept per energy: the grid below costs about 0.2 ms)
    if (sqrtS == lastE) return lastB;
    const double s = sqrtS * sqrtS, cm = kBhabhaCosMax;
    const double aS = alphaQED(s), aT = alphaQED(-0.5 * s * (1 + cm));
    double zmax = 0;
    for (double c : {-1.0, 0.0, 1.0}) zmax = std::max(zmax, std::fabs(bornVAc(sqrtS, c, kMe, -1, -0.5, 1, true, true, false) - bornVAc(sqrtS, c, kMe, -1, -0.5, 1, true, false, false)));
    // (a quadratic A + Bc + Cc^2 on [-1, 1]: at most |f0| + |B| + |C| <= 2|f0| + |f(-1)| + |f(1)| <= 4 times the largest of the three)
    const double old = 2 * kPi / s * (4 * aT * aT + 2 * aS * aS + 16.0 / 27 * aT * aS) + 4 * 4 * zmax;
    // 0.129.0: plus the terms 0.118.0 left out (the t-channel Z, the s-channel Z with the t-channel photon): |g_full - g_0.118| at 401 points across the
    // range, times 1.25 (a found bound, not a proven one)
    double dz = 0;
    for (int i = 0; i <= 400; i++) {
        const double c = -cm + 2 * cm * i / 400.0, t = -0.5 * s * (1 - c);
        const double old118 = bhabhaQedDsdc(sqrtS, c, alphaQED(s), alphaQED(t)) + bornVAc(sqrtS, c, kMe, -1, -0.5, 1, true, true, false) -
                              bornVAc(sqrtS, c, kMe, -1, -0.5, 1, true, false, false);
        dz = std::max(dz, std::fabs(bhabhaFullDsdc(sqrtS, c) - old118) * (1 - c) * (1 - c));
    }
    lastE = sqrtS; lastB = old + 1.25 * dz;
    return lastB;
}

double phiWidthKK(double s, bool charged) {
    const Particle* P = find(kPhi);
    const double mk = charged ? mass(kKPlus) : 0.5 * (mass(kKS) + mass(kKL));
    const double M = P->mass;
    if (s <= 4 * mk * mk) return 0;
    const double p = std::sqrt(s / 4 - mk * mk), p0 = std::sqrt(M * M / 4 - mk * mk);
    return P->width * (charged ? 0.499 : 0.336) * (p * p * p) / (p0 * p0 * p0);   // phi.br.KK, phi.br.KLKS
}
double phiWidth(double s) { const double G = find(kPhi)->width; return G * (1 - 0.499 - 0.336) + phiWidthKK(s, true) + phiWidthKK(s, false); }
double rhoShape(double s) {
    const Particle* R = find(kRhoPlus);
    const double M = R->mass, G = R->width, m1 = mass(kPiPlus), m2 = mass(kPi0);
    if (s <= (m1 + m2) * (m1 + m2)) return 0;
    const double p = twoBodyP(std::sqrt(s), m1, m2), p0 = twoBodyP(M, m1, m2);
    const double Gs = G * (p * p * p) / (p0 * p0 * p0);
    return M * M * M * M / ((s - M * M) * (s - M * M) + M * M * Gs * Gs);
}
double rhoShapeMax() {
    static const double mx = [] {
        const double lo = std::pow(mass(kPiPlus) + mass(kPi0), 2), hi = mass(kTau) * mass(kTau);
        double best = 0;
        for (int i = 0; i <= 20000; i++) best = std::max(best, rhoShape(lo + (hi - lo) * i / 20000.0));
        return best * 1.02;                                  // (the grid's largest value; 2 % above it: a bound for accept-reject)
    }();
    return mx;
}
bool inNaturalMix(Channel c) { return c != Channel::JpsiMuMu && c != Channel::UpsMuMu && c != Channel::Count; }

namespace {
// ---- 0.118.0: the lab's fragmentation ----
// A meson from a quark a (1 d, 2 u, 3 s) and an antiquark of flavour b. d dbar and u ubar: pi0; s sbar: phi(1020); K0 and K0bar: K0S or K0L, half each.
int mesonOf(int a, int b, Rng& r) {
    if (a == b) return a == 3 ? kPhi : kPi0;
    if (a == 2 && b == 1) return kPiPlus;                   // u dbar
    if (a == 1 && b == 2) return -kPiPlus;                  // d ubar
    if (a == 2 && b == 3) return kKPlus;                    // u sbar
    if (a == 3 && b == 2) return -kKPlus;                   // s ubar
    return r.uniform() < 0.5 ? kKS : kKL;                   // d sbar, s dbar
}
int popFlavour(Rng& r) {
    const double u = r.uniform() * (2 + kFragStrange);
    return u < 1 ? 1 : u < 2 ? 2 : 3;
}
}  // namespace

// The lab's fragmentation (no source: a sketch with the right bookkeeping). Each end of the pair (the quark along +axis, the antiquark along -axis, each
// with sqrtS / 2) makes mesons one by one: a new light pair f fbar (u : d : s = 1 : 1 : kFragStrange) closes a meson with the end's flavour and the new
// flavour is the end's next. Each meson takes a share z of the end's energy left, z from (1 + a)(1 - z)^a, a Gaussian p_T (kFragPt per axis) and its
// longitudinal momentum along the end's direction; at least one per end, then until the energy left is below kFragStop or kFragMax mesons are made.
// The two ends' last flavours close one more meson at rest. Then the whole set is boosted to its rest frame and every momentum scaled by one factor
// so that the energies add to sqrtS: four-momentum (sqrtS, 0, 0, 0) and charge 0 exactly (a meson's charge is Q(quark) - Q(antiquark)). c and b ends
// fragment as u and d (the same charge): the lab makes no charm or bottom hadrons.
bool fragment(int q, double sqrtS, const V3& axis, Rng& r, std::vector<int>& ids, std::vector<P4>& ps) { return fragmentPair(q, q, sqrtS, axis, r, ids, ps); }
bool fragmentPair(int q, int qb, double sqrtS, const V3& axis, Rng& r, std::vector<int>& ids, std::vector<P4>& ps) {
    const int ql = q == 4 ? 2 : q == 5 ? 1 : q, qbl = qb == 4 ? 2 : qb == 5 ? 1 : qb;
    V3 e1 = std::fabs(axis.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0};
    {   // e1, e2: perpendicular to the axis
        const double d = e1.dot(axis);
        e1 = e1 - axis * d;
        e1 = e1 * (1 / e1.norm());
    }
    const V3 e2{axis.y * e1.z - axis.z * e1.y, axis.z * e1.x - axis.x * e1.z, axis.x * e1.y - axis.y * e1.x};
    for (int tries = 0; tries < kFragTries; tries++) {
        ids.clear(); ps.clear();
        int endFl[2] = {ql, qbl};                                // [0] the quark end's flavour (a quark), [1] the antiquark end's (an antiquark)
        double left[2] = {0.5 * sqrtS, 0.5 * sqrtS};
        bool open[2] = {true, true};
        int made[2] = {0, 0};
        while ((open[0] || open[1]) && static_cast<int>(ids.size()) < kFragMax - 1) {
            for (int side = 0; side < 2; side++) {
                if (!open[side] || static_cast<int>(ids.size()) >= kFragMax - 1) continue;
                const int f = popFlavour(r);
                const int id = side == 0 ? mesonOf(endFl[0], f, r) : mesonOf(f, endFl[1], r);
                endFl[side] = f;
                const double m = mass(id);
                const double z = 1 - std::pow(r.uniformOpen(), 1 / (1 + kFragA));
                const double E = std::max(m, z * left[side]);
                left[side] -= E;
                const double g1 = std::sqrt(-2 * std::log(r.uniformOpen())), ph = 2 * kPi * r.uniform();
                const double px = kFragPt * g1 * std::cos(ph), py = kFragPt * g1 * std::sin(ph);
                const double pl = std::sqrt(std::max(0.0, E * E - m * m - px * px - py * py));
                const V3 p3 = e1 * px + e2 * py + axis * (side == 0 ? pl : -pl);
                ids.push_back(id);
                ps.push_back(fromMomentum(p3, m));
                made[side]++;
                if (made[side] >= 1 && left[side] < kFragStop) open[side] = false;
            }
        }
        ids.push_back(mesonOf(endFl[0], endFl[1], r));
        ps.push_back(fromMomentum(V3{}, mass(ids.back())));
        double mSum = 0;
        P4 tot;
        for (std::size_t i = 0; i < ids.size(); i++) { mSum += mass(ids[i]); tot = tot + ps[i]; }
        if (mSum >= sqrtS * (1 - 1e-6)) continue;
        // to the set's rest frame, then the one scale factor k with sum sqrt(k^2 p_i^2 + m_i^2) = sqrtS (bisection: the sum grows with k)
        const double M = tot.m();
        for (P4& p : ps) p = boostToRest(p, tot, M);
        double lo = 0, hi = 1;
        const auto esum = [&](double k) { double e = 0; for (std::size_t i = 0; i < ps.size(); i++) e += std::sqrt(k * k * ps[i].p3().dot(ps[i].p3()) + mass(ids[i]) * mass(ids[i])); return e; };
        while (esum(hi) < sqrtS) hi *= 2;
        for (int it = 0; it < 200; it++) { const double c = 0.5 * (lo + hi); (esum(c) < sqrtS ? lo : hi) = c; }
        const double k = 0.5 * (lo + hi);
        for (std::size_t i = 0; i < ps.size(); i++) ps[i] = fromMomentum(ps[i].p3() * k, mass(ids[i]));
        // the rounding left: the momentum sum taken off evenly is below 1e-15 GeV; the energy's rest goes to the largest
        return true;
    }
    return false;
}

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
    case Channel::Bhabha: return "e⁺e⁻ → e⁺e⁻ (Bhabha)";
    case Channel::QQbar: return "e⁺e⁻ → q q̄ → hadrons";
    case Channel::NuNu: return "e⁺e⁻ → Z → ν ν̄ (unseen)";
    case Channel::WW: return "e⁺e⁻ → W⁺W⁻ → four fermions";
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
    case Process::Hadrons: return "e⁺e⁻ → q q̄ → hadron jets";
    case Process::Bhabha: return "e⁺e⁻ → e⁺e⁻ (Bhabha)";
    case Process::WW: return "e⁺e⁻ → W⁺W⁻ (four fermions)";
    default: return "";
    }
}
int channelResonance(Channel c) { return pairOf(c).res; }

double bwShape(double s, double M, double G) { const double d = s - M * M; return M * M * G * G / (d * d + M * M * G * G); }

double dsigmaDcos(Channel ch, double sqrtS, double c) {
    const Pair P = pairOf(ch);
    const double s = sqrtS * sqrtS;
    if (P.shape == 5) { double v = 0; for (int q = 1; q <= kQuarkKinds; q++) if (sqrtS >= kQQMinSqrtS) v += bornVAc(sqrtS, c, quarkMass(q), kQq[q], kT3q[q], 3 * qcdFactor(sqrtS), true, true, false); return v; }
    if (P.shape == 6) return 3 * bornVAc(sqrtS, c, 0, 0, 0.5, 1, false, true, false);   // three neutrino kinds, the Z alone
    if (P.shape == 7) return sqrtS >= kWWMinSqrtS ? wwDsdc(wwPdg(), sqrtS, c, mass(kW) * mass(kW), mass(kW) * mass(kW)) : 0.0;   // 0.129.0: on shell (the angle's shape)
    const double m = mass(P.a);
    if (sqrtS <= m + mass(P.b)) return 0;
    if (P.shape == 3) {                                                 // (51.8): dsigma/dOmega = alpha^2/(2s) (u^2 + t^2)/(t u) = alpha^2/s (1 + c^2)/(1 - c^2); halved: each pair once
        if (std::fabs(c) > kGammaCosMax) return 0;
        return kPi * kAlpha * kAlpha / s * (1 + c * c) / (1 - c * c);
    }
    if (P.shape == 4) return bhabhaDsdc(sqrtS, c);
    if (P.shape == 0) return bornVAc(sqrtS, c, m, -1, -0.5, 1, true, true, ch == Channel::MuMu);
    const double sig = sigma(ch, sqrtS);
    if (P.shape == 2) return sig * 0.75 * (1 - c * c);                  // |Y_1^1|^2 ~ sin^2: normalised on [-1, 1]
    const double b = betaOf(sqrtS, m);
    const double norm = 8.0 / 3.0 + (1 - b * b) * 4.0 / 3.0;
    return sig * (1 + c * c + (1 - b * b) * (1 - c * c)) / norm;         // (51.2)'s vector shape
}

double sigmaBorn(double sqrtS, double mf, double Qf, double T3f, bool photon, bool z) { return sigmaVA(sqrtS, mf, Qf, T3f, 1, photon, z, false); }

double sigma(Channel ch, double sqrtS) {
    const Pair P = pairOf(ch);
    const double s = sqrtS * sqrtS;
    if (P.shape == 5) { double v = 0; for (int q = 1; q <= kQuarkKinds; q++) v += sigmaQuark(q, sqrtS); return v; }
    if (P.shape == 6) return 3 * sigmaVA(sqrtS, 0, 0, 0.5, 1, false, true, false);
    if (P.shape == 7) return sigmaWW(sqrtS);                            // 0.129.0: CC03 with the W width (ww.h)
    if (sqrtS <= mass(P.a) + mass(P.b)) return 0;
    if (P.shape == 3) { const double cm = kGammaCosMax; return kPi * kAlpha * kAlpha / s * (2 * std::log((1 + cm) / (1 - cm)) - 2 * cm); }
    if (P.shape == 4) return sigmaBhabha(sqrtS);
    if (P.shape == 0) return sigmaVA(sqrtS, mass(P.a), -1, -0.5, 1, true, true, ch == Channel::MuMu);
    const Particle* R = find(P.res);
    const double k2 = s / 4 - kMe * kMe;                                 // the beams' c.m. momentum squared
    if (P.res == kPhi) {                                                 // 0.118.0: the kaon widths at s (P wave)
        const double M = R->mass, Gs = phiWidth(s), d = s - M * M;
        const double gee = beeOf(kPhi) * R->width, gkk = phiWidthKK(s, ch == Channel::PhiKK);
        return 3 * kPi / k2 * M * M * gee * gkk / (d * d + M * M * Gs * Gs);
    }
    return 3 * kPi / k2 * beeOf(P.res) * P.bout * bwShape(s, R->mass, R->width);   // (51.1): (2J+1)/((2S1+1)(2S2+1)) 4 pi / k^2 = 3 pi / k^2
}

bool farOffPeak(Channel ch, double sqrtS) {
    const int res = pairOf(ch).res;
    if (!res) return false;
    const double M = mass(res);
    return std::fabs(sqrtS - M) > kFarOffPeak * M;
}

const std::array<double, SigmaCache::kN>& SigmaCache::at(double sqrtS) {
    if (!have_ || !(sqrtS == sqrtS_)) {                                  // (a NaN energy is never kept)
        total_ = 0;
        for (int i = 0; i < kN; i++) { v_[static_cast<std::size_t>(i)] = sigma(static_cast<Channel>(i), sqrtS); total_ += v_[static_cast<std::size_t>(i)]; }
        sqrtS_ = sqrtS;
        have_ = true;
        made_++;
    }
    return v_;
}

double SigmaCache::total(double sqrtS) { at(sqrtS); return total_; }


Channel pickChannel(Process p, double sqrtS, Rng& r, bool& ok, bool withWW) {
    ok = true;
    switch (p) {
    case Process::MuMu: ok = sigma(Channel::MuMu, sqrtS) > 0; return Channel::MuMu;
    case Process::TauTau: ok = sigma(Channel::TauTau, sqrtS) > 0; return Channel::TauTau;
    case Process::GammaGamma: return Channel::GammaGamma;
    case Process::Hadrons: ok = sigma(Channel::QQbar, sqrtS) > 0; return Channel::QQbar;
    case Process::Bhabha: return Channel::Bhabha;
    case Process::WW: ok = withWW && sigmaWW(sqrtS) > 0; return Channel::WW;
    case Process::PhiKaons: {
        const double a = sigma(Channel::PhiKK, sqrtS), b = sigma(Channel::PhiKSKL, sqrtS);
        ok = a + b > 0;
        return r.uniform() * (a + b) < a ? Channel::PhiKK : Channel::PhiKSKL;
    }
    default: break;
    }
    double tot = 0, w[static_cast<int>(Channel::Count)];
    for (int i = 0; i < static_cast<int>(Channel::Count); i++) { w[i] = inNaturalMix(static_cast<Channel>(i)) && (withWW || i != static_cast<int>(Channel::WW)) ? sigma(static_cast<Channel>(i), sqrtS) : 0.0; tot += w[i]; }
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
        else if (md->me == 2) {                                         // 0.118.0: pi pi0 nu: the flat Dalitz plot weighted by the rho's shape in m^2(pi pi0)
            bool got = false;
            for (int it = 0; it < 100000 && !got; it++) {
                if (!threeBodyAtRest(P->mass, ms, r, out)) break;
                got = rhoShape((out[0] + out[1]).m2()) >= rhoShapeMax() * r.uniform();
            }
            if (!got) continue;
        }
        else if (!threeBodyAtRest(P->mass, ms, r, out)) continue;
        for (int k = 0; k < md->n; k++) {
            GenParticle g;
            g.id = ids[k]; g.parent = static_cast<int>(i); g.p = out[k];
            e.parts[i].kids[e.parts[i].nKids++] = static_cast<int>(e.parts.size());
            e.parts.push_back(g);
        }
    }
}

// 0.118.0: the largest value of dsigma/dcos on [-lim, lim] for the channels that are a quadratic in c (the fermion pairs, q qbar, nu nubar, the resonances)
static double quadraticMax(Channel ch, double sqrtS) {
    const double fm = dsigmaDcos(ch, sqrtS, -1), f0 = dsigmaDcos(ch, sqrtS, 0), fp = dsigmaDcos(ch, sqrtS, 1);
    const double B = (fp - fm) / 2, C = (fp + fm) / 2 - f0;
    double fmax = std::max(fm, fp);
    if (C < 0) { const double cv = -B / (2 * C); if (cv > -1 && cv < 1) fmax = std::max(fmax, f0 + B * cv + C * cv * cv); }
    return fmax;
}

Event generate(Channel ch, double sqrtS, std::uint64_t seed) {
    Event e;
    e.sqrtS = sqrtS; e.channel = ch; e.seed = seed;
    Rng r(seed);
    const Pair P = pairOf(ch);
    if (P.shape == 7) {                                                  // 0.129.0: W+W- -> four fermions (ww.h): the W's are not kept (they live ~1e-25 s)
        const WWEvent w = generateWW(sqrtS, r);
        if (!w.ok) return e;
        for (int k = 0; k < 2; k++) {
            e.wMode[k] = static_cast<int>(w.mode[k]); e.wQuarks[k][0] = w.quarks[k][0]; e.wQuarks[k][1] = w.quarks[k][1];
        }
        e.wMass[0] = std::sqrt(w.sp); e.wMass[1] = std::sqrt(w.sm);
        for (std::size_t i = 0; i < w.ids.size(); i++) { GenParticle g; g.id = w.ids[i]; g.p = w.ps[i]; e.parts.push_back(g); }
        decayAll(e, r);
        e.ok = true;
        return e;
    }
    if (P.shape == 5) {                                                  // 0.118.0: q qbar: the flavour by its cross section, the axis by its dsigma/dcos
        double w[kQuarkKinds + 1] = {0}, tot = 0;
        for (int q = 1; q <= kQuarkKinds; q++) { w[q] = sigmaQuark(q, sqrtS); tot += w[q]; }
        if (!(tot > 0)) return e;
        double u = r.uniform() * tot;
        int q = kQuarkKinds;
        for (int k = 1; k <= kQuarkKinds; k++) { if (u < w[k]) { q = k; break; } u -= w[k]; }
        const auto f = [&](double c) { return bornVAc(sqrtS, c, quarkMass(q), kQq[q], kT3q[q], 1, true, true, false); };
        const double fm = f(-1), f0 = f(0), fp = f(1), B = (fp - fm) / 2, C = (fp + fm) / 2 - f0;
        double fmax = std::max(fm, fp);
        if (C < 0) { const double cv = -B / (2 * C); if (cv > -1 && cv < 1) fmax = std::max(fmax, f0 + B * cv + C * cv * cv); }
        double c = 0;
        for (int it = 0; it < 1000000; it++) { c = 2 * r.uniform() - 1; if (f(c) >= fmax * r.uniform()) break; }
        const double ph = 2 * kPi * r.uniform(), sn = std::sqrt(std::max(0.0, 1 - c * c));
        std::vector<int> ids;
        std::vector<P4> ps;
        if (!fragment(q, sqrtS, V3{sn * std::cos(ph), sn * std::sin(ph), c}, r, ids, ps)) return e;
        e.quark = q;
        for (std::size_t i = 0; i < ids.size(); i++) { GenParticle g; g.id = ids[i]; g.p = ps[i]; e.parts.push_back(g); }
        decayAll(e, r);
        e.ok = true;
        return e;
    }
    int ida = P.a, idb = P.b;
    if (P.shape == 6) { const int k = static_cast<int>(r.uniform() * 3); ida = k == 0 ? kNuE : k == 1 ? kNuMu : kNuTau; idb = -ida; }
    const double m1 = mass(ida), m2 = mass(idb);
    if (sqrtS <= m1 + m2) return e;
    double c = 0;
    if (P.shape == 4) {
        // 0.118.0: Bhabha: u = 1 / (1 - c) uniform on [1/(1 + cmax), 1/(1 - cmax)], kept with the weight g(u) = dsigma/dcos (1 - c)^2 (dc = du / u^2)
        // under the bound g_max: the sum of each term's largest size (bhabhaBound)
        const double u0 = 1 / (1 + kBhabhaCosMax), u1 = 1 / (1 - kBhabhaCosMax);
        const double gmax = bhabhaBound(sqrtS);
        for (int it = 0; it < 1000000; it++) {
            const double u = u0 + (u1 - u0) * r.uniform();
            c = 1 - 1 / u;
            if (bhabhaDsdc(sqrtS, c) / (u * u) >= gmax * r.uniform()) break;
        }
    } else {
        // the angle by accept-reject under the exact maximum of dsigma/dcos
        const double lim = P.shape == 3 ? kGammaCosMax : 1.0;
        const double fmax = P.shape == 3 ? dsigmaDcos(ch, sqrtS, lim) : quadraticMax(ch, sqrtS);
        for (int t = 0; t < 1000000; t++) { c = lim * (2 * r.uniform() - 1); if (dsigmaDcos(ch, sqrtS, c) >= fmax * r.uniform()) break; }
    }
    const double ph = 2 * kPi * r.uniform(), sn = std::sqrt(std::max(0.0, 1 - c * c));
    P4 a, b;
    twoBodyAtRest(sqrtS, m1, m2, V3{sn * std::cos(ph), sn * std::sin(ph), c}, a, b);
    GenParticle ga, gb;
    ga.id = ida; ga.p = a; gb.id = idb; gb.p = b;
    e.parts = {ga, gb};
    decayAll(e, r);
    e.ok = true;
    return e;
}

Event generate(Process p, double sqrtS, std::uint64_t seed, bool withWW) {
    Rng r(seed ^ 0xA5A5A5A55A5A5A5Aull);
    bool ok = false;
    const Channel ch = pickChannel(p, sqrtS, r, ok, withWW);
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
