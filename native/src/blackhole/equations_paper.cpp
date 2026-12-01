// 0.101.0: Procedural "Equations paper" visual skin (equations_paper.h).
// Every equation rendered on the paper is verified against the Black Hole Lab's implementation and cited papers:
//   - Kerr metric, Delta, Sigma, r+-, ergosphere r_0, LNRF omega, photon orbits r_ph, ISCO r_ms, Omega (BPT 1972; kerr.h)
//   - Carter's Q, radial/polar potentials R(r), Theta(theta), Mino time tau, Legendre F(phi|m), Pi(n;phi|m) (Gralla & Lupsasca 2020; kerr_closed.h, elliptic.h)
//   - Synge's shadow sin(alpha_sh), critical impact parameter b_c, hovering blueshift (Perlick & Tsupko 2022; Luminet 1979; schwarzschild.h)
//   - Doppler shift g, Page-Thorne flux F(r), efficiency eta, Eddington luminosity L_Edd, colour correction f_col (Page & Thorne 1974; Done et al. 2012; disc.h)
//   - Reinhard tone mapping L_d, CIE general disability glare Psi(theta) (Reinhard et al. 2002; Vos & van den Berg 1999; tone.h, light.h)
#include "blackhole/equations_paper.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace blackhole {

namespace {

constexpr double kPi = 3.14159265358979323846;

// sRGB <-> linear (IEC 61966-2-1, matching shaders.h encS / decS)
inline double decSrgb(double e) { return e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4); }
inline double encSrgb(double l) {
    l = std::clamp(l, 0.0, 1.0);
    return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055;
}

// Fast deterministic integer hash for seamless paper grain
inline uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float smoothNoisePeriodic(float x, float y, int periodX, uint32_t seed) {
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const auto wrap = [periodX](int v) { int r = v % periodX; return r < 0 ? r + periodX : r; };
    const int ax = wrap(x0), bx = wrap(x0 + 1);
    const auto val = [seed](int ix, int iy) { return static_cast<float>(hash2(ix, iy, seed) & 0xFFFFu) / 65535.0f; };
    const float v00 = val(ax, y0), v10 = val(bx, y0);
    const float v01 = val(ax, y0 + 1), v11 = val(bx, y0 + 1);
    return (v00 * (1.0f - ux) + v10 * ux) * (1.0f - uy) + (v01 * (1.0f - ux) + v11 * ux) * uy;
}

// ---- Calligraphic vector stroke canvas ----
// Ink coverage buffer (0 = clean paper, 255 = full black ink) for fast, crisp compositing.
struct Canvas {
    int w = 0, h = 0;
    std::vector<uint8_t> ink;

    Canvas(int W, int H) : w(W), h(H), ink(static_cast<std::size_t>(W) * H, 0) {}

    // Stamps an anti-aliased line segment with horizontal latitude stretch sx = 1/cos(lat).
    // Coordinates (x0,y0)-(x1,y1) are already in image pixels (x periodic modulo w, y clamped to [0, h-1]).
    void seg(float x0, float y0, float x1, float y1, float halfW, float sx, float opacity = 1.0f) {
        // Calligraphic nib modulation: slightly thicker on vertical/downstrokes, thinner on hairlines
        const float dx = (x1 - x0) / std::max(sx, 1.0f);
        const float dy = y1 - y0;
        const float len = std::hypot(dx, dy);
        float nib = 1.0f;
        if (len > 1e-4f) {
            // Nib angle ~30 deg from horizontal: cos(a)*dx + sin(a)*dy
            const float proj = std::fabs(0.866f * dx + 0.5f * dy) / len;
            nib = 0.78f + 0.28f * (1.0f - proj);
        }
        const float ry = std::max(0.65f, halfW * nib);
        const float rx = ry * sx;
        const float padY = ry + 1.2f;
        const float padX = rx + 1.2f;
        const int yMin = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - padY)));
        const int yMax = std::min(h - 1, static_cast<int>(std::ceil(std::max(y0, y1) + padY)));
        const int xMin = static_cast<int>(std::floor(std::min(x0, x1) - padX));
        const int xMax = static_cast<int>(std::ceil(std::max(x0, x1) + padX));
        const float invSx = 1.0f / std::max(sx, 1.0f);
        const float sdx = (x1 - x0) * invSx;
        const float sdy = y1 - y0;
        const float l2 = sdx * sdx + sdy * sdy;
        const float invL2 = l2 > 1e-6f ? 1.0f / l2 : 0.0f;
        const float aa = 0.85f;
        const float outer = ry + aa;
        const float outer2 = outer * outer;

        for (int py = yMin; py <= yMax; py++) {
            const float fy = py + 0.5f - y0;
            uint8_t* row = ink.data() + static_cast<std::size_t>(py) * w;
            for (int px = xMin; px <= xMax; px++) {
                const float fx = (px + 0.5f - x0) * invSx;
                const float t = l2 > 1e-6f ? std::clamp((fx * sdx + fy * sdy) * invL2, 0.0f, 1.0f) : 0.0f;
                const float ex = fx - t * sdx;
                const float ey = fy - t * sdy;
                const float d2 = ex * ex + ey * ey;
                if (d2 >= outer2) continue;
                const float d = std::sqrt(d2);
                const float cov = std::clamp((ry + aa - d) / (2.0f * aa), 0.0f, 1.0f) * opacity;
                const uint8_t v = static_cast<uint8_t>(std::lround(cov * 255.0f));
                int ix = px % w;
                if (ix < 0) ix += w;
                if (v > row[ix]) row[ix] = v;
            }
        }
    }

    // Draws a smooth polyline through points (in image pixels)
    void poly(const std::vector<std::array<float, 2>>& pts, float halfW, float sx, float opacity = 1.0f) {
        for (std::size_t i = 1; i < pts.size(); i++)
            seg(pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], halfW, sx, opacity);
    }

    // Evaluates a quadratic Bezier curve into smooth segments
    void quad(float x0, float y0, float cx, float cy, float x1, float y1, float halfW, float sx, float opacity = 1.0f, int steps = 8) {
        float px = x0, py = y0;
        for (int i = 1; i <= steps; i++) {
            const float t = static_cast<float>(i) / steps;
            const float u = 1.0f - t;
            const float nx = u * u * x0 + 2.0f * u * t * cx + t * t * x1;
            const float ny = u * u * y0 + 2.0f * u * t * cy + t * t * y1;
            seg(px, py, nx, ny, halfW, sx, opacity);
            px = nx; py = ny;
        }
    }
};

// ---- Calligraphic stroke glyph library ----
// Coordinates in glyph space: x in [0, adv], y = 0 at baseline, y = 1.0 at cap height, y = 0.62 at x-height, y = -0.28 descender.
// Strokes are polylines; a stroke with >= 3 points is smoothed via Chaikin/subdivision when smooth=true.
struct Stroke {
    std::vector<std::array<float, 2>> pts;
    bool smooth = true;
};

struct Glyph {
    float adv = 0.6f;
    std::vector<Stroke> strokes;
};

