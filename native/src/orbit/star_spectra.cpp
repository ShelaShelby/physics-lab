// 0.115.0: star colours and shifted star light from the Pickles (1998) dwarf spectra (star_spectra.h states the rule and its limits).
#include "orbit/star_spectra.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "render/cie1931.h"

namespace orbit {
namespace {
#include "star_spectra.inc"

// Planck's law, F_lambda shape (any units: only ratios are used), lambda in angstrom; CODATA 2018 h, c, k (exact)
double planckA(double lambdaA, double T) {
    const double h = 6.62607015e-34, c = 299792458.0, k = 1.380649e-23, l = lambdaA * 1e-10;
    const double x = h * c / (l * k * T);
    if (x > 700) return 0;
    return 1 / (std::pow(l * 1e6, 5) * std::expm1(x));   // (lambda in micrometres: keeps the numbers near 1)
}
float value(int i, int k) {
    float v;
    std::memcpy(&v, &kPkFluxBits[i][k], sizeof v);
    return v;
}
double measured(int i, double lambdaA) {
    const double u = (lambdaA - kPkL0) / kPkStep;
    const int k = std::clamp(static_cast<int>(u), 0, kPkN - 2);
    const double t = u - k;
    return std::max(0.0, value(i, k) + t * (static_cast<double>(value(i, k + 1)) - value(i, k)));
}
// the Planck tails' scale factors: the mean of the measured points over the fit window over the mean of Planck's law at Teff there
struct Tails { std::array<double, kPkCount> lo{}, hi{}; };
const Tails& tails() {
    static const Tails t = [] {
        Tails r;
        for (int i = 0; i < kPkCount; i++) {
            const double T = kPkTemplates[i].teffK;
            double ml = 0, pl = 0, mh = 0, ph = 0;
            for (int k = 0; k < kPkN; k++) {
                const double l = kPkL0 + kPkStep * k;
                if (l <= kPicklesFitLoA) { ml += std::max(0.0f, value(i, k)); pl += planckA(l, T); }
                if (l >= kPicklesFitHiA && l <= kPicklesUseHiA) { mh += std::max(0.0f, value(i, k)); ph += planckA(l, T); }
            }
            r.lo[std::size_t(i)] = pl > 0 ? ml / pl : 0;
            r.hi[std::size_t(i)] = ph > 0 ? mh / ph : 0;
        }
        return r;
    }();
    return t;
}
}  // namespace

int picklesCount() { return kPkCount; }
int picklesPoints() { return kPkN; }
double picklesLambda0A() { return kPkL0; }
double picklesStepA() { return kPkStep; }
const PicklesTemplate& picklesTemplate(int i) { return kPkTemplates[std::clamp(i, 0, kPkCount - 1)]; }
float picklesValue(int i, int k) { return value(std::clamp(i, 0, kPkCount - 1), std::clamp(k, 0, kPkN - 1)); }

double picklesFlux(int i, double lambdaA) {
    i = std::clamp(i, 0, kPkCount - 1);
    if (!(lambdaA > 0)) return 0;
    if (lambdaA < kPkL0) return tails().lo[std::size_t(i)] * planckA(lambdaA, kPkTemplates[i].teffK);
    if (lambdaA > kPicklesUseHiA) return tails().hi[std::size_t(i)] * planckA(lambdaA, kPkTemplates[i].teffK);
    return measured(i, lambdaA);
}

StarMix starMix(double bv) {
    StarMix m;
    if (!(bv > kPkTemplates[0].bv)) { m.i = m.j = 0; m.a = 1 / kPkTemplates[0].meanV; return m; }
    if (bv >= kPkTemplates[kPkCount - 1].bv) { m.i = m.j = kPkCount - 1; m.a = 1 / kPkTemplates[kPkCount - 1].meanV; return m; }
    int j = 1;
    while (kPkTemplates[j].bv < bv) j++;
    const PicklesTemplate &P = kPkTemplates[j - 1], &Q = kPkTemplates[j];
    // synthetic B - V = -2.5 log10(<S>_B / <S>_V) + 2.5 log10(ZP_B / ZP_V); with each template scaled to <F>_V = 1, <S>_V = 1 and <S>_B is linear in w
    const double zp = 2.5 * std::log10(6.13268e-9 / 3.62708e-9), target = std::pow(10.0, -0.4 * (bv - zp));
    const double bi = P.meanB / P.meanV, bj = Q.meanB / Q.meanV, w = (target - bi) / (bj - bi);
    m.i = j - 1; m.j = j; m.a = (1 - w) / P.meanV; m.b = w / Q.meanV;
    return m;
}
double starFlux(const StarMix& m, double lambdaA) {
    return m.a * picklesFlux(m.i, lambdaA) + (m.b != 0 ? m.b * picklesFlux(m.j, lambdaA) : 0.0);
}
std::array<double, 3> starXYZ(double bv, double f) {
    std::array<double, 3> s{0, 0, 0};
    if (!(f > 0)) return s;
    const StarMix m = starMix(bv);
    // int f^5 S(f lambda) cmf(lambda) dlambda = f^4 int S(L) cmf(L / f) dL: summed over the spectrum's own 5 A points L = 5 k (the observer linear between
    // its 1 nm rows, 0 outside 360-830 nm), dL = 5 A = 0.5 nm. (Summing at 1 nm steps of lambda instead skips most of the 5 A points once f > 1, and
    // the sum then jitters by about 1e-3 as f changes.)
    const long k0 = static_cast<long>(std::ceil(cie::kCmfNm0 * 10 * f / 5)), k1 = static_cast<long>(std::floor((cie::kCmfNm0 + (cie::kCmfN - 1) * cie::kCmfStepNm) * 10 * f / 5));
    for (long k = k0; k <= k1; k++) {
        const double L = 5.0 * k, F = starFlux(m, L);
        const cie::V3 c = cie::cmf(L / (10 * f));
        for (int q = 0; q < 3; q++) s[std::size_t(q)] += F * c[std::size_t(q)];
    }
    const double w = f * f * f * f * 0.5;
    for (double& v : s) v *= w;
    return s;
}
std::array<double, 3> unitLinearRgb(const std::array<double, 3>& xyz) {
    const cie::V3 l = cie::linearSrgb(cie::V3{xyz[0], xyz[1], xyz[2]});
    double y = 0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2];
    if (!(y > 0)) return {1, 1, 1};
    std::array<double, 3> v{l[0], l[1], l[2]};
    const double mn = std::min({v[0], v[1], v[2]});
    if (mn < 0) {   // 0.102.0: towards D65 white at fixed luminance (tools/star_colour.py)
        const double t = y / (y - mn);
        for (double& c : v) c = y + t * (c - y);
        y = 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
    }
    for (double& c : v) c /= y;
    return v;
}
std::array<int, 3> srgbBytes(const std::array<double, 3>& linear) {
    const double m = std::max({linear[0], linear[1], linear[2]});
    std::array<int, 3> o{0, 0, 0};
    if (!(m > 0)) return o;
    for (int k = 0; k < 3; k++) o[std::size_t(k)] = static_cast<int>(std::lround(255 * cie::srgbEncode(linear[std::size_t(k)] / m)));
    return o;
}

}  // namespace orbit
