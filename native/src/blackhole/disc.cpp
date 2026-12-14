#include "blackhole/disc.h"
#include "blackhole/returning.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "blackhole/kerr.h"
#include "blackhole/low_priority.h"
#include "blackhole/presets.h"
#include "blackhole/schwarzschild.h"
#include "orbit/sun_facts.h"
#include "orbit/units.h"
#include "render/cie1931.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;
// The SI defining constants (exact since 2019; CODATA 2018 and 2022 list them as exact): the same as tools/star_colour.py
constexpr double kH = 6.62607015e-34, kK = 1.380649e-23, kC = 299792458.0;
}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------
// the gas
double orbitEnergy(double r, double a) {
    const double s = std::sqrt(r);
    return (r * s - 2 * s + a) / (std::pow(r, 0.75) * std::sqrt(r * s - 3 * s + 2 * a));       // BPT (2.12), M = 1, signed a = the upper sign
}
double orbitAngMom(double r, double a) {
    const double s = std::sqrt(r);
    return (r * r - 2 * a * s + a * a) / (std::pow(r, 0.75) * std::sqrt(r * s - 3 * s + 2 * a));   // BPT (2.13)
}
double orbitOmega(double r, double a) { return 1 / (r * std::sqrt(r) + a); }                    // BPT (2.16)
double discInner(double a) { return iscoPageThorne(a); }
double discEfficiency(double a) { return 1 - orbitEnergy(discInner(a), a); }

double ptF(double r, double a) {
    const double x0 = std::sqrt(discInner(a));
    const double x = std::sqrt(r);
    if (!(x > x0)) return 0;
    const double th = std::acos(std::clamp(a, -1.0, 1.0)) / 3;
    const double xs[3] = {2 * std::cos(th - kPi / 3), 2 * std::cos(th + kPi / 3), -2 * std::cos(th)};   // PT p. 502
    double br = x - x0 - 1.5 * a * std::log(x / x0);
    for (int i = 0; i < 3; i++) {
        const double xi = xs[i], xj = xs[(i + 1) % 3], xk = xs[(i + 2) % 3];
        if (xi == 0) continue;                                                     // (the limit: see the header)
        br -= 3 * (xi - a) * (xi - a) / (xi * (xi - xj) * (xi - xk)) * std::log((x - xi) / (x0 - xi));
    }
    return 1.5 / (x * x * (x * x * x - 3 * x + 2 * a)) * br;                       // PT (15n)
}
double discFlux(double r, double a) { return ptF(r, a) / (4 * kPi * r); }          // PT (11b), (15d)

double luminetFlux(double r, double c) {
    if (!(r > 6)) return 0;
    const double s = std::sqrt(r), s3 = std::sqrt(3.0), s6 = std::sqrt(6.0);
    const double lg = std::log((s + s3) * (s6 - s3) / ((s - s3) * (s6 + s3)));
    return 3 / (8 * kPi) / ((r - 3) * std::pow(r, 2.5)) * (s - s6 + c * lg);      // L79 (15)
}

double discLuminosity(double a, double rOut) {
    // Int 4 pi r F E dr = Int f E dr from r_ms to rOut; with r = r_ms / w^2 (w from (r_ms / rOut)^(1/2) to 1, x = x0 / w) the integrand
    // 2 r_ms f E / w^3 is smooth and finite at w -> 0 (f ~ 3 / (2 r^2) far out)
    const double r0 = discInner(a), w0 = rOut < 1e300 ? std::sqrt(r0 / rOut) : 0;
    static const double gx[5] = {-0.9061798459386640, -0.5384693101056831, 0, 0.5384693101056831, 0.9061798459386640};
    static const double gw[5] = {0.2369268850561891, 0.4786286704993665, 0.5688888888888889, 0.4786286704993665, 0.2369268850561891};
    const int n = 2000;
    double sum = 0;
    for (int p = 0; p < n; p++) {
        const double lo = w0 + (1 - w0) * p / n, hi = w0 + (1 - w0) * (p + 1) / n, mid = (lo + hi) / 2, half = (hi - lo) / 2;
        for (int q = 0; q < 5; q++) {
            const double w = mid + half * gx[q];
            const double r = r0 / (w * w);
            sum += gw[q] * half * ptF(r, a) * orbitEnergy(r, a) * 2 * r0 / (w * w * w);
        }
    }
    return sum;
}

