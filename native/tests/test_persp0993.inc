// 0.99.3: the Orbit Lab's balls through the 3D pinhole camera (render/ellipsoid.h persp, orbit/camera.h ballPerspective), the rings' split plane
// (orbit/ring_draw.h ringSplitPlane) and the maps' albedo before their mip levels (render/planet_maps.h albedoPrescale). WRITTEN BEFORE the code.
// The references are geometry written here: a sphere of radius R seen from the distance L fills a cone of half angle asin(R / L) (its outline is where the
// line of sight touches it, so cos e = 0 there), and seen straight on from Zc its outline's radius on the picture is F tan(asin(R / Zc)), which is
// F R / Zc (the orthographic drawing) times 1 / sqrt(1 - (R / Zc)^2). A ring point is hidden by a ball when the segment from the camera to it passes
// through the ball. A box mip level is the mean of its block of full-size texels.
#include "orbit/ring_draw.h"

namespace persp0993 {
// the outline along the screen direction (cx, cy) from the middle: bisection on the hit (u, v in units of the drawn radius)
double limbAlong(const float K[9], double sz, const double* p, double cx, double cy) {
    double lo = 0, hi = 4;
    for (int i = 0; i < 200; i++) {
        const double m = 0.5 * (lo + hi);
        if (render::ellipsoidHit(K, 1, sz, m * cx, m * cy, p).hit) lo = m; else hi = m;
    }
    return lo;
}
}  // namespace persp0993

