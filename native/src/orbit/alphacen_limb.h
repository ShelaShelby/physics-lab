// 0.120.0: the limb darkening of Alpha Centauri A, B and Proxima per colour channel (kFragmentShader mode 3, uStarLd; until 0.119.0 the grey Eddington law
// 0.4 + 0.6 mu, the same in every channel).
//
// Source: A. Claret, A&A 363, 1081 (2000), VizieR J/A+A/363/1081, read through the mirror vizier.idia.ac.za on 13 Dec 2026 (saved in the sources repo,
// data/stars/claret2000/; extracts native/data/stars/claret2000_*.extract.txt). The catalogue's note G1, law (6), the 4-coefficient law:
//   I(mu) / I(1) = 1 - a1 (1 - mu^0.5) - a2 (1 - mu) - a3 (1 - mu^1.5) - a4 (1 - mu^2),   mu = cos of the angle from the disc's centre.
// A and B: table atlas (ATLAS models), log[M/H] = 0.0, microturbulence 2 km/s. Proxima: table phoenix (PHOENIX models, log[M/H] 0.0, 2 km/s).
// Each star's coefficients are the bilinear mean of the four grid rows around its Teff and log g (the intensity is linear in the coefficients, so this is the
// bilinear mean of the four rows' profiles). Teff from the card (Kervella et al. 2017 for A and B, Pavlenko et al. 2017 for Proxima). log g = log10(G M / R^2)
// in cgs from the card's mass and radius (GM_sun orbit/units.h, R_sun the IAU 2015 nominal 695,700 km): A 4.300, B 4.529, Proxima 5.150.
// Channels: Johnson B for blue, V for green, R for red (each channel's light taken at one band's law).
// Limits (said in About and the card): solar-metallicity rows (the stars' own metallicity is not used), the grid's 250 K and 0.5 dex steps, Proxima's
// log g 5.15 is above the PHOENIX table's highest 5.0 (its 5.0 rows are used), one band per channel, LTE plane-parallel models, no spots or flares.
//
// The disc keeps its measured colour (B - V, the card) as the colour of its WHOLE light: each channel's profile is scaled by s_c = m_min / m_c, m_c the
// channel's disc mean 2 int_0^1 mu I_c(mu) / I_c(1) dmu = 1 - sum_k a_k k / (4 + k), so every channel's mean over the disc is m_min times the colour and no
// channel is drawn above its colour. The centre is bluer than the colour and the edge redder.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "orbit/alphacen.h"
#include "orbit/units.h"

