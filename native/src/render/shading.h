// 0.50 (review item 3): how a planet or moon is lit, in LINEAR light. The C++ twin of the shading step of render/shaders.h (kFragmentShader mode 2, the
// lit ball, and kPlanetFS, the planet), so the rule can be tested without a graphics card (tests/test_orbit.cpp, testShading050).
//
// The colours the app holds (the photo maps, the measured colours) are sRGB-encoded: a byte is not proportional to light. Lambert's law (reflected light
// proportional to cos i, i the angle of incidence) holds for light, so each colour is first DECODED to linear light with the IEC 61966-2-1 (sRGB) transfer
// function, multiplied by cos i (0 where the Sun is below the horizon), then ENCODED back for the screen. No ambient floor (space has no light from all
// round: the night side is dark) and no white highlight (it had no source). The photo maps are uploaded as GL_SRGB8_ALPHA8 so the GPU decodes them
// (and averages the mipmaps in linear light); the measured colours (vColor) are decoded in the shader. The encoding is done in these shaders only:
// GL_FRAMEBUFFER_SRGB stays off because the UI shares the framebuffer.
// IEC 61966-2-1:1999, sRGB: decode c <= 0.04045: c / 12.92, else ((c + 0.055) / 1.055)^2.4; encode l <= 0.0031308: 12.92 l, else 1.055 l^(1/2.4) - 0.055.
#pragma once

#include <algorithm>
#include <cmath>
#include <array>
#include "cie1931.h"

