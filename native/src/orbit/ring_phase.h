// 0.120.0: how the rings' brightness changes with the phase angle (the angle at the ring point between the Sun and the viewer). Until 0.119.0 every ring
// scattered evenly (an isotropic phase function). Shared by the processor's picture (ring_bands.cpp, saturn_profile.cpp, orbit_view.cpp's triangles) and the
// card (render/shaders.h kRingsPart: uSun, uSurgeA, uSurgeK).
//
// 1. The opposition surge of the main rings. Deau, Dones, Rodriguez, Charnoz & Brahic 2009 (arXiv:0902.0345, Planet. Space Sci.), Eq. (5), the
//    linear-exponential model I/F = Ib + Is alpha + Ip exp(-alpha / 2w), and Table 3's linear-exponential fits (w in degrees): Saturn's C ring
//    Ip 0.033, Ib 0.059, w 0.070; B ring 0.142, 0.502, 0.223; A ring 0.182, 0.409, 0.060; Uranus's rings 0.003, 0.044, 0.326
//    (extract native/data/planets/photometry/0902.0345_deau2009.extract.txt). The drawn light is the ring's light times
//    s(alpha) = 1 + (Ip / Ib) exp(-alpha / 2w): the peak over the background Ib. The fact sheet's albedo stays the brightness outside the peak.
//    Left out: the slope Is (it is fitted over the few degrees Earth sees and has no meaning far from opposition). The Cassini Division, the F ring and
//    Neptune's rings have no row: no surge. The fits are of whole rings seen from Earth and Cassini, used at every point of the ring alike.
// 2. Forward scattering by the dust of Jupiter's main ring. Hedman & Stark 2015 (arXiv:1508.00261, ApJ 811, 67), Eq. (1) and (3) and Table 7: Saturn's
//    G ring is fitted by three Henyey-Greenstein functions, g = 0.995, 0.665, 0.035 with weights 0.643, 0.176, 0.181 (extract
//    native/data/planets/rings_hedman_stark_2015.extract.txt). Hedman et al. 2023 (arXiv:2305.07190, Section 4.1, Figure 10) show that Jupiter's main ring
//    follows the G ring's trend at high phase angles, with comparable brightness ratios between high and low phase. The drawn light is the ring's light
//    times p3(theta) / p3(180 deg), theta = 180 deg - alpha the scattering angle, so the fact sheet's albedo is its brightness seen near opposition.
//    The fit covers scattering angles from 0.5 to 170 degrees (the paper's data); below 0.5 degrees theta is held at 0.5.
// Left out (said in the app): multiple scattering between the particles of the dense rings, the rings' colours (one tint), Neptune's dusty rings (no
// measured phase law saved), the phase law of Saturn's main rings away from opposition.
#pragma once

#include <algorithm>
#include <cmath>

#include "orbit/ring_draw.h"

namespace orbit::rings {

constexpr double kPi = 3.14159265358979323846;

// Deau et al. 2009, Table 3, linear-exponential fit
struct SurgeFit { double ip, ib, wDeg; };
constexpr SurgeFit kSurgeCRing{0.033, 0.059, 0.070};
constexpr SurgeFit kSurgeBRing{0.142, 0.502, 0.223};
constexpr SurgeFit kSurgeARing{0.182, 0.409, 0.060};
constexpr SurgeFit kSurgeUranus{0.003, 0.044, 0.326};
constexpr SurgeFit kNoSurge{0.0, 1.0, 1.0};

// Ip / Ib and 1 / (2w) in 1/rad: the card's uniforms
inline double surgeAmp(const SurgeFit& s) { return s.ip / s.ib; }
inline double surgeK(const SurgeFit& s) { return 1.0 / (2.0 * s.wDeg * kPi / 180.0); }
// the factor s(alpha) = 1 + (Ip / Ib) exp(-alpha / 2w), alpha in radians
inline double surge(const SurgeFit& s, double alpha) { return 1.0 + surgeAmp(s) * std::exp(-alpha * surgeK(s)); }

// Saturn's region k of saturn_profile.h saturnAlbedoRegions (0 C and D, 1 B, 2 Cassini Division, 3 A, 4 beyond: the F ring)
inline const SurgeFit& saturnRegionSurge(int k) {
    switch (k) { case 0: return kSurgeCRing; case 1: return kSurgeBRing; case 3: return kSurgeARing; default: return kNoSurge; }
}

// Hedman & Stark 2015, Eq. (1): p(g, theta) = (1 - g^2) / (4 pi (1 + g^2 - 2 g cos theta)^(3/2)), and Eq. (3) with Table 7's G-ring row
inline double henyeyGreenstein(double g, double cosTheta) { return (1 - g * g) / (4 * kPi * std::pow(1 + g * g - 2 * g * cosTheta, 1.5)); }
constexpr double kGRingG[3] = {0.995, 0.665, 0.035}, kGRingW[3] = {0.643, 0.176, 0.181};
constexpr double kGRingThetaMinDeg = 0.5;   // the smallest scattering angle of the paper's data
inline double gRingPhase(double thetaRad) {
    const double c = std::cos(std::max(thetaRad, kGRingThetaMinDeg * kPi / 180.0));
    double p = 0;
    for (int k = 0; k < 3; k++) p += kGRingW[k] * henyeyGreenstein(kGRingG[k], c);
    return p;
}
// the factor for a dusty ring: p3(180 deg - alpha) / p3(180 deg)
inline double dustyRingFactor(double alpha) { return gRingPhase(kPi - alpha) / gRingPhase(kPi); }

// how a giant's ring band (giant_rings.h) changes with phase: 0 even (Neptune), 1 Uranus's opposition surge, 2 Jupiter's dust
enum class RingPhaseLaw { Even = 0, UranusSurge = 1, JupiterDust = 2 };
inline double ringPhaseFactor(RingPhaseLaw law, double alpha) {
    switch (law) {
    case RingPhaseLaw::UranusSurge: return surge(kSurgeUranus, alpha);
    case RingPhaseLaw::JupiterDust: return dustyRingFactor(alpha);
    default: return 1.0;
    }
}

}  // namespace orbit::rings

namespace orbit {
// the phase angle at a ring point q (planet radii, screen frame): the angle between the direction to the Sun (f.sun) and the direction to the camera.
// The flat map: the camera is towards you, (0, 0, 1). The pinhole: the camera from the point is -(ux + zr qx, uy + zr qy, -(1 - zr qz)) (ring_draw.h ringMu's
// vector, whose z is the depth in front of the camera). 2 atan2(|s - v|, |s + v|) keeps the small angles near opposition in single precision (the card does the same).
inline double ringPhaseAngle(const RingFrame& f, const double q[3]) {
    double v[3] = {0, 0, 1};
    if (f.zr != 0) {
        const double F = f.r / f.zr, ux = (f.x - f.ppx) / F, uy = -(f.y - f.ppy) / F;
        v[0] = -(ux + f.zr * q[0]); v[1] = -(uy + f.zr * q[1]); v[2] = 1 - f.zr * q[2];
        const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        for (double& c : v) c /= n;
    }
    double d2 = 0, s2 = 0;
    for (int i = 0; i < 3; i++) { d2 += (f.sun[i] - v[i]) * (f.sun[i] - v[i]); s2 += (f.sun[i] + v[i]) * (f.sun[i] + v[i]); }
    return 2 * std::atan2(std::sqrt(d2), std::sqrt(s2));
}
}  // namespace orbit
