// 0.129.0: e+e- -> W+W- (see ww.h). Equation numbers are those of Beenakker, Berends et al., arXiv:hep-ph/9602351 (1996).
#include "collider/ww.h"

#include <algorithm>
#include <cmath>

#include "collider/ee_sim.h"
#include "collider/pdg.h"

namespace collider {

namespace {

using cd = std::complex<double>;
struct Sp { cd c[4]; };            // a Dirac spinor (Dirac representation)
struct C4 { cd v[4]; };            // a complex four-vector, upper index (E, x, y, z)

C4 real4(double a, double b, double c, double d) { return C4{{cd(a), cd(b), cd(c), cd(d)}}; }
cd mdot(const C4& a, const C4& b) { return a.v[0] * b.v[0] - a.v[1] * b.v[1] - a.v[2] * b.v[2] - a.v[3] * b.v[3]; }   // metric (+ - - -), no conjugation
C4 sub(const C4& a, const C4& b) { C4 r; for (int i = 0; i < 4; i++) r.v[i] = a.v[i] - b.v[i]; return r; }

// a-slash on psi: a^0 gamma^0 - a^i gamma^i. Dirac representation: gamma^0 = diag(1, 1, -1, -1), gamma^i = ((0, sigma_i), (-sigma_i, 0)).
// upper' = a0 up - (a.sigma) low; lower' = (a.sigma) up - a0 low, (a.sigma) = ((a3, a1 - i a2), (a1 + i a2, -a3)).
Sp slash(const C4& a, const Sp& p) {
    const cd I(0, 1);
    const cd s00 = a.v[3], s01 = a.v[1] - I * a.v[2], s10 = a.v[1] + I * a.v[2], s11 = -a.v[3];
    const cd up0 = p.c[0], up1 = p.c[1], lo0 = p.c[2], lo1 = p.c[3];
    Sp r;
    r.c[0] = a.v[0] * up0 - (s00 * lo0 + s01 * lo1);
    r.c[1] = a.v[0] * up1 - (s10 * lo0 + s11 * lo1);
    r.c[2] = (s00 * up0 + s01 * up1) - a.v[0] * lo0;
    r.c[3] = (s10 * up0 + s11 * up1) - a.v[0] * lo1;
    return r;
}
Sp add(const Sp& a, const Sp& b, cd ka = 1, cd kb = 1) { Sp r; for (int i = 0; i < 4; i++) r.c[i] = ka * a.c[i] + kb * b.c[i]; return r; }
// omega_kappa psi, omega_+- = (1 +- gamma_5) / 2, gamma_5 = ((0, 1), (1, 0)) (Eq. (2): gamma_5 = i gamma^0 gamma^1 gamma^2 gamma^3)
Sp chiral(int kappa, const Sp& p) {
    const double k = kappa > 0 ? 1.0 : -1.0;
    Sp r;
    r.c[0] = 0.5 * (p.c[0] + k * p.c[2]); r.c[1] = 0.5 * (p.c[1] + k * p.c[3]);
    r.c[2] = 0.5 * (p.c[2] + k * p.c[0]); r.c[3] = 0.5 * (p.c[3] + k * p.c[1]);
    return r;
}
cd bar(const Sp& a, const Sp& b) { return std::conj(a.c[0]) * b.c[0] + std::conj(a.c[1]) * b.c[1] - std::conj(a.c[2]) * b.c[2] - std::conj(a.c[3]) * b.c[3]; }   // a-bar b
// a massless spinor of energy E along the unit vector (x, y, z), helicity h = +1 or -1 (twice the helicity): sqrt(E) (chi, h chi), chi the helicity
// eigenstate of sigma.n. It solves p-slash u = 0, so it serves as u (particle) and as v (antiparticle) of that momentum.
Sp masslessSpinor(double E, double x, double y, double z, int h) {
    const double th = std::acos(std::max(-1.0, std::min(1.0, z))), ph = std::atan2(y, x);
    const double c = std::cos(0.5 * th), s = std::sin(0.5 * th);
    cd x0, x1;
    if (h > 0) { x0 = c; x1 = std::polar(s, ph); } else { x0 = -std::polar(s, -ph); x1 = c; }
    const double r = std::sqrt(E), hs = h > 0 ? 1.0 : -1.0;
    return Sp{{r * x0, r * x1, hs * r * x0, hs * r * x1}};
}
Sp spinorOf(const P4& p, int h) { const double n = p.p(); return masslessSpinor(p.E, p.px / n, p.py / n, p.pz / n, h); }

struct Kin {
    double s = 0, E = 0, Ep = 0, Em = 0, p = 0, sp = 0, sm = 0, c = 0, sn = 0, t = 0;
    C4 pPlus, kPlus, kMinus;           // Eq. (4): e+ along -z, e- along +z; the W+ at the angle theta from the e+, the W- from the e-
    Sp uMinus[2], vPlus[2];            // the electron (helicity -, +) and a basis of the positron's spin states
};
Kin kinematics(double sqrtS, double c, double sp, double sm) {
    Kin k;
    k.s = sqrtS * sqrtS; k.E = 0.5 * sqrtS; k.sp = sp; k.sm = sm; k.c = c; k.sn = std::sqrt(std::max(0.0, 1 - c * c));
    k.Ep = (k.s + sp - sm) / (2 * sqrtS); k.Em = (k.s + sm - sp) / (2 * sqrtS);
    k.p = std::sqrt(std::max(0.0, kallen(k.s, sp, sm))) / (2 * sqrtS);
    k.pPlus = real4(k.E, 0, 0, -k.E);
    k.kPlus = real4(k.Ep, -k.p * k.sn, 0, -k.p * c);
    k.kMinus = real4(k.Em, k.p * k.sn, 0, k.p * c);
    k.t = sp - 2 * k.E * (k.Ep - k.p * c);      // (p+ - k+)^2, Eq. (5) with unequal masses
    for (int i = 0; i < 2; i++) {
        const int h = i == 0 ? -1 : 1;
        k.uMinus[i] = masslessSpinor(k.E, 0, 0, 1, h);
        k.vPlus[i] = masslessSpinor(k.E, 0, 0, -1, h);
    }
    return k;
}

// Eq. (11)-(13): the amplitude for electron helicity kappa (-1, +1), positron state a, with the W+ and W- vectors A and B (polarisation vectors,
// or the decay currents for the four-fermion amplitude). parts: 1 t channel, 2 photon, 4 Z.
cd amplitude(const WWParams& P, const Kin& k, int kappa, int a, const C4& A, const C4& B, int parts) {
    const double e2 = 4 * kPi * P.alpha, sw2 = P.sw2(), sw = std::sqrt(sw2), cw = std::sqrt(1 - sw2);
    const Sp u = chiral(kappa, k.uMinus[kappa > 0 ? 1 : 0]);
    const Sp& v = k.vPlus[a];
    cd m = 0;
    if ((parts & 1) && kappa < 0) {             // M1 = v-bar A-slash (k+ - p+)-slash B-slash omega u
        const Sp x = slash(A, slash(sub(k.kPlus, k.pPlus), slash(B, u)));
        m += e2 / (2 * sw2 * k.t) * bar(v, x);
    }
    if (parts & 6) {                            // 2 (M3 - M2)
        const C4 kd = sub(k.kPlus, k.kMinus);
        const Sp m2 = slash(kd, u);             // (k+ - k-)-slash / 2 (A.B) omega u
        const Sp m3 = add(slash(A, u), slash(B, u), mdot(B, k.kPlus), -mdot(A, k.kMinus));
        const cd d = bar(v, m3) - 0.5 * mdot(A, B) * bar(v, m2);
        const double geeZ = sw / cw - (kappa < 0 ? 1.0 / (2 * sw * cw) : 0.0);   // Eq. (13)
        double coup = 0;
        if (parts & 2) coup += 1 / k.s;
        if (parts & 4) coup -= geeZ * cw / sw / (k.s - P.MZ * P.MZ);
        m += 2.0 * e2 * coup * d;                 // Eq. (11): ... 2 (M3 - M2)
    }
    return m;
}

// the three polarisation vectors of a W of energy En, momentum p along (nx, 0, nz) and mass sqrt(m2) (Eq. (6), as real linear polarisations:
// any orthonormal set gives the same sums)
void polarisations(double En, double p, double nx, double nz, double m2, C4 out[3]) {
    out[0] = real4(0, nz, 0, -nx);
    out[1] = real4(0, 0, 1, 0);
    const double m = std::sqrt(m2);
    out[2] = real4(p / m, En * nx / m, 0, En * nz / m);
}

// sum over the W polarisations of |M|^2 for electron helicity kappa, summed over the positron's two states
double sumSquares(const WWParams& P, const Kin& k, int kappa, int parts) {
    C4 ep[3], em[3];
    polarisations(k.Ep, k.p, -k.sn, -k.c, k.sp, ep);
    polarisations(k.Em, k.p, k.sn, k.c, k.sm, em);
    double s = 0;
    for (int a = 0; a < 2; a++)
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) s += std::norm(amplitude(P, k, kappa, a, ep[i], em[j], parts));
    return s;
}

double dsdcOf(const WWParams& P, const Kin& k, int pol, int parts) {
    if (!(k.p > 0)) return 0;
    double sum = 0;
    if (pol <= 0) sum += sumSquares(P, k, -1, parts) * (pol == 0 ? 0.25 : 0.5);   // unpolarised: 1/4 of the four spin states; polarised e-: 1/2 (the e+)
    if (pol >= 0) sum += sumSquares(P, k, +1, parts) * (pol == 0 ? 0.25 : 0.5);
    const double beta = 2 * k.p / std::sqrt(k.s);
    return 2 * kPi * beta / (64 * kPi * kPi * k.s) * sum;   // Eq. (9) (beta = 2p / sqrt(s)), times 2 pi in phi
}

// Gauss-Legendre nodes and weights on [-1, 1], n points (Newton on the Legendre polynomial; made once per n)
const std::vector<double>& glNodes(int n, bool weights) {
    static thread_local std::vector<double> X[129], W[129];
    n = std::max(2, std::min(128, n));
    if (X[n].empty()) {
        X[n].resize(std::size_t(n)); W[n].resize(std::size_t(n));
        for (int i = 0; i < n; i++) {
            double x = std::cos(kPi * (i + 0.75) / (n + 0.5)), dp = 1;
            for (int it = 0; it < 100; it++) {
                double p0 = 1, p1 = x;
                for (int j = 2; j <= n; j++) { const double p2 = ((2 * j - 1) * x * p1 - (j - 1) * p0) / j; p0 = p1; p1 = p2; }
                dp = n * (x * p1 - p0) / (x * x - 1);
                const double dx = p1 / dp;
                x -= dx;
                if (std::fabs(dx) < 1e-16) break;
            }
            X[n][std::size_t(i)] = x; W[n][std::size_t(i)] = 2 / ((1 - x * x) * dp * dp);
        }
    }
    return weights ? W[n] : X[n];
}

}  // namespace