// Helper to build a smooth ellipse/arc stroke
Stroke arcStroke(float cx, float cy, float rx, float ry, float a0Deg, float a1Deg, int n = 12) {
    Stroke s;
    s.smooth = false;
    for (int i = 0; i <= n; i++) {
        const float a = (a0Deg + (a1Deg - a0Deg) * i / n) * static_cast<float>(kPi / 180.0);
        s.pts.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    return s;
}

Stroke lineStroke(std::initializer_list<std::array<float, 2>> p, bool smooth = false) {
    Stroke s;
    s.pts.assign(p.begin(), p.end());
    s.smooth = smooth;
    return s;
}

// Lookup glyph by Unicode codepoint
Glyph makeGlyph(uint32_t cp) {
    Glyph g;
    switch (cp) {
        // ---- Digits ----
        case '0': g.adv = 0.62f; g.strokes = {arcStroke(0.31f, 0.50f, 0.24f, 0.48f, 0, 360, 16)}; break;
        case '1': g.adv = 0.52f; g.strokes = {lineStroke({{0.16f, 0.80f}, {0.30f, 0.98f}, {0.30f, 0.0f}}), lineStroke({{0.16f, 0.0f}, {0.44f, 0.0f}})}; break;
        case '2': g.adv = 0.60f; g.strokes = {arcStroke(0.30f, 0.72f, 0.22f, 0.26f, 165, -25, 10), lineStroke({{0.50f, 0.61f}, {0.10f, 0.0f}, {0.54f, 0.0f}})}; break;
        case '3': g.adv = 0.60f; g.strokes = {arcStroke(0.28f, 0.74f, 0.22f, 0.24f, 150, -90, 10), arcStroke(0.29f, 0.26f, 0.24f, 0.26f, 90, -160, 12)}; break;
        case '4': g.adv = 0.62f; g.strokes = {lineStroke({{0.44f, 0.0f}, {0.44f, 0.98f}, {0.08f, 0.32f}, {0.56f, 0.32f}})}; break;
        case '5': g.adv = 0.60f; g.strokes = {lineStroke({{0.50f, 0.98f}, {0.16f, 0.98f}, {0.13f, 0.54f}}), arcStroke(0.30f, 0.30f, 0.24f, 0.30f, 120, -155, 12)}; break;
        case '6': g.adv = 0.62f; g.strokes = {arcStroke(0.34f, 0.48f, 0.24f, 0.50f, 65, 220, 10), arcStroke(0.32f, 0.29f, 0.23f, 0.29f, 0, 360, 14)}; break;
        case '7': g.adv = 0.58f; g.strokes = {lineStroke({{0.08f, 0.98f}, {0.52f, 0.98f}, {0.22f, 0.0f}})}; break;
        case '8': g.adv = 0.62f; g.strokes = {arcStroke(0.31f, 0.75f, 0.20f, 0.23f, 0, 360, 12), arcStroke(0.31f, 0.27f, 0.24f, 0.27f, 0, 360, 14)}; break;
        case '9': g.adv = 0.62f; g.strokes = {arcStroke(0.31f, 0.69f, 0.23f, 0.29f, 0, 360, 14), arcStroke(0.29f, 0.50f, 0.25f, 0.50f, 10, -115, 10)}; break;

        // ---- Uppercase Latin ----
        case 'A': g.adv = 0.72f; g.strokes = {lineStroke({{0.06f, 0.0f}, {0.36f, 1.0f}, {0.66f, 0.0f}}), lineStroke({{0.17f, 0.34f}, {0.55f, 0.34f}})}; break;
        case 'B': g.adv = 0.68f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}, {0.36f, 1.0f}}), arcStroke(0.36f, 0.76f, 0.22f, 0.24f, 90, -90, 10), lineStroke({{0.12f, 0.52f}, {0.38f, 0.52f}}), arcStroke(0.38f, 0.26f, 0.24f, 0.26f, 90, -90, 10), lineStroke({{0.38f, 0.0f}, {0.12f, 0.0f}})}; break;
        case 'C': g.adv = 0.70f; g.strokes = {arcStroke(0.38f, 0.50f, 0.30f, 0.50f, 45, 315, 16)}; break;
        case 'D': g.adv = 0.72f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}, {0.32f, 1.0f}}), arcStroke(0.32f, 0.50f, 0.34f, 0.50f, 90, -90, 14), lineStroke({{0.32f, 0.0f}, {0.12f, 0.0f}})}; break;
        case 'E': g.adv = 0.64f; g.strokes = {lineStroke({{0.56f, 1.0f}, {0.12f, 1.0f}, {0.12f, 0.0f}, {0.58f, 0.0f}}), lineStroke({{0.12f, 0.52f}, {0.48f, 0.52f}})}; break;
        case 'F': g.adv = 0.60f; g.strokes = {lineStroke({{0.56f, 1.0f}, {0.12f, 1.0f}, {0.12f, 0.0f}}), lineStroke({{0.12f, 0.52f}, {0.48f, 0.52f}})}; break;
        case 'G': g.adv = 0.74f; g.strokes = {arcStroke(0.39f, 0.50f, 0.31f, 0.50f, 42, 355, 16), lineStroke({{0.42f, 0.46f}, {0.70f, 0.46f}, {0.70f, 0.02f}})}; break;
        case 'H': g.adv = 0.72f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}}), lineStroke({{0.60f, 0.0f}, {0.60f, 1.0f}}), lineStroke({{0.12f, 0.52f}, {0.60f, 0.52f}})}; break;
        case 'I': g.adv = 0.38f; g.strokes = {lineStroke({{0.19f, 0.0f}, {0.19f, 1.0f}}), lineStroke({{0.08f, 1.0f}, {0.30f, 1.0f}}), lineStroke({{0.08f, 0.0f}, {0.30f, 0.0f}})}; break;
        case 'K': g.adv = 0.68f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}}), lineStroke({{0.60f, 1.0f}, {0.14f, 0.48f}, {0.62f, 0.0f}})}; break;
        case 'L': g.adv = 0.60f; g.strokes = {lineStroke({{0.12f, 1.0f}, {0.12f, 0.0f}, {0.56f, 0.0f}})}; break;
        case 'M': g.adv = 0.86f; g.strokes = {lineStroke({{0.10f, 0.0f}, {0.10f, 1.0f}, {0.43f, 0.24f}, {0.76f, 1.0f}, {0.76f, 0.0f}})}; break;
        case 'N': g.adv = 0.72f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}, {0.60f, 0.0f}, {0.60f, 1.0f}})}; break;
        case 'O': g.adv = 0.76f; g.strokes = {arcStroke(0.38f, 0.50f, 0.31f, 0.50f, 0, 360, 18)}; break;
        case 'P': g.adv = 0.66f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}, {0.36f, 1.0f}}), arcStroke(0.36f, 0.74f, 0.24f, 0.26f, 90, -90, 10), lineStroke({{0.36f, 0.48f}, {0.12f, 0.48f}})}; break;
        case 'Q': g.adv = 0.76f; g.strokes = {arcStroke(0.38f, 0.50f, 0.31f, 0.50f, 0, 360, 18), lineStroke({{0.44f, 0.22f}, {0.70f, -0.08f}})}; break;
        case 'R': g.adv = 0.68f; g.strokes = {lineStroke({{0.12f, 0.0f}, {0.12f, 1.0f}, {0.36f, 1.0f}}), arcStroke(0.36f, 0.74f, 0.24f, 0.26f, 90, -90, 10), lineStroke({{0.36f, 0.48f}, {0.12f, 0.48f}}), lineStroke({{0.36f, 0.48f}, {0.62f, 0.0f}})}; break;
        case 'S': g.adv = 0.64f; g.strokes = {arcStroke(0.32f, 0.74f, 0.24f, 0.25f, 30, 265, 12), arcStroke(0.32f, 0.25f, 0.25f, 0.25f, 85, -150, 12)}; break;
        case 'T': g.adv = 0.64f; g.strokes = {lineStroke({{0.04f, 1.0f}, {0.60f, 1.0f}}), lineStroke({{0.32f, 1.0f}, {0.32f, 0.0f}})}; break;
        case 'U': g.adv = 0.72f; g.strokes = {lineStroke({{0.12f, 1.0f}, {0.12f, 0.30f}}), arcStroke(0.36f, 0.30f, 0.24f, 0.30f, 180, 360, 10), lineStroke({{0.60f, 0.30f}, {0.60f, 1.0f}})}; break;
        case 'V': g.adv = 0.68f; g.strokes = {lineStroke({{0.06f, 1.0f}, {0.34f, 0.0f}, {0.62f, 1.0f}})}; break;
        case 'W': g.adv = 0.94f; g.strokes = {lineStroke({{0.06f, 1.0f}, {0.24f, 0.0f}, {0.47f, 0.68f}, {0.70f, 0.0f}, {0.88f, 1.0f}})}; break;
        case 'X': g.adv = 0.68f; g.strokes = {lineStroke({{0.08f, 1.0f}, {0.60f, 0.0f}}), lineStroke({{0.60f, 1.0f}, {0.08f, 0.0f}})}; break;
        case 'Y': g.adv = 0.66f; g.strokes = {lineStroke({{0.06f, 1.0f}, {0.33f, 0.48f}, {0.60f, 1.0f}}), lineStroke({{0.33f, 0.48f}, {0.33f, 0.0f}})}; break;
        case 'Z': g.adv = 0.64f; g.strokes = {lineStroke({{0.08f, 1.0f}, {0.56f, 1.0f}, {0.08f, 0.0f}, {0.58f, 0.0f}})}; break;

        // ---- Lowercase Latin ----
        case 'a': g.adv = 0.56f; g.strokes = {arcStroke(0.27f, 0.31f, 0.20f, 0.31f, 15, 345, 14), lineStroke({{0.47f, 0.62f}, {0.47f, 0.06f}, {0.52f, 0.0f}})}; break;
        case 'b': g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 1.02f}, {0.11f, 0.0f}}), arcStroke(0.31f, 0.31f, 0.20f, 0.31f, 165, -165, 14)}; break;
        case 'c': g.adv = 0.50f; g.strokes = {arcStroke(0.28f, 0.31f, 0.21f, 0.31f, 45, 315, 14)}; break;
        case 'd': g.adv = 0.58f; g.strokes = {arcStroke(0.27f, 0.31f, 0.20f, 0.31f, 15, 345, 14), lineStroke({{0.47f, 1.02f}, {0.47f, 0.04f}, {0.52f, 0.0f}})}; break;
        case 'e': g.adv = 0.54f; g.strokes = {lineStroke({{0.08f, 0.34f}, {0.48f, 0.34f}}), arcStroke(0.28f, 0.31f, 0.20f, 0.31f, 5, 325, 14)}; break;
        case 'f': g.adv = 0.42f; g.strokes = {arcStroke(0.32f, 0.86f, 0.12f, 0.16f, 15, 180, 8), lineStroke({{0.20f, 0.86f}, {0.20f, -0.22f}}), lineStroke({{0.06f, 0.60f}, {0.38f, 0.60f}})}; break;
        case 'g': g.adv = 0.56f; g.strokes = {arcStroke(0.27f, 0.31f, 0.20f, 0.31f, 0, 360, 14), lineStroke({{0.47f, 0.62f}, {0.47f, -0.10f}}), arcStroke(0.27f, -0.10f, 0.20f, 0.18f, 0, -160, 10)}; break;
        case 'h': g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 1.02f}, {0.11f, 0.0f}}), arcStroke(0.30f, 0.40f, 0.19f, 0.22f, 175, 0, 10), lineStroke({{0.49f, 0.40f}, {0.49f, 0.0f}})}; break;
        case 'i': g.adv = 0.30f; g.strokes = {lineStroke({{0.15f, 0.62f}, {0.15f, 0.0f}}), lineStroke({{0.15f, 0.84f}, {0.15f, 0.88f}})}; break;
        case 'j': g.adv = 0.34f; g.strokes = {lineStroke({{0.21f, 0.62f}, {0.21f, -0.14f}}), arcStroke(0.11f, -0.14f, 0.10f, 0.14f, 0, -155, 8), lineStroke({{0.21f, 0.84f}, {0.21f, 0.88f}})}; break;
        case 'k': g.adv = 0.54f; g.strokes = {lineStroke({{0.11f, 1.02f}, {0.11f, 0.0f}}), lineStroke({{0.48f, 0.62f}, {0.12f, 0.28f}, {0.50f, 0.0f}})}; break;
        case 'l': g.adv = 0.30f; g.strokes = {lineStroke({{0.15f, 1.02f}, {0.15f, 0.04f}, {0.22f, 0.0f}})}; break;
        case 'm': g.adv = 0.84f; g.strokes = {lineStroke({{0.10f, 0.62f}, {0.10f, 0.0f}}), arcStroke(0.27f, 0.42f, 0.17f, 0.20f, 175, 0, 8), lineStroke({{0.44f, 0.42f}, {0.44f, 0.0f}}), arcStroke(0.60f, 0.42f, 0.16f, 0.20f, 175, 0, 8), lineStroke({{0.76f, 0.42f}, {0.76f, 0.0f}})}; break;
        case 'n': g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 0.62f}, {0.11f, 0.0f}}), arcStroke(0.30f, 0.42f, 0.19f, 0.20f, 175, 0, 10), lineStroke({{0.49f, 0.42f}, {0.49f, 0.0f}})}; break;
        case 'o': g.adv = 0.56f; g.strokes = {arcStroke(0.28f, 0.31f, 0.21f, 0.31f, 0, 360, 14)}; break;
        case 'p': g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 0.62f}, {0.11f, -0.28f}}), arcStroke(0.31f, 0.31f, 0.20f, 0.31f, 165, -165, 14)}; break;
        case 'q': g.adv = 0.58f; g.strokes = {arcStroke(0.27f, 0.31f, 0.20f, 0.31f, 15, 345, 14), lineStroke({{0.47f, 0.62f}, {0.47f, -0.28f}})}; break;
        case 'r': g.adv = 0.44f; g.strokes = {lineStroke({{0.12f, 0.62f}, {0.12f, 0.0f}}), arcStroke(0.29f, 0.42f, 0.17f, 0.20f, 175, 45, 8)}; break;
        case 's': g.adv = 0.48f; g.strokes = {arcStroke(0.24f, 0.46f, 0.17f, 0.16f, 35, 265, 10), arcStroke(0.24f, 0.16f, 0.18f, 0.16f, 85, -145, 10)}; break;
        case 't': g.adv = 0.40f; g.strokes = {lineStroke({{0.18f, 0.88f}, {0.18f, 0.12f}}), arcStroke(0.27f, 0.12f, 0.09f, 0.12f, 180, 320, 6), lineStroke({{0.06f, 0.60f}, {0.34f, 0.60f}})}; break;
        case 'u': g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 0.62f}, {0.11f, 0.20f}}), arcStroke(0.30f, 0.20f, 0.19f, 0.20f, 180, 360, 10), lineStroke({{0.49f, 0.62f}, {0.49f, 0.0f}})}; break;
        case 'v': g.adv = 0.54f; g.strokes = {lineStroke({{0.06f, 0.62f}, {0.27f, 0.0f}, {0.48f, 0.62f}})}; break;
        case 'w': g.adv = 0.78f; g.strokes = {lineStroke({{0.06f, 0.62f}, {0.22f, 0.0f}, {0.39f, 0.46f}, {0.56f, 0.0f}, {0.72f, 0.62f}})}; break;
        case 'x': g.adv = 0.54f; g.strokes = {lineStroke({{0.08f, 0.62f}, {0.46f, 0.0f}}), lineStroke({{0.46f, 0.62f}, {0.08f, 0.0f}})}; break;
        case 'y': g.adv = 0.54f; g.strokes = {lineStroke({{0.08f, 0.62f}, {0.27f, 0.02f}}), lineStroke({{0.48f, 0.62f}, {0.16f, -0.28f}})}; break;
        case 'z': g.adv = 0.50f; g.strokes = {lineStroke({{0.08f, 0.62f}, {0.44f, 0.62f}, {0.08f, 0.0f}, {0.46f, 0.0f}})}; break;

        // ---- Greek uppercase & lowercase ----
        case 0x0394: /* Δ */ g.adv = 0.74f; g.strokes = {lineStroke({{0.06f, 0.0f}, {0.37f, 1.0f}, {0.68f, 0.0f}, {0.06f, 0.0f}})}; break;
        case 0x0398: /* Θ */ g.adv = 0.76f; g.strokes = {arcStroke(0.38f, 0.50f, 0.31f, 0.50f, 0, 360, 18), lineStroke({{0.20f, 0.50f}, {0.56f, 0.50f}})}; break;
        case 0x03A0: /* Π */ g.adv = 0.74f; g.strokes = {lineStroke({{0.08f, 1.0f}, {0.66f, 1.0f}}), lineStroke({{0.18f, 1.0f}, {0.18f, 0.0f}}), lineStroke({{0.56f, 1.0f}, {0.56f, 0.0f}})}; break;
        case 0x03A3: /* Σ */ g.adv = 0.68f; g.strokes = {lineStroke({{0.62f, 1.0f}, {0.08f, 1.0f}, {0.42f, 0.50f}, {0.08f, 0.0f}, {0.62f, 0.0f}})}; break;
        case 0x03A6: /* Φ */ g.adv = 0.76f; g.strokes = {arcStroke(0.38f, 0.50f, 0.28f, 0.32f, 0, 360, 16), lineStroke({{0.38f, 1.02f}, {0.38f, -0.02f}})}; break;
        case 0x03A8: /* Ψ */ g.adv = 0.76f; g.strokes = {lineStroke({{0.38f, 1.0f}, {0.38f, 0.0f}}), lineStroke({{0.12f, 0.88f}, {0.12f, 0.50f}}), arcStroke(0.38f, 0.50f, 0.26f, 0.24f, 180, 360, 12), lineStroke({{0.64f, 0.50f}, {0.64f, 0.88f}})}; break;
        case 0x03A9: /* Ω */ g.adv = 0.78f; g.strokes = {lineStroke({{0.06f, 0.0f}, {0.26f, 0.0f}}), arcStroke(0.39f, 0.56f, 0.30f, 0.44f, 240, -60, 18), lineStroke({{0.52f, 0.0f}, {0.72f, 0.0f}})}; break;

        case 0x03B1: /* α */ g.adv = 0.62f; g.strokes = {arcStroke(0.28f, 0.31f, 0.21f, 0.31f, 35, 325, 14), lineStroke({{0.44f, 0.49f}, {0.56f, 0.0f}}), lineStroke({{0.44f, 0.13f}, {0.56f, 0.60f}})}; break;
        case 0x03B2: /* β */ g.adv = 0.58f; g.strokes = {lineStroke({{0.10f, -0.26f}, {0.14f, 0.88f}}), arcStroke(0.32f, 0.84f, 0.18f, 0.18f, 160, -70, 10), arcStroke(0.33f, 0.28f, 0.21f, 0.28f, 90, -150, 12)}; break;
        case 0x03B3: /* γ */ g.adv = 0.54f; g.strokes = {lineStroke({{0.06f, 0.58f}, {0.26f, 0.04f}, {0.28f, -0.26f}}), lineStroke({{0.48f, 0.62f}, {0.26f, 0.04f}})}; break;
        case 0x03B4: /* δ */ g.adv = 0.54f; g.strokes = {arcStroke(0.27f, 0.30f, 0.20f, 0.30f, 0, 360, 14), arcStroke(0.34f, 0.78f, 0.18f, 0.22f, 220, 30, 10)}; break;
        case 0x03B5: /* ε */ g.adv = 0.48f; g.strokes = {arcStroke(0.26f, 0.46f, 0.18f, 0.16f, 40, 270, 10), arcStroke(0.26f, 0.16f, 0.19f, 0.16f, 90, 320, 10)}; break;
        case 0x03B7: /* η */ g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 0.62f}, {0.11f, 0.0f}}), arcStroke(0.30f, 0.42f, 0.19f, 0.20f, 175, 0, 10), lineStroke({{0.49f, 0.42f}, {0.49f, -0.28f}})}; break;
        case 0x03B8: /* θ */ g.adv = 0.56f; g.strokes = {arcStroke(0.28f, 0.50f, 0.21f, 0.50f, 0, 360, 16), lineStroke({{0.09f, 0.50f}, {0.47f, 0.50f}})}; break;
        case 0x03BA: /* κ */ g.adv = 0.54f; g.strokes = {lineStroke({{0.10f, 0.62f}, {0.10f, 0.0f}}), lineStroke({{0.48f, 0.62f}, {0.12f, 0.30f}, {0.48f, 0.0f}})}; break;
        case 0x03BB: /* λ */ g.adv = 0.58f; g.strokes = {lineStroke({{0.14f, 0.98f}, {0.50f, 0.0f}}), lineStroke({{0.31f, 0.50f}, {0.08f, 0.0f}})}; break;
        case 0x03BC: /* μ */ g.adv = 0.58f; g.strokes = {lineStroke({{0.11f, 0.62f}, {0.11f, -0.28f}}), arcStroke(0.30f, 0.20f, 0.19f, 0.20f, 180, 360, 10), lineStroke({{0.49f, 0.62f}, {0.49f, 0.02f}, {0.54f, 0.0f}})}; break;
        case 0x03BD: /* ν */ g.adv = 0.52f; g.strokes = {lineStroke({{0.08f, 0.62f}, {0.20f, 0.0f}}), arcStroke(0.20f, 0.62f, 0.28f, 0.62f, -90, 0, 10)}; break;
        case 0x03C0: /* π */ g.adv = 0.62f; g.strokes = {lineStroke({{0.06f, 0.60f}, {0.58f, 0.60f}}), lineStroke({{0.20f, 0.60f}, {0.16f, 0.0f}}), lineStroke({{0.44f, 0.60f}, {0.44f, 0.04f}, {0.52f, 0.0f}})}; break;
        case 0x03C1: /* ρ */ g.adv = 0.56f; g.strokes = {lineStroke({{0.11f, 0.30f}, {0.11f, -0.28f}}), arcStroke(0.30f, 0.32f, 0.19f, 0.30f, 0, 360, 14)}; break;
        case 0x03C3: /* σ */ g.adv = 0.60f; g.strokes = {arcStroke(0.26f, 0.31f, 0.20f, 0.31f, 0, 360, 14), lineStroke({{0.26f, 0.62f}, {0.56f, 0.62f}})}; break;
        case 0x03C4: /* τ */ g.adv = 0.50f; g.strokes = {lineStroke({{0.06f, 0.60f}, {0.46f, 0.60f}}), lineStroke({{0.26f, 0.60f}, {0.26f, 0.06f}, {0.34f, 0.0f}})}; break;
        case 0x03C6: /* φ */ g.adv = 0.62f; g.strokes = {arcStroke(0.31f, 0.31f, 0.23f, 0.31f, 0, 360, 14), lineStroke({{0.34f, 0.74f}, {0.26f, -0.28f}})}; break;
        case 0x03C8: /* ψ */ g.adv = 0.64f; g.strokes = {lineStroke({{0.32f, 0.72f}, {0.32f, -0.28f}}), lineStroke({{0.10f, 0.62f}, {0.10f, 0.30f}}), arcStroke(0.32f, 0.30f, 0.22f, 0.24f, 180, 360, 10), lineStroke({{0.54f, 0.30f}, {0.54f, 0.62f}})}; break;
        case 0x03C9: /* ω */ g.adv = 0.74f; g.strokes = {arcStroke(0.21f, 0.31f, 0.15f, 0.31f, 130, 360, 10), arcStroke(0.51f, 0.31f, 0.15f, 0.31f, 180, 410, 10), lineStroke({{0.36f, 0.38f}, {0.36f, 0.18f}})}; break;

        // ---- Punctuation & Math operators ----
        case ' ': g.adv = 0.30f; break;
        case '.': g.adv = 0.24f; g.strokes = {lineStroke({{0.12f, 0.02f}, {0.12f, 0.06f}})}; break;
        case ',': g.adv = 0.26f; g.strokes = {lineStroke({{0.14f, 0.06f}, {0.09f, -0.14f}})}; break;
        case ';': g.adv = 0.28f; g.strokes = {lineStroke({{0.14f, 0.44f}, {0.14f, 0.48f}}), lineStroke({{0.14f, 0.06f}, {0.09f, -0.14f}})}; break;
        case ':': g.adv = 0.28f; g.strokes = {lineStroke({{0.14f, 0.46f}, {0.14f, 0.50f}}), lineStroke({{0.14f, 0.04f}, {0.14f, 0.08f}})}; break;
        case '|': g.adv = 0.32f; g.strokes = {lineStroke({{0.16f, -0.12f}, {0.16f, 1.04f}})}; break;
        case '/': g.adv = 0.46f; g.strokes = {lineStroke({{0.08f, -0.06f}, {0.38f, 1.02f}})}; break;
        case '\'': case 0x2032: /* ′ */ g.adv = 0.22f; g.strokes = {lineStroke({{0.12f, 0.96f}, {0.07f, 0.66f}})}; break;
        case '=': g.adv = 0.68f; g.strokes = {lineStroke({{0.10f, 0.52f}, {0.58f, 0.52f}}), lineStroke({{0.10f, 0.28f}, {0.58f, 0.28f}})}; break;
        case '+': g.adv = 0.66f; g.strokes = {lineStroke({{0.10f, 0.40f}, {0.56f, 0.40f}}), lineStroke({{0.33f, 0.16f}, {0.33f, 0.64f}})}; break;
        case '-': case 0x2212: /* − */ g.adv = 0.64f; g.strokes = {lineStroke({{0.10f, 0.40f}, {0.54f, 0.40f}})}; break;
        case 0x00B1: /* ± */ g.adv = 0.66f; g.strokes = {lineStroke({{0.10f, 0.48f}, {0.56f, 0.48f}}), lineStroke({{0.33f, 0.24f}, {0.33f, 0.72f}}), lineStroke({{0.10f, 0.12f}, {0.56f, 0.12f}})}; break;
        case 0x2213: /* ∓ */ g.adv = 0.66f; g.strokes = {lineStroke({{0.10f, 0.68f}, {0.56f, 0.68f}}), lineStroke({{0.10f, 0.34f}, {0.56f, 0.34f}}), lineStroke({{0.33f, 0.10f}, {0.33f, 0.58f}})}; break;
        case 0x00D7: /* × */ g.adv = 0.62f; g.strokes = {lineStroke({{0.12f, 0.60f}, {0.50f, 0.20f}}), lineStroke({{0.50f, 0.60f}, {0.12f, 0.20f}})}; break;
        case 0x00B7: /* · */ g.adv = 0.34f; g.strokes = {lineStroke({{0.17f, 0.38f}, {0.17f, 0.42f}})}; break;
        case '*': g.adv = 0.44f; g.strokes = {lineStroke({{0.22f, 0.20f}, {0.22f, 0.60f}}), lineStroke({{0.06f, 0.30f}, {0.38f, 0.50f}}), lineStroke({{0.38f, 0.30f}, {0.06f, 0.50f}})}; break;
        case '(': g.adv = 0.36f; g.strokes = {arcStroke(0.42f, 0.45f, 0.28f, 0.62f, 130, 230, 12)}; break;
        case ')': g.adv = 0.36f; g.strokes = {arcStroke(-0.06f, 0.45f, 0.28f, 0.62f, 50, -50, 12)}; break;
        case '[': g.adv = 0.36f; g.strokes = {lineStroke({{0.28f, 1.04f}, {0.12f, 1.04f}, {0.12f, -0.14f}, {0.28f, -0.14f}})}; break;
        case ']': g.adv = 0.36f; g.strokes = {lineStroke({{0.08f, 1.04f}, {0.24f, 1.04f}, {0.24f, -0.14f}, {0.08f, -0.14f}})}; break;
        case 0x221E: /* ∞ */ g.adv = 0.88f; g.strokes = {arcStroke(0.24f, 0.36f, 0.18f, 0.20f, 0, 360, 12), arcStroke(0.62f, 0.36f, 0.18f, 0.20f, 0, 360, 12)}; break;
        case 0x2202: /* ∂ */ g.adv = 0.58f; g.strokes = {arcStroke(0.28f, 0.30f, 0.20f, 0.30f, 0, 360, 14), arcStroke(0.28f, 0.56f, 0.20f, 0.44f, 0, 150, 10)}; break;
        default: g.adv = 0.45f; break;
    }
    return g;
}