namespace render {

inline double srgbDecode(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
inline double srgbEncode(double l) {
    l = std::clamp(l, 0.0, 1.0);
    return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055;
}

// 0.98.3 (28 Nov review): the grey pass's pixel (the C++ twin of render/shaders.h kGrayFS): the colour's luminance in linear light, Y = 0.2126 R + 0.7152 G
// + 0.0722 B of the decoded channels (IEC 61966-2-1's luminance row), encoded again. Until 0.98.2 the weights were applied to the encoded values.
inline double greyOf(double r, double g, double b) { return srgbEncode(0.2126 * srgbDecode(r) + 0.7152 * srgbDecode(g) + 0.0722 * srgbDecode(b)); }

// 0.129.0: the glow's shoulder (the C++ twin of render/shaders.h kCloudCompositeFS, uTone 1): the cloud's float layer on a dark page. The brightest channel m
// goes to T(m) = L / (L + c), L = ln(1 + a m); the three channels are scaled by T(m) / m (their ratios, the hue, kept exactly). T is 0 at 0, rises
// monotonically and stays below 1, so no channel clips. Its slope at 0 is a / c: light 1e-4 of the exposed peak (He 1s6p's outer shell beside its 1s core)
// is lifted to about 0.03 in linear light. c is fixed by T(1) = 0.85: the exposure's peak (atom/cloud_light.h, glowExposure) shows as the old design's 0.85.
// a = 300 is a display choice (about 4 decades of density on the screen), not physics.
constexpr double kGlowShoulderA = 300.0;
constexpr double kGlowShoulderPeakShown = 0.85;
inline double glowShoulderC() { return std::log(1 + kGlowShoulderA) * (1 - kGlowShoulderPeakShown) / kGlowShoulderPeakShown; }
const double kGlowShoulderC = glowShoulderC();
inline double glowShoulderT(double m) { if (!(m > 0)) return 0; const double L = std::log(1 + kGlowShoulderA * m); return L / (L + kGlowShoulderC); }
inline void glowShoulder(double rgb[3]) {
    const double m = std::max(rgb[0], std::max(rgb[1], rgb[2]));
    if (!(m > 0)) return;
    const double k = glowShoulderT(m) / m;
    for (int i = 0; i < 3; i++) rgb[i] *= k;
}

// One channel of a lit surface: its sRGB-encoded colour (0..1) and the light factor (cos i, times the ring shadow's transmission; clamped at 0).
// space: the sRGB colour of empty space behind the picture (Renderer2D::setSpace, the shaders' uSpace): the screen's "no light" level, so a night side
// is drawn in the sky's own colour (black space drawn as the picture's dark background). The surface's light is added to it in linear light.
// Returns the sRGB-encoded value drawn on the screen.
inline double shadeEncoded(double srgb, double lit, double space = 0) { return srgbEncode(srgbDecode(space) + srgbDecode(srgb) * std::max(lit, 0.0)); }

// 0.77.0: a map's linear colour scaled to the body's measured brightness (render/planet_maps.h mapAlbedo): each channel times the factor k, then a
// pixel above 1 in any channel divided by its largest channel (its hue kept, its brightness clipped). The C++ twin of kPlanetFS's uAlbedoK step.
inline void albedoScaled(double rgb[3], double k) {
    for (int c = 0; c < 3; c++) rgb[c] *= k;
    const double mx = std::max(1.0, std::max(rgb[0], std::max(rgb[1], rgb[2])));
    for (int c = 0; c < 3; c++) rgb[c] /= mx;
}

// 0.77.0: Earth's clouds over its ground, in linear light: a cover a (0..1, the cloud map's byte / 255) of white cloud over the ground's colour,
// rho' = rho (1 - a) + a. The rule that best rebuilds NASA's own composite of the same two layers (Blue Marble 2002, land_ocean_ice_cloud_2048.jpg,
// from cloud_combined_2048.jpg: REPORT 0.77.0). Flat clouds of one moment: no height, no shadows; lit by the Sun and seen through the air like the ground.
// The C++ twin of kPlanetFS's uClouds step.
inline void cloudsOver(double rgb[3], double a) { for (int c = 0; c < 3; c++) rgb[c] = rgb[c] * (1 - a) + a; }

// The light factor of a ball's pixel: n the unit surface normal, L the unit direction to the Sun (screen frame: right, up, towards you).
inline double lambertLit(const double n[3], const double L[3]) { return std::max(0.0, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]); }

// 0.50: the Moon is not a Lambert surface (the full Moon is nearly flat to the limb). McEwen's lunar photometric function, as given in Driver et al. 2025,
// "Stereophotoclinometry Revisited", arXiv:2504.08252, Table 1, Eq. (23) (saved: data/photometry/arxiv_2504.08252_html_2026-11-11.html):
//   d = (1 - g(phi)) cos i + g(phi) 2 cos i / (cos i + cos e),   g(phi) = exp(-phi / 60), phi the phase angle in degrees,
// a Lambert and a Lommel-Seeliger term weighted by the phase; the weight was fit to Galileo images of the Moon (McEwen 1991, Icarus 92, 298; McEwen 1996, LPSC 27, 841)
// and the exponential is the approximation to McEwen's polynomial that the paper uses (its ref. [6], Gaskell et al. 2008). i incidence, e emission angle.
// Returns the light factor that replaces cos i (0 where the Sun is below the horizon or the point faces away).
// 0.106.1: at the limb (cos e = 0) the law's own limit (1 - g) cos i + 2 g, so it is continuous there (until 0.106.0 it dropped to 0 at cos e = 0); the
// pictures take cos e as 0 on the anti-aliased edge past the outline (kPlanetFS, tests/planet_picture.cpp).
inline double mcewenLunar(double cosI, double cosE, double phaseDeg) {
    if (cosI <= 0 || cosE < 0) return 0;
    const double g = std::exp(-phaseDeg / 60.0);
    return (1 - g) * cosI + g * 2 * cosI / (cosI + cosE);
}

// ---- 0.51.2: eclipse shadows ----
// The share of the Sun's disc that a round body hides, seen from a point: two discs on the sky, the Sun's of angular radius a, the body's of angular
// radius b, their centres theta apart (all radians). The overlap of two circles (the lens area: the two circular segments), over the Sun's disc pi a^2.
// Flat-sky geometry: exact for small discs; the Sun is at most 0.83 deg across from Mercury, and a body much bigger than the Sun is only crossed by it
// near its own edge, where its outline is straight to within (a/b)^2. Here the Sun is evenly bright: 0.85.0 draws with render/sun_limb.h sunCoveredLimb (the measured edge); this uniform form stays as its check (A = 1, 0, ...).
// 0 = no eclipse, 1 = total (the body's disc covers the Sun's).
inline double sunCovered(double a, double b, double theta) {
    if (a <= 0 || b <= 0 || theta >= a + b) return 0;
    if (theta <= std::fabs(a - b)) return b >= a ? 1.0 : (b * b) / (a * a);   // total, or annular (the body inside the Sun's disc)
    const double d = theta;
    const double p = std::acos(std::clamp((d * d + a * a - b * b) / (2 * d * a), -1.0, 1.0)), q = std::acos(std::clamp((d * d + b * b - a * a) / (2 * d * b), -1.0, 1.0));
    const double lens = a * a * p + b * b * q - 0.5 * std::sqrt(std::max(0.0, (-d + a + b) * (d + a - b) * (d - a + b) * (d + a + b)));
    return std::clamp(lens / (3.14159265358979323846 * a * a), 0.0, 1.0);
}

// The sunlight that reaches a point s of a body (screen frame, units of the body's radius) past a round occulter at o of radius ro (same units):
// L the unit direction to the Sun, sunAng the Sun's angular radius there. 1 = full sunlight. The occulter must be on the Sun's side (o - s along L).
inline double sunlightPast(const double s[3], const double o[3], double ro, const double L[3], double sunAng) {
    const double d[3] = {o[0] - s[0], o[1] - s[1], o[2] - s[2]};
    const double dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dist <= ro) return 0;
    const double along = d[0] * L[0] + d[1] * L[1] + d[2] * L[2];
    if (along <= 0) return 1;
    const double cx = d[1] * L[2] - d[2] * L[1], cy = d[2] * L[0] - d[0] * L[2], cz = d[0] * L[1] - d[1] * L[0];
    const double theta = std::atan2(std::sqrt(cx * cx + cy * cy + cz * cz), along);   // atan2: exact for the tiny angles of an eclipse (acos loses them)
    return 1 - sunCovered(sunAng, std::asin(ro / dist), theta);
}

