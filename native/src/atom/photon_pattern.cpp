#include "photon_pattern.h"

#include <algorithm>
#include <cstddef>

#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include "atom_core.h"
#include "threej.h"

namespace atom {

namespace {
constexpr double kPiP = 3.14159265358979323846;
std::complex<double> angOf(int id, double x, double y, double z) {
    const Orbital& o = orbitals()[std::size_t(stateOrbital(id))];
    return isComplexState(id) ? angularComplex(o.l, stateM(id), x, y, z) : std::complex<double>(angular(o.ang, x, y, z), 0);
}
}  // namespace

bool dipoleUnit(int fromId, int toId, std::complex<double> u[3]) {
    static const std::vector<std::array<double, 3>> sphere = [] {
        std::vector<std::array<double, 3>> P;
        const int N = 20000;
        const double g = kPiP * (3 - std::sqrt(5.0));
        for (int i = 0; i < N; i++) {
            const double z = 1 - 2 * (i + 0.5) / N, r = std::sqrt(1 - z * z);
            P.push_back({r * std::cos(g * i), r * std::sin(g * i), z});
        }
        return P;
    }();
    // d and its size against the two angular parts' own sizes, as dipoleAngularSq (atom_core.cpp): |d|^2 / (sum |A|^2 sum |B|^2)
    static std::map<std::pair<int, int>, std::pair<std::array<std::complex<double>, 3>, double>> cache;
    auto it = cache.find({fromId, toId});
    if (it == cache.end()) {
        std::array<std::complex<double>, 3> d{};
        double na = 0, nb = 0;
        for (const auto& v : sphere) {
            const std::complex<double> A = angOf(fromId, v[0], v[1], v[2]), B = angOf(toId, v[0], v[1], v[2]);
            const std::complex<double> a = std::conj(B) * A;
            for (int c = 0; c < 3; c++) d[std::size_t(c)] += a * v[std::size_t(c)];
            na += std::norm(A); nb += std::norm(B);
        }
        const double rel = (std::norm(d[0]) + std::norm(d[1]) + std::norm(d[2])) / (na * nb + 1e-300);
        it = cache.emplace(std::make_pair(fromId, toId), std::make_pair(d, rel)).first;
    }
    const std::array<std::complex<double>, 3>& d = it->second.first;
    if (!(it->second.second > 1e-9)) return false;                     // (no dipole line: the integral is rounding only)
    const double n2 = std::norm(d[0]) + std::norm(d[1]) + std::norm(d[2]);
    const double s = 1 / std::sqrt(n2);
    for (int c = 0; c < 3; c++) u[c] = d[std::size_t(c)] * s;
    return true;
}

double dipolePattern(const std::complex<double> u[3], const double n[3]) {
    const std::complex<double> nd = n[0] * u[0] + n[1] * u[1] + n[2] * u[2];
    return 3 / (8 * kPiP) * (1 - std::norm(nd));
}

void drawDipoleDirection(const std::complex<double> u[3], const std::function<double()>& rnd, double n[3]) {
    for (int tries = 0; tries < 1000; tries++) {                       // (the pattern's top is 3 / (8 pi): accepted with p / top = 1 - |n . u|^2, at least 2/3 of the time on average)
        const double z = 2 * rnd() - 1, ph = 2 * kPiP * rnd(), r = std::sqrt(std::max(0.0, 1 - z * z));
        n[0] = r * std::cos(ph); n[1] = r * std::sin(ph); n[2] = z;
        const std::complex<double> nd = n[0] * u[0] + n[1] * u[1] + n[2] * u[2];
        if (rnd() < 1 - std::norm(nd)) return;
    }
}

bool diracDipoleWeights(int l, int j2, int lp, int jp2, bool round, double w[3]) {
    const bool jOk = j2 >= 1 && (j2 == 2 * l + 1 || j2 == 2 * l - 1), jpOk = jp2 >= 1 && (jp2 == 2 * lp + 1 || jp2 == 2 * lp - 1);
    if (std::abs(l - lp) != 1 || !jOk || !jpOk || std::abs(j2 - jp2) > 2) return false;   // Delta l = +-1, j = l +- 1/2, j' = l' +- 1/2, |Delta j| <= 1
    double v[3] = {0, 0, 0}, tot = 0;
    for (int q = -1; q <= 1; q++) {
        const int mp2 = j2 + 2 * q;                                   // 2m' = 2m + 2q, m = +j
        if (std::abs(mp2) > jp2) continue;
        const double t = threeJ(jp2, 2, j2, -mp2, 2 * q, j2);
        v[q + 1] = (j2 + 1) * t * t;
        tot += v[q + 1];
    }
    if (!(tot > 0)) return false;
    for (int q = 0; q < 3; q++) w[q] = round ? 1.0 / 3 : v[q] / tot;
    return true;
}
double diracDipolePattern(const double w[3], const double n[3]) {
    const double c2 = n[2] * n[2];
    return w[1] * 3 / (8 * kPiP) * (1 - c2) + (w[0] + w[2]) * 3 / (16 * kPiP) * (1 + c2);
}
void drawDiracDirection(const double w[3], const std::function<double()>& rnd, double n[3]) {
    using cd = std::complex<double>;
    const double s = 1 / std::sqrt(2.0), tot = w[0] + w[1] + w[2];
    const double pick = rnd() * tot;
    const cd up[3] = {s, cd(0, s), 0}, um[3] = {s, cd(0, -s), 0}, uz[3] = {0, 0, 1};   // d = (x + i y) / sqrt 2 (q = +1), (x - i y) / sqrt 2 (q = -1), z (q = 0)
    drawDipoleDirection(pick < w[0] ? um : pick < w[0] + w[1] ? uz : up, rnd, n);
}

}  // namespace atom
