// 0.64.0: a ring system's picture on the screen, shared by the Orbit Lab's drawing (orbit_view.cpp), the rings' card program (render: kRingsFS, the same
// geometry per pixel) and its start-up check and tests (orbit/ring_check.h): the ring plane on the screen, the planet's shadow function, the drawn bands
// and the processor's triangles (the exact reference the card is checked against and the fallback where the card cannot draw them).
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace orbit {

// the fewest angular steps of the processor's rings (straight chords). 0.99.3: the card measures each pixel's radius exactly (a circle), so the processor
// takes more steps where a band is large on the screen (ringSegments): a chord's sagitta, r (1 - cos(pi / n)), is then at most 0.05 pixel. 128 steps
// for every band until 0.99.2 (the card followed the same chords). The start-up check's reference (orbit/ring_check.cpp ringPictureCpu) takes 0.002
// pixel: there a pixel centre between a chord and its arc changes band, and 0.05 pixel changed 1.2 % of one view's pixels by more than 8 levels.
constexpr int kRingSegments = 128;
constexpr int kRingSegmentsMax = 4096;

// One ring system on the screen for one frame. Screen frame: right, up, towards you; positions in points (x right, y down, as the renderer's).
struct RingFrame {
    double x = 0, y = 0, r = 1;                          // the planet's middle and its equatorial radius on the screen
    double e1[3] = {1, 0, 0}, e2[3] = {0, 1, 0};         // the ring plane's two axes (unit vectors, screen frame)
    bool hasK = false;                                   // K: the screen frame to the planet's own frame (orbit_view.cpp SpinCtx), the pole axis divided by sz
    double K[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    double sz = 1;                                       // polar / equatorial radius (shapes.h polarRatio; z is divided by it to make the ball of radius 1)
    double Lb[3] = {0, 0, 1};                            // the direction to the Sun in that frame, and its square length
    double LL = 1;
    // 0.75.0: the 3D view's pinhole camera (orbit/camera.h). A ring point q (planet radii, screen frame) is at depth Z = Zc (1 - zr qz) for Zc the
    // middle's distance in front of the camera and zr = (radius, m) / Zc, so it is on the screen at pp + ((x, y) - pp + r (qx, -qy)) / (1 - zr qz); nearer
    // than the near plane (1 - zr qz < wn = near / Zc) it is not drawn. zr = 0: the flat map of 0.74.0 (2D, and the tests' old views).
    double ppx = 0, ppy = 0, zr = 0, wn = 0;
    // 0.75.1: each ring point's own slant. The pole (unit, screen frame) and the Sun's elevation: mu0 = |sin| of it, and whether the face you see is the one the
    // Sun lights (the same for every point: the camera is on one side of the plane, the Sun far away). ringMu(f, q) is the point's mu.
    double pole[3] = {0, 0, 1}, mu0 = 0.5;
    bool sunlit = true;
    double sun[3] = {0, 0, 1};                           // 0.120.0: the unit direction to the Sun (screen frame) for the phase angle (ring_phase.h ringPhaseAngle)
};
constexpr double kRingMuMin = 0.004;                      // the smallest slant drawn (edge-on: opaque, no width); the card's shader has the same number
// 0.75.1: the sine of the angle between the line of sight to a ring point q (planet radii, in the ring plane, screen frame) and the ring plane:
// mu = |n . (P - C)| / |P - C| for the pole n, the camera C and the point P. In 3D (the pinhole) the camera is at one height h over the plane, so mu = h / |P - C|
// = h / sqrt(h^2 + D^2) for D the distance along the plane from the camera's foot; worked out in the units of the middle's distance Zc (zr = radius / Zc), the vector
// from the camera to P is (ux + zr qx, uy + zr qy, 1 - zr qz) for (ux, uy) the middle's place on the screen over the focal length, and its dot product with the pole,
// (px ux + py uy - pz) + zr (n . q), loses the last term in the plane. In 2D (the flat map) the slant is |pz| at every point, as before.
inline double ringHeight(const RingFrame& f) {              // signed: n . (the middle - the camera) / Zc (3D); the pole's z (2D, the map's sign)
    if (f.zr == 0) return -f.pole[2];
    const double F = f.r / f.zr, ux = (f.x - f.ppx) / F, uy = -(f.y - f.ppy) / F;
    return f.pole[0] * ux + f.pole[1] * uy - f.pole[2];
}
inline double ringMu(const RingFrame& f, const double q[3]) {
    double mu;
    if (f.zr == 0) mu = std::fabs(f.pole[2]);
    else {
        const double F = f.r / f.zr, ux = (f.x - f.ppx) / F, uy = -(f.y - f.ppy) / F;
        const double vx = ux + f.zr * q[0], vy = uy + f.zr * q[1], vz = 1 - f.zr * q[2];
        mu = std::fabs(ringHeight(f)) / std::sqrt(vx * vx + vy * vy + vz * vz);
    }
    return std::max(mu, kRingMuMin);
}
// the camera is on the pole's side of the plane (it sees the face the pole points from): in 3D, n . (the camera - the middle) > 0
inline bool ringCameraOnPoleSide(const RingFrame& f) { return ringHeight(f) <= 0; }
// a ring point q on the screen; false: nearer than the near plane (or behind the camera)
inline bool ringOnScreen(const RingFrame& f, const double q[3], double& X, double& Y) {
    const double w = 1 - f.zr * q[2];
    if (f.zr != 0 && !(w >= f.wn)) return false;
    if (f.zr == 0) { X = f.x + f.r * q[0]; Y = f.y - f.r * q[1]; return true; }
    X = f.ppx + (f.x - f.ppx + f.r * q[0]) / w; Y = f.ppy + (f.y - f.ppy - f.r * q[1]) / w;
    return true;
}
// 0.75.1: the ring point a pixel's line of sight meets (the inverse of ringOnScreen, as the card's ringAt does it): p = (px, py) in points; q in planet radii, in
// the ring plane; false when the line is parallel to the plane or the point is nearer than the near plane
inline bool ringPointAtPixel(const RingFrame& f, double px, double py, double q[3]) {
    const double u = (px - f.ppx) / f.r, v = -(py - f.ppy) / f.r, cu = (f.x - f.ppx) / f.r, cv = -(f.y - f.ppy) / f.r;
    const double m00 = f.e1[0] + u * f.zr * f.e1[2], m01 = f.e2[0] + u * f.zr * f.e2[2], m10 = f.e1[1] + v * f.zr * f.e1[2], m11 = f.e2[1] + v * f.zr * f.e2[2];
    const double det = m00 * m11 - m01 * m10;
    if (std::fabs(det) < 1e-6) return false;
    const double A = ((u - cu) * m11 - m01 * (v - cv)) / det, B = (m00 * (v - cv) - (u - cu) * m10) / det;
    for (int k = 0; k < 3; k++) q[k] = A * f.e1[k] + B * f.e2[k];
    return !(f.zr != 0 && !(1 - f.zr * q[2] >= f.wn));
}
// 0.99.3: the plane that splits the rings into the half drawn before the ball (back) and the half drawn after it (front): g(q) = n . q - c, front where
// g > 0. In 3D it is the polar plane of the ellipsoid from the camera: the plane through the outline the camera sees (the tangent points). A ring point
// on the camera's side of it is never hidden by the ball; one beyond it is hidden exactly where the ball is drawn over it. In the frame M where the
// body is a ball of radius 1 (M q = (K0 . q, K1 . q, K2 . q / sz)), with O the camera: M q . M O = 1, so n = M^T M O, c = 1. O = (-cu, -cv, 1 / zr), planet
// radii from the middle (cu, cv: the middle's place over r from the principal point). The flat map (zr = 0, the camera at infinity along +z): the plane
// through the middle conjugate to the line of sight, n = M^T M z, c = 0 (for a ring point of a ball with sy = 1 that is q . z = 0, the rule before 0.99.3,
// which took each 1/128 step whole by its middle's z).
inline void ringSplitPlane(const RingFrame& f, double n[3], double& c) {
    double O[3];
    if (f.zr == 0) { O[0] = 0; O[1] = 0; O[2] = 1; c = 0; }
    else { O[0] = -(f.x - f.ppx) / f.r; O[1] = (f.y - f.ppy) / f.r; O[2] = 1 / f.zr; c = 1; }
    if (!f.hasK) { for (int k = 0; k < 3; k++) n[k] = O[k]; return; }
    double w[3];
    for (int i = 0; i < 3; i++) w[i] = f.K[3 * i] * O[0] + f.K[3 * i + 1] * O[1] + f.K[3 * i + 2] * O[2];
    w[2] /= f.sz * f.sz;                                 // M^T M O: the third row is divided by sz twice
    for (int k = 0; k < 3; k++) n[k] = f.K[k] * w[0] + f.K[3 + k] * w[1] + f.K[6 + k] * w[2];
}
inline bool ringFront(const RingFrame& f, const double q[3]) {
    double n[3], c;
    ringSplitPlane(f, n, c);
    return n[0] * q[0] + n[1] * q[1] + n[2] * q[2] > c;
}

// 0.99.3: the steps for a band whose outer edge is a planet radii: doubled from kRingSegments until the chord's sagitta is at most sagPx pixel. In 3D the
// nearest part of the circle is drawn 1 / w times larger (w = 1 - zr qz, at least the near plane's wn, and taken as at least 0.05: nearer parts are cut).
inline int ringSegments(const RingFrame& f, double a, double sagPx = 0.05) {
    double rpx = f.r * a;
    if (f.zr != 0) rpx /= std::max(1 - f.zr * a * std::hypot(f.e1[2], f.e2[2]), std::max(f.wn, 0.05));
    int n = kRingSegments;
    while (n < kRingSegmentsMax && rpx * (1 - std::cos(3.14159265358979323846 / n)) > sagPx) n *= 2;
    return n;
}
// a drawn band: inner and outer edge in planet radii (a narrow ring widened to a pixel), its opacity (coverage folded in) and its light (0.98.0: orbit/ring_light.h; was k, light / opacity)
// 0.75.1: a band of Saturn's profile (i0 >= 0) has no fixed opacity and light: they are the means over its measurements i0 .. i0 + n - 1 at each point's own slant
// (orbit/saturn_profile.h saturnGroupMeans), times cover (the share of the drawn width that is the band's own); alpha and k are then the values at the middle's slant.
// 0.75.2: a band of Jupiter's, Uranus's or Neptune's rings (giant_rings.h; tauBand) has its optical depth tau and albedo here and, like Saturn's, takes each point's own slant (ringBandValue).
struct RingBand { double a0 = 0, a1 = 0; float alpha = 0, light = 0; int i0 = -1, n = 0; double cover = 1; bool tauBand = false; double tau = 0, albedo = 0; int phaseLaw = 0; };   // 0.120.0: phaseLaw, ring_phase.h RingPhaseLaw (the other giants' bands)

// The ring plane and the Sun for a pole (px, py, pz on the screen, not necessarily unit), the Sun's direction (Lx, Ly, Lz: right, up, towards you).
// K: nullptr without a spin model (the Sun's direction is then used as it is).
inline RingFrame ringFrame(double x, double y, double r, double px, double py, double pz, const float* K, double sz, double Lx, double Ly, double Lz) {
    RingFrame f;
    f.x = x; f.y = y; f.r = r;
    const double pn = std::sqrt(px * px + py * py + pz * pz); px /= pn; py /= pn; pz /= pn;
    double e1x = py, e1y = -px, e1z = 0; { const double n = std::hypot(e1x, e1y); if (n < 1e-6) { e1x = 1; e1y = 0; } else { e1x /= n; e1y /= n; } }
    f.e1[0] = e1x; f.e1[1] = e1y; f.e1[2] = e1z;
    f.e2[0] = py * e1z - pz * e1y; f.e2[1] = pz * e1x - px * e1z; f.e2[2] = px * e1y - py * e1x;   // P x E1
    f.pole[0] = px; f.pole[1] = py; f.pole[2] = pz;
    f.hasK = K != nullptr; f.sz = K ? sz : 1.0;
    if (K) for (int i = 0; i < 9; i++) f.K[i] = K[i];
    double Lb[3];
    if (!K) { Lb[0] = Lx; Lb[1] = Ly; Lb[2] = Lz; }
    else { for (int i = 0; i < 3; i++) Lb[i] = f.K[3 * i] * Lx + f.K[3 * i + 1] * Ly + f.K[3 * i + 2] * Lz; Lb[2] /= f.sz; }
    for (int i = 0; i < 3; i++) f.Lb[i] = Lb[i];
    f.LL = Lb[0] * Lb[0] + Lb[1] * Lb[1] + Lb[2] * Lb[2];
    { const double ln = std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz); if (ln > 0) { f.sun[0] = Lx / ln; f.sun[1] = Ly / ln; f.sun[2] = Lz / ln; } }
    return f;
}

// 0.46.7: the shadow test as a smooth function, negative in the planet's shadow: (closest approach of the ray to the Sun to the body's middle)^2 - 1, in
// the frame where the body is a ball of radius 1. On the rings (all outside the ball) the ray's half away from the Sun never comes within 1 of the middle,
// so its value stays positive there. q: a point of the ring plane in planet radii (screen frame).
inline double ringShadowF(const RingFrame& f, double qx, double qy, double qz) {
    double qb[3];
    if (!f.hasK) { qb[0] = qx; qb[1] = qy; qb[2] = qz; }
    else { for (int i = 0; i < 3; i++) qb[i] = f.K[3 * i] * qx + f.K[3 * i + 1] * qy + f.K[3 * i + 2] * qz; qb[2] /= f.sz; }
    const double t = -(qb[0] * f.Lb[0] + qb[1] * f.Lb[1] + qb[2] * f.Lb[2]) / f.LL;
    const double dx = qb[0] + t * f.Lb[0], dy = qb[1] + t * f.Lb[1], dz = qb[2] + t * f.Lb[2], v = dx * dx + dy * dy + dz * dz - 1;
    return t <= 0 ? std::max(v, 1e-3) : v;
}

// The processor's triangles of one band, the half away from you (back) or the half towards you: ringSegments angular steps (chords) of up to 8 radial
// steps (so the shadow's edge is smooth); a step the shadow's edge crosses is cut into 4 x 4 smaller quads, each triangle cut along F = 0 (linear between
// its corners): the lit part and the shadowed part. tri(x0, y0, x1, y1, x2, y2, lit) gets each triangle. W, H: the picture (a part of a band wholly beyond
// one side of it is not made). 0.64.0: a run of radial steps the shadow's edge does not cross, on one side of it, is ONE quad (the steps lie on the same two
// straight lines from the middle, so their union is that quad: the same pixels as 0.63.1's separate steps).
template <class Tri>
void ringTriangles(const RingFrame& f, const RingBand& b, bool back, double W, double H, Tri&& tri, double sagPx = 0.05) {
    constexpr double pi = 3.14159265358979323846;
    const double drawPx = (b.a1 - b.a0) * f.r;
    const int nr = std::max(1, std::min(8, static_cast<int>(drawPx / 6)));
    // 0.75.0: a corner keeps its place on the ring plane (q, planet radii) and its shadow function; the cuts (along F = 0, then at the near plane) are made
    // there, in 3D, and only then put on the screen (ringOnScreen): with the pinhole a straight edge in space is a straight edge on the screen
    struct RP { double q[3]; double F; };
    const auto at = [&](double rr, double tt, double& X, double& Y, double& F, RP& p) {   // a point of the ring: screen position (in front or not), shadow function, place
        const double ct = std::cos(tt), st = std::sin(tt);
        p.q[0] = rr * (ct * f.e1[0] + st * f.e2[0]); p.q[1] = rr * (ct * f.e1[1] + st * f.e2[1]); p.q[2] = rr * (ct * f.e1[2] + st * f.e2[2]);
        F = p.F = ringShadowF(f, p.q[0], p.q[1], p.q[2]);
        if (!ringOnScreen(f, p.q, X, Y)) { X = std::nan(""); Y = X; }
    };
    const auto mix = [](const RP& a, const RP& b, double u) { RP m; for (int k = 0; k < 3; k++) m.q[k] = a.q[k] + u * (b.q[k] - a.q[k]); m.F = a.F + u * (b.F - a.F); return m; };
    double sn[3], sc;
    ringSplitPlane(f, sn, sc);
    const auto side = [&](const RP& p) { const double g = sn[0] * p.q[0] + sn[1] * p.q[1] + sn[2] * p.q[2] - sc; return back ? -g : g; };   // >= 0: this half's side
    bool whole = true;                                    // (set per step: all its corners on this half's side, no cut needed)
    const auto emit = [&](const RP* P0, int n0, bool lit) {   // a convex polygon: cut at the split plane (0.99.3) and at the near plane (in 3D), then a fan of triangles on the screen
        RP P[10]; int n = 0;
        if (whole) { for (int k = 0; k < n0; k++) P[n++] = P0[k]; }
        else for (int k = 0; k < n0 && n < 9; k++) {   // (the split plane is flat in the ring plane: the cut is exact, linear between corners)
            const RP& a = P0[k]; const RP& b = P0[(k + 1) % n0];
            const double ga = side(a), gb = side(b);
            if (ga >= 0) P[n++] = a;
            if ((ga >= 0) != (gb >= 0)) P[n++] = mix(a, b, ga / (ga - gb));
        }
        if (n < 3) return;
        RP c[12]; int m = 0;
        if (f.zr == 0) { for (int k = 0; k < n; k++) c[m++] = P[k]; }
        else for (int k = 0; k < n && m < 11; k++) {
            const RP& a = P[k]; const RP& b = P[(k + 1) % n];
            const double wa = 1 - f.zr * a.q[2] - f.wn, wb = 1 - f.zr * b.q[2] - f.wn;
            if (wa >= 0) c[m++] = a;
            if ((wa >= 0) != (wb >= 0)) { RP e = mix(a, b, wa / (wa - wb)); e.q[2] = (1 - f.wn) / f.zr; c[m++] = e; }
        }
        if (m < 3) return;
        double X[12], Y[12];
        for (int k = 0; k < m; k++) if (!ringOnScreen(f, c[k].q, X[k], Y[k])) { const double w = 1 - f.zr * c[k].q[2], s = 1 / std::max(w, f.wn);
            X[k] = f.ppx + (f.x - f.ppx + f.r * c[k].q[0]) * s; Y[k] = f.ppy + (f.y - f.ppy - f.r * c[k].q[1]) * s; }   // (a cut corner exactly at the plane)
        for (int k = 1; k + 1 < m; k++) tri(X[0], Y[0], X[k], Y[k], X[k + 1], Y[k + 1], lit, c[0].q, c[k].q, c[k + 1].q);   // (0.75.1: with each corner's place on the ring plane)
    };
    const auto splitTri = [&](const RP* P) {             // a triangle cut along F = 0 (linear between its corners, in the ring plane)
        RP L[4], S[4]; int nl = 0, ns = 0;
        for (int a = 0; a < 3; a++) {
            const int b2 = (a + 1) % 3;
            if (P[a].F >= 0) L[nl++] = P[a]; else S[ns++] = P[a];
            if ((P[a].F >= 0) != (P[b2].F >= 0)) { const RP e = mix(P[a], P[b2], P[a].F / (P[a].F - P[b2].F)); L[nl++] = e; S[ns++] = e; }
        }
        if (nl >= 3) emit(L, nl, true);
        if (ns >= 3) emit(S, ns, false);
    };
    double fe[2][9], xe[2][9], ye[2][9];
    RP pe[2][9];
    // 0.99.6: the steps are chosen per block of 1/kRingSegments of the circle, by the same sagitta rule (ringSegments) with that block's own nearest
    // depth. 0.99.3 took the nearest point of the whole circle for every block: in a close view (the fly-by) every band got 4096 steps, also where it is
    // far and small, and the processor's path drew about 30 times the triangles it needs. A block's steps are a subset of the finest grid (nseg), so a
    // block that holds the nearest point has exactly the steps it had before.
    const int nseg = ringSegments(f, b.a1, sagPx);
    const int nblk = std::min(nseg, kRingSegments), per = nseg / nblk;
    const double bz = b.a1 * std::hypot(f.e1[2], f.e2[2]);    // |d q_z / d theta| at most this on the outer edge
    for (int blk = 0; blk < nblk; blk++) {
    int stride = 1;                                       // fine steps per drawn step in this block
    if (per > 1 && f.zr != 0) {
        const double ta = 2 * pi * blk / nblk, tb = 2 * pi * (blk + 1) / nblk;
        const double za = b.a1 * (std::cos(ta) * f.e1[2] + std::sin(ta) * f.e2[2]), zb = b.a1 * (std::cos(tb) * f.e1[2] + std::sin(tb) * f.e2[2]);
        const double wlo = std::min(1 - f.zr * za, 1 - f.zr * zb) - std::fabs(f.zr) * bz * (pi / nblk);   // a lower bound of w over the block
        const double rpx = f.r * b.a1 / std::max(wlo, std::max(f.wn, 0.05));
        int n = nblk;
        while (n < nseg && rpx * (1 - std::cos(pi / n)) > sagPx) n *= 2;
        stride = nseg / n;
    }
    for (int i = blk * per; i < (blk + 1) * per; i += stride) {
        const double t0 = 2 * pi * i / nseg, t1 = 2 * pi * (i + stride) / nseg;
        for (int j = 0; j <= nr; j++) {
            const double rj = b.a0 + (b.a1 - b.a0) * j / nr;
            at(rj, t0, xe[0][j], ye[0][j], fe[0][j], pe[0][j]);
            at(rj, t1, xe[1][j], ye[1][j], fe[1][j], pe[1][j]);
        }
        {   // 0.99.3: this half's part of the step, by the split plane at its four corners (the step's chord quad is convex, the plane flat: its corners bound it)
            int on = 0;
            for (int e = 0; e < 2; e++) for (int j = 0; j <= nr; j += nr) on += side(pe[e][j]) >= 0;
            if (on == 0) continue;
            whole = on == 4;
        }
        {   // the whole step beyond one side of the picture: nothing of it is made (0.75.0: only when all four corners are in front of the near plane)
            double mnx = 1e300, mxx = -1e300, mny = 1e300, mxy = -1e300;
            bool front = true;
            for (int e = 0; e < 2; e++) for (int j = 0; j <= nr; j += nr) { if (std::isnan(xe[e][j])) front = false; else { mnx = std::min(mnx, xe[e][j]); mxx = std::max(mxx, xe[e][j]); mny = std::min(mny, ye[e][j]); mxy = std::max(mxy, ye[e][j]); } }
            if (front && (mxx < -2 || mnx > W + 2 || mxy < -2 || mny > H + 2)) continue;
        }
        const auto mixedAt = [&](int j) { const bool s0 = fe[0][j] >= 0; return !(s0 == (fe[0][j + 1] >= 0) && s0 == (fe[1][j + 1] >= 0) && s0 == (fe[1][j] >= 0)); };
        int j = 0;
        while (j < nr) {
            if (!mixedAt(j)) {                            // a run of whole steps on one side of the shadow's edge: one quad
                const bool lit = fe[0][j] >= 0;
                int k = j + 1;
                while (k < nr && !mixedAt(k) && (fe[0][k] >= 0) == lit) k++;
                const RP a3[3] = {pe[0][j], pe[0][k], pe[1][k]}, b3[3] = {pe[0][j], pe[1][k], pe[1][j]};
                splitTri(a3);
                splitTri(b3);
                j = k;
                continue;
            }
            const double r0 = b.a0 + (b.a1 - b.a0) * j / nr, r1 = b.a0 + (b.a1 - b.a0) * (j + 1) / nr;
            constexpr int S = 4;                          // the shadow's edge crosses this step: 4 x 4 smaller quads, each cut along it
            for (int u = 0; u < S; u++)
                for (int w = 0; w < S; w++) {
                    double sX[4], sY[4], sF[4];
                    RP sp[4];
                    const double ra = r0 + (r1 - r0) * u / S, rb = r0 + (r1 - r0) * (u + 1) / S, ta = t0 + (t1 - t0) * w / S, tb = t0 + (t1 - t0) * (w + 1) / S;
                    at(ra, ta, sX[0], sY[0], sF[0], sp[0]); at(rb, ta, sX[1], sY[1], sF[1], sp[1]); at(rb, tb, sX[2], sY[2], sF[2], sp[2]); at(ra, tb, sX[3], sY[3], sF[3], sp[3]);
                    const RP a3[3] = {sp[0], sp[1], sp[2]}, b3[3] = {sp[0], sp[2], sp[3]};
                    splitTri(a3);
                    splitTri(b3);
                }
            j++;
        }
    }
    }
}

}  // namespace orbit