WWParams wwPdg() {
    WWParams P;
    P.MW = mass(kW); P.MZ = mass(kZ); P.GW = find(kW)->width;
    P.alpha = std::sqrt(2.0) * kGF * P.MW * P.MW * P.sw2() / kPi;   // the G_mu scheme (Sec. 2.3)
    return P;
}
WWParams wwYellowReport() {
    WWParams P;
    P.alpha = 1 / 137.0359895; P.MZ = 91.1884; P.MW = 80.26; P.GW = 0;
    return P;
}

double wwDsdc(const WWParams& P, double sqrtS, double c, double sp, double sm, int pol, int parts) {
    if (sqrtS <= std::sqrt(sp) + std::sqrt(sm)) return 0;
    return dsdcOf(P, kinematics(sqrtS, c, sp, sm), pol, parts);
}

// over the angle: in x = ln(-t) (dc = (-t) dx / (2 E p)), which flattens the t channel's forward peak; 48-point Gauss-Legendre
double wwSigmaProd(const WWParams& P, double sqrtS, double sp, double sm, int pol, int parts) {
    if (sqrtS <= std::sqrt(sp) + std::sqrt(sm)) return 0;
    const Kin k0 = kinematics(sqrtS, 0, sp, sm);
    const double a = 2 * k0.E * (k0.Ep - k0.p) - sp, b = 2 * k0.E * (k0.Ep + k0.p) - sp;   // -t at c = 1 and c = -1
    if (!(a > 0)) return 0;
    const double x0 = std::log(a), x1 = std::log(b), h = 0.5 * (x1 - x0), m = 0.5 * (x0 + x1);
    const std::vector<double>& X = glNodes(48, false);
    const std::vector<double>& W = glNodes(48, true);
    double sum = 0;
    for (std::size_t i = 0; i < X.size(); i++) {
        const double mt = std::exp(m + h * X[i]);
        const double c = (k0.Ep - (mt + sp) / (2 * k0.E)) / k0.p;
        sum += W[i] * dsdcOf(P, kinematics(sqrtS, std::max(-1.0, std::min(1.0, c)), sp, sm), pol, parts) * mt / (2 * k0.E * k0.p);
    }
    return sum * h;
}
double wwSigmaOnShell(const WWParams& P, double sqrtS, int pol, int parts) { return wwSigmaProd(P, sqrtS, P.MW * P.MW, P.MW * P.MW, pol, parts); }
// Eq. (46)-(49): at fixed s the CC03 cross section of W masses sqrt(s+-) is a sum of the three kinematic functions times couplings that depend on s
// alone. As printed, Eq. (46) leaves out the phase-space factor sqrt(lambda) / s^2 that Eq. (52) shows: here
//   sigma_prod(s; s+, s-) s+ s- = (sqrt(lambda) / s) [c33 G33 + c3f G3f + cff Gff],
// which the tests check point by point. The three numbers are found from the amplitude at three pairs (s+, s-) (a 3 x 3 linear solve).
WWCoeffs wwCoeffs(const WWParams& P, double sqrtS, int pol) {
    const double s = sqrtS * sqrtS;
    const double pts[3][2] = {{0.10 * s, 0.12 * s}, {0.15 * s, 0.07 * s}, {0.05 * s, 0.20 * s}};
    double A[3][4];
    for (int i = 0; i < 3; i++) {
        const double sp = pts[i][0], sm = pts[i][1], r = std::sqrt(kallen(s, sp, sm)) / s;
        A[i][0] = r * wwG33(s, sp, sm); A[i][1] = r * wwG3f(s, sp, sm); A[i][2] = r * wwGff(s, sp, sm);
        A[i][3] = wwSigmaProd(P, sqrtS, sp, sm, pol) * sp * sm;
    }
    for (int c = 0; c < 3; c++) {                                // Gauss-Jordan with partial pivoting
        int piv = c;
        for (int r = c + 1; r < 3; r++) if (std::fabs(A[r][c]) > std::fabs(A[piv][c])) piv = r;
        for (int k = 0; k < 4; k++) std::swap(A[c][k], A[piv][k]);
        for (int r = 0; r < 3; r++) {
            if (r == c) continue;
            const double f = A[r][c] / A[c][c];
            for (int k = c; k < 4; k++) A[r][k] -= f * A[c][k];
        }
    }
    return WWCoeffs{A[0][3] / A[0][0], A[1][3] / A[1][1], A[2][3] / A[2][2]};
}
double wwSigma0Of(const WWCoeffs& C, double sqrtS, double sp, double sm, double MW) {
    const double s = sqrtS * sqrtS;
    if (sqrtS <= std::sqrt(sp) + std::sqrt(sm) || sp <= 0 || sm <= 0 || !(kallen(s, sp, sm) > 0)) return 0;
    const double M4 = MW * MW * MW * MW;
    return std::sqrt(kallen(s, sp, sm)) / s * (C.c33 * wwG33(s, sp, sm) + C.c3f * wwG3f(s, sp, sm) + C.cff * wwGff(s, sp, sm)) / M4;
}
double wwSigma0(const WWParams& P, double sqrtS, double sp, double sm) {
    const double M2 = P.MW * P.MW;
    return wwSigmaProd(P, sqrtS, sp, sm) * (sp / M2) * (sm / M2);
}

