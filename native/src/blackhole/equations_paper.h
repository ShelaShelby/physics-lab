// 0.101.0: the "Equations paper" visual skin of the Black Hole Lab (DECISIONS.md 1 Dec 2026; PLAN_BLACKHOLE.md step 7).
// 0.101.1 (Option B, DECISIONS.md 1 Dec 2026): a clean warm paper background with no writing on it, the gas disc drawn as a black-ink engraving whose rings of
// equations orbit with the gas, and white-ink equations on the black shadow that turn with the horizon. The skin is a picture: the physics under it is unchanged.
//
// THE ATLAS (one RGBA8 texture, kPaperW x kPaperH, uploaded to kEqPaperSlot with mip levels; render/shaders.h kDiscLightPart's paper functions read it):
//   r: the disc's ink coverage at (u, v) = (phi / 2 pi, ln r / kPaperLnSpan). Rings of equations at ln r = (i + 1/2) kPaperRingLn, i = 0 .. kPaperRings - 1,
//      with fine orbital lines between them. The map (ln r, phi) is conformal to the disc's plane, so a glyph drawn with equal scales in ln r and phi keeps
//      its shape on the disc (it grows with r).
//   g: the horizon's white-ink coverage at (phi_H / 2 pi, theta_H / pi), lines of equations near the equator, empty polar caps.
//   b: the paper's grain, read per screen pixel (texelFetch), not filtered.
// The atlas is made by equations_atlas.cpp (the app and the eqpaper_tests only: Dear ImGui's imstb_truetype with the bundled fonts of assets/fonts).
//
// THE MOTION. Ring i turns rigidly at the circular-orbit angular velocity at its centre radius r_i, Omega_i = 1 / (r_i^(3/2) + a) (G = c = M = 1; Bardeen,
// Press & Teukolsky 1972, ApJ 178, 347 (BPT), (2.16), as gas.h and disc.h orbitOmega). The ink a pixel sees was emitted at the far time T - t, t the light's travel time from the crossing to the
// camera (the moving gas's own times: disc.h DiscTable::tValues, kerr_closed.h TIME AND AZIMUTH), so u = (phi - Omega_i T + Omega_i t) / 2 pi. A ring turns
// rigidly (not each radius at its own Omega) so its text stays readable: real shear would smear it within a few turns.
// The horizon turns at Omega_H = a / (2 r+): the frame dragging omega = 2 a r / Sigma^2 of James et al. 2015
// (A.2) (kerr.h) at r+, where Delta = 0, so Sigma^2 = (r+^2 + a^2)^2 and r+^2 + a^2 = 2 r+; r+ = 1 + (1 - a^2)^(1/2) is BPT (2.6) (kerr.h horizon).
// The white ink is laid on a sphere seen from the camera (an orthographic picture of the horizon, centred on the shadow): a real horizon's light paths are
// bent and its Boyer-Lindquist azimuth has no finite value there, so the skin does not claim to show where the rays end.
#pragma once

#include <cstdint>
#include <vector>