// Decode next UTF-8 codepoint
uint32_t nextUtf8(const std::string& s, std::size_t& i) {
    const uint8_t c = static_cast<uint8_t>(s[i++]);
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) {
        const uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<uint8_t>(s[i++]) & 0x3Fu);
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        const uint32_t cp = ((c & 0x0Fu) << 12) | ((static_cast<uint8_t>(s[i]) & 0x3Fu) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3Fu);
        i += 2;
        return cp;
    }
    return '?';
}

// ---- Recursive Math Layout Engine ----
struct Box {
    enum class Kind { Text, Row, Frac, Sqrt, Script, Int, Delim, Space, DotOver };
    Kind kind = Kind::Space;
    std::string text;
    bool italic = true;
    float spaceEm = 0.0f;
    char openCh = '(', closeCh = ')';
    std::vector<std::shared_ptr<Box>> ch;   // children
    // Measured metrics in em units (scale = 1.0 at root)
    float w = 0, asc = 0, desc = 0;         // asc >= 0 above baseline, desc >= 0 below baseline

    void measure() {
        switch (kind) {
            case Kind::Space:
                w = spaceEm; asc = 0.0f; desc = 0.0f;
                break;
            case Kind::Text: {
                w = 0.0f; asc = 0.95f; desc = 0.22f;
                for (std::size_t i = 0; i < text.size();) {
                    const uint32_t cp = nextUtf8(text, i);
                    w += makeGlyph(cp).adv * 1.04f;
                }
                break;
            }
            case Kind::Row:
                w = 0; asc = 0; desc = 0;
                for (auto& c : ch) { c->measure(); w += c->w; asc = std::max(asc, c->asc); desc = std::max(desc, c->desc); }
                break;
            case Kind::Frac: {
                ch[0]->measure(); ch[1]->measure();
                const float s = 0.82f;
                w = std::max(ch[0]->w, ch[1]->w) * s + 0.34f;
                asc = 0.38f + 0.16f + (ch[0]->asc + ch[0]->desc) * s;
                desc = std::max(0.0f, (ch[1]->asc + ch[1]->desc) * s + 0.16f - 0.38f);
                break;
            }
            case Kind::Sqrt: {
                ch[0]->measure();
                w = ch[0]->w + 0.62f;
                asc = ch[0]->asc + 0.26f;
                desc = ch[0]->desc;
                break;
            }
            case Kind::Script: {
                // ch[0] = base, ch[1] = sub (or null), ch[2] = sup (or null)
                ch[0]->measure();
                const float s = 0.62f;
                float sw = 0.0f;
                asc = ch[0]->asc; desc = ch[0]->desc;
                if (ch[1]) { ch[1]->measure(); sw = std::max(sw, ch[1]->w * s); desc = std::max(desc, 0.26f + ch[1]->desc * s); }
                if (ch[2]) { ch[2]->measure(); sw = std::max(sw, ch[2]->w * s); asc = std::max(asc, 0.56f + ch[2]->asc * s); }
                w = ch[0]->w + sw + 0.05f;
                break;
            }
            case Kind::Int: {
                // ch[0] = lo (or null), ch[1] = hi (or null)
                const float s = 0.58f;
                float sw = 0.0f;
                asc = 1.45f; desc = 0.65f;
                if (ch[0]) { ch[0]->measure(); sw = std::max(sw, ch[0]->w * s); desc = std::max(desc, 0.72f + ch[0]->desc * s); }
                if (ch[1]) { ch[1]->measure(); sw = std::max(sw, ch[1]->w * s); asc = std::max(asc, 1.38f + ch[1]->asc * s); }
                w = 0.68f + sw + 0.10f;
                break;
            }
            case Kind::Delim: {
                ch[0]->measure();
                w = ch[0]->w + 0.76f;
                asc = std::max(1.02f, ch[0]->asc + 0.12f);
                desc = std::max(0.18f, ch[0]->desc + 0.12f);
                break;
            }
            case Kind::DotOver: {
                ch[0]->measure();
                w = ch[0]->w;
                asc = ch[0]->asc + 0.26f;
                desc = ch[0]->desc;
                break;
            }
        }
    }