namespace orbit::acen {

// one row set of the Claret 2000 grid: Teff (K), log g (cgs) and a1..a4 in B, V, R (the extract's columns 12-14), typed from the extracts
struct ClaretRows { double teff, logg; double a[4][3]; };
// ATLAS, log[M/H] 0.0, VT 2.0 (claret2000_atlas_alphacen.extract.txt)
constexpr ClaretRows kClaretAtlas[8] = {
    {5750, 4.00, {{0.4583, 0.5213, 0.6075}, {-0.0782, 0.0161, -0.1831}, {0.9430, 0.6177, 0.6960}, {-0.4483, -0.3527, -0.3769}}},
    {5750, 4.50, {{0.5071, 0.5550, 0.6297}, {-0.2518, -0.1245, -0.2794}, {1.1751, 0.8133, 0.8293}, {-0.5519, -0.4372, -0.4323}}},
    {6000, 4.00, {{0.3821, 0.4563, 0.5411}, {0.2992, 0.3397, 0.1107}, {0.4266, 0.1365, 0.2681}, {-0.2513, -0.1509, -0.1989}}},
    {6000, 4.50, {{0.4349, 0.4927, 0.5683}, {0.1138, 0.1925, -0.0030}, {0.6774, 0.3435, 0.4260}, {-0.3655, -0.2432, -0.2664}}},
    {5000, 4.50, {{0.6410, 0.6564, 0.7034}, {-0.9192, -0.7342, -0.7085}, {1.9071, 1.6359, 1.4387}, {-0.7052, -0.6963, -0.6291}}},
    {5000, 5.00, {{0.6504, 0.6522, 0.6831}, {-0.9547, -0.7509, -0.6741}, {1.9525, 1.6679, 1.4203}, {-0.7284, -0.7106, -0.6277}}},
    {5250, 4.50, {{0.6196, 0.6395, 0.6983}, {-0.7948, -0.5882, -0.6235}, {1.8172, 1.4570, 1.3181}, {-0.7303, -0.6622, -0.6045}}},
    {5250, 5.00, {{0.6265, 0.6309, 0.6779}, {-0.8189, -0.5891, -0.5840}, {1.8487, 1.4746, 1.2913}, {-0.7471, -0.6717, -0.5983}}},
};
// PHOENIX, log g 5.00 (claret2000_phoenix_proxima.extract.txt)
constexpr ClaretRows kClaretPhoenix[2] = {
    {2800, 5.00, {{0.1566, 0.2204, 0.5175}, {0.7762, 0.5188, 0.0434}, {0.2031, 0.5092, 0.7537}, {-0.1418, -0.2487, -0.3142}}},
    {3000, 5.00, {{0.3189, 0.3436, 0.6460}, {1.0466, 0.7622, 0.0835}, {-0.4768, -0.0480, 0.5018}, {0.0990, -0.0718, -0.2584}}},
};

// log10 of the surface gravity in cm/s^2 from the card's mass and radius (solar units)
inline double starLogG(int s) {
    const StarFacts& f = starFacts(s);
    const double R = f.radius * units::kSunRadius;
    return std::log10(units::kGMSun * f.mass / (R * R) * 100.0);
}

using LdCoeffs = std::array<std::array<double, 3>, 4>;   // [k][channel]: a1..a4 in r, g, b (channel 0 = red = R, 1 = green = V, 2 = blue = B)

// the star's coefficients: the bilinear mean of its grid corners (Proxima: Teff only, at log g 5.0)
inline LdCoeffs starLdCoeffs(int s) {
    const ClaretRows* c[4];
    double ft, fg;
    if (s == 2) {
        c[0] = &kClaretPhoenix[0]; c[1] = &kClaretPhoenix[1]; c[2] = c[0]; c[3] = c[1];
        ft = (starFacts(2).teff - 2800) / 200.0; fg = 0;
    } else {
        const int o = s == 0 ? 0 : 4;                    // rows: (T0, g0), (T0, g1), (T1, g0), (T1, g1)
        c[0] = &kClaretAtlas[o]; c[1] = &kClaretAtlas[o + 2]; c[2] = &kClaretAtlas[o + 1]; c[3] = &kClaretAtlas[o + 3];
        ft = (starFacts(s).teff - c[0]->teff) / (c[1]->teff - c[0]->teff);
        fg = (starLogG(s) - c[0]->logg) / (c[2]->logg - c[0]->logg);
    }
    LdCoeffs a{};
    for (int k = 0; k < 4; k++)
        for (int ch = 0; ch < 3; ch++) {
            const int band = 2 - ch;                         // B, V, R in the table; r, g, b in the picture
            a[k][ch] = (1 - ft) * (1 - fg) * c[0]->a[k][band] + ft * (1 - fg) * c[1]->a[k][band] + (1 - ft) * fg * c[2]->a[k][band] + ft * fg * c[3]->a[k][band];
        }
    return a;
}

// I(mu) / I(1) by law (6)
inline double claretProfile(const LdCoeffs& a, int ch, double mu) {
    mu = std::clamp(mu, 0.0, 1.0);
    const double r = std::sqrt(mu);
    return 1 - a[0][ch] * (1 - r) - a[1][ch] * (1 - mu) - a[2][ch] * (1 - mu * r) - a[3][ch] * (1 - mu * mu);
}
// the channel's disc mean 2 int_0^1 mu I(mu) / I(1) dmu = 1 - sum_k a_k k / (4 + k)
inline double claretDiscMean(const LdCoeffs& a, int ch) { return 1 - a[0][ch] / 5 - a[1][ch] * 2 / 6 - a[2][ch] * 3 / 7 - a[3][ch] * 4 / 8; }

// the drawn factor of channel ch at mu (times the star's linear colour): s_c I_c(mu) / I_c(1), s_c = m_min / m_c
inline double starLimb(int s, int ch, double mu) {
    const LdCoeffs a = starLdCoeffs(s);
    const double m = std::min(claretDiscMean(a, 0), std::min(claretDiscMean(a, 1), claretDiscMean(a, 2)));
    return m / claretDiscMean(a, ch) * claretProfile(a, ch, mu);
}

// the shader's uniform (kFragmentShader uStarLd[15]): per star 5 vec3 (rgb): a1, a2, a3, a4, then s_c
inline std::array<float, 45> starLdUniform() {
    std::array<float, 45> u{};
    for (int s = 0; s < 3; s++) {
        const LdCoeffs a = starLdCoeffs(s);
        const double m = std::min(claretDiscMean(a, 0), std::min(claretDiscMean(a, 1), claretDiscMean(a, 2)));
        for (int ch = 0; ch < 3; ch++) {
            for (int k = 0; k < 4; k++) u[static_cast<std::size_t>(15 * s + 3 * k + ch)] = static_cast<float>(a[k][ch]);
            u[static_cast<std::size_t>(15 * s + 12 + ch)] = static_cast<float>(m / claretDiscMean(a, ch));
        }
    }
    return u;
}

}  // namespace orbit::acen
