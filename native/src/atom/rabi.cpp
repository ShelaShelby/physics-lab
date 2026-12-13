#include "rabi.h"

#include <algorithm>
#include <cmath>

#include "phase_wheel.h"

namespace atom {

// Steck's eqs. (46) (rabi.h) for u + i v = 2 rho~_ge and w = rho_ee - rho_gg, gamma = Gamma / 2:
//   d rho_ee / dt = -(i Omega / 2)(rho~_ge - rho~_eg) - Gamma rho_ee = -(i Omega / 2)(i v) - Gamma rho_ee = (Omega / 2) v - Gamma rho_ee
//     so dw / dt = 2 d rho_ee / dt = Omega v - Gamma (w + 1)                                      (rho_ee = (1 + w) / 2)
//   d (u + i v) / dt = 2 d rho~_ge / dt = -(Gamma / 2 + i Delta)(u + i v) - i Omega w
//     real part: du / dt = -(Gamma / 2) u + Delta v;  imaginary part: dv / dt = -(Gamma / 2) v - Delta u - Omega w
// As x' = M x + c with x = (u, v, w):
//   M = [[-Gamma/2, Delta, 0], [-Delta, -Gamma/2, -Omega], [0, Omega, -Gamma]],  c = (0, 0, -Gamma).
// With Gamma = 0, x' = a x x (a cross product) with a = (Omega, 0, -Delta): (a x x) = (Delta v, -Delta u - Omega w, Omega v). The exact solution turns x round a by the angle |a| t.

namespace {
using M4 = double[4][4];
void mul(const M4 A, const M4 B, M4 C) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) { double s = 0; for (int k = 0; k < 4; k++) s += A[i][k] * B[k][j]; C[i][j] = s; }
}
// exp(X) for a 4 x 4 matrix: X scaled by 2^-s until its 1-norm is at most 1/2, the Taylor series summed until a term is below 1e-18 of the sum (at most 30 terms), then squared s times
void expm(const M4 X, M4 E) {
    double nrm = 0;
    for (int j = 0; j < 4; j++) { double c = 0; for (int i = 0; i < 4; i++) c += std::fabs(X[i][j]); nrm = std::max(nrm, c); }
    int s = 0;
    while (nrm > 0.5 && s < 200) { nrm *= 0.5; s++; }
    const double sc = std::ldexp(1.0, -s);
    M4 Y, T, N;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { Y[i][j] = X[i][j] * sc; T[i][j] = i == j ? 1 : 0; E[i][j] = T[i][j]; }
    for (int k = 1; k <= 30; k++) {
        mul(T, Y, N);
        double tn = 0;
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { T[i][j] = N[i][j] / k; E[i][j] += T[i][j]; tn = std::max(tn, std::fabs(T[i][j])); }
        if (tn < 1e-18) break;
    }
    for (int q = 0; q < s; q++) {
        mul(E, E, N);
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) E[i][j] = N[i][j];
    }
}
}  // namespace

Bloch blochStep(const Bloch& b, const BlochRates& r, double t) {
    if (!(t > 0)) return b;
    if (r.gamma == 0) {                                       // a pure rotation (Rodrigues' formula): the length stays exactly as it was, to rounding
        const double ax = r.omega, az = -r.delta, L = std::sqrt(ax * ax + az * az);
        if (!(L > 0)) return b;
        const double kx = ax / L, kz = az / L, th = L * t, c = std::cos(th), sn = std::sin(th);
        const double kxX[3] = {-kz * b.v, kz * b.u - kx * b.w, kx * b.v};      // k x (u, v, w) with k = (kx, 0, kz)
        const double kd = kx * b.u + kz * b.w;
        return Bloch{b.u * c + kxX[0] * sn + kx * kd * (1 - c), b.v * c + kxX[1] * sn, b.w * c + kxX[2] * sn + kz * kd * (1 - c)};
    }
    const double g = r.gamma;
    const M4 X = {{-g / 2 * t, r.delta * t, 0, 0}, {-r.delta * t, -g / 2 * t, -r.omega * t, 0}, {0, r.omega * t, -g * t, -g * t}, {0, 0, 0, 0}};
    M4 E;
    expm(X, E);                                               // [[exp(M t), integral of exp(M s) c ds over 0 .. t], [0, 1]]
    return Bloch{E[0][0] * b.u + E[0][1] * b.v + E[0][2] * b.w + E[0][3], E[1][0] * b.u + E[1][1] * b.v + E[1][2] * b.w + E[1][3], E[2][0] * b.u + E[2][1] * b.v + E[2][2] * b.w + E[2][3]};
}

double blochLength(const Bloch& b) { return std::sqrt(b.u * b.u + b.v * b.v + b.w * b.w); }

double blochCoherence(const Bloch& b) {
    const double d = std::sqrt(std::max(0.0, blochRho11(b) * blochRho22(b)));
    return d > 0 ? std::abs(blochRho12(b)) / d : 0;
}

double blochSteadyRho22(const BlochRates& r) {
    if (!(r.gamma > 0)) return std::nan("");                 // no decay: no steady state (it oscillates for ever)
    const double x = r.omega / r.gamma, d = r.delta / r.gamma;
    return x * x / (1 + 4 * d * d + 2 * x * x);             // Steck eq. (47)
}

RabiDraw rabiDraw(const Bloch& b) {
    RabiDraw d;
    const double r = blochLength(b);
    if (!(r > 0)) { d.r = 0; d.inc = 0.5; return d; }        // fully mixed: no pure part
    const double wh = std::max(-1.0, std::min(1.0, b.w / r));
    d.a = std::sqrt(0.5 * (1 - wh)); d.b = std::sqrt(0.5 * (1 + wh));
    // psi_r = a A + b e^(-i phi) B has rho_12 = a b e^(i phi) = (u + i v) / (2 r): phi = arg(u + i v)
    const double phi = (b.u == 0 && b.v == 0) ? 0.0 : std::atan2(b.v, b.u);
    d.emRe = std::cos(phi); d.emIm = -std::sin(phi);
    d.r = r; d.inc = 0.5 * (1 - r);
    return d;
}

double rabiDotUniform(long i) {                               // as AtomLab::superShown (atom_sim.cpp): splitmix64 of the dot's index
    std::uint64_t z = std::uint64_t(i) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL; z ^= z >> 31;
    return double(z >> 11) * (1.0 / 9007199254740992.0);
}

double rabiShownOdds(std::complex<double> A, std::complex<double> B, const RabiDraw& d) {
    const double S = std::norm(A) + std::norm(B);
    if (!(S > 0)) return 0;
    const std::complex<double> c = d.a * A + d.b * B * std::complex<double>(d.emRe, d.emIm);
    return d.inc + d.r * std::norm(c) / S;
}

int rabiGroupOf(const float* amp4, long i, const RabiDraw& d) {
    const std::complex<double> A(amp4[0], amp4[1]), B(amp4[2], amp4[3]);
    const double q = 0.5 * (std::norm(A) + std::norm(B));
    if (!(q > 0)) return 255;
    const std::complex<double> c = d.a * A + d.b * B * std::complex<double>(d.emRe, d.emIm);
    const double w = std::norm(c) / q, U = rabiDotUniform(i);             // (w / 2 = |c|^2 / (|A|^2 + |B|^2): written as superShown writes it)
    if (U < d.inc) return kNeutralGroup;                                  // the mixed part: no phase
    if (!(U < d.inc + d.r * (w / 2))) return 255;
    return phaseBin(std::arg(c));                                         // the pure part: the phase of psi_r, relative to 1s (as superPhase)
}

}  // namespace atom