// ---- 0.51.2: Earth's air (Rayleigh scattering, single scattering) ----
// The air's Rayleigh optical depth every 5 nm (tools/make_rayleigh_data.py) and the linear-sRGB weights of the CIE 1931 observer under D65 sunlight
// (0.52.1: made here from the app's one CIE table, cie1931.h; until 0.52.0 make_rayleigh_data.py wrote them, rounded to 7 digits, from the same table).
namespace air {
#include "rayleigh_data.inc"
static_assert(kAirN == cie::kD65N && kAirLambdaNm0 == cie::kD65Nm0 && kAirLambdaStepNm == cie::kD65StepNm, "the air table and D65 share their 5 nm samples");
// w_c(k) = sum_j M[c][j] D65(k) cmf_j(k) / sum_k D65 ybar, each channel then scaled to sum to exactly 1 (white light stays (1, 1, 1); the sums are 1 within 0.2 % before)
inline const std::array<std::array<double, kAirN>, 3>& weights() {
    static const auto w = [] {
        std::array<std::array<double, kAirN>, 3> t{};
        double ysum = 0;
        for (int k = 0; k < kAirN; k++) ysum += cie::kD65[k] * cie::cmf(kAirLambdaNm0 + k * kAirLambdaStepNm)[1];
        for (int k = 0; k < kAirN; k++) {
            const cie::V3 rgb = cie::linearSrgb(cie::cmf(kAirLambdaNm0 + k * kAirLambdaStepNm));
            for (int c = 0; c < 3; c++) t[c][k] = cie::kD65[k] * rgb[c] / ysum;
        }
        for (auto& row : t) { double s = 0; for (double v : row) s += v; for (double& v : row) v /= s; }
        return t;
    }();
    return w;
}
}
// The path length through the air, in units of the vertical column, seen at cos(zenith angle) mu, for a homogeneous shell of height H on a ball of
// radius R (k = R / H): the straight line's length through the shell, sqrt((k mu)^2 + 2k + 1) - k mu (exact geometry of the shell; 1/mu overhead, about
// sqrt(2k) at the horizon instead of infinity). A homogeneous shell of height H holds the same air as the exponential atmosphere of scale height H.
inline double airMass(double mu, double k) { mu = std::clamp(mu, 0.0, 1.0); return std::sqrt(k * k * mu * mu + 2 * k + 1) - k * mu; }
// Earth: mean radius 6,371 km and the air's scale height 8.5 km (NSSDC Earth fact sheet, data/nssdc/earthfact.html).
constexpr double kEarthAirK = 6371.0 / 8.5;
// The share of D65 sunlight in channel c (0 r, 1 g, 2 b; linear sRGB) that crosses m vertical air columns unscattered: sum_k w_c(k) exp(-tau(k) m).
// Exact for a grey surface; for a coloured one it is the channel's band average (an approximation).
inline double airTransmit(int c, double m) {
    double t = 0;
    for (int k = 0; k < air::kAirN; k++) t += air::weights()[c][k] * std::exp(-air::kAirTau[k] * m);
    return std::max(0.0, t);   // 0.101.5: CIE linear-sRGB blue weights are negative at long wavelengths, which can push t < 0 at large air mass
}
// 0.120.0: the sunlight's path through the shell from a point at height x (units of H) above the ground, to the shell's top along the Sun's direction (mu0 =
// cos of the Sun's zenith angle at the ground point below it, which is also the zenith angle at the point: the same vertical): with rho = k + x the point's
// distance from the centre, the far root of |rho z + s L| = k + 1, L = sqrt((rho mu0)^2 + (k + 1)^2 - rho^2) - rho mu0. For mu0 < 0 (the Sun below the ground's
// horizon) the ray first runs down and back up; it misses the ground only where rho sqrt(1 - mu0^2) >= k: the point is above the Earth's shadow, x >= k / sin z - k.
// At x = 0 and mu0 >= 0 it is airMass(mu0).
inline double airSunChord(double x, double mu0, double k) { const double rho = k + x; return std::sqrt(std::max(0.0, rho * rho * mu0 * mu0 + (1 - x) * (2 * k + 1 + x))) - rho * mu0; }   // ((k + 1)^2 - rho^2 written as (1 - x)(2k + 1 + x): no cancellation in single precision)
// the lowest lit height of the column (units of H): 0 when the Sun is above the horizon, else the Earth's shadow height k (1 / sin z - 1); >= 1: none of the shell is lit
inline double airShadowHeight(double mu0, double k) { return mu0 >= 0 ? 0.0 : k * (1 / std::sqrt(std::max(1e-300, 1 - mu0 * mu0)) - 1); }
constexpr int kAirSteps = 24;   // the column's lit part in 24 steps, x = 1 - (1 - x_s) v^3 with v even: fine near the top, where m bends (the shader takes the same steps)
// One channel of a point on Earth, in the units of shadeEncoded's light (pi I / F: a white Lambert surface lit straight on is 1): rho the surface's linear colour
// (the map), mu0 = cos(Sun's zenith angle), mu = cos(the viewer's zenith angle), cosScat the cosine of the scattering angle (between the sunlight's direction of
// travel and the direction to the viewer). T(c, m): the share of the channel's sunlight that crosses m vertical air columns (airTransmit, or the shader's table).
// The air is a homogeneous shell of height H (it holds the same air as the exponential atmosphere of scale height H), in single scattering (Chandrasekhar
// 1960, Radiative Transfer) with Rayleigh's phase function P = 3/4 (1 + cos^2 Theta):
//   the ground: rho mu0 T(X0 + X), X0 = airMass(mu0), X = airMass(mu) (the shell's chords; 0 for mu0 <= 0);
//   the air: P / 4 X int_{x_s}^{1} tau exp(-tau m(x)) dx, m(x) = airSunChord(x, mu0) + X (1 - x): the light scattered at height x reaches the viewer through the
//   X (1 - x) columns above it (the view's chord taken as straight through the shell, as since 0.98.0) after the Sun's chord to that height; x_s the lowest lit height.
//   On each of the kAirSteps steps m is taken as linear in x, where the integral is exact: int tau exp(-tau m) dx = (T(m1) - T(m0)) (x1 - x0) / (m0 - m1).
// 0.120.0: twilight. Until 0.119.0 the Sun's path to a depth was taken as the flat layer's t / mu0 (the 0.98.0 single step, exactly the one-step form above with
// m linear), which goes to 0 at the terminator: no light past it. With the shell's own chord the air above the ground's horizon stays lit, and past the
// terminator the column above the Earth's shadow still scatters sunlight: the light is continuous and positive across mu0 = 0 and ends where the shadow
// reaches the shell's top, 2.96 degrees past the terminator for Earth (k = 749.5).
// Left out (the app says so): the shell's air ends at H, so the real twilight, made by the thin air far above H (to 18 degrees), is much shorter here;
// light scattered more than once (more blue near the edge), the light the surface sends back up into the air, refraction, the air's glow beyond the
// edge of the disc (a few kilometres: under a pixel), ozone, aerosols and clouds in the air; the eclipse dimming is taken at the ground point.
// The GPU twin is kPlanetFS (render/shaders.h, uAir) with the table below (airTableLookup).
template <class TF>
inline double earthAirLightT(TF&& T, int c, double rho, double mu0, double mu, double cosScat, double k = kEarthAirK) {
    if (mu < 0) return 0;
    const double X = airMass(mu, k);
    const double ground = mu0 > 0 ? rho * mu0 * T(c, airMass(mu0, k) + X) : 0.0;
    const double xs = airShadowHeight(mu0, k);
    if (xs >= 1) return ground;
    const double P = 0.75 * (1 + cosScat * cosScat);
    double s = 0, x0 = xs, m0 = airSunChord(xs, mu0, k) + X * (1 - xs), T0 = T(c, m0);
    for (int i = 1; i <= kAirSteps; i++) {
        const double v = 1 - double(i) / kAirSteps, w = (1 - xs) * v * v * v, x1 = 1 - w, m1 = airSunChord(x1, mu0, k) + X * w, T1 = T(c, m1);
        if (m0 - m1 > 1e-9) s += (T1 - T0) * (x1 - x0) / (m0 - m1);
        else s += (x1 - x0) * (T(c, m1 - 1e-3) - T(c, m1 + 1e-3)) / 2e-3;   // (m flat over the step: the derivative)
        x0 = x1; m0 = m1; T0 = T1;
    }
    return ground + P / 4 * X * s;
}
inline double earthAirLight(int c, double rho, double mu0, double mu, double cosScat, double k = kEarthAirK) {
    return earthAirLightT([](int ch, double m) { return airTransmit(ch, m); }, c, rho, mu0, mu, cosScat, k);
}

