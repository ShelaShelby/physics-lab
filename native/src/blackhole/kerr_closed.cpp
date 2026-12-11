#include "blackhole/kerr_closed.h"

#include <algorithm>
#include <cmath>

#include "blackhole/elliptic.h"
#include "blackhole/kerr.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;

// Pi(n; psi | m) for any real psi, n < 1, with 1 - n given (no rounding when n is close to 1): psi = j pi + p, |p| <= pi/2, Pi = Pi(p) + 2 j Pi(n | m) (GLa (53c))
double piAny(double n, double nc, double psi, double kc2) {
    const double j = std::floor(psi / kPi + 0.5), p = psi - j * kPi, s = std::sin(p), c = std::cos(p), as = std::fabs(s);
    const double c2 = c * c, d2 = c2 + kc2 * s * s;
    const double v = as * carlsonRF(c2, d2, 1) + n / 3 * as * as * as * carlsonRJ(c2, d2, 1, nc + n * c2);   // 1 - n s^2 = (1 - n) + n c^2
    const double full = j != 0 ? carlsonRF(0, kc2, 1) + n / 3 * carlsonRJ(0, kc2, 1, nc) : 0;
    return (s < 0 ? -v : v) + 2 * j * full;
}

// 0.56.4: E(phi | m) for phi in (-pi, pi] given by s = sin phi, c = cos phi: E = s R_F(c^2, d^2, 1) - (m/3) s^3 R_D(c^2, d^2, 1), R_D(x, y, z) = R_J(x, y, z, z)
// (Carlson's reduction, as nearR2 below), the reflection E(pi - phi) = 2 E(pi/2) - E(phi) for c < 0, odd in phi
double ellEang(double s, double c, double kc2) {
    const double m = 1 - kc2, as = std::fabs(s), c2 = c * c, d2 = c2 + kc2 * s * s;
    double v = as * carlsonRF(c2, d2, 1) - m / 3 * as * as * as * carlsonRJ(c2, d2, 1, 1);
    if (c < 0) v = 2 * (carlsonRF(0, kc2, 1) - m / 3 * carlsonRJ(0, kc2, 1, 1)) - v;
    return s < 0 ? -v : v;
}
// 0.56.4: D(psi | m) = (F - E) / m = Int_0^psi sin^2 t / (1 - m sin^2 t)^(1/2) dt for any real psi, without the division by m (m may be small or negative):
// D = s^3 / 3 R_D(c^2, d^2, 1) for |psi| <= pi/2 (from F - E = (m/3) s^3 R_D), D(psi + pi) = D(psi) + 2 D(pi/2), D(pi/2) = R_D(0, 1 - m, 1) / 3
double dAny(double psi, double kc2) {
    const double j = std::floor(psi / kPi + 0.5), p = psi - j * kPi, s = std::sin(p), c = std::cos(p), c2 = c * c;
    const double v = s * s * s / 3 * carlsonRJ(c2, c2 + kc2 * s * s, 1, 1);
    return v + (j != 0 ? 2 * j * carlsonRJ(0, kc2, 1, 1) / 3 : 0);
}

