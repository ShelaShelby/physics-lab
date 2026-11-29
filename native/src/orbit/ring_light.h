// 0.98.0 (28 Nov review): the rings' light in LINEAR light, shared by the processor's picture (orbit/ring_check.cpp ringPictureCpu, orbit_view.cpp's
// triangles) and the tests; the card's twin is kRingsPart / kRingsMainFSPart (render/shaders.h), drawn into the picture through its sRGB view so the
// GPU's blend works in linear light (render/vk_draw2d.cpp beginLinear).
//
// A ring layer seen at the slant mu blocks the share alpha = 1 - exp(-tau / mu) of the light behind it (Beer-Lambert) and sends its own light E, by single
// scattering with an even (isotropic) phase function (orbit/saturn_rings.h shine: Chandrasekhar 1960, Radiative Transfer). So the picture's linear value
// behind and through it is I_out = E + (1 - alpha) I_bg (radiative transfer through a slab), and only the final picture is encoded to sRGB.
// The light's unit is the planets' (render/shading.h): a white Lambert surface lit straight on is 1. A ring's light = albedo x shine, so an opaque ring lit
// and seen face-on sends back its albedo (the NSSDC fact sheet's albedo taken as that layer's reflectance; the sheet does not define it). Until 0.97 the
// albedo was divided by 0.5 a second time (an opaque ring of albedo 0.5 was the full tint), light / alpha was capped at 1, and the encoded colour was
// blended by alpha in sRGB values: thin rings lost light over a dark background.
// Limits (said in the app): single scattering, an even phase function (no opposition surge, no forward scattering by dust), the fact sheet's albedo
// for each main ring region, one drawn tint.
#pragma once

#include <cmath>

namespace orbit {

constexpr double kRingTint[3] = {0.91, 0.83, 0.66};      // 0.50 (review item 7): ONE drawn tint for every ring system, not measured (orbit_view.cpp)

// the tint in linear light (IEC 61966-2-1 decode) divided by its luminance (ITU-R BT.709 / sRGB weights 0.2126, 0.7152, 0.0722), so it carries the hue
// only and the light alone sets the brightness
inline double ringTintLinear(int c) {
    const auto dec = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    const double Y = 0.2126 * dec(kRingTint[0]) + 0.7152 * dec(kRingTint[1]) + 0.0722 * dec(kRingTint[2]);
    return dec(kRingTint[c]) / Y;
}

// one sample of a ring: its own light E (linear, per channel: the tint x the light x the sunlight factor; 0 in the planet's shadow) and the share it blocks
struct RingLight { double e[3] = {0, 0, 0}; double a = 0; };
inline RingLight ringLightOf(double alpha, double light, bool lit, double lightK) {
    RingLight s;
    s.a = alpha;
    for (int c = 0; c < 3; c++) s.e[c] = lit ? ringTintLinear(c) * light * lightK : 0.0;
    return s;
}
// the ring over what is behind it, in linear light: I = E + (1 - alpha) I (the GPU: premultiplied blend ONE, ONE_MINUS_SRC_ALPHA into the sRGB view)
inline void ringOver(double dst[3], const RingLight& s) { for (int c = 0; c < 3; c++) dst[c] = s.e[c] + (1 - s.a) * dst[c]; }
// a pixel's 4 samples (the card's own anti-aliasing): the mean light and the mean blocked share, so the pixel is the mean of the samples' pictures
inline RingLight ringAverage4(const RingLight s[4]) {
    RingLight m;
    for (int k = 0; k < 4; k++) { for (int c = 0; c < 3; c++) m.e[c] += 0.25 * s[k].e[c]; m.a += 0.25 * s[k].a; }
    return m;
}

}  // namespace orbit