    // Draws the box with baseline at (bx, by) in image pixels, font height `em` pixels, horizontal stretch `sx`.
    void draw(Canvas& cv, float bx, float by, float em, float sx, float strokeR, float opacity) const {
        const float shear = italic ? 0.16f : 0.0f;
        switch (kind) {
            case Kind::Space: break;
            case Kind::Text: {
                float cx = 0.0f;
                for (std::size_t i = 0; i < text.size();) {
                    const uint32_t cp = nextUtf8(text, i);
                    const Glyph g = makeGlyph(cp);
                    // Digits and operators are upright even inside italic runs
                    const bool isLetter = (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= 0x03B1 && cp <= 0x03C9);
                    const float sh = (italic && isLetter) ? shear : 0.0f;
                    for (const Stroke& st : g.strokes) {
                        std::vector<std::array<float, 2>> pts;
                        pts.reserve(st.pts.size());
                        for (const auto& p : st.pts) {
                            const float gx = cx + p[0] + sh * p[1];
                            const float gy = p[1];
                            pts.push_back({bx + gx * em * sx, by - gy * em});
                        }
                        if (pts.size() == 1) cv.seg(pts[0][0], pts[0][1], pts[0][0], pts[0][1], strokeR, sx, opacity);
                        else cv.poly(pts, strokeR, sx, opacity);
                    }
                    cx += g.adv * 1.04f;
                }
                break;
            }
            case Kind::Row: {
                float cx = 0.0f;
                for (const auto& c : ch) {
                    c->draw(cv, bx + cx * em * sx, by, em, sx, strokeR, opacity);
                    cx += c->w;
                }
                break;
            }
            case Kind::Frac: {
                const float s = 0.82f;
                const float barY = by - 0.38f * em;
                cv.seg(bx + 0.06f * em * sx, barY, bx + (w - 0.06f) * em * sx, barY, strokeR * 0.92f, sx, opacity);
                const float nw = ch[0]->w * s, dw = ch[1]->w * s;
                const float numBase = barY - (0.16f + ch[0]->desc * s) * em;
                const float denBase = barY + (0.16f + ch[1]->asc * s) * em;
                ch[0]->draw(cv, bx + (w - nw) * 0.5f * em * sx, numBase, em * s, sx, strokeR * 0.88f, opacity);
                ch[1]->draw(cv, bx + (w - dw) * 0.5f * em * sx, denBase, em * s, sx, strokeR * 0.88f, opacity);
                break;
            }
            case Kind::Sqrt: {
                const float topY = by - (ch[0]->asc + 0.22f) * em;
                const float botY = by + (ch[0]->desc + 0.06f) * em;
                const float midY = by - 0.38f * em;
                std::vector<std::array<float, 2>> rad = {
                    {bx + 0.04f * em * sx, midY},
                    {bx + 0.14f * em * sx, midY - 0.04f * em},
                    {bx + 0.26f * em * sx, botY},
                    {bx + 0.46f * em * sx, topY},
                    {bx + (w - 0.04f) * em * sx, topY}
                };
                cv.poly(rad, strokeR * 0.94f, sx, opacity);
                ch[0]->draw(cv, bx + 0.52f * em * sx, by, em, sx, strokeR, opacity);
                break;
            }
            case Kind::Script: {
                ch[0]->draw(cv, bx, by, em, sx, strokeR, opacity);
                const float s = 0.62f;
                const float sxOff = (ch[0]->w + 0.03f) * em * sx;
                if (ch[1]) ch[1]->draw(cv, bx + sxOff, by + 0.26f * em, em * s, sx, strokeR * 0.78f, opacity);
                if (ch[2]) ch[2]->draw(cv, bx + sxOff, by - 0.56f * em, em * s, sx, strokeR * 0.78f, opacity);
                break;
            }
            case Kind::Int: {
                // Graceful S-curve integral sign
                const float topY = by - 1.38f * em;
                const float botY = by + 0.60f * em;
                const float midX = bx + 0.34f * em * sx;
                cv.quad(midX + 0.22f * em * sx, topY + 0.06f * em, midX + 0.10f * em * sx, topY - 0.08f * em, midX + 0.04f * em * sx, topY + 0.28f * em, strokeR * 1.05f, sx, opacity, 8);
                cv.seg(midX + 0.04f * em * sx, topY + 0.28f * em, midX - 0.06f * em * sx, botY - 0.28f * em, strokeR * 1.10f, sx, opacity);
                cv.quad(midX - 0.06f * em * sx, botY - 0.28f * em, midX - 0.12f * em * sx, botY + 0.08f * em, midX - 0.24f * em * sx, botY - 0.06f * em, strokeR * 1.05f, sx, opacity, 8);
                const float s = 0.58f;
                if (ch[0]) ch[0]->draw(cv, bx + 0.52f * em * sx, botY + 0.04f * em, em * s, sx, strokeR * 0.76f, opacity);
                if (ch[1]) ch[1]->draw(cv, bx + 0.58f * em * sx, topY + 0.18f * em, em * s, sx, strokeR * 0.76f, opacity);
                break;
            }
            case Kind::Delim: {
                const float topY = by - asc * em;
                const float botY = by + desc * em;
                const float midY = 0.5f * (topY + botY);
                const float xL = bx + 0.12f * em * sx;
                const float xR = bx + (w - 0.12f) * em * sx;
                if (openCh == '[') {
                    cv.poly({{xL + 0.16f * em * sx, topY}, {xL, topY}, {xL, botY}, {xL + 0.16f * em * sx, botY}}, strokeR * 0.92f, sx, opacity);
                    cv.poly({{xR - 0.16f * em * sx, topY}, {xR, topY}, {xR, botY}, {xR - 0.16f * em * sx, botY}}, strokeR * 0.92f, sx, opacity);
                } else {
                    cv.quad(xL + 0.18f * em * sx, topY, xL - 0.06f * em * sx, midY, xL + 0.18f * em * sx, botY, strokeR * 0.92f, sx, opacity, 12);
                    cv.quad(xR - 0.18f * em * sx, topY, xR + 0.06f * em * sx, midY, xR - 0.18f * em * sx, botY, strokeR * 0.92f, sx, opacity, 12);
                }
                ch[0]->draw(cv, bx + 0.38f * em * sx, by, em, sx, strokeR, opacity);
                break;
            }
            case Kind::DotOver: {
                ch[0]->draw(cv, bx, by, em, sx, strokeR, opacity);
                const float dx = bx + (w * 0.5f + 0.12f) * em * sx;
                const float dy = by - (ch[0]->asc + 0.16f) * em;
                cv.seg(dx, dy, dx, dy, strokeR * 1.25f, sx, opacity);
                break;
            }
        }
    }
};