// Eq. (43)-(44). One W's mass integral, int_0^hi rho(x) g(x) dx, with g going as sqrt(hi - x) at the phase-space edge hi. Up to xc = M^2 + 25 M Gamma
// (25 widths above the peak) in phi (x = M^2 + M Gamma tan(phi): rho dx = dphi / pi, flat across the peak); from xc to hi in x itself with
// x = hi - (hi - xc) v^2, which makes the square root smooth in v. When the edge is below xc, the phi range takes the same v^2 map toward its end.
// n-point Gauss-Legendre in each part.
namespace {
template <class G>
double bwIntegral(double M2, double MG, double hi, int n, const G& g) {
    const std::vector<double>& X = glNodes(n, false);
    const std::vector<double>& W = glNodes(n, true);
    const double xc = M2 + 25 * MG, top = std::min(hi, xc);
    const double p0 = std::atan(-M2 / MG), p1 = std::atan((top - M2) / MG);
    double sum = 0;
    if (p1 > p0)
        for (std::size_t i = 0; i < X.size(); i++) {
            const double v = 0.5 + 0.5 * X[i];
            const double ph = hi <= xc ? p1 - (p1 - p0) * v * v : p0 + (p1 - p0) * v;
            const double jac = (hi <= xc ? 2 * (p1 - p0) * v : (p1 - p0)) * 0.5;
            sum += W[i] * jac / kPi * g(std::max(0.0, M2 + MG * std::tan(ph)));
        }
    // the tail above 25 widths in y = 1 / (x - M^2): there the Breit-Wigner is flat in y, MG / (pi (1 + MG^2 y^2)). y = yh + (yc - yh) v^2 puts the
    // nodes near the edge x = hi (y = yh), where g has its square-root zero (0.129.0: the plain x map lost up to 2 percent as Gamma -> 0)
    if (hi > xc) {
        const double yc = 1 / (xc - M2), yh = 1 / (hi - M2);
        for (std::size_t i = 0; i < X.size(); i++) {
            const double v = 0.5 + 0.5 * X[i], y = yh + (yc - yh) * v * v, jac = 2 * (yc - yh) * v * 0.5;
            sum += W[i] * jac * MG / (kPi * (1 + MG * MG * y * y)) * g(M2 + 1 / y);
        }
    }
    return sum;
}
}  // namespace
double wwSigmaCC03(const WWParams& P, double sqrtS, int nodes) {
    const double M2 = P.MW * P.MW, MG = P.MW * P.GW, S = sqrtS * sqrtS;
    if (!(MG > 0)) return wwSigmaOnShell(P, sqrtS);
    const WWCoeffs C = wwCoeffs(P, sqrtS, 0);
    return bwIntegral(M2, MG, S, nodes, [&](double sp) {
        const double lim = std::pow(std::max(0.0, sqrtS - std::sqrt(sp)), 2);
        if (!(lim > 0)) return 0.0;
        return bwIntegral(M2, MG, lim, nodes, [&](double sm) { return wwSigma0Of(C, sqrtS, sp, sm, P.MW); });
    });
}

