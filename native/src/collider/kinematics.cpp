// 0.104.0: see kinematics.h.
#include "collider/kinematics.h"

#include <algorithm>
#include <cmath>

#include "collider/pdg.h"

namespace collider {

double V3::norm() const { return std::sqrt(x * x + y * y + z * z); }
double P4::p() const { return std::sqrt(px * px + py * py + pz * pz); }
double P4::pt() const { return std::hypot(px, py); }
double P4::m() const { const double q = m2(); return q > 0 ? std::sqrt(q) : 0.0; }

P4 fromMomentum(const V3& p, double mass) { return {std::sqrt(p.dot(p) + mass * mass), p.x, p.y, p.z}; }
double dot(const P4& a, const P4& b) { return a.E * b.E - a.px * b.px - a.py * b.py - a.pz * b.pz; }

double kallen(double a, double b, double c) { return a * a + b * b + c * c - 2 * a * b - 2 * a * c - 2 * b * c; }
double twoBodyP(double M, double m1, double m2) {
    if (M < m1 + m2) return 0;
    const double l = kallen(M * M, m1 * m1, m2 * m2);
    return l > 0 ? std::sqrt(l) / (2 * M) : 0.0;
}

// E' = (E_P E + P.p) / M,  p' = p + P [ (P.p) / (M (E_P + M)) + E / M ]   (the boost with velocity P / E_P, gamma = E_P / M)
P4 boostFromRest(const P4& v, const P4& P, double M) {
    const double pp = P.px * v.px + P.py * v.py + P.pz * v.pz;
    const double k = pp / (M * (P.E + M)) + v.E / M;
    return {(P.E * v.E + pp) / M, v.px + P.px * k, v.py + P.py * k, v.pz + P.pz * k};
}
P4 boostToRest(const P4& v, const P4& P, double M) {
    const P4 Pr{P.E, -P.px, -P.py, -P.pz};
    return boostFromRest(v, Pr, M);
}

std::uint64_t Rng::next() {
    std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
double Rng::uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
double Rng::uniformOpen() { return 1.0 - uniform(); }

V3 randomDirection(Rng& r) {
    const double c = 2 * r.uniform() - 1, s = std::sqrt(std::max(0.0, 1 - c * c)), ph = 2 * kPi * r.uniform();
    return {s * std::cos(ph), s * std::sin(ph), c};
}

void twoBodyAtRest(double M, double m1, double m2, const V3& dir, P4& d1, P4& d2) {
    const double p = twoBodyP(M, m1, m2);
    const double E1 = (M * M + m1 * m1 - m2 * m2) / (2 * M);
    d1 = {E1, dir.x * p, dir.y * p, dir.z * p};
    d2 = {M - E1, -dir.x * p, -dir.y * p, -dir.z * p};          // (E2 = M - E1 keeps the energy sum exact)
}

namespace {
// a random rotation of the three vectors (uniform orientation): a random direction for the first axis and a random turn about it
void rotateRandom(P4 v[3], Rng& r) {
    const V3 a = randomDirection(r);
    V3 t = std::fabs(a.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0};
    V3 b{a.y * t.z - a.z * t.y, a.z * t.x - a.x * t.z, a.x * t.y - a.y * t.x};
    const double bn = b.norm(); b = b * (1 / bn);
    const V3 c{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const double ph = 2 * kPi * r.uniform(), cp = std::cos(ph), sp = std::sin(ph);
    const V3 b2 = b * cp + c * sp, c2 = c * cp - b * sp;
    for (int i = 0; i < 3; i++) {                     // the local frame (x, y, z) -> (b2, c2, a)
        const V3 p{v[i].px, v[i].py, v[i].pz};
        const V3 q = b2 * p.x + c2 * p.y + a * p.z;
        v[i].px = q.x; v[i].py = q.y; v[i].pz = q.z;
    }
}

// one point of the flat Dalitz plot (m12^2, m23^2), built as momenta in the parent's rest frame: particle 3 along +z, 1 in the x-z plane
bool dalitzPoint(double M, const double m[3], Rng& r, P4 out[3]) {
    const double M2 = M * M;
    const double a12 = (m[0] + m[1]) * (m[0] + m[1]), b12 = (M - m[2]) * (M - m[2]);
    const double a23 = (m[1] + m[2]) * (m[1] + m[2]), b23 = (M - m[0]) * (M - m[0]);
    for (int tries = 0; tries < 100000; tries++) {
        const double s12 = a12 + (b12 - a12) * r.uniform(), s23 = a23 + (b23 - a23) * r.uniform();
        const double E1 = (M2 + m[0] * m[0] - s23) / (2 * M), E3 = (M2 + m[2] * m[2] - s12) / (2 * M), E2 = M - E1 - E3;
        if (E1 < m[0] || E2 < m[1] || E3 < m[2]) continue;
        const double p1 = std::sqrt(E1 * E1 - m[0] * m[0]), p2 = std::sqrt(E2 * E2 - m[1] * m[1]), p3 = std::sqrt(E3 * E3 - m[2] * m[2]);
        if (p1 <= 0 || p3 <= 0) continue;
        const double c13 = (p2 * p2 - p1 * p1 - p3 * p3) / (2 * p1 * p3);   // p2 = -(p1 + p3)
        if (c13 < -1 || c13 > 1) continue;                                   // outside the Dalitz region
        const double s13 = std::sqrt(1 - c13 * c13);
        out[2] = {E3, 0, 0, p3};
        out[0] = {E1, p1 * s13, 0, p1 * c13};
        out[1] = {E2, -out[0].px, 0, -(out[0].pz + out[2].pz)};
        return true;
    }
    return false;
}
}  // namespace

bool threeBodyAtRest(double M, const double m[3], Rng& r, P4 out[3]) {
    if (M <= m[0] + m[1] + m[2]) return false;
    if (!dalitzPoint(M, m, r, out)) return false;
    rotateRandom(out, r);
    return true;
}

bool vaDecayAtRest(double M, const double m[3], Rng& r, P4 out[3]) {
    if (M <= m[0] + m[1] + m[2]) return false;
    const P4 P{M, 0, 0, 0};
    // (P.p_nubar)(p_l.p_nu) <= (M^2 - m_l^2)^2 / 16 for a massless antineutrino: with x = P.p_nubar = M E_nubar, p_l.p_nu = (M^2 - 2 x - m_l^2) / 2
    const double wMax = (M * M - m[0] * m[0]) * (M * M - m[0] * m[0]) / 16.0;
    for (int tries = 0; tries < 1000000; tries++) {
        if (!dalitzPoint(M, m, r, out)) return false;
        const double w = dot(P, out[1]) * dot(out[0], out[2]);
        if (w >= wMax * r.uniform()) { rotateRandom(out, r); return true; }
    }
    return false;
}

}  // namespace collider
