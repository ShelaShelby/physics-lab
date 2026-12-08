// 0.104.0: relativistic kinematics for the Collider Lab (double precision). The formulas are PDG 2025 Review 49, Kinematics
// (native/data/collider/pdg2025_kinematics.extract.txt): the two-body momentum (49.17) with the Kallen function, the Lorentz boost (49.1-49.2,
// written here with the parent's four-momentum, which keeps full precision for fast particles), and three-body decays with a uniform Dalitz plot
// for a constant |M|^2 (Sec. 49.4.3.1). No graphics: everything here is unit-tested (tests/test_collider.cpp).
#pragma once

#include <cstdint>

namespace collider {

struct V3 {
    double x = 0, y = 0, z = 0;
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(double k) const { return {x * k, y * k, z * k}; }
    double dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
    double norm() const;
};

struct P4 {                                   // (E, px, py, pz), GeV
    double E = 0, px = 0, py = 0, pz = 0;
    P4 operator+(const P4& o) const { return {E + o.E, px + o.px, py + o.py, pz + o.pz}; }
    P4 operator-(const P4& o) const { return {E - o.E, px - o.px, py - o.py, pz - o.pz}; }
    V3 p3() const { return {px, py, pz}; }
    double p() const;                         // |p|
    double pt() const;                        // transverse to the beam (z)
    double m2() const { return E * E - px * px - py * py - pz * pz; }
    double m() const;                         // invariant mass (0 if m2 < 0 by rounding)
    double beta() const { return E > 0 ? p() / E : 0; }
    double gamma(double mass) const { return mass > 0 ? E / mass : 0; }
};
P4 fromMomentum(const V3& p, double mass);     // E = sqrt(p^2 + m^2)
double dot(const P4& a, const P4& b);         // Minkowski product (+ - - -)

double kallen(double a, double b, double c);  // lambda(a, b, c) = a^2 + b^2 + c^2 - 2ab - 2ac - 2bc
double twoBodyP(double M, double m1, double m2);   // (49.17): |p1| = |p2| = sqrt(lambda(M^2, m1^2, m2^2)) / 2M (0 below threshold)
// The boost from the rest frame of a parent with four-momentum P (mass M) into the frame where it has P: v in its rest frame -> lab.
P4 boostFromRest(const P4& v, const P4& P, double M);
P4 boostToRest(const P4& v, const P4& P, double M);   // the inverse

// A small deterministic random number source (splitmix64): the same numbers on every compiler and system.
struct Rng {
    std::uint64_t s = 0x9E3779B97F4A7C15ull;
    explicit Rng(std::uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    std::uint64_t next();
    double uniform();                         // [0, 1), 53 bits
    double uniformOpen();                     // (0, 1]: safe under -ln
};
V3 randomDirection(Rng& r);                   // uniform on the sphere

// Decays at rest (the parent at rest, mass M): the daughters' four-momenta, summing to (M, 0, 0, 0).
void twoBodyAtRest(double M, double m1, double m2, const V3& dir1, P4& d1, P4& d2);   // daughter 1 along dir1 (a unit vector)
// three bodies with a flat Dalitz plot (constant |M|^2), at a random orientation; false if below threshold
bool threeBodyAtRest(double M, const double m[3], Rng& r, P4 out[3]);
// V-A (Standard Model) weak decay of a lepton l -> l' nubar nu, unpolarised: |M|^2 proportional to (P.p_nubar)(p_l'.p_nu) (Michel rho = 3/4);
// out[0] the charged lepton, out[1] its antineutrino, out[2] the parent's neutrino. Accept-reject on the flat Dalitz plot.
bool vaDecayAtRest(double M, const double m[3], Rng& r, P4 out[3]);

}  // namespace collider