// ---- the polar motion (GLa Sec. III; kerr_closed.h) ----
struct Polar {
    bool flat = false, vort = false, sep = false, noG = false;   // noG: lambda = 0 (through the pole): G_phi is multiplied by lambda = 0 and Pi(1; ...) is not finite
    double nu = 1, h = 1, up = 0, um = 0, sq = 0, kc2 = 1, n = 0, nc = 1, F0 = 0, ph0 = 0, K = 0, G0 = 0, gscale = 1, cth = 0, aa = 0, alam = 0, x0 = 0;
    bool init(double a, double lam, double eta, double th, double pth, double nuTh) {
        nu = nuTh;
        cth = std::cos(th);
        const double A = a * a - eta - lam * lam, root = std::sqrt(A * A + 4 * a * a * eta);
        if (eta > 0) {
            const double ma2 = A < 0 ? (root - A) / 2 : 2 * a * a * eta / (A + root);    // -u- a^2 (stable either sign of A)
            up = eta / ma2;
            sq = std::sqrt(ma2);
            kc2 = 1 + up * a * a / ma2;                                                   // 1 - u+/u-, u+/u- = -u+ a^2 / (-u- a^2)
            n = up;
            nc = lam * lam / (a * a + ma2);                                               // 1 - u+ = lambda^2 / (a^2 (1 - u-)) ((18) at u = 1)
            // Psi_0 = -nu arcsin(cos theta_s / u+^(1/2)); its cosine from u+ - cos^2 theta_s = sin^2 theta_s Theta_s / (a^2 cos^2 theta_s - u- a^2) ((18))
            const double s0 = std::clamp(cth / std::sqrt(up), -1.0, 1.0);
            const double c02 = std::sin(th) * std::sin(th) * pth * pth / ((a * a * cth * cth + ma2) * up);
            const double c0 = std::sqrt(std::clamp(c02, 0.0, 1.0));
            // 0.56.4: Psi_0 from both its sine and its cosine (atan2), not asin(s0): where the camera is at the ray's polar turning point (p_theta = 0, e.g. a look
            // straight along e_phi) s0 is 1 within rounding and asin turns a rounding of 1e-16 into 1e-8 rad of Psi_0 (G_phi, the crossings' Mino times); c0 from
            // p_theta is exact there (found by the time and azimuth test: 2e-8 rad at a crossing, testClosedTime)
            ph0 = -nu * std::atan2(std::fabs(s0), c0) * (s0 < 0 ? -1 : 1);
            F0 = ellFang(-nu * s0, c0, kc2);
            K = ellKc(kc2);
            noG = !(nc > 0);
            G0 = noG ? 0 : piAny(n, nc, ph0, kc2);
            gscale = 1 / sq;
            return std::isfinite(F0) && std::isfinite(G0);
        }
        // 0.99.1: B = 0 (eta = -(lambda - a)^2, the principal null rays): A^2 + 4 a^2 eta = 2 a^2 B = 0, u+ = u- (a double root, theta stays at theta_c; test_blackhole.cpp
        // testKerrFixes0991). Rounding makes it 1e-16 either side: 0 or below took sqrt of a negative number (NaN) or 0 / 0 in Upsilon_0. Then theta stays where it is (flat)
        if (eta < 0 && !(A * A + 4 * a * a * eta > 0)) { flat = true; return true; }
        if (eta < 0) {
            vort = true;
            h = cth >= 0 ? 1 : -1;
            const double u2 = -2 * a * a * eta / (A + root);                              // u- a^2 > 0
            um = u2 / (a * a);
            up = -eta / u2;                                                               // u+ u- = -eta / a^2
            sq = std::sqrt(u2);
            kc2 = up / um;                                                                // 1 - (1 - u+/u-)
            n = (up - um) / (1 - um);
            nc = lam * lam / (a * a * (1 - um) * (1 - um));                               // 1 - u+ = lambda^2 / (a^2 (1 - u-)), cancellation-free at lambda = 0
            const double s2 = std::clamp((cth * cth - um) / (up - um), 0.0, 1.0);
            const double s1 = std::sqrt(s2), c1 = std::sqrt(1 - s2);
            ph0 = -h * nu * std::asin(s1);
            F0 = ellFang(-h * nu * s1, c1, kc2);
            noG = !(nc > 0);
            G0 = noG ? 0 : piAny(n, nc, ph0, kc2);
            gscale = 1 / ((1 - um) * sq);
            return std::isfinite(F0) && std::isfinite(G0);
        }
        // 0.101.4: eta = 0 with cos(theta_c) != 0 and A = a^2 - lambda^2 > 0 (GLa Sec. III.C separatrix):
        // (dmu/dtau)^2 = a^2 mu^2 (u0 - mu^2), u0 = A / a^2; exact solution mu(tau) = h sqrt(u0) sech(x0 + sq tau), sq = sqrt(A),
        // with sinh(x0) = -h sin(theta_c) p_theta / (|a| cos^2(theta_c)). Approaches mu = 0 asymptotically (no equatorial crossing in finite Mino time).
        if (cth != 0 && A > 0) {
            sep = true;
            h = cth >= 0 ? 1 : -1;
            sq = std::sqrt(A);
            aa = std::fabs(a);
            alam = std::fabs(lam);
            x0 = std::asinh(-h * std::sin(th) * pth / (aa * cth * cth));
            noG = !(alam > 0);
            return std::isfinite(x0);
        }
        flat = true;                                                                      // eta = 0 in the equatorial plane (cos theta_c = 0) or a = 0 radial ray
        return true;
    }
    // cos theta, d cos theta / ds and G_phi at Mino time tau
    void at(double tau, double sinTh0, double& mu, double& dmu, double& G) const {
        if (flat) { mu = cth; dmu = 0; G = tau / (sinTh0 * sinTh0); return; }
        if (sep) {
            const double x1 = x0 + sq * tau;
            const double e1 = std::exp(-std::fabs(x1)), s1 = 2 * e1 / (1 + e1 * e1);
            const double t0 = std::tanh(x0), t1 = std::tanh(x1);
            mu = h * (sq / aa) * s1;
            dmu = -mu * sq * t1;
            G = noG ? 0 : tau + (std::atan2(sq * t1, alam) - std::atan2(sq * t0, alam)) / alam;
            return;
        }
        const double ps = jacobiAm(sq * tau + F0, kc2), s = std::sin(ps), c = std::cos(ps), dn = std::sqrt(1 - (1 - kc2) * s * s);
        if (!vort) {
            mu = -nu * std::sqrt(up) * s;
            dmu = -nu * std::sqrt(up) * c * sq * dn;
        } else {
            const double w = std::sqrt(um + (up - um) * s * s);
            mu = h * w;
            dmu = h * (up - um) * s * c * sq * dn / w;
        }
        G = noG ? 0 : (piAny(n, nc, ps, kc2) - G0) * gscale;
    }
    // 0.56.4: G_t = Int cos^2 theta / sqrt(Theta) dtheta along the path (GLa (13f)) at Mino time tau. Type A: cos theta = -nu u+^(1/2) sn(X), dX/dtau = sq, so
    // G_t = (u+ / sq) Int sn^2 dX = (u+ / sq) (D(Psi_tau) - D(Psi_0)) with D = (F - E) / m (GLa (48) with E' = (E - F) / (2m) (32): the same, written without
    // the division by m = u+/u-). Type B: cos^2 theta = u- + (u+ - u-) sn^2(X) ((69)), G_t = u- tau + ((u+ - u-) / sq) (D(Upsilon_tau) - D(Upsilon_0)) ((68)).
    double Gt(double tau) const {
        if (flat) return cth * cth * tau;
        if (sep) return (sq / (aa * aa)) * (std::tanh(x0 + sq * tau) - std::tanh(x0));
        const double ps = jacobiAm(sq * tau + F0, kc2), dd = dAny(ps, kc2) - dAny(ph0, kc2);
        return vort ? um * tau + (up - um) / sq * dd : up / sq * dd;
    }
    // lambda = 0 (noG): the ray passes through the axis, where the turning angle is the pole (u+ = 1); each passage turns phi by pi (the limit of lambda G_phi
    // from either side: G_phi's jump over a passage is pi / |lambda| to leading order). For both ordinary and vortical rays, |mu| = 1 occurs at sin^2(ps) = 1,
    // i.e. ps = pi/2 + j pi (0.101.4: vortical used offset 0, the equatorial turning point, instead of pi/2). On the separatrix, |mu| = sech(x) = 1 at x = 0.
    int poles(double tau) const {
        if (!noG || flat) return 0;
        if (sep) return (x0 < 0 && x0 + sq * tau > 0) ? 1 : 0;
        const double ps = jacobiAm(sq * tau + F0, kc2);
        return static_cast<int>(std::floor((ps - kPi / 2) / kPi) - std::floor((ph0 - kPi / 2) / kPi));
    }
    // the Mino times of the first crossings of the equator before tauMax (type A only)
    int crossings(double tauMax, int maxN, double* taus) const {
        if (flat || vort || sep) return 0;
        int found = 0;
        for (int j = F0 < 0 ? 0 : 1, it = 0; found < maxN && it < 64; j++, it++) {
            const double t = (2 * j * K - F0) / sq;
            if (t >= tauMax) break;
            if (t > 0) taus[found++] = t;
        }
        return found;
    }
};

// ---- the radial roots (GLa (78)-(95)) ----
struct Roots { double r[4] = {}; double b1 = 0, a1 = 0, b2 = 0, a2 = 0; bool real12 = false, real34 = false; };
Roots rootsOf(double a, double lam, double eta) {
    Roots o;
    const double A = a * a - eta - lam * lam, B = 2 * (eta + (lam - a) * (lam - a)), C = -a * a * eta;
    const double P = -A * A / 12 - C, Q = -A / 3 * ((A / 6) * (A / 6) - C) - B * B / 8;
    const double D = (P / 3) * (P / 3) * (P / 3) + (Q / 2) * (Q / 2);              // -(discriminant (92)) / 108
    double t;
    if (D >= 0) {
        const double sd = std::sqrt(D);
        t = std::cbrt(-Q / 2 + sd) + std::cbrt(-Q / 2 - sd);
    } else {   // three real roots: the largest, in the trigonometric form (P < 0)
        t = 2 * std::sqrt(-P / 3) * std::cos(std::acos(std::clamp(3 * Q / (2 * P) * std::sqrt(-3 / P), -1.0, 1.0)) / 3);
    }
    double xi = t - A / 3;
    for (int it = 0; it < 2; it++) {   // Newton on the resolvent cubic (83)
        const double f = ((xi + A) * xi + (A * A / 4 - C)) * xi - B * B / 8, df = (3 * xi + 2 * A) * xi + (A * A / 4 - C);
        if (df != 0) xi -= f / df;
    }
    const double z = std::sqrt(std::max(xi, 0.0) / 2);
    // 0.98.2: z = 0 where B = 0 (eta = -(lambda - a)^2: the principal null rays, eta = -a^2 cos^4 theta, lambda = a sin^2 theta), and B / (4 z) was 0 / 0 = NaN.
    // The factors (r^2 + 2 z r + p)(r^2 - 2 z r + s) of R give w = B / (4 z) with w^2 = (2 z^2 + A / 2)^2 - C (derived here). With B = 0, A = 2 a (a - lambda)
    // and C = a^2 (lambda - a)^2, so A^2 / 4 = C and w = 0 exactly: the limit taken at z = 0 (the same in kKerrSkyFS)
    const double w = z > 0 ? B / (4 * z) : 0.0;
    const double d12 = -A / 2 - z * z + w, d34 = -A / 2 - z * z - w;
    o.b1 = z; o.b2 = -z;
    o.real12 = d12 >= 0; o.real34 = d34 >= 0;
    if (o.real12) { const double s = std::sqrt(d12); o.r[0] = -z - s; o.r[1] = -z + s; } else { o.r[0] = o.r[1] = -z; o.a2 = std::sqrt(-d12); }
    if (o.real34) { const double s = std::sqrt(d34); o.r[2] = z - s; o.r[3] = z + s; } else { o.r[2] = o.r[3] = z; o.a1 = std::sqrt(-d34); }
    return o;
}