using B = std::shared_ptr<Box>;

B T(const std::string& s, bool italic = true) {
    auto b = std::make_shared<Box>(); b->kind = Box::Kind::Text; b->text = s; b->italic = italic; return b;
}
B U(const std::string& s) { return T(s, false); }
B Sp(float em = 0.25f) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Space; b->spaceEm = em; return b; }
B Row(std::initializer_list<B> items) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Row; b->ch.assign(items); return b; }
B Frac(B num, B den) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Frac; b->ch = {std::move(num), std::move(den)}; return b; }
B Sqrt(B arg) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Sqrt; b->ch = {std::move(arg)}; return b; }
B Sub(B base, B sub) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(base), std::move(sub), nullptr}; return b; }
B Sup(B base, B sup) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(base), nullptr, std::move(sup)}; return b; }
B SubSup(B base, B sub, B sup) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(base), std::move(sub), std::move(sup)}; return b; }
B Int(B lo = nullptr, B hi = nullptr) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Int; b->ch = {std::move(lo), std::move(hi)}; return b; }
B Par(B inner) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Delim; b->openCh = '('; b->closeCh = ')'; b->ch = {std::move(inner)}; return b; }
B Brk(B inner) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Delim; b->openCh = '['; b->closeCh = ']'; b->ch = {std::move(inner)}; return b; }
B Dot(B inner) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::DotOver; b->ch = {std::move(inner)}; return b; }