// the app's table: wwSigmaCC03 (wwPdg) every kWWStep GeV from kWWMinSqrtS to kWWMaxSqrtS, made once. It is read linearly between the nodes.
// 48 nodes per mass from 2 M_W + 5 GeV up (2e-5 from 160 nodes). 96 below (48 is 2.5e-3 off at 150 GeV, 96 and 160 agree to 1e-6).
const std::vector<double>& wwTable() {
    static const std::vector<double> t = [] {
        std::vector<double> v(static_cast<std::size_t>(kWWTableN));
        const WWParams P = wwPdg();
        for (int i = 0; i < kWWTableN; i++) { const double E = kWWMinSqrtS + kWWStep * i; v[std::size_t(i)] = wwSigmaCC03(P, E, E < 2 * P.MW + 5 ? 96 : 48); }
        return v;
    }();
    return t;
}
double wwTableRead(const double* t, double sqrtS) {
    if (!(sqrtS >= kWWMinSqrtS)) return 0;
    const double x = (sqrtS - kWWMinSqrtS) / kWWStep;
    const int i = std::min(kWWTableN - 2, int(x));
    const double f = x - i;
    return std::max(0.0, t[i] + f * (t[i + 1] - t[i]));
}
double sigmaWW(double sqrtS) { return wwTableRead(wwTable().data(), sqrtS); }