// ---- the radial motion (GLa App. B; kerr_closed.h) ----
struct Radial {
    int sub = 0;                // 1..4; 5 = substitution (2) in case II
    double a = 0, lam = 0, eta = 0;
    double r1 = 0, r2 = 0, r3 = 0, r4 = 0, rp = 0, rm = 0;
    double pref = 1, kc2 = 1, K = 0;
    double AA = 0, BB = 0;      // (3): A, B (B57)
    double b1 = 0, a2 = 0, CC = 0, DD = 0, g0 = 0;   // (4)
    bool init(double a_, double lam_, double eta_, double rc) {
        a = a_; lam = lam_; eta = eta_;
        rp = horizon(a); rm = 2 - rp;   // r- = M - (M^2 - a^2)^(1/2) = 2M - r+
        const Roots o = rootsOf(a, lam, eta);
        if (!o.real12) {
            sub = 4;
            b1 = o.b1; a2 = o.a2;
            const double a1 = o.a1, bb = o.b1 - o.b2;
            CC = std::sqrt((a1 - a2) * (a1 - a2) + bb * bb); DD = std::sqrt((a1 + a2) * (a1 + a2) + bb * bb);
            pref = 2 / (CC + DD);
            kc2 = (DD - CC) * (DD - CC) / ((CC + DD) * (CC + DD));
            // 0.98.2: a1 = a2 and b1 = b2 (the B = 0 rays above: R = ((r + b1)^2 + a2^2)^2) make both of g0's parts 0 (0 / 0 = NaN). There k = 0 (kc2 = 1): the
            // integrand of the substitution is constant, so any turn g0 of its angle is exact; g0 = 0 (x = tan of the angle, I0 = atan(x) / a2)
            const double gd = (CC + DD) * (CC + DD) - 4 * a2 * a2;
            g0 = gd > 0 ? std::sqrt(std::max(4 * a2 * a2 - (CC - DD) * (CC - DD), 0.0) / gd) : 0.0;
        } else {
            r1 = o.r[0]; r2 = o.r[1];
            if (!o.real34) {
                sub = 3;
                const double a1 = o.a1;
                b1 = o.b1;
                AA = std::sqrt((b1 - r2) * (b1 - r2) + a1 * a1); BB = std::sqrt((b1 - r1) * (b1 - r1) + a1 * a1);
                pref = 1 / std::sqrt(AA * BB);
                const double r21 = r2 - r1, dAB = std::fabs(AA - BB);
                kc2 = (r21 - dAB) * (r21 + dAB) / (4 * AA * BB);
            } else {
                r3 = o.r[2]; r4 = o.r[3];
                double r31 = r3 - r1, r42 = r4 - r2, r21 = r2 - r1, r43 = r4 - r3;
                if (r4 > rp) sub = rc <= r3 ? 1 : 2;
                else sub = 5;
                if (sub == 2 && rc < r4) {
                    // 0.102.1: at a turning point (R(rc) == 0), quartic rounding can place r4 slightly above rc (or r3 slightly below rc):
                    // clamp to rc as kKerrSkyTracePart does instead of rejecting to mino.h; still reject truly forbidden (r3, r4) gaps.
                    const double tol = 1e-7 * std::max(1.0, rc);
                    if (rc - r3 < r4 - rc && rc - r3 <= tol) { sub = 1; r3 = rc; r31 = r3 - r1; r43 = r4 - r3; }
                    else if (r4 - rc <= tol) { r4 = rc; r42 = r4 - r2; r43 = r4 - r3; }
                    else return false;   // the camera between r3 and r4 (R < 0): not a light ray
                }
                pref = 2 / std::sqrt(r31 * r42);
                kc2 = r21 * r43 / (r31 * r42);
            }
        }
        K = ellKc(kc2);
        return std::isfinite(pref) && std::isfinite(kc2) && kc2 > 0;
    }
    bool two() const { return sub == 2 || sub == 5; }
    // the amplitude (sin, cos) of the substitution at r (r = infinity for inf)
    void amp(double r, bool inf, double& s, double& c) const {
        if (sub == 1) {
            const double r31 = r3 - r1, r32 = r3 - r2;
            const double s2 = (r - r2) * r31 / ((r - r1) * r32), c2 = (r2 - r1) * (r3 - r) / ((r - r1) * r32);
            s = std::sqrt(std::clamp(s2, 0.0, 1.0)); c = std::sqrt(std::clamp(c2, 0.0, 1.0));
        } else if (two()) {
            const double r31 = r3 - r1, r41 = r4 - r1, r43 = r4 - r3;
            const double s2 = inf ? r31 / r41 : (r - r4) * r31 / ((r - r3) * r41), c2 = inf ? r43 / r41 : r43 * (r - r1) / ((r - r3) * r41);
            s = std::sqrt(std::max(s2, 0.0)); c = std::sqrt(std::max(c2, 0.0));
        } else if (sub == 3) {
            if (inf) { c = (AA - BB) / (AA + BB); s = 2 * std::sqrt(AA * BB) / (AA + BB); return; }
            const double p = AA * (r - r1), q = BB * (r - r2), den = p + q;
            c = (p - q) / den; s = 2 * std::sqrt(p * q) / den;
        } else {
            const double n0 = std::sqrt(1 + g0 * g0), s2 = g0 / n0, c2 = 1 / n0;
            if (inf) { s = c2; c = -s2; return; }
            const double x = (r + b1) / a2, n1 = std::sqrt(1 + x * x), s1 = x / n1, c1 = 1 / n1;
            s = s1 * c2 + c1 * s2; c = c1 * c2 - s1 * s2;
        }
    }
    double I0(double s, double c) const { return pref * ellFang(s, c, kc2); }
    // R1 (B61)-(B65) and S1 (B91)-(B95) for amplitude (s, c), s >= 0; j = 1 - kc2
    double R1(double al, double s, double c) const {
        const double j = 1 - kc2, al2 = al * al, w = j + (1 - j) * al2, p1 = std::sqrt((al2 - 1) / w), d = std::sqrt(c * c + kc2 * s * s);
        const double pl = p1 * d + s;
        const double f1 = p1 / 2 * std::log(std::fabs(pl * pl * w / (al2 * c * c - 1)));   // (p1 d + s) / (p1 d - s), p1^2 d^2 - s^2 = (al^2 c^2 - 1) / w
        return (ellPiangNc(al2 / (al2 - 1), -1 / (al2 - 1), s, c, kc2) - al * f1) / (1 - al2);   // (0.99.9: nc exact, elliptic.h ellPiangNc)
    }
    // r+- within a relative 1e-? of r2 (case (3) at small spin: r- and r2 are both of order a^2, so alpha_- = -1/x3(r-) is close to -1 and (B62)'s two
    // terms, each of order 1/(1 - alpha^2), cancel to the result's size). Then I_- is taken as J = Int dr / ((r - r2) sqrt R), exact in closed form (derived
    // here), and the rest, (r- - r2) Int dr / ((r - r2)(r - r-) sqrt R), of relative size (r- - r2) / (r - r2) <= (r- - r2) / (r+ - r2), is left out: with
    // kNearR2 (|alpha^2 - 1| ~ 2 (r- - r2) / (r - r1)) that is below 1e-5 of I_-, whose weight in I_phi (B2), r- - a lambda / 2, is of order a^2 there.
    //   Derivation: with c = x3(r) = cos t (B55), (r - r2) = r21 A (1 - c) / ((B - A) + (B + A) c), and dr / sqrt R = dt / (sqrt(AB) d) (B71), d = (1 - k3 sin^2 t)^(1/2):
    //   J = 1 / (sqrt(AB) r21 A) Int [(B - A) + (B + A) c] / ((1 - c) d) dt = 1 / (sqrt(AB) r21 A) [-(B + A) F + 2 B Int dt / ((1 - c) d)], and
    //   Int dt / ((1 - cos t) d) = -d cot(t/2) + F(t) - E(t) (differentiate: d/dt(-d cot(t/2)) = d / (1 - c) + j c (1 + c) / d with j = k3, and
    //   1 / ((1 - c) d) = d / (1 - c) + j (1 + c) / d, so the rest is j s^2 / d, whose integral is F - E). E (the second kind) by Carlson:
    //   E = s R_F(c^2, d^2, 1) - (j/3) s^3 R_D(c^2, d^2, 1), R_D(x, y, z) = R_J(x, y, z, z).
    static constexpr double kNearR2 = 1e-4;
    double nearR2(double s, double c, double F) const {
        const double j = 1 - kc2, c2 = c * c, d2 = c2 + kc2 * s * s, d = std::sqrt(d2), as = s;
        double E = as * carlsonRF(c2, d2, 1) - j / 3 * as * as * as * carlsonRJ(c2, d2, 1, 1);
        if (c < 0) E = 2 * (carlsonRF(0, kc2, 1) - j / 3 * carlsonRJ(0, kc2, 1, 1)) - E;
        const double Ft = F / pref, cot = (1 + c) / s;
        const double R1m = -d * cot + Ft - E;
        return pref / ((r2 - r1) * AA) * (-(BB + AA) * Ft + 2 * BB * R1m);
    }
    double S1(double al, double s, double c) const {
        const double j = 1 - kc2, al2 = al * al, p2 = std::sqrt((1 + al2) / (1 - j + al2)), d = std::sqrt(c * c + kc2 * s * s);
        const double f2 = p2 / 2 * std::log(std::fabs((1 + p2 * d) * (1 + p2 * d) / ((1 + p2) * (1 + p2) * ((1 + al2) * s * s - 1))));
        return (ellFang(s, c, kc2) + al2 * ellPiang(1 + al2, s, c, kc2) - al * f2) / (1 + al2);
    }
    static constexpr double kNearR4 = 2e-6;   // 0.107.2: |r+- - r4| below this times r43 (at least 1e-3): the r4 = r+- limit (Ipm)
    // the antiderivatives of 1 / ((r - r+-) sqrt R) at the amplitude (s, c) and the matching r (needed by (4) only through x4(r+-))
    void Ipm(double s, double c, double& ip, double& im) const {
        const double F = I0(s, c);
        for (int k = 0; k < 2; k++) {
            const double rr = k == 0 ? rp : rm;
            double v = 0;
            if (two()) {
                const double r3_ = rr - r3, r4_ = rr - r4, r31 = r3 - r1, r41 = r4 - r1, r43 = r4 - r3;
                const double n = r3_ * r41 / (r4_ * r31);
                if (std::fabs(r4_) < kNearR4 * std::max(r43, 1e-3)) {
                    // 0.107.2 (3rd PhD audit M10): r4 = r+- (lambda = 2 r+- / a with r+- the largest root, e.g. eta = 0, lambda = 2 r- / a in case (2)):
                    // n = r3_ r41 / (r4_ r31) is infinite and (B39), (B43) divide by r4_ = 0. There r - r4 = r43 n2 s^2 / (1 - n2 s^2), n2 = r41 / r31, so
                    // 1 / (r - r4) = (1 - n2 s^2) / (r43 n2 s^2) and Int dphi / (s^2 d) = -c d / s + F - E (derived here; d/dphi (-c d / s) = 1 / (s^2 d) - k s^2 / d).
                    // v = pref (r31 / (r43 r41) (-c d / s + F - E) - F / r43), F and E of the amplitude (unscaled). kKerrSkyTracePart's rE has the same.
                    // For r4_ != 0 its relative error grows as about 0.06 r4_ / r43 (measured against quadrature at spins 0.5 to 0.99). The formula it replaces
                    // loses about 1e-13 r43 / r4_ to rounding. They meet near kNearR4 = 2e-6 r43, both about 1e-7 there (the card's rE uses 1e-3: float).
                    const double d = std::sqrt(c * c + kc2 * s * s), Fu = ellFang(s, c, kc2), Eu = ellEang(s, c, kc2);
                    v = pref * (r31 / (r43 * r41) * (-c * d / s + Fu - Eu) - Fu / r43);
                } else if (n < 1) {
                    // 0.56.2: (B39), (B43) rewritten without the division by r_+-3: where r3 = r+- (lambda = 2 r+- / a: R(r+-) = 0) both terms grow as 1 / r_+-3
                    // and cancel. With Pi = F + n D, D = (Pi - F) / n = s^3 / 3 R_J(c^2, d^2, 1, 1 - n s^2) (and its reflection past pi/2), and
                    // r43 / r4_ + 1 = r3_ / r4_: v = -(pref / r4_) (F / pref + r43 r41 / (r4_ r31) D). Exact; the single-precision card needs it (0.56.2)
                    const double as = std::fabs(s), c2 = c * c, d2 = c2 + kc2 * s * s;
                    const double q = as * as * as / 3 * carlsonRJ(c2, d2, 1, 1 - n * s * s);
                    const double D = (s < 0 ? -1 : 1) * (c >= 0 ? q : 2 * carlsonRJ(0, kc2, 1, 1 - n) / 3 - q);
                    v = -pref / r4_ * (F / pref + r43 * r41 / (r4_ * r31) * D);
                } else v = -pref * r43 / (r3_ * r4_) * ellPiang(n, s, c, kc2) - F / r3_;                         // (B39), (B43)
            } else if (sub == 1) {
                // 0.56.4: (B19), (B23): I+- = -F^(1) / r+-1 - (2 / (r31 r42)^(1/2)) r21 / (r+-1 r+-2) Pi(r+-1 r32 / (r+-2 r31); phi | k) (derived again here:
                // r - r1 = r21 / (1 - n1 s^2), n1 = r32 / r31, so 1 / (r - r+-) = -1 / r+-1 - r21 / (r+-1 r+-2 (1 - n+- s^2)))
                // 0.106.2: at lambda = 2 r-+ / a, R(r-+) = (2 r-+ - a lambda)^2 = 0 makes r-+ a root, here r2, and q2 = r-+2 = 0 (n infinite, Pi and the
                // sum NaN). The integral itself is smooth there in r-+ (the path, r2 <= r+ < r, stays away from it): the mean of the same formula at
                // r-+ = r2 +- e (exact to e^2, e = 1e-5 r31) stands for it within |q2| < e.
                const auto one = [&](double x) {
                    const double p1 = x - r1, p2 = x - r2, np = p1 * (r3 - r2) / (p2 * (r3 - r1));
                    return -F / p1 - pref * (r2 - r1) / (p1 * p2) * ellPiang(np, s, c, kc2);
                };
                const double e = 1e-5 * (r3 - r1);
                v = std::fabs(rr - r2) < e ? 0.5 * (one(r2 + e) + one(r2 - e)) : one(rr);
            } else if (sub == 3) {
                const double q1 = rr - r1, q2 = rr - r2, al = (BB * q2 + AA * q1) / (BB * q2 - AA * q1);
                if (std::fabs(al * al - 1) < kNearR2) { v = nearR2(s, c, F); (k == 0 ? ip : im) = v; continue; }
                v = -1 / (BB * q2 + AA * q1) * ((BB + AA) * F + 2 * (r2 - r1) * std::sqrt(AA * BB) / (BB * q2 - AA * q1) * R1(al, s, c));   // (B70)
            } else if (sub == 4) {
                const double x = (rr + b1) / a2, gp = (g0 * x - 1) / (g0 + x);
                // (B100) as printed has g0 (g0 + x4(r+-)) in the second term's denominator; derived here (kerr_closed.h): a2 (1 - g0 x4(r+-)) (g0 + x4(r+-))
                v = g0 / (a2 * (1 - g0 * x)) * F - pref * (1 + g0 * g0) / (a2 * (1 - g0 * x) * (g0 + x)) * S1(gp, s, c);
            }
            (k == 0 ? ip : im) = v;
        }
    }
    // 0.56.4: R2 (B63)-(B64) and S2 (B93)-(B94) for amplitude (s, c), s >= 0 in case (3); (alpha - tan phi) / (1 + alpha tan phi) written with s and c (no
    // division by cos phi)
    double R2(double al, double s, double c) const {
        const double j = 1 - kc2, al2 = al * al, d = std::sqrt(c * c + kc2 * s * s), w = j + (1 - j) * al2;
        const double F = ellFang(s, c, kc2), E = ellEang(s, c, kc2);
        return (F - al2 / w * (E - al * s * d / (1 + al * c))) / (al2 - 1) + (2 * j - al2 / (al2 - 1)) / w * R1(al, s, c);
    }
    double S2(double al, double s, double c) const {
        const double j = 1 - kc2, al2 = al * al, d = std::sqrt(c * c + kc2 * s * s);
        const double F = ellFang(s, c, kc2), E = ellEang(s, c, kc2);
        return -((1 - j) * F + al2 * E + al2 * d * (al * c - s) / (c + al * s) - al2 * al) / ((1 + al2) * (1 - j + al2)) +
               (1 / (1 + al2) + (1 - j) / (1 - j + al2)) * S1(al, s, c);
    }
    // 0.56.4: the antiderivatives of r / sqrt R and r^2 / sqrt R (GLa (B4), l = 1, 2) and of 1 / ((r - r+-) sqrt R) at the amplitude phi of the substitution
    // (the Jacobi amplitude of rOf: any phi the path reaches), so that the path integral from the camera is A(phi(tau)) - A(phi(0)) (times nu in case (4),
    // whose amplitude runs as nu tau). In cases (1), (2), (3) r is even in phi and every antiderivative is odd: A(phi) = sign(phi) A(|phi|), so a turning
    // point (r4 in case (2), r3 in case (1)) needs no case of its own (GLa (B30): "they in fact extend properly through turning points").
    //   (1) r = r1 + r21 / (1 - n1 s^2), n1 = r32 / r31 ((B15), (B27)): I1 = r1 F^(1) + r21 Pi1^(1) (B17), (B22); I2 = H - (r1 r4 + r2 r3) / 2 F^(1) - E^(1) (B18),
    //       (B21), (B30b), with the sqrt R / (r - r1) of (B18) taken with the sign of dr/dtau (B31): H = (dr/dtau) / (r - r1) = 2 n1 s c d / (pref (1 - n1 s^2)),
    //       d = (1 - k s^2)^(1/2) (from dr/dphi and dphi/dtau = d / pref).
    //   (2) r = r3 + r43 / (1 - n2 s^2), n2 = r41 / r31 ((B35), (B46)): I1 = r3 F^(2) + r43 Pi1^(2) (B37), (B42); I2 as (1) with r - r3 (B38), (B41).
    //   (3) r - q = W' / (1 + alpha0 cos phi), q = (B r2 + A r1) / (B + A), W' = 2 A B r21 / (B^2 - A^2) (from (B75)): I1 = q F^(3) + Pi1^(3) (B68),
    //       I2 = q^2 F^(3) + 2 q Pi1^(3) + (AB)^(1/2) Pi2^(3) (B69), Pi_l^(3) = (2 r21 (AB)^(1/2) / (B^2 - A^2))^l R_l(alpha0; phi | k3) (B72).
    //   (4) r = Q - P / (1 + g0 tan phi), Q = a2 / g0 - b1, P = a2 (1 + g0^2) / g0 ((B109)): I1 = Q F^(4) - Pi1^(4) (B98), I2 = Q^2 F^(4) - 2 Q Pi1^(4) + Pi2^(4)
    //       (B99), Pi_l^(4) = (2 / (C + D)) P^l S_l(g0; phi | k4) (B102).
    void timeInts(double ph, double& i1, double& i2, double& ip, double& im) const {
        const bool odd = sub != 4;
        const double sg = odd && ph < 0 ? -1 : 1, p = odd ? std::fabs(ph) : ph, s = std::sin(p), c = std::cos(p);
        const double d = std::sqrt(c * c + kc2 * s * s), Fu = ellFang(s, c, kc2), F = pref * Fu;
        if (sub == 1 || two()) {
            const double rA = sub == 1 ? r1 : r3, rB = sub == 1 ? r2 - r1 : r4 - r3, n = sub == 1 ? (r3 - r2) / (r3 - r1) : (r4 - r1) / (r3 - r1);
            const double rt = std::sqrt((r3 - r1) * (r4 - r2));
            i1 = rA * F + rB * pref * ellPiang(n, s, c, kc2);
            i2 = 2 * n * s * c * d / (pref * (1 - n * s * s)) - (r1 * r4 + r2 * r3) / 2 * F - rt * ellEang(s, c, kc2);
        } else if (sub == 3) {
            const double q = (BB * r2 + AA * r1) / (BB + AA), al = (BB + AA) / (BB - AA), sab = std::sqrt(AA * BB), W = 2 * (r2 - r1) * sab / (BB * BB - AA * AA);
            const double p1 = W * R1(al, s, c);
            i1 = q * F + p1;
            i2 = q * q * F + 2 * q * p1 + sab * W * W * R2(al, s, c);
        } else if (g0 == 0) {
            // 0.99.1: g0 = 0 (B = 0, Radial::init: R = ((r + b1)^2 + a2^2)^2, k = 0): Q = a2 / g0 divided by 0. Here r = a2 tan(phi) - b1 (rOf) and
            // dr / sqrt R = dphi / a2, so (derived here) I1 = Int (a2 tan phi - b1) dphi / a2 = -ln cos phi - b1 F and
            // I2 = Int (a2 tan phi - b1)^2 dphi / a2 = a2 (tan phi - phi) + 2 b1 ln cos phi + b1^2 F (F = phi / a2; |phi| < pi/2 on the path: cos phi > 0)
            // 0.106.3: for any k (g0 is also 0 for b1 = b2 with a1 > a2, where kc2 = (a2 / a1)^2; the shader's g0 rounds to 0 near there): dtau = pref dphi / d,
            // d = (c^2 + kc2 s^2)^(1/2). With u = cos phi, Int tan phi / d dphi = kc2^(-1/2) ln((kc2^(1/2) + d) / c), and d/dphi (tan phi d) = kc2 sec^2 phi / d + d
            // - kc2 / d gives Int tan^2 phi / d dphi = (tan phi d - E) / kc2 (derived here). At kc2 = 1 these are the forms above plus constants (ln 2), which
            // cancel: only differences are used (phiTimeAt). Checked against quadrature in tests/test_blackhole.cpp (0.106.3).
            const double rq = std::sqrt(kc2), L = std::log((rq + d) / std::fabs(c)), pa = pref * a2;
            i1 = pa / rq * L - b1 * F;
            i2 = pa * a2 * (s / c * d - ellEang(s, c, kc2)) / kc2 - 2 * b1 * pa / rq * L + b1 * b1 * F;
        } else {
            const double Q = a2 / g0 - b1, P = a2 * (1 + g0 * g0) / g0, p1 = pref * P * S1(g0, s, c);
            i1 = Q * F - p1;
            i2 = Q * Q * F - 2 * Q * p1 + pref * P * P * S2(g0, s, c);
        }
        Ipm(s, c, ip, im);
        i1 *= sg; i2 *= sg; ip *= sg; im *= sg;
    }
    // r at Mino time tau from the camera (rc, initial sign nu): (B27), (B46), (B75), (B109)
    double rOf(double tau, double F0, double nu) const {
        if (sub == 4) {
            const double ps = jacobiAm(nu * tau / pref + F0, kc2);
            return a2 * std::tan(ps - std::atan(g0)) - b1;
        }
        const double ps = jacobiAm(tau / pref + nu * F0, kc2);
        if (sub == 3) {
            const double cn = std::cos(ps);
            return ((BB * r2 - AA * r1) + (BB * r2 + AA * r1) * cn) / ((BB - AA) + (BB + AA) * cn);
        }
        const double s2 = std::sin(ps) * std::sin(ps);
        if (sub == 1) return ((r2 * (r3 - r1)) - r1 * (r3 - r2) * s2) / ((r3 - r1) - (r3 - r2) * s2);
        return (r4 * (r3 - r1) - r3 * (r4 - r1) * s2) / ((r3 - r1) - (r4 - r1) * s2);
    }
    double R(double r) const {
        const double P = r * r + a * a - a * lam, D = r * r - 2 * r + a * a;
        return P * P - D * (eta + (lam - a) * (lam - a));
    }
    // 0.95.0: the sign of dr/dtau at Mino time tau from the camera (nu: its sign at the camera): turned at r4 in case (2) (inward first: its antiderivative is
    // 0 there, reached at tau = I0(camera)) and at r3 in case (1) (outward first: reached at pref (K - F_c)); the other cases do not turn outside the horizon
    double sign(double tau, double Fc, double nu) const {
        if (sub == 2 && nu < 0) return tau < pref * Fc ? -1 : 1;
        if (sub == 1 && nu > 0) return tau < pref * (K - Fc) ? 1 : -1;
        return nu;
    }
};