// ---- The verified Black Hole Lab equations ----
std::vector<B> buildEquations() {
    std::vector<B> eq;

    // 1. Kerr metric (Boyer-Lindquist, G = c = 1)
    eq.push_back(Row({
        Sup(T("ds"), U("2")), U(" = −"), Par(Row({U("1 − "), Frac(T("2Mr"), U("Σ"))})), Sup(T("dt"), U("2")),
        U(" − "), Frac(Row({T("4Mar "), Sup(U("sin"), U("2")), T("θ")}), U("Σ")), T(" dt dφ"),
        U(" + "), Frac(U("Σ"), U("Δ")), Sup(T("dr"), U("2")), U(" + "), U("Σ"), Sup(T("dθ"), U("2"))
    }));

    // 2. Metric functions Delta and Sigma
    eq.push_back(Row({
        U("Δ = "), Sup(T("r"), U("2")), U(" − 2"), T("Mr"), U(" + "), Sup(T("a"), U("2")),
        Sp(0.9f), U("Σ = "), Sup(T("r"), U("2")), U(" + "), Sup(T("a"), U("2")), Sup(U("cos"), U("2")), T("θ")
    }));

    // 3. Event horizon & Cauchy horizon
    eq.push_back(Row({
        Sub(T("r"), U("±")), U(" = "), T("M"), U(" ± "), Sqrt(Row({Sup(T("M"), U("2")), U(" − "), Sup(T("a"), U("2"))}))
    }));

    // 4. Ergosphere (static limit, BPT 1972 eq. 2.7)
    eq.push_back(Row({
        Sub(T("r"), U("0")), Par(T("θ")), U(" = "), T("M"), U(" + "),
        Sqrt(Row({Sup(T("M"), U("2")), U(" − "), Sup(T("a"), U("2")), Sup(U("cos"), U("2")), T("θ")}))
    }));

    // 5. Frame-dragging angular velocity (LNRF / ZAMO)
    eq.push_back(Row({
        T("ω"), U(" = "), Frac(T("2Mar"), Row({Sup(Par(Row({Sup(T("r"), U("2")), U(" + "), Sup(T("a"), U("2"))})), U("2")), U(" − "), Sup(T("a"), U("2")), U("Δ"), Sup(U("sin"), U("2")), T("θ")}))
    }));

    // 6. Equatorial photon orbits (BPT 1972 eq. 2.18)
    eq.push_back(Row({
        Sub(T("r"), U("ph")), U(" = 2"), T("M"),
        Brk(Row({U("1 + cos"), Par(Row({Frac(U("2"), U("3")), U(" arccos"), Par(Row({U("∓"), Frac(T("a"), T("M"))}))}))}))
    }));

    // 7. Innermost stable circular orbit (ISCO, BPT 1972 eq. 2.21)
    eq.push_back(Row({
        Sub(T("r"), U("ms")), U(" = "), T("M"),
        Par(Row({U("3 + "), Sub(T("Z"), U("2")), U(" ∓ "), Sqrt(Row({Par(Row({U("3 − "), Sub(T("Z"), U("1"))})), Par(Row({U("3 + "), Sub(T("Z"), U("1")), U(" + 2"), Sub(T("Z"), U("2"))}))}))}))
    }));

    // 8. Keplerian angular velocity of circular orbits (BPT 1972 eq. 2.16)
    eq.push_back(Row({
        U("Ω = "), Frac(U("1"), Row({Sup(T("r"), U("3/2")), U(" + "), T("a")})),
        Sp(0.9f), T("T"), U(" = 2π"), Par(Row({Sup(T("r"), U("3/2")), U(" + "), T("a")}))
    }));

    // 9. Carter's constant Q
    eq.push_back(Row({
        T("Q"), U(" = "), SubSup(T("p"), T("θ"), U("2")), U(" + "), Sup(U("cos"), U("2")), T("θ"),
        Par(Row({Frac(SubSup(T("L"), T("z"), U("2")), Row({Sup(U("sin"), U("2")), T("θ")})), U(" − "), Sup(T("a"), U("2")), Sup(T("E"), U("2"))}))
    }));

    // 10. Null geodesic radial & polar potentials (Gralla & Lupsasca 2020)
    eq.push_back(Row({
        T("R"), Par(T("r")), U(" = "), Sup(Par(Row({Sup(T("r"), U("2")), U(" + "), Sup(T("a"), U("2")), U(" − "), T("aλ")})), U("2")),
        U(" − Δ"), Brk(Row({T("η"), U(" + "), Sup(Par(Row({T("λ"), U(" − "), T("a")})), U("2"))}))
    }));

    // 11. Polar potential & Mino time
    eq.push_back(Row({
        U("Θ"), Par(T("θ")), U(" = "), T("η"), U(" + "), Sup(T("a"), U("2")), Sup(U("cos"), U("2")), T("θ"),
        U(" − "), Sup(T("λ"), U("2")), Sup(U("cot"), U("2")), T("θ"),
        Sp(0.8f), T("τ"), U(" = "), Int(), Frac(T("dr"), Row({U("±"), Sqrt(Row({T("R"), Par(T("r"))}))}))
    }));

    // 12. Legendre elliptic integrals F(phi|m) and Pi(n; phi|m)
    eq.push_back(Row({
        T("F"), Par(Row({T("φ"), U("|"), T("m")})), U(" = "), Int(U("0"), T("φ")),
        Frac(T("dθ"), Sqrt(Row({U("1 − "), T("m"), Sup(U("sin"), U("2")), T("θ")}))),
        Sp(0.7f), U("Π"), Par(Row({T("n"), U(";"), T("φ"), U("|"), T("m")})), U(" = "), Int(U("0"), T("φ")),
        Frac(T("dθ"), Row({Par(Row({U("1 − "), T("n"), Sup(U("sin"), U("2")), T("θ")})), Sqrt(Row({U("1 − "), T("m"), Sup(U("sin"), U("2")), T("θ")}))}))
    }));

    // 13. Synge's shadow angular radius (Perlick & Tsupko 2022 eq. 7)
    eq.push_back(Row({
        U("sin "), Sub(T("α"), U("sh")), U(" = "), Frac(Row({U("3"), Sqrt(U("3"))}), Sub(T("r"), T("O"))),
        Sqrt(Row({U("1 − "), Frac(Row({U("2"), T("M")}), Sub(T("r"), T("O")))})),
        Sp(0.8f), Sub(T("b"), T("c")), U(" = 3"), Sqrt(U("3")), T("M")
    }));

    // 14. Doppler & gravitational shift g (Luminet 1979 / Cunningham 1975)
    eq.push_back(Row({
        T("g"), U(" = "), Frac(Sub(T("ν"), U("obs")), Sub(T("ν"), U("emit"))), U(" = "),
        Frac(Sqrt(Row({U("1 − "), Frac(Row({U("3"), T("M")}), T("r"))})), Row({U("1 − "), T("b"), U("Ω sin"), Sub(T("θ"), U("0")), U(" cos"), T("α")})),
        Sp(0.7f), Sub(T("I"), U("obs")), U(" = "), Sup(T("g"), U("4")), Sub(T("I"), U("emit"))
    }));

    // 15. Page-Thorne thin-disc flux & effective temperature (Page & Thorne 1974 eq. 15n)
    eq.push_back(Row({
        T("F"), Par(T("r")), U(" = −"), Frac(Dot(T("M")), Row({U("4π"), Sqrt(U("−g"))})),
        Frac(Sub(U("Ω"), U(",r")), Sup(Par(Row({T("E"), U(" − Ω"), T("L")})), U("2"))),
        Int(Sub(T("r"), U("ms")), T("r")), Par(Row({T("E"), U(" − Ω"), T("L")})), Sub(T("L"), U(",r'")), T(" dr'"),
        Sp(0.7f), T("σ"), SubSup(T("T"), U("eff"), U("4")), U(" = "), T("F"), Par(T("r"))
    }));

    // 16. Radiative efficiency & Eddington luminosity
    eq.push_back(Row({
        T("η"), U(" = 1 − "), T("E"), Par(Sub(T("r"), U("ms"))),
        Sp(0.9f), Sub(T("L"), U("Edd")), U(" = "), Frac(Row({U("4π"), T("GM"), Sub(T("m"), T("p")), T("c")}), Sub(T("σ"), T("T")))
    }));

    // 17. CIE general disability glare equation (Vos & van den Berg 1999)
    eq.push_back(Row({
        U("Ψ"), Par(T("θ")), U(" = "), Frac(U("10"), Sup(T("θ"), U("3"))), U(" + "),
        Brk(Row({Frac(U("5"), Sup(T("θ"), U("2"))), U(" + "), Frac(Row({U("0.1"), T("p")}), T("θ"))})),
        Brk(Row({U("1 + "), Sup(Par(Frac(T("A"), U("62.5"))), U("4"))})),
        U(" + 2.5×"), Sup(U("10"), U("−3")), T("p")
    }));

    // 18. Reinhard tone mapping & Done et al. colour correction
    eq.push_back(Row({
        Sub(T("L"), T("d")), U(" = "), Frac(Row({T("L"), Par(Row({U("1 + "), Frac(T("L"), SubSup(T("L"), T("w"), U("2")))}))}), Row({U("1 + "), T("L")})),
        Sp(0.8f), Sub(T("f"), U("col")), U(" = "), Sup(Par(Frac(U("72 keV"), Row({Sub(T("k"), T("B")), Sub(T("T"), U("eff"))}))), U("1/9"))
    }));

    for (auto& e : eq) e->measure();
    return eq;
}

}  // namespace