double fluxMaxRadius(double a) {
    double lo = discInner(a), hi = 60;
    const double gr = (std::sqrt(5.0) - 1) / 2;
    double c = hi - gr * (hi - lo), d = lo + gr * (hi - lo);
    while (hi - lo > 1e-10) {
        if (discFlux(c, a) > discFlux(d, a)) hi = d; else lo = c;
        c = hi - gr * (hi - lo); d = lo + gr * (hi - lo);
    }
    return (lo + hi) / 2;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// in numbers
double stefanBoltzmann() { return 2 * std::pow(kPi, 5) * std::pow(kK, 4) / (15 * kH * kH * kH * kC * kC); }
double eddingtonLuminosity(double m) { return 4 * kPi * units::kGMSun * m * kC / kKappaEs; }      // YN footnote 1
double eddingtonRate(double m) { return 10 * eddingtonLuminosity(m) / (kC * kC); }
double DiscPhys::mdot() const { return lEdd * eddingtonLuminosity(massSun) / (discEfficiency(aSigned) * kC * kC); }
double DiscPhys::fluxScale() const { const double rg = gravRadiusM(massSun); return mdot() * kC * kC / (rg * rg); }
double DiscPhys::flux(double r) const { return fluxScale() * discFlux(r, aSigned); }
double DiscPhys::fluxOut(double r) const { return flux(r) + (ret ? fluxScale() * ret->addedAt(r) : 0.0); }   // (0.110.0: F_o and the torque's change, returning.h addedAt)
double DiscPhys::temperature(double r) const { return std::pow(std::max(0.0, fluxOut(r)) / stefanBoltzmann(), 0.25); }
double DiscPhys::hottest(double* where) const {
    double r = fluxMaxRadius(aSigned);
    // 0.94.1: the search below (560 flux evaluations) depends only on the spin and the returning table; the card asks for it about 7 times a frame,
    // so the last radius is kept per thread (the same number, not a new one)
    thread_local double keptA = -2, keptR = 0;
    thread_local const ReturnFlux* keptRet = nullptr;
    if (ret && keptRet == ret && keptA == aSigned) r = keptR;
    else if (ret) {                                                                  // 0.87.0: the returning flux moves the largest inward: golden-section on F + F_o
        const double r0 = discInner(aSigned), l0 = std::log(r0), l1 = std::log(4 * r);   // (a scan in ln r for its bracket first: F_o is piecewise linear in y)
        double lb = l0, best = -1;
        for (int i = 0; i <= 400; i++) { const double l = l0 + (l1 - l0) * i / 400, v = fluxOut(std::exp(l)); if (v > best) { best = v; lb = l; } }
        double a = std::max(l0, lb - (l1 - l0) / 400), b = std::min(l1, lb + (l1 - l0) / 400);
        const double gr = (std::sqrt(5.0) - 1) / 2;
        for (int i = 0; i < 80; i++) {
            const double c = b - gr * (b - a), d = a + gr * (b - a);
            if (fluxOut(std::exp(c)) > fluxOut(std::exp(d))) b = d; else a = c;
        }
        r = std::exp(0.5 * (a + b));
        keptA = aSigned; keptRet = ret; keptR = r;
    }
    if (where) *where = r;
    return temperature(r);
}
// 0.79.0: the thickness (disc.h; Zhu App. B). SI inside: F (W/m^2), Q (s^-2), h (m), then h / r_g.
double zhuQ(double r, double a) {                                               // 0.86.0: AF13 (92)'s spin term (disc.h)
    const double L = orbitAngMom(r, a), E = orbitEnergy(r, a);
    return (L * L - a * a * (E * E - 1)) / (r * r * r * r);
}
double zhuRF(double r, double a) { return (1 - 2 / r + a * a / (r * r)) / (1 - 3 / r + 2 * a / (r * std::sqrt(r))); }   // (B1d)
bool heightOn(double a) { return a > -1 && a < 1; }
// 0.99.1: why h(r) uses the generated flux F (flux()) and not F + F_o with the returning light F_o (temperature(), fluxOut()). Zhu App. B's vertical
// balance is the disc's own: the heat made by the viscous stress between the midplane and the surface flows out through the column, and that flux F
// sets the radiation pressure's support (h_rad = kappa F / (2 c Q)) and the midplane temperature ((B1c), (B1d)). The returning light arrives from
// outside and is taken up at the surface: it adds to the light the surface sends, but none of it flows out through the column, so it is not in Zhu's
// balance. Its push on the surface and the surface layer it heats need a vertical structure with irradiation, which this model does not have (ROADMAP).
double DiscPhys::heightRad(double r) const {
    if (!heightOn(aSigned) || !(r > discInner(aSigned))) return 0;
    const double rg = gravRadiusM(massSun);
    return kZhuKappa * flux(r) * rg / (2 * kC * kC * kC * zhuQ(r, aSigned));               // kappa F / (2 c Q), Q = (c / r_g)^2 zhuQ, over r_g
}
double DiscPhys::height(double r, double* gasShare) const {
    if (gasShare) *gasShare = 0;
    if (!heightOn(aSigned) || !(r > discInner(aSigned))) return 0;
    const double rg = gravRadiusM(massSun), F = flux(r), Q = (kC / rg) * (kC / rg) * zhuQ(r, aSigned), Om = kC / rg / (r * std::sqrt(r));
    const double RF = zhuRF(r, aSigned);                                           // (B1d)
    const double A = 2 * F / (3 * kDiscAlpha * Om * RF);                          // P_tot h, from (B1c), (B1d)
    const double aRad = 4 * stefanBoltzmann() / kC;                               // the radiation constant
    const double mH = 1.00782503223 * 1.66053906892e-27, kT = kK / (kZhuMu * mH);  // k / (mu m_H)
    const double hr = kZhuKappa * F / (2 * kC * Q);
    double h = hr > 0 ? hr : 1e-30, pg = 0;
    for (int it = 0; it < 200; it++) {                                            // h = h_rad / 2 + (h_rad^2 / 4 + k T(h) / (mu Q))^(1/2): a contraction (factor 1/4)
        const double T = std::pow(3 * F * kZhuKappa * A / (2 * aRad * kC * Q * h * h), 0.25);
        pg = kT * T;
        const double hn = 0.5 * hr + std::sqrt(0.25 * hr * hr + pg / Q);
        const bool done = std::fabs(hn - h) <= 1e-15 * hn;
        h = hn;
        if (done) break;
    }
    if (gasShare) *gasShare = pg / (Q * h * h);
    return h / rg;
}
double HeightTable::slope(double r) const {
    if (h.empty() || !(r > 0)) return 0;
    const double q = (std::log(r) - ln0) / dln;
    const int n = static_cast<int>(h.size());
    if (q <= 0 || q >= n - 1) return 0;
    const int i = static_cast<int>(q);
    return (static_cast<double>(h[static_cast<std::size_t>(i) + 1]) - h[static_cast<std::size_t>(i)]) / (dln * r);
}
double HeightTable::at(double r) const {
    if (h.empty() || !(r > 0)) return 0;
    const double q = (std::log(r) - ln0) / dln;
    if (q <= 0) return 0;
    const int n = static_cast<int>(h.size());
    if (q >= n - 1) return h.back();
    const int i = static_cast<int>(q);
    return h[static_cast<std::size_t>(i)] + (q - i) * (static_cast<double>(h[static_cast<std::size_t>(i) + 1]) - h[static_cast<std::size_t>(i)]);
}
HeightTable heightTable(const DiscPhys& p) {
    HeightTable t;
    if (!heightOn(p.aSigned)) return t;
    t.ln0 = std::log(discInner(p.aSigned));
    t.dln = (std::log(1.05 * 2000) - t.ln0) / (kHeightN - 1);
    t.h.resize(kHeightN);
    for (int i = 0; i < kHeightN; i++) t.h[static_cast<std::size_t>(i)] = static_cast<float>(i == 0 ? 0.0 : p.height(std::exp(t.ln0 + i * t.dln)));
    t.cosMax = 0;
    for (int i = 0; i + 1 < kHeightN; i++) {                                      // (0.99.7: disc.h HeightTable::cosMax)
        const double hm = std::max(t.h[static_cast<std::size_t>(i)], t.h[static_cast<std::size_t>(i) + 1]), R = std::exp(t.ln0 + i * t.dln);
        t.cosMax = std::max(t.cosMax, hm / std::sqrt(R * R + hm * hm));
    }
    t.cosMax = std::min(1.0, t.cosMax * (1 + 1e-6));
    return t;
}
double SurfModel::u(double delta) const {
    double v;
    if (herm) {
        const double L = pE - p0, t = L > 0 ? (delta - p0) / L : 0, t2 = t * t, t3 = t2 * t;
        v = (2 * t3 - 3 * t2 + 1) * u0 + (t3 - 2 * t2 + t) * L * d0 + (-2 * t3 + 3 * t2) * uE + (t3 - t2) * L * dE;
    } else {
        const double r = 1 / u0 - d0 / (u0 * u0) * delta;   // (the line in r: dr/ddelta = -(du/ddelta) / u^2)
        v = r > 0 ? 1 / r : 0;
    }
    if (e1 != 0) {
        if (herm) { const double q = (p1 - p0) * (pE - p1); v += q > 0 ? e1 * (delta - p0) * (pE - delta) / q : 0; }
        else v += p1 > 0 ? e1 * delta / p1 : 0;
    }
    return v;
}
double surfaceF(const SurfModel& m, double delta, double C, const HeightTable& h, const DiscGeom& d) {
    const double u = m.u(delta);
    if (!(u > 0)) return 1e30;                                                    // (beyond the model's reach: far from the disc)
    const double s = C * std::sin(delta), r = 1 / u, R = r * std::sqrt(std::max(1 - s * s, 0.0));
    return r * s - (R >= d.rIn && R <= d.rOut ? h.at(R) : 0.0);
}
namespace {
// the march over one piece [lo, hi] from hi (disc.h THE SURFACE'S ROOT)
bool rootPiece(const SurfModel& m, double lo, double hi, int nMarch, const double* pw, double C, const HeightTable& h, const DiscGeom& d, double& delta) {
    double a = hi, fa = surfaceF(m, a, C, h, d);
    for (int j = 1; j <= nMarch; j++) {
        double b = hi - (hi - lo) * j / nMarch, fb = 1;
        for (int q = 0; q < 2 && fb >= 0; q++)
            if (pw[q] > b && pw[q] < a) { const double fp = surfaceF(m, pw[q], C, h, d); if (fp < 0) { b = pw[q]; fb = fp; } else { a = pw[q]; fa = fp; } }
        if (fb >= 0) fb = surfaceF(m, b, C, h, d);
        if (fb < 0) {                                                             // the first sign change from the far end: [b, a]
            double x = b, fx = fb;                                                // (x: f < 0, a: f >= 0)
            for (int it = 0; it < kSurfBisect; it++) {
                const double mid = 0.5 * (x + a), fm = surfaceF(m, mid, C, h, d);
                if (fm < 0) { x = mid; fx = fm; } else { a = mid; fa = fm; }
            }
            const double ua = m.u(a), sa = C * std::sin(a), Ra = ua > 0 ? std::sqrt(std::max(1 - sa * sa, 0.0)) / ua : 0.0;
            // 0.106.2: the secant stays inside [x, a]. Where the far end itself is inside the slab (the camera in the gas: f < 0 at both ends) the first step
            // is no sign change; until 0.106.1 the secant then reached past the camera (-fx / (fa - fx) > 1), a root behind it with |z| anywhere from h to
            // 1.5 h, and 0.106.1's 1.005 h test cut through that spread (the card and this lookup fell either side of it: tests/check_blackhole.py edgeon).
            // Now that hit is the far end itself: the gas round the camera.
            delta = (fa < 1e29 && fa - fx > 0 && Ra >= d.rIn && Ra <= d.rOut) ? x + (a - x) * std::min((-fx) / (fa - fx), 1.0) : x;   // (0.99.8: no secant across the rim wall jump)
            return true;
        }
        a = b; fa = fb;
    }
    return false;
}
}  // namespace

bool surfaceRoot(const SurfModel& m, double lo, double hi, int nMarch, double C, const HeightTable& h, const DiscGeom& d, double& delta) {
    // 0.99.7: two probes just inside the rim's wall (R = kSurfWall rOut on the line from either end where that end is beyond the rim): near a crossing far
    // outside the disc r changes fast with delta, and a ray that ran through the slab and out through the wall can be inside it for less than a step
    double pw[2] = {-1, -1};
    const double uw = 1 / (kSurfWall * d.rOut);
    if (m.herm && m.uE < uw && m.dE < 0) pw[0] = m.pE - (uw - m.uE) / -m.dE;
    if (m.u0 < uw && m.d0 > 0) pw[1] = m.p0 + (uw - m.u0) / m.d0;
    // the parts the slab can be reached from: delta <= a or delta >= pi - a (HeightTable::cosMax); the far one first
    // (the steps shared between the two parts by their lengths, at least 2 each)
    const double a = C > h.cosMax ? std::asin(h.cosMax / C) : kPi;
    if (a >= kPi / 2) return rootPiece(m, lo, hi, nMarch, pw, C, h, d, delta);
    const double fl = std::max(lo, kPi - a), nh = std::min(hi, a), Lf = std::max(hi - fl, 0.0), Ln = std::max(nh - lo, 0.0);
    const int nf = Lf > 0 && Ln > 0 ? std::max(2, static_cast<int>(std::lround(nMarch * Lf / (Lf + Ln)))) : nMarch, nn = Lf > 0 && Ln > 0 ? std::max(2, nMarch - nf) : nMarch;
    if (Lf > 0 && rootPiece(m, fl, hi, nf, pw, C, h, d, delta)) return true;
    return Ln > 0 && rootPiece(m, lo, nh, nn, pw, C, h, d, delta);
}
bool surfaceHit(SurfModel m, double C, const HeightTable& h, const DiscGeom& d, double (*exact)(double delta, const void* ctx), const void* ctx,
                double& delta, double& r) {
    if (!(C > 0) || !(m.herm ? m.u0 >= 0 && m.pE > m.p0 : m.u0 > 0 && m.pE > 0)) return false;
    double d1;
    if (!surfaceRoot(m, m.p0, m.pE, kSurfMarch, C, h, d, d1)) return false;
    if (!exact) { const double u = m.u(d1); if (!(u > 0)) return false; delta = d1; r = 1 / u; return true; }
    const double u1 = exact(d1, ctx);
    if (!(u1 > 0) || !std::isfinite(u1)) return false;
    m.e1 = u1 - m.u(d1); m.p1 = d1;                                               // (the model through the exact point)
    const double w = (m.pE - m.p0) / kSurfMarch;
    double d2 = d1;
    if (!surfaceRoot(m, std::max(d1 - w, m.p0), std::min(d1 + w, m.pE), kSurfMarch2, C, h, d, d2)) d2 = d1;
    if (std::fabs(d2 - d1) <= kSurfKeep) d2 = d1;                                // (a root moved by less than kSurfKeep: the exact point stands)
    const double u2 = d2 == d1 ? u1 : exact(d2, ctx);
    if (!(u2 > 0) || !std::isfinite(u2)) return false;
    delta = d2; r = 1 / u2;
    return true;
}

double afFluxCoefficient() {
    const double gm = units::kGMSun, c4 = kC * kC * kC * kC;
    return 3 * eddingtonLuminosity(1) * c4 / (8 * kPi * gm * gm) * 1e3;           // W/m^2 -> erg cm^-2 s^-1
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// the light
std::array<double, 3> blackBodyXYZ(double T) {
    std::array<double, 3> s{0, 0, 0};
    if (!(T > 0)) return s;
    for (int i = 0; i < cie::kCmfN; i++) {
        const double l = (cie::kCmfNm0 + i * cie::kCmfStepNm) * 1e-9;
        const double p = 2 * kH * kC * kC / std::pow(l, 5) / std::expm1(kH * kC / (l * kK * T));   // Planck, W m^-2 sr^-1 m^-1
        for (int k = 0; k < 3; k++) s[k] += p * cie::kCmf[i][k] * cie::kCmfStepNm * 1e-9;
    }
    return s;
}
double sunTeff() { return sunfacts::kSunTeffK; }
static double sunY() { static const double y = blackBodyXYZ(sunfacts::kSunTeffK)[1]; return y; }
double visibleVsSun(double T) { return blackBodyXYZ(T)[1] / sunY(); }
std::array<double, 3> blackBodyLinear(double T) {
    const std::array<double, 3> X = blackBodyXYZ(T);
    const cie::V3 l = cie::linearSrgb(cie::V3{X[0], X[1], X[2]});
    const double ys = sunY(), y = kLumR * l[0] + kLumG * l[1] + kLumB * l[2];
    // 0.99.0: past the sRGB gamut (a cool black body's blue < 0, below about 1900 K) the colour moves straight towards D65 white (linear sRGB (y, y, y)) at
    // its own luminance y, by the least that brings every channel to 0 or above (as cie::spectralLinear moves a line's colour towards D65, but keeping y).
    // 0.55.1 to 0.98.3 clipped the channel at 0 (as tools/star_colour.py still does), which added light: +58 % at 300 K (testBlackHole0990).
    double s = 0;
    for (int k = 0; k < 3; k++) if (l[k] < 0 && y > 0) s = std::max(s, -l[k] / (y - l[k]));
    if (!(y > 0)) return {0, 0, 0};
    std::array<double, 3> o;
    for (int k = 0; k < 3; k++) o[static_cast<std::size_t>(k)] = std::max(0.0, l[k] + s * (y - l[k])) / ys;
    return o;
}

namespace {
struct LightTable { static constexpr int N = 4096; double l0, dl; std::vector<double> lnY, c; };
const LightTable& lightTable() {
    static const LightTable L = [] {
        LightTable t;
        t.l0 = std::log10(kTmin); t.dl = (std::log10(kTmax) - t.l0) / (LightTable::N - 1);
        t.lnY.resize(LightTable::N); t.c.resize(3 * LightTable::N);
        for (int i = 0; i < LightTable::N; i++) {
            const double T = std::pow(10.0, t.l0 + i * t.dl);
            const double Y = std::max(visibleVsSun(T), 1e-300);
            t.lnY[i] = std::log(Y);
            const auto l = blackBodyLinear(T);
            for (int k = 0; k < 3; k++) t.c[3 * i + k] = l[k] / Y;            // (the channels over Y change slowly with T: interpolated linearly)
        }
        return t;
    }();
    return L;
}
// 0.106.2: rj, the factor past the table's top: in the visible a black body far hotter than kTmax is in its Rayleigh-Jeans limit (B ~ 2 c k T / lambda^4;
// at 1e9 K, h c / (lambda k T) < 4e-5 from 380 nm), so its light grows as T and its colour stays: the top node's light times T / T(node), exact to that.
// Until 0.106.1 the light stood still above kTmax.
inline bool lightAt(double T, int& i, double& f, double& rj) {
    const LightTable& L = lightTable();
    if (!(T >= kTmin)) return false;
    const double q0 = (std::log10(T) - L.l0) / L.dl, q = std::min(q0, LightTable::N - 1.000001);
    i = static_cast<int>(q); f = q - i;
    rj = q0 > q ? std::pow(10.0, (q0 - q) * L.dl) : 1.0;
    return true;
}
}  // namespace
double visibleVsSunFast(double T) {
    int i; double f, rj;
    if (!lightAt(T, i, f, rj)) return 0;
    const LightTable& L = lightTable();
    return rj * std::exp(L.lnY[i] + f * (L.lnY[i + 1] - L.lnY[i]));
}
std::array<double, 3> blackBodyLinearFast(double T) {
    int i; double f, rj;
    if (!lightAt(T, i, f, rj)) return {0, 0, 0};
    const LightTable& L = lightTable();
    std::array<double, 3> r;
    const double Y = rj * std::exp(L.lnY[i] + f * (L.lnY[i + 1] - L.lnY[i]));
    for (int k = 0; k < 3; k++) r[k] = Y * (L.c[3 * i + k] + f * (L.c[3 * i + 3 + k] - L.c[3 * i + k]));
    return r;
}

// 0.99.0: the card's colour table, as the CPU's (lightTable above): per node (the channels over Y, ln Y), Y = visibleVsSun(T); the shaders (kDiscLightPart
// bbAt) take ln Y linearly and the channels over Y linearly between nodes, then exp(ln Y) times them. 2048 nodes even in log10 T from kTmin to kTmax: in
// the Wien tail ln Y still bends against ln T (by about hc / (lambda k T)), so 512 nodes of this form were 0.51 % off at 304 K; 2048 nodes are 0.044 % at
// worst (at 1899 K, the gamut's edge; tests/test_blackhole.cpp testBlackHole0990, limit 1e-3). (0.55.1 to 0.98.3: 512 nodes of the three channels
// themselves, linear between them: 49 % too bright at 303 K.)
const std::vector<float>& cardColourTable(int& n, double& log0, double& dlog) {
    static const int N = 2048;
    static const double l0 = std::log10(kTmin), dl = (std::log10(kTmax) - l0) / (N - 1);
    static const std::vector<float> c = [] {
        std::vector<float> v(4 * N);
        for (int i = 0; i < N; i++) {
            const double T = std::pow(10.0, l0 + i * dl), Y = visibleVsSun(T);
            const auto l = blackBodyLinear(T);
            for (int k = 0; k < 3; k++) v[4 * i + k] = static_cast<float>(Y > 0 ? l[static_cast<std::size_t>(k)] / Y : 0);
            v[4 * i + 3] = static_cast<float>(Y > 0 ? std::max(std::log(Y), -87.0) : -87.0);   // (float: e^-87 is above its smallest normal)
        }
        return v;
    }();
    n = N; log0 = l0; dlog = dl;
    return c;
}
std::array<double, 3> cardColour(double T) {
    int n; double l0, dl;
    const std::vector<float>& t = cardColourTable(n, l0, dl);
    if (!(T > 0)) return {0, 0, 0};
    const double c0 = (std::log10(T) - l0) / dl;
    if (c0 < 0) return {0, 0, 0};
    const double c = std::min(c0, n - 1 - 0.001), rj = c0 > c ? std::pow(10.0, (c0 - c) * dl) : 1.0;   // (0.106.2: past the top, Rayleigh-Jeans: lightAt)
    const std::size_t k = static_cast<std::size_t>(c);
    const double f = c - static_cast<double>(k);
    const float* a = &t[4 * k];
    const double Y = rj * std::exp(a[3] + f * (a[7] - a[3]));
    std::array<double, 3> r;
    for (std::size_t q = 0; q < 3; q++) r[q] = Y * (a[q] + f * (a[4 + q] - a[q]));
    return r;
}

double bolometricVsSun(double T) { const double q = T / sunfacts::kSunTeffK; return q * q * q * q; }
std::array<double, 3> allLightLinear(double T) {
    std::array<double, 3> c = blackBodyLinearFast(T);
    const double y = kLumR * c[0] + kLumG * c[1] + kLumB * c[2];
    if (!(y > 0)) return {0, 0, 0};
    const double k = bolometricVsSun(T) / y;
    for (double& v : c) v *= k;
    return c;
}

// 0.87.0 R9 (disc.h): Done et al. 2012 Equations (1), (2), combined per radius
DiscLightRules& discLightRules() {
    static DiscLightRules r = [] {                                          // (tests: PL_BH_REALOFF=fcol,limb,returning switches each off on the CPU and the card alike)
        DiscLightRules d;
        if (const char* e = std::getenv("PL_BH_REALOFF")) { const std::string s(e); d.fcol = s.find("fcol") == std::string::npos; d.limb = s.find("limb") == std::string::npos; d.returning = s.find("returning") == std::string::npos; }
        return d;
    }();
    return r;
}
double fcolDoneEq1(double T) {
    const double kBkeV = kK / 1.602176634e-19 / 1000;                       // keV per K (SI: k and e exact)
    return std::pow(72 / (kBkeV * T), 1.0 / 9);
}
double fcolDoneEq2(double T) { return std::pow(T / kFcolLow, 0.82); }
double colourCorrection(double T) {
    if (!(T > kFcolLow)) return 1;
    return T < kFcolMid ? fcolDoneEq2(T) : fcolDoneEq1(T);
}
// 0.87.0 R10 (disc.h): Chandrasekhar 1946 Table 2, the column [Il(0,mu) + Ir(0,mu)] / F (the extract, p. 365)
const double kLimbTable[kLimbN] = {0.4151, 0.5120, 0.6023, 0.6890, 0.7735, 0.8567, 0.9390, 1.0206, 1.1017, 1.1824, 1.2628};
double limbRaw(double mu) {
    mu = std::clamp(mu, 0.0, 1.0);
    const double q = mu * (kLimbN - 1);
    const int i = std::clamp(static_cast<int>(q), 1, kLimbN - 3);
    const double u = q - i;                                                   // the stencil i-1 .. i+2, u in [-1, 2]
    const double w0 = -u * (u - 1) * (u - 2) / 6, w1 = (u + 1) * (u - 1) * (u - 2) / 2, w2 = -(u + 1) * u * (u - 2) / 2, w3 = (u + 1) * u * (u - 1) / 6;
    return w0 * kLimbTable[i - 1] + w1 * kLimbTable[i] + w2 * kLimbTable[i + 1] + w3 * kLimbTable[i + 2];
}
double limbNormRaw() {
    static const double n = [] {
        const double x[3] = {-std::sqrt(0.6), 0, std::sqrt(0.6)}, w[3] = {5.0 / 9, 8.0 / 9, 5.0 / 9};
        const double h = 1.0 / (kLimbN - 1);
        double s = 0;
        for (int k = 0; k + 1 < kLimbN; k++)
            for (int j = 0; j < 3; j++) { const double mu = h * k + 0.5 * h * (1 + x[j]); s += 0.5 * h * w[j] * limbRaw(mu) * mu; }
        return 2 * s;
    }();
    return n;
}
double limbDarkening(double mu) { return limbRaw(mu) / limbNormRaw(); }
std::array<double, kLimbFineN> limbFine() {
    std::array<double, kLimbFineN> t{};
    for (int k = 0; k < kLimbFineN; k++) t[static_cast<std::size_t>(k)] = limbDarkening(double(k) / (kLimbFineN - 1));
    return t;
}
double emissionCos(double g, double q, double r) { return std::clamp(g * std::sqrt(std::max(q, 0.0)) / r, 0.0, 1.0); }
double surfaceEmissionCos(double g, double a, double lambda, double eta, double r, double m, int sR, int sM, double hp) {   // (disc.h, 0.110.0)
    const double c2 = std::max(1 - m * m, 0.0), sn = std::sqrt(c2), Fm = r + (sn > 0 ? hp * r * m / sn : 0.0);
    const double k = Fm > 0 ? (m - hp * sn) / Fm : 0.0;
    const double D = r * r - 2 * r + a * a, S = r * r + a * a * m * m, P = r * r + a * a - a * lambda;
    const double Rr = std::max(P * P - D * (eta + (lambda - a) * (lambda - a)), 0.0), M = std::max(eta * c2 + a * a * m * m * c2 - lambda * lambda * m * m, 0.0);
    const double num = k * sR * std::sqrt(Rr) + sM * std::sqrt(M), den = std::sqrt(S) * std::sqrt(std::max(D * k * k + c2, 1e-300));
    const double mu = g * num / den;
    return std::isfinite(mu) ? std::clamp(mu, 0.0, 1.0) : 0.0;
}
double dilutedPlanck(double nu, double T, double f) {
    if (!(nu > 0) || !(T > 0) || !(f > 0)) return 0;
    const double Tc = f * T;
    return 2 * kH * nu * nu * nu / (kC * kC) / std::expm1(kH * nu / (kK * Tc)) / (f * f * f * f);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// rays: Binet's equation u'' = 3u^2 - u (L79 (3)) by Dormand-Prince 5(4)
namespace {
struct Y2 { double u, w; };
inline Y2 rhs(const Y2& y) { return {y.w, 3 * y.u * y.u - y.u}; }
// one step of size h; err: the embedded error estimate, scaled. 0.72.0: dt (when asked, ib = 1 / b): the far time over the step, dt/dphi = 1 / (b u^2 (1 - 2u))
// (E = 1, L = b: dt/dlambda = 1 / (1 - 2/r), dphi/dlambda = b / r^2) by the same stages and the 5th-order weights (a quadrature riding on the step; not in err)
Y2 dpStep(const Y2& y, double h, double* err, double ib = 0, double* dt = nullptr) {
    const Y2 k1 = rhs(y);
    const Y2 s2{y.u + h * (k1.u / 5), y.w + h * (k1.w / 5)};
    const Y2 k2 = rhs(s2);
    const Y2 s3{y.u + h * (3 * k1.u / 40 + 9 * k2.u / 40), y.w + h * (3 * k1.w / 40 + 9 * k2.w / 40)};
    const Y2 k3 = rhs(s3);
    const Y2 s4{y.u + h * (44 * k1.u / 45 - 56 * k2.u / 15 + 32 * k3.u / 9), y.w + h * (44 * k1.w / 45 - 56 * k2.w / 15 + 32 * k3.w / 9)};
    const Y2 k4 = rhs(s4);
    const Y2 s5{y.u + h * (19372 * k1.u / 6561 - 25360 * k2.u / 2187 + 64448 * k3.u / 6561 - 212 * k4.u / 729),
                y.w + h * (19372 * k1.w / 6561 - 25360 * k2.w / 2187 + 64448 * k3.w / 6561 - 212 * k4.w / 729)};
    const Y2 k5 = rhs(s5);
    const Y2 s6{y.u + h * (9017 * k1.u / 3168 - 355 * k2.u / 33 + 46732 * k3.u / 5247 + 49 * k4.u / 176 - 5103 * k5.u / 18656),
                y.w + h * (9017 * k1.w / 3168 - 355 * k2.w / 33 + 46732 * k3.w / 5247 + 49 * k4.w / 176 - 5103 * k5.w / 18656)};
    const Y2 k6 = rhs(s6);
    if (dt) {
        const auto f = [ib](double u) { return ib / (u * u * (1 - 2 * u)); };
        *dt = h * (35 * f(y.u) / 384 + 500 * f(s3.u) / 1113 + 125 * f(s4.u) / 192 - 2187 * f(s5.u) / 6784 + 11 * f(s6.u) / 84);
    }
    const Y2 n{y.u + h * (35 * k1.u / 384 + 500 * k3.u / 1113 + 125 * k4.u / 192 - 2187 * k5.u / 6784 + 11 * k6.u / 84),
               y.w + h * (35 * k1.w / 384 + 500 * k3.w / 1113 + 125 * k4.w / 192 - 2187 * k5.w / 6784 + 11 * k6.w / 84)};
    if (err) {
        const Y2 k7 = rhs(n);
        const double eu = h * (71 * k1.u / 57600 - 71 * k3.u / 16695 + 71 * k4.u / 1920 - 17253 * k5.u / 339200 + 22 * k6.u / 525 - k7.u / 40);
        const double ew = h * (71 * k1.w / 57600 - 71 * k3.w / 16695 + 71 * k4.w / 1920 - 17253 * k5.w / 339200 + 22 * k6.w / 525 - k7.w / 40);
        const double rt = 1e-13, at = 1e-16;
        const double su = at + rt * std::max(std::fabs(y.u), std::fabs(n.u)), sw = at + rt * std::max(std::fabs(y.w), std::fabs(n.w));
        *err = std::max(std::fabs(eu) / su, std::fabs(ew) / sw);
    }
    return n;
}
Y2 start(double rO, double psi) {
    const double u0 = 1 / rO;
    return {u0, -u0 * std::sqrt(1 - 2 * u0) * std::cos(psi) / std::sin(psi)};
}
// Integrates from phi = 0. Visits each target (increasing) and stops at the ray's end (u = 0 or 1/2). Returns the end angle; captured set.
// targets may be null. At most maxSteps accepted steps.
// 0.72.0: tout (if given): the far time the light takes from each target to the camera (M; the end's own target: not filled, the caller's)
double integrate(double rO, double psi, const double* tg, int nt, double* out, bool& captured, double* tout = nullptr) {
    captured = psi > kPi / 2;
    if (!(std::sin(psi) > 0)) { for (int i = 0; i < nt; i++) { out[i] = 1 / rO; if (tout) tout[i] = 0; } return 0; }
    Y2 y = start(rO, psi);
    const double ib = 1 / cameraImpact(rO, psi);
    double phi = 0, tt = 0, dtt = 0;
    double* const dtp = tout ? &dtt : nullptr;
    double h = std::min(0.01, 0.01 * y.u / (std::fabs(y.w) + 1e-300));
    int ti = 0;
    for (int steps = 0; steps < 2000000; steps++) {
        double err = 0;
        bool toTarget = false;
        double hs = h;
        if (ti < nt && phi + hs >= tg[ti]) { hs = tg[ti] - phi; toTarget = true; }
        if (hs <= 0) { if (tout) tout[ti] = tt; out[ti++] = y.u; continue; }
        const Y2 n = dpStep(y, hs, &err, ib, dtp);
        if (err > 1) { h = hs * std::max(0.2, 0.9 * std::pow(err, -0.2)); continue; }
        // the end inside this step?
        const bool esc = n.u <= 0, hor = n.u >= 0.5;
        if (esc || hor) {
            const double target = esc ? 0 : 0.5;
            double hh = hs * (y.u - target) / (y.u - n.u);                          // a first guess, then Newton on single steps from the step's start
            for (int it = 0; it < 30; it++) {
                const Y2 m = dpStep(y, hh, nullptr);
                const double d = (m.u - target) / m.w;
                hh -= d;
                if (std::fabs(d) < 1e-16 * (1 + phi)) break;
            }
            captured = hor;
            // targets beyond the end are not filled; a target within the step and before the end is
            while (ti < nt && tg[ti] <= phi + hh) { out[ti] = dpStep(y, tg[ti] - phi, nullptr, ib, dtp).u; if (tout) tout[ti] = tt + dtt; ti++; }
            for (; ti < nt; ti++) { out[ti] = target; if (tout) tout[ti] = 0; }
            return phi + hh;
        }
        phi += hs; y = n;
        if (tout) tt += dtt;
        if (toTarget) { if (tout) tout[ti] = tt; out[ti++] = y.u; }
        if (!toTarget || err > 0) h = hs * std::min(5.0, std::max(0.2, 0.9 * std::pow(std::max(err, 1e-30), -0.2)));
        while (ti < nt && tg[ti] <= phi) { if (tout) tout[ti] = tt; out[ti++] = y.u; }   // (equal targets)
    }
    return phi;
}
}  // namespace

RayEnd2 rayEndAngle(double rO, double psi) {
    RayEnd2 e;
    e.phiEnd = integrate(rO, psi, nullptr, 0, nullptr, e.captured);
    return e;
}
void rayU(double rO, double psi, const double* phis, int n, double* u) { bool c; integrate(rO, psi, phis, n, u, c); }
double rayRadius(double rO, double psi, double phi) { double u; rayU(rO, psi, &phi, 1, &u); return 1 / u; }

double firstCrossing(double A, double B) {
    double p = std::atan2(-A, B);
    if (p <= 0) p += kPi;
    return p;
}
double discShift(double r, double Lz) {
    const double ut = 1 / std::sqrt(1 - 3 / r), om = 1 / (r * std::sqrt(r));   // L79 p. 233 (a = 0): u^t, Omega = (M/r^3)^(1/2)
    return 1 / (ut * (1 - om * Lz));                                           // L79 (16)
}

DiscHit discRay(double rO, double psi, double A, double B, double LzOverB, const DiscGeom& d) {
    DiscHit h;
    h.b = cameraImpact(rO, psi);
    double tg[kDiscOrders], u[kDiscOrders];
    const double p0 = firstCrossing(A, B);
    for (int k = 0; k < kDiscOrders; k++) tg[k] = p0 + k * kPi;
    bool cap;
    const double end = integrate(rO, psi, tg, kDiscOrders, u, cap);
    h.captured = cap;
    for (int k = 0; k < kDiscOrders; k++) {
        if (tg[k] >= end) break;
        const double r = 1 / u[k];
        if (r >= d.rIn && r <= d.rOut) {
            h.order = k; h.r = r; h.Lz = h.b * LzOverB; h.g = discShift(r, h.Lz);
            return h;
        }
    }
    return h;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// the card's table
DiscTable::DiscTable(double rO, int nS, int nT) : rO_(rO), alpha_(shadowAngle(rO)), nS_(nS), nT_(nT) {
    const auto t0 = std::chrono::steady_clock::now();
    const double xmax[2] = {kPi - alpha_, alpha_};
    u_.assign(static_cast<std::size_t>(2) * nS * nT, 0);
    p_.assign(static_cast<std::size_t>(2) * nS, 0);
    for (int side = 0; side < 2; side++) {
        s0_[side] = sOf(1e-9);
        ds_[side] = (sOf(xmax[side]) - s0_[side]) / (nS - 1);
    }
    // every row on its own (all cores; each row writes only its own values)
    t_.assign(static_cast<std::size_t>(2) * nS * nT, 0);
    const auto rowJob = [&](int side, int i, std::vector<double>& tg, std::vector<double>& out, std::vector<double>& tout) {
        const double s = s0_[side] + i * ds_[side];
        double x = std::min(std::exp(s), xmax[side]);                         // invert s = ln x + x / xc by Newton
        for (int it = 0; it < 60; it++) { const double d = (sOf(x) - s) / (1 / x + 1 / kDiscXc); x = std::max(x - d, x / 4); if (std::fabs(d) < 1e-16 * x) break; }
        if (i == nS - 1) x = xmax[side];
        const double psi = side == 0 ? (kPi - alpha_) - x : (kPi - alpha_) + x;
        double end;
        bool cap;
        if (side == 0) end = bendFromCameraEdge(rO, x).dphi;                  // the closed form (schwarzschild.h): the ray to the far sky
        else end = integrate(rO, psi, nullptr, 0, nullptr, cap);
        p_[static_cast<std::size_t>(side) * nS + i] = end;
        for (int j = 0; j < nT; j++) tg[j] = end * j / (nT - 1);
        integrate(rO, psi, tg.data(), nT, out.data(), cap, tout.data());
        out[nT - 1] = side == 0 ? 0 : 0.5;                                    // (the end itself, exactly)
        tout[nT - 1] = 2 * tout[nT - 2] - tout[nT - 3];                       // 0.72.0: (the end's time is infinite: carried on straight, for the cubic)
        for (int j = 0; j < nT; j++) {
            u_[(static_cast<std::size_t>(side) * nS + i) * nT + j] = out[j];
            t_[(static_cast<std::size_t>(side) * nS + i) * nT + j] = tout[j];
        }
    };
    const int nth = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 16);
    std::atomic<int> next{0};
    const auto worker = [&] {
        std::vector<double> tg(nT), out(nT), tout(nT);
        for (int k; (k = next++) < 2 * nS;) rowJob(k / nS, k % nS, tg, out, tout);
    };
    std::vector<std::thread> pool;
    const bool low = thisThreadLow();                                         // 0.55.5 (low_priority.h)
    for (int w = 1; w < nth; w++) pool.emplace_back([&worker, low] { if (low) lowerThisThread(); worker(); });
    worker();
    for (std::thread& th : pool) th.join();
    uf_.assign(u_.begin(), u_.end());
    tf_.assign(t_.begin(), t_.end());
    pf_.assign(p_.begin(), p_.end());
    ms_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

namespace {
// LensTable's 4-point cubic: weights at u in [0, 1] (between nodes i and i+1) for nodes i-1 .. i+2
inline void cubicW(double u, double w[4]) {
    w[0] = -u * (u - 1) * (u - 2) / 6;
    w[1] = (u + 1) * (u - 1) * (u - 2) / 2;
    w[2] = -(u + 1) * u * (u - 2) / 2;
    w[3] = (u + 1) * u * (u - 1) / 6;
}
// node index (lowest of the four) and weights for a position q on n nodes, clamped at the ends
inline int stencil(double q, int n, double w[4]) {
    q = std::clamp(q, 0.0, static_cast<double>(n - 1));
    int i = std::clamp(static_cast<int>(q), 1, n - 3);
    cubicW(q - i, w);
    return i - 1;
}
}  // namespace

double DiscTable::phiEnd(double x) const {
    const int side = x > 0 ? 0 : 1;
    const double q = (sOf(std::fabs(x)) - s0_[side]) / ds_[side];
    double w[4];
    const int i0 = stencil(q, nS_, w);
    double v = 0;
    for (int a = 0; a < 4; a++) v += w[a] * p_[static_cast<std::size_t>(side) * nS_ + i0 + a];
    return v;
}

bool DiscTable::lookup(double x, double phi, double& u) const {
    const int side = x > 0 ? 0 : 1;
    const double P = phiEnd(x);
    if (!(phi <= P)) return false;
    const double q = (sOf(std::fabs(x)) - s0_[side]) / ds_[side];
    double wr[4], wc[4];
    const int i0 = stencil(q, nS_, wr);
    const int j0 = stencil(phi / P * (nT_ - 1), nT_, wc);
    double v = 0;
    for (int a = 0; a < 4; a++) {
        const double* row = &u_[(static_cast<std::size_t>(side) * nS_ + i0 + a) * nT_ + j0];
        v += wr[a] * (wc[0] * row[0] + wc[1] * row[1] + wc[2] * row[2] + wc[3] * row[3]);
    }
    u = v;
    return true;
}

bool DiscTable::lookupD(double x, double phi, double& u, double& du) const {
    const int side = x > 0 ? 0 : 1;
    const double P = phiEnd(x);
    if (!(phi <= P)) return false;
    const double q = (sOf(std::fabs(x)) - s0_[side]) / ds_[side];
    double wr[4], wc[4], dc[4];
    const int i0 = stencil(q, nS_, wr);
    const double qc = std::clamp(phi / P * (nT_ - 1), 0.0, static_cast<double>(nT_ - 1));
    const int j0 = stencil(qc, nT_, wc);
    const double v = qc - (j0 + 1);                                                // (the cubic's own variable)
    dc[0] = -(3 * v * v - 6 * v + 2) / 6; dc[1] = (3 * v * v - 4 * v - 1) / 2; dc[2] = -(3 * v * v - 2 * v - 2) / 2; dc[3] = (3 * v * v - 1) / 6;
    double a = 0, b = 0;
    for (int k = 0; k < 4; k++) {
        const double* row = &u_[(static_cast<std::size_t>(side) * nS_ + i0 + k) * nT_ + j0];
        a += wr[k] * (wc[0] * row[0] + wc[1] * row[1] + wc[2] * row[2] + wc[3] * row[3]);
        b += wr[k] * (dc[0] * row[0] + dc[1] * row[1] + dc[2] * row[2] + dc[3] * row[3]);
    }
    u = a; du = b * (nT_ - 1) / P;
    return true;
}

bool DiscTable::lookupT(double x, double phi, double& t) const {
    const int side = x > 0 ? 0 : 1;
    const double P = phiEnd(x);
    if (!(phi <= P)) return false;
    const double q = (sOf(std::fabs(x)) - s0_[side]) / ds_[side];
    double wr[4], wc[4];
    const int i0 = stencil(q, nS_, wr);
    const int j0 = stencil(phi / P * (nT_ - 1), nT_, wc);
    double v = 0;
    for (int a = 0; a < 4; a++) {
        const double* row = &t_[(static_cast<std::size_t>(side) * nS_ + i0 + a) * nT_ + j0];
        v += wr[a] * (wc[0] * row[0] + wc[1] * row[1] + wc[2] * row[2] + wc[3] * row[3]);
    }
    t = v;
    return true;
}
double rayTime(double rO, double psi, double phi) {
    double u, t;
    bool c;
    integrate(rO, psi, &phi, 1, &u, c, &t);
    return t;
}

double discHitEmissionCos(const DiscHit& h, const DiscGeom& d) {
    const double q = h.b * h.b - h.Lz * h.Lz;
    if (!h.surf || !d.height || !d.height->on()) return emissionCos(h.g, q, h.r);
    return surfaceEmissionCos(h.g, 0.0, h.Lz, q, h.r / std::sqrt(std::max(1 - h.m * h.m, 1e-300)), h.m, h.sgR, h.sgM, d.height->slope(h.r));
}
DiscHit discRayTable(const DiscTable& t, double x, double A, double B, double LzOverB, const DiscGeom& d) {
    DiscHit h;
    const double psi = (kPi - t.alphaSh()) - x;
    h.b = cameraImpact(t.rO(), psi);
    h.captured = x < 0;
    const double p0 = firstCrossing(A, B), C = std::hypot(A, B);
    const bool thick = d.height && d.height->on();
    // 0.99.7: the surface's first root (disc.h THE SURFACE'S ROOT) between the near end delta = pN (the crossing k at psi_k: 0; or the ray's end, THE LAST
    // STRETCH) and the far end (the camera, or the crossing before); delta = psi_k - psi
    int sgR = 1, sgM = 1;
    const auto surf = [&](int k, double pk, double pN, double uN, double dN, double& r, double& psi, double& z) {
        SurfModel m;
        double uE, dE;
        m.p0 = pN; m.pE = k == 0 ? pk : kPi;
        if (!(m.pE > m.p0) || !t.lookupD(x, pk - m.pE, uE, dE) || !(uE > 0)) return false;
        m.herm = true; m.u0 = uN; m.d0 = dN; m.uE = uE; m.dE = -dE;
        struct Ex { const DiscTable* t; double x, pk; } ex{&t, x, pk};
        const auto exact = [](double dl, const void* c) { const Ex& q = *static_cast<const Ex*>(c); double v; return q.t->lookup(q.x, q.pk - dl, v) ? v : 0.0; };
        double dl, rr;
        if (!surfaceHit(m, C, *d.height, d, exact, &ex, dl, rr)) return false;
        const double s = C * std::sin(dl), R = rr * std::sqrt(std::max(1 - s * s, 0.0));
        // 0.106.1: kept only on the slab, R in [rIn, rOut] and |z| <= h(R) with the Kerr path's margins (kerr_closed.cpp); else the crossing stands (until 0.106.0 any root)
        if (!(R >= d.rIn * 0.999 && R <= d.rOut * 1.001 && std::fabs(rr * s) <= d.height->at(std::clamp(R, d.rIn, d.rOut)) * 1.005)) return false;
        z = rr * s;
        r = std::clamp(R, d.rIn, d.rOut);
        psi = pk - dl;
        double uh, duh;                                                         // 0.110.0: towards the camera psi falls: dr has the sign of du/dpsi
        sgR = t.lookupD(x, psi, uh, duh) && duh < 0 ? -1 : 1;
        sgM = std::cos(dl) < 0 ? -1 : 1;
        return true;
    };
    int k = 0;
    for (; k < kDiscOrders; k++) {
        const double pk = p0 + k * kPi;
        double u, du = 0;
        if (thick ? !t.lookupD(x, pk, u, du) : !t.lookup(x, pk, u)) break;
        double r = 1 / u, psi = pk, z = 0;
        const bool on = thick && u > 0 && k < kSurfaceOrders && surf(k, pk, 0, u, -du, r, psi, z);
        if (u > 0 && r >= d.rIn && r <= d.rOut) {
            // 0.122.0: thick-disc surface hits sit at spherical radius sqrt(R^2 + z^2) (keep cylindrical R for slab bounds, height and flux)
            const double rSh = on ? std::hypot(r, z) : r;
            h.order = k; h.r = r; h.Lz = h.b * LzOverB; h.g = discShift(rSh, h.Lz); h.psi = psi; h.z = z;
            if (on) { h.surf = true; h.m = std::fabs(z) / rSh; h.sgR = sgR; h.sgM = sgM; }
            return h;
        }
    }
    // 0.99.7, THE LAST STRETCH (kerr_closed.h): no crossing on the disc and fewer than kSurfaceOrders crossings: the stretch from the last crossing (or the
    // camera) to the ray's end (psi = P), delta counted from the crossing it would make next (psi_k beyond P)
    const double P = t.phiEnd(x), pk = p0 + k * kPi;
    double uN, dN;
    if (thick && k < kSurfaceOrders && pk > P && t.lookupD(x, P, uN, dN)) {
        double r, psi, z;
        if (surf(k, pk, pk - P, std::max(uN, 0.0), -dN, r, psi, z) && r >= d.rIn && r <= d.rOut) {
            const double rSh = std::hypot(r, z);
            h.order = k; h.r = r; h.Lz = h.b * LzOverB; h.g = discShift(rSh, h.Lz); h.psi = psi; h.z = z;
            h.surf = true; h.m = std::fabs(z) / rSh; h.sgR = sgR; h.sgM = sgM;
        }
    }
    return h;
}

}  // namespace blackhole