// 0.56.4: the azimuth and the far time at Mino time tau from the camera (GLa (11), (12), (B2), (B3)): with the path integrals I+-, I0 = tau, I1, I2 between the
// camera and that point (Radial::timeInts) and G_phi, G_t of the polar motion,
//   I_phi = (2a / (r+ - r-)) [(r+ - a lambda / 2) I+ - (r- - a lambda / 2) I-] (B2),
//   I_t = (4 / (r+ - r-)) [r+ (r+ - a lambda / 2) I+ - r- (r- - a lambda / 2) I-] + 4 I0 + 2 I1 + I2 (B3)   (M = 1),
//   phi = phi_camera - I_phi - lambda G_phi (+ pi per passage over the axis when lambda = 0), and the time the light took, t_camera - t = I_t + a^2 G_t (12).
// Only differences between the camera and the point are used (I2 grows without bound at infinity; the camera is at a finite radius). Where r3 = r+
// (lambda = 2 r+ / a) the weight r+ - a lambda / 2 is 0 and I+ is the cancellation-free form of 0.56.2 (Ipm).
// 0.57.2: the camera's end of the path integrals (the same for every crossing of a ray) once per ray, then each crossing's end (the same numbers as 0.56.4's
// phiTimeAt, which took both ends at every crossing)
struct CamInts { double x0, sg, a1, a2, ap, am; };
CamInts camInts(const Radial& rad, double Fc, double nuR) {
    const bool four = rad.sub == 4;
    CamInts c{};
    c.x0 = four ? Fc : nuR * Fc;
    c.sg = four ? nuR : 1;
    rad.timeInts(jacobiAm(c.x0, rad.kc2), c.a1, c.a2, c.ap, c.am);
    return c;
}
void phiTimeAt(const Polar& pol, const Radial& rad, const CamInts& c, double a, double lam, double camPhi, double Fc, double nuR, double tau, double& phi, double& t) {
    const bool four = rad.sub == 4;
    const double x1 = four ? Fc + nuR * tau / rad.pref : tau / rad.pref + nuR * Fc, sg = c.sg;
    double b1, b2, bp, bm;
    rad.timeInts(jacobiAm(x1, rad.kc2), b1, b2, bp, bm);
    const double I1 = sg * (b1 - c.a1), I2 = sg * (b2 - c.a2), Ip = sg * (bp - c.ap), Im = sg * (bm - c.am);
    const double rp = rad.rp, rm = rad.rm, wp = rp - a * lam / 2, wm = rm - a * lam / 2;
    const double Iphi = 2 * a / (rp - rm) * (wp * Ip - wm * Im);
    const double It = 4 / (rp - rm) * (rp * wp * Ip - rm * wm * Im) + 4 * tau + 2 * I1 + I2;
    double mu, dmu, G;
    pol.at(tau, std::sqrt(std::max(1 - pol.cth * pol.cth, 0.0)), mu, dmu, G);
    phi = camPhi - Iphi - lam * G + kPi * pol.poles(tau);
    t = It + a * a * pol.Gt(tau);
}
}  // namespace