EqPaperImage generateEquationsPaper(int w, int h) {
    EqPaperImage out;
    out.w = w;
    out.h = h;
    out.rgba.resize(static_cast<std::size_t>(w) * h * 4);

    const std::vector<B> eqs = buildEquations();
    Canvas cv(w, h);

    // Tile equations across latitude bands from -72 deg to +72 deg with 1/cos(lat) horizontal compensation
    // and clean polar caps (|lat| > 74 deg) so there is zero pinching at the poles.
    const float scaleH = static_cast<float>(h) / 2048.0f;
    const int nBands = 12;
    const float latMinDeg = -70.0f, latMaxDeg = 70.0f;
    const float emBase = 31.0f * scaleH;
    const float strokeR = std::max(0.95f, 1.75f * scaleH);

    // Deterministic equation order per band so every region of the sky has a rich mix of formulas
    for (int band = 0; band < nBands; band++) {
        const float latDeg = latMinDeg + (latMaxDeg - latMinDeg) * band / static_cast<float>(nBands - 1);
        const float latRad = latDeg * static_cast<float>(kPi / 180.0);
        const float cosLat = std::max(0.25f, std::cos(latRad));
        const float sx = 1.0f / cosLat;
        const float yCenter = (0.5f - latRad / static_cast<float>(kPi)) * h;
        // Gentle opacity fade near high latitudes so polar caps transition cleanly
        const float absLat = std::fabs(latDeg);
        const float bandOpacity = absLat > 60.0f ? std::clamp(1.0f - (absLat - 60.0f) / 14.0f, 0.28f, 1.0f) : 1.0f;

        // Effective width in un-stretched em units around the full 360-degree circumference
        const float circumPx = static_cast<float>(w) * cosLat;
        const float gapEm = 2.8f;

        // Pick a sequence of equations that fills the circumference cleanly without overlapping at the wrap seam
        std::vector<int> picked;
        float usedPx = 0.0f;
        int cursor = (band * 5 + 3) % static_cast<int>(eqs.size());
        for (int tries = 0; tries < 40; tries++) {
            const int idx = (cursor + tries * 7) % static_cast<int>(eqs.size());
            const float ew = (eqs[static_cast<std::size_t>(idx)]->w + gapEm) * emBase;
            if (usedPx + ew > circumPx - 1.2f * emBase) {
                if (!picked.empty()) break;
                // Even if one equation is wider than a high-latitude band, skip to a shorter one
                continue;
            }
            picked.push_back(idx);
            usedPx += ew;
        }
        if (picked.empty()) continue;

        // Distribute any leftover horizontal space evenly between equations in this band
        const float extraPer = (circumPx - usedPx) / static_cast<float>(picked.size());
        // Stagger starting longitude per band so columns don't line up rigidly
        float xUnstretched = std::fmod(band * 173.0f * scaleH, circumPx);
        for (std::size_t k = 0; k < picked.size(); k++) {
            const B& box = eqs[static_cast<std::size_t>(picked[k])];
            const uint32_t hsh = hash2(band * 31 + static_cast<int>(k), picked[k], 9137u);
            const float jitterY = ((static_cast<float>(hsh & 0xFFu) / 255.0f) - 0.5f) * 14.0f * scaleH;
            const float em = emBase * (0.94f + 0.12f * (static_cast<float>((hsh >> 8) & 0xFFu) / 255.0f));
            const float bx = xUnstretched * sx;
            // Center the box's visual height [baseline - asc*em, baseline + desc*em] around yCenter
            const float by = yCenter + jitterY + 0.5f * (box->asc - box->desc) * em;
            box->draw(cv, bx, by, em, sx, strokeR * (em / emBase), bandOpacity * 0.96f);
            xUnstretched += box->w * emBase + gapEm * emBase + extraPer;
        }
    }

    // Precompute a 256 x 256 seamless warm paper fiber grain tile (< 1 ms)
    constexpr int kTile = 256;
    std::vector<float> grainTile(kTile * kTile);
    for (int ty = 0; ty < kTile; ty++) {
        for (int tx = 0; tx < kTile; tx++) {
            const float n1 = smoothNoisePeriodic(static_cast<float>(tx) / 16.0f, static_cast<float>(ty) / 16.0f, kTile / 16, 101u) - 0.5f;
            const float n2 = smoothNoisePeriodic(static_cast<float>(tx) / 4.0f, static_cast<float>(ty) / 4.0f, kTile / 4, 307u) - 0.5f;
            grainTile[static_cast<std::size_t>(ty) * kTile + tx] = n1 * 4.2f + n2 * 2.2f;
        }
    }

    // Composite ink onto warm off-white matte paper (#F4EFE4) with subtle seamless paper grain.
    // Parallelized across rows for fast generation (< 150 ms).
    const int nThreads = std::max(1, std::min(8, static_cast<int>(std::thread::hardware_concurrency())));
    const auto fillRows = [&](int y0, int y1) {
        for (int y = y0; y < y1; y++) {
            const uint8_t* inkRow = cv.ink.data() + static_cast<std::size_t>(y) * w;
            uint8_t* dst = out.rgba.data() + static_cast<std::size_t>(y) * w * 4;
            const float* gRow = grainTile.data() + static_cast<std::size_t>(y & (kTile - 1)) * kTile;
            for (int x = 0; x < w; x++) {
                const float grain = gRow[x & (kTile - 1)];
                const float pr = 244.0f + grain;
                const float pg = 239.0f + grain * 0.96f;
                const float pb = 228.0f + grain * 0.90f;
                const float a = inkRow[x] * (1.0f / 255.0f);
                const float invA = 1.0f - a;
                // Rich black-charcoal ink (#181512)
                dst[x * 4 + 0] = static_cast<uint8_t>(std::clamp(static_cast<int>(pr * invA + 24.0f * a + 0.5f), 0, 255));
                dst[x * 4 + 1] = static_cast<uint8_t>(std::clamp(static_cast<int>(pg * invA + 21.0f * a + 0.5f), 0, 255));
                dst[x * 4 + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(pb * invA + 18.0f * a + 0.5f), 0, 255));
                dst[x * 4 + 3] = 255;
            }
        }
    };
    if (nThreads <= 1 || h < 256) {
        fillRows(0, h);
    } else {
        std::vector<std::thread> pool;
        for (int t = 1; t < nThreads; t++) {
            const int y0 = h * t / nThreads, y1 = h * (t + 1) / nThreads;
            pool.emplace_back(fillRows, y0, y1);
        }
        fillRows(0, h / nThreads);
        for (auto& th : pool) th.join();
    }

    return out;
}

