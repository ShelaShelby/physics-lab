// 0.114.0: a two-level atom driven by a laser (Rabi oscillations with spontaneous decay): the optical Bloch equations, and how the lab draws the electron cloud of its density matrix.
// No drawing here, so it can be tested.
//
// THE EQUATIONS. Two levels g = 1 (here hydrogen 1s) and e = 2 (here 2p, m = 0), one classical laser mode of frequency omega_L near the transition frequency omega_0, in the
// rotating-wave approximation (RWA), with spontaneous decay of e to g at the rate Gamma (a Lindblad master equation). The source is D. A. Steck, "Rubidium 87 D Line Data",
// revision 2.3.4 (8 August 2025), sect. 4.2 "Resonance Fluorescence in a Two-Level Atom", eqs. (46) and (47) (native/data/fields/steck_rubidium87_obe.extract.txt):
//   d rho_ee / dt = -(i Omega / 2)(rho~_ge - rho~_eg) - Gamma rho_ee
//   d rho~_ge / dt = -(gamma + i Delta) rho~_ge - (i Omega / 2)(rho_ee - rho_gg)
// with Omega the resonant Rabi frequency, Delta = omega_L - omega_0 the detuning, Gamma = 1 / tau, gamma = Gamma / 2 (pure radiative damping: no collisions) and rho~_ge = rho_ge exp(-i Delta t)
// the slowly varying coherence. (The same equations are in C. J. Foot, Atomic Physics (OUP 2005), ch. 7, with w of the other sign.) Written for the Bloch vector
//   u + i v = 2 rho~_ge   (= 2 rho_12 below),   w = rho_ee - rho_gg = rho_22 - rho_11,
// they are (worked out from Steck's (46) here, line by line in rabi.cpp):
//   du/dt = Delta v - (Gamma / 2) u
//   dv/dt = -Delta u - Omega w - (Gamma / 2) v
//   dw/dt = Omega v - Gamma (w + 1)
// Steady state (Steck eq. 47): rho_22 = (Omega / Gamma)^2 / (1 + 4 (Delta / Gamma)^2 + 2 (Omega / Gamma)^2) = (Omega^2 / 4) / (Delta^2 + Gamma^2 / 4 + Omega^2 / 2).
//
// THE SOLVER. For a constant laser (Omega, Delta, Gamma fixed over a step) the equations are linear, x' = M x + b, x = (u, v, w), b = (0, 0, -Gamma). blochStep solves them EXACTLY over
// a step of any length: x(t + h) = E x(t) + f, where [[E, f], [0, 1]] = exp(h [[M, b], [0, 0]]) (a 4 x 4 matrix exponential, by scaling and squaring of its Taylor series to double
// precision). No time step error, so a pi pulse is a pi pulse whatever the frame rate. The exact solution keeps u^2 + v^2 + w^2 <= 1 (the density matrix stays positive); the
// computed one keeps it to rounding (tested to 1e-12 over long, stiff runs).
//
// THE CLOUD. Each dot of the cloud was made as a sample of q(x) = (|A|^2 + |B|^2) / 2 (A = psi_1s, B = psi_2p0, normalised), with both amplitudes stored (AtomState::sa), as for a
// superposition. The density of the state rho is
//   n(x) = rho_11 |A|^2 + rho_22 |B|^2 + 2 Re(rho_12 A B*)
// and |rho_12|^2 <= rho_11 rho_22 (Cauchy-Schwarz) gives 0 <= n <= |A|^2 + |B|^2 = 2 q: a dot is shown with the odds n / (2 q) against its fixed random number. The dots shown are
// then exact samples of n, and no dot is made again when rho changes.
// The colour. rho = |r| |psi_r><psi_r| + (1 - |r|) I / 2 exactly, with r = (u, v, w), |r| <= 1 and psi_r the pure state of the unit vector r / |r|: a pure part of weight |r| and a fully
// mixed part of weight 1 - |r|. So n / (2 q) = (1 - |r|) / 2 + |r| |psi_r|^2 / (2 q). A dot whose random number falls in the first share belongs to the mixed part: it has no phase and is
// drawn in the neutral grey (kNeutralGroup). One in the second share belongs to the pure part: the colour of the phase of psi_r = a A + b e^(-i phi) B, as a superposition is coloured.
// As decay mixes the state, the grey share grows (1 - |r|); a pure state has none. (The split of rho into these two parts is exact; other splits of a mixed state exist, and the lab
// shows this one.)
// The picture is in the rotating frame: the real charge also sloshes at the light's frequency (about 2.5 x 10^15 Hz for Lyman alpha), far too fast to show; the cloud is strobed once
// per cycle of the light.
#pragma once

#include <complex>
#include <cstdint>

namespace atom {

struct Bloch { double u = 0, v = 0, w = -1; };                  // w = rho_22 - rho_11 (-1: all in the ground level); rho_12 = (u + i v) / 2
struct BlochRates { double omega = 0, delta = 0, gamma = 0; };  // the Rabi frequency, the detuning omega_L - omega_0 and the decay rate, all in one unit of 1 / time

Bloch blochStep(const Bloch& b, const BlochRates& r, double t);  // exact over a time t (in the rates' unit of time) for constant rates
inline double blochRho22(const Bloch& b) { return 0.5 * (1 + b.w); }
inline double blochRho11(const Bloch& b) { return 0.5 * (1 - b.w); }
inline std::complex<double> blochRho12(const Bloch& b) { return std::complex<double>(0.5 * b.u, 0.5 * b.v); }
double blochLength(const Bloch& b);                              // |r| = sqrt(u^2 + v^2 + w^2): 1 for a pure state, less for a mixed one
inline double blochPurity(const Bloch& b) { const double r = blochLength(b); return 0.5 * (1 + r * r); }   // Tr rho^2 = (1 + |r|^2) / 2: 1 pure, 1/2 fully mixed
double blochCoherence(const Bloch& b);                           // 2 |rho_12| / (2 sqrt(rho_11 rho_22)) = |rho_12| / sqrt(rho_11 rho_22): 1 for a pure state with both levels, 0 with no coherence (0 when a level is empty)
double blochSteadyRho22(const BlochRates& r);                    // Steck eq. (47)

// What the cloud needs: the pure part a A + b e^(-i phi) B (a, b >= 0, a^2 + b^2 = 1) of weight r = |r|, and the odds of the mixed part (1 - r) / 2.
struct RabiDraw { double a = 1, b = 0, emRe = 1, emIm = 0, r = 1, inc = 0; };   // emRe, emIm: e^(-i phi), phi = arg(u + i v)
RabiDraw rabiDraw(const Bloch& b);
constexpr int kNeutralGroup = 24;                                // the grey colour group of a dot of the mixed part (after the 24 phase bins 0 .. 23)
double rabiDotUniform(long i);                                   // the dot's fixed random number in [0, 1): the one AtomLab::superShown uses (splitmix64 of the index)
// the odds the dot with amplitudes A, B is shown: n / (|A|^2 + |B|^2) (0 where both are 0)
double rabiShownOdds(std::complex<double> A, std::complex<double> B, const RabiDraw& d);
// the colour group of dot i with amplitudes amp4 = (A re, A im, B re, B im): 255 not shown, kNeutralGroup the mixed part, else the phase bin of the pure part
int rabiGroupOf(const float* amp4, long i, const RabiDraw& d);

}  // namespace atom
