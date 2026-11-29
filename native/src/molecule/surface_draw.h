// 0.68.0: the Density surface's processor work (molecule_view.cpp's code of 0.67.0, moved here unchanged so the card's start-up check compares with the
// very code that draws on the processor): the vertices on the picture and their depths, the triangles far to near (molecule/depth_order.h), and the
// vertices' colours (lit from the viewer, two-sided, by the potential or plain). Header only.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "molecule/density.h"
#include "molecule/depth_order.h"
#include "render/renderer2d.h"
#include "render/shading.h"

namespace molecule {

// the potential's colours: red = negative, white = zero, blue = positive (t = V / range, -1..1). The ends are drawing choices.
// 0.98.1: a value that is not a finite number (the potential not computed there, NaN in the file) is drawn mid grey, kSurfacePotNone. Before, NaN went
// through std::clamp unchanged and made the vertex colour NaN. The GPU twin is potColour in kSurfaceCS (render/shaders.h).
constexpr float kSurfacePotNone = 0.5f;
inline render::Color surfacePotColour(double t) {
    if (!std::isfinite(t)) return {kSurfacePotNone, kSurfacePotNone, kSurfacePotNone, 1};
    t = std::clamp(t, -1.0, 1.0);
    const render::Color red{0.86f, 0.16f, 0.13f, 1}, blue{0.15f, 0.36f, 0.90f, 1}, white{0.97f, 0.97f, 0.97f, 1};
    const render::Color& e = t < 0 ? red : blue;
    const float a = static_cast<float>(std::fabs(t));
    return {white.r + (e.r - white.r) * a, white.g + (e.g - white.g) * a, white.b + (e.b - white.b) * a, 1};
}

struct SurfaceCpu {
    std::vector<float> sx, sy, sz, tz;                   // the vertices on the picture (points) and their depth; each triangle's depth (the sum of its three)
    std::vector<int> order;                              // the triangles far to near
    std::vector<std::uint32_t> key, key2;
    std::vector<int> tmp;
    std::vector<render::Color> vc;                       // the vertices' colours
};

// R: the camera's turn (rows); (px, py) its pan; (cx, cy) the picture's centre; s points per angstrom (the mesh is in angstrom)
inline void surfacePlace(const dens::Mesh& M, const double R[9], double px, double py, double cx, double cy, double s, SurfaceCpu& o) {
    const std::size_t nv = M.p.size() / 3, nt = M.tri.size() / 3;
    o.sx.resize(nv); o.sy.resize(nv); o.sz.resize(nv);
    for (std::size_t v = 0; v < nv; v++) {
        const double x = M.p[3 * v], y = M.p[3 * v + 1], z = M.p[3 * v + 2];
        o.sx[v] = static_cast<float>(cx + (R[0] * x + R[1] * y + R[2] * z + px) * s);
        o.sy[v] = static_cast<float>(cy - (R[3] * x + R[4] * y + R[5] * z + py) * s);
        o.sz[v] = static_cast<float>(R[6] * x + R[7] * y + R[8] * z);
    }
    o.tz.resize(nt);
    for (std::size_t t = 0; t < nt; t++) o.tz[t] = o.sz[std::size_t(M.tri[3 * t])] + o.sz[std::size_t(M.tri[3 * t + 1])] + o.sz[std::size_t(M.tri[3 * t + 2])];
    depthOrder(o.tz, o.order, o.key, o.key2, o.tmp);     // 0.66.0: a radix sort, equal depths by triangle number (molecule/depth_order.h)
}

// colours: Lambert's law in linear light, lit from the viewer, two-sided. 0.46.6 (outside review: CO2's two oxygens and water's two hydrogens came out in
// different colours): the light comes from the viewer, so two parts that are mirror images by symmetry are always lit the same. 0.98.0 (28 Nov review): the
// vertex's colour (potential or plain, sRGB) decoded, times d = |cos| of the angle between its normal and the line of sight, encoded (render/shading.h
// shadeEncoded): a face seen straight on has its own colour, one seen edge-on is black, none is brighter than its colour. Until 0.97 the colour was times
// 0.62 + 0.38 d plus a white highlight 0.15 d^24, in sRGB values (no source). The GPU twin is kSurfaceCS (render/shaders.h).
inline void surfaceColours(const dens::Mesh& M, const double R[9], bool pot, double potRange, render::Color plain, SurfaceCpu& o) {
    const std::size_t nv = M.p.size() / 3;
    o.vc.resize(nv);
    for (std::size_t v = 0; v < nv; v++) {
        const double nx = M.n[3 * v], ny = M.n[3 * v + 1], nz = M.n[3 * v + 2];
        const double vz = R[6] * nx + R[7] * ny + R[8] * nz;   // the normal's part along the line of sight (view space z: towards the viewer)
        const double d = std::min(std::fabs(vz), 1.0);          // (two-sided: the inner side is lit too)
        const render::Color base = pot ? surfacePotColour(M.value[v] / potRange) : plain;
        o.vc[v] = {static_cast<float>(render::shadeEncoded(base.r, d)), static_cast<float>(render::shadeEncoded(base.g, d)), static_cast<float>(render::shadeEncoded(base.b, d)), 1};
    }
}

// one triangle's opacity: its front (facing the viewer: < 0 with screen y down) or its back
inline float surfaceAlpha(const SurfaceCpu& o, int a, int b, int c, float aFront, float aBack) {
    const std::size_t A = std::size_t(a), B = std::size_t(b), C = std::size_t(c);
    const double ex = (o.sx[B] - o.sx[A]) * (o.sy[C] - o.sy[A]) - (o.sy[B] - o.sy[A]) * (o.sx[C] - o.sx[A]);   // screen y points down: < 0 means the triangle faces the viewer
    return ex < 0 ? aFront : aBack;
}

}  // namespace molecule
