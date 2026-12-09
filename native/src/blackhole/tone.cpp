// Black Hole Lab (0.70.0): the Real look's tone curve (tone.h: Reinhard, Stark, Shirley & Ferwerda 2002, eqs. (1), (2), (4))
#include "blackhole/tone.h"

#include <algorithm>
#include <cmath>

namespace blackhole {

double logAverage(const std::vector<double>& Y, double delta) {
    if (Y.empty()) return 0;
    double s = 0;
    for (double y : Y) s += std::log(delta + y);
    return std::exp(s / static_cast<double>(Y.size()));
}

double toneCurve(double L, double Lwhite) {
    if (!(L > 0)) return 0;
    const double burn = Lwhite > 0 ? L / (Lwhite * Lwhite) : 0;
    return L * (1 + burn) / (1 + L);
}

ToneExposure toneExposure(double logAvg, double yMax, double stops) {
    ToneExposure e;
    e.logAvg = logAvg; e.yMax = yMax;
    if (!(logAvg > 0) || !(yMax > 0)) return e;
    e.k = kToneKey * std::exp2(stops) / logAvg;
    e.lw = kToneKey * yMax / logAvg;                                    // 0.106.1: the automatic L_white, whatever the stops (until 0.106.0 k yMax: the brightest sample always white)
    e.ok = true;
    return e;
}

ToneExposure toneFromSamples(const std::vector<double>& Y, double stops) {
    double m = 0;
    for (double y : Y) m = std::max(m, y);
    return toneExposure(m > 0 ? logAverage(Y, kToneDelta * m) : 0, m, stops);
}

double lumaSrgb(const std::array<double, 3>& c) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; }

std::array<double, 3> toneScaled(const std::array<double, 3>& c, double lw) {
    const double y = lumaSrgb(c);
    if (!(y > 0)) return {0, 0, 0};
    if (std::isinf(y) || (lw > 0 && y >= lw)) return {1, 1, 1};       // 0.107.2: at or past L_white the white (the same as below for finite y; inf gave NaN)
    const double f = toneCurve(y, lw) / y;
    std::array<double, 3> o{c[0] * f, c[1] * f, c[2] * f};
    const double m = std::max({o[0], o[1], o[2]}), d = y * f;
    if (!(m > 1)) return o;                                             // inside the screen's gamut: the chromaticity kept
    if (d >= 1) return {1, 1, 1};                                       // at or past L_white: the white
    const double t = (1 - d) / (m - d);                                 // past the gamut: straight towards D65 white (1, 1, 1) at the luminance d
    for (double& v : o) v = d + t * (v - d);                            // (t < 1 is the largest share of the colour that keeps every channel <= 1)
    return o;
}

static double decS(double e) { return e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4); }
std::array<double, 3> skyBehind(const std::array<double, 3>& t, double bright, double cover) {
    return {decS(t[0]) * bright * cover, decS(t[1]) * bright * cover, decS(t[2]) * bright * cover};
}

std::array<double, 3> toneRGB(const std::array<double, 3>& rgb, const ToneExposure& e) {
    return toneScaled({rgb[0] * e.k, rgb[1] * e.k, rgb[2] * e.k}, e.lw);
}

}  // namespace blackhole