namespace blackhole {

struct EqPaperImage {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;   // RGBA8, w * h * 4 bytes, row 0 = v 0 (the disc: ln r = 0; the horizon: the north pole)
};

constexpr int kPaperW = 4096, kPaperH = 2048;
constexpr double kPaperLnSpan = 6.0;       // the disc's v: ln r / 6 (r from 1 to e^6 = 403 M)
constexpr double kPaperRingLn = 0.4;       // the rings' step in ln r
constexpr int kPaperRings = 15;            // 15 x 0.4 = 6.0
constexpr int kPaperRingSlots = 16;        // the shaders' uPapR[4]

// #F5F0E6 (the owner's paper) decoded by IEC 61966-2-1, linear light
void paperLinear(double out[3]);
// the paper at a screen pixel whose grain texel is g (0..255): kPaperLin x (0.985 + 0.03 g / 255)
void paperAt(int grain, double out[3]);

double keplerOmega(double r, double a);    // Omega = 1 / (r^(3/2) + a)
// 0.110.0: the gas's signed Omega for the disc's signed spin aDisc (lab.h discSpin): sgn(aDisc) / (r^(3/2) + aDisc), BPT (2.16) with the lower sign
// mirrored (as returning.cpp and the shaders' uDiscSgn). aDisc >= 0 gives keplerOmega.
double paperRingOmega(double r, double aDisc);
double horizonRadius(double a);            // r+ = 1 + (1 - a^2)^(1/2)
double horizonOmega(double a);             // Omega_H = a / (2 r+)
int paperRingOf(double r);                 // the ring whose band holds r (clamped to 0 .. kPaperRings - 1)
double paperRingRadius(int i);             // r_i = exp((i + 1/2) kPaperRingLn)

// The skin's numbers for the shaders (render/renderer2d.h LensSky papA, papC, papM, papR). a: the hole's spin (the horizon turns with it); aDisc: the disc's
// signed spin (0.110.0: the rings turn with the gas, against the hole's spin when the gas goes against it); T: the far time now (M); shadow: the sphere's centre
// from the hole's direction (rad: right, up) and its radius (rad); rows: the view's right, up and towards-the-camera axes on the hole's frame (z: the spin
// axis), rows[3 * k + i] = axis k's component i (blackhole_view.cpp viewRows).
struct PaperFrame {
    float A[4] = {0, 0, 0, 0};             // (Omega_H T mod 2 pi, a, the sphere's radius (rad), aDisc)
    float C[2] = {0, 0};                   // the sphere's centre (rad)
    float M[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // row-major: hole = M view
    float R[kPaperRingSlots] = {};         // ring i: Omega_i T mod 2 pi (Omega_i = paperRingOmega(r_i, aDisc))
};
PaperFrame paperFrame(double a, double aDisc, double T, double cx, double cy, double rad, const double rows[9]);

// The atlas read as the GPU reads it: mip levels by 2 x 2 means (the GPU's linear blit of even sizes), textureGrad's level from the larger footprint
// (Vulkan spec 16.6.1: rho = max(|d/dx|, |d/dy|) in texels, lambda = log2 rho), trilinear between levels, u periodic, v clamped.
struct PaperMips {
    std::vector<EqPaperImage> lv;
    void build(const EqPaperImage& img);
    double sample(int ch, double u, double v, double dudx, double dvdx, double dudy, double dvdy) const;   // 0..1
    int grain(int x, int y) const;         // texelFetch of b at (x mod w, y mod h), level 0
};

// The CPU twins of the shaders' paper functions (render/shaders.h kDiscLightPart):
//   paperHorizonUV: the horizon atlas's (u, v) for the pixel at offset (ox, oy) px (right, up) from the hole's direction, sphere centre (scx, scy) px and
//   radius sr px. paperDiscUV: the disc atlas's (u, v) for a crossing at r, azimuth phi, travel time t (< 0: none). paperFinal: the pixel's colour.
void paperHorizonUV(const PaperFrame& f, double ox, double oy, double scx, double scy, double sr, double& u, double& v);
// the horizon ink's weight: 1 on the sphere's face, 0 at its limb (n_z = sqrt(1 - q^2): 0 at 0.1, 1 from 0.43), where the writing would be drawn out into streaks
double paperHorizonFade(double ox, double oy, double scx, double scy, double sr);
void paperDiscUV(const PaperFrame& f, double r, double phi, double t, double& u, double& v);
// the disc ink's weight from its footprint (u, v steps a pixel): 1 up to mip level 3 (8 texels a pixel), 0 from level 5 (32), linear in the level between.
// Writing that small cannot be read: it fades into the paper instead of a grey smear (render/shaders.h papDisc)
double paperInkFade(double dudx, double dvdx, double dudy, double dvdy);
// paper: the paper here (paperAt); xpx: the pixel's distance outside the shadow's edge (px; < 0 inside); hInk: the horizon atlas's g; a: the disc's cover
// (1 - its transparency); dInk: the disc's ink (the crossings' r, cover-weighted, over a); discY: the disc's tone-mapped light's luminance (linear, 0..1)
void paperFinal(const double paper[3], double xpx, double hInk, double a, double dInk, double discY, double out[3]);

// ---- equations_atlas.cpp (the app and the eqpaper_tests only) ----
struct EqAtlasInfo { double ms = 0; int glyphs = 0; std::vector<std::uint32_t> missing; int discRings = 0, horizonLines = 0; };
EqPaperImage generateEquationsPaper(int w = kPaperW, int h = kPaperH, EqAtlasInfo* info = nullptr);
// lazily made once (thread-safe), kPaperW x kPaperH
const EqPaperImage& equationsPaper();
bool equationsPaperReady();
// 0.101.2: strict physical placement tags for unit tests (disc vs horizon equation sets)
std::vector<const char*> discEquationTags();
std::vector<const char*> horizonEquationTags();

}  // namespace blackhole