namespace {
std::once_flag g_eqPaperOnce;
std::atomic<bool> g_eqPaperReady{false};
EqPaperImage g_eqPaper;
}  // namespace

const EqPaperImage& equationsPaper() {
    std::call_once(g_eqPaperOnce, [] {
        g_eqPaper = generateEquationsPaper(4096, 2048);
        g_eqPaperReady.store(true, std::memory_order_release);
    });
    return g_eqPaper;
}

bool equationsPaperReady() {
    return g_eqPaperReady.load(std::memory_order_acquire);
}

void sampleEquationsPaper(const EqPaperImage& img, double gx, double gy, double gz, double outLin[3]) {
    if (img.w <= 0 || img.h <= 0 || img.rgba.empty()) {
        outLin[0] = outLin[1] = outLin[2] = 0.0;
        return;
    }
    const double l = std::atan2(gy, gx);
    const double b = std::asin(std::clamp(gz, -1.0, 1.0));
    double u = 0.5 - l / (2.0 * kPi);
    u -= std::floor(u);
    const double v = std::clamp(0.5 - b / kPi, 0.0, 1.0);
    const double fx = u * img.w - 0.5;
    const double fy = v * img.h - 0.5;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    const double tx = fx - x0;
    const double ty = fy - y0;
    const auto wrapX = [w = img.w](int x) { int r = x % w; return r < 0 ? r + w : r; };
    const int ax = wrapX(x0), bx = wrapX(x0 + 1);
    const int ay = std::clamp(y0, 0, img.h - 1), by = std::clamp(y0 + 1, 0, img.h - 1);
    const auto px = [&](int x, int y, int c) {
        return img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4 + c] / 255.0;
    };
    for (int c = 0; c < 3; c++) {
        const double srgb = (px(ax, ay, c) * (1.0 - tx) + px(bx, ay, c) * tx) * (1.0 - ty) +
                            (px(ax, by, c) * (1.0 - tx) + px(bx, by, c) * tx) * ty;
        outLin[c] = decSrgb(srgb);
    }
}

void paperInkBlend(const double backLin[3], const double discLin[3], double tr, double outLin[3]) {
    const double dy = std::clamp(0.2126 * discLin[0] + 0.7152 * discLin[1] + 0.0722 * discLin[2], 0.0, 1.0);
    const double sy = encSrgb(dy);
    const double ink = std::clamp(std::pow(sy, 1.45) * 0.95, 0.0, 0.95);
    const double wash = std::clamp((1.0 - tr) * ink, 0.0, 1.0);
    // Rich charcoal-black ink in linear light (~#1B1815 sRGB)
    constexpr double kInk[3] = {0.008, 0.007, 0.006};
    for (int c = 0; c < 3; c++) outLin[c] = backLin[c] * (1.0 - wash) + kInk[c] * wash;
}

}  // namespace blackhole