ClosedRadial closedRoots(double a, double lambda, double eta) {
    const Roots o = rootsOf(a, lambda, eta);
    ClosedRadial c{};
    c.r1 = o.r[0]; c.r2 = o.r[1]; c.r3 = o.r[2]; c.r4 = o.r[3];
    c.im1 = o.real12 ? 0 : -o.a2; c.im2 = o.real12 ? 0 : o.a2; c.im3 = o.real34 ? 0 : -o.a1; c.im4 = o.real34 ? 0 : o.a1;
    Radial rd;
    c.sub = rd.init(a, lambda, eta, 1e30) ? rd.sub : 0;
    return c;
}

bool closedRadialIntegrals(double a, double lambda, double eta, double rs, double r, double& I0, double& Ip, double& Im) {
    Radial rd;
    if (!rd.init(a, lambda, eta, rs)) return false;
    const bool inf = !std::isfinite(r);
    double s0, c0, s1, c1, p0, m0, p1, m1;
    rd.amp(rs, false, s0, c0);
    rd.amp(inf ? 0 : r, inf, s1, c1);
    I0 = rd.I0(s1, c1) - rd.I0(s0, c0);
    if (rd.sub == 1 && inf) { Ip = Im = 0; return true; }   // (0.106.2: case (1) to a finite r gives I+- too; until 0.106.1 0 for every r)
    rd.Ipm(s0, c0, p0, m0);
    rd.Ipm(s1, c1, p1, m1);
    Ip = p1 - p0; Im = m1 - m0;
    return true;
}