double wwG3f(double s, double sp, double sm) {
    const double l = kallen(s, sp, sm), r = std::sqrt(l), L = std::log((s - sp - sm + r) / (s - sp - sm - r)) / r;
    const double q = s * sp + s * sm + sp * sm;
    return ((s - sp - sm) * (l + 12 * q) - 24 * sp * sm * q * L) / 48;
}

double wwGff(double s, double sp, double sm) {
    const double l = kallen(s, sp, sm), r = std::sqrt(l), L = std::log((s - sp - sm + r) / (s - sp - sm - r)) / r;
    return (l + 12 * s * (sp + sm) - 48 * sp * sm + 24 * sp * sm * (s - sp - sm) * L) / 48;
}
double wwG33(double s, double sp, double sm) {
    const double l = kallen(s, sp, sm);
    return l * (l + 12 * (s * sp + s * sm + sp * sm)) / 192;
}

const char* wwFinalName(WMode a, WMode b) {
    const int had = (a == WMode::Hadrons ? 1 : 0) + (b == WMode::Hadrons ? 1 : 0);
    return had == 2 ? "fully hadronic" : had == 1 ? "semileptonic" : "fully leptonic";
}

namespace {

WMode pickMode(Rng& r) {
    const double u = r.uniform() * (kWBrE + kWBrMu + kWBrTau + kWBrHad);   // (the four fractions add to 1.0013: picked in proportion)
    return u < kWBrE ? WMode::ENu : u < kWBrE + kWBrMu ? WMode::MuNu : u < kWBrE + kWBrMu + kWBrTau ? WMode::TauNu : WMode::Hadrons;
}
// a hadronic W+'s up-type quark (2 u, 4 c) and down-type antiquark (1 d, 3 s, 5 b) by |V_ij|^2
void pickQuarks(Rng& r, int& up, int& down) {
    const double w[6] = {kVud * kVud, kVus * kVus, kVub * kVub, kVcd * kVcd, kVcs * kVcs, kVcb * kVcb};
    double tot = 0;
    for (double x : w) tot += x;
    double u = r.uniform() * tot;
    int i = 5;
    for (int k = 0; k < 6; k++) { if (u < w[k]) { i = k; break; } u -= w[k]; }
    up = i < 3 ? 2 : 4;
    down = i % 3 == 0 ? 1 : i % 3 == 1 ? 3 : 5;
}
// the decay current J^mu = u-bar_L(f) gamma^mu omega_- v(fbar) of two massless fermions (the W's V-A coupling; constants left out)
C4 current(const P4& f, const P4& fbar) {
    const Sp a = spinorOf(f, -1), b = spinorOf(fbar, -1);   // (left-chiral: omega_- keeps b; the antifermion's helicity is +1/2)
    C4 J;
    const C4 e[4] = {real4(1, 0, 0, 0), real4(0, 1, 0, 0), real4(0, 0, 1, 0), real4(0, 0, 0, 1)};
    for (int mu = 0; mu < 4; mu++) {
        const cd g = mu == 0 ? cd(1) : cd(-1);              // gamma^mu = (e_mu-slash) / g_mu mu
        J.v[mu] = bar(a, slash(e[mu], b)) / g;
    }
    return J;
}
double invSum(const C4& J) {                                 // sum over the three polarisations of |eps.J|^2 = -J.J* for a conserved current
    return -(std::norm(J.v[0]) - std::norm(J.v[1]) - std::norm(J.v[2]) - std::norm(J.v[3]));
}

}  // namespace

