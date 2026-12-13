#include "belt_colour.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "render/cie1931.h"

namespace orbit {
namespace beltcolour {

static double bdAt(int c, double um) {             // a Bus-DeMeo mean spectrum, linear between its rows, flat below 0.45 um
    if (um <= kBdWavelengthUm[0]) return kBdMean[c][0];
    for (int i = 0; i + 1 < kBdN; i++)
        if (um <= kBdWavelengthUm[i + 1]) {
            const double f = (um - kBdWavelengthUm[i]) / (kBdWavelengthUm[i + 1] - kBdWavelengthUm[i]);
            return kBdMean[c][i] + f * (kBdMean[c][i + 1] - kBdMean[c][i]);
        }
    return kBdMean[c][kBdN - 1];
}

double reflectance(const std::string& key, double nm) {
    const double um = nm / 1000;
    if (key == "main") {
        double s = 0, w = 0;
        for (int c = 0; c < kBdClasses; c++) if (kMainClassAlbedoSum[c] > 0) { s += kMainClassAlbedoSum[c] * bdAt(c, um); w += kMainClassAlbedoSum[c]; }
        return kMainMeanAlbedo * s / w;
    }
    if (key == "trojan") {
        for (int c = 0; c < kBdClasses; c++) if (std::strcmp(kBdClassName[c], "D") == 0) return kTrojanMeanAlbedo * bdAt(c, um);
        return 0;
    }
    if (key == "kuiper") return kKuiperAlbedo * std::max(0.0, 1 + kKuiperGradient / 100 * (std::max(nm, 440.0) - 550) / 100);
    return 0;
}

Rgb linearColour(const std::string& key) {
    cie::V3 X{}, W{};
    for (int k = 0; k < cie::kD65N; k++) {
        const double nm = cie::kD65Nm0 + k * cie::kD65StepNm;
        const cie::V3 m = cie::cmf(nm);
        const double r = reflectance(key, nm);
        for (int j = 0; j < 3; j++) { X[j] += cie::kD65[k] * r * m[j]; W[j] += cie::kD65[k] * m[j]; }
    }
    for (int j = 0; j < 3; j++) X[j] /= W[1];
    const cie::V3 l = cie::linearSrgb(X);
    return {l[0], l[1], l[2]};
}

double displayScale() {
    // the main belt's luminance Y set to that of 0.120.0's #8a7f72 (sRGB decoded), so the main belt is as bright as before
    const auto dec = [](int v) { const double c = v / 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    const double yOld = 0.2126 * dec(0x8a) + 0.7152 * dec(0x7f) + 0.0722 * dec(0x72);
    const Rgb m = linearColour("main");
    return yOld / (0.2126 * m.r + 0.7152 * m.g + 0.0722 * m.b);
}

std::string hex(const std::string& key) {
    if (key != "main" && key != "trojan" && key != "kuiper") return "";
    const Rgb c = linearColour(key);
    const double s = displayScale();
    char b[8];
    std::snprintf(b, sizeof b, "#%02x%02x%02x", int(std::lround(255 * cie::srgbEncode(s * c.r))), int(std::lround(255 * cie::srgbEncode(s * c.g))),
                  int(std::lround(255 * cie::srgbEncode(s * c.b))));
    return b;
}

}  // namespace beltcolour
}  // namespace orbit
