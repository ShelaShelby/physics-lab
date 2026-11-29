// 0.27: where a pixel's line of sight meets a body drawn as an ellipsoid (orthographic view, as the planets are drawn in 2D).
// 0.99.3: and through the 3D view's pinhole camera (persp, below): the line of sight from the camera through the pixel, so the outline, cos e and the
// visible cap are the camera's own.
// The C++ twin of the planet shader's shape step (render/shaders.h, kPlanetFS): the same formulas, in double, so the tests can
// check the drawn outline and surface against the measured radii (tests/test_orbit.cpp, "real shapes").
//
// The body frame: x along its 0° meridian, y 90° east, z its north pole. Radii 1, sy, sz along them (in units of the
// radius along the meridian, which is the drawn radius r). K turns screen directions (right, up, towards you) into the
// body frame (row-major, as Renderer2D::planet takes it). (u, v): the pixel's offset from the middle in units of r,
// u to the right, v DOWN (the shader's vUV).
// 0.99.3, persp = (a, b, k, g): the pinhole (orbit/camera.h ballPerspective). a, b: the middle's place over the focal length (X / Z, Y / Z, camera space);
// k: r over the focal length; g = k Zc / R (Zc the middle's depth in front of the camera, R the radius r stands for). The pixel's ray, screen frame, in
// units of R: from P1 = g (u, -v, 0) (the plane through the middle across the camera's axis) along D = (-(a + k u), -(b - k v), 1), towards the camera,
// which is at P1 + (Zc / R) D. (0, 0, 0, 1): the orthographic view, the same numbers as before 0.99.3.
#pragma once

#include <cmath>

namespace render {

struct EllipsoidHit {
    bool hit = false;
    double d = 2;                 // 1 on the outline, under 1 inside (for a ball: the distance from the middle)
    double b[3] = {0, 0, 0};      // the point on the body, body frame
    double n[3] = {0, 0, 1};      // its unit surface normal, screen frame (right, up, towards you)
    double latRad = 0, lonRad = 0;   // planetocentric latitude and east longitude of that point
    double vhat[3] = {0, 0, 1};      // 0.99.3: the unit direction from the point to the viewer, screen frame (orthographic: +z)
    double ce = 1;                   // 0.99.3: cos e = n . vhat
    double sp[3] = {0, 0, 0};        // 0.99.3: the point in the screen frame (units of the radius, from the middle)
    double t = 0;                    // 0.99.3: the ray's parameter there (P1 + t D)
};

inline EllipsoidHit ellipsoidHit(const float K[9], double sy, double sz, double u, double v, const double* persp = nullptr) {
    EllipsoidHit h;
    const double S[3] = {1.0, 1.0 / (sy * sy), 1.0 / (sz * sz)};
    const double pa = persp ? persp[0] : 0.0, pb = persp ? persp[1] : 0.0, pk = persp ? persp[2] : 0.0, pg = persp ? persp[3] : 1.0;
    const double P1[3] = {pg * u, -pg * v, 0.0}, Ds[3] = {-(pa + pk * u), -(pb - pk * v), 1.0};
    double P0[3], D[3];
    for (int i = 0; i < 3; i++) {
        P0[i] = K[3 * i] * P1[0] + K[3 * i + 1] * P1[1];                              // K * P1
        D[i] = K[3 * i] * Ds[0] + K[3 * i + 1] * Ds[1] + K[3 * i + 2] * Ds[2];        // K * Ds
    }
    {
        const double dl = std::sqrt(Ds[0] * Ds[0] + Ds[1] * Ds[1] + Ds[2] * Ds[2]);
        for (int i = 0; i < 3; i++) h.vhat[i] = Ds[i] / dl;
    }
    double qa = 0, qb = 0, qc = -1;
    for (int i = 0; i < 3; i++) { qa += D[i] * S[i] * D[i]; qb += P0[i] * S[i] * D[i]; qc += P0[i] * S[i] * P0[i]; }
    h.d = std::sqrt(std::fmax(0.0, 1.0 + qc - qb * qb / qa));
    if (h.d > 1.0) return h;
    h.hit = true;
    const double t = (-qb + std::sqrt(std::fmax(0.0, qb * qb - qa * qc))) / qa;   // the larger root: D points towards the viewer
    h.t = t;
    double nb[3];
    for (int i = 0; i < 3; i++) { h.b[i] = P0[i] + t * D[i]; nb[i] = h.b[i] * S[i]; h.sp[i] = P1[i] + t * Ds[i]; }
    double len = 0;
    for (int j = 0; j < 3; j++) {   // transpose(K) * nb
        h.n[j] = K[j] * nb[0] + K[3 + j] * nb[1] + K[6 + j] * nb[2];
        len += h.n[j] * h.n[j];
    }
    len = std::sqrt(len);
    for (double& x : h.n) x /= len;
    h.ce = h.n[0] * h.vhat[0] + h.n[1] * h.vhat[1] + h.n[2] * h.vhat[2];
    h.latRad = std::atan2(h.b[2], std::hypot(h.b[0], h.b[1]));
    h.lonRad = std::atan2(h.b[1], h.b[0]);
    return h;
}

}  // namespace render