double surfaceHitMino(double rk, double tauK, double drk, double C, double sq, double kc2, double pE, double uE, double dE, const HeightTable& h, const DiscGeom& d,
                      double (*rOf)(double tau, const void* ctx), const void* ctx, double& r, double& z) {
    r = rk; z = 0;
    if (!(sq > 0) || !(rk > 0) || !(pE > 0)) return 0;
    SurfModel m;                                                               // (disc.h THE SURFACE'S ROOT: phi from the crossing back to the far end pE)
    m.herm = true; m.u0 = 1 / rk; m.d0 = drk / (rk * rk); m.uE = uE; m.dE = dE; m.pE = pE;
    struct Ex { double tauK, sq, kc2; double (*rOf)(double, const void*); const void* ctx; } ex{tauK, sq, kc2, rOf, ctx};
    const auto exact = [](double phi, const void* c) {                         // u at Mino time tau_k - F(phi | u+/u-) / sq
        const Ex& q = *static_cast<const Ex*>(c);
        const double rr = q.rOf(q.tauK - ellFang(std::sin(phi), std::cos(phi), q.kc2) / q.sq, q.ctx);
        return rr > 0 && std::isfinite(rr) ? 1 / rr : 0.0;
    };
    double phi, rr;
    if (!surfaceHit(m, C, h, d, exact, &ex, phi, rr)) return 0;
    const double dtau = std::min(ellFang(std::sin(phi), std::cos(phi), kc2) / sq, tauK);   // (phi <= pE: never behind the camera or the crossing before)
    if (!(dtau > 0)) return 0;
    r = rr; z = rr * C * std::sin(phi);
    return dtau;
}

