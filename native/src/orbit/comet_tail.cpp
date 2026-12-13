#include "comet_tail.h"

#include <algorithm>

#include <cmath>

#include "kepler.h"
#include "solar_data.h"
#include "units.h"

namespace orbit {
namespace tail {

double gmSunAuDay() { return units::kGMSun * units::kDay * units::kDay / (units::kAU * units::kAU * units::kAU); }

// Stumpff's functions C(z) = (1 - cos sqrt z) / z and S(z) = (sqrt z - sin sqrt z) / sqrt(z)^3 (cosh and sinh for z < 0); near 0 their series
// (C = sum (-z)^k / (2k + 2)!, S = sum (-z)^k / (2k + 3)!), where the closed forms lose digits.
static void stumpff(double z, double& C, double& S) {
    if (std::fabs(z) < 0.1) {
        double c = 0.5, s = 1.0 / 6.0, tc = 0.5, ts = 1.0 / 6.0;
        for (int k = 1; k <= 8; k++) {
            tc *= -z / ((2.0 * k + 1) * (2.0 * k + 2));
            ts *= -z / ((2.0 * k + 2) * (2.0 * k + 3));
            c += tc; s += ts;
        }
        C = c; S = s;
    } else if (z > 0) {
        const double q = std::sqrt(z);
        C = (1 - std::cos(q)) / z; S = (q - std::sin(q)) / (q * q * q);
    } else {
        const double q = std::sqrt(-z);
        C = (std::cosh(q) - 1) / -z; S = (std::sinh(q) - q) / (q * q * q);
    }
}

void propagate(const Vec3& r0, const Vec3& v0, double mu, double dt, Vec3& r, Vec3& v) {
    if (!(mu > 0)) { r = r0 + v0 * dt; v = v0; return; }   // no net force on the grain (beta = 1): a straight line
    const double R0 = length(r0), s0 = dot(r0, v0), vr0 = s0 / R0, al = 2 / R0 - dot(v0, v0) / mu, sm = std::sqrt(mu);
    // 0.98.2: Newton kept inside a bracket. F(chi) below rises with chi (F' = r > 0), and F(0) = -sqrt(mu) dt, so the root lies between 0 and a bound B on |chi|
    // (derived here): an ellipse moves chi = sqrt(a) (E - E0), and E - E0 <= n |dt| + 2 (Kepler's equation, |e sin E| <= 1), so |chi| <= sqrt(mu) alpha |dt| +
    // 2 / sqrt(alpha); a hyperbola is cut where sqrt(-z) = chi sqrt(-alpha) = 700 (cosh, sinh still finite in double; e^700 times the orbit's size is no place a
    // grain reaches in the 40 days drawn). A step that leaves the bracket (or is not a number) is a halving. Until 0.98.1 plain Newton from sqrt(mu) dt / r0, which for a
    // strongly hyperbolic grain (beta near 1, near perihelion) could step to cosh(sqrt(-z)) = infinity and a place that is not a number.
    const double sg = dt < 0 ? -1.0 : 1.0, B = al > 0 ? sm * std::fabs(dt) * al + 2.5 / std::sqrt(al) : (al < 0 ? 700 / std::sqrt(-al) : INFINITY);
    double lo = sg > 0 ? 0.0 : -B, hi = sg > 0 ? B : 0.0;
    double x = sm * dt / R0;                                   // the universal anomaly chi; this start is good while dt is short next to the orbit
    if (al < 0) {                                              // a hyperbola: the start of Vallado's KEPLER (Fundamentals of Astrodynamics and Applications, 4th ed., 2013, ch. 2)
        const double a = 1 / al, g = std::log(-2 * mu * al * dt / (s0 + sg * std::sqrt(-mu * a) * (1 - R0 * al)));   // (only a start: the bracket makes the root)
        if (std::isfinite(g) && g > 0) x = sg * std::sqrt(-a) * g;
    }
    x = std::clamp(x, std::min(lo, hi), std::max(lo, hi));
    double C = 0.5, S = 1.0 / 6.0;
    for (int it = 0; it < 200; it++) {                         // Newton on F(chi) = 0, the universal Kepler equation
        const double z = al * x * x;
        stumpff(z, C, S);
        const double F = R0 * vr0 / sm * x * x * C + (1 - al * R0) * x * x * x * S + R0 * x - sm * dt;
        const double Fp = R0 * vr0 / sm * x * (1 - z * S) + (1 - al * R0) * x * x * C + R0;
        if (F < 0) lo = x; else hi = x;                        // (F not a number: past the root, as F rises)
        double xn = x - F / Fp;
        if (!(xn > lo && xn < hi)) xn = std::isfinite(hi - lo) ? 0.5 * (lo + hi) : (F < 0 ? 2 * x : 0.5 * x);
        const double d = xn - x;
        x = xn;
        if (std::fabs(d) <= 1e-15 * std::max(1.0, std::fabs(x))) break;
    }
    stumpff(al * x * x, C, S);
    const double f = 1 - x * x / R0 * C, g = dt - x * x * x * S / sm;
    r = r0 * f + v0 * g;
    const double Rn = length(r);
    const double fd = sm / (Rn * R0) * (al * x * x * x * S - x), gd = 1 - x * x / Rn * C;
    v = r0 * fd + v0 * gd;
}

double sublimation(double rAU) {
    const double L = rAU / kSubR0;
    return kSubALN * std::pow(L, -kSubM) * std::pow(1 + std::pow(L, kSubN), -kSubK);
}
double cAuDay() { return units::kLightSpeed * units::kDay / units::kAU; }

Vec3 prAccel(const Vec3& r, const Vec3& v, double beta) {
    const double R = length(r), rdot = dot(r, v) / R;
    return (r * (rdot / R) + v) * (-beta * gmSunAuDay() / (cAuDay() * R * R));
}

void grainPropagate(const Vec3& r0, const Vec3& v0, double beta, double dt, Vec3& r, Vec3& v) {
    const double mu = (1 - beta) * gmSunAuDay(), h = 0.5 * dt;
    Vec3 x = r0, w = v0 + prAccel(r0, v0, beta) * (0.5 * h);
    propagate(x, w, mu, h, r, v);
    w = v + prAccel(r, v, beta) * h;
    x = r;
    propagate(x, w, mu, h, r, v);
    v = v + prAccel(r, v, beta) * (0.5 * h);
}

void grainHash(std::int64_t k, int i, double u[3]) {
    // splitmix64 (Steele, Lea & Flood 2014) of the grain's number, three times
    std::uint64_t z = static_cast<std::uint64_t>(k) * 64u + static_cast<std::uint64_t>(i);
    for (int j = 0; j < 3; j++) {
        z += 0x9E3779B97F4A7C15ull;
        std::uint64_t y = z;
        y = (y ^ (y >> 30)) * 0xBF58476D1CE4E5B9ull;
        y = (y ^ (y >> 27)) * 0x94D049BB133111EBull;
        y ^= y >> 31;
        u[j] = double(y >> 11) / 9007199254740992.0;
    }
}

Vec3 ionTailDirection(const Vec3& pos, const Vec3& vel, double windKmS) {
    const double r = length(pos);
    const Vec3 w = pos * (windKmS * 1e3 / r) - vel;            // the wind as the comet meets it
    return w * (1 / length(w));
}

void CometGrains::update(const CometData& c, double jdTDB) {
    const double step = kReleaseStepDays, mu = gmSunAuDay();
    now_ = jdTDB - kJ2000;
    nucNow_ = cometState(c, jdTDB).pos * (1 / units::kAU);
    const std::int64_t kNow = static_cast<std::int64_t>(std::floor(now_ / step));
    live_ = 0;
    int runFirst = -1, runEnd = -1;
    for (std::int64_t k = kNow - kReleases + 1; k <= kNow; k++) {
        const int row = static_cast<int>(((k % kReleases) + kReleases) % kReleases);
        Row& R = rows_[std::size_t(row)];
        if (R.k != k) {
            R.k = k;
            const State st = cometState(c, kJ2000 + double(k) * step);
            R.r0 = st.pos * (1 / units::kAU);
            R.v0 = st.vel * (units::kDay / units::kAU);
            const double R0 = length(R.r0), share = sublimation(R0) / sublimation(c.qAU);
            const Vec3 sun = R.r0 * (-1 / R0);                                   // the sunward direction, and two directions across it
            const Vec3 x1 = cross(sun, std::fabs(sun.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}), e1 = x1 * (1 / length(x1)), e2 = cross(sun, e1);
            R.on = false;
            for (int i = 0; i < kBetas; i++) {
                const std::size_t g = std::size_t(row) * kBetas + std::size_t(i);
                float* e = &el_[g * kStride];
                double u[3];
                grainHash(k, i, u);
                const double beta = betaOf(i), gmu = (1 - beta) * mu;
                const double ct = u[0], st = std::sqrt(std::max(0.0, 1 - ct * ct)), ph = 2 * units::kPi * u[1];   // evenly over the sunward half
                R.dv[i] = (sun * ct + e1 * (st * std::cos(ph)) + e2 * (st * std::sin(ph))) * (kEjectV0 * std::sqrt(beta) * units::kDay / units::kAU);
                R.made[i] = u[2] < share;
                R.on = R.on || R.made[i];
                const Vec3 v0 = R.v0 + R.dv[i];
                e[0] = static_cast<float>(R.r0.x); e[1] = static_cast<float>(R.r0.y); e[2] = static_cast<float>(R.r0.z);
                e[3] = static_cast<float>(v0.x); e[4] = static_cast<float>(v0.y); e[5] = static_cast<float>(v0.z);
                e[6] = R.made[i] ? static_cast<float>(gmu) : -1.f;
                // 0.101.5: alpha = 2/R0 - v0^2/mu computed in double on CPU so kGrainsCS avoids float32 cancellation near alpha = 0
                e[7] = (R.made[i] && gmu > 0) ? static_cast<float>(2.0 / R0 - dot(v0, v0) / gmu) : 0.f;
                t0_[g] = double(k) * step;
            }
            const int a = row * kBetas, b = a + kBetas;       // (rows next to each other join one range)
            if (runFirst >= 0 && a == runEnd) runEnd = b;
            else { if (runFirst >= 0) dirty_.push_back({runFirst, runEnd - runFirst}); runFirst = a; runEnd = b; }
        }
        for (int i = 0; i < kBetas && R.on; i++) live_ += R.made[i] ? 1 : 0;
    }
    if (runFirst >= 0) dirty_.push_back({runFirst, runEnd - runFirst});
}

bool CometGrains::position(int g, Vec3& r) const {
    if (g < 0 || g >= kGrains) return false;
    const Row& R = rows_[std::size_t(g / kBetas)];
    const int i = g % kBetas;
    if (!R.on || R.k == INT64_MIN || !R.made[i]) return false;
    // (the GPU twin starts from the same floats: el's r0 and v0 + dv)
    const float* e = &el_[std::size_t(g) * kStride];
    Vec3 v;
    grainPropagate(Vec3{e[0], e[1], e[2]}, Vec3{e[3], e[4], e[5]}, betaOf(i), now_ - double(R.k) * kReleaseStepDays, r, v);
    return true;
}

bool CometGrains::farthest(Vec3& r) const {
    // 0.121.0: each release's largest beta that was made (the grains leave with their own ejection and the production tapers, so the oldest release may hold only
    // slow grains), the one farthest from the nucleus now. Until 0.120.0: the oldest release's largest beta.
    double far = -1;
    for (int row = 0; row < kReleases; row++) {
        const Row& R = rows_[std::size_t(row)];
        if (!R.on || R.k == INT64_MIN) continue;
        Vec3 p;
        for (int i = kBetas - 1; i >= 0; i--)
            if (position(row * kBetas + i, p)) {
                const double d = length(p - nucNow_);
                if (d > far) { far = d; r = p; }
                break;
            }
    }
    return far >= 0;
}

}  // namespace tail
}  // namespace orbit