WWEvent generateWW(double sqrtS, Rng& r) {
    WWEvent ev;
    const WWParams P = wwPdg();
    const double S = sqrtS * sqrtS, M2 = P.MW * P.MW, MG = P.MW * P.GW;
    if (sigmaWW(sqrtS) <= 0) return ev;
    // 1. the W masses: s+- from the Breit-Wigner (rho of Eq. (44)), kept with the weight sigma0 under its largest value on a 24 x 24 grid times 1.25
    //    (a found bound, not a proven one)
    thread_local double boundE = -1, bound = 0;
    thread_local WWCoeffs C;
    const double phi0 = std::atan((0 - M2) / MG), phi1 = std::atan((S - M2) / MG);
    if (boundE != sqrtS) {
        C = wwCoeffs(P, sqrtS, 0);
        bound = 0;
        for (int i = 0; i <= 24; i++)
            for (int j = 0; j <= 24; j++) {
                const double sp = std::max(0.0, M2 + MG * std::tan(phi0 + (phi1 - phi0) * (i + 0.5) / 25));
                const double sm = std::max(0.0, M2 + MG * std::tan(phi0 + (phi1 - phi0) * (j + 0.5) / 25));
                bound = std::max(bound, wwSigma0Of(C, sqrtS, sp, sm, P.MW));
            }
        bound *= 1.25;
        boundE = sqrtS;
    }
    double sp = M2, sm = M2;
    bool got = false;
    for (int it = 0; it < 200000 && !got; it++) {
        sp = std::max(0.0, M2 + MG * std::tan(phi0 + (phi1 - phi0) * r.uniform()));
        sm = std::max(0.0, M2 + MG * std::tan(phi0 + (phi1 - phi0) * r.uniform()));
        if (std::sqrt(sp) + std::sqrt(sm) >= sqrtS) continue;
        got = wwSigma0Of(C, sqrtS, sp, sm, P.MW) >= bound * r.uniform();
    }
    if (!got) return ev;
    // 2. the angle by dsigma/dcos under its largest value on a 64-point grid times 1.25, then the electron's helicity by its share there
    const auto f = [&](double c) { return wwDsdc(P, sqrtS, c, sp, sm); };
    double fmax = 0;
    for (int i = 0; i <= 64; i++) fmax = std::max(fmax, f(-1 + 2.0 * i / 64));
    fmax *= 1.25;
    double c = 0;
    got = false;
    for (int it = 0; it < 1000000 && !got; it++) { c = 2 * r.uniform() - 1; got = f(c) >= fmax * r.uniform(); }
    if (!got) return ev;
    const Kin k = kinematics(sqrtS, c, sp, sm);
    const double wl = wwDsdc(P, sqrtS, c, sp, sm, -1), wr = wwDsdc(P, sqrtS, c, sp, sm, +1);
    const int kappa = r.uniform() * (wl + wr) < wl ? -1 : 1;
    // 3. the decays: the directions in each W's rest frame, kept with |M_4f|^2 / (sum_lambda |M_prod|^2 x N+ x N-) <= 1 (Cauchy-Schwarz), the
    //    four-fermion amplitude M_4f = M_prod(J+, J-) (the polarisation sum -g + k k / m^2 contracted with conserved currents gives -J)
    ev.mode[0] = pickMode(r); ev.mode[1] = pickMode(r);
    const P4 Wp{k.Ep, -k.p * k.sn, 0, -k.p * c}, Wm{k.Em, k.p * k.sn, 0, k.p * c};
    const double mp = std::sqrt(sp), mm = std::sqrt(sm);
    // the rotation by phi about the beam is applied at the end (the amplitude is computed in the plane y = 0)
    C4 ep[3], em[3];
    polarisations(k.Ep, k.p, -k.sn, -c, sp, ep);
    polarisations(k.Em, k.p, k.sn, c, sm, em);
    double prodSum = 0;
    for (int a = 0; a < 2; a++) for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) prodSum += std::norm(amplitude(P, k, kappa, a, ep[i], em[j], kWWAll));
    V3 dp, dm;
    P4 fp, fpb, fm, fmb;
    got = false;
    for (int it = 0; it < 100000 && !got; it++) {
        dp = randomDirection(r); dm = randomDirection(r);
        P4 a1, a2, b1, b2;
        twoBodyAtRest(mp, 0, 0, dp, a1, a2);                // W+ -> f (nu or up quark) along dp, fbar (l+ or down antiquark) opposite
        twoBodyAtRest(mm, 0, 0, dm, b1, b2);                // W- -> f (l- or down quark) along dm, fbar (nubar or up antiquark) opposite
        fp = boostFromRest(a1, Wp, mp); fpb = boostFromRest(a2, Wp, mp);
        fm = boostFromRest(b1, Wm, mm); fmb = boostFromRest(b2, Wm, mm);
        const C4 Jp = current(fp, fpb), Jm = current(fm, fmb);
        double m4 = 0;
        for (int a = 0; a < 2; a++) m4 += std::norm(amplitude(P, k, kappa, a, Jp, Jm, kWWAll));
        got = m4 >= prodSum * invSum(Jp) * invSum(Jm) * r.uniform();
    }
    if (!got) return ev;
    // 4. the final particles (with their masses) along the same directions, each W's set made in its rest frame and boosted
    const double ph = 2 * kPi * r.uniform(), cph = std::cos(ph), sph = std::sin(ph);
    const auto rot = [&](const P4& v) { return P4{v.E, v.px * cph - v.py * sph, v.px * sph + v.py * cph, v.pz}; };
    const auto rotV = [&](const V3& v) { return V3{v.x * cph - v.y * sph, v.x * sph + v.y * cph, v.z}; };
    ev.fermion[0][0] = rot(fp); ev.fermion[0][1] = rot(fpb); ev.fermion[1][0] = rot(fm); ev.fermion[1][1] = rot(fmb);
    for (int w = 0; w < 2; w++) {
        const P4 W = rot(w == 0 ? Wp : Wm);
        const double m = w == 0 ? mp : mm;
        const V3 d = rotV(w == 0 ? dp : dm);                // the fermion's direction in the W's rest frame (rotated with the rest)
        std::vector<int> ids;
        std::vector<P4> ps;
        if (ev.mode[w] == WMode::Hadrons) {
            int up = 2, down = 1;
            pickQuarks(r, up, down);
            const int q = w == 0 ? up : down, qb = w == 0 ? down : up;   // W+: up quark along d, down antiquark opposite; W-: down quark, up antiquark
            ev.quarks[w][0] = q; ev.quarks[w][1] = -qb;
            if (!fragmentPair(q, qb, m, d, r, ids, ps)) return WWEvent{};
        } else {
            const int l = ev.mode[w] == WMode::ENu ? kElectron : ev.mode[w] == WMode::MuNu ? kMuon : kTau;
            const int nu = l + 1;
            // W+: nu along d, l+ opposite; W-: l- along d, nubar opposite
            const int idA = w == 0 ? nu : l, idB = w == 0 ? -l : -nu;
            P4 a, b;
            twoBodyAtRest(m, mass(idA), mass(idB), d, a, b);
            ids = {idA, idB}; ps = {a, b};
        }
        for (std::size_t i = 0; i < ids.size(); i++) { ev.ids.push_back(ids[i]); ev.ps.push_back(boostFromRest(ps[i], W, m)); ev.fromW.push_back(w); }
    }
    ev.sp = sp; ev.sm = sm; ev.cosT = c;
    ev.ok = true;
    return ev;
}

}  // namespace collider
