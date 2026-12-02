// 0.78.0: the direction an emitted (or absorbed) photon takes: the electric-dipole radiation pattern.
// A dipole d oscillating at the line's frequency radiates dP/dOmega proportional to |(n x d) x n|^2 = |d|^2 - |n . d|^2 (n the direction, d complex):
// J. D. Jackson, "Classical Electrodynamics", 3rd ed. (Wiley, 1999), sect. 9.2 (electric dipole fields and radiation). In quantum mechanics d is the
// transition's dipole matrix element <final| r |initial> (B. H. Bransden and C. J. Joachain, "Physics of Atoms and Molecules", 2nd ed. (2003), ch. 4,
// the dipole approximation). Normalised to 1 over the sphere: p(n) = 3 / (8 pi) (1 - |n . u|^2), u = d / |d|.
//   Delta m = 0 (d along z): p = 3 / (8 pi) sin^2 theta about the quantisation axis z: no light along z.
//   Delta m = +-1 (d = (x +- i y) / sqrt 2): p = 3 / (16 pi) (1 + cos^2 theta).
// A real orbital (2p x ...) is a mix of +m and -m: its d is real and points along a fixed axis, p = 3 / (8 pi) sin^2 of the angle from that axis.
// Limits: dipole (E1) light only, no polarisation drawn, one electron (the many-electron atoms do not know m: their photons keep a random direction in the
// picture's plane, and the text says so).
#pragma once

#include <complex>
#include <functional>

namespace atom {

// d = <to| (x, y, z) / r |from>, the angular integral over the sphere (the radial part only scales it), made a unit vector. false: d = 0 (no dipole line).
// Ids are real orbitals or complex states (atom_core.h complexState). Worked out on 20,000 Fibonacci points, cached.
bool dipoleUnit(int fromId, int toId, std::complex<double> u[3]);
// p(n) = 3 / (8 pi) (1 - |n . u|^2): the photons' directions per steradian (n a unit vector)
double dipolePattern(const std::complex<double> u[3], const double n[3]);
// a direction drawn from p (rejection from directions even over the sphere; rnd gives numbers in [0, 1))
void drawDipoleDirection(const std::complex<double> u[3], const std::function<double()>& rnd, double n[3]);


// 0.101.3: the pattern of a DIRAC cloud's jump (the Hydrogen-like atom with Dirac on), where the cubic-harmonic ids above do not apply: the cloud is the state |n l j m = +j>
// (lined up on z) or its round average over m, jumping to the shell (n' l') with j' (every final m', none observed).
// The photon's dipole component q = m' - m (-1, 0, +1) has the odds w_q = (2j + 1) (j' 1 j; -m' q m)^2 (Wigner-Eckart theorem; the 3j symbol of threej.h; A. R. Edmonds,
// "Angular Momentum in Quantum Mechanics" (1957) eq. (5.4.1); the odds add up to 1 by the 3j orthogonality, eq. (3.7.8)). Each component radiates its own pattern about z (Jackson sect. 9.2):
//   q = 0: 3 / (8 pi) sin^2 theta;  q = +-1: 3 / (16 pi) (1 + cos^2 theta).
// The sum over the final m' is incoherent (the final states differ, and a detector that does not look at the atom cannot tell them apart), so p(n) = sum_q w_q p_q(n).
// Round state (the average over m): every q alike, w = 1/3 each, p = 1 / (4 pi) (isotropic: the m-average of an unpolarised ensemble).
// Limits: electric dipole only, no polarisation drawn, the nuclear spin and the fine-structure splitting of the final level are not resolved.
// false: no E1 line (l' != l +- 1, or j' not within 1 of j, or j' = j = 0): w is left alone.
bool diracDipoleWeights(int l, int j2, int lp, int jp2, bool round, double w[3]);
// p(n) = sum_q w_q p_q(n) per steradian; w from diracDipoleWeights (index q + 1)
double diracDipolePattern(const double w[3], const double n[3]);
// a direction drawn from that pattern: the component q by its odds, then drawDipoleDirection for it
void drawDiracDirection(const double w[3], const std::function<double()>& rnd, double n[3]);

}  // namespace atom