static void testPerspective0993() {
    using namespace persp0993;
    const float I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    // 1. straight on, Zc = 2.5 R: the drawn radius unit r is the orthographic F R / Zc, so k = r / F = R / Zc = 0.4 and g = k Zc / R = 1
    {
        const double Zr = 2.5, k = 1 / Zr, P[4] = {0, 0, k, k * Zr};
        const double want = 1 / std::sqrt(1 - 1 / (Zr * Zr));   // 1.0910894511799618
        const double u = limbAlong(I, 1, P, 1, 0), uo = limbAlong(I, 1, nullptr, 1, 0);
        near(u, want, 1, 1e-9, "0.99.3 pinhole: the outline straight on at Zc = 2.5 R is the orthographic radius times 1 / sqrt(1 - (R / Zc)^2)");
        near(uo, 1, 1, 1e-9, "0.99.3 orthographic (2D): the outline at the drawn radius");
        check(u > uo * 1.09, "0.99.3 pinhole: the outline is 9.1 % beyond the orthographic one at Zc = 2.5 R (" + std::to_string(u / uo) + ")");
        for (const double eps : {1e-6, 1e-10}) {
            const render::EllipsoidHit h = render::ellipsoidHit(I, 1, 1, u * (1 - eps), 0, P);
            check(h.hit && h.ce >= 0 && h.ce < 3 * std::sqrt(eps), "0.99.3 pinhole: cos e = n . v goes to 0 at the outline (" + std::to_string(h.ce) + " at 1 - " + std::to_string(eps) + ")");
        }
        const render::EllipsoidHit c = render::ellipsoidHit(I, 1, 1, 0, 0, P);
        near(c.ce, 1, 1, 1e-12, "0.99.3 pinhole: cos e = 1 at the middle");
        near(c.b[2], 1, 1, 1e-12, "0.99.3 pinhole: the middle pixel sees the sub-camera point");
        // the orthographic limb (u = 1) seen through the pinhole: inside the outline, and its cos e is that of the point the camera sees there, not 0
        const render::EllipsoidHit o = render::ellipsoidHit(I, 1, 1, 1.0, 0, P);
        std::printf("   0.99.3 Zc = 2.5 R: outline %.10f (orthographic %.10f), cos e at the orthographic limb %.4f\n", u, uo, o.ce);
        check(o.hit && o.ce > 0.3, "0.99.3 pinhole: where 0.99.2 drew the limb (cos e = 0), the camera sees cos e = " + std::to_string(o.ce));
    }
    // 2. off the axis, a turned and flattened body (K about x by 0.4 rad, polar radius 0.9), Zc = 4 R: cos e = 0 all round the outline; for a ball the outline's
    // rays make the angle asin(R / L) with the line to the middle
    {
        const double Zr = 4, a = 0.3, b = -0.2, k = 0.25 / std::sqrt(1 - 1 / 16.0), P[4] = {a, b, k, k * Zr};
        const double c4 = std::cos(0.4), s4 = std::sin(0.4);
        const float Kt[9] = {1, 0, 0, 0, float(c4), float(-s4), 0, float(s4), float(c4)};
        const double L = Zr * std::sqrt(a * a + b * b + 1), want = std::asin(1 / L);
        double worstCe = 0, worstAng = 0;
        for (int i = 0; i < 72; i++) {
            const double t = 2 * 3.14159265358979323846 * i / 72, cx = std::cos(t), cy = std::sin(t);
            const double m = limbAlong(Kt, 0.9, P, cx, cy) * (1 - 1e-10);
            const render::EllipsoidHit h = render::ellipsoidHit(Kt, 1, 0.9, m * cx, m * cy, P);
            worstCe = std::max(worstCe, std::fabs(h.ce));
            const double mb = limbAlong(I, 1, P, cx, cy);   // the ball
            const double d[3] = {a + k * mb * cx, b - k * mb * cy, -1}, c[3] = {a, b, -1};
            const double dot = (d[0] * c[0] + d[1] * c[1] + d[2] * c[2]) / std::sqrt((d[0] * d[0] + d[1] * d[1] + 1) * (c[0] * c[0] + c[1] * c[1] + 1));
            worstAng = std::max(worstAng, std::fabs(std::acos(dot) - want));
        }
        std::printf("   0.99.3 off the axis: worst cos e at the outline %.3g, worst ray angle error %.3g rad\n", worstCe, worstAng);
        check(worstCe < 1e-4, "0.99.3 pinhole, off the axis, turned and flattened: cos e = 0 at the outline all round (worst " + std::to_string(worstCe) + ")");
        check(worstAng < 1e-9, "0.99.3 pinhole, off the axis: the outline's rays are asin(R / L) from the middle's (worst " + std::to_string(worstAng) + " rad)");
    }
    // 3. orbit/camera.h ballPerspective: the numbers above from a camera, and a square that holds the outline
    {
        orbit::ViewCam c;
        c.d3 = true; c.W = 1280; c.H = 800; c.F = 965.7; c.ppx = 640; c.ppy = 400;
        const double R = 6.0e7;
        for (const double ox : {0.0, 0.45}) {
            const double Z = 4 * R, X = ox * Z, Y = -0.2 * Z;
            const orbit::Q q = c.fromCam(X, Y, Z, 0);
            const double r = c.F * R / Z;
            const orbit::BallPersp bp = orbit::ballPerspective(c, q, R, r);
            check(bp.on, "0.99.3 ballPerspective: on in 3D");
            near(bp.p[0], X / Z, 1, 1e-6, "0.99.3 ballPerspective: a = X / Z");
            near(bp.p[3], bp.p[2] * Z / R, 1, 1e-6, "0.99.3 ballPerspective: g = k Zc / R");
            const double P[4] = {bp.p[0], bp.p[1], bp.p[2], bp.p[3]};
            double far = 0;
            for (int i = 0; i < 360; i++) {
                const double t = 2 * 3.14159265358979323846 * i / 360;
                far = std::max(far, r * limbAlong(I, 1, P, std::cos(t), std::sin(t)));
            }
            check(far <= bp.half && bp.half <= far * 1.003 + 1.6, "0.99.3 ballPerspective: the square holds the outline (" + std::to_string(far) + " px, half side " + std::to_string(bp.half) + ")");
        }
        orbit::ViewCam flat;
        const orbit::BallPersp o = orbit::ballPerspective(flat, orbit::Q{100, 100, 0, 1}, 1, 50);
        check(!o.on && o.p[3] == 1 && o.p[2] == 0 && o.half == 51.5, "0.99.3 ballPerspective: 2D keeps the orthographic numbers");
    }
    // 4. the rings' split plane: a front point is never hidden by the ball, a hidden point is always in the back half (camera 2.5 R away, rings 12 degrees open)
    {
        orbit::RingFrame f = orbit::ringFrame(200, 125, 80, 0, std::cos(12 * 3.14159265358979323846 / 180), std::sin(12 * 3.14159265358979323846 / 180), nullptr, 1, 0.3, 0.5, 0.8);
        f.ppx = 230; f.ppy = 110; f.zr = 1 / 2.5; f.wn = 0.01;
        const double O[3] = {-(f.x - f.ppx) / f.r, (f.y - f.ppy) / f.r, 1 / f.zr};
        int frontHidden = 0, oldWrong = 0, hiddenN = 0, n = 0;
        for (int i = 0; i < 360; i++)
            for (int j = 0; j < 12; j++) {
                const double t = 2 * 3.14159265358979323846 * (i + 0.5) / 360, rr = 1.11 + 1.2 * j / 11;
                double q[3];
                for (int k = 0; k < 3; k++) q[k] = rr * (std::cos(t) * f.e1[k] + std::sin(t) * f.e2[k]);
                double d[3], A = 0, B = 0, C = -1;
                for (int k = 0; k < 3; k++) { d[k] = q[k] - O[k]; A += d[k] * d[k]; B += O[k] * d[k]; C += O[k] * O[k]; }
                const double disc = B * B - A * C, s0 = (-B - std::sqrt(std::max(disc, 0.0))) / A;
                const bool hidden = disc > 0 && s0 > 0 && s0 < 1;
                const bool front = orbit::ringFront(f, q);
                n++; hiddenN += hidden;
                frontHidden += front && hidden;
                oldWrong += hidden && !(std::cos(t) * f.e1[2] + std::sin(t) * f.e2[2] < 0);   // 0.99.2: front where the point's z >= 0
            }
        std::printf("   0.99.3 ring split: %d of %d points hidden, %d of them in front, 0.99.2's rule: %d in front\n", hiddenN, n, frontHidden, oldWrong);
        check(hiddenN > 100 && frontHidden == 0, "0.99.3 rings' split plane: no front point is hidden by the ball (" + std::to_string(hiddenN) + " of " + std::to_string(n) + " hidden, all in the back half)");
        check(oldWrong > 0, "0.99.3 rings' split plane: the 0.99.2 rule (z < 0 behind) put " + std::to_string(oldWrong) + " hidden points in front");
        orbit::RingFrame g = f; g.zr = 0;
        double nn[3], cc;
        orbit::ringSplitPlane(g, nn, cc);
        check(nn[0] == 0 && nn[1] == 0 && nn[2] == 1 && cc == 0, "0.99.3 rings' split plane: the flat map's plane is z = 0 (the rule before 0.99.3)");
    }
    // 5. a high-albedo map (Ganymede, factor 10.4): a coarse mip level of the prescaled map is the mean of the clipped full-size texels (block means); clipping
    // the coarse level's mean afterwards (0.99.2's shader) is brighter
    {
        render::MapImage raw;
        check(render::decodeMap(render::Map::Ganymede, raw), "0.99.3 albedo before the mips: Ganymede's map decodes");
        if (raw.w > 0) {
            render::MapImage pre = raw;
            render::albedoPrescale(render::Map::Ganymede, pre);
            const double kf = render::mapAlbedo(render::Map::Ganymede)->factor;
            const int B = 64;   // level 6: 16 x 8 texels of 64 x 64
            double worstNew = 0, sumRef = 0, sumNew = 0, sumOld = 0;
            int cells = 0;
            for (int by = 0; by < raw.h / B; by++)
                for (int bx = 0; bx < raw.w / B; bx++) {
                    double ref[3] = {0, 0, 0}, nw[3] = {0, 0, 0}, mean[3] = {0, 0, 0};
                    for (int y = by * B; y < (by + 1) * B; y++)
                        for (int x = bx * B; x < (bx + 1) * B; x++) {
                            const std::size_t o = 4 * (std::size_t(y) * raw.w + x);
                            double c[3];
                            for (int ch = 0; ch < 3; ch++) { c[ch] = render::mapDecode(render::Map::Ganymede, raw.rgba[o + ch]); mean[ch] += c[ch]; nw[ch] += render::mapDecode(render::Map::Ganymede, pre.rgba[o + ch]); }
                            render::albedoScaled(c, kf);
                            for (int ch = 0; ch < 3; ch++) ref[ch] += c[ch];
                        }
                    for (double& v : ref) v /= B * B;
                    for (double& v : nw) v /= B * B;
                    for (double& v : mean) v /= B * B;
                    render::albedoScaled(mean, kf);
                    for (int ch = 0; ch < 3; ch++) { worstNew = std::max(worstNew, std::fabs(nw[ch] - ref[ch])); sumRef += ref[ch]; sumNew += nw[ch]; sumOld += mean[ch]; }
                    cells++;
                }
            sumRef /= 3 * cells; sumNew /= 3 * cells; sumOld /= 3 * cells;
            std::printf("   0.99.3 Ganymede level 6: clipped texels' mean %.5f, prescaled map's level %.5f (worst texel %.2g), 0.99.2's clipped level %.5f\n", sumRef, sumNew, worstNew, sumOld);
            check(worstNew < 2e-3 && std::fabs(sumNew - sumRef) < 5e-4, "0.99.3 albedo before the mips: the coarse level is the mean of the clipped texels (worst " + std::to_string(worstNew) + ")");
            check(sumOld - sumRef > 1e-2, "0.99.3 albedo before the mips: clipping the coarse level (0.99.2) is brighter by " + std::to_string(sumOld - sumRef));
            render::MapImage e = raw;
            render::MapImage eo;
            if (render::decodeMap(render::Map::Earth, e)) { eo = e; render::albedoPrescale(render::Map::Earth, e);
                // 0.120.0: Earth's factor is 2.1269 (Robinson 2025's 0.226; it was 1, and the bytes stayed). The clouds in the alpha channel keep their bytes.
                bool alphaKept = e.rgba.size() == eo.rgba.size(), rgbScaled = false;
                for (std::size_t i = 0; alphaKept && i + 3 < e.rgba.size(); i += 4) { alphaKept = e.rgba[i + 3] == eo.rgba[i + 3]; rgbScaled = rgbScaled || e.rgba[i] != eo.rgba[i]; }
                check(alphaKept && rgbScaled, "0.99.3 albedo before the mips: Earth's colours are scaled, its clouds (alpha) keep their bytes"); }
        }
    }
}