double closedEmissionCos(const ClosedEnd& e, int k, double a, double g, double R, const DiscGeom* surf) {
    if (k < 0 || k >= kSurfaceOrders || !(e.uS[k] > 0) || !surf || !surf->height || !surf->height->on()) return emissionCos(g, e.q, R);
    const double m = e.mS[k], r = R / std::sqrt(std::max(1 - m * m, 1e-300));   // (the hit's r from R = r sin theta)
    return surfaceEmissionCos(g, a, e.b, e.q, r, m, e.sgR[k], e.sgM[k], surf->height->slope(R));
}

ClosedEnd traceClosed(double a, const Camera& cam, const Vec3& look, int maxCross, bool timed, const DiscGeom* surf) {
    ClosedEnd out;
    out.timed = timed;
    const KerrBL ch(a);
    Ray ray;
    if (!ch.launch(cam, look, ray)) return out;
    const double rc = ray.y[0], th = ray.y[1], pr = ray.y[3], pth = ray.y[4], lam = ray.c[0], eta = ray.c[1];
    out.b = lam; out.q = eta;
    const double nuR = pr > 0 ? -1 : 1, nuTh = pth > 0 ? -1 : 1;
    Polar pol;
    Radial rad;
    if (!pol.init(a, lam, eta, th, pth, nuTh) || !rad.init(a, lam, eta, rc)) return out;
    out.radial = rad.sub;
    out.vortical = pol.vort;
    // where the ray goes and the Mino time it takes (kerr_closed.h)
    const double rEnd = horizon(a) + 1e-3;
    double sc, cc, se, ce;
    rad.amp(rc, false, sc, cc);
    const double Fc = rad.I0(sc, cc) / rad.pref;             // the camera's amplitude F (the inversions' start)
    bool sky;
    double tau;
    if (rad.sub == 1) {
        sky = false;
        rad.amp(rEnd, false, se, ce);
        tau = nuR < 0 ? rad.I0(sc, cc) - rad.I0(se, ce) : 2 * rad.pref * rad.K - rad.I0(sc, cc) - rad.I0(se, ce);
    } else if (nuR > 0 || rad.sub == 2) {
        sky = true;
        rad.amp(0, true, se, ce);
        tau = rad.I0(se, ce) + (nuR > 0 ? -1 : 1) * rad.I0(sc, cc);
    } else {
        sky = false;
        rad.amp(rEnd, false, se, ce);
        tau = rad.I0(sc, cc) - rad.I0(se, ce);
    }
    if (!(tau > 0) || !std::isfinite(tau)) return out;
    // the crossings of the equator before the end
    double taus[kClosedCross];
    const int nc = pol.crossings(tau, std::min(maxCross, kClosedCross), taus);
    // 0.57.2: phi and t only when asked (timed): 0.56.4 took them at every crossing of every ray, five times the cost of the rest (REPORT 0.57.2)
    CamInts ci{};
    if (timed && nc > 0) ci = camInts(rad, Fc, nuR);
    const bool typeA = !pol.flat && !pol.vort && !pol.sep;
    out.cn = typeA ? std::sqrt(pol.up) : 0;
    struct Rc { const Radial* rad; double Fc, nu; } rcx{&rad, Fc, nuR};
    const auto rAt = [](double t, const void* c) { const Rc& q = *static_cast<const Rc*>(c); return q.rad->rOf(t, q.Fc, q.nu); };
    const bool surface = surf && surf->height && surf->height->on() && typeA;
    const double pm = 1 - pol.kc2;                                            // (the polar parameter m = u+/u-: dn^2 = 1 - m sin^2)
    for (int i = 0; i < nc; i++) {
        const double r = rad.rOf(taus[i], Fc, nuR);
        if (!(r > 0) || !std::isfinite(r)) break;
        // 0.95.0: the slope dr/dPsi = (dr/dtau) / sq and, asked for, the surface hit (THE DISC'S SURFACE, kerr_closed.h)
        const int k = out.nCross;
        out.tauS[k] = taus[i];
        out.slope[k] = typeA ? rad.sign(taus[i], Fc, nuR) * std::sqrt(std::max(rad.R(r), 0.0)) / pol.sq : 0;
        if (surface && k < kSurfaceOrders) {
            // 0.99.7: the far end of the search: the camera (phi = am(sq tau_k), r = rc, dr/dtau = nu_r R(rc)^(1/2)) or the crossing before (phi = pi)
            double pE, uE, dE;
            if (k == 0) {
                pE = jacobiAm(pol.sq * taus[i], pol.kc2);
                const double sn = std::sin(pE), dn = std::sqrt(std::max(1 - pm * sn * sn, 1e-300));
                uE = 1 / rc; dE = nuR * std::sqrt(std::max(rad.R(rc), 0.0)) / (rc * rc * pol.sq * dn);
            } else {
                const double rp = 1 / out.u[k - 1];
                pE = kPi; uE = out.u[k - 1]; dE = out.slope[k - 1] / (rp * rp);
            }
            double rh, zh;
            const double dt = surfaceHitMino(r, taus[i], out.slope[k], out.cn, pol.sq, pol.kc2, pE, uE, dE, *surf->height, *surf, rAt, &rcx, rh, zh);
            if (dt > 0) {
                const double R = std::sqrt(std::max(rh * rh - zh * zh, 0.0));
                if (R >= surf->rIn * 0.999 && R <= surf->rOut * 1.001 && std::fabs(zh) <= surf->height->at(std::clamp(R, surf->rIn, surf->rOut)) * 1.005) {
                    const double Rc = std::clamp(R, surf->rIn, surf->rOut);
                    out.uS[k] = 1 / Rc; out.zS[k] = zh; out.tauS[k] = taus[i] - dt;
                    double mh, dmh, Gh;                                       // 0.110.0: the directions towards the camera (tau runs into the past)
                    pol.at(out.tauS[k], std::sin(th), mh, dmh, Gh);
                    out.mS[k] = std::fabs(zh) / rh; out.sgR[k] = rad.sign(out.tauS[k], Fc, nuR) > 0 ? -1 : 1; out.sgM[k] = mh * dmh > 0 ? -1 : 1;
                }
            }
        }
        // 0.98.2: the moving gas's phi and t where the ray meets the gas: at the surface hit (tauS) when the disc has a thickness, else at the crossing. Until 0.98.1
        // at the crossing always (the gas at the surface's place was given the plane's phi and t). (kKerrSkyFS still takes them at the crossing: ROADMAP)
        if (timed) phiTimeAt(pol, rad, ci, a, lam, cam.phi, Fc, nuR, out.tauS[k], out.phi[k], out.t[k]);
        out.u[out.nCross++] = 1 / r;
    }
    // 0.99.7, THE LAST STRETCH (kerr_closed.h): a ray with no crossing on the disc before its end (and fewer than kSurfaceOrders crossings) is searched for
    // the surface between its last crossing (or the camera) and its end, phi counted from the crossing it would make next (tau_v, after the end)
    if (surface && out.nCross < kSurfaceOrders) {
        bool on = false;
        for (int k = 0; k < out.nCross; k++) { const double R = gasTimedRadius(out, k); on = on || (R >= surf->rIn && R <= surf->rOut); }
        const double jv = std::floor((pol.sq * tau + pol.F0) / (2 * pol.K)) + 1, tv = (2 * jv * pol.K - pol.F0) / pol.sq;
        if (!on && tv > tau) {
            const int n = out.nCross;
            SurfModel m;
            m.herm = true;
            m.p0 = jacobiAm(pol.sq * (tv - tau), pol.kc2);
            const double s0 = std::sin(m.p0), dn0 = std::sqrt(std::max(1 - pm * s0 * s0, 1e-300));
            if (sky) { m.u0 = 0; m.d0 = 1 / (pol.sq * dn0); }                 // (du/dtau = -1 at infinity)
            else { m.u0 = 1 / rEnd; m.d0 = -std::sqrt(std::max(rad.R(rEnd), 0.0)) / (rEnd * rEnd * pol.sq * dn0); }
            if (n == 0) {
                m.pE = jacobiAm(pol.sq * tv, pol.kc2);
                const double sn = std::sin(m.pE), dn = std::sqrt(std::max(1 - pm * sn * sn, 1e-300));
                m.uE = 1 / rc; m.dE = nuR * std::sqrt(std::max(rad.R(rc), 0.0)) / (rc * rc * pol.sq * dn);
            } else {
                const double rp = 1 / out.u[n - 1];
                m.pE = kPi; m.uE = out.u[n - 1]; m.dE = out.slope[n - 1] / (rp * rp);
            }
            struct Ex { double tv, sq, kc2; const Rc* c; } ex{tv, pol.sq, pol.kc2, &rcx};
            const auto exact = [](double phi, const void* c) {
                const Ex& q = *static_cast<const Ex*>(c);
                const double rr = q.c->rad->rOf(q.tv - ellFang(std::sin(phi), std::cos(phi), q.kc2) / q.sq, q.c->Fc, q.c->nu);
                return rr > 0 && std::isfinite(rr) ? 1 / rr : 0.0;
            };
            double phi, rr;
            if (m.pE > m.p0 && surfaceHit(m, out.cn, *surf->height, *surf, exact, &ex, phi, rr)) {
                const double sz = out.cn * std::sin(phi), R = rr * std::sqrt(std::max(1 - sz * sz, 0.0));
                if (R >= surf->rIn * 0.999 && R <= surf->rOut * 1.001 && std::fabs(rr * sz) <= surf->height->at(std::clamp(R, surf->rIn, surf->rOut)) * 1.005) {
                    const double Rc = std::clamp(R, surf->rIn, surf->rOut);
                    out.u[n] = out.uS[n] = 1 / Rc; out.zS[n] = rr * sz; out.slope[n] = 0;
                    out.tauS[n] = std::min(tv - ellFang(std::sin(phi), std::cos(phi), pol.kc2) / pol.sq, tau);
                    double mh, dmh, Gh;                                       // 0.110.0 (as above)
                    pol.at(out.tauS[n], std::sin(th), mh, dmh, Gh);
                    out.mS[n] = std::fabs(sz); out.sgR[n] = rad.sign(out.tauS[n], Fc, nuR) > 0 ? -1 : 1; out.sgM[n] = mh * dmh > 0 ? -1 : 1;
                    if (timed) phiTimeAt(pol, rad, ci.sg != 0 ? ci : camInts(rad, Fc, nuR), a, lam, cam.phi, Fc, nuR, out.tauS[n], out.phi[n], out.t[n]);
                    out.last = n;
                    out.nCross++;
                }
            }
        }
    }
    double mu, dmu, G;
    pol.at(tau, std::sin(th), mu, dmu, G);
    mu = std::clamp(mu, -1.0, 1.0);
    if (sky) {
        double ip0, im0, ip1, im1;
        rad.Ipm(sc, cc, ip0, im0);
        rad.Ipm(se, ce, ip1, im1);
        const double sg = nuR > 0 ? -1 : 1;                    // inward to r4 and out again: I(camera) + I(infinity)
        const double Ip = ip1 + sg * ip0, Im = im1 + sg * im0;
        const double rp = rad.rp, rm = rad.rm;
        const double Iphi = 2 * a / (rp - rm) * ((rp - a * lam / 2) * Ip - (rm - a * lam / 2) * Im);   // (B2)
        const double phi = cam.phi - Iphi - lam * G + kPi * pol.poles(tau);
        const double sn = std::sqrt(1 - mu * mu);
        out.dir = Vec3{sn * std::cos(phi), sn * std::sin(phi), mu};
        out.pz = -dmu;                                         // du/ds = -1 at u = 0 (U(0) = 1, mino.h)
        out.kind = RayEnd::Sky;
    } else {
        const double drds = -std::sqrt(std::max(rad.R(rEnd), 0.0)), sn = std::sqrt(std::max(1 - mu * mu, 1e-300));
        out.rEnd = rEnd;
        out.thEnd = std::acos(mu);
        out.dthdr = drds != 0 ? (-dmu / sn) / drds : 0;
        out.kind = RayEnd::Horizon;
    }
    if (!std::isfinite(out.dir.x + out.dir.y + out.dir.z + out.dthdr)) out.kind = RayEnd::Lost;
    return out;
}