// 0.120.0: the stars' discs (Alpha Centauri A, B, Proxima) take Claret 2000's per-channel law (orbit/alphacen_limb.h); 0.98.0's grey Eddington law is gone.

// The table the planet shader reads (kPlanetFS uAirT): airTransmit at kAirTableN path lengths m, evenly spaced in ln(1 + m) from m = 0 to 4 times the horizon's
// air mass (0.120.0: from 0, for the twilight's short paths near the shell's top, and to 4 x, for the Sun's chord past the terminator plus the view's;
// until 0.119.0 48 rows in ln m from 2 to 2 x); the shader interpolates linearly in ln(1 + m) (airTableLookup, its twin; tests/test_orbit.cpp checks it against airTransmit).
constexpr int kAirTableN = 64;
inline double airTableLnLo() { return 0.0; }
inline double airTableLnHi(double k = kEarthAirK) { return std::log(1 + 4 * airMass(0, k)); }
inline double airTableM(int i, double k = kEarthAirK) { return std::exp(airTableLnHi(k) * i / (kAirTableN - 1)) - 1; }
inline double airTableLookup(const double* table, int c, double m, double k = kEarthAirK) {   // table: 3 values (r, g, b) a row, kAirTableN rows
    const double u = std::clamp(std::log1p(std::max(m, 0.0)) / airTableLnHi(k) * (kAirTableN - 1), 0.0, kAirTableN - 1.0);
    const int i = std::min(static_cast<int>(u), kAirTableN - 2);
    const double f = u - i;
    return table[3 * i + c] * (1 - f) + table[3 * (i + 1) + c] * f;
}

}  // namespace render