bool closedStateAt(double a, const Camera& cam, const Vec3& look, double tau, ClosedState& st) {
    const KerrBL ch(a);
    Ray ray;
    if (!ch.launch(cam, look, ray)) return false;
    return closedStateOf(a, ray.y[0], ray.y[1], cam.phi, ray.c[0], ray.c[1], ray.y[4], ray.y[3] > 0 ? -1 : 1, ray.y[4] > 0 ? -1 : 1, tau, st);
}

bool closedStateOf(double a, double rc, double th, double camPhi, double lam, double eta, double pth, double nuR, double nuTh, double tau, ClosedState& st) {
    Polar pol;
    Radial rad;
    if (!pol.init(a, lam, eta, th, pth, nuTh) || !rad.init(a, lam, eta, rc)) return false;
    double sc, cc;
    rad.amp(rc, false, sc, cc);
    const double Fc = rad.I0(sc, cc) / rad.pref;
    st.r = rad.rOf(tau, Fc, nuR);
    double dmu, G;
    pol.at(tau, std::sin(th), st.mu, dmu, G);
    phiTimeAt(pol, rad, camInts(rad, Fc, nuR), a, lam, camPhi, Fc, nuR, tau, st.phi, st.t);
    st.sub = rad.sub;
    st.vortical = pol.vort;
    return std::isfinite(st.r + st.mu + st.phi + st.t);
}

}  // namespace blackhole
