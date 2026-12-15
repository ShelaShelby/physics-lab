// Black Hole Lab (0.54.3) physics tests, written before the code (src/blackhole). Independent references only (plan section 5, native/PLAN_BLACKHOLE.md):
//  - special radii: the limits printed in Bardeen, Press & Teukolsky 1972 at a = 0 and a = M (p. 351), their root conditions, Page & Thorne's (15k) form, James et al. (A.6);
//  - the light path at a = 0: critical impact parameter and Luminet 1979's near-critical form (7) and weak limit (p. 229); the closed forms against a direct
//    quadrature of Luminet (3); the integrator (James et al. (A.15)) against the closed forms over the whole range of impact parameters, from several cameras;
//  - conservation laws along integrated rays (null condition, Carter's q) at zero and nonzero spin; a ray integrated back and forth returns to the camera;
//  - the shadow: Perlick & Tsupko's Synge formula (6), (7) and Zeldovich & Novikov's form (3); far away 3 sqrt(3) M / r (their (9), Gralla & Lupsasca 2020b (71));
//    half the sky at 3M (Riazuelo 2019, Fig. 20); the integrator's capture at the formula's edge; the sky map's edge on screen at 1280x800 and 3840x2160;
//  - the hovering camera's blueshift: Riazuelo 2019 Fig. 20 caption and (B19): -0.293, -0.423, -0.553 at 4M, 3M, 2.5M;
//  - repeated images: each further half turn thinner by e^-pi (Gralla & Lupsasca 2020b (43), (72): gamma = pi at a = 0; Luminet (7), (8));
//  - stars: two images on opposite sides, the primary outside the Einstein ring (James et al. section 3.1); magnification = ratio of solid angles by
//    neighbouring rays (Riazuelo (45)-(51)); light conserved over the whole sky;
//  - the flat limit: no hole gives exactly the night sky's own projection (orbit/sky.h skyDirection);
//  - the presets: the saved papers' tables read as received (data/blackhole/arxiv/*.txt.gz), the derived sizes, and agreement with orbit/sky_data.inc and far_masses.h.
//  - 0.55.3, the looks (looks.h): 0.100.2: J15's far view's numbers from James et al. 2015 (the extract; with PL_SOURCES_DIR set, the saved original
//    itself, and every block of the extract found in it); the Film look is gone, an old file's look=film loads as Real (testLookFilmLoad).
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <atomic>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "blackhole/disc.h"
#include "blackhole/elliptic.h"
#include "blackhole/equations_paper.h"
#include "blackhole/gas.h"
#include "blackhole/hot.h"
#include "blackhole/geodesic.h"
#include "blackhole/kerr.h"
#include "blackhole/kerr_closed.h"
#include "blackhole/mino.h"
#include "blackhole/presets.h"
#include "blackhole/schwarzschild.h"
#include "blackhole/spin.h"
#include "blackhole/spin_sky.h"
#include "blackhole/returning.h"
#include "orbit/far_masses.h"
#include "blackhole/lab.h"
#include "orbit/sky.h"
#include "orbit/star_spectra.h"
#include "render/cie1931.h"
#include "blackhole/looks.h"
#include "blackhole/light.h"
#include "blackhole/low_priority.h"
#include "blackhole/tone.h"
#include "blackhole/sky_card.h"
#include "render/shaders.h"
#include "render/async_keyed.h"
#include "orbit/camera_motion.h"
#include "orbit/sky.h"
#include "orbit/units.h"

// 0.55.3: stb_image's zlib reader (static, so it cannot clash with the app's copy) for the saved paper's .txt.gz in the private sources repo
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"

using namespace blackhole;

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL: %s\n", what.c_str()); }
    else if (std::getenv("PL_BH_VERBOSE")) std::printf("ok: %s\n", what.c_str());
}
static std::string f(double v) { char b[64]; std::snprintf(b, sizeof b, "%.10g", v); return b; }
// 0.87.0: the disc's real light (disc.h DiscLightRules) switched off for a block that checks an older rule bit for bit; back as it was at the block's end
struct RealLightOff {
    blackhole::DiscLightRules keep;
    RealLightOff() : keep(blackhole::discLightRules()) { blackhole::discLightRules() = blackhole::DiscLightRules{false, false, false}; }
    ~RealLightOff() { blackhole::discLightRules() = keep; }
};
static const double kPi = 3.14159265358979323846;

static std::string readBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream s; s << in.rdbuf();
    return s.str();
}
// the extract of a saved paper (data/blackhole/arxiv/<paper>.extract.txt: the few lines of its pdftotext text that this test reads, copied exactly; the paper itself is in
// the private sources repo, native/data/SOURCES.md); CR removed (a Windows checkout may add them to text files)
static std::string readExtract(const std::string& rel) {
    std::string t = readBytes(std::string(PL_DATA_DIR) + "/" + rel);
    t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
    return t;
}
static std::string readSrc(const std::string& rel) {
    std::string t = readBytes(std::string(PL_SRC_DIR) + "/" + rel);
    t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
    return t;
}
static std::vector<double> numbersAfter(const std::string& t, const std::string& key, int n) {
    std::vector<double> v;
    const std::size_t at = t.find(key);
    if (at == std::string::npos) return v;
    const char* p = t.c_str() + at + key.size();
    while (static_cast<int>(v.size()) < n && *p && *p != '\n') {
        if ((*p >= '0' && *p <= '9') || (*p == '-' && p[1] >= '0' && p[1] <= '9')) { char* e; v.push_back(std::strtod(p, &e)); p = e; }
        else p++;
    }
    return v;
}

static double angleBetween(const Vec3& a, const Vec3& b) { return std::atan2(length(cross(a, b)), dot(a, b)); }

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testElliptic() {
    // identities of Legendre's F and K (no physics): F(phi, 0) = phi; F(phi, 1) = atanh(sin phi); K(0) = pi/2; F(pi/2, k) = K; F(phi + pi) = F(phi) + 2K
    for (double ph : {0.1, 0.7, 1.2, 1.5}) {
        check(std::fabs(ellF(ph, 0) - ph) < 1e-15, "F(phi,0) = phi at " + f(ph));
        check(std::fabs(ellF(ph, 1) - std::atanh(std::sin(ph))) < 1e-13 * std::atanh(std::sin(ph)), "F(phi,1) = atanh(sin phi) at " + f(ph));
    }
    check(std::fabs(ellK(0) - kPi / 2) < 1e-15, "K(0) = pi/2");
    for (double k : {0.3, 0.9, 0.999999}) {
        check(std::fabs(ellF(kPi / 2, k) - ellK(k)) < 1e-14 * ellK(k), "F(pi/2,k) = K(k), k " + f(k));
        check(std::fabs(ellF(1.0 + kPi, k) - ellF(1.0, k) - 2 * ellK(k)) < 1e-13 * ellK(k), "F(phi+pi) = F(phi) + 2K, k " + f(k));
        // a direct quadrature of the integral (Gauss-Legendre in 400 panels of 5 points)
        const double ph = 1.3, xg[5] = {-0.906179845938664, -0.538469310105683, 0, 0.538469310105683, 0.906179845938664},
                     wg[5] = {0.236926885056189, 0.478628670499366, 0.568888888888889, 0.478628670499366, 0.236926885056189};
        double q = 0;
        for (int i = 0; i < 400; i++) {
            const double a = ph * i / 400, b = ph * (i + 1) / 400;
            for (int j = 0; j < 5; j++) { const double t = 0.5 * (a + b) + 0.5 * (b - a) * xg[j]; q += 0.5 * (b - a) * wg[j] / std::sqrt(1 - k * k * std::sin(t) * std::sin(t)); }
        }
        check(std::fabs(q - ellF(ph, k)) < 1e-11 * q, "F(1.3,k) = quadrature, k " + f(k) + ": " + f(ellF(ph, k)) + " against " + f(q));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testRadii() {
    // BPT p. 351 (and p. 349 under (2.6)): the printed limits
    check(horizon(0) == 2 && horizon(1) == 1, "horizon 2M at a = 0, M at a = M (BPT (2.6))");
    check(std::fabs(staticLimit(1, kPi / 2) - 2) < 1e-15 && std::fabs(staticLimit(0.7, 0) - horizon(0.7)) < 1e-15, "static limit: 2M at the equator for a = M, the horizon at the pole (BPT (2.7))");
    check(std::fabs(photonOrbit(0, true) - 3) < 1e-14 && std::fabs(photonOrbit(0, false) - 3) < 1e-14, "photon orbit 3M at a = 0 (BPT (2.18))");
    check(std::fabs(photonOrbit(1, true) - 1) < 1e-14 && std::fabs(photonOrbit(1, false) - 4) < 1e-14, "photon orbit M and 4M at a = M (BPT (2.18))");
    check(std::fabs(marginallyBound(0, true) - 4) < 1e-14, "marginally bound 4M at a = 0 (BPT (2.19))");
    check(std::fabs(marginallyBound(1, true) - 1) < 1e-14 && std::fabs(marginallyBound(1, false) - 5.83) < 0.005, "marginally bound M and 5.83M at a = M (BPT (2.19), printed to 3 digits): " + f(marginallyBound(1, false)));
    check(std::fabs(innermostStable(0, true) - 6) < 1e-13 && std::fabs(innermostStable(0, false) - 6) < 1e-13, "innermost stable 6M at a = 0 (BPT (2.21))");
    check(std::fabs(innermostStable(1, true) - 1) < 1e-13 && std::fabs(innermostStable(1, false) - 9) < 1e-13, "innermost stable M and 9M at a = M (BPT (2.21))");
    for (double a : {0.0, 0.1, 0.3, 0.5, 0.7, 0.9, 0.99, 0.999}) {
        for (bool pro : {true, false}) {
            const std::string w = std::string(pro ? " prograde" : " retrograde") + " a " + f(a);
            const double rms = innermostStable(a, pro), rph = photonOrbit(a, pro), rmb = marginallyBound(a, pro);
            check(std::fabs(iscoCondition(rms, a, pro)) < 1e-12 * rms * rms, "r_ms is the root of r^2 - 6r +- 8a r^1/2 - 3a^2 (BPT p. 351)" + w);
            check(iscoCondition(rms * 1.01, a, pro) > 0, "orbits just outside r_ms are stable (BPT (2.20))" + w);
            check(std::fabs(photonCondition(rph, a, pro)) < 1e-12 * rph, "r_ph is the root of (2.17)" + w);
            check(std::fabs(iscoPageThorne(pro ? a : -a) - rms) < 1e-12 * rms, "Page & Thorne (15k) gives BPT's r_ms" + w);
            check(horizon(a) <= rph && rph < rmb && rmb < rms, "r+ <= r_ph < r_mb < r_ms (BPT section II)" + w);
        }
        // James et al. (A.6): r1 = 2{1 + cos[2/3 arccos(-a)]}, r2 = 2{1 + cos[2/3 arccos(+a)]} are BPT's prograde and retrograde photon orbits
        const double r1 = 2 * (1 + std::cos(2.0 / 3 * std::acos(-a))), r2 = 2 * (1 + std::cos(2.0 / 3 * std::acos(a)));
        check(std::fabs(r1 - photonOrbit(a, true)) < 1e-14 && std::fabs(r2 - photonOrbit(a, false)) < 1e-14, "J15 (A.6) = BPT (2.18), a " + f(a));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// Luminet (3) integrated directly: phi from u = 0 to u_end of du / sqrt(1/b^2 - u^2 + 2u^3) (M = 1), with u = u_end (1 - w^2) near a turning point
static double quadSweep(double b, double uEnd, bool turning) {
    const auto g = [&](double u) { return 1 / (b * b) - u * u + 2 * u * u * u; };
    const int N = 20000;
    double s = 0;
    for (int i = 0; i < N; i++) {                                  // midpoint in w, u = uEnd (1 - w^2) when it ends at a root, else plain midpoint in u
        const double w = (i + 0.5) / N;
        if (turning) { const double u = uEnd * (1 - w * w); s += 2 * uEnd * w / std::sqrt(g(u)) / N; }
        else { const double u = uEnd * w; s += uEnd / std::sqrt(g(u)) / N; }
    }
    return s;
}

static void testLightPath() {
    const double bc = criticalImpact();
    check(std::fabs(bc - 3 * std::sqrt(3.0)) < 1e-15, "b_c = 3 sqrt(3) M (Luminet p. 229, Gralla & Lupsasca 2020b (71))");
    std::printf("info: Luminet 1979 p. 229 prints b_c = 3 sqrt(3) M = 5.19695 M; 3 sqrt(3) = %.6f (the printed decimal is off in the 4th place)\n", bc);
    // the closed forms against Luminet (3) integrated directly
    for (double b : {5.3, 6.0, 10.0, 100.0}) {
        const double P = periastron(b), phiInf = (deflectionFar(b) + kPi) / 2;
        check(std::fabs(b * b - P * P * P / (P - 2)) < 1e-12 * b * b, "periastron solves b^2 = P^3 / (P - 2M) (Luminet (5)), b " + f(b));
        const double q = quadSweep(b, 1 / P, true);
        check(std::fabs(q - phiInf) < 2e-6 * phiInf, "Luminet (6) against a quadrature of (3), b " + f(b) + ": " + f(phiInf) + " against " + f(q));
    }
    for (double rO : {2.5, 3.0, 4.0, 20.0}) {
        for (double frac : {0.2, 0.6, 0.95}) {                     // outward rays with b < b_c: Gralla & Lupsasca case (3)
            const double b = frac * bc, psi = std::asin(b * std::sqrt(1 - 2 / rO) / rO);
            const Bend B = bendFromCamera(rO, psi);
            const double q = quadSweep(b, 1 / rO, false);
            check(!B.captured && std::fabs(B.dphi - q) < 1e-7 * q, "GL case (3) against a quadrature, rO " + f(rO) + " b " + f(b) + ": " + f(B.dphi) + " against " + f(q));
        }
    }
    // near-critical: b = b_c + 3.4823 M e^-mu (Luminet (7)); the coefficient is printed to 5 digits
    for (double d : {1e-4, 1e-6, 1e-8}) {
        const double mu = deflectionFar(bc + d), pred = 3.4823 * std::exp(-mu);
        check(std::fabs(pred - d) < 3e-5 * d + 10 * d * d, "b - b_c = 3.4823 e^-mu (Luminet (7)) at b - b_c = " + f(d) + ": " + f(pred));
    }
    // weak field: mu -> 4M/P (Luminet p. 229); the next term is of order (M/P)^2, so mu P / 4 - 1 is of order M/P
    double last = 1;
    for (double P : {1e3, 1e5, 1e7}) {
        const double b = std::sqrt(P * P * P / (P - 2)), mu = deflectionFar(b), e = std::fabs(mu * P / 4 - 1);
        check(e < 5 / P && e < last, "mu -> 4M/P far out (Luminet p. 229), P " + f(P) + ": mu P/4 - 1 = " + f(e));
        last = e;
    }
}

// a = 0 integrator against the closed form, from several cameras, in tilted planes
static void testIntegratorVsClosed() {
    KerrBL bl(0);
    double worst = 0;
    int n = 0;
    for (double rO : {2.2, 2.5, 3.0, 3.5, 6.0, 30.0, 1000.0}) {
        Camera cam; cam.r = rO;
        const double edge = kPi - shadowAngle(rO);
        for (int i = 0; i < 40; i++) {
            const double x = edge * std::pow(1e-4, i / 39.0);          // from psi = 0 to 1e-4 rad from the shadow's edge
            const double psi = edge - x, tilt = 0.37 + 0.9 * i;
            const Vec3 look{std::cos(psi), std::sin(psi) * std::sin(tilt), std::sin(psi) * std::cos(tilt)};   // (N_r, N_theta, N_phi)
            const RayEnd e = trace(bl, cam, look);
            const Bend B = bendFromCamera(rO, psi);
            if (e.kind != RayEnd::Sky || B.captured) { check(false, "a ray outside the shadow escapes, rO " + f(rO) + " psi " + f(psi)); continue; }
            // closed form in the camera's Cartesian frame at (r, pi/2, 0): e_r = x, e_theta = -z, e_phi = y
            const Vec3 er{1, 0, 0}, lk{look.x, look.z, -look.y};
            const Vec3 d = bentDirection(er, lk, look.x, B.dphi);
            const double ang = angleBetween(d, e.dir), tol = 2e-8 + 1e-11 / x;   // the closed form's rounding grows as 1/x near the edge (b - b_c ~ x)
            worst = std::max(worst, ang / tol);
            n++;
            if (ang > tol) check(false, "integrator = closed form, rO " + f(rO) + " psi " + f(psi) + " x " + f(x) + ": " + f(ang) + " rad apart");
        }
    }
    check(n == 280, "integrator against the closed form: all rays compared");
    std::printf("info: integrator against the closed form: %d rays, worst difference %.3g of its limit (2e-8 + 1e-11/x rad)\n", n, worst);
}

static void testCaptureEdge() {
    KerrBL bl(0);
    for (double rO : {2.2, 2.5, 3.0, 4.0, 10.0, 100.0}) {
        Camera cam; cam.r = rO;
        const double edge = kPi - shadowAngle(rO);
        for (double eps : {1e-3, 1e-6}) {
            const RayEnd in = trace(bl, cam, Vec3{std::cos(edge + eps), 0, std::sin(edge + eps)});
            const RayEnd out = trace(bl, cam, Vec3{std::cos(edge - eps), 0, std::sin(edge - eps)});
            check(in.kind == RayEnd::Horizon, "integrator: a ray " + f(eps) + " rad inside Synge's edge falls in, rO " + f(rO));
            check(out.kind == RayEnd::Sky, "integrator: a ray " + f(eps) + " rad outside Synge's edge escapes, rO " + f(rO));
        }
    }
    // far away: b_c from the integrator (a ray at b = b_c (1 -+ 1e-6) seen from 1e4 M)
    Camera far; far.r = 1e4;
    for (double s : {-1.0, 1.0}) {
        const double b = criticalImpact() * (1 + s * 1e-6), psi = kPi - std::asin(b * std::sqrt(1 - 2 / far.r) / far.r);
        const RayEnd e = trace(bl, far, Vec3{std::cos(psi), 0, std::sin(psi)});
        check(e.kind == (s < 0 ? RayEnd::Horizon : RayEnd::Sky), std::string("integrator: b = b_c ") + (s < 0 ? "- " : "+ ") + "1e-6 is " + (s < 0 ? "captured" : "not captured"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testConservation() {
    for (double a : {0.0, 0.5, 0.9, 0.999}) {
        KerrBL bl(a);
        // the hand-written derivatives against finite differences of H (A.15)
        {
            const double b = 2.1, q = 7.3, y[5] = {5.5, 1.1, 0.3, 0.4, -1.2};
            Ray ray; ray.n = 5; ray.c[0] = b; ray.c[1] = q;
            double dy[5]; bl.rhs(ray, y, dy);
            const auto H = [&](int i, double h) { double z[5]; std::copy(y, y + 5, z); z[i] += h; return bl.hamiltonian(b, q, z); };
            const double h = 1e-6;
            const double dHr = (H(0, h) - H(0, -h)) / (2 * h), dHt = (H(1, h) - H(1, -h)) / (2 * h);
            const double dHpr = (H(3, h) - H(3, -h)) / (2 * h), dHpt = (H(4, h) - H(4, -h)) / (2 * h);
            const double dHb = (bl.hamiltonian(b + h, q, y) - bl.hamiltonian(b - h, q, y)) / (2 * h);
            check(std::fabs(dy[3] - dHr) < 1e-7 && std::fabs(dy[4] - dHt) < 1e-7, "dp/dzeta = dH/dx (A.15), a " + f(a));
            check(std::fabs(dy[0] + dHpr) < 1e-7 && std::fabs(dy[1] + dHpt) < 1e-7 && std::fabs(dy[2] + dHb) < 1e-7, "dx/dzeta = -dH/dp, dphi/dzeta = -dH/db (A.15), a " + f(a));
        }
        double worstH = 0, worstQ = 0, worstBack = 0;
        int rays = 0;
        for (double r : {4.0, 8.0, 30.0})
            for (double th : {0.6, 1.2, kPi / 2})
                for (int k = 0; k < 6; k++) {
                    Camera cam; cam.r = r; cam.theta = th;
                    const double u = 0.3 + 1.1 * k, v = 2.0 + 0.7 * k;
                    const Vec3 look{std::cos(u), std::sin(u) * std::cos(v), std::sin(u) * std::sin(v)};
                    std::vector<double> path;
                    Ray ray;
                    if (!bl.launch(cam, look, ray)) continue;
                    trace(bl, cam, look, {}, &path);
                    for (std::size_t i = 0; i + 5 <= path.size(); i += 5) {
                        if (path[i] > 1e4) break;
                        worstH = std::max(worstH, std::fabs(bl.nullCondition(ray, &path[i])));
                        worstQ = std::max(worstQ, std::fabs(bl.carterQ(ray.c[0], &path[i]) - ray.c[1]) / std::max(1.0, std::fabs(ray.c[1])));
                    }
                    // integrate back 30 M of zeta-time and forward again: back at the camera
                    Ray r2 = ray;
                    integrateSpan(bl, r2, -std::min(30.0, 0.5 * r), {});
                    integrateSpan(bl, r2, std::min(30.0, 0.5 * r), {});
                    worstBack = std::max({worstBack, std::fabs(r2.y[0] - ray.y[0]) / ray.y[0], std::fabs(r2.y[1] - ray.y[1]), std::fabs(r2.y[2] - ray.y[2])});
                    rays++;
                }
        check(rays == 54, "conservation: all rays launched, a " + f(a));
        check(worstH < 1e-9, "null condition along the rays (A.15), a " + f(a) + ": worst " + f(worstH));
        check(worstQ < 1e-9, "Carter's q from (theta, p_theta) stays the ray's q (A.12), a " + f(a) + ": worst " + f(worstQ));
        check(worstBack < 1e-8, "a ray integrated back and forward returns to the camera, a " + f(a) + ": worst " + f(worstBack));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testShadow() {
    const double bc = criticalImpact();
    for (double r : {1e4, 1e6, 1e8}) check(std::fabs(shadowAngle(r) * r / bc - 1) < 2 / r, "far away alpha_sh -> 3 sqrt(3) M / r (Perlick & Tsupko (9)), r " + f(r));
    check(std::fabs(shadowAngle(3) - kPi / 2) < 1e-15, "at the photon orbit the shadow is exactly half the sky (Riazuelo Fig. 20; Perlick & Tsupko (7))");
    for (double r : {2.01, 2.3, 2.9, 3.1, 4.0, 6.0, 30.0, 1e3}) {
        const double a = shadowAngle(r), zn = shadowAngleZN(r);
        check(std::fabs(a - zn) < 1e-13, "Synge (6), (7) = Zeldovich-Novikov (3), r " + f(r));
        check(std::fabs(std::sin(a) - bc * std::sqrt(1 - 2 / r) / r) < 1e-15 && (r < 3) == (a > kPi / 2), "Synge's sine and branch (Perlick & Tsupko (6), (7)), r " + f(r));
    }
    // the sky map's edge on screen: the hole at the middle of the picture, its edge at alpha_sh K pixels from the middle (K = hypot(W, H) / 2 / 1.75, sky.cpp)
    for (int sz = 0; sz < 2; sz++) {
        const double W = sz ? 3840 : 1280, H = sz ? 2160 : 800, K = std::hypot(W, H) / 2 / 1.75;
        for (double rO : {2.8, 3.0, 27.0, 1000.0}) {                 // (inside about 2.75M the shadow reaches past the map's 100 degrees)
            LensTable T(rO);
            Vec3 mid;
            orbit::skyDirection(W / 2, H / 2, W, H, 1, 0, 1, 0, mid);
            LensView V(T, mid, W, H, 1, 0, 1, 0);
            // along the diagonal from the middle to a corner the angle from the middle is t * 1.75 rad
            double lo = 0, hi = 0.99999;                          // shadow at lo, sky at hi
            Vec3 d;
            const auto at = [&](double t) { return V.pixel(W / 2 + t * W / 2, H / 2 + t * H / 2, d); };
            check(at(lo) == 1 && at(hi) == 0, "the middle is shadow and the corner sky, rO " + f(rO));
            for (int i = 0; i < 100; i++) { const double m = 0.5 * (lo + hi); (at(m) == 1 ? lo : hi) = m; }
            const double err = (lo * 1.75 - shadowAngle(rO)) * K;
            check(std::fabs(err) < 1e-6, "the map's shadow edge is at Synge's angle to 1e-6 pixel, " + f(W) + "x" + f(H) + " rO " + f(rO) + ": " + f(err));
        }
    }
}

static void testShift() {
    // Riazuelo Fig. 20 caption: z_grav ~ -0.293, -0.423, -0.553 at r = 4M, 3M, 2.5M ((B19): z = -1 + (1 - 2M/r)^(1/2)); f_c/f' = 1/(1 + z)
    const double r[3] = {4, 3, 2.5}, z[3] = {-0.293, -0.423, -0.553};
    for (int i = 0; i < 3; i++) {
        const double s = hoverShift(0, r[i], kPi / 2, 1.7);
        check(std::fabs((1 / s - 1) - z[i]) < 5e-4, "hovering blueshift at " + f(r[i]) + "M (Riazuelo Fig. 20): z = " + f(1 / s - 1));
        LensTable T(r[i]);
        Vec3 h{1, 0, 0};
        LensView V(T, h, 100, 100, 1, 0, 1, 0);
        check(std::fabs(V.shift() - s) < 1e-15, "the sky map returns the camera's shift apart, r " + f(r[i]));
    }
}

// 0.84.0: the camera's own shift, drawn (lab.h cameraShift, discLightSeen, starSeen). The camera is held at a fixed distance: at spin 0 a static observer,
// round a spinning hole a FIDO (J15 (A.3)). For a ray with axial angular momentum b (p_t = -1) it sees f_c/f' = (1 - b omega) / alpha (J15 (A.16), beta = 0).
static void testCameraShift() {
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    // a = 0: the textbook static observer, (1 - 2M/r)^(-1/2) for every ray (R19 (B19): z_grav = -1 + (1 - 2M/r)^(1/2))
    double w0 = 0;
    for (double r : {kDistMin, 2.5, 3.0, 4.0, 6.0, 10.0, 50.0, kDistMax})
        for (double b : {-5.0, 0.0, 3.0}) {
            setDistance(s, r);
            w0 = std::max(w0, std::fabs(heldCameraShift(s, b) * std::sqrt(1 - 2 / r) - 1));
        }
    check(w0 < 1e-14, "a = 0: the camera's f_c/f' = (1 - 2M/r)^(-1/2) at 2.2 to 1000 M, the same for every b: " + f(w0));
    // R19 Figure 20's caption (data/blackhole/arxiv/1511.06025_riazuelo2019.txt.gz, read in the saved text): z_grav "≃ -0.293, ≃ -0.423 and ≃ -0.553" at r = 4M, 3M, 2.5M
    {   const double r[3] = {4, 3, 2.5}, z[3] = {-0.293, -0.423, -0.553};
        for (int i = 0; i < 3; i++) {
            setDistance(s, r[i]);
            check(std::fabs((1 / heldCameraShift(s, 0) - 1) - z[i]) < 5e-4, "R19 Fig. 20 caption at " + f(r[i]) + " M: z = " + f(1 / heldCameraShift(s, 0) - 1)); } }
    // spin: J15 (A.16) against the FIDO built from the Boyer-Lindquist metric in its textbook form (not J15's alpha, omega, varpi): g_tt = -(1 - 2r/rho^2),
    // g_tphi = -2ar sin^2 / rho^2, g_phiphi = (r^2 + a^2 + 2a^2 r sin^2 / rho^2) sin^2; the FIDO turns at omega = -g_tphi / g_phiphi (u_phi = 0), u . u = -1;
    // the energy it measures, -p . u with p_t = -1, p_phi = b
    double wk = 0, wb = 0, wl = 0;
    for (double a : {0.3, 0.9, kSpinTop})
        for (double r : {kDistMin, 3.0, 10.0, 100.0})
            for (double th : {0.1, kPi / 4, kPi / 2, 2.5})
                for (double b : {-6.0, -1.0, 0.0, 2.0, 7.0}) {
                    const double c = std::cos(th), sn = std::sin(th), rho2 = r * r + a * a * c * c;
                    const double gtt = -(1 - 2 * r / rho2), gtp = -2 * a * r * sn * sn / rho2, gpp = (r * r + a * a + 2 * a * a * r * sn * sn / rho2) * sn * sn;
                    const double om = -gtp / gpp, ut = 1 / std::sqrt(-(gtt + 2 * om * gtp + om * om * gpp)), up = om * ut;
                    const double E = -(-1 * ut + b * up);
                    Settings q = s; setSpin(q, a); setDistance(q, r); q.pitch = th;
                    wk = std::max(wk, std::fabs(heldCameraShift(q, b) / E - 1));
                    wl = std::max(wl, std::fabs(gtp * ut + gpp * up) / ut);
                    if (b == 0) wb = std::max(wb, std::fabs(heldCameraShift(q, 0) * kerrMetric(a, r, th).alpha - 1));
                }
    check(wk < 1e-12, "spin: the camera's f_c/f' = the FIDO's -p . u from the metric's textbook form, a 0.3 to 0.99, r 2.2 to 100 M, four theta, five b: " + f(wk));
    check(wl < 1e-12, "that observer has no angular momentum (u_phi = 0: a FIDO, J15 (A.3)): " + f(wl));
    check(wb < 1e-14, "spin: b = 0 gives 1 / alpha: " + f(wb));
    {   Settings q = s; setSpin(q, 0.9); setDistance(q, 3); q.pitch = kPi / 2;
        check(heldCameraShift(q, 4) < heldCameraShift(q, 0) && heldCameraShift(q, -4) > heldCameraShift(q, 0), "spin: light coming round with the turning space (b > 0) is less blue, against it more blue");
    }
    // the disc's light: colour temperature g (against far away) x f_c/f' x T; all light (bolometric) by f^4; the eye's light by the black body at that temperature
    {   Settings q = s; setSpin(q, 0.9); setDistance(q, 5); q.pitch = 1.2;
        const RealLightOff off;                                            // (0.87.0: the camera's rule of 0.84.0, the real light off)
        for (double b : {-3.0, 0.0, 5.0}) {
            DiscPixel e, o;
            discLightSeen(q, 8, 1.1, b, e);
            const double fc = heldCameraShift(q, b), T = discPhys(q).temperature(8);
            check(e.T == T && std::fabs(e.Tobs / (1.1 * fc * T) - 1) < 1e-15 && e.rgb == blackBodyLinearFast(e.Tobs) && e.Y == visibleVsSunFast(e.Tobs), "the disc seen with b = " + f(b) + ": T_obs = g f T");
            Settings qa = q; qa.allLight = true;
            discLightSeen(qa, 8, 1.1, b, e); discLight(qa, 8, 1.1, o);
            check(std::fabs(e.Y / o.Y / std::pow(fc, 4) - 1) < 1e-12, "all light: the camera makes it f^4 brighter (" + f(e.Y / o.Y) + ")");
        } }
    // the CPU reference picture at spin 0: every disc pixel's T_obs = g x f_c/f' x T(r), from the closest distance to 1000 M
    for (double r : {kDistMin, 6.0, 50.0}) {
        Settings q = s; setDistance(q, r); setFov(q, kFovMax); q.pitch = 80 * kPi / 180;
        const DiscTable T(q.dist);
        const HoleView v = holeView(q, 320, 200, 160, 100);
        const double fc = 1 / std::sqrt(1 - 2 / r);
        long n = 0; double w = 0;
        for (int j = 0; j < 200; j += 4)
            for (int i = 0; i < 320; i += 4) {
                const DiscPixel p = discPixel(T, q, v, i + 0.5, j + 0.5);
                if (p.hit.order < 0) continue;
                n++;
                w = std::max(w, std::fabs(p.Tobs / (p.hit.g * fc * p.fcol * discPhys(q).temperature(p.hit.r)) - 1));   // (0.87.0: times f_col, R9)
            }
        check(n > 20 && w < 1e-13, "the reference picture at " + f(r) + " M: each of " + std::to_string(n) + " disc pixels at g f T (" + f(w) + ")");
    }
    // at 1000 M the factor tends to 1 (1.001): each disc pixel's light near 0.83.0's (g T alone). A relative change d of a channel's linear light moves the
    // camera curve's output by at most 2 d (tone.h, eq. (4): d ln out / d ln in < 2) and its sRGB code by at most 255 d / 2.4 levels (IEC 61966-2-1's power
    // part; the linear part moves less): the Vulkan limit of 8 levels holds for d < 8 x 2.4 / (2 x 255) = 3.76 %. (First written as 0.5 %, not derived:
    // the cool outer disc's blue channel moves 0.79 %; REPORT 0.84.0.)
    {   Settings q = s; setDistance(q, kDistMax); setFov(q, 2); q.pitch = 80 * kPi / 180;
        const DiscTable T(q.dist);
        const HoleView v = holeView(q, 320, 200, 160, 100);
        long n = 0; double w = 0;
        for (int j = 0; j < 200; j += 4)
            for (int i = 0; i < 320; i += 4) {
                const DiscPixel p = discPixel(T, q, v, i + 0.5, j + 0.5);
                if (p.hit.order < 0) continue;
                DiscPixel old;
                discLight(q, p.hit.r, p.hit.g, p.mu, old);                      // (0.87.0: at the pixel's own emission angle, as the pixel)
                n++;
                for (int k = 0; k < 3; k++) if (old.rgb[std::size_t(k)] > 0) w = std::max(w, std::fabs(p.rgb[std::size_t(k)] / old.rgb[std::size_t(k)] - 1));
            }
        check(n > 20 && w < 8 * 2.4 / (2 * 255.0), "1000 M: the disc within 3.76 % of 0.83.0's light, under 8 levels (" + f(w) + ", " + std::to_string(n) + " pixels)");
    }
    // 0.115.0, written before the code (it did not compile on 0.114.0): a star is its Pickles (1998) spectrum (orbit/star_spectra.h) seen as
    // S_f(lambda) = f^5 S(f lambda): I_nu / nu^3 is invariant, so I_lambda(lambda) = f^5 I_lambda,emitted(f lambda) (a black body at T becomes one at f T).
    // The reference: the shifted spectrum summed here over the CIE 1931 rows (render/cie1931.h), from the saved 32-bit values (orbit::picklesValue), the
    // mix to the B-V and the Planck tails at Teff written again here. Until 0.114.0: a black body at the Ballesteros temperature (testCameraShift's old part).
    {   const auto planck = [](double lA, double T) { const double h = 6.62607015e-34, c = 299792458.0, k = 1.380649e-23, l = lA * 1e-10; return 1 / (std::pow(l, 5) * std::expm1(h * c / (l * k * T))); };
        const auto F = [&](int i, double lA) {   // the saved spectrum, the tails outside 1150-24950 A
            const orbit::PicklesTemplate& P = orbit::picklesTemplate(i);
            if (lA < 1150 || lA > 24950) {
                double m = 0, p = 0;
                for (int k = 0; k < orbit::picklesPoints(); k++) {
                    const double l = 1150 + 5.0 * k;
                    if (lA < 1150 ? l <= 1300 : (l >= 24500 && l <= 24950)) { m += std::max(0.0f, orbit::picklesValue(i, k)); p += planck(l, P.teffK); }
                }
                return m / p * planck(lA, P.teffK);
            }
            const double u = (lA - 1150) / 5; const int k = std::min(static_cast<int>(u), 4769);
            return orbit::picklesValue(i, k) + (u - k) * (static_cast<double>(orbit::picklesValue(i, k + 1)) - orbit::picklesValue(i, k));
        };
        // f^4 x the sum over the spectrum's 5 A points L of S(L) x the observer at L / f (linear between its 1 nm rows here) x 0.5 nm
        const auto xyz = [&](double bv, double fc) {
            int j = 1; while (j < orbit::picklesCount() - 1 && orbit::picklesTemplate(j).bv < bv) j++;
            const orbit::PicklesTemplate &P = orbit::picklesTemplate(j - 1), &Q = orbit::picklesTemplate(j);
            const double w = (std::pow(10.0, -0.4 * (bv - 2.5 * std::log10(6.13268e-9 / 3.62708e-9))) - P.meanB / P.meanV) / (Q.meanB / Q.meanV - P.meanB / P.meanV);
            std::array<double, 3> x{0, 0, 0};
            for (long k = static_cast<long>(std::ceil(720 * fc)); k <= static_cast<long>(std::floor(1660 * fc)); k++) {
                const double L = 5.0 * k, nm = L / (10 * fc);
                if (nm < 360 || nm > 830) continue;
                const double S = (1 - w) / P.meanV * F(j - 1, L) + w / Q.meanV * F(j, L);
                const int i = std::min(static_cast<int>(nm - 360), 469);
                const double t = nm - 360 - i;
                for (int a = 0; a < 3; a++) x[std::size_t(a)] += S * (cie::kCmf[i][a] + t * (cie::kCmf[i + 1][a] - cie::kCmf[i][a]));
            }
            for (double& v : x) v *= std::pow(fc, 4) * 0.5;
            return x;
        };
        const orbit::Sky& S = orbit::skyData();
        bool rest = true;
        for (int k = 0; k < orbit::kSkyColourBuckets; k++) {
            const StarSeen one = starSeen(orbit::bucketBV(k), 1.0), tb = starSeenBucket(k, 1.0);
            for (int a = 0; a < 3; a++) rest = rest && static_cast<float>(one.linearRgb[std::size_t(a)]) == S.linearColours[std::size_t(k)][std::size_t(a)] && tb.linearRgb == one.linearRgb;
            rest = rest && one.rgb == S.colours[std::size_t(k)] && tb.rgb == one.rgb && one.dmag == 0 && one.vRatio == 1 && one.boloRatio == 1 && tb.dmag == 0 && tb.vRatio == 1;
        }
        check(rest, "a star at f = 1 is unchanged: the catalogue's own colour, dmag 0 (all 12 buckets, direct and table)");
        double worstC = 0, worstV = 0, worstTc = 0, worstTv = 0;
        for (double bv : {-0.30, -0.091, 0.20, 0.65, 1.50}) {
            const std::array<double, 3> x1 = xyz(bv, 1.0);
            const StarSeen r1 = starSeen(bv, 1.0);
            for (double fc : {0.5, 0.7, 0.95, 1.05, 1.4, 2.0, 3.3, 5.0, 8.9}) {
                const StarSeen q = starSeen(bv, fc);
                const std::array<double, 3> x = xyz(bv, fc);
                const std::array<double, 3> u = orbit::unitLinearRgb(x);
                for (int a = 0; a < 3; a++) worstC = std::max(worstC, std::fabs(q.linearRgb[std::size_t(a)] - u[std::size_t(a)]));
                worstV = std::max(worstV, std::fabs(q.vRatio / (x[1] / x1[1]) - 1));
                check(std::fabs(q.dmag + 2.5 * std::log10(q.vRatio)) < 1e-12 && std::fabs(q.boloRatio / std::pow(fc, 4) - 1) < 1e-14, "f = " + f(fc) + ": dmag = -2.5 log10 vRatio, whole light f^4");
                if (fc == 1.4 || fc == 0.7) std::printf("  B-V %+.3f, f %.1f: blue/red %.3f (at rest %.3f), dmag %+.3f\n", bv, fc, q.linearRgb[2] / q.linearRgb[0], r1.linearRgb[2] / r1.linearRgb[0], q.dmag);
            }
        }
        check(worstC < 1e-9 && worstV < 1e-9, "starSeen: the CIE sums of f^5 S(f lambda), redshift and blueshift (colour " + f(worstC) + ", V light " + f(worstV) + ")");
        for (int k = 0; k < orbit::kSkyColourBuckets; k++)
            for (double fc = 0.3; fc < 14; fc *= 1.0937) {
                const StarSeen d = starSeen(orbit::bucketBV(k), fc), t = starSeenBucket(k, fc);
                for (int a = 0; a < 3; a++) worstTc = std::max(worstTc, std::fabs(t.linearRgb[std::size_t(a)] - d.linearRgb[std::size_t(a)]));
                worstTv = std::max(worstTv, d.vRatio > 1e-200 ? std::fabs(t.vRatio / d.vRatio - 1) : t.vRatio);
            }
        check(worstTc < 1e-4 && worstTv < 1e-4, "starSeenBucket's table within 1e-4 of starSeen, f 0.3 to 14 (colour " + f(worstTc) + ", V light " + f(worstTv) + ")");
        check(starSeen(-0.30, 1.4).dmag < 0 && starSeen(1.5, 1.4).dmag < 0 && starSeen(0.65, 0.7).dmag > 0, "brighter falling in (f 1.4), fainter climbing out (f 0.7)");
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testRepeatedImages() {
    for (double rO : {10.0, 1000.0}) {
        LensTable T(rO);
        const Vec3 hole{0, 0, -1};
        // a small patch of sky across chi = pi/2: each image is the band between the images of its two edges; widths in psi
        std::vector<StarImage> a, b;
        const double chi0 = kPi / 2 - 0.005, chi1 = kPi / 2 + 0.005;
        starImages(T, hole, Vec3{std::sin(chi0), 0, std::cos(chi0)}, 0, 1e9, a);
        starImages(T, hole, Vec3{std::sin(chi1), 0, std::cos(chi1)}, 0, 1e9, b);
        check(a.size() >= 6 && b.size() >= 6, "at least six images of each edge, rO " + f(rO));
        if (a.size() < 6 || b.size() < 6) continue;
        for (int j = 3; j <= 4; j++) {
            const double wj = std::fabs(a[j].psi - b[j].psi), wn = std::fabs(a[j + 1].psi - b[j + 1].psi), ratio = wn / wj;
            check(std::fabs(ratio / std::exp(-kPi) - 1) < 2e-3, "each further image thinner by e^-pi (Gralla & Lupsasca 2020b (43), (72)), rO " + f(rO) + " image " + f(j + 1) + ": ratio " + f(ratio));
        }
    }
    // a patch elsewhere: a full turn later (same side) thinner by e^-2pi (Luminet (7), (8)); the law holds as b -> b_c, so images 4 and 6 (b - b_c ~ 1e-5),
    // from cameras near enough that image 6 lies more than 1e-9 rad from the edge (the closed form's floor)
    for (double rO : {6.0, 10.0}) {
        LensTable T(rO);
        const Vec3 hole{0, 0, -1};
        std::vector<StarImage> c, d;
        starImages(T, hole, Vec3{std::sin(2.0), 0, std::cos(2.0)}, 0, 1e9, c);
        starImages(T, hole, Vec3{std::sin(2.01), 0, std::cos(2.01)}, 0, 1e9, d);
        if (c.size() >= 7 && d.size() >= 7) {
            const double ratio = std::fabs(c[6].psi - d[6].psi) / std::fabs(c[4].psi - d[4].psi);
            check(std::fabs(ratio / std::exp(-2 * kPi) - 1) < 2e-3, "one more turn: thinner by e^-2pi (Luminet (8)), rO " + f(rO) + ": " + f(ratio));
        } else check(false, "seven images of a star at chi = 2, rO " + f(rO));
    }
}

static void testStars() {
    for (double rO : {2.6, 6.0, 27.0, 300.0}) {
        LensTable T(rO);
        const Vec3 hole{0.6, 0.8, 0};
        const Vec3 er = hole * -1.0;
        // the Einstein ring: dphi = pi
        double lo = 0, hi = T.edge();
        for (int i = 0; i < 200; i++) { const double m = 0.5 * (lo + hi); (bendFromCamera(rO, m).dphi < kPi ? lo : hi) = m; }
        const double ring = lo;
        for (double chi : {0.5, 2.0, 2.9, 3.1}) {
            const Vec3 side{0, 0, 1};
            const Vec3 s = er * std::cos(chi) + side * std::sin(chi);
            std::vector<StarImage> im;
            starImages(T, hole, s, 0, 1e9, im);
            check(im.size() >= 2, "a star has at least two images, rO " + f(rO) + " chi " + f(chi));
            if (im.size() < 2) continue;
            const double s0 = dot(im[0].dir, side), s1 = dot(im[1].dir, side);
            check(s0 > 0 && s1 < 0, "primary and secondary on opposite sides of the hole (James et al. 3.1), rO " + f(rO) + " chi " + f(chi));
            check(im[0].psi < ring && im[1].psi > ring, "the primary outside the Einstein ring, the secondary inside, rO " + f(rO) + " chi " + f(chi));
            // every image maps back to the star (closed form)
            for (const auto& g : im) {
                const Bend B = bendFromCamera(rO, g.psi);
                const Vec3 d = bentDirection(er, g.dir, std::cos(g.psi), B.dphi);
                if (angleBetween(d, s) > 1e-9 * std::max(1.0, 1e-6 / (T.edge() - g.psi))) check(false, "image " + f(g.order) + " maps back onto its star, rO " + f(rO) + ": " + f(angleBetween(d, s)));
            }
            // the magnification against Riazuelo (45)-(51): the solid angles of three neighbouring rays, before and after
            for (std::size_t j = 0; j < std::min<std::size_t>(im.size(), 4); j++) {
                const Vec3 n = im[j].dir, n0 = std::fabs(n.x) < 0.5 ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
                const Vec3 p1 = cross(n, n0) * (1 / length(cross(n, n0))), p2 = cross(n, p1);
                const double dl = 1e-3 * std::min(0.1, T.edge() - im[j].psi);   // central differences: error (dl / x)^2
                const auto map = [&](const Vec3& v0) {
                    const Vec3 v = v0 * (1 / length(v0));
                    const double c = dot(v, er), ps = std::atan2(length(cross(v, er)), c);
                    return bentDirection(er, v, c, bendFromCamera(rO, ps).dphi);
                };
                const Vec3 a1 = map(n + p1 * dl), b1 = map(n - p1 * dl), a2 = map(n + p2 * dl), b2 = map(n - p2 * dl);
                const double Om = dl * dl;                                                   // n . (dl p1 x dl p2)
                const double OmS = std::fabs(dot(map(n), cross(a1 - b1, a2 - b2))) / 4;
                const double fNum = Om / OmS;
                check(std::fabs(fNum / im[j].magnification - 1) < 1e-4, "magnification = ratio of solid angles (Riazuelo (51)), rO " + f(rO) + " chi " + f(chi) + " image " + f(static_cast<double>(j)) + ": " + f(im[j].magnification) + " against " + f(fNum));
            }
        }
        // light conserved: the images of the whole sky cover the camera's sky outside the shadow, Sum_j Int f_j dOmega* = 4 pi - 2 pi (1 - cos alpha_sh)
        const int N = 3000;
        double sum = 0;
        for (int i = 0; i < N; i++) {
            const double chi = kPi * (i + 0.5) / N;
            std::vector<StarImage> im;
            starImages(T, hole, er * std::cos(chi) + Vec3{0, 0, 1} * std::sin(chi), 0, 1e9, im);
            double fs = 0;
            for (const auto& g : im) fs += g.magnification;
            sum += 2 * kPi * std::sin(chi) * fs * kPi / N;
        }
        const double want = 4 * kPi - 2 * kPi * (1 - std::cos(shadowAngle(rO)));
        check(std::fabs(sum / want - 1) < 1e-4, "light conserved: the bent sky covers the sky outside the shadow, rO " + f(rO) + ": " + f(sum) + " against " + f(want));
    }
    // the images and the sky map agree: the map at an image's pixel looks at its star (to the table's accuracy)
    {
        const double W = 1280, H = 800;
        Vec3 mid; orbit::skyDirection(W / 2, H / 2, W, H, 1, 0, 1, 0, mid);
        LensTable T(27);
        LensView V(T, mid, W, H, 1, 0, 1, 0);
        const Vec3 er = mid * -1.0, side{0, 0, 1};
        double worst = 0;
        for (double chi : {2.9, 3.0, 3.1}) {
            const Vec3 s = er * std::cos(chi) + side * std::sin(chi);
            std::vector<StarImage> im;
            starImages(T, mid, s, 0, 1e9, im);
            for (std::size_t j = 0; j < std::min<std::size_t>(im.size(), 3); j++) {
                double X, Y; Vec3 d;
                if (!orbit::skyScreen(im[j].dir, W, H, 1, 0, 1, 0, X, Y) || V.pixel(X, Y, d) != 0) { check(false, "image on the map"); continue; }
                worst = std::max(worst, angleBetween(d, s) * std::exp(-kPi * static_cast<double>(j)));   // a further image is magnified less: its sky moves e^pi more per pixel
            }
        }
        check(worst < 1e-6, "the sky map at a star's image looks at the star: worst " + f(worst) + " rad (scaled by e^-pi per image)");
    }
}

static void testFlatLimit() {
    const double W = 1280, H = 800, ca = std::cos(0.4), sa = std::sin(0.4), cb = std::cos(-0.3), sb = std::sin(-0.3);
    LensTable none(1e301);
    Vec3 hole; orbit::skyDirection(700, 300, W, H, ca, sa, cb, sb, hole);
    LensView V(none, hole, W, H, ca, sa, cb, sb);
    LensTable farT(1e9);
    LensView F(farT, hole, W, H, ca, sa, cb, sb);
    const double K = std::hypot(W, H) / 2 / 1.75;
    bool same = true;
    double worst = 0;
    for (int y = 0; y < 800; y += 7)
        for (int x = 0; x < 1280; x += 7) {
            Vec3 a, b, c;
            const bool ok = orbit::skyDirection(x + 0.5, y + 0.5, W, H, ca, sa, cb, sb, a);
            const int k = V.pixel(x + 0.5, y + 0.5, b);
            if (!ok || k != 0 || a.x != b.x || a.y != b.y || a.z != b.z) same = false;
            if (std::hypot(x + 0.5 - 700, y + 0.5 - 300) > 5 && F.pixel(x + 0.5, y + 0.5, c) == 0) worst = std::max(worst, angleBetween(a, c) * K);
        }
    check(same, "no hole (mass zero): the map is exactly the night sky's own projection (orbit/sky.h skyDirection)");
    check(worst < 1e-3, "a camera 1e9 M away: the map within 1e-3 pixel of the unbent sky beyond 5 pixels from the hole: " + f(worst));
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
static void testPresets() {
    const std::string g22 = readExtract("blackhole/arxiv/2112.07478_gravity2022.extract.txt");
    const std::string sgr = readExtract("blackhole/arxiv/2311.08680_eht_sgra_I.extract.txt");
    std::string m87 = readExtract("blackhole/arxiv/1906.11238_eht_m87_I.extract.txt");
    for (std::size_t p; (p = m87.find("\xef\x82\xa0")) != std::string::npos;) m87.erase(p, 3);   // the PDF's private-use spaces (U+F0A0) around the +- and x signs
    check(!g22.empty() && !sgr.empty() && !m87.empty(), "the saved papers' text can be read");
    const Preset* S = preset("sgra");
    const Preset* M = preset("m87");
    check(S && M, "presets sgra and m87");
    if (!S || !M) return;
    // GRAVITY 2022 Table B.1, the "this paper" columns
    const auto tb = g22.find("Table B.1: Best-fit orbit parameters");
    const std::string t = tb == std::string::npos ? "" : g22.substr(tb);
    const auto mrow = numbersAfter(t, "M\xe2\x80\xa2 [106 M ]", 2), rrow = numbersAfter(t, "R0 [pc]", 2);
    check(mrow.size() == 2 && mrow[0] * 1e6 == S->massSun && mrow[1] * 1e6 == S->massErr, "Sgr A* mass = GRAVITY 2022 Table B.1");
    check(rrow.size() == 2 && rrow[0] == S->distPc && rrow[1] == S->distErr, "Sgr A* distance = GRAVITY 2022 Table B.1");
    // EHT Sgr A* paper I Table 1
    check(numbersAfter(sgr, "Diameter, d", 2) == std::vector<double>{S->ringMuas, S->ringErr}, "Sgr A* ring 51.8 +- 2.3 microarcsec (EHT 2022 Table 1)");
    const auto th = numbersAfter(sgr, "Stellar orbits (VLTI)d", 3);
    check(th.size() == 3 && th[0] == S->thetaGMuas && th[1] == S->thetaGErr, "Sgr A* theta_g 5.125 +- 0.009 microarcsec (EHT 2022 Table 1)");
    // EHT M87* paper I Table 1
    check(m87.find("(6.5\xc2\xb1" "0.7)\xc3\x97" "109") != std::string::npos && M->massSun == 6.5e9 && M->massErr == 0.7e9, "M87* mass (6.5 +- 0.7) x 10^9 (EHT 2019 Table 1)");
    check(m87.find("(16.8\xc2\xb1" "0.8) Mpc") != std::string::npos && M->distPc == 16.8e6 && M->distErr == 0.8e6, "M87* distance 16.8 +- 0.8 Mpc (EHT 2019 Table 1)");
    check(m87.find("42\xc2\xb1" "3 \xce\xbc" "as") != std::string::npos && M->ringMuas == 42 && M->ringErr == 3, "M87* ring 42 +- 3 microarcsec (EHT 2019 Table 1)");
    check(m87.find("3.8\xc2\xb1" "0.4 \xce\xbc" "as") != std::string::npos && M->thetaGMuas == 3.8 && M->thetaGErr == 0.4, "M87* theta_g 3.8 +- 0.4 microarcsec (EHT 2019 Table 1)");
    // derived sizes
    for (const Preset* p : {S, M}) {
        const double rg = gravRadiusM(p->massSun);
        check(std::fabs(rg - p->massSun * 1.32712440041279419e20 / (299792458.0 * 299792458.0)) < 1e-9 * rg, std::string(p->name) + ": r_g = GM/c^2");
        check(std::fabs(horizonKm(*p) - 2 * rg / 1000) < 1e-9 * rg, std::string(p->name) + ": horizon 2 r_g");
        const double tg = thetaGMuas(*p);
        check(std::fabs(tg - p->thetaGMuas) < (p == S ? 0.009 + 0.020 : 0.4), std::string(p->name) + ": GM/(D c^2) from the mass and distance = the published theta_g within its error: " + f(tg));
        const double sh = shadowDiameterMuas(*p), flat = 2 * std::sqrt(27.0) * tg;
        check(std::fabs(sh / flat - 1) < 1e-9, std::string(p->name) + ": shadow diameter = 2 sqrt(27) theta_g far away");
        std::printf("info: %s: horizon (a = 0) %.4g km = %.4g AU; shadow seen from Earth %.1f microarcsec (2 sqrt(27) x the published theta_g %.3g: %.1f); measured ring %.1f +- %.1f (1.3 mm)\n",
                    p->name, horizonKm(*p), horizonAU(*p), sh, p->thetaGMuas, 2 * std::sqrt(27.0) * p->thetaGMuas, p->ringMuas, p->ringErr);
    }
    // the same Sgr A* elsewhere in the app: sky_data.inc's 26996 light years and far_masses.h's 4.30 million Suns
    const std::string inc = readSrc("orbit/sky_data.inc");
    const auto row = numbersAfter(inc, "{\"sgra\", \"Sagittarius A*\", \"bh\",", 3);
    const double ly = S->distPc * parsecM() / (units::kLightYearAU * units::kAU);
    check(row.size() == 3 && std::fabs(row[2] - ly) < 0.5, "sky_data.inc's Sagittarius A* distance = 8277 pc in light years, rounded: " + f(ly));
    bool massOk = false;
    for (const auto& m : orbit::kFarMass) if (std::strcmp(m.key, "sgra") == 0) massOk = std::fabs(m.value - std::round(S->massSun / 1e4) * 1e4) < 1;
    check(massOk, "far_masses.h's Sagittarius A* mass = 4.297 million rounded to 4.30 million");
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.55.0: what the lab adds to the module
// A camera exactly at the photon orbit: b_c - b ~ x^2 there, so the closed form must take b^2 - 27 from b - b_c (0.54.3's table was off by 1e-2 rad
// within 1e-6 rad of the edge). References: the ray integrator (an independent method) down to 1e-6 rad, and the table against the closed form.
static void testPhotonOrbitCamera() {
    KerrBL bl(0);
    Camera cam; cam.r = 3;
    const double edge = kPi - shadowAngle(3.0);
    double worst = 0;
    for (double x : {1e-4, 1e-5, 1e-6}) {
        const double psi = edge - x;
        const Vec3 look{std::cos(psi), 0, std::sin(psi)};
        const RayEnd e = trace(bl, cam, look);
        const Bend B = bendFromCamera(3.0, psi);
        if (e.kind != RayEnd::Sky || B.captured) { check(false, "rO 3: a ray just outside the edge escapes, x " + f(x)); continue; }
        const Vec3 d = bentDirection({1, 0, 0}, {look.x, look.z, -look.y}, look.x, B.dphi);
        const double ang = angleBetween(d, e.dir);
        worst = std::max(worst, ang);
        check(ang < 1e-6, "rO 3M: closed form = integrator at x " + f(x) + ": " + f(ang) + " rad apart");
    }
    LensTable T(3.0);
    double tw = 0;
    for (int i = 0; i <= 4000; i++) {
        const double x = edge * std::pow(1e-8 / edge, i / 4000.0);
        double dl;
        T.lookupX(x, dl);
        tw = std::max(tw, std::fabs(dl - bendFromCameraEdge(3.0, x).dphi));
    }
    check(tw < 1e-6, "rO 3M: the table = the closed form down to 1e-8 rad from the edge: " + f(tw));
    std::printf("info: camera at the photon orbit: integrator against closed form %.2e rad (x 1e-4..1e-6); table against closed form %.2e rad (x down to 1e-8)\n", worst, tw);
}

// The lab's view: with the middle of the picture and the night sky's scale it is orbit/sky.h's projection; lensPixel is LensView::pixel; round trips.
static void testHoleView() {
    const double W = 1280, H = 800, K0 = std::hypot(W, H) / 2 / 1.75;
    HoleView v; v.cx = W / 2; v.cy = H / 2; v.K = K0;
    const double yaw = 0.7, pitch = 1.9;
    v.ca = std::cos(yaw); v.sa = std::sin(yaw); v.cb = std::cos(pitch); v.sb = std::sin(pitch);
    double wd = 0, ws = 0, wl = 0;
    int bad = 0;
    LensTable T(27);
    const Vec3 hole = viewMiddle(v);
    Vec3 mid; orbit::skyDirection(W / 2, H / 2, W, H, v.ca, v.sa, v.cb, v.sb, mid);
    check(angleBetween(mid, hole) < 1e-12, "viewMiddle is the night sky's middle");
    LensView LV(T, hole, W, H, v.ca, v.sa, v.cb, v.sb);
    for (int i = 0; i < 2000; i++) {
        const double X = std::fmod(i * 317.31, W), Y = std::fmod(i * 191.77, H);
        Vec3 a, b;
        if (!orbit::skyDirection(X, Y, W, H, v.ca, v.sa, v.cb, v.sb, a)) continue;
        if (!viewDirection(v, X, Y, b)) { bad++; continue; }
        wd = std::max(wd, angleBetween(a, b));
        double X2, Y2;
        if (!viewScreen(v, b, X2, Y2)) { bad++; continue; }
        ws = std::max(ws, std::hypot(X2 - X, Y2 - Y));
        Vec3 da, db;
        const int ka = LV.pixel(X, Y, da), kb = lensPixel(T, v, X, Y, db);
        const double th = std::hypot(X - W / 2, Y - H / 2) / K0, x = th - shadowAngle(27);
        if (std::fabs(x) < 1e-9) continue;
        if (ka != kb) { bad++; continue; }
        if (ka == 0) wl = std::max(wl, angleBetween(da, db) * std::min(1.0, x / 1e-3));
    }
    check(bad == 0, "the lab's view agrees with the night sky's projection (" + f(bad) + " disagree)");
    check(wd < 1e-12, "viewDirection = orbit::skyDirection: " + f(wd));
    check(ws < 1e-9, "viewScreen(viewDirection) round trip, pixels: " + f(ws));
    check(wl < 1e-9, "lensPixel = LensView::pixel (scaled by x / 1e-3 rad near the edge, where psi's rounding counts): " + f(wl));
    // up to pi from the middle, any scale: round trip
    v.K = 200; double wr = 0;
    for (int i = 0; i < 2000; i++) {
        const double X = W / 2 + 610 * std::cos(i * 0.71) * (i % 97) / 96.0, Y = H / 2 + 610 * std::sin(i * 0.71) * (i % 89) / 88.0;
        Vec3 d; double X2, Y2;
        if (!viewDirection(v, X, Y, d)) continue;
        if (std::hypot(X - W / 2, Y - H / 2) / v.K > kPi - 1e-3) continue;
        if (viewScreen(v, d, X2, Y2)) wr = std::max(wr, std::hypot(X2 - X, Y2 - Y)); else wr = 1e9;
    }
    check(wr < 1e-6, "viewScreen(viewDirection) up to pi from the middle: " + f(wr));
}

// The fast star images against the closed-form ones (starImages, tested against Riazuelo above): same images, same places, same magnifications.
static void testStarsFast() {
    const orbit::Sky& S = orbit::skyData();
    const Vec3 hole = S.galCentre;
    for (double rO : {2.5, 3.0, 27.0, 1000.0}) {
        LensTable T(rO);
        int n = 0, nimg = 0, countBad = 0;
        double wp = 0, wm = 0;
        for (std::size_t k = 0; k < S.stars.size(); k += 7) {
            std::vector<StarImage> a, b;
            starImages(T, hole, S.stars[k].dir, S.stars[k].mag, kImageMagLimit, a);
            starImagesFast(T, hole, S.stars[k].dir, S.stars[k].mag, kImageMagLimit, b);
            n++;
            if (a.size() != b.size()) {                                       // an image right at the magnitude cut may fall either side
                const StarImage& last = a.size() > b.size() ? a.back() : b.back();
                if (std::fabs(last.mag - kImageMagLimit) > 1e-3) countBad++;
            }
            for (std::size_t j = 0; j < std::min(a.size(), b.size()); j++) {
                nimg++;
                wp = std::max(wp, angleBetween(a[j].dir, b[j].dir));
                wm = std::max(wm, std::fabs(b[j].magnification / a[j].magnification - 1));
            }
        }
        check(countBad == 0, "fast star images: the same images as starImages, rO " + f(rO) + " (" + f(countBad) + " stars differ)");
        check(wp < 1e-7, "fast star images: places within 1e-7 rad of starImages, rO " + f(rO) + ": " + f(wp));
        check(wm < 1e-4, "fast star images: magnifications within 1e-4 of starImages, rO " + f(rO) + ": " + f(wm));
        std::printf("info: fast star images rO %g M: %d stars, %d images, worst place %.2e rad, worst magnification %.2e (relative)\n", rO, n, nimg, wp, wm);
    }
}

// 0.98.3 (28 Nov review): the star images are cut by their magnitude AFTER the camera's blueshift (lab.h imageLimitBeforeShift, imageSeen). Written before the code.
// Until 0.98.2 the lens search cut the images at kImageMagLimit before the shift, so a faint second image brightened by the camera's blueshift below the
// limit was dropped. Reference: the cut as stated (mag + dmag <= kImageMagLimit), the camera's shift at 3M (hoverBlueshift, tested against Riazuelo above)
// and starSeen's dmag (tested above).
static void testStarCutAfterShift0983() {
    const orbit::Sky& S = orbit::skyData();
    const Vec3 hole = S.galCentre;
    const double rO = 3.0;
    LensTable T(rO);
    const int bucket = 6;
    const StarSeen sn = starSeen(orbit::bucketBV(bucket), hoverBlueshift(rO));
    check(sn.dmag < -0.3, "cut after the shift: at 3M the camera's blueshift brightens a star (dmag " + f(sn.dmag) + ")");
    // a direction 60 degrees from the hole's
    const Vec3 er = hole * -1.0, c0 = cross(er, std::fabs(er.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}), side = c0 * (1 / length(c0));
    const double chi = 60 * kPi / 180;
    const Vec3 dir = er * std::cos(chi) + side * std::sin(chi);
    std::vector<StarImage> all;
    starImagesFast(T, hole, dir, 0.0, 99.0, all);
    check(all.size() >= 2, "cut after the shift: the star has a second image (" + f(double(all.size())) + ")");
    if (all.size() < 2) return;
    // the star's magnitude so that its second image is fainter than the limit before the shift and brighter after it
    const double m1 = all[1].mag, M = kImageMagLimit - m1 - sn.dmag / 2;
    std::vector<StarImage> before, after;
    starImagesFast(T, hole, dir, M, kImageMagLimit, before);
    starImagesFast(T, hole, dir, M, imageLimitBeforeShift(sn.dmag), after);
    check(before.size() == 1, "cut after the shift: the old cut (before the shift) drops the second image (" + f(double(before.size())) + " images)");
    check(after.size() >= 2 && imageSeen(after[1].mag, sn.dmag) && !(after[1].mag <= kImageMagLimit),
          "cut after the shift: the second image, " + f(M + m1) + " before the shift and " + f(M + m1 + sn.dmag) + " after, is kept");
    bool allSeen = true;
    for (std::size_t j = 1; j < after.size(); j++) allSeen = allSeen && imageSeen(after[j].mag, sn.dmag);
    check(allSeen, "cut after the shift: every higher image kept is within the limit after the shift");
    // a redshift (dmag > 0) cuts sooner: the same images as cutting the shifted magnitudes
    std::vector<StarImage> red;
    starImagesFast(T, hole, dir, M + sn.dmag, imageLimitBeforeShift(-sn.dmag), red);
    bool same = true;
    for (std::size_t j = 1; j < red.size(); j++) same = same && imageSeen(red[j].mag, -sn.dmag);
    check(same && red.size() == 1, "cut after the shift: a redshift cuts the faint second image (" + f(double(red.size())) + " images)");
}

// The readout's camera numbers. Riazuelo 2019 Fig. 20 caption: z_grav ~ -0.293, -0.423, -0.553 at 4M, 3M, 2.5M (as testShift); the clock runs at 1 + z
// (the lapse), the light arrives (1 + z)^-1 bluer and (1 + z)^-4 brighter. Half the sky at the photon orbit (Riazuelo Fig. 20; Perlick & Tsupko (7): 90 degrees).
static void testCameraNumbers() {
    const double r[3] = {4, 3, 2.5}, z[3] = {-0.293, -0.423, -0.553};
    for (int i = 0; i < 3; i++) {
        check(std::fabs(hoverClockRate(r[i]) - (1 + z[i])) < 6e-4, "clock rate = 1 + z_grav (Riazuelo Fig. 20) at " + f(r[i]) + ": " + f(hoverClockRate(r[i])));
        check(std::fabs(hoverBlueshift(r[i]) * (1 + z[i]) - 1) < 1.5e-3, "blueshift = 1 / (1 + z) at " + f(r[i]));
        check(std::fabs(hoverBrightening(r[i]) * std::pow(1 + z[i], 4) - 1) < 6e-3, "brightening = (1 + z)^-4 at " + f(r[i]));
    }
    check(std::fabs(shadowSkyFraction(3) - 0.5) < 1e-12, "at the photon orbit the shadow covers half the sky");
    check(shadowSkyFraction(2.5) > 0.5 && shadowSkyFraction(4) < 0.5, "inside 3M more than half, outside less");
}

// The lab's settings: round trip, fallbacks, presets from presets.h, sliders.
static void testLabSettings() {
    Settings d = settingsDefaults();
    check(d.preset == "sgra" && d.massSun == preset("sgra")->massSun && d.dist == kDistDefault && d.bend && d.skyOurs, "defaults: Sagittarius A*, bending on, our sky");
    Vec3 mid = viewMiddle(holeView(d, 1280, 800, 640, 400));
    {   // 0.70.0 (a deliberate change of the starting view, lab.h kTiltDefaultDeg): turned towards the galactic centre, tilted to 100 degrees from the disc's
        // axis (the camera south of the disc; the picture's middle 80 degrees from the axis, the galactic centre 95.6): the middle's angle from the galactic
        // centre is the difference of the two directions' angles from the axis (the same azimuth), 15.5 degrees
        const Vec3 gc = orbit::skyData().galCentre;
        const double want = std::fabs(std::acos(gc.z) - std::acos(-std::cos(kTiltDefaultDeg * kPi / 180)));
        check(std::fabs(angleBetween(mid, gc) - want) < 1e-12 && d.pitch == kTiltDefaultDeg * kPi / 180,
              "the default view: towards the galactic centre, 100 degrees from the disc's axis (" + f(angleBetween(mid, gc) * 180 / kPi) + " degrees off it)"); }
    Settings s = d;
    applyPreset(s, "m87"); setDistance(s, 3.7); setFov(s, 133); turn(s, 0.3, -0.2); s.bend = false; s.skyOurs = false;
    std::map<std::string, std::string> m;
    saveSettings(s, m);
    check(loadSettings(m) == s, "settings round trip (M87*, 3.7 M, 133 degrees, turned, bending off, black sky)");
    setMass(s, 12345); saveSettings(s, m);
    const Settings t = loadSettings(m);
    check(t == s && t.preset.empty() && t.massSun == 12345, "a mass of one's own drops the preset and survives a restart");
    std::map<std::string, std::string> bad{{"preset", "vega"}, {"mass", "-5"}, {"dist", "1.5"}, {"fov", "abc"}, {"pitch", "9"}, {"bend", "maybe"}, {"sky", "red"}, {"zzz", "1"}};
    check(loadSettings(bad) == settingsDefaults(), "bad values fall back to the defaults");
    check(loadSettings({}) == settingsDefaults(), "no lines: the defaults");
    for (double v : {2.2, 3.0, 27.0, 1000.0}) check(std::fabs(sliderToDist(distToSlider(v)) / v - 1) < 1e-12, "distance slider round trip " + f(v));
    for (double v : {1.0, 4.297e6, 1e11}) check(std::fabs(sliderToMass(massToSlider(v)) / v - 1) < 1e-12, "mass slider round trip " + f(v));
    // the readout is the module's
    Settings q = d; setDistance(q, 27);
    const Readout r = readout(q);
    check(r.hasPreset && r.presetName == "Sagittarius A*" && r.earthShadowMuas == shadowDiameterMuas(*preset("sgra")) && r.ringMuas == 51.8 && r.ringErr == 2.3, "readout: the preset's numbers");
    check(std::fabs(r.shadowDeg - 2 * shadowAngle(27) * 180 / kPi) < 1e-12 && std::fabs(r.horizonKm - horizonKm(*preset("sgra"))) < 1e-6 * r.horizonKm, "readout: shadow and horizon from the module");
    check(std::fabs(r.distKm - 27 * gravRadiusM(4.297e6) / 1000) < 1e-6 * r.distKm, "readout: distance in km");
    // the field of view: the height spans it, and no corner is ever past pi
    HoleView hv = holeView(q, 1280, 800, 640, 400);
    check(std::fabs(400 / hv.K - kFovDefault * kPi / 360) < 1e-12, "the field of view spans the height");
    setFov(q, 360); hv = holeView(q, 1280, 800, 640, 400);
    check(std::hypot(640.0, 400.0) / hv.K <= kPi + 1e-12, "a wide field of view keeps the corners within pi");
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.55.1: the thin gas disc (src/blackhole/disc.h). References: Page & Thorne 1974 (PT), Luminet 1979 (L79), Bardeen, Press & Teukolsky 1972 (BPT),
// Abramowicz & Fragile 2013 (AF, its extract), Yuan & Narayan 2014 (YN, its extract), Cunningham 1975 (C75), Riazuelo 2019 (53), the ray integrator (geodesic.h).
// The numbers typed below were read from the page images of the scans (the private sources repo, data/blackhole/scans) at the place named.

// AF section 5.3 (97)-(99): F = [7e26] (mdot/m) r*^-3 B^-1 C^-1/2 Q with the functions under (99) (y = (r/M)^(1/2)); returns r*^-3 B^-1 C^-1/2 Q
static double afShape(double r, double a) {
    const double y = std::sqrt(r), y0 = std::sqrt(discInner(a));
    const double B = 1 + a / (y * y * y), C = 1 - 3 / (y * y) + 2 * a / (y * y * y);
    const double Q0 = (1 + a / (y * y * y)) / (y * std::sqrt(C));
    const double th = std::acos(a) / 3;
    const double ys[3] = {2 * std::cos(th - kPi / 3), 2 * std::cos(th + kPi / 3), -2 * std::cos(th)};   // "y1 = 2 cos[(cos^-1 a* - pi)/3]" ...
    double br = y - y0 - 1.5 * a * std::log(y / y0);
    for (int i = 0; i < 3; i++) {
        const double yi = ys[i], yj = ys[(i + 1) % 3], yk = ys[(i + 2) % 3];
        if (yi == 0) continue;
        br -= 3 * (yi - a) * (yi - a) / (yi * (yi - yj) * (yi - yk)) * std::log((y - yi) / (y0 - yi));
    }
    return std::pow(r, -3) / B / std::sqrt(C) * Q0 * br;
}

static void testDiscFlux() {
    // the inner edge: 0.54.3's radii (BPT (2.21) = PT (15k)); 1 - E^2 = (2/3) M / r_ms there (BPT (2.20) with equality); E = PT (15g) C^-1/2 G
    for (double a : {0.0, 0.5, 0.9, 0.998, -0.5, -0.9}) {
        const double r = discInner(a);
        check(std::fabs(r - innermostStable(std::fabs(a), a >= 0)) < 1e-10, "disc inner edge = BPT (2.21), a " + f(a));
        const double E = orbitEnergy(r, a);
        check(std::fabs(1 - E * E - 2 / (3 * r)) < 1e-12, "BPT (2.20) at r_ms, a " + f(a));
        for (double rr : {r, 2 * r, 50.0}) {
            const double x = std::sqrt(rr), C = 1 - 3 / (x * x) + 2 * a / (x * x * x), G = 1 - 2 / (x * x) + a / (x * x * x);
            check(std::fabs(orbitEnergy(rr, a) - G / std::sqrt(C)) < 1e-14, "BPT (2.12) = PT (15g), a " + f(a));
            const double Bf = 1 + a / (x * x * x), Ff = 1 - 2 * a / (x * x * x) + a * a / (x * x * x * x);
            check(std::fabs(orbitAngMom(rr, a) - x * Ff / std::sqrt(C)) < 1e-12 * rr, "BPT (2.13) = PT (15h), a " + f(a));
            check(std::fabs(orbitOmega(rr, a) - 1 / (x * x * x * Bf)) < 1e-15, "BPT (2.16) = PT (15f), a " + f(a));
        }
        check(discFlux(r, a) == 0 && discFlux(r - 0.1, a) == 0 && discFlux(r * 1.0001, a) > 0, "no light at and inside the inner edge, a " + f(a));
    }
    check(std::fabs(discInner(0) - 6) < 1e-13, "r_ms = 6M at a = 0 (BPT p. 351)");
    check(std::fabs(discEfficiency(0) - (1 - std::sqrt(8.0 / 9))) < 1e-14, "efficiency at a = 0: 1 - E(6M) = 1 - (8/9)^(1/2)");
    // L79 p. 233: "The flux is maximum at r* ~ 9.55, for which (8 pi / 3 M Mdot) F_max ~ 1.146 10^-4"
    const double rm = fluxMaxRadius(0), Fm = 8 * kPi / 3 * discFlux(rm, 0);
    check(std::fabs(rm - 9.55) < 0.005, "F is largest at 9.55 M (L79 p. 233): " + f(rm));
    check(std::fabs(Fm - 1.146e-4) < 0.0005e-4, "(8 pi / 3 M Mdot) F_max = 1.146e-4 (L79 p. 233): " + f(Fm));
    // L79's printed (15) with 3^(1/2)/3 before the Log does NOT give its own maximum; with 3^(1/2)/2 (PT) it is PT's F at every radius
    double printedMax = 0;
    for (double r = 6.001; r < 40; r += 0.001) printedMax = std::max(printedMax, 8 * kPi / 3 * luminetFlux(r, std::sqrt(3.0) / 3));
    check(std::fabs(printedMax - 1.146e-4) > 0.05e-4, "L79 (15) as printed (sqrt(3)/3) misses its own maximum: " + f(printedMax));
    double worst = 0;                                                                 // (against F_max: both forms cancel to 0 at the inner edge)
    for (double r = 6.0001; r < 2000; r *= 1.01) worst = std::max(worst, std::fabs(luminetFlux(r, std::sqrt(3.0) / 2) - discFlux(r, 0)) / discFlux(rm, 0));
    check(worst < 1e-11, "L79 (15) with sqrt(3)/2 = PT (11b), (15n) at a = 0: " + f(worst));
    // AF's form (97) (r*^-3 B^-1 C^-1/2 Q, prefactor 3/(8 pi) Mdot/M^2 in these units) = PT, any spin
    worst = 0;
    for (double a : {0.0, 0.5, 0.9, -0.5})
        for (double r = discInner(a) * 1.001; r < 3000; r *= 1.05) worst = std::max(worst, std::fabs(3 / (8 * kPi) * afShape(r, a) / discFlux(r, a) - 1));
    check(worst < 1e-10, "AF (97)-(99) = PT (11b), (15n): " + f(worst));
    // the fall far out: F -> 3 M Mdot / (8 pi r^3) (L79 (15) as r* -> infinity)
    check(std::fabs(discFlux(1e6, 0) * 8 * kPi / 3 * 1e18 - 1) < 1e-2, "F falls like 3 Mdot / (8 pi r^3) far out");
    check(std::fabs(discFlux(1e8, 0.9) * 8 * kPi / 3 * 1e24 - 1) < 1e-3, "F falls like 3 Mdot / (8 pi r^3) far out, a = 0.9");
    // total light = efficiency x feeding rate (PT (30), (31a) with W(r_ms) = 0): a conservation law, by quadrature
    for (double a : {0.0, 0.5, 0.9, -0.9}) {
        const double L = discLuminosity(a, 1e300), eta = discEfficiency(a);
        check(std::fabs(L / eta - 1) < 1e-8, "light of both faces = (1 - E(r_ms)) Mdot, a " + f(a) + ": " + f(L) + " vs " + f(eta));
    }
    std::printf("info: disc at a = 0: F largest at %.4f M, (8 pi/3) F_max = %.5g; efficiency %.6f (a = 0), %.6f (0.9)\n", rm, Fm, discEfficiency(0), discEfficiency(0.9));
}

static void testDiscNumbers() {
    const std::string af = readExtract("blackhole/arxiv/1104.5499_abramowicz_fragile2013.extract.txt");
    const std::string yn = readExtract("blackhole/arxiv/1401.0586_yuan_narayan2014.extract.txt");
    // the Eddington luminosity: YN footnote 1, "LEdd = 4πGM c/κes ... usually taken to be 0.4 cm2 g−1"; AF footnote 3: "1.2 × 1038 M/M [erg/s]"
    check(yn.find("4πGM c/κes") != std::string::npos && yn.find("usually taken to be 0.4 cm2 g−1") != std::string::npos, "YN footnote 1 in its extract");
    check(af.find("1.2 × 1038 M/M [erg/s]") != std::string::npos, "AF footnote 3 in its extract");
    const double Le = eddingtonLuminosity(1) * 1e7;                                  // erg/s
    check(std::round(Le / 1e37) == 12, "L_Edd(1 Sun) rounds to AF's 1.2e38 erg/s: " + f(Le));
    check(yn.find("10LEdd /c2 = 1.39 × 1018 (M/M⊙ ) g s−1") != std::string::npos, "YN's Eddington rate in its extract");
    check(std::round(eddingtonRate(1) * 1e3 / 1e16) == 139, "YN's Mdot_Edd = 10 L_Edd / c^2 = 1.39e18 g/s: " + f(eddingtonRate(1) * 1e3));
    check(af.find("[7 × 1026 erg cm−2 s−1 ]") != std::string::npos, "AF (97) in its extract");
    check(std::round(afFluxCoefficient() / 1e26) == 7, "AF's 7e26 erg cm^-2 s^-1 = 3 L_Edd c^4 / (8 pi (G M_sun)^2): " + f(afFluxCoefficient()));
    // Stefan-Boltzmann against CODATA 2022 (5.670 374 419... x 10^-8, exact; P. J. Mohr et al., arXiv:2409.03787)
    check(std::fabs(stefanBoltzmann() / 5.670374419e-8 - 1) < 2e-10, "sigma = CODATA 2022's 5.670374419e-8: " + f(stefanBoltzmann()));
    // where the model applies: YN 4.2.1 "down to ∼ 1.5%LEdd", AF 6 "(L ≈ 0.3 LEdd )"
    check(yn.find("found at luminosities down to ∼ 1.5%LEdd") != std::string::npos && kThinMin == 0.015, "the lowest feeding rate is YN's 1.5% of L_Edd");
    check(af.find("At some luminosity (L ≈ 0.3 LEdd )") != std::string::npos && kThinMax == 0.3, "the highest is AF's 0.3 L_Edd");
    // temperature: sigma T^4 = F; at a fixed r/M, T ~ (mdot / m)^(1/4)
    DiscPhys p; p.massSun = 1e8; p.lEdd = 0.1;
    DiscPhys q = p; q.massSun = 16e8;
    DiscPhys w = p; w.lEdd = 0.1 * 16;
    for (double r : {7.0, 9.55, 30.0}) {
        check(std::fabs(q.temperature(r) * 2 / p.temperature(r) - 1) < 1e-12, "T ~ m^(-1/4) at fixed r/M");
        check(std::fabs(w.temperature(r) / 2 / p.temperature(r) - 1) < 1e-12, "T ~ (L/L_Edd)^(1/4)");
        check(std::fabs(stefanBoltzmann() * std::pow(p.temperature(r), 4) / p.flux(r) - 1) < 1e-12, "sigma T^4 = F");
    }
    // the light out of the disc in watts = L/L_Edd x L_Edd (both faces, by quadrature, then times (energy at infinity / the gas's) as PT (30))
    check(std::fabs(discLuminosity(0, 1e300) * p.mdot() * 299792458.0 * 299792458.0 / (0.1 * eddingtonLuminosity(1e8)) - 1) < 1e-8, "L = 0.1 L_Edd for lEdd = 0.1");
    // YN section 1: "the gas temperature in this model lies in the range 104 − 107 K" (10^4 to 10^7 K), depending on the mass: AF section 1's masses (about 10 Suns for
    // the stellar holes, 10^6 to 10^9 for quasars) over the feeding rates where the model applies
    check(yn.find("lies in the range 104 − 107 K") != std::string::npos, "YN's temperature range in its extract");
    double tLo = 1e300, tHi = 0;
    for (double m : {10.0, 1e6, 1e9})
        for (double l : {kThinMin, kThinMax}) { DiscPhys d; d.massSun = m; d.lEdd = l; const double T = d.hottest(); tLo = std::min(tLo, T); tHi = std::max(tHi, T); }
    check(tLo >= 1e4 && tHi <= 1e7, "the hottest ring stays within YN's 10^4 - 10^7 K: " + f(tLo) + " .. " + f(tHi));
    std::printf("info: hottest ring at L = 0.1 L_Edd, a = 0: 10 Suns %.3g K, 4.297e6 %.3g K, 1e8 %.3g K, 6.5e9 %.3g K\n",
                DiscPhys{10, 0.1, 0}.hottest(), DiscPhys{4.297e6, 0.1, 0}.hottest(), DiscPhys{1e8, 0.1, 0}.hottest(), DiscPhys{6.5e9, 0.1, 0}.hottest());
}

static void testDiscLight() {
    // the colour of a black body, written again here (Planck's law, CODATA 2018 h, c, k, under the CIE 1931 rows, the IEC 61966-2-1 matrix, towards D65 white
    // at fixed luminance where a channel is below 0), at the 241 temperatures Ballesteros 2012 eq. (14) gives for B-V -0.40 to 2.00 (3,169 K to 21,707 K),
    // within one count. 0.115.0: until 0.114.0 the reference was src/orbit/star_colours.inc's rows (tools/star_colour.py), which are now the stars' measured
    // Pickles spectra, not black bodies (REPORT 0.115.0).
    int rows = 0, worst = 0;
    for (int n = 0; n <= 240; n++) {
        const double bv = -0.40 + 0.01 * n, T = 4600 * (1 / (0.92 * bv + 1.7) + 1 / (0.92 * bv + 0.62));
        const double h = 6.62607015e-34, c = 299792458.0, k = 1.380649e-23;
        double X[3] = {0, 0, 0};
        for (int i = 0; i < cie::kCmfN; i++) { const double l = (360.0 + i) * 1e-9, p = 2 * h * c * c / std::pow(l, 5) / std::expm1(h * c / (l * k * T)); for (int a = 0; a < 3; a++) X[a] += p * cie::kCmf[i][a]; }
        double L[3];
        for (int a = 0; a < 3; a++) L[a] = cie::kSrgbFromXyz[a][0] * X[0] + cie::kSrgbFromXyz[a][1] * X[1] + cie::kSrgbFromXyz[a][2] * X[2];
        const double y = 0.2126 * L[0] + 0.7152 * L[1] + 0.0722 * L[2];
        double s0 = 0;
        for (double v : L) if (v < 0) s0 = std::max(s0, -v / (y - v));
        for (double& v : L) v += s0 * (y - v);
        const double mx = std::max({L[0], L[1], L[2]});
        const auto l = blackBodyLinear(T);
        const double m = std::max({l[0], l[1], l[2]});
        const auto enc = [](double v) { return static_cast<int>(std::lround((v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1 / 2.4) - 0.055) * 255)); };
        for (int a = 0; a < 3; a++) worst = std::max(worst, std::abs(enc(l[std::size_t(a)] / m) - enc(L[a] / mx)));
        rows++;
    }
    check(rows == 241 && worst <= 1, "black-body colours = Planck under CIE 1931, written here (" + std::to_string(rows) + " rows, worst " + std::to_string(worst) + ")");
    // the yardstick: the Sun's surface at JPL's 5772 K (orbit/sun_facts.h) is 1; the visible light of a very hot black body grows like T (Rayleigh-Jeans)
    check(sunTeff() == 5772 && std::fabs(visibleVsSun(5772) - 1) < 1e-14, "the Sun's surface is the unit of visible brightness");
    check(std::fabs(visibleVsSun(2e8) / visibleVsSun(1e8) - 2) < 1e-3, "far above the visible, brightness grows like T");
    double prev = 0; bool mono = true;
    for (double T = 1000; T < 1e9; T *= 1.1) { const double v = visibleVsSun(T); if (!(v > prev)) mono = false; prev = v; }
    check(mono, "a hotter black body is brighter in visible light");
    // the tables made once for many pixels against the full sums
    double wy = 0, wc = 0;
    for (double T = 400; T < 9e8; T *= 1.37) {
        wy = std::max(wy, std::fabs(visibleVsSunFast(T) / visibleVsSun(T) - 1));
        const auto a = blackBodyLinearFast(T), b = blackBodyLinear(T);
        const double m = std::max({b[0], b[1], b[2]});
        for (int k = 0; k < 3; k++) wc = std::max(wc, std::fabs(a[k] - b[k]) / m);
    }
    check(wy < 1e-4 && wc < 1e-4, "the light tables = the full sums within 1e-4: " + f(wy) + ", " + f(wc));
    // the black body stays a black body (R19 (53)): T_obs = g T. Its brightness for g: Y(gT); for large T, about g Y(T) (not g^4: the visible is the far tail)
    std::printf("info: the visible brightness against the Sun's surface: 3e4 K %.1f, 7e4 K %.1f, 1.5e5 K %.1f, 4e6 K %.0f\n", visibleVsSun(3e4), visibleVsSun(7e4), visibleVsSun(1.5e5), visibleVsSun(4e6));
}

// the far-away observer's direct and secondary images (L79 (5), (10), (12), (13)): given r and the image angle alpha at inclination theta0 (from the axis), find b.
// gamma from (10) (direct) or 2 pi - gamma (secondary, p. 231); (13) 1/r = -(Q-P+2M)/(4MP) + (Q-P+6M)/(4MP) sn^2(gamma/2 (Q/P)^(1/2) + F(zeta_inf, k), k)
// (see luminetInvR for the corrected argument); b^2 = P^3/(P-2M) (5)
static double snSq(double u, double k) {                       // sn^2(u, k) = sin^2(am), F(am, k) = u, by bisection on ellF
    const double K = ellK(k);
    const double per = 2 * K;
    double v = std::fmod(u, per); if (v < 0) v += per;          // sn^2 has period 2K
    double lo = 0, hi = kPi;
    for (int i = 0; i < 64; i++) { const double m = (lo + hi) / 2; if (ellF(m, k) < v) lo = m; else hi = m; }
    const double s = std::sin((lo + hi) / 2);
    return s * s;
}
static double luminetInvR(double P, double gamma) {
    const double Q = std::sqrt((P - 2) * (P + 6));
    const double k = std::sqrt((Q - P + 6) / (2 * Q));
    const double szi = std::sqrt((Q - P + 2) / (Q - P + 6));
    const double Fzi = ellF(std::asin(szi), k);
    // (13) prints the argument as gamma/2 (P/Q)^(1/2) + F(zeta_inf, k); inverting (11), gamma = 2 (P/Q)^(1/2) {F(zeta_r, k) - F(zeta_inf, k)}, gives
    // gamma/2 (Q/P)^(1/2) + F(zeta_inf, k): (13)'s P/Q is a misprint (at P = 497.2, r = 1000 the printed form is 0.4 % off a direct quadrature of L79 (3);
    // (11) agrees with it, and with schwarzschild.h, tested in 0.54.3). REPORT 0.55.1.
    return -(Q - P + 2) / (4 * P) + (Q - P + 6) / (4 * P) * snSq(gamma / 2 * std::sqrt(Q / P) + Fzi, k);
}
static double luminetImpact(double r, double gamma) {       // P from large (little bending) down to the first P whose ray reaches r at this gamma; then bisection
    const double target = 1 / r;
    double hi = 1e7, lo = hi;
    bool found = false;
    while (lo > 3 + 1e-12) {
        const double next = std::max(3 + 1e-12, lo / 1.05);
        if (luminetInvR(next, gamma) >= target) { hi = lo; lo = next; found = true; break; }
        lo = next;
    }
    if (!found) return std::nan("");                         // no ray with a periastron (b > b_c) reaches r at this gamma: L79's (13) does not cover it
    for (int i = 0; i < 200; i++) {
        const double m = (lo + hi) / 2;
        if (luminetInvR(m, gamma) >= target) lo = m; else hi = m;
    }
    const double P = (lo + hi) / 2;
    return std::sqrt(P * P * P / (P - 2));
}

static void testDiscRays() {
    // 1. the ray's end from Binet's equation = the closed form (schwarzschild.h bendFromCamera) for rays to the far sky
    double worst = 0;
    for (double rO : {2.5, 4.0, 20.0, 1000.0}) {
        const double edge = kPi - shadowAngle(rO);
        for (int i = 0; i < 30; i++) {
            const double x = edge * std::pow(1e-6, (i + 0.5) / 30), psi = edge - x;
            const RayEnd2 e = rayEndAngle(rO, psi);
            const Bend B = bendFromCameraEdge(rO, x);
            const double d = std::fabs(e.phiEnd - B.dphi);
            worst = std::max(worst, d);
            if (e.captured || d > 1e-9) check(false, "ray end = closed form, rO " + f(rO) + " x " + f(x) + ": " + f(e.phiEnd) + " vs " + f(B.dphi));
        }
        const RayEnd2 c = rayEndAngle(rO, edge + 1e-3);
        check(c.captured, "a ray inside the shadow ends at the horizon, rO " + f(rO));
    }
    std::printf("info: ray ends against the closed form: worst %.2e rad\n", worst);
    // 2. far camera against L79's isoradials, direct and secondary image, at his inclinations (Fig. 5: 30 degrees above the disc, theta0 = 60; Fig. 6: 10 above, 80),
    //    and the shift against L79 (19). L79's gamma is measured from the observer's direction at infinity, the module's phi from the camera's direction at rO;
    //    between the two the ray sweeps th = asin(b (1 - 2/rO)^(1/2) / rO), its angle on the camera's sky (plus a bending of order M b / rO^2, 1e-11 here).
    //    The crossing angle itself: firstCrossing(cos theta0, -cos alpha sin theta0) = L79's gamma of (10) (the image direction dn = (sin alpha, -cos alpha) with
    //    the disc's axis N = (0, sin theta0, cos theta0) on the camera's frame: right, up, towards the camera).
    const double rO = 1e6;
    double wr = 0, wg = 0, wc = 0; int n = 0, skipped = 0;
    for (double th0deg : {60.0, 80.0}) {
        const double th0 = th0deg * kPi / 180, A = std::cos(th0);
        for (double r : {6.0, 10.0, 20.0, 30.0})
            for (int ia = 0; ia < 24; ia++) {
                const double al = (ia + 0.37) * 2 * kPi / 24;
                const double cg = std::cos(al) / std::sqrt(std::cos(al) * std::cos(al) + 1 / (std::tan(th0) * std::tan(th0)));
                const double gam = std::acos(std::clamp(cg, -1.0, 1.0));          // L79 (10)
                wc = std::max(wc, std::fabs(firstCrossing(A, -std::cos(al) * std::sin(th0)) - gam));
                for (int img = 0; img < 2; img++) {
                    const double b = luminetImpact(r, img == 0 ? gam : 2 * kPi - gam);
                    if (std::isnan(b)) { skipped++; continue; }           // (b < b_c: compared with the integrator below instead)
                    const double dnx = std::sin(img == 0 ? al : al + kPi);
                    const double LzB = -dnx * std::sin(th0);
                    const double th = std::asin(b * std::sqrt(1 - 2 / rO) / rO);
                    const double phi = (img == 0 ? gam : 2 * kPi - gam) - th;
                    const double rm = rayRadius(rO, kPi - th, phi);
                    wr = std::max(wr, std::fabs(rm / r - 1));
                    if (std::fabs(rm / r - 1) > 1e-6) check(false, "L79 isoradial, theta0 " + f(th0deg) + " r " + f(r) + " alpha " + f(al) + " image " + std::to_string(img) + ": " + f(rm));
                    if (img == 0) {
                        const double z1 = 1 / std::sqrt(1 - 3 / r) * (1 + std::pow(r, -1.5) * b * std::sin(th0) * std::sin(al));   // L79 (19)
                        const double g = discShift(rm, b * LzB);
                        wg = std::max(wg, std::fabs(g * z1 - 1));
                        if (std::fabs(g * z1 - 1) > 1e-6) check(false, "L79 (19), theta0 " + f(th0deg) + " r " + f(r) + " alpha " + f(al));
                    }
                    n++;
                }
            }
    }
    check(wc < 1e-14, "the first crossing = L79 (10)'s gamma: " + f(wc));
    check(n + skipped == 384 && n >= 340, "L79 isoradials compared: " + std::to_string(n));
    std::printf("info: far camera against L79's isoradials: %d image points (%d near-side points of r = 6, 10 have b < b_c: no periastron, outside (13)), radius within %.2e, 1 + z within %.2e\n", n, skipped, wr, wg);
    // the simple far-out form of the direct image (L79 p. 231): b = r (1 + tan^2 theta0 cos^2 alpha)^(-1/2); the difference falls like M/r
    for (double r : {1e3, 1e4}) {
        double w = 0;
        for (int ia = 0; ia < 12; ia++) {
            const double th0 = 60 * kPi / 180, al = (ia + 0.2) * 2 * kPi / 12;
            const double b = r / std::sqrt(1 + std::tan(th0) * std::tan(th0) * std::cos(al) * std::cos(al));
            const double th = std::asin(b * std::sqrt(1 - 2 / rO) / rO);
            const double rm = rayRadius(rO, kPi - th, firstCrossing(std::cos(th0), -std::cos(al) * std::sin(th0)) - th);
            w = std::max(w, std::fabs(rm / r - 1));
        }
        check(w < 4 * std::sqrt(1.0 / r), "far out the direct image is L79's ellipse, r " + f(r) + ": " + f(w));
        std::printf("info: L79's ellipse at r = %g: radius within %.2e\n", r, w);
    }
    // 3. close in: the ray integrator (geodesic.h, J15 (A.15)) at a = 0, cameras inside 6M and at 15M, two inclinations; every crossing of the disc's plane
    KerrBL bl(0);
    double wi = 0; int ni = 0;
    for (double rc : {4.0, 15.0})
        for (double incl : {10.0, 60.0}) {
            Camera cam; cam.r = rc; cam.theta = (90 - incl) * kPi / 180;
            const double edge = kPi - shadowAngle(rc);
            for (int i = 0; i < 24; i++) {
                const double psi = (i < 18 ? 0.3 + (edge - 0.3) * i / 18.0 : edge + 0.05 * (i - 17)), beta = 0.4 + 0.7 * i;
                const Vec3 look{std::cos(psi), std::sin(psi) * std::cos(beta), std::sin(psi) * std::sin(beta)};
                std::vector<double> path;
                Ray ray;
                bl.launch(cam, look, ray);
                trace(bl, cam, look, TraceOptions{}, &path);
                const int ns = static_cast<int>(path.size()) / 5;
                // the module's crossings
                const double A = std::cos(cam.theta), B = -std::sin(cam.theta) * std::cos(beta);
                const RayEnd2 e = rayEndAngle(rc, psi);
                int k = 0;
                for (int s = 0; s + 1 < ns && k < 3; s++) {
                    const double t0 = path[5 * s + 1] - kPi / 2, t1 = path[5 * s + 6] - kPi / 2;
                    if (!(t0 * t1 < 0) && !(t1 == 0)) continue;
                    // refine: Newton on the span from the state before the crossing
                    Ray q = ray;
                    for (int j = 0; j < 5; j++) q.y[j] = path[5 * s + j];
                    double span = 0;
                    for (int it = 0; it < 40; it++) {
                        Ray z = q;
                        if (span != 0) integrateSpan(bl, z, span);
                        double dy[kMaxState];
                        bl.rhs(z, z.y, dy);
                        const double d = (z.y[1] - kPi / 2) / dy[1];
                        span -= d;
                        if (std::fabs(d) < 1e-14) break;
                    }
                    Ray z = q;
                    integrateSpan(bl, z, span);
                    const double phi = firstCrossing(A, B) + k * kPi;
                    if (phi < e.phiEnd) {
                        const double rm = rayRadius(rc, psi, phi), d = std::fabs(rm / z.y[0] - 1);
                        wi = std::max(wi, d); ni++;
                        if (d > 1e-8) check(false, "crossing radius = the integrator's, camera " + f(rc) + " incl " + f(incl) + " psi " + f(psi) + " k " + std::to_string(k) + ": " + f(rm) + " vs " + f(z.y[0]));
                    }
                    k++;
                }
            }
        }
    check(ni >= 40, "crossings compared with the integrator: " + std::to_string(ni));
    std::printf("info: crossings against the ray integrator: %d, radius within %.2e\n", ni, wi);
}

static void testDiscShift() {
    // C75 p. 791: "The axial observer sees radiation from a given emission radius to have a unique value of g" and "that seen by the axial observer is always redshifted";
    // at a = 0 that value is (1 - 3M/r)^(1/2) (L79 (19) at theta0 = 0). Face on (A = 1, B = 0): Lz = 0 for every pixel.
    for (double r : {6.0, 9.55, 30.0, 400.0}) {
        check(std::fabs(discShift(r, 0) - std::sqrt(1 - 3 / r)) < 1e-15 && discShift(r, 0) < 1, "face on: g = (1 - 3M/r)^(1/2) < 1, r " + f(r));
    }
    // C75 p. 791: the equatorial observer "sees some blueshifted radiation from every radius outside the radius of marginal stability"
    const double rO = 1e8, th0 = 89.9 * kPi / 180;
    for (double r : {6.01, 8.0, 25.0, 100.0, 400.0}) {
        // alpha = -90 degrees (the approaching side: Lz = b sin theta0): find the direct image's b by bisection on the radius at the first crossing
        const double A = std::cos(th0), B = 0, LzB = std::sin(th0);
        double lo = 1e-3, hi = 3 * r + 10;
        for (int i = 0; i < 200; i++) {
            const double m = (lo + hi) / 2;
            const double rm = rayRadius(rO, kPi - std::asin(m / rO), firstCrossing(A, B));
            if (rm < r) lo = m; else hi = m;
        }
        const double b = (lo + hi) / 2, g = discShift(r, b * LzB);
        check(g > 1, "an equatorial observer sees blueshift from r = " + f(r) + ": g = " + f(g));
        if (r == 6.01) std::printf("info: g on the approaching side at r_ms, nearly edge-on: %.4f; over the face-on value %.4f (C75 p. 792 prints 1.7 for its g_max ratio at a = 0)\n", g, g / std::sqrt(1 - 3 / r));
    }
    // symmetry: face-on rings are circles (the radius depends only on the angle from the hole); left-right mirror: the same radius, Lz of the opposite sign
    const double rc = 20;
    for (double th : {0.2, 0.5, 1.0}) {
        const double psi = kPi - th;
        double r0 = 0;
        for (int ia = 0; ia < 8; ia++) {
            const double a = ia * kPi / 4;
            const double rr = rayRadius(rc, psi, firstCrossing(1, 0) + 0 * a);
            if (ia == 0) r0 = rr; else check(rr == r0, "face on: a circle");
        }
        const double i = 25 * kPi / 180, A = std::sin(i);
        for (double a : {0.3, 1.2, 2.5}) {
            const double dnx = std::sin(a), dny = std::cos(a);
            const DiscHit L = discRay(rc, psi, A, dny * -std::cos(i), -dnx * std::cos(i), DiscGeom{6, 1e9});
            const DiscHit R = discRay(rc, psi, A, dny * -std::cos(i), dnx * std::cos(i), DiscGeom{6, 1e9});
            check(L.order == R.order && L.r == R.r && L.Lz == -R.Lz && (L.order < 0 || L.g != R.g), "mirror: same shape, not the same brightness");
        }
    }
}

static void testDiscTable() {
    // the card's table against the reference (Binet by Dormand-Prince), away from the very edge of the shadow
    for (double rO : {4.0, 30.0, 1000.0}) {
        const DiscTable T(rO);
        double worst = 0, wend = 0; int n = 0;
        const double al = T.alphaSh();
        for (int i = 0; i < 300; i++) {
            const double sgn = i % 3 == 2 ? -1 : 1;
            const double xmax = sgn > 0 ? kPi - al : al;
            const double fr = (i + 1) * 0.618034 - std::floor((i + 1) * 0.618034), x = sgn * xmax * std::pow(1e-6, fr);
            const double psi = (kPi - al) - x;
            const RayEnd2 e = rayEndAngle(rO, psi);
            wend = std::max(wend, std::fabs(e.phiEnd - T.phiEnd(x)) / e.phiEnd);
            for (int j = 1; j < 8; j++) {
                const double phi = e.phiEnd * j / 8.0;
                double u;
                if (!T.lookup(x, phi, u)) { check(false, "table: inside the ray"); continue; }
                const double ur = 1 / rayRadius(rO, psi, phi);
                worst = std::max(worst, std::fabs(u / ur - 1));
                n++;
            }
        }
        check(worst < 1e-6, "the card's table = the reference within 1e-6 (u = 1/r), rO " + f(rO) + ": " + f(worst));
        check(wend < 1e-6, "the table's ray ends, rO " + f(rO) + ": " + f(wend));
        std::printf("info: disc table rO %g: %dx%dx2 values, filled in %.1f ms; u within %.2e, ends within %.2e (%d points)\n", rO, T.rows(), T.cols(), T.fillMs(), worst, wend, n);
        // the cut-off: how wide (in angle on the camera's sky) the images of a disc from 6 to 20 M are, along the line below the hole, 30 degrees above the disc;
        // each further one about e^-pi (Gralla & Lupsasca 2020b (72)) of the one before
        const double i30 = 30 * kPi / 180, A = std::sin(i30), B = std::cos(i30);          // dn = (0, -1): t . N = -(-cos i) = cos i
        double width[kDiscOrders] = {0, 0, 0, 0};
        for (int side = 0; side < 2; side++) {
            double prevX = 0; int prevK = -2;
            for (int q = 0; q <= 200000; q++) {
                const double ax = std::exp(std::log(1e-9) + (std::log(side ? al : kPi - al) - std::log(1e-9)) * q / 200000.0), x = side ? -ax : ax;
                const DiscHit h = discRayTable(T, x, A, B, 0, DiscGeom{6, 20});
                if (h.order >= 0 && h.order == prevK) width[h.order] += std::fabs(x - prevX);
                prevX = x; prevK = h.order;
            }
        }
        const double ratio = width[3] / width[2];
        check(std::fabs(ratio / std::exp(-kPi) - 1) < 0.25, "each further image about e^-pi as wide, rO " + f(rO) + ": " + f(ratio));
        std::printf("info: disc 6-20 M seen 30 deg above, rO %g: image widths %.3g, %.3g, %.3g, %.3g rad (the 4th: %.2g px at 3840 px across 10 deg); 5th not drawn\n", rO,
                    width[0], width[1], width[2], width[3], width[3] * 2160 / (10 * kPi / 180));
    }
}

static void testDiscSettings() {
    // presets (owner's decision of 15 Nov 2026): the real holes open with the disc off, the feeding one with it on; a changed mass drops the preset
    Settings s = settingsDefaults();
    check(!s.disc && s.feed == kFeedDefault && s.outer == kOuterDefault && s.expAuto, "defaults: no disc, 0.1 L_Edd, the outer edge kOuterDefault, automatic exposure");
    // 0.58.0: the outer edge (until 0.57: 30 M, L79's "living core"; reference changed on purpose): Goodman 2003's "a thousand Schwarzshild radii" (R_S = 2 GM/c^2)
    {
        const std::string g = readExtract("blackhole/arxiv/astro-ph_0201001_goodman2003.extract.txt");
        check(g.find("thin disks may not exist beyond a thousand Schwarzshild radii or so") != std::string::npos && kOuterDefault == 2 * 1000.0 && kOuterMax >= kOuterDefault,
              "the outer edge: 1000 Schwarzschild radii = 2000 GM/c^2 (Goodman 2003's abstract)");
        // its section 1: Q = 1 at about 10^-2 pc for 10^8 Suns: 0.01 pc in GM/c^2 of 10^8 Suns (pc = 648000/pi au, au = 149,597,870,700 m (IAU 2012 B2, 2015 B2), GM_sun from JPL DE440 (orbit/units.h))
        const double gmc2 = gravRadiusM(1e8), pcM = 3.0856775814913673e16;
        check(g.find("Q falls to unity at a distance r ") != std::string::npos && g.find(" pc from a central black hole of\n") != std::string::npos && std::fabs(0.01 * pcM / gmc2 / kOuterDefault - 1) < 0.1,
              "and 0.01 pc for 10^8 Suns is " + f(0.01 * pcM / gmc2) + " GM/c^2, within 10 % of it");
        Settings fd = settingsDefaults(); fd.outer = 44; applyPreset(fd, kFeedingKey);
        check(fd.outer == kOuterDefault, "the feeding preset sets the outer edge to it");
    }
    check(applyPreset(s, kFeedingKey) && s.disc && s.massSun == kFeedingMass && s.preset == kFeedingKey, "the feeding preset: the disc on, 1e8 Suns");
    check(readout(s).hasPreset && !readout(s).realPreset && readout(s).presetName == kFeedingName, "the feeding preset is not a measured hole");
    applyPreset(s, "m87");
    check(!s.disc && readout(s).realPreset, "M87*: the disc off");
    applyPreset(s, kFeedingKey); setMass(s, 2e8);
    check(s.preset.empty() && s.disc, "a new mass drops the feeding preset, the disc stays");
    // the ranges where the model applies; the settings file
    setFeed(s, 0.9); check(s.feed == kThinMax, "the feeding rate stops at 0.3 L_Edd");
    setFeed(s, 1e-4); check(s.feed == kThinMin, "and at 0.015");
    setOuter(s, 3); check(s.outer == kOuterMin, "the outer edge stays outside the inner one");
    setExposure(s, 2.25); check(!s.expAuto && s.expEV == 2.25 && exposureStops(s) == 2.25, "a chosen exposure (0.70.0: stops from automatic)");
    {   Settings e = s;                                                 // 0.70.0: the chosen stops start from 0 again when the preset, the look or the disc changes
        setExposure(e, 99); const bool top = e.expEV == kEvMax;
        Settings a = e, l = e, d = e, same = e;
        (void)l;                                                        // (0.100.2: the look's change is gone with the Film look)
        applyPreset(a, "m87"); setDisc(d, false); setDisc(same, true); setLook(same, Look::Real);
        check(top && a.expEV == 0 && d.expEV == 0 && same.expEV == kEvMax && !a.expAuto, "the stops: clamped; back to 0 on a new preset or disc, kept otherwise");
        std::map<std::string, std::string> old{{"exposure", "2.25"}};      // a 0.69 file: an absolute screen's white
        const Settings o = loadSettings(old);
        check(!o.expAuto && o.expEV == 0, "an old file's absolute exposure is read as your choice at 0 stops"); }
    std::map<std::string, std::string> m;
    s.feed = 0.05; s.outer = 44;
    saveSettings(s, m);
    const Settings b = loadSettings(m);
    check(b == s && m["disc"] == "on" && m["exposure"] == "stops" && m["exposurestops"] == "2.25", "the disc's settings round trip");
    m["feed"] = "0.5"; m["outer"] = "abc"; m["exposure"] = "auto"; m["disc"] = "maybe";
    const Settings c = loadSettings(m);
    check(c.feed == kFeedDefault && c.outer == kOuterDefault && c.expAuto && !c.disc, "bad disc values keep the defaults");
    // the readout: from the module
    Settings f = settingsDefaults(); applyPreset(f, kFeedingKey);
    const Readout r = readout(f);
    DiscPhys p; p.massSun = 1e8; p.lEdd = 0.1;
    double rh;
    check(r.disc && r.rIn == discInner(0) && std::fabs(r.rIn - 6) < 1e-12 && r.tHot == p.hottest(&rh) && r.rHot == rh && r.efficiency == discEfficiency(0) && r.lumW == 0.1 * eddingtonLuminosity(1e8), "the disc's readout is the module's");
    // the view: the disc's axis on the view frame is the sky frame's z (lab.h)
    const HoleView v = holeView(f, 1280, 800, 640, 400);
    const Vec3 N = discAxisView(v), mid = viewMiddle(v);
    check(std::fabs(N.z - (-mid.z)) < 1e-15, "the axis against the camera's direction: e_r . z");
}

// =============================================================================================================================================
// 0.55.2: the spinning hole (plan step 3, section 5's rows "shadow, spin", "repeated images", "disc shifts, spin", "camera motion", "star brightness")

// J15 (A.5), (A.6) against BPT (2.18) and GLb (38)-(40); the cubic of R' against (A.4)
static void testSpinClosedForms() {
    for (double a : {1e-6, 0.1, 0.5, 0.9, 0.99, 0.999}) {
        check(std::fabs(trappedRadius1(a) - photonOrbit(a, true)) < 1e-14 && std::fabs(trappedRadius2(a) - photonOrbit(a, false)) < 1e-14,
              "J15 (A.6) r1, r2 = BPT (2.18) prograde and retrograde photon orbits, a " + f(a));
        check(std::fabs(criticalRadiusMinus(a) - trappedRadius1(a)) < 1e-14 && std::fabs(criticalRadiusPlus(a) - trappedRadius2(a)) < 1e-14, "GLb (40) = J15 (A.6), a " + f(a));
        const double r1 = trappedRadius1(a), r2 = trappedRadius2(a);
        double worst = 0, worstQ = 0;
        for (int i = 0; i <= 20; i++) {
            const double r = r1 + (r2 - r1) * i / 20.0;
            worst = std::max(worst, std::fabs(trappedB(a, r) - criticalLambda(a, r)) / (1 + std::fabs(trappedB(a, r))));
            worstQ = std::max(worstQ, std::fabs(trappedQ(a, r) - criticalEta(a, r)) / 27);
            if (i > 0 && i < 20) {                                  // the inverse
                const double rb = trappedRadiusOfB(a, trappedB(a, r));
                worst = std::max(worst, std::fabs(rb - r) / r);
            }
        }
        if (a >= 0.1) check(worst < 1e-9 && worstQ < 1e-9, "J15 (A.5) b_o, q_o = GLb (38), (39) over the photon shell, and b_o inverted, a " + f(a) + ": " + f(worst) + " " + f(worstQ));
        else {   // (GLb's printed forms cancel at small spin; the factored (A.5) against the a = 0 photon sphere: b^2 + q = 27 M^2, Gralla & Lupsasca (71))
            double w = 0;
            for (int i = 0; i <= 20; i++) { const double r = r1 + (r2 - r1) * i / 20.0, b = trappedB(a, r); w = std::max(w, std::fabs(b * b + trappedQ(a, r) - 27) / 27); }
            check(w < 1e-5, "spin 1e-6: J15 (A.5) gives the photon sphere's b^2 + q = 27 (GLb (71)): " + f(w));
        }
        // at the shell's ends the orbits are circular and equatorial (GLb below (40)): q_o = 0; both bound orbits have R = R' = 0 (GLb (37))
        check(std::fabs(trappedQ(a, r1)) < 1e-6 && std::fabs(trappedQ(a, r2)) < 1e-6, "q_o = 0 at r1 and r2 (equatorial circular photon orbits), a " + f(a));
        const double rm = 0.5 * (r1 + r2), bm = trappedB(a, rm), qm = trappedQ(a, rm);
        const double R0 = radialR(a, bm, qm, rm), dR = (radialR(a, bm, qm, rm * (1 + 1e-6)) - radialR(a, bm, qm, rm * (1 - 1e-6))) / (2e-6 * rm);
        check(std::fabs(R0) < 1e-9 * rm * rm * rm * rm && std::fabs(dR) < 1e-5 * rm * rm * rm, "a trapped orbit is a double root of R (GLb (37)), a " + f(a));
    }
    // R' = 4 r^3 + 2 (a^2 - b^2 - q) r + 2 ((b - a)^2 + q) (the cubic in spin.cpp) against a difference of (A.4)
    double worst = 0;
    for (double a : {0.3, 0.9})
        for (double b : {-6.0, -1.0, 2.0, 5.0})
            for (double q : {0.0, 3.0, 20.0})
                for (double r : {1.8, 3.0, 7.0}) {
                    const double h = 1e-5, d = (radialR(a, b, q, r + h) - radialR(a, b, q, r - h)) / (2 * h);
                    const double c = 4 * r * r * r + 2 * (a * a - b * b - q) * r + 2 * ((b - a) * (b - a) + q);
                    worst = std::max(worst, std::fabs(d - c) / (1 + std::fabs(c)));
                }
    check(worst < 1e-7, "R' as a cubic = d/dr of J15 (A.4): " + f(worst));
}

// the closed test (J15 (v)) against the integrator (J15 (A.15)) for several spins, distances and latitudes: random directions and a fine band round the edge
static void testSpinShadow() {
    int wrong = 0, total = 0, lost = 0, multi = 0;
    for (double a : {0.5, 0.9, 0.99, 0.999})
        for (double rc : {2.5, 4.0, 20.0, 1000.0})
            for (double th : {kPi / 2, 1.0, 0.2, 2.5}) {
                const Camera cam{rc, th, 0};
                const KerrBL ch(a);
                unsigned seed = 12345;
                const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
                const auto one = [&](double psi, double chi) {
                    const Vec3 look = lookAt(psi, chi);
                    const RayEnd e = trace(ch, cam, look);
                    if (e.kind == RayEnd::Lost) { lost++; return; }
                    total++;
                    if ((e.kind == RayEnd::Horizon) != lookFromHorizon(a, cam, look)) wrong++;
                };
                for (int k = 0; k < 12; k++) one(std::acos(1 - 2 * rnd()), 2 * kPi * rnd());
                for (int k = 0; k < 4; k++) {
                    const double chi = 2 * kPi * (k + 0.37) / 4, pe = shadowEdge(a, cam, chi);
                    for (double x : {1e-2, 1e-4, 1e-6}) { one(pe + x, chi); one(pe - x, chi); }
                }
                // one change along each azimuth (the table's assumption, spin_sky.h): the closed test at 1000 angles along 24 azimuths
                for (int k = 0; k < 24; k++) {
                    const double chi = 2 * kPi * k / 24;
                    int changes = 0;
                    bool prev = true;
                    for (int i = 1; i < 1000; i++) {
                        const bool h = lookFromHorizon(a, cam, lookAt(kPi * i / 1000, chi));
                        if (h != prev) changes++;
                        prev = h;
                    }
                    if (changes != 1) multi++;
                }
            }
    check(wrong == 0 && lost == 0 && total == 4 * 4 * 4 * 36, "the integrator's horizon or sky = J15's closed test (A.5), (A.6), (A.13), (A.14), " + f(total) + " rays incl. 1e-6 rad from the edge: " + f(wrong) + " wrong, " + f(lost) + " lost");
    check(multi == 0, "the shadow's edge is crossed once along every azimuth from the hole's direction (64 cameras x 24 azimuths): " + f(multi) + " not");
    // a -> 0: the circle of Synge's size (Perlick & Tsupko (6), (7))
    for (double rc : {2.5, 4.0, 20.0, 1000.0})
        for (double th : {kPi / 2, 0.7}) {
            double worst = 0;
            for (int k = 0; k < 16; k++) worst = std::max(worst, std::fabs(shadowEdge(1e-6, Camera{rc, th, 0}, 2 * kPi * k / 16) - shadowAngle(rc)));
            check(worst < 1e-5, "spin 1e-6: the edge is Synge's circle, r " + f(rc) + " theta " + f(th) + ": " + f(worst));
        }
}

// the far-away edge: GLb's critical curve (55) and PeT's Table III and II
static void testSpinFarEdge() {
    const double rc = 1e6;
    for (double a : {0.5, 0.9, 0.99})
        for (double thDeg : {17.0, 60.0, 90.0}) {
            const double th = thDeg * kPi / 180;
            const Camera cam{rc, th, 0};
            double worst = 0;
            int n = 0;
            const double rm = criticalRadiusMinus(a), rp = criticalRadiusPlus(a);
            for (int i = 1; i < 40; i++) {
                const double rt = rm + (rp - rm) * i / 40.0;
                double al, b2;
                if (!criticalScreen(a, rt, th, al, b2)) continue;
                const double be = std::sqrt(b2), chi = std::atan2(al, -be);   // N_phi = alpha / r, N_theta = -beta / r for a far FIDO (J15 (A.11), (A.12))
                const double psi = shadowEdge(a, cam, chi);
                worst = std::max(worst, std::fabs(rc * std::tan(psi) / std::hypot(al, be) - 1));
                n++;
            }
            check(n >= 10 && worst < 1e-5, "far camera (1e6 M): the closed test's edge = GLb's critical curve (38)-(40), (55), a " + f(a) + " incl " + f(thDeg) + ": " + f(worst));
        }
    // PeT Table III (diameters, in M) and Table II (a = M from the equator spans alpha -2M .. 7M)
    const auto range = [](double a, double th, double& amin, double& amax, double& bmax) {
        amin = 1e9; amax = -1e9; bmax = 0;
        const double rm = criticalRadiusMinus(a), rp = criticalRadiusPlus(a);
        for (int i = 0; i <= 200000; i++) {
            const double rt = rm + (rp - rm) * i / 200000.0;
            double al, b2;
            if (!criticalScreen(a, rt, th, al, b2)) continue;
            amin = std::min(amin, al); amax = std::max(amax, al); bmax = std::max(bmax, std::sqrt(b2));
        }
    };
    double amin, amax, bmax;
    range(1 - 1e-10, kPi / 2, amin, amax, bmax);
    check(std::fabs(amax - amin - 9) < 2e-3 && std::fabs(2 * bmax - 6 * std::sqrt(3.0)) < 1e-6, "PeT Table III: a = M from the equator, 9M across, 6 sqrt(3) M up-down: " + f(amax - amin) + " " + f(2 * bmax));
    check(std::fabs(amin + 2) < 2e-3 && std::fabs(amax - 7) < 2e-3, "PeT Table II: a = M from the equator, alpha from -2M to 7M: " + f(amin) + " .. " + f(amax));
    for (double a : {0.3, 0.7, 0.99}) {
        range(a, kPi / 2, amin, amax, bmax);
        check(std::fabs(2 * bmax - 6 * std::sqrt(3.0)) < 1e-6, "PeT Table III: from the equator 6 sqrt(3) M up-down at any spin, a " + f(a) + ": " + f(2 * bmax));
    }
    {   // along the axis, a = M: a circle of diameter 4 (1 + sqrt(2)) M: alpha = 0 needs lambda~ = 0, then beta^2 = eta~ + a^2 ((55) at theta_o = 0)
        const double a = 1 - 1e-10;
        double lo = criticalRadiusMinus(a), hi = criticalRadiusPlus(a);
        for (int i = 0; i < 200; i++) { const double m = 0.5 * (lo + hi); (criticalLambda(a, m) > 0 ? lo : hi) = m; }
        const double d = 2 * std::sqrt(criticalEta(a, lo) + a * a);
        check(std::fabs(d - 4 * (1 + std::sqrt(2.0))) < 1e-6, "PeT Table III: a = M along the axis, 4 (1 + sqrt(2)) M across: " + f(d));
    }
    // which side is flat (seen from the equator, a = 0.99): the prograde side alpha < 0 (lambda > 0) is the near, flat one (Table II: -2M against 7M);
    // on the camera's sky that is N_phi < 0 (chi = -pi/2); and from near the axis the shadow is round
    {
        const Camera eq{1e4, kPi / 2, 0};
        const double flat = shadowEdge(0.99, eq, -kPi / 2), round = shadowEdge(0.99, eq, kPi / 2);
        check(flat < round && std::fabs(flat * 1e4 - 2.0) < 0.4 && std::fabs(round * 1e4 - 7.0) < 0.2, "from the equator the shadow is flattened on the side that moves towards the camera (N_phi < 0): " + f(flat * 1e4) + " M against " + f(round * 1e4) + " M");
        const Camera ax{1e4, 1e-3, 0};
        double lo2 = 1e9, hi2 = 0;
        for (int k = 0; k < 32; k++) { const double e = shadowEdge(0.99, ax, 2 * kPi * k / 32); lo2 = std::min(lo2, e); hi2 = std::max(hi2, e); }
        check(hi2 / lo2 - 1 < 2e-3, "from near the axis (1e-3 rad) the shadow is round: " + f(hi2 / lo2 - 1));
    }
    // the Lyapunov exponent (GLb (43)) -> pi at a -> 0 (GLb (72))
    check(std::fabs(lyapunov(1e-6, 3.0) - kPi) < 1e-5, "GLb (43) at a -> 0 is pi (72): " + f(lyapunov(1e-6, 3.0)));
}

// further images: each thinner by e^-gamma (GLb (42), (43)): the screen offsets from the edge at which the ray makes one more half-orbit (one more crossing of the equator)
static void testSpinImages() {
    const double rc = 1e4;
    for (double a : {0.5, 0.9})
        for (double thDeg : {60.0, 90.0}) {
            const double th = thDeg * kPi / 180;
            const Camera cam{rc, th, 0};
            const KerrBL ch(a);
            const double rt = 0.5 * (criticalRadiusMinus(a) + criticalRadiusPlus(a));
            double al, b2;
            if (!criticalScreen(a, rt, th, al, b2)) { check(false, "a critical point on the screen"); continue; }
            const double chi = std::atan2(al, -std::sqrt(b2)), pe = shadowEdge(a, cam, chi);
            TraceOptions o;
            o.rtol = 1e-13; o.atol = 1e-14;
            std::vector<double> cr;
            o.cross = &cr; o.maxCross = 60;
            const auto crossings = [&](double x) { cr.clear(); trace(ch, cam, lookAt(pe + x, chi), o); return static_cast<int>(cr.size() / 5); };
            // x_k: the largest x with at least k crossings, for k = n0 .. n0 + 3
            const int n0 = crossings(1e-4 * pe) + 1;
            std::vector<double> xs;
            for (int k = n0; k < n0 + 4; k++) {
                double lo = 1e-12 * pe, hi = 1e-4 * pe;              // lo: >= k crossings
                if (crossings(lo) < k) break;
                for (int it = 0; it < 60; it++) { const double m = std::sqrt(lo * hi); (crossings(m) >= k ? lo : hi) = m; }
                xs.push_back(lo);
            }
            const double g = lyapunov(a, rt);
            bool ok = xs.size() == 4;
            std::string got;
            for (std::size_t k = 1; k < xs.size(); k++) { const double ratio = xs[k] / xs[k - 1]; got += " " + f(ratio); if (std::fabs(ratio / std::exp(-g) - 1) > 0.03) ok = false; }
            check(ok, "each further image thinner by e^-gamma (GLb (42), (43): " + f(std::exp(-g)) + "), a " + f(a) + " incl " + f(thDeg) + ":" + got);
        }
}

// the gas's shift at spin: C75 (A9) against the 4-velocity's norm and BPT's energy (2.12); a = 0 = L79 (19); C75's two printed ratios (p. 792)
static void testSpinShift() {
    double worst = 0, worstE = 0;
    for (double a : {0.0, 0.5, 0.9, 0.998})
        for (double r : {discInner(a), 3.0 + discInner(a), 10.0, 100.0})
            for (double b : {-5.0, 0.0, 4.0}) {
                const KerrMetric m = kerrMetric(a, r, kPi / 2);
                const double Om = orbitOmega(r, a);
                const double gtt = -m.alpha * m.alpha + m.omega * m.omega * m.varpi * m.varpi, gtp = -m.omega * m.varpi * m.varpi, gpp = m.varpi * m.varpi;   // (A.1)
                const double ut = 1 / std::sqrt(-(gtt + 2 * Om * gtp + Om * Om * gpp));   // u . u = -1
                worst = std::max(worst, std::fabs(discShiftKerr(r, b, a) * ut * (1 - Om * b) - 1));
                worstE = std::max(worstE, std::fabs(-(gtt * ut + gtp * ut * Om) / orbitEnergy(r, a) - 1));
            }
    check(worst < 1e-12, "C75 (A9) = 1 / (u^t (1 - Omega b)) with u normalised in J15's metric (A.1): " + f(worst));
    check(worstE < 1e-12, "that orbit's -u_t = BPT (2.12)'s energy: " + f(worstE));
    double w0 = 0;
    for (double r : {6.0, 10.0, 50.0}) for (double b : {-5.0, 3.0}) w0 = std::max(w0, std::fabs(discShiftKerr(r, b, 0) / discShift(r, b) - 1));
    check(w0 < 1e-13, "a = 0: C75 (A9) = L79 (19) (disc.h discShift): " + f(w0));
    // C75 p. 792: g_max(r_ms, equatorial) / g(r_ms, axial) "is 15 for a/M = 0.9981, compared with 1.7 for a/M = 0". The axial g is (A9) with lambda = 0
    // (Fig. 1: one curve); the equatorial one is C75's own family (A5) at theta_o = pi/2 (spin.h): the ray that makes half an oscillation over the plane.
    // a = 0: r_ms = 6 lies between C75's tabulated radii (19 values, (400M/r)^(1/2) = 1 .. 19; Table 1 columns); at the nearest one, 6.25 M, the ratio is
    // 1.73, at r_ms itself 1.79: "1.7" is read as the tabulated point (REPORT 0.55.2).
    {
        const double r = 6.25, lam = c75EquatorialLambda(r, 0), ratio = discShiftKerr(r, lam, 0) / discShiftKerr(r, 0, 0);
        check(ratio >= 1.7 && ratio < 1.75, "C75 p. 792: 1.7 at a = 0 (C75's tabulated r = 6.25 M next to r_ms): " + f(ratio));
        const double rm = discInner(0), l2 = c75EquatorialLambda(rm, 0);
        check(std::fabs(discShiftKerr(rm, l2, 0) / discShiftKerr(rm, 0, 0) - 1.79) < 0.01, "the same at r_ms = 6M: 1.79 (C75's 1.7 is the table's point, not r_ms): " + f(discShiftKerr(rm, l2, 0) / discShiftKerr(rm, 0, 0)));
    }
    {
        const double a = 0.9981, r = discInner(a), lam = c75EquatorialLambda(r, a), ratio = discShiftKerr(r, lam, a) / discShiftKerr(r, 0, a);
        check(std::fabs(ratio - 15) < 0.5, "C75 p. 792: 15 at a = 0.9981 (at r_ms): " + f(ratio));
    }
    // the disc with spin: the inner edge at BPT's r_ms (2.21), the hottest ring further in and hotter, the light still efficiency x feeding rate
    {
        DiscPhys p0, p9;
        p0.aSigned = 0; p9.aSigned = 0.9;
        double w0r, w9r;
        const double t0 = p0.hottest(&w0r), t9 = p9.hottest(&w9r);
        check(std::fabs(discInner(0.9) - innermostStable(0.9, true)) < 1e-12, "the disc's inner edge at spin 0.9 = BPT (2.21): " + f(discInner(0.9)));
        check(w9r < w0r && t9 > t0, "spin 0.9 against 0 (10^8 Suns, 0.1 L_Edd): the hottest ring moves in (" + f(w0r) + " -> " + f(w9r) + " M) and is hotter (" + f(t0) + " -> " + f(t9) + " K)");
        const double L = discLuminosity(0.9, 1e300) * p9.mdot() * 299792458.0 * 299792458.0, want = p9.lEdd * eddingtonLuminosity(p9.massSun);
        check(std::fabs(L / want - 1) < 1e-7, "spin 0.9: the disc's light = efficiency x feeding rate (PT (30), (31a)): " + f(L / want));
    }
}

// the camera: J15 (A.9), (A.10) as special-relativity aberration; a static observer's own frame built from the metric gives the same direction
static void testSpinCamera() {
    unsigned seed = 7;
    const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0 * 2 - 1; };
    double w1 = 0, w2 = 0;
    for (int k = 0; k < 200; k++) {
        Vec3 B{rnd(), rnd(), rnd()}, N{rnd(), rnd(), rnd()};
        B = B * (1 / length(B)); N = N * (1 / length(N));
        const double beta = 0.95 * std::fabs(rnd());
        const Vec3 n = aberrate(N, beta, B);
        // J15 (A.9), (A.10) literally: N's Cartesian components on e_x, e_y = B, e_z (the triad (A.10) is built from)
        const double kap = std::sqrt(1 - B.y * B.y);
        const Vec3 ex{B.z / kap, 0, -B.x / kap}, ez{B.x * B.y / kap, -kap, B.y * B.z / kap};   // the columns of (A.10): e_r, e_theta, e_phi = (x, y, z)
        const double Nx = dot(N, ex), Ny = dot(N, B), Nz = dot(N, ez), den = 1 - beta * Ny, g = std::sqrt(1 - beta * beta);
        const double nFy = (-Ny + beta) / den, nFx = -g * Nx / den, nFz = -g * Nz / den;
        const Vec3 lit{B.z / kap * nFx + B.x * nFy + B.x * B.y / kap * nFz, B.y * nFy - kap * nFz, -B.x / kap * nFx + B.z * nFy + B.y * B.z / kap * nFz};
        w1 = std::max(w1, length(n - lit));
        // special relativity: the light's angle to the motion, cos' = (cos + beta) / (1 + beta cos) with cos = -N . B (its direction of motion on the camera's axes)
        const double c = -Ny, cF = (c + beta) / (1 + beta * c);
        w2 = std::max(w2, std::fabs(dot(n, B) - cF) + std::fabs(length(n) - 1));
    }
    check(w1 < 1e-13, "aberrate = J15 (A.9) with (A.10) written out: " + f(w1));
    check(w2 < 1e-13, "it is special-relativity aberration (angle to the motion, unit length): " + f(w2));
    check(length(aberrate(Vec3{0.3, -0.4, std::sqrt(0.75)}, 0, Vec3{0, 0, 1}) + Vec3{0.3, -0.4, std::sqrt(0.75)}) < 1e-15, "beta = 0: n_F = -N (the hovering FIDO)");
    // a static observer (Omega = 0) moves against the FIDO at beta = -omega varpi / alpha along e_phi ((A.7)'s speed with Omega = 0); its own frame from the
    // metric: u = d/dt / (-g_tt)^(1/2), e_phi' the unit vector in the (t, phi) plane orthogonal to u. The light's direction cosine along e_phi' measured
    // there must be the camera's N_phi after launch with that beta.
    double w3 = 0;
    for (double a : {0.5, 0.99})
        for (double r : {2.5, 6.0, 30.0})
            for (int k = 0; k < 8; k++) {
                const double th = 1.1;
                const KerrMetric m = kerrMetric(a, r, th);
                Camera cam{r, th, 0};
                cam.beta = -m.omega * m.varpi / m.alpha; cam.B = Vec3{0, 0, 1};
                if (cam.beta < 0) { cam.beta = -cam.beta; cam.B = Vec3{0, 0, -1}; }
                const Vec3 N = lookAt(0.3 + 0.35 * k, 0.8 * k);
                const KerrBL ch(a);
                Ray ray;
                ch.launch(cam, N, ray);
                const double b = ray.c[0], pth = ray.y[4], pr = ray.y[3];
                const double gtt = -m.alpha * m.alpha + m.omega * m.omega * m.varpi * m.varpi, gtp = -m.omega * m.varpi * m.varpi, gpp = m.varpi * m.varpi;
                // contravariant p from p_t = -1, p_phi = b: p^t = g^tt p_t + g^tphi p_phi etc. with the inverse of the (t, phi) block
                const double det = gtt * gpp - gtp * gtp, pt_ = (gpp * -1 - gtp * b) / det, pp_ = (-gtp * -1 + gtt * b) / det;
                const double ut = 1 / std::sqrt(-gtt);
                const double E = -(-1) * ut;                               // -p . u = -p_t u^t
                // e_phi' = (g_tphi d/dt - g_tt d/dphi) / norm, orthogonal to d/dt; its covariant pairing with p: p_t e^t + p_phi e^phi
                const double ex_t = gtp, ex_p = -gtt, nrm = std::sqrt(std::fabs(gtt * ex_t * ex_t + 2 * gtp * ex_t * ex_p + gpp * ex_p * ex_p));
                const double pPhi = (-1 * ex_t + b * ex_p) / nrm;
                const double nPhi = pPhi / E;                             // the light's direction of motion along e_phi' (sign: e_phi' points to +phi)
                (void)pt_; (void)pp_; (void)pth; (void)pr;
                w3 = std::max(w3, std::fabs(-nPhi - N.z));
            }
    check(w3 < 1e-12, "a static camera: launch with beta = -omega varpi / alpha sees the same N_phi as its own frame built from the metric: " + f(w3));
    // J15 (A.16) at beta = 0 = kerr.h hoverShift
    check(std::fabs(cameraShift(0.9, Camera{5, 1.2, 0}, Vec3{0, 0, 1}, 2.0) - hoverShift(0.9, 5, 1.2, 2.0)) < 1e-15, "J15 (A.16) at beta = 0 = the FIDO's shift");
}

// symmetries and the spin -> 0 limit of the rays (no table)
static void testSpinSymmetry() {
    double wNS = 0, wLR = 0, wU = 0;
    for (double a : {0.6, 0.95})
        for (double rc : {4.0, 20.0})
            for (int k = 0; k < 6; k++) {
                const double th = 1.1, psi = 0.2 + 0.45 * k, chi = 0.4 + 0.9 * k;
                const SpinHit h = spinRay(a, Camera{rc, th, 0}, psi, chi);
                const SpinHit s = spinRay(a, Camera{rc, kPi - th, 0}, psi, kPi - chi);    // north-south mirror: N_theta -> -N_theta
                const SpinHit m = spinRay(-a, Camera{rc, th, 0}, psi, -chi);              // spin reversed: N_phi -> -N_phi
                if (h.sky != s.sky || h.sky != m.sky) { wNS = wLR = 1; continue; }
                wNS = std::max({wNS, h.sky ? length(h.dir - Vec3{s.dir.x, s.dir.y, -s.dir.z}) : 0.0, std::fabs(h.b - s.b)});
                wLR = std::max({wLR, h.sky ? length(h.dir - Vec3{m.dir.x, -m.dir.y, m.dir.z}) : 0.0, std::fabs(h.b + m.b)});
                for (int q = 0; q < kSpinCross; q++) { wU = std::max({wU, std::fabs(h.u[q] - s.u[q]), std::fabs(h.u[q] - m.u[q])}); }
            }
    check(wNS < 1e-7, "north-south mirror: the camera at pi - theta sees the mirror picture (far direction, b): " + f(wNS));
    check(wLR < 1e-7, "reversing the spin mirrors the picture left-right (far direction, b): " + f(wLR));
    check(wU < 1e-5, "both mirrors: the disc crossings' u = 1/r (and their continuations, spin_sky.h) agree: " + f(wU));
    // spin 1e-6 against the closed forms of a = 0 (schwarzschild.h bendFromCamera: the far direction; disc.h discRay: the disc's radius and g)
    double wd = 0, wr = 0, wg = 0;
    int n = 0;
    for (double rc : {4.0, 20.0})
        for (int k = 0; k < 10; k++) {
            const double th = 1.3, psi = 0.15 + 0.29 * k, chi = 0.3 + 0.61 * k;
            const Camera cam{rc, th, 0};
            const SpinHit h = spinRay(1e-6, cam, psi, chi);
            // the a = 0 closed form: psi_s from the outward radial direction is pi - psi; the ray bends in the plane of e_r and the look direction
            const Vec3 er{std::sin(th), 0, std::cos(th)}, et{std::cos(th), 0, -std::sin(th)}, ep{0, 1, 0};
            const Vec3 N = lookAt(psi, chi), look = er * N.x + et * N.y + ep * N.z;
            const Bend bd = bendFromCamera(rc, kPi - psi);
            if (bd.captured != !h.sky) { wd = 1; continue; }
            if (h.sky) wd = std::max(wd, angleBetween(h.dir, bentDirection(er, look, N.x, bd.dphi)));
            // the disc: A = e_r . z, B = t . z with t the unit look direction across e_r; Lz / b = (t x e_r) . z
            Vec3 t = look - er * N.x;
            t = t * (1 / length(t));
            DiscGeom g{discInner(0), 1000};
            const DiscHit dh = discRay(rc, kPi - psi, er.z, t.z, cross(t, er).z, g);
            const SpinDisc sd = spinDisc(h, 1e-6, g.rIn, g.rOut);
            if (dh.order != sd.order) { wr = 1; continue; }
            if (sd.order >= 0) { wr = std::max(wr, std::fabs(sd.r / dh.r - 1)); wg = std::max(wg, std::fabs(sd.g / dh.g - 1)); n++; }
        }
    check(wd < 2e-6, "spin 1e-6: the integrator's far direction = the a = 0 closed form (Luminet, Gralla & Lupsasca): " + f(wd));
    check(n >= 5 && wr < 2e-6 && wg < 2e-6, "spin 1e-6: the disc's radius and g = the a = 0 reference (disc.h discRay), " + f(n) + " hits: r " + f(wr) + " g " + f(wg));
}

// the table: against the integrator away from the edges, spin -> 0 against the closed forms' picture, the stars by inverting it
static void testSpinTable() {
    unsigned seed = 99;
    const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
    // two fine tables: a moderate spin and the top of the control (kSpinTop), close in and far out, near the plane
    struct Case { double a, rc, th; };
    for (const Case cs : {Case{0.9, 20, 1.3}, Case{kSpinTop, 6, 1.4}}) {
        const SpinTable T(cs.a, cs.rc, cs.th, kSpinChiFine, kSpinSFine, kSpinEdge, nullptr, 0, kSpinFineFill);
        const std::string at = "a " + f(cs.a) + " r " + f(cs.rc) + ": ";
        check(T.ok() && T.mismatches() == 0, at + "a fine table (" + f(T.rays()) + " rays, " + f(T.fillMs()) + " ms): every ray ends on its side of the closed edge: " + f(T.mismatches()));
        const Camera cam{cs.rc, cs.th, 0};
        double band[3] = {0, 0, 0}, wu[2] = {0, 0}, wb = 0, wg[2] = {0, 0}, we = 0;
        for (int k = 0; k < 150; k++) {
            const double chi = 2 * kPi * rnd(), pe = T.edge(chi);
            we = std::max(we, std::fabs(pe - shadowEdge(cs.a, cam, chi)));
            const int b = k % 3;
            const double x = pe * std::pow(10.0, b == 0 ? -5 + 2 * rnd() : b == 1 ? -3 + 2 * rnd() : -1 + rnd());   // x / psi_e: 1e-5..1e-3, 1e-3..1e-1, 0.1..1
            for (int side = 0; side < 2; side++) {
                const double psi = side == 0 ? pe + x : pe - x;
                if (psi <= 0 || psi >= kPi) continue;
                const SpinHit ref = spinRay(cs.a, cam, psi, chi, 1e-12), tb = T.lookup(psi, chi);
                if (side == 0) band[b] = std::max(band[b], angleBetween(ref.dir, tb.dir));
                wb = std::max(wb, std::fabs(ref.b - tb.b) / (1 + std::fabs(ref.b)));
                const double rin = discInner(cs.a);
                const SpinDisc dr = spinDisc(ref, cs.a, rin, 100), dt = spinDisc(tb, cs.a, rin, 100);
                // away from the disc's edges in r and from the folds where a ray grazes the plane (two crossings at nearly one radius: a pair of images begins there)
                bool fold = false;
                for (int q = 0; q + 1 < kSpinCross; q++) if (ref.u[q] > 0 && ref.u[q + 1] > 0 && std::fabs(ref.u[q] - ref.u[q + 1]) < 0.3 * ref.u[q]) fold = true;
                if (dr.order >= 0 && dr.order == dt.order && !fold && std::fabs(dr.r - rin) > 0.05 && std::fabs(dr.r - 100) > 1) {
                    const int bd = dr.order <= 1 && x >= 1e-2 ? 0 : 1;
                    wu[bd] = std::max(wu[bd], std::fabs(dt.r / dr.r - 1)); wg[bd] = std::max(wg[bd], std::fabs(dt.g / dr.g - 1));
                }
            }
        }
        check(we < 1e-9, at + "the edge's cubic through 2048 samples = the closed test: " + f(we) + " rad");
        check(band[0] < 2e-2 && band[1] < 2e-3 && band[2] < 2e-3, at + "the table's far direction against the integrator, x / psi_e 1e-5..1e-3: " + f(band[0]) + ", 1e-3..0.1: " + f(band[1]) + ", 0.1..1: " + f(band[2]) + " rad");
        check(wb < 1e-4, at + "the table's b against the integrator (its effect on g is in the next two checks): " + f(wb));
        check(wu[0] < 5e-3 && wg[0] < 5e-3, at + "the disc's radius and g, direct and second image beyond 1e-2 rad from the shadow (away from the disc's edges and folds): r " + f(wu[0]) + " g " + f(wg[0]));
        check(wu[1] < 5e-2 && wg[1] < 5e-2, at + "the same for the further images and within 1e-2 rad of the shadow: r " + f(wu[1]) + " g " + f(wg[1]));
    }
    const SpinTable T(0.9, 20, 1.3, kSpinChiFine, kSpinSFine, kSpinEdge, nullptr, 0, kSpinFineFill);
    const Camera cam{20, 1.3, 0};
    // spin 1e-6: the table against the closed forms of 0.55.1 (LensTable: far direction; DiscTable: radius and g)
    {
        const double rc = 20, th = 1.3;
        const SpinTable S(1e-6, rc, th, kSpinChiFine, kSpinSFine, kSpinEdge, nullptr, 0, kSpinFineFill);
        const LensTable L(rc);
        const DiscTable D(rc);
        double wd = 0, wr = 0, wgg = 0;
        int hits = 0;
        for (int k = 0; k < 120; k++) {
            const double chi = 2 * kPi * rnd(), psi = kPi * rnd();
            const Vec3 er{std::sin(th), 0, std::cos(th)}, et{std::cos(th), 0, -std::sin(th)}, ep{0, 1, 0};
            const Vec3 N = lookAt(psi, chi), look = er * N.x + et * N.y + ep * N.z;
            const SpinHit h = S.lookup(psi, chi);
            const double x = psi - shadowAngle(rc);
            if (std::fabs(x) < 1e-3) continue;
            double dphi;
            const bool sky = L.lookupX(kPi - shadowAngle(rc) - (kPi - psi), dphi);
            if (sky != h.sky) { wd = 1; continue; }
            if (sky) wd = std::max(wd, angleBetween(h.dir, bentDirection(er, look, N.x, dphi)));
            Vec3 t = look - er * N.x;
            t = t * (1 / length(t));
            const DiscGeom g{discInner(0), 100};
            const DiscHit dh = discRayTable(D, x, er.z, t.z, cross(t, er).z, g);
            const SpinDisc sd = spinDisc(h, 1e-6, g.rIn, g.rOut);
            if (dh.order >= 0 && sd.order == dh.order && std::fabs(dh.r - g.rIn) > 0.05 && std::fabs(dh.r - g.rOut) > 1) {
                wr = std::max(wr, std::fabs(sd.r / dh.r - 1)); wgg = std::max(wgg, std::fabs(sd.g / dh.g - 1)); hits++;
            }
        }
        check(wd < 3e-4, "spin 1e-6: the spin table's far direction = 0.55.1's closed-form picture (LensTable), |x| > 1e-3: " + f(wd));
        check(hits >= 10 && wr < 5e-3 && wgg < 5e-3, "spin 1e-6: the spin table's disc radius and g = 0.55.1's (DiscTable), " + f(hits) + " hits: " + f(wr) + " " + f(wgg));
    }
    // the stars: a uniformly bright sky stays uniformly bright (lensing keeps surface brightness): averaged over far directions, the summed magnification of
    // all images = the camera's sky outside the shadow over the whole sky
    {
        const SpinStars St(T);
        double sum = 0;
        const int n = 4000;
        std::vector<SpinImage> im;
        for (int k = 0; k < n; k++) {
            const double z = 1 - 2 * (k + 0.5) / n, ph = k * 2.399963229728653, s = std::sqrt(1 - z * z);   // a Fibonacci sphere
            im.clear();
            St.images(Vec3{s * std::cos(ph), s * std::sin(ph), z}, im);
            for (const SpinImage& q : im) sum += q.mag;
        }
        double shadow = 0;
        const int m = 4096;
        for (int k = 0; k < m; k++) shadow += (1 - std::cos(T.edge(2 * kPi * (k + 0.5) / m))) * 2 * kPi / m;   // the cap under the edge
        const double want = (4 * kPi - shadow) / (4 * kPi), got = sum / n;
        check(std::fabs(got / want - 1) < 0.01, "a uniform sky stays uniform: summed magnifications over the far sky = the sky outside the shadow, " + f(got) + " against " + f(want));
        // a star's magnification from the table = the ratio of solid angles from neighbouring rays of the integrator (Riazuelo (51))
        double wm = 0;
        int tested = 0;
        for (int k = 0; k < 6; k++) {
            const double chi = 0.5 + k, pe = T.edge(chi), psi = pe + 0.05 + 0.3 * k;
            const SpinHit c0 = spinRay(0.9, cam, psi, chi, 1e-12);
            im.clear();
            St.images(c0.dir, im);
            const SpinImage* best = nullptr;
            for (const SpinImage& q : im) if (!best || std::hypot(q.psi - psi, std::remainder(q.chi - chi, 2 * kPi)) < std::hypot(best->psi - psi, std::remainder(best->chi - chi, 2 * kPi))) best = &q;
            if (!best) { wm = 1; continue; }
            const double h = 1e-5;
            const Vec3 a1 = spinRay(0.9, cam, psi + h, chi, 1e-12).dir, a0 = spinRay(0.9, cam, psi - h, chi, 1e-12).dir;
            const Vec3 b1 = spinRay(0.9, cam, psi, chi + h, 1e-12).dir, b0 = spinRay(0.9, cam, psi, chi - h, 1e-12).dir;
            const double far = length(cross(a1 - a0, b1 - b0)) / (4 * h * h), camA = std::sin(psi);   // dOmega_far / (dpsi dchi) and dOmega_cam / (dpsi dchi)
            wm = std::max(wm, std::fabs(best->mag / (camA / far) - 1));
            tested++;
        }
        check(tested == 6 && wm < 0.02, "a star's magnification from the table = ratio of solid angles of the integrator's neighbouring rays: " + f(wm));
        // 0.55.6: the bins built on all cores give every star the same images as 0.55.5's one-thread build (kept as SpinStars::kReference): the same
        // number, in the same order, at the same place and brightness, to the last bit; for every catalogue star and 4000 directions over the whole sky
        const SpinStars R(T, SpinStars::kReference), P2(T, 2), P0(T);
        long dirs = 0, imgs = 0, diff = 0;
        std::vector<SpinImage> ia, ib, ic;
        const auto same = [&](const Vec3& d) {
            ia.clear(); ib.clear(); ic.clear();
            R.images(d, ia); P2.images(d, ib); P0.images(d, ic);
            dirs++;
            imgs += static_cast<long>(ia.size());
            if (ia.size() != ib.size() || ia.size() != ic.size()) { diff++; return; }
            for (std::size_t q = 0; q < ia.size(); q++)
                if (ia[q].psi != ib[q].psi || ia[q].chi != ib[q].chi || ia[q].mag != ib[q].mag || ia[q].psi != ic[q].psi || ia[q].chi != ic[q].chi || ia[q].mag != ic[q].mag) diff++;
        };
        for (const orbit::SkyStar& st : orbit::skyData().stars) same(st.dir);
        for (int k = 0; k < n; k++) { const double z = 1 - 2 * (k + 0.5) / n, ph = k * 2.399963229728653, s = std::sqrt(1 - z * z); same(Vec3{s * std::cos(ph), s * std::sin(ph), z}); }
        check(diff == 0 && imgs > 10000, "the stars' bins on all cores = 0.55.5's one-thread build: " + f(dirs) + " directions, " + f(imgs) + " images, " + f(diff) + " differ (place or brightness)");
    }
}

// 0.55.8: Mino's form of the ray equations (mino.h) against KerrBL (geodesic.h, J15 (A.15)), the integrator of every earlier version
static void testMino() {
    unsigned seed = 2024;
    const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
    // 1. the same equations: at random states on a light ray, Mino's rates = rho^2 times KerrBL's, turned into u = 1/r, mu = cos theta, s = -lambda:
    //    du/ds = rho^2 u^2 dr/dzeta, dmu/ds = rho^2 sin theta dtheta/dzeta, dphi/ds = -rho^2 dphi/dzeta, and the second derivative of u from KerrBL's chain rule
    //    d(du/ds)/ds = -rho^2 d/dzeta (u^2 Delta p_r) = -rho^2 [(2/r^2 - 2 a^2/r^3) dr/dzeta p_r + (1 - 2/r + a^2/r^2) dp_r/dzeta]; of mu likewise from
    //    dmu/ds = sin theta p_theta: -rho^2 [cos theta dtheta/dzeta p_theta + sin theta dp_theta/dzeta]
    double w = 0;
    for (int k = 0; k < 200; k++) {
        const double a = std::vector<double>{0.01, 0.6, 0.9, 0.99}[static_cast<std::size_t>(k % 4)];
        const KerrBL ch(a);
        const Camera cam{horizon(a) + 0.5 + 40 * rnd(), 0.2 + 2.7 * rnd(), 0};
        const Vec3 look = lookAt(kPi * rnd(), 2 * kPi * rnd());
        Ray ray;
        if (!ch.launch(cam, look, ray)) continue;
        const double* y = ray.y;
        double dz[kMaxState];
        ch.rhs(ray, y, dz);
        const double r = y[0], th = y[1], u = 1 / r, c = std::cos(th), sn = std::sin(th), rho2 = r * r + a * a * c * c, D = r * r - 2 * r + a * a;
        const double ym[5] = {u, u * u * D * y[3], c, sn * y[4], y[2]};
        double dm[5];
        minoRhs(a, ray.c[0], ray.c[1], ym, dm);
        const double want[5] = {rho2 * u * u * dz[0], -rho2 * ((2 / (r * r) - 2 * a * a / (r * r * r)) * dz[0] * y[3] + (1 - 2 / r + a * a / (r * r)) * dz[3]),
                                rho2 * sn * dz[1], -rho2 * (c * dz[1] * y[4] + sn * dz[4]), -rho2 * dz[2]};
        for (int i = 0; i < 5; i++) w = std::max(w, std::fabs(dm[i] - want[i]) / (1e-12 + std::fabs(want[i]) + std::fabs(dm[i]) + 1e-3));
    }
    check(w < 1e-9, "Mino's form: its rates = rho^2 times KerrBL's (J15 (A.15)) at 200 states on light rays, spin 0.01 to 0.99: " + f(w));
    // 2. the rays against KerrBL's trace at 1e-12, both at the fine table's tolerance 1e-10 (the far direction, b, the equator's crossings as u = 1/r, where the ray
    //    ends) and the conservation laws: the two null conditions at the ray's end, relative to their terms
    struct Case { double a, rc, th; };
    for (const Case cs : {Case{0.01, 20, 1.3}, Case{0.6, 74.1, 1.5107}, Case{0.9, 20, 1.396}, Case{0.99, 6, 1.4}, Case{0.9, 8, 0.4}}) {
        const Camera cam{cs.rc, cs.th, 0};
        double dir[2] = {0, 0}, du[2] = {0, 0}, db = 0, nu = 0, nm = 0;
        int ends = 0, n = 0, pole = 0;
        for (int k = 0; k < 48; k++) {
            const double chi = k < 4 ? kPi / 2 * k : 2 * kPi * rnd(), pe = shadowEdge(cs.a, cam, chi);   // (chi 0 and pi: rays over the pole, KerrBL's)
            for (int band = 0; band < 2; band++) for (int side = 0; side < 2; side++) {
                const double x = pe * std::pow(10.0, band == 0 ? -6 + 2 * rnd() : -2 + 2 * rnd()), psi = side ? pe - x : pe + x;
                if (psi <= 0 || psi >= kPi) continue;
                const SpinHit ref = spinRay(cs.a, cam, psi, chi, 1e-12), m = spinRayMino(cs.a, cam, psi, chi, 1e-10);
                TraceOptions o;
                o.rtol = 1e-10; o.atol = 1e-11;
                const MinoEnd e = traceMino(cs.a, cam, lookAt(psi, chi), o);
                n++;
                if (e.nearPole) { pole++; continue; }
                if (m.sky != ref.sky) { ends++; continue; }
                if (ref.sky) dir[band] = std::max(dir[band], angleBetween(m.dir, ref.dir));
                db = std::max(db, std::fabs(m.b - ref.b));
                for (int q = 0; q < kSpinCross; q++) if (ref.u[q] > 0) du[band] = std::max(du[band], std::fabs(m.u[q] / ref.u[q] - 1));
                double eu, em;
                minoNull(cs.a, e.b, e.q, e.y, eu, em);
                nu = std::max(nu, std::fabs(eu)); nm = std::max(nm, std::fabs(em));
            }
        }
        const std::string at = "Mino's form, a " + f(cs.a) + " r " + f(cs.rc) + " theta " + f(cs.th) + ", " + f(n) + " rays (" + f(pole) + " over the pole: KerrBL's): ";
        check(ends == 0 && db == 0, at + "every ray ends where KerrBL's does (" + f(ends) + " differ), the same b (" + f(db) + ")");
        check(dir[0] < 3e-5 && dir[1] < 5e-8, at + "the far direction against KerrBL at 1e-12, x / psi_e 1e-6..1e-4: " + f(dir[0]) + ", 1e-2..1: " + f(dir[1]) + " rad");
        check(du[0] < 1.5e-3 && du[1] < 1.5e-3, at + "the equator's crossings' radii against KerrBL at 1e-12, near: " + f(du[0]) + ", far: " + f(du[1]));
        check(nu < 3e-9 && nm < 3e-9, at + "the null conditions (du/ds)^2 = U(u), (dmu/ds)^2 = Mu(mu) at every ray's end: " + f(nu) + ", " + f(nm));
    }
    // 3. the pole: a ray passing the axis within sin^2 theta = kMinoPole is left to KerrBL (its phi turns by about pi in a stretch shorter than a step); just outside
    //    that, Mino's far direction against KerrBL at 1e-12 (rows at chi near 0 and pi, the camera's own plane through the axis)
    {
        double wp = 0, near = 1;
        for (double a : {0.01, 0.9}) for (double th : {1.3, 0.4}) for (double base : {0.0, kPi}) for (double dc = 1e-6; dc < 0.3; dc *= 1.5) {
            const Camera cam{20, th, 0};
            const double chi = base + dc, pe = shadowEdge(a, cam, chi), psi = pe + 0.05 * (kPi - pe);
            TraceOptions o;
            o.rtol = 1e-10; o.atol = 1e-11;
            const MinoEnd e = traceMino(a, cam, lookAt(psi, chi), o);
            if (e.nearPole || e.kind != RayEnd::Sky) continue;
            const double c3 = e.q + e.b * e.b - a * a, m2 = 2 * e.q / (c3 + std::sqrt(c3 * c3 + 4 * a * a * e.q));
            near = std::min(near, 1 - m2);
            wp = std::max(wp, angleBetween(e.dir, spinRay(a, cam, psi, chi, 1e-12).dir));
        }
        check(near < 2 * kMinoPole && wp < 1e-6, "Mino's form next to the pole (sin^2 theta down to " + f(near) + "): the far direction against KerrBL at 1e-12: " + f(wp) + " rad");
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.55.9: the spinning hole's closed forms (kerr_closed.h, Gralla & Lupsasca 2020a) and what they need beyond F (elliptic.h)
static double gauss5(const std::function<double(double)>& g, double a, double b, int panels) {
    const double xg[5] = {-0.906179845938664, -0.538469310105683, 0, 0.538469310105683, 0.906179845938664},
                 wg[5] = {0.236926885056189, 0.478628670499366, 0.568888888888889, 0.478628670499366, 0.236926885056189};
    double q = 0;
    for (int i = 0; i < panels; i++) {
        const double l = a + (b - a) * i / panels, r = a + (b - a) * (i + 1) / panels;
        for (int j = 0; j < 5; j++) q += 0.5 * (r - l) * wg[j] * g(0.5 * (l + r) + 0.5 * (r - l) * xg[j]);
    }
    return q;
}
static void testClosedElliptic() {
    // R_C in closed form against the duplication method
    double w = 0;
    for (double x : {0.0, 1e-9, 0.3, 0.999, 0.9995, 1.0, 1.0004, 1.002, 3.0, 1e6}) for (double y : {1e-6, 1.0, 7.0}) w = std::max(w, std::fabs(carlsonRC(x * y, y) / carlsonRCdup(x * y, y) - 1));
    check(w < 1e-14, "R_C in closed form = the duplication method: " + f(w));
    // Pi(n; phi | m), n < 1, any amplitude, m from -30 to 0.99, against a direct quadrature of its integral
    w = 0;
    for (double m : {-30.0, -2.0, -0.3, 0.0, 0.4, 0.9, 0.99}) for (double n : {-5.0, -0.5, 0.3, 0.95}) for (double ph : {0.3, 1.2, 1.57, 2.0, 2.9, -2.5}) {
        const double q = gauss5([&](double t) { const double s = std::sin(t); return 1 / ((1 - n * s * s) * std::sqrt(1 - m * s * s)); }, 0, ph, 4000);
        w = std::max(w, std::fabs(ellPiang(n, std::sin(ph), std::cos(ph), 1 - m) / q - 1));
    }
    check(w < 1e-12, "Pi(n < 1; phi | m) = its quadrature, 168 cases (m -30 to 0.99, phi -2.5 to 2.9): " + f(w));
    // n > 1: the antiderivative continued past the pole (elliptic.h): its difference between two amplitudes on one side of a pole = the quadrature there
    w = 0;
    int nn = 0;
    for (double m : {-30.0, -2.0, 0.0, 0.4, 0.9}) for (double n : {1.5, 4.0, 30.0}) {
        const double p = std::asin(1 / std::sqrt(n));
        const double iv[4][2] = {{0.05, p - 0.05}, {p + 0.03, 1.5}, {1.7, kPi - p - 0.04}, {kPi - p + 0.02, 3.0}};
        for (const auto& ab : iv) {
            if (ab[1] <= ab[0]) continue;
            const double q = gauss5([&](double t) { const double s = std::sin(t); return 1 / ((1 - n * s * s) * std::sqrt(1 - m * s * s)); }, ab[0], ab[1], 20000);
            const double v = ellPiang(n, std::sin(ab[1]), std::cos(ab[1]), 1 - m) - ellPiang(n, std::sin(ab[0]), std::cos(ab[0]), 1 - m);
            w = std::max(w, std::fabs(v / q - 1)); nn++;
        }
    }
    check(nn >= 50 && w < 1e-12, "Pi(n > 1): differences on either side of the poles = the quadrature, " + f(nn) + " intervals: " + f(w));
    // the amplitude: F(am(u | m) | m) = u, m from -30 to 1 - 1e-8, u from -7 to 40 (several periods)
    w = 0;
    for (double m : {-30.0, -2.0, -0.3, 0.0, 0.4, 0.9, 0.99999999}) for (double u : {-7.0, -0.3, 0.1, 1.0, 3.3, 12.0, 40.0}) {
        const double ph = jacobiAm(u, 1 - m), j = std::floor(ph / kPi + 0.5), p = ph - j * kPi;
        w = std::max(w, std::fabs((ellFang(std::sin(p), std::cos(p), 1 - m) + 2 * j * ellKc(1 - m)) / u - 1));
    }
    check(w < 1e-12, "F(am(u | m) | m) = u, m -30 to 1 - 1e-8, u -7 to 40: " + f(w));
}

static void testClosed() {
    testClosedElliptic();
    // 1. the radial roots (GLa (95)): their sum is 0 (GLa (96)), R vanishes at each real one; on the critical curve (GLa (107), (108) at r~ in [r~2, r~3])
    //    r3 = r4 = r~ (GLa: "On the critical curve C+, we have r3 = r4 > r+")
    double ws = 0, wr = 0, wc = 0;
    for (double a : {0.01, 0.6, 0.9, 0.99}) for (int k = 0; k < 40; k++) {
        const double lam = -10 + 20.0 * k / 39, eta = 0.5 + 0.7 * k;
        const ClosedRadial c = closedRoots(a, lam, eta);
        ws = std::max(ws, std::fabs(c.r1 + c.r2 + c.r3 + c.r4) / (std::fabs(c.r1) + std::fabs(c.r4)));
        const auto R = [&](double r) { const double P = r * r + a * a - a * lam, D = r * r - 2 * r + a * a; return P * P - D * (eta + (lam - a) * (lam - a)); };
        for (double r : {c.r1, c.r2, c.r3, c.r4}) if (c.im1 == 0 && c.im3 == 0) wr = std::max(wr, std::fabs(R(r)) / (r * r * r * r + std::fabs(lam * lam + eta) * r * r + 1));
        const double r2t = 2 * (1 + std::cos(2 * std::acos(-a) / 3)), r3t = 2 * (1 + std::cos(2 * std::acos(a) / 3)), rt = r2t + (r3t - r2t) * (k + 0.5) / 40;
        const ClosedRadial cc = closedRoots(a, criticalLambda(a, rt), criticalEta(a, rt));
        wc = std::max(wc, std::max(std::fabs(cc.r3 - rt), std::fabs(cc.r4 - rt)) / rt);
    }
    check(ws < 1e-13 && wr < 1e-12, "the radial roots: r1 + r2 + r3 + r4 = 0 (GLa (96)): " + f(ws) + "; R(r_i) = 0: " + f(wr));
    check(wc < 1e-5, "on the critical curve (GLa (107), (108)) r3 = r4 = r~ (a double root; found to the square root of the rounding): " + f(wc));
    // 2. the radial path integrals from a radius to infinity (GLa App. B, every substitution that reaches infinity) against a direct quadrature of (B4)
    {
        unsigned seed = 11;
        const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
        double wi[6][3] = {};
        int cnt[6] = {};
        for (int k = 0; k < 6000; k++) {
            const double a = std::vector<double>{0.01, 0.6, 0.9, 0.99}[static_cast<std::size_t>(k % 4)];
            const double lam = k % 8 < 4 ? -12 + 24 * rnd() : -2 + 4 * rnd(), eta = k % 8 < 4 ? -1 + 40 * rnd() : -1 + 4 * rnd();
            if (eta < 0 && (std::fabs(lam) > a || eta < -(std::fabs(lam) - a) * (std::fabs(lam) - a))) continue;   // outside the allowed region (GLa (24))
            const double rp = horizon(a), rm = 2 - rp, rs = rp + 0.05 + 30 * rnd();
            const auto R = [&](double r) { const double P = r * r + a * a - a * lam, D = r * r - 2 * r + a * a; return P * P - D * (eta + (lam - a) * (lam - a)); };
            if (R(rs) <= 0) continue;
            const ClosedRadial c = closedRoots(a, lam, eta);
            const int sub = c.im1 != 0 ? 4 : c.im3 != 0 ? 3 : c.r4 > rp ? (rs <= c.r3 ? 1 : 2) : 5;
            if (sub == 1) continue;
            double I0, Ip, Im;
            if (!closedRadialIntegrals(a, lam, eta, rs, std::numeric_limits<double>::infinity(), I0, Ip, Im)) { check(false, "radial integrals: no answer"); continue; }
            double q[3] = {0, 0, 0};
            for (int j = 0; j < 3; j++) q[j] = gauss5([&](double t) { const double r = rs + t / (1 - t), g = 1 / ((1 - t) * (1 - t) * std::sqrt(R(r))); return j == 0 ? g : g / (r - (j == 1 ? rp : rm)); }, 0, 1, 2000);
            const double e[3] = {std::fabs(I0 / q[0] - 1), std::fabs(Ip / q[1] - 1), std::fabs(Im / q[2] - 1)};
            cnt[sub]++;
            for (int j = 0; j < 3; j++) wi[sub][j] = std::max(wi[sub][j], e[j]);
        }
        for (int sub : {2, 3, 4, 5}) {
            // (case (2): near lambda = (r+^2 + a^2) / a the root r3 meets r+ (R(r+) = P(r+)^2 = 0) and the two terms of I+ (B39) cancelled; 0.56.2 writes
            // (B39) without the division by r+ - r3 (kerr_closed.cpp Ipm), so I+ is held to 1e-8 there too (0.55.9 allowed 1e-2))
            // (case (3) at small spin: r- within a relative 1e-4 of r2, I_- is taken as the integral with r2 in its place (kerr_closed.cpp nearR2): 2e-5 of I_-,
            // whose weight in I_phi is of order a^2)
            const double lim = 1e-8, limM = sub == 3 ? 2e-5 : 1e-8;
            check(cnt[sub] > 0 && wi[sub][0] < 1e-11 && wi[sub][1] < lim && wi[sub][2] < limM,
                  "radial path integrals to infinity, substitution " + f(sub) + " (5: case II), " + f(cnt[sub]) + " cases: I_r " + f(wi[sub][0]) + ", I_+ " + f(wi[sub][1]) + ", I_- " + f(wi[sub][2]));
        }
    }
    // 3. every ray of the camera against KerrBL at 1e-12 (the reference of testMino): spin 0.01, 0.6, 0.9, 0.99, cameras far and close in (inside the
    //    photon shell: case (1)), near the axis (vortical rays, case (4)); rays near and far from the shadow's edge, both sides, the rows over the poles
    //    (chi 0, pi: lambda = 0). Counted per substitution and polar type, so that no case is left untested.
    {
        unsigned seed = 7;
        const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
        struct Case { double a, rc, th; };
        int tot[6] = {}, vort = 0, all = 0;
        for (const Case cs : {Case{0.01, 20, 1.3}, Case{0.6, 74.1, 1.5107}, Case{0.9, 20, 1.396}, Case{0.99, 6, 1.4}, Case{0.9, 8, 0.4}, Case{0.9, 2.5, 1.2}, Case{0.6, 3, 0.3}}) {
            const Camera cam{cs.rc, cs.th, 0};
            double dir[2] = {0, 0}, du = 0, db = 0;
            int ends = 0, lost = 0, n = 0, crossN = 0;
            for (int k = 0; k < 60; k++) {
                const double chi = k < 4 ? kPi / 2 * k : 2 * kPi * rnd(), pe = shadowEdge(cs.a, cam, chi);
                for (int band = 0; band < 2; band++) for (int side = 0; side < 2; side++) {
                    const double x = pe * std::pow(10.0, band == 0 ? -6 + 2 * rnd() : -2 + 2 * rnd());
                    const double psi = side == 0 && band == 1 ? pe + (kPi - pe) * rnd() : side ? pe - x : pe + x;
                    if (psi <= 0 || psi >= kPi) continue;
                    const SpinHit ref = spinRay(cs.a, cam, psi, chi, 1e-12);
                    const ClosedEnd e = traceClosed(cs.a, cam, lookAt(psi, chi), kSpinCross);
                    n++;
                    if (e.kind == RayEnd::Lost) { lost++; continue; }
                    tot[e.radial]++; vort += e.vortical;
                    if ((e.kind == RayEnd::Sky) != ref.sky) { ends++; continue; }
                    db = std::max(db, std::fabs(e.b - ref.b));
                    if (ref.sky) dir[band] = std::max(dir[band], angleBetween(e.dir, ref.dir));
                    for (int q = 0; q < kSpinCross; q++) {
                        if (!(ref.u[q] > 0 && ref.u[q] < 1 / (horizon(cs.a) + 2e-3))) continue;   // (the real crossings; spinRay continues the rest inside the horizon)
                        crossN++;
                        du = std::max(du, q < e.nCross ? std::fabs(e.u[q] / ref.u[q] - 1) : 1.0);
                    }
                }
            }
            all += n;
            const std::string at = "closed forms, a " + f(cs.a) + " r " + f(cs.rc) + " theta " + f(cs.th) + ", " + f(n) + " rays: ";
            check(lost == 0 && ends == 0 && db == 0, at + "every ray answered (" + f(lost) + " not), ends where KerrBL's does (" + f(ends) + " differ), the same b (" + f(db) + ")");
            check(dir[0] < 3e-6 && dir[1] < 5e-8, at + "the far direction against KerrBL at 1e-12, x / psi_e 1e-6..1e-4: " + f(dir[0]) + " rad (testMino's limit 3e-5), farther: " + f(dir[1]) + " (5e-8)");
            check(du < 1e-6, at + f(crossN) + " crossings of the equator, their radii against KerrBL at 1e-12: " + f(du) + " (testMino's limit 1.5e-3)");
        }
        std::printf("info: closed forms against KerrBL: %d rays; substitution (1) %d, (2) %d, (3) %d, (4) %d, case II %d; polar type A %d, B (vortical) %d\n", all, tot[1], tot[2],
                    tot[3], tot[4], tot[5], all - vort, vort);
        check(tot[1] > 0 && tot[2] > 0 && tot[3] > 0 && tot[4] > 0 && tot[5] > 0 && vort > 0, "closed forms: every radial substitution, case II and both polar types met by the rays above");
    }
    // 4. spin towards 0 against the non-spinning closed form (schwarzschild.h, Luminet 1979; testIntegratorVsClosed's rays and limit, camera in the plane).
    //    Near the edge the far direction changes as 1/x with b, and the spin moves b's critical value by about a: so spin 1e-12 for the limit, and the
    //    difference at spins 1e-9, 1e-10, 1e-11 shrinks in proportion to the spin (the first-order effect of the spin, not a rounding floor).
    //    (i = 0, psi = 0: a ray straight out along e_r has eta + (lambda - a)^2 = 0, GLa's excluded principal null ray (77); not used.)
    double wa[4] = {0, 0, 0, 0};
    for (int ia = 0; ia < 4; ia++) {
        const double a = std::vector<double>{1e-12, 1e-11, 1e-10, 1e-9}[static_cast<std::size_t>(ia)];
        double worst = 0;
        int n = 0;
        for (double rO : {2.5, 3.5, 6.0, 30.0, 1000.0}) {
            const Camera cam{rO, kPi / 2, 0};
            const double edge = kPi - shadowAngle(rO);
            for (int i = 1; i < 31; i++) {
                const double x = edge * std::pow(1e-4, i / 29.0), psi = edge - x, tilt = 0.37 + 0.9 * i;
                const Vec3 look{std::cos(psi), std::sin(psi) * std::sin(tilt), std::sin(psi) * std::cos(tilt)};
                const ClosedEnd e = traceClosed(a, cam, look, 0);
                const Bend B = bendFromCamera(rO, psi);
                if (e.kind != RayEnd::Sky || B.captured) { check(false, "spin " + f(a) + ": a ray outside the shadow escapes, rO " + f(rO)); continue; }
                const Vec3 d = bentDirection(Vec3{1, 0, 0}, Vec3{look.x, look.z, -look.y}, look.x, B.dphi);
                worst = std::max(worst, angleBetween(d, e.dir) / (2e-8 + 1e-11 / x));
                n++;
            }
        }
        wa[ia] = worst;
        if (ia == 0) check(n == 150 && worst < 1, "closed forms at spin 1e-12 = the non-spinning closed form (schwarzschild.h), 150 rays to 1e-4 rad from the edge: worst " + f(worst) + " of the limit 2e-8 + 1e-11/x rad");
    }
    check(std::fabs(wa[2] / wa[1] - 10) < 0.5 && std::fabs(wa[3] / wa[2] - 10) < 0.5, "closed forms: the difference from the non-spinning form grows in proportion to the spin (1e-11, 1e-10, 1e-9: "
          + f(wa[1]) + ", " + f(wa[2]) + ", " + f(wa[3]) + " of the limit)");
}

// 0.55.8: the table made while the view moves (kSpinMoving) against the integrator at full tolerance (KerrBL, 1e-12): no worse than 0.55.7's coarse table
// (KerrBL at 1e-8 for every ray, the same grid) on the same rays, in each band of x / psi_e, its b, and its disc's radius and g (the measures of testSpinTable;
// within 2 %: two integrators of one tolerance, sampled at 480 places); each table's numbers are printed (REPORT 0.55.8)
static void testMovingTable() {
    struct Case { double a, rc, th; };
    for (const Case cs : {Case{0.01, 20, 1.3}, Case{0.6, 74.1, 1.5107}, Case{0.9, 20, 1.396}, Case{0.99, 6, 1.4}, Case{0.9, 8, 0.4}}) {
        const Camera cam{cs.rc, cs.th, 0};
        unsigned seed = 7;
        const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
        struct P { double psi, chi, x; int side; SpinHit h; };
        std::vector<P> ps;
        for (int k = 0; k < 240; k++) {
            const double chi = 2 * kPi * rnd(), pe = shadowEdge(cs.a, cam, chi);
            const int b = k % 4;
            const double x = pe * std::pow(10.0, b == 0 ? -5 + 2 * rnd() : b == 1 ? -3 + 2 * rnd() : b == 2 ? -1 + rnd() : -0.5 + 0.5 * rnd());
            for (int side = 0; side < 2; side++) {
                const double psi = side == 0 ? pe + x : pe - x;
                if (psi > 0 && psi < kPi) ps.push_back({psi, chi, x / pe, side, spinRay(cs.a, cam, psi, chi, 1e-12)});
            }
        }
        const double rin = discInner(cs.a);
        const auto measure = [&](const SpinTable& T, double out[8]) {
            for (int i = 0; i < 8; i++) out[i] = 0;
            for (const P& q : ps) {
                const SpinHit tb = T.lookup(q.psi, q.chi);
                const int b = q.x < 1e-3 ? 0 : q.x < 1e-1 ? 1 : 2;
                if (q.side == 0) out[b] = std::max(out[b], angleBetween(q.h.dir, tb.dir));
                out[3] = std::max(out[3], std::fabs(q.h.b - tb.b) / (1 + std::fabs(q.h.b)));
                const SpinDisc dr = spinDisc(q.h, cs.a, rin, 100), dt = spinDisc(tb, cs.a, rin, 100);
                bool fold = false;
                for (int k = 0; k + 1 < kSpinCross; k++) if (q.h.u[k] > 0 && q.h.u[k + 1] > 0 && std::fabs(q.h.u[k] - q.h.u[k + 1]) < 0.3 * q.h.u[k]) fold = true;
                if (dr.order >= 0 && dr.order == dt.order && !fold && std::fabs(dr.r - rin) > 0.05 && std::fabs(dr.r - 100) > 1) {
                    const int bd = dr.order <= 1 && q.x >= 1e-2 ? 0 : 1;
                    out[4 + bd] = std::max(out[4 + bd], std::fabs(dt.r / dr.r - 1)); out[6 + bd] = std::max(out[6 + bd], std::fabs(dt.g / dr.g - 1));
                }
            }
        };
        // (0.55.7's coarse table at its own size, 32 x 64 x 256; 0.55.9's moving table has more rows, spin_sky.h)
        const SpinTable O(cs.a, cs.rc, cs.th, 32, 64, 256, nullptr, 0, SpinFill{1e-8, false}), M(cs.a, cs.rc, cs.th, kSpinChiCoarse, kSpinSCoarse,
                          kSpinEdgeCoarse, nullptr, 0, kSpinMoving);
        double o[8], m[8];
        measure(O, o); measure(M, m);
        bool ok = M.ok() && M.mismatches() == 0;
        std::string txt;
        const char* name[8] = {"dir x/psi_e 1e-5..1e-3", "dir 1e-3..0.1", "dir 0.1..1", "b", "disc r near", "disc r far/further", "disc g near", "disc g far/further"};
        for (int i = 0; i < 8; i++) { ok = ok && m[i] <= 1.02 * o[i] + 1e-9; txt += std::string(" ") + name[i] + " " + f(m[i]) + " (0.55.7 " + f(o[i]) + ");"; }
        check(ok, "the moving table, a " + f(cs.a) + " r " + f(cs.rc) + " theta " + f(cs.th) + ": " + f(M.fillMs()) + " ms (0.55.7's coarse " + f(O.fillMs()) + " ms), mismatches " +
                  f(M.mismatches()) + ", against KerrBL at 1e-12:" + txt);
        std::printf("info: moving table a %g r %g: %.1f ms (0.55.7 %.1f ms)%s\n", cs.a, cs.rc, M.fillMs(), O.fillMs(), txt.c_str());
    }
}

// the lab's spin setting and readout (lab.h): all from the module
// ---- 0.82.0: the camera handles as the Orbit Lab's (lab.h CameraMotion, orbit/camera_motion.h). References: the Orbit Lab's 0.74.0 numbers in
// orbit_view.cpp (0.01 rad a point; the speed falls by e^-7.5 a second, stops below 0.05 rad/s, at most 2.5 rad/s), 0.81.0's jump of 15 % a notch
// (main.cpp: dist x 1.15^-notches, clamped to 2.2..1000), the pitch limits 0.01 rad from each pole, and the exact sum of a fading speed (v0 / k).
// The cross-check against OrbitView itself (same rate, same direction) is in test_app.cpp testBlackHoleCamera.
static void testCameraMotion() {
    const double dt = 1.0 / 60;
    check(orbit::kTurnPerPoint == 0.01 && orbit::kMomentumFade == 7.5 && orbit::kMomentumStop == 0.05 && orbit::kMomentumMax == 2.5 && orbit::kWheelZoomSeconds == 0.15,
          "the shared numbers are the Orbit Lab's of 0.74.0 (0.01 rad a point, fade 7.5 /s, stop 0.05 rad/s, at most 2.5 rad/s, 0.15 s a wheel step)");
    {   // the turn per point
        Settings s = settingsDefaults(); CameraMotion m;
        s.pitch = kPi / 2;
        const double y0 = s.yaw, p0 = s.pitch;
        dragTurn(s, m, 25, 0);
        check(std::fabs(std::remainder(s.yaw - y0, 2 * kPi) + 0.25) < 1e-12 && s.pitch == p0, "a drag of 25 points to the right turns the camera 0.25 rad round the axis (0.01 rad a point)");
        const double y1 = s.yaw;
        dragTurn(s, m, 0, -20);
        check(std::fabs(s.pitch - (p0 + 0.2)) < 1e-12 && s.yaw == y1, "a drag of 20 points up tilts it 0.2 rad (0.01 rad a point)");
        Settings t = settingsDefaults();
        t.pitch = kPi - 0.05;
        dragTurn(t, m, 0, -100);
        check(t.pitch > kPi && camTheta(t.pitch) >= 1e-3 && camTheta(t.pitch) <= kPi - 1e-3, "a drag past the pole crosses into the back hemisphere with theta strictly inside (0, pi)");
    }
    // a steady drag of v points a frame, held for n frames, then released (dx, dy per frame); returns the speed at release
    const auto dragFor = [&](Settings& s, CameraMotion& m, double dx, double dy, int n) {
        grab(m);
        for (int k = 0; k < n; k++) { dragTurn(s, m, dx, dy); cameraTick(s, m, dt, false); }
        return std::hypot(m.vYaw, m.vPitch);
    };
    {   // the released speed falls by the shared fade and stops below the shared stop speed; the yaw moves by the exact integral of the speed
        Settings s = settingsDefaults(); CameraMotion m;
        s.pitch = kPi / 2;
        const double v = dragFor(s, m, 2, 0, 30);                       // 2 points a frame at 60 frames a second: 1.2 rad/s
        check(std::fabs(v - 1.2) < 1e-6 && m.vYaw < 0, "while dragged the speed follows the drag (1.2 rad/s for 2 points a frame at 60 Hz)");
        release(m, false);
        check(std::fabs(m.vYaw + 1.2) < 1e-6, "on release the speed is kept");
        bool fade = true, step = true, ended = false;
        int frames = 0;
        const double f = std::exp(-7.5 * dt), g = (1 - f) / 7.5;
        while (cameraMoving(m) && frames < 1000) {
            const double v0 = m.vYaw, y0 = s.yaw;
            cameraTick(s, m, dt, false);
            frames++;
            step = step && std::fabs(std::remainder(s.yaw - y0 - v0 * g, 2 * kPi)) < 1e-12;
            if (m.vYaw != 0) fade = fade && std::fabs(m.vYaw - v0 * f) <= 1e-15 * std::fabs(v0);
            else ended = std::fabs(v0 * f) < 0.05 && std::fabs(v0) >= 0.05;
        }
        check(fade && step, "each frame the speed falls by e^(-7.5 dt) and the turn is its exact integral over the frame");
        check(ended && frames == int(std::ceil(std::log(1.2 / 0.05) / (7.5 * dt))), "it stops at the first frame below 0.05 rad/s (" + std::to_string(frames) + " frames)");
        const double y = s.yaw;
        for (int k = 0; k < 10; k++) cameraTick(s, m, dt, false);
        check(s.yaw == y, "once stopped it stays");
    }
    for (double fdt : {1.0 / 255, 1.0 / 60, 0.05}) {                     // a flick coasts at most kMomentumMax / kMomentumFade (2.5 / 7.5 = 0.333 rad), at any frame rate
        Settings s = settingsDefaults(); CameraMotion m;
        s.pitch = kPi / 2;
        grab(m);
        for (int k = 0; k < 5; k++) { dragTurn(s, m, 300, 0); cameraTick(s, m, fdt, false); }
        release(m, false);
        const double vr = std::hypot(m.vYaw, m.vPitch), y0 = s.yaw;
        double total = 0;
        for (int k = 0; k < 10000 && cameraMoving(m); k++) { const double y = s.yaw; cameraTick(s, m, fdt, false); total += std::fabs(std::remainder(s.yaw - y, 2 * kPi)); }
        check(std::fabs(vr - 2.5) < 1e-12 && total <= 2.5 / 7.5 && total > 0.9 * 2.5 / 7.5 && std::fabs(std::remainder(s.yaw - y0, 2 * kPi)) <= 2.5 / 7.5,
              "a flick at " + std::to_string(int(std::lround(1 / fdt))) + " frames a second is capped at 2.5 rad/s and coasts " + std::to_string(total) + " rad, at most 2.5 / 7.5");
    }
    {   // a press stops it; Reduce motion: no coasting; a turn set by someone else stops it
        Settings s = settingsDefaults(); CameraMotion m;
        dragFor(s, m, 3, 0, 10); release(m, false);
        cameraTick(s, m, dt, false);
        grab(m);
        const double y = s.yaw;
        cameraTick(s, m, dt, false); cameraTick(s, m, dt, false);
        check(s.yaw == y && !cameraMoving(m), "a press stops a coasting turn");
        release(m, false);
        dragFor(s, m, 3, 0, 10); release(m, true);
        check(!cameraMoving(m), "with Reduce motion nothing coasts");
        dragFor(s, m, 3, 0, 10); release(m, false);
        cameraTick(s, m, dt, false);
        resetView(s);
        const Settings r = s;
        cameraTick(s, m, dt, false);
        check(s.yaw == r.yaw && s.pitch == r.pitch && !cameraMoving(m), "Reset view stops a coasting turn where it puts the camera");
    }
    {   // 0.99.8: a flick towards either pole glides cleanly over it while camTheta stays strictly inside (0, pi)
        for (double dy : {-6.0, 6.0}) {                                      // 3 frames of 6 points: 0.18 rad, then a glide of up to 0.33 rad
            Settings s = settingsDefaults(); CameraMotion m;
            s.pitch = dy < 0 ? kPi - 0.25 : 0.25;
            dragFor(s, m, 0, dy, 3); release(m, false);
            bool okTh = true, crossed = false;
            for (int k = 0; k < 2000 && cameraMoving(m); k++) {
                cameraTick(s, m, dt, false);
                const double th = camTheta(s.pitch);
                okTh = okTh && th >= 1e-3 && th <= kPi - 1e-3;
                if (s.pitch > kPi) crossed = true;
            }
            check(okTh && crossed, "a flick " + std::string(dy < 0 ? "up" : "down") + " towards the pole: glides smoothly over the pole with theta inside (0, pi)");
        }
    }
    {   // the wheel's eased step ends exactly where 0.81.0's jump ended (dist x 1.15^-notches, clamped)
        struct Case { double d0; std::vector<double> notches; };
        for (const Case& c : {Case{50, {1}}, Case{50, {-1}}, Case{50, {1, 1}}, Case{7.3, {2, -1, 3}}, Case{2.3, {3}}, Case{900, {-2}}, Case{1000, {-1}}, Case{2.2, {1}}}) {
            Settings s = settingsDefaults(), old = settingsDefaults(); CameraMotion m;
            setDistance(s, c.d0); setDistance(old, c.d0);
            bool mono = true, between = true;
            for (double n : c.notches) {
                setDistance(old, old.dist * std::pow(1.15, -n));             // 0.81.0's jump (main.cpp)
                const double from = s.dist;
                stepDistance(s, m, n, false);
                for (int k = 0; k < 3 && m.zoomOn; k++) { const double d = s.dist; cameraTick(s, m, dt, false); mono = mono && (n > 0 ? s.dist <= d : s.dist >= d);
                                                          between = between && s.dist >= std::min(from, m.zoomTo) && s.dist <= std::max(from, m.zoomTo); }   // (a notch before the last has ended)
            }
            for (int k = 0; k < 100 && m.zoomOn; k++) { const double d = s.dist; cameraTick(s, m, dt, false); mono = mono && (s.dist - d) * (old.dist - c.d0) >= 0; }
            Settings r = settingsDefaults(); CameraMotion rm;
            setDistance(r, c.d0);
            for (double n : c.notches) stepDistance(r, rm, n, true);
            std::string ns;
            for (double n : c.notches) ns += (ns.empty() ? "" : ", ") + f(n);
            char b[260];
            std::snprintf(b, sizeof b, "the eased steps (%s notches) from %.4g GM/c^2 end at %.17g = 0.81.0's jumps' %.17g (Reduce motion, at once: %.17g)", ns.c_str(), c.d0, s.dist, old.dist, r.dist);
            check(!m.zoomOn && s.dist == old.dist && r.dist == old.dist && !rm.zoomOn && between, b);
        }
        Settings s = settingsDefaults(); CameraMotion m;
        stepDistance(s, m, 1, false);
        const double d0 = s.dist;
        double t = 0;
        while (m.zoomOn && t < 1) { cameraTick(s, m, 0.01, false); t += 0.01; }
        check(std::fabs(t - 0.15) < 0.011 && d0 == 50 && s.dist == 50 / 1.15, "a notch takes 0.15 s (the Orbit Lab's wheel step)");
        stepDistance(s, m, 1, false);
        cameraTick(s, m, 0.01, false);
        setDistance(s, 20);                                                // the slider moves the camera during a step: the slider wins
        cameraTick(s, m, 0.01, false);
        check(s.dist == 20 && !m.zoomOn, "the distance slider during an eased step wins");
    }
    {   // the readout depends only on yaw, pitch and distance: the same after a drag and glide that end there
        Settings a = settingsDefaults(); CameraMotion m;
        setSpin(a, 0.9);
        dragFor(a, m, 5, -3, 8); release(m, false);
        for (int k = 0; k < 200 && cameraMoving(m); k++) cameraTick(a, m, dt, false);
        Settings b = settingsDefaults(); setSpin(b, 0.9);
        b.yaw = a.yaw; b.pitch = a.pitch; b.dist = a.dist;
        const Readout ra = readout(a), rb = readout(b);
        check(ra.omega == rb.omega && ra.shadowWideDeg == rb.shadowWideDeg && ra.shadowHighDeg == rb.shadowHighDeg && ra.distKm == rb.distKm, "the readout after a glide is the readout of its yaw, pitch and distance");
    }
}

static void testSpinLab() {
    Settings s = settingsDefaults();
    check(s.spin == 0, "the lab opens at spin 0 (the real holes' spin is not measured)");
    setSpin(s, 2); check(s.spin == kSpinTop, "the spin is clamped to the tested top " + f(kSpinTop));
    setSpin(s, -1); check(s.spin == 0, "and to 0 below");
    setSpin(s, 0.7);
    std::map<std::string, std::string> kv;
    saveSettings(s, kv);
    check(loadSettings(kv) == s && loadSettings(kv).spin == 0.7, "the spin survives a restart (settings key blackhole.spin)");
    kv["spin"] = "1.5"; check(loadSettings(kv).spin == 0, "a spin above the top in the file keeps the default");
    for (const char* key : {"sgra", "m87", kFeedingKey}) { Settings p = s; applyPreset(p, key); check(p.spin == 0, std::string("the preset ") + key + " starts at spin 0"); }
    setSpin(s, 0.9);
    s.disc = true;
    setDistance(s, 20);
    const Readout r = readout(s);
    check(r.horizonM == horizon(0.9) && r.rIn == discInner(0.9) && r.efficiency == discEfficiency(0.9), "the readout's horizon, inner edge and efficiency at spin 0.9 are BPT (2.6), (2.21) and 1 - E(r_ms)");
    const KerrMetric m = kerrMetric(0.9, 20, s.pitch);
    check(std::fabs(r.omega - 2 * 0.9 * 20 / m.Sigma2) < 1e-15 && std::fabs(r.turnSeconds - 2 * kPi / r.omega * r.rgM / 299792458.0) < 1e-9 * r.turnSeconds,
          "the camera is carried round at omega = 2ar / Sigma^2 (J15 (A.2)): one turn in " + f(r.turnSeconds) + " s for Sagittarius A*'s mass");
    const Camera cam{20, s.pitch, 0};
    check(std::fabs(r.shadowWideDeg - (shadowEdge(0.9, cam, kPi / 2) + shadowEdge(0.9, cam, -kPi / 2)) * 180 / kPi) < 1e-9 &&
          r.shadowHighDeg >= (shadowEdge(0.9, cam, 0) + shadowEdge(0.9, cam, kPi)) * 180 / kPi - 1e-9, "the shadow's width (the chord across) and height (0.99.0: highest to lowest, at least the chord up-down) from the closed test: " + f(r.shadowWideDeg) + " x " + f(r.shadowHighDeg));
    const DiscPhys dp = discPhys(s);
    check(dp.aSigned == 0.9 && discGeom(s).rIn == discInner(0.9), "the disc's physics and edges follow the spin (the gas orbits with it)");
    {   // Sagittarius A* seen from Earth at spin 0.99 with the spin axis across the line of sight: 6 sqrt(3) GM/c^2 up-down (PeT Table III), narrower across
        Settings e = settingsDefaults();
        setSpin(e, 0.99);
        e.pitch = kPi / 2;
        const Readout q = readout(e);
        const double perM = q.earthShadowMuas / (2 * std::sqrt(27.0));
        check(std::fabs(q.earthHighMuas / (6 * std::sqrt(3.0) * perM) - 1) < 1e-6 && q.earthWideMuas < q.earthHighMuas, "Sagittarius A* at spin 0.99 seen side-on from Earth: " + f(q.earthWideMuas) + " x " + f(q.earthHighMuas) + " microarcsec (6 sqrt(3) M up-down, PeT Table III)");
    }
    Settings z = s; setSpin(z, 0);
    const Readout r0 = readout(z);
    check(std::fabs(r0.shadowDeg - 2 * shadowAngle(20) * 180 / kPi) < 1e-12 && std::fabs(r0.rIn - 6) < 1e-12, "spin 0 keeps the closed forms of 0.55.1 (Synge's shadow, r_ms = 6)");
}


// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.55.3: the looks. The Film look's numbers against James et al. 2015 (J15): from the extract next to the module's data
// (data/blackhole/arxiv/1502.03808_james2015.extract.txt), or, with PL_SOURCES_DIR set, from the saved original in the sources repo (and every block of the
// extract must be found in it, line ends as LF and trailing blanks dropped, as tools/check_sources.py does).
static std::string gunzip(const std::string& gz) {
    if (gz.size() < 18 || static_cast<unsigned char>(gz[0]) != 0x1f || static_cast<unsigned char>(gz[1]) != 0x8b || gz[2] != 8) return "";
    const int flg = static_cast<unsigned char>(gz[3]);
    std::size_t at = 10;
    if (flg & 4) at += 2 + (static_cast<unsigned char>(gz[at]) | (static_cast<unsigned char>(gz[at + 1]) << 8));
    if (flg & 8) { while (at < gz.size() && gz[at]) at++; at++; }
    if (flg & 16) { while (at < gz.size() && gz[at]) at++; at++; }
    if (flg & 2) at += 2;
    if (at >= gz.size()) return "";
    int n = 0;
    char* out = stbi_zlib_decode_noheader_malloc(gz.data() + at, static_cast<int>(gz.size() - at), &n);
    if (!out) return "";
    std::string s(out, static_cast<std::size_t>(n));
    STBI_FREE(out);
    return s;
}
static std::string stripTrailing(const std::string& t) {
    std::string o;
    std::size_t i = 0;
    while (i <= t.size()) {
        std::size_t e = t.find('\n', i);
        if (e == std::string::npos) e = t.size();
        std::string ln = t.substr(i, e - i);
        while (!ln.empty() && (ln.back() == ' ' || ln.back() == '\t' || ln.back() == '\r')) ln.pop_back();
        o += ln;
        if (e < t.size()) o += '\n';
        i = e + 1;
    }
    return o;
}
static void testLooks() {
    const std::string ex = readExtract("blackhole/arxiv/1502.03808_james2015.extract.txt");
    std::string text = ex;
    if (const char* src = std::getenv("PL_SOURCES_DIR")) {
        const std::string orig = stripTrailing(gunzip(readBytes(std::string(src) + "/data/blackhole/arxiv/1502.03808_james2015.txt.gz")));
        check(orig.size() > 100000, "J15: the saved original read from the sources repo (" + std::to_string(orig.size()) + " bytes)");
        int blocks = 0, found = 0;
        for (std::size_t b = ex.find("\n#--- begin"); b != std::string::npos; b = ex.find("\n#--- begin", b + 1)) {
            const std::size_t s0 = ex.find('\n', b + 1) + 1, e0 = ex.find("#--- end", s0);
            if (e0 == std::string::npos) break;
            blocks++;
            if (orig.find(ex.substr(s0, e0 - s0)) != std::string::npos) found++;
        }
        check(blocks >= 10 && found == blocks, "J15: every block of the extract is in the original (" + std::to_string(found) + " of " + std::to_string(blocks) + ")");
        text = orig;
    }
    const auto one = [&](const char* key, int n, int k) { const std::vector<double> v = numbersAfter(text, key, n); return static_cast<int>(v.size()) > k ? v[static_cast<std::size_t>(k)] : -1.0; };
    // 0.100.2: the Film look is gone (DECISIONS.md 30 Nov 2026). J15's far view stays as a geometry for the sky and table checks (sky_card.cpp kFarView,
    // blackhole_view.cpp's "film" table case): spin 0.6, the disc from 9.26 to 18.70 M, the camera at 74.1 M and 86.56 deg from the spin axis
    check(one("slowed the spin to a/M = ", 1, 0) == 0.6, "far view: spin 0.6 = J15 section 4.1.1 p. 26");
    check(one("outer radii r = ", 1, 0) == 9.26 && one("\nand r = ", 1, 0) == 18.70, "far view: disc edges 9.26 and 18.70 M = Figure 13's caption");
    check(one("a camera at rc = ", 1, 0) == 74.1 && one("M and θc = ", 2, 1) == 86.56, "far view: camera at 74.1 M, 86.56 deg = Figure 13's caption");
}

// 0.100.2 (the owner's decision of 30 Nov 2026: the Film look removed): a settings file from 0.100.1 or older that chose Film loads cleanly as Real, and
// saving writes "real". This fails on 0.100.1, where "film" loaded as the Film look.
static void testLookFilmLoad() {
    Look l = Look::Real;
    check(lookFromKey("film", l) && l == Look::Real && lookFromKey("real", l) && l == Look::Real && !lookFromKey("cinema", l), "look keys: real, and an old film as Real");
    check(std::string(lookKey(Look::Real)) == "real", "the look key written: real");
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    setSpin(s, 0.3);
    std::map<std::string, std::string> m;
    saveSettings(s, m);
    m["look"] = "film";
    const Settings o = loadSettings(m);
    check(o.look == Look::Real && o.spin == 0.3 && o.disc && o.preset == kFeedingKey, "an old file with look=film opens as Real, with its own spin, disc and preset");
    check(shown(o).spin == 0.3 && shown(o).disc == o.disc, "and the picture shows the file's own spin and disc (no film spin)");
    std::map<std::string, std::string> back;
    saveSettings(o, back);
    check(back["look"] == "real", "saved again: look=real (" + back["look"] + ")");
    m.erase("look");
    check(loadSettings(m).look == Look::Real, "a settings file without the look opens as Real");
    m["look"] = "cinema";
    check(loadSettings(m).look == Look::Real, "an unknown look opens as Real");
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.55.4, one true exposure (light.h): the Sun's V magnitude from Willmer 2018 (the extract; the saved original with PL_SOURCES_DIR), the catalogue's mag is V
// (the HYG README), the bridge's identity, Pogson's rule, the screen's faintest step, the readout's numbers
static std::string checkedExtract(const std::string& rel, const std::string& orig, const std::string& who) {
    const std::string ex = readExtract(rel);
    std::string text = ex;
    if (const char* src = std::getenv("PL_SOURCES_DIR")) {
        const std::string raw = readBytes(std::string(src) + "/data/" + orig);
        const std::string o = stripTrailing(orig.size() > 3 && orig.compare(orig.size() - 3, 3, ".gz") == 0 ? gunzip(raw) : raw);
        int blocks = 0, found = 0;
        for (std::size_t b = ex.find("\n#--- begin"); b != std::string::npos; b = ex.find("\n#--- begin", b + 1)) {
            const std::size_t s0 = ex.find('\n', b + 1) + 1, e0 = ex.find("#--- end", s0);
            if (e0 == std::string::npos) break;
            blocks++;
            if (o.find(ex.substr(s0, e0 - s0)) != std::string::npos) found++;
        }
        check(o.size() > 1000 && blocks >= 2 && found == blocks, who + ": every block of the extract is in the saved original (" + std::to_string(found) + " of " + std::to_string(blocks) + ")");
        text = o;
    }
    return text;
}

static void testTrueLight() {
    const std::string w = checkedExtract("photometry/willmer2018_arxiv1804.07788.extract.txt", "photometry/willmer2018_arxiv1804.07788.txt.gz", "Willmer 2018");
    const std::vector<double> row = numbersAfter(w, "Johnson V  ", 10);
    check(row.size() == 10 && row[0] == kSunAbsV && row[3] == kSunV, "the Sun's V magnitudes = Willmer 2018 Table 3, Johnson V: absolute (2) " + f(row.size() > 0 ? row[0] : 0) +
          ", apparent (5) " + f(row.size() > 3 ? row[3] : 0));
    check(w.find("App         App       App") != std::string::npos && w.find("(Vega)     (AB)     (ST)     (Vega)") != std::string::npos && w.find("the ap-") != std::string::npos,
          "Table 3: columns (2) and (5) are the absolute and the apparent magnitude in the Vega system");
    check(numbersAfter(w, "the Sun are MB = 5.44, MV = ", 1) == std::vector<double>{kSunAbsV}, "the abstract's M_V = 4.81");
    // Willmer's two columns differ by the distance modulus of 1 AU: 5 log10(10 pc / 1 AU), the parsec 648000/pi au (presets.h parsecM): both printed to 0.01
    const double dm = 5 * std::log10(10 * parsecM() / units::kAU);
    check(std::fabs((kSunAbsV - kSunV) - dm) <= 0.01, "absolute - apparent = the distance modulus of 1 AU (" + f(kSunAbsV - kSunV) + " against " + f(dm) + ")");
    const std::string hyg = checkedExtract("stars/hyg_readme.extract.txt", "stars/hyg_readme.md", "HYG README");
    check(hyg.find("`mag`: The star's apparent visual magnitude.") != std::string::npos && hyg.find("adjusted to the V magnitude scale to match the \"mag\" field") != std::string::npos,
          "the catalogue's mag is the V magnitude (HYG README fields 12 and 25)");
    // the bridge
    const double om = sunSolidAngle(), a = units::kSunRadius / units::kAU;
    check(std::fabs(om / (kPi * a * a) - 1) < 1e-15 && std::fabs(om - 6.8e-5) < 0.1e-5, "the Sun's disc seen from 1 AU: pi (R_Sun / au)^2 = " + f(om) + " sr");
    check(std::fabs(starSurface(kSunV, om) - 1) < 1e-14, "the identity: a star of the Sun's magnitude spread over the Sun's disc is the Sun's surface (" + f(starSurface(kSunV, om)) + ")");
    check(std::fabs(starLight(1.0) / starLight(6.0) / 100 - 1) < 1e-13 && std::fabs(starLight(-1.46) / starLight(0.0) / std::pow(10.0, 0.4 * 1.46) - 1) < 1e-13,
          "the stars' relative light is still Pogson's rule (5 magnitudes = 100 times)");
    {   // the night sky's rule (orbit/sky.h) is one function, the tone map is the true rule's input
        bool same = true;
        for (double m : {-1.5, 0.0, 3.3, 6.6}) { const orbit::StarDraw a1 = orbit::starDraw(m), a2 = orbit::starDrawLight(orbit::kStarFaintLight * std::pow(10.0, -0.4 * orbit::kStarGamma * (m - orbit::kStarFaintMag))); same = same && a1.radius == a2.radius && a1.alpha == a2.alpha; }
        check(same, "starDraw = starDrawLight of the tone-mapped light (one rule)"); }
    // the screen's faintest step: 0.5 of 255 after the sRGB linear segment
    check(std::fabs(kScreenStep * 12.92 * 255 - 0.5) < 1e-15, "the faintest step: 12.92 x 255 x L = 0.5 (rounds to code 1)");
    // a star at the middle of a 1280 x 800 picture, field of view 90 degrees (K = 400 / (pi / 4) points per radian)
    const double K = 400 / (kPi / 4), pt = 1 / (K * K), sirius = -1.46;
    check(std::fabs(pointSolidAngle(K, 640, 400, 640, 400) - pt) < 1e-20 && pointSolidAngle(K, 640, 400, 1280, 800) < pt, "a square point's solid angle: 1 / K^2 at the middle, less towards the edge (sin th / th)");
    const TrueSkyNumbers t = trueSkyNumbers(sirius, 100, 100, pt);
    check(std::fabs(t.starY - starLight(sirius) / (starDotArea() * pt)) < 1e-30 && std::fabs(t.fainter * t.starY / 100 - 1) < 1e-12, "the readout: the star's dot's luminance and the disc's over it (" + f(t.fainter) + " times)");
    check(std::fabs(t.belowStep - kScreenStep * 100 / t.starY) < 1e-9 * t.belowStep && t.belowStep > 1e6, "at a white of 100 Suns' surfaces Sirius is far below the screen's step (" + f(t.belowStep) + " times)");
    check(!starVisible(sirius, t.showsAtWhite * 1.001, pt) && starVisible(sirius, t.showsAtWhite * 0.999, pt), "the star shows exactly from the exposure the readout names (" + f(t.showsAtWhite) + ")");
    check(std::log2(t.belowStep) < kEvMax, "that exposure is inside the slider's range (0.70.0: " + f(std::log2(t.belowStep)) + " stops brighter)");
    check(starTrueLight(sirius, 1, pt) / starTrueLight(sirius, 10, pt) == 10, "ten times the white, a tenth of the light on the screen");
    // the settings
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    check(!s.trueSky && s.glare && !trueSkyOn(s) && glareOn(s), "defaults: the sky Shown, the eye's glare on (with the disc, Real)");
    s.trueSky = true;
    check(trueSkyOn(s), "True brightness on with the disc and Real");
    Settings d2 = s; d2.disc = false;
    check(!trueSkyOn(d2) && !glareOn(d2), "no disc: neither");
    std::map<std::string, std::string> m;
    s.glare = false;
    saveSettings(s, m);
    check(m["skybeside"] == "true" && m["glare"] == "off" && loadSettings(m).trueSky && !loadSettings(m).glare, "saved and read back");
    m.erase("skybeside"); m.erase("glare");
    check(!loadSettings(m).trueSky && loadSettings(m).glare, "a 0.55.3 file: Sky Shown, the eye's glare (the default)");
}

// 0.55.4, the eye's glare (light.h): the CIE general disability glare equation as both saved papers print it, its range and the app's eye; conservation by
// quadrature; the veil on a picture against the direct sum, the function itself from a point, the light conserved (light leaving the picture counted)
static void testGlare() {
    const std::string b = checkedExtract("blackhole/glare/bara2023_arxiv2212.09103.extract.txt", "blackhole/glare/bara2023_arxiv2212.09103.txt.gz", "Bara & Bao-Varela 2023");
    const std::string v = checkedExtract("blackhole/glare/vandenberg2013_straylight_review.extract.txt", "blackhole/glare/vandenberg2013_straylight_review.txt.gz", "van den Berg et al. 2013");
    check(b.find("10     5 0.1 · 𝑝          𝐴 4") != std::string::npos && b.find("+ (   +       ) [1 + (     ) ] + 2.5 · 10−3 · 𝑝 ,") != std::string::npos &&
          b.find("𝜃3    𝜃2   𝜃             62.5") != std::string::npos, "Bara Eq. (2): 10/theta^3 + (5/theta^2 + 0.1 p/theta)[1 + (A/62.5)^4] + 2.5e-3 p");
    check(v.find("= 10/θ 3 + [5/θ 2 + 0.1 · p/θ] · 1 + [A/62.5]4") != std::string::npos && v.find("+ 2.5 · 10−3 · p,") != std::string::npos,
          "van den Berg et al. 2013 p. 15 prints the same equation (CIE report equation 11)");
    check(b.find("valid for 𝜃 ranging from 0.1°") != std::string::npos && b.find("to the limit of the visual field (~100°)") != std::string::npos && b.find("units of inverse steradians") != std::string::npos,
          "its range, 0.1 to 100 degrees, and its unit, sr^-1 (Bara section 2)");
    check(b.find("observer of age 35 yr and pigmentation factor p=0.5") != std::string::npos && kEyeAge == 35 && kEyePigment == 0.5 &&
          b.find("equal to 0 for dark eyes, 0.5 for brown, and 1.0 for blue-green ones.") != std::string::npos, "the app's eye: 35 years, p = 0.5 (brown; Figure 2's average observer)");
    check(b.find("normalized such that its integral across the visual field is unity") != std::string::npos && v.find("At 90 degrees the integrated value is 1 by") != std::string::npos,
          "the whole PSF is normalised to 1 (both papers)");
    // the formula, written here, at angles across its range, three eyes
    double worst = 0;
    for (double A : {20.0, 35.0, 80.0})
        for (double p : {0.0, 0.5, 1.0})
            for (double th : {0.1, 0.25, 1.0, 3.0, 10.0, 30.0, 60.0, 100.0}) {
                const double want = 10 / std::pow(th, 3) + (5 / std::pow(th, 2) + 0.1 * p / th) * (1 + std::pow(A / 62.5, 4)) + 2.5e-3 * p;
                worst = std::max(worst, std::fabs(glarePsf(th, A, p) / want - 1));
            }
    check(worst < 1e-14, "Psi = the printed formula at 8 angles from 0.1 to 100 degrees, ages 20, 35, 80, p 0, 0.5, 1 (" + f(worst) + ")");
    check(glarePsf(0.0999) == 0 && glarePsf(100.01) == 0 && glarePsf(0.1) > 0 && glarePsf(100) > 0, "outside 0.1 to 100 degrees: nothing (the model's range)");
    // conservation: the share between 0.1 and 100 degrees by two quadratures; the rest stays within 0.1 degrees, so the whole integrates to one
    const double s = glareShare(), sg = glareShareGauss(kEyeAge, kEyePigment);
    check(std::fabs(s - sg) < 1e-9 && s > 0 && s < 1, "the share spread from 0.1 to 100 degrees, s = " + f(s) + " (Simpson in ln theta) = " + f(sg) + " (Gauss-Legendre); 1 - s = " + f(1 - s) +
          " stays within 0.1 degrees: the whole is 1");
    check(glareShare(80, 1) > glareShare(20, 0), "an older, lighter eye spreads more (" + f(glareShare(20, 0)) + " at 20 and p 0, " + f(glareShare(80, 1)) + " at 80 and p 1)");
    // a single bright point at the middle of a fisheye picture that holds the whole 100 degrees: its light conserved, the function itself given back
    {   const int W = 600, H = 600;
        const double K = 300 / (100 * kPi / 180) * 1.02;   // 100 degrees at 294 pixels from the middle
        const GlareGrid g = glareGrid(W, H, 300, 300, K);
        std::vector<float> src(static_cast<std::size_t>(g.nx) * g.ny * 3, 0.0f), veil;
        const int ci = static_cast<int>(300 / g.b), cj = ci;
        for (int k = 0; k < 3; k++) src[3 * (static_cast<std::size_t>(cj) * g.nx + ci) + k] = 1000.0f;
        GlareSums su;
        glareVeil(g, src, veil, &su);
        const double E = 1000 * glareBlockSolidAngle(g, ci, cj);
        check(std::fabs(su.spread / (3 * s * E) - 1) < 1e-12, "a point: the light spread is s x its light (three channels)");
        check(std::fabs(su.laid / su.spread - 1) < 0.01, "a point: the veil lays the light it spreads, the whole 100 degrees inside the picture (" + f(su.laid / su.spread) + ", limit 1 %); " +
              std::to_string(g.nx) + " x " + std::to_string(g.ny) + " blocks of " + std::to_string(g.b) + " px, " + f(su.ms) + " ms");
    }
    {   // the function itself: a point at the middle of a finer picture (0.1 degrees a pixel, 60 degrees to the edge), the veil along a row against E Psi
        const int W = 1201, H = 1201;
        const double K = 600 / (60 * kPi / 180);
        const GlareGrid g = glareGrid(W, H, 600.5, 600.5, K);
        std::vector<float> src(static_cast<std::size_t>(g.nx) * g.ny * 3, 0.0f), veil;
        const int ci = static_cast<int>(600.5 / g.b), cj = ci;
        for (int k = 0; k < 3; k++) src[3 * (static_cast<std::size_t>(cj) * g.nx + ci) + k] = 1000.0f;
        glareVeil(g, src, veil);
        const double E = 1000 * glareBlockSolidAngle(g, ci, cj), X0 = (ci + 0.5) * g.b;
        double wf = 0;
        std::string at;
        for (double th : {1.0, 2.0, 3.0, 5.0, 8.0, 10.0, 12.0, 16.0, 20.0, 25.0, 30.0, 35.0, 40.0, 55.0}) {
            const int i = static_cast<int>(std::lround((X0 + th * kPi / 180 * K) / g.b - 0.5));
            const double thAt = ((i + 0.5) * g.b - X0) / K * 180 / kPi;
            const double r = veil[3 * (static_cast<std::size_t>(cj) * g.nx + i)] / (E * glarePsf(thAt));
            wf = std::max(wf, std::fabs(r - 1));
            at += " " + f(thAt) + ":" + f(r);
        }
        check(wf < 0.03, "a point gives the function itself back from 1 to 55 degrees (blocks of " + std::to_string(g.b) + " px = " + f(g.b / K * 180 / kPi) +
              " deg; veil / (E Psi):" + at + "; limit 3 %)");
    }
    // the coarse levels against the direct sum of every pair (a small picture, a bright ring like a disc's image)
    {   const int W = 128, H = 80;
        const double K = 40 / (kPi / 4);
        const GlareGrid g = glareGrid(W, H, 64, 40, K);
        std::vector<float> src(static_cast<std::size_t>(g.nx) * g.ny * 3, 0.0f), veil, ref;
        for (int j = 0; j < g.ny; j++)
            for (int i = 0; i < g.nx; i++) {
                const double r = std::hypot((i + 0.5) * g.b - 64, ((j + 0.5) * g.b - 40) * 3);
                if (r > 20 && r < 30) for (int k = 0; k < 3; k++) src[3 * (static_cast<std::size_t>(j) * g.nx + i) + k] = static_cast<float>(1 + 0.5 * k);
            }
        GlareSums su;
        glareVeil(g, src, veil, &su);
        glareVeilDirect(g, src, ref);
        double mx = 0, worst = 0, tv = 0, tr = 0;
        std::size_t wq = 0;
        for (float q : ref) mx = std::max(mx, static_cast<double>(q));
        for (std::size_t q = 0; q < ref.size(); q++) {
            if (ref[q] > 1e-2 * mx && std::fabs(static_cast<double>(veil[q]) / ref[q] - 1) > worst) { worst = std::fabs(static_cast<double>(veil[q]) / ref[q] - 1); wq = q; }
            tv += static_cast<double>(veil[q]); tr += static_cast<double>(ref[q]);
        }
        check(worst < 0.03 && std::fabs(tv / tr - 1) < 0.005, "the levels against every pair directly: largest difference " + f(worst) + " at block " + std::to_string(wq / 3 % g.nx) + ", " + std::to_string(wq / 3 / g.nx) +
              " of " + std::to_string(g.nx) + " x " + std::to_string(g.ny) + " (veil " + f(ref[wq] / mx) + " of the largest; limit 3 % where the veil is above 1 % of its largest: farther out, near the model's 100 degrees, coarse blocks straddle its edge), total " + f(tv / tr - 1) + " (limit 0.5 %)");
    }
    // light leaving the picture counted: a point near the edge of a 90 degree picture; the part of Psi outside the picture by quadrature over the sphere
    {   const int W = 400, H = 250;
        const double K = 125 / (kPi / 4), cx = 200, cy = 125;
        const GlareGrid g = glareGrid(W, H, cx, cy, K);
        const int ci = g.nx - 3, cj = g.ny / 2;
        std::vector<float> src(static_cast<std::size_t>(g.nx) * g.ny * 3, 0.0f), veil;
        for (int k = 0; k < 3; k++) src[3 * (static_cast<std::size_t>(cj) * g.nx + ci) + k] = 1.0f;
        GlareSums su;
        glareVeil(g, src, veil, &su);
        const double E = glareBlockSolidAngle(g, ci, cj);
        int x0 = ci * g.b, x1 = std::min(W, x0 + g.b), y0 = cj * g.b, y1 = std::min(H, y0 + g.b);
        const double X = (x0 + x1) / 2.0, Y = (y0 + y1) / 2.0, dx = (X - cx) / K, dy = (Y - cy) / K, th0 = std::hypot(dx, dy);
        const Vec3 S{std::sin(th0) / th0 * dx, std::sin(th0) / th0 * dy, -std::cos(th0)};
        const Vec3 c1 = cross(S, Vec3{0, 0, 1}), e1 = c1 * (1 / length(c1));
        const Vec3 e2 = cross(S, e1);
        double out = 0;
        const int nt = 4000, np = 720;
        const double l0 = std::log(kGlareMinDeg), l1 = std::log(kGlareMaxDeg), du = (l1 - l0) / nt;
        for (int a = 0; a < nt; a++) {
            const double th = std::exp(l0 + (a + 0.5) * du), tr = th * kPi / 180;
            for (int c = 0; c < np; c++) {
                const double ph = (c + 0.5) * 2 * kPi / np;
                const Vec3 d = S * std::cos(tr) + (e1 * std::cos(ph) + e2 * std::sin(ph)) * std::sin(tr);
                const double rho = std::hypot(d.x, d.y), t2 = std::atan2(rho, -d.z), Xd = cx + d.x / rho * t2 * K, Yd = cy + d.y / rho * t2 * K;
                if (Xd < 0 || Xd >= W || Yd < 0 || Yd >= H) out += glarePsf(th) * std::sin(tr) * tr * du * (2 * kPi / np);
            }
        }
        check(out > 0.05 * s && std::fabs((su.laid / (3 * E) + out) / s - 1) < 0.01, "a point at the edge: laid " + f(su.laid / (3 * E)) + " + outside the picture " + f(out) + " = s " + f(s) +
              " (limit 1 %)");
    }
}

// 0.129.1 (A1): exact geometry reuse and Lagrange interpolation weights for glare (light.cpp / kGlareSumPart).
// Independent double-precision verification of finest target directions, interior and partial-edge interpolation
// weights, odd dimensions, off-centre projections, varied FOVs/block sizes, and light distributions.
static void testGlareA101291() {
    auto spanOf = [](int k, int f, int b, int n, int& a0, int& a1) {
        a0 = k * f * b;
        a1 = std::min((k + 1) * f * b, n);
    };
    auto dirRef = [](double X, double Y, double cx, double cy, double K) -> Vec3 {
        const double dx = (X - cx) / K, dy = (Y - cy) / K;
        const double th = std::min(std::hypot(dx, dy), kPi);
        const double s = th > 1e-12 ? std::sin(th) / th : 1.0;
        return {s * dx, s * dy, -std::cos(th)};
    };
    const double fr[3] = {0.125, 0.5, 0.875};

    // 1. Finest target direction identity: kGlareGeoPart stores dirAt(0.5*(sx0+sx1), 0.5*(sy0+sy1)) for uF=1.
    //    Verify across odd/even sizes, partial edges, off-centre projections, and varied K and b.
    {
        struct Geom { int W, H; double cx, cy, K; };
        const Geom gs[] = {
            {127, 83, 37.25, 19.75, 180.0},
            {331, 205, 140.2, 110.6, 1000.0},
            {2560, 1369, 1280.0, 684.5, 290.0},
            {513, 289, 410.5, 12.25, 1800.0},
        };
        double worstDir = 0;
        for (const Geom& gm : gs) {
            const GlareGrid G = glareGrid(gm.W, gm.H, gm.cx, gm.cy, gm.K);
            for (int j : {0, 1, G.ny / 2, std::max(0, G.ny - 2), G.ny - 1})
                for (int i : {0, 1, G.nx / 2, std::max(0, G.nx - 2), G.nx - 1}) {
                    int x0, x1, y0, y1;
                    spanOf(i, 1, G.b, G.W, x0, x1);
                    spanOf(j, 1, G.b, G.H, y0, y1);
                    const double X = 0.5 * (x0 + x1), Y = 0.5 * (y0 + y1);
                    const Vec3 geo = dirRef(X, Y, G.cx, G.cy, G.K);
                    const Vec3 sum = dirRef(0.5 * (x0 + x1), 0.5 * (y0 + y1), G.cx, G.cy, G.K);
                    worstDir = std::max(worstDir, length(geo - sum));
                }
        }
        check(worstDir == 0.0, "0.129.1 A1: finest target direction matches stored geometry direction exactly (" + f(worstDir) + ")");
    }

    // 2. Lagrange quadratic weights: closed form w(z) = (0.5*z*(z-1), 1 - z^2, 0.5*z*(z+1)) with
    //    z = (p - (ps0 + 0.5*L)) / (0.375*L) against the general 3-node Lagrange product for ALL interior and
    //    partial edge blocks, plus exact interior constants for fine (c in 0..3) and coarse (c in 0..3, k in 0..2).
    {
        const double fineW[4][3] = {
            {1.0, 0.0, 0.0},
            {2.0 / 9.0, 8.0 / 9.0, -1.0 / 9.0},
            {-1.0 / 9.0, 8.0 / 9.0, 2.0 / 9.0},
            {0.0, 0.0, 1.0},
        };
        double worstFine = 0, worstCoarse = 0, worstPartial = 0, worstPoly = 0;
        const int sizes[] = {17, 64, 83, 127, 205, 331, 1369};
        const int bs[] = {1, 2, 3, 4};
        const int fs[] = {1, 4, 16};
        for (int n : sizes) {
            for (int b : bs) {
                for (int fl : fs) {
                    const int nBlocks = (n + fl * b - 1) / (fl * b);
                    for (int q = 0; q < nBlocks; q++) {
                        int s0, s1, ps0, ps1;
                        spanOf(q, fl, b, n, s0, s1);
                        const int pq = q / 4, c = q - 4 * pq;
                        spanOf(pq, 4 * fl, b, n, ps0, ps1);
                        const double L = static_cast<double>(ps1 - ps0);
                        const bool complete = (ps1 - ps0) == 4 * fl * b;
                        double xs[3];
                        for (int m = 0; m < 3; m++) xs[m] = ps0 + L * fr[m];
                        const int nk = (fl == 1) ? 1 : 3;
                        for (int k = 0; k < nk; k++) {
                            const double p = (fl == 1) ? 0.5 * (s0 + s1) : (s0 + (s1 - s0) * fr[k]);
                            // General 3-node Lagrange reference
                            double wRef[3] = {1, 1, 1};
                            for (int m = 0; m < 3; m++)
                                for (int o = 0; o < 3; o++)
                                    if (o != m) wRef[m] *= (p - xs[o]) / (xs[m] - xs[o]);
                            // Closed-form equispaced z formula (valid for both interior and partial!)
                            const double z = (p - (ps0 + 0.5 * L)) / (0.375 * L);
                            const double wClosed[3] = {0.5 * z * (z - 1.0), 1.0 - z * z, 0.5 * z * (z + 1.0)};
                            for (int m = 0; m < 3; m++) worstPartial = std::max(worstPartial, std::fabs(wClosed[m] - wRef[m]));
                            // Check exact quadratic reproduction: Q(x) = 1.7 - 0.03*x + 2.5e-4*x^2
                            auto Q = [](double x) { return 1.7 - 0.03 * x + 2.5e-4 * x * x; };
                            const double qInterp = wClosed[0] * Q(xs[0]) + wClosed[1] * Q(xs[1]) + wClosed[2] * Q(xs[2]);
                            worstPoly = std::max(worstPoly, std::fabs(qInterp - Q(p)) / std::max(1.0, std::fabs(Q(p))));
                            if (complete) {
                                if (fl == 1) {
                                    for (int m = 0; m < 3; m++) worstFine = std::max(worstFine, std::fabs(fineW[c][m] - wRef[m]));
                                } else {
                                    const double zInt = static_cast<double>(8 * c + 3 * k - 15) / 12.0;
                                    const double wInt[3] = {0.5 * zInt * (zInt - 1.0), 1.0 - zInt * zInt, 0.5 * zInt * (zInt + 1.0)};
                                    for (int m = 0; m < 3; m++) worstCoarse = std::max(worstCoarse, std::fabs(wInt[m] - wRef[m]));
                                }
                            }
                        }
                    }
                }
            }
        }
        check(worstFine < 1e-14 && worstCoarse < 1e-14 && worstPartial < 1e-14 && worstPoly < 1e-12,
              "0.129.1 A1: Lagrange weights exact (fine " + f(worstFine) + ", coarse " + f(worstCoarse) +
              ", partial " + f(worstPartial) + ", quad poly " + f(worstPoly) + ")");
    }

    // 3. CPU hierarchical glareVeil vs glareVeilDirect on odd dimensions, off-centre projection,
    //    isolated bright source, very faint source, thin ring, empty, and dense distributions.
    {
        const int W = 127, H = 83;
        const double cx = 37.25, cy = 19.75, K = 300.0;
        const GlareGrid G = glareGrid(W, H, cx, cy, K);
        const std::size_t n3 = static_cast<std::size_t>(G.nx) * G.ny * 3;
        // Empty light -> exact zero
        {
            std::vector<float> src(n3, 0.0f), veil;
            glareVeil(G, src, veil);
            float mx = 0;
            for (float v : veil) mx = std::max(mx, std::fabs(v));
            check(mx == 0.0f, "0.129.1 A1: empty light produces exact zero glare veil");
        }
        // Very faint positive source + isolated bright source + thin ring on odd off-centre grid
        {
            std::vector<float> src(n3, 0.0f), veil, ref;
            for (int j = 0; j < G.ny; j++)
                for (int i = 0; i < G.nx; i++) {
                    const double X = (i + 0.5) * G.b - cx, Y = (j + 0.5) * G.b - cy;
                    const double r = std::hypot(X, Y);
                    float* p = &src[3 * (static_cast<std::size_t>(j) * G.nx + i)];
                    if (r > 22.0 && r < 26.0) { p[0] = 2.0f; p[1] = 1.5f; p[2] = 0.8f; }
                }
            src[3 * (static_cast<std::size_t>(G.ny - 1) * G.nx + (G.nx - 1)) + 0] = 1e-6f;
            src[3 * (static_cast<std::size_t>(G.ny / 3) * G.nx + G.nx / 4) + 1] = 250.0f;
            glareVeil(G, src, veil);
            glareVeilDirect(G, src, ref);
            double mx = 0, worst = 0, tv = 0, tr = 0;
            for (float v : ref) mx = std::max(mx, static_cast<double>(v));
            for (std::size_t q = 0; q < ref.size(); q++) {
                if (ref[q] > 1e-2 * mx) worst = std::max(worst, std::fabs(static_cast<double>(veil[q]) / ref[q] - 1.0));
                tv += veil[q]; tr += ref[q];
            }
            check(worst < 0.03 && std::fabs(tv / tr - 1.0) < 0.005,
                  "0.129.1 A1: odd off-centre grid hierarchical vs direct (worst " + f(worst) + ", total " + f(tv / tr - 1.0) + ")");
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.56.4: moving gas, step 1 (PLAN_MOVINGGAS section 7; gas.h): the clocks and periods (moved from tools/movinggas --check, the same limits), the clump's light
// curve, the pattern
static void testGas() {
    // 1. Kepler far out: the period from BPT (2.16) in seconds against 2 pi (r^3 / GM)^(1/2) in SI (r in metres), 10 Suns, r = 1e6 M
    {
        const double m = 10, r = 1e6, rm = r * gravRadiusM(m);
        const double tBPT = gasPeriod(r, 0.9) * massTimeSeconds(m), tKep = 2 * kPi * std::sqrt(rm * rm * rm / (m * units::kGMSun));
        check(std::fabs(tBPT / tKep - 1) < 1e-8, "gas: Kepler's law far out (r = 1e6 M, spin 0.9): " + f(tBPT) + " s against " + f(tKep) + " s");
    }
    // 2. the gas's clock against the normalisation u.u = -1 with J15 (A.1)'s metric, its energy -u_t against BPT (2.12); the camera's clock against 1 / hoverShift
    {
        double w1 = 0, w2 = 0, w3 = 0;
        for (double a : {0.0, 0.6, 0.9, 0.998})
            for (double r : {innermostStable(a, true), 6.0, 10.0, 30.0}) {
                const KerrMetric mt = kerrMetric(a, r, kPi / 2);
                const double W = gasOmega(r, a), gtt = -mt.alpha * mt.alpha + mt.omega * mt.omega * mt.varpi * mt.varpi, gtp = -mt.omega * mt.varpi * mt.varpi,
                             gpp = mt.varpi * mt.varpi;
                const double utNorm = 1 / std::sqrt(-(gtt + 2 * gtp * W + gpp * W * W)), ut = 1 / gasClockRate(r, a);
                w1 = std::max(w1, std::fabs(ut / utNorm - 1));
                w2 = std::max(w2, std::fabs(-(gtt * ut + gtp * W * ut) / orbitEnergy(r, a) - 1));
                for (double th : {0.3, 1.2, kPi / 2}) w3 = std::max(w3, std::fabs(cameraClockRate(a, 3 * r, th) * hoverShift(a, 3 * r, th, 0) - 1));
            }
        check(w1 < 1e-12, "gas clock: dtau/dt = alpha (1 - V^2)^(1/2) (C75 (A7a)) = 1 / u^t of the normalisation with J15 (A.1): " + f(w1));
        check(w2 < 1e-12, "gas clock: -u_t = E / mu of BPT (2.12): " + f(w2));
        check(w3 < 1e-14, "camera clock: alpha = 1 / hoverShift(b = 0) (J15 (A.1)-(A.3)): " + f(w3));
        check(std::fabs(1 / gasClockRate(6, 0) - std::sqrt(2.0)) < 1e-12, "gas clock: a = 0, r = 6 M: u^t = (1 - 3M/r)^(-1/2) = 2^(1/2)");
        check(std::fabs(gasSpeed(6, 0) - 0.5) < 1e-12, "gas: a = 0, r = 6 M: V = 1/2 (the innermost stable orbit at half the speed of light)");
    }
    // 3. published periods (their numbers read from the extracts of the saved papers). GRAVITY 2018: "4 million solar masses near the ISCO ... an orbital period of
    //    31 minutes" (p. 2; their M 4.14e6, section 1); "R ~ 7 +- 0.5 Rg ... P = 40+-8" (p. 3). Wielgus 2022 section 3: M = 4.155e6, t_g = 20.46 s, 74 +- 6 min
    //    = 10.0 - 11.2 r_g (a = 0), 9.8 - 11.0 r_g (a = 1).
    {
        const std::string gr = readExtract("blackhole/arxiv/1810.12641_gravity2018.extract.txt"), wi = readExtract("blackhole/arxiv/2209.09926_wielgus2022.extract.txt");
        const std::vector<double> m414 = numbersAfter(gr, "concentration of ", 1), m4 = numbersAfter(gr, "black hole of ", 1), p31 = numbersAfter(gr, "orbital period of ", 1);
        const std::vector<double> r7 = numbersAfter(gr, "yield R ", 2), p40 = numbersAfter(gr, "period of P = ", 2);
        const std::vector<double> mw = numbersAfter(wi, "Assuming M", 1), tgw = numbersAfter(wi, "we find tg = ", 1), pw = numbersAfter(wi, "measured LP is a co-", 2);
        const std::vector<double> r0 = numbersAfter(wi, "two components, we can", 2), r1 = numbersAfter(wi, "in the loopy period", 2);
        const bool read = m414.size() == 1 && m4.size() == 1 && p31.size() == 1 && r7.size() == 2 && p40.size() == 2 && mw.size() == 1 && tgw.size() == 1 && pw.size() == 2 &&
                          r0.size() == 2 && r1.size() == 2;
        check(read && m414[0] == 4.14 && m4[0] == 4 && p31[0] == 31 && r7[0] == 7 && p40[0] == 40 && p40[1] == 8 && mw[0] == 4.155 && tgw[0] == 20.46 && pw[0] == 74 &&
                  pw[1] == 6 && r0[0] == 10.0 && r0[1] == 11.2 && r1[0] == 9.8 && r1[1] == 11.0,
              "gas: the numbers of GRAVITY 2018 and Wielgus 2022 read from their extracts");
        if (read) {
            const double p = gasPeriod(6, 0) * massTimeSeconds(m4[0] * 1e6) / 60;
            check(std::fabs(p - p31[0]) < 1, "GRAVITY 2018: a = 0, r_ms, 4 million Suns: " + f(p) + " min against \"31 minutes\" (their rounding: 4.14e6 gives " +
                                                 f(gasPeriod(6, 0) * massTimeSeconds(m414[0] * 1e6) / 60) + ")");
            const double p7 = gasPeriod(r7[0], 0) * massTimeSeconds(m414[0] * 1e6) / 60;
            check(std::fabs(p7 - p40[0]) < p40[1], "GRAVITY 2018: a = 0, r = 7 M, 4.14e6 Suns: " + f(p7) + " min, inside 40 +- 8");
            const double tg = massTimeSeconds(mw[0] * 1e6);
            check(std::fabs(tg - tgw[0]) < 0.01, "Wielgus 2022: t_g for 4.155e6 Suns = " + f(tg) + " s against their printed 20.46 s (to its last digit)");
            const double lo0 = gasPeriod(r0[0], 0) * tg / 60, hi0 = gasPeriod(r0[1], 0) * tg / 60, lo1 = gasPeriod(r1[0], 1) * tg / 60, hi1 = gasPeriod(r1[1], 1) * tg / 60;
            const double lo = pw[0] - pw[1], hi = pw[0] + pw[1];
            check(std::fabs(lo0 - lo) < 0.5 && std::fabs(hi0 - hi) < 0.5 && std::fabs(lo1 - lo) < 0.5 && std::fabs(hi1 - hi) < 0.5,
                  "Wielgus 2022: 74 +- 6 min at 10.0 / 11.2 r_g (a = 0): " + f(lo0) + " / " + f(hi0) + "; at 9.8 / 11.0 r_g (a = 1): " + f(lo1) + " / " + f(hi1));
        }
    }
    // 4. the clump's light curve (BL06 (5) on the disc's face, each pixel at its own emission time T - t from the closed forms): spin 0.6, the camera hovering at
    //    60 M 10 degrees above the disc (the plan's view), 120 x 72 pixels, the clump at 6 M. It repeats after one orbit 2 pi / Omega(r_c) (to rounding) and
    //    not after half (by more than a tenth of its peak)
    {
        const double a = 0.6, rIn = innermostStable(a, true), rOut = 12;
        const Camera cam{60, 80 * kPi / 180, 0};
        const int W = 120, H = 72;
        const double fpx = (W / 2.0) / std::tan(12.6 * kPi / 180);
        struct Px { double r, phi, t, w; };
        std::vector<Px> px;
        int orders[3] = {0, 0, 0};
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                const double U = (x + 0.5 - W / 2.0) / fpx, V = -(y + 0.5 - H / 2.0) / fpx, rho = std::sqrt(U * U + V * V);
                const ClosedEnd e = traceClosed(a, cam, lookAt(std::atan(rho), std::atan2(U, -V)), 3, true);
                for (int k = 0; k < e.nCross; k++) {
                    const double r = 1 / e.u[k];
                    if (r < rIn || r > rOut) continue;
                    const double g = discShiftKerr(r, e.b, a), w = 1 / ((1 + rho * rho) * std::sqrt(1 + rho * rho) * fpx * fpx);   // the pixel's solid angle
                    px.push_back(Px{r, e.phi[k], e.t[k], w * std::pow(g, 4) * discFlux(r, a)});
                    orders[std::min(k, 2)]++;
                    break;
                }
            }
        Clump cl;
        cl.a = a; cl.rc = 6; cl.init();
        const double Tc = cl.period();
        const auto L = [&](double T) { double s = 0; for (const Px& p : px) s += p.w * cl.A * cl.density(p.r, p.phi, T - p.t); return s; };
        double peak = 0, dOrbit = 0, dHalf = 0;
        for (int i = 0; i < 60; i++) {
            const double T = 5000 + Tc * i / 60, l = L(T);
            peak = std::max(peak, l);
            dOrbit = std::max(dOrbit, std::fabs(L(T + Tc) - l));
            dHalf = std::max(dHalf, std::fabs(L(T + Tc / 2) - l));
        }
        check(peak > 0 && dOrbit < 1e-9 * peak && dHalf > 0.1 * peak, "clump light curve (spin 0.6, camera at 60 M, 10 degrees above the disc; " + f(orders[0]) +
              " pixels see the disc directly, " + f(orders[1] + orders[2]) + " through a later crossing): one orbit later it differs by " + f(dOrbit / peak) +
              " of its peak, half an orbit later by " + f(dHalf / peak));
    }
    // 5. (0.72-0.78: SKH06's patches; removed with them in 0.79.0: the streaks, testStreaks)
}

// 0.72.0: the moving gas as the lab draws it (written before the card's code; limits fixed before looking). 0.79.0: parts 1-2 (the patches' cells and norms) and
// part 3's bins went with the patches (CLAUDE.md: a removed feature's tests go too).
//  3. the clump's phase for the card (gas.h gasCard) after 10^6 M (and 10^9 M) of running: the phase at the epoch plus Omega tau = phi0 + Omega T (mod 2 pi) within
//     2e-5 rad (tau below the epoch is a float: at most 6.1e-5 M (1024 M until 0.78; 64 M now: 3.8e-6 M), times Omega, with the phase at the epoch as a
//     float, 2 pi x 6e-8)
//  4. the light's travel time at spin 0 (disc.h rayTime, DiscTable::lookupT): against the radial quadrature t = Int dr / ((1 - 2/r) (1 - b^2 (1 - 2/r) / r^2)^(1/2))
//     on the inward part of three rays (1e-8 relative); the table's lookup against rayTime at 200 points on the disc's first crossings (1e-3 relative)
static void testGasCard() {
    // (0.79.0: parts 1-2, the patches' cells and norms, went with the patches; part 3 keeps the clump's phase after 10^6 and 10^9 M of running, within 2e-5 rad)
    {   double worstPhi = 0;
        for (double T : {1e6 + 345.6, 1e9 + 77.7}) {
            Clump c;
            c.a = 0.9; c.rc = 8; c.phi0 = 0.3;
            c.init();
            GasCard k;
            gasCard(true, 0.9, &c, T, k);
            worstPhi = std::max(worstPhi, std::fabs(std::remainder(static_cast<double>(k.C[1]) + c.omega * k.tau - (c.phi0 + c.omega * T), 2 * kPi)));
        }
        check(worstPhi < 2e-5, "gas: the card's clump phase after 10^6 and 10^9 M of running to " + f(worstPhi) + " rad (limit 2e-5: tau's float rounding times Omega, with the epoch's phase's own)");
    }
    {   double worstQ = 0, worstL = 0;
        for (double psi : {2.0, 2.4, 2.8}) {
            const double rO = 30, b = rO * std::sin(psi) / std::sqrt(1 - 2 / rO);
            for (double ph : {0.05, 0.15}) {
                const double r = rayRadius(rO, psi, ph), t = rayTime(rO, psi, ph);
                double q = 0;                                                         // Gauss-Legendre, 64 pieces of 8 points from r to rO
                static const double x8[8] = {-0.9602898564975363, -0.7966664774136267, -0.5255324099163290, -0.1834346424956498, 0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363};
                static const double w8[8] = {0.1012285362903763, 0.2223810344533745, 0.3137066458778873, 0.3626837833783620, 0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763};
                for (int s = 0; s < 64; s++) {
                    const double lo = r + (rO - r) * s / 64, hi = r + (rO - r) * (s + 1) / 64;
                    for (int j = 0; j < 8; j++) {
                        const double rr = 0.5 * (lo + hi) + 0.5 * (hi - lo) * x8[j], fct = 1 - 2 / rr;
                        q += 0.5 * (hi - lo) * w8[j] / (fct * std::sqrt(1 - b * b * fct / (rr * rr)));
                    }
                }
                worstQ = std::max(worstQ, std::fabs(t - q) / q);
            }
        }
        const DiscTable T(30, 256, 128);
        for (int i = 0; i < 200; i++) {
            const double x = (T.alphaSh() - 0.02) * (i + 0.5) / 200 - 0.01, psi = (kPi - T.alphaSh()) - x;
            double tl = 0;
            const double ph = 0.2 + 2.5 * (i * 0.618034 - std::floor(i * 0.618034));
            if (!T.lookupT(x, ph, tl)) continue;
            double u = 0;
            T.lookup(x, ph, u);
            if (!(u > 1.0 / 30 && u < 0.5)) continue;
            worstL = std::max(worstL, std::fabs(tl - rayTime(30, psi, ph)) / rayTime(30, psi, ph));
        }
        check(worstQ < 1e-8 && worstL < 1e-3, "gas: the light's travel time at spin 0 against the radial quadrature (" + f(worstQ) + ", limit 1e-8) and the table's lookup against it (" + f(worstL) + ", limit 1e-3)");
    }
}

// 0.56.4: the azimuth and the time the light took at each disc crossing, in closed form (kerr_closed.h "TIME AND AZIMUTH"), against GLb (72), radial light, and
// the integrator with t added (gas.h KerrBLt)
// the integrator's state over the axis: KerrBL lets theta run past 0 or pi; a point at -theta is the one at theta, phi + pi (the closed forms count the passage)
static void foldAxis(double& th, double& ph) {
    th = std::remainder(th, 2 * kPi);
    if (th < 0) { th = -th; ph += kPi; }
}
class KerrBLtz : public KerrBLt {   // KerrBLt with the affine parameter itself as y[7] (to stop a looser run at the same zeta)
public:
    explicit KerrBLtz(double a) : KerrBLt(a) {}
    bool launch(const Camera& cam, const Vec3& look, Ray& ray) const override {
        if (!KerrBLt::launch(cam, look, ray)) return false;
        ray.n = 8; ray.y[7] = 0;
        return true;
    }
    void rhs(const Ray& ray, const double* y, double* dy) const override { KerrBLt::rhs(ray, y, dy); dy[7] = 1; }
};
// 0.98.2: the Kerr ray fixes. Each part failed on 0.98.1.
// 1. mino.h minoMuMax: the polar turning point nearest the axis, the larger root x+ of a^2 x^2 + c3 x - q = 0 (Mu(mu) = q - c3 mu^2 - a^2 mu^4 = 0, mino.h;
//    c3 = q + b^2 - a^2). A vortical ray (q < 0) of b = 0 reaches the axis: with b = 0 the discriminant is (q + a^2)^2, so x+ = 1 exactly (derived here).
//    0.98.1 took x+ = 0 for q <= 0, so traceMino never marked such a ray nearPole.
// 2. rootsOf at B = 0 (a = 0.5, lambda = 0.25, eta = -0.0625: B = 2 (eta + (lambda - a)^2) = 0 exactly, a principal null ray, sin^2 theta = 1/2): R(r) =
//    r^4 + A r^2 + C = (r^2 + 1/8)^2, so the roots are +-i/sqrt(8), twice, and Int dr / sqrt R = atan(r / al) / al (al^2 = 1/8), Int dr / ((r - p) sqrt R) =
//    [ln|r - p| - ln(r^2 + al^2) / 2 - (p / al) atan(r / al)] / (p^2 + al^2) (partial fractions, derived here). 0.98.1 gave NaN (B / (4 z) = 0 / 0).
// 3. readout's photon orbit: the prograde circular photon orbit at the hole's spin, the root of r^(3/2) - 3 r^(1/2) + 2 a = 0 (Bardeen, Press & Teukolsky 1972,
//    ApJ 178, 347, the circular orbits' denominator r^(3/2) - 3 r^(1/2) + 2 a = 0; M = 1). 0.98.1 gave 3 (a = 0) at every spin.
// 4. traceClosed's moving gas with the disc's thickness: phi and t at the surface hit (tauS), as closedStateAt has them there (its phi is the one testSpinSurface095
//    checks against the integrator); 0.98.1 took them at the plane's crossing.
static void testKerrFixes0982() {
    {   // 1
        check(std::fabs(minoMuMax(0.9, 0, -0.3) - 1) < 1e-15, "0.98.2: a vortical ray of b = 0 (a 0.9, q -0.3) reaches the axis: mu^2 max = 1 (" + f(minoMuMax(0.9, 0, -0.3)) + ")");
        const double a = 0.9, b = 0.5, q = -0.05, x = minoMuMax(a, b, q), c3 = q + b * b - a * a;
        const auto Mu = [&](double m2) { return q - c3 * m2 - a * a * m2 * m2; };
        check(x > 0 && x < 1 && std::fabs(Mu(x)) < 1e-15 && Mu(x + 1e-6) < 0 && Mu(x - 1e-6) > 0, "0.98.2: a vortical ray's mu^2 max is the larger root of Mu (" + f(x) + ", Mu " + f(Mu(x)) + ")");
        // q > 0 tiny with c3 < 0: x+ = 1 exactly (b = 0, as above); 0.98.1's 2 q / (c3 + sqrt(c3^2 + 4 a^2 q)) divides by a difference of near-equal numbers
        const double q2 = 1e-15, c32 = q2 - a * a, old = 2 * q2 / (c32 + std::sqrt(c32 * c32 + 4 * a * a * q2));
        check(std::fabs(minoMuMax(a, 0, q2) - 1) < 1e-12 && std::fabs(old - 1) > 1e-6, "0.98.2: q > 0, c3 < 0: no cancellation (mu^2 max " + f(minoMuMax(a, 0, q2)) + ", 0.98.1's form " + f(old) + ")");
        check(minoMuMax(0.5, 2, 3) == 2 * 3 / ((3 + 4 - 0.25) + std::sqrt((3 + 4 - 0.25) * (3 + 4 - 0.25) + 4 * 0.25 * 3)), "0.98.2: c3 > 0: the same number as 0.98.1 (bit for bit)");
        // a camera 0.05 rad from the axis looking almost at the hole: a vortical ray that comes within kMinoPole of the axis
        TraceOptions o;
        const MinoEnd e = traceMino(0.9, Camera{20, 0.05, 0}, lookAt(0.001, 0.3), o);
        check(e.q < 0 && 1 - minoMuMax(0.9, e.b, e.q) < kMinoPole && e.nearPole, "0.98.2: traceMino marks a vortical ray near the axis nearPole (q " + f(e.q) + ", b " + f(e.b) + ")");
    }
    {   // 2
        const double a = 0.5, lam = 0.25, eta = -0.0625, al = std::sqrt(0.125), p = horizon(a), rs = 10, r = 50;
        const ClosedRadial c = closedRoots(a, lam, eta);
        const bool fin = std::isfinite(c.r1 + c.r2 + c.r3 + c.r4 + c.im1 + c.im2 + c.im3 + c.im4);
        check(fin && std::fabs(c.r1) < 1e-12 && std::fabs(c.r4) < 1e-12 && std::fabs(std::fabs(c.im1) - al) < 1e-12 && std::fabs(std::fabs(c.im4) - al) < 1e-12 && c.sub == 4,
              "0.98.2: B = 0 (a principal null ray): the roots +-i/sqrt(8) twice, finite (r1 " + f(c.r1) + ", im1 " + f(c.im1) + ", im4 " + f(c.im4) + ", case " + std::to_string(c.sub) + ")");
        double I0 = 0, Ip = 0, Im = 0;
        const bool ok = closedRadialIntegrals(a, lam, eta, rs, r, I0, Ip, Im);
        const double want0 = (std::atan(r / al) - std::atan(rs / al)) / al;
        const auto Phi = [&](double x, double pp) { return (std::log(std::fabs(x - pp)) - 0.5 * std::log(x * x + al * al) - pp / al * std::atan(x / al)) / (pp * pp + al * al); };
        const double wantP = Phi(r, p) - Phi(rs, p), wantM = Phi(r, 2 - p) - Phi(rs, 2 - p);
        check(ok && std::fabs(I0 - want0) < 1e-12 * std::fabs(want0) && std::fabs(Ip - wantP) < 1e-10 * std::fabs(wantP) && std::fabs(Im - wantM) < 1e-10 * std::fabs(wantM),
              "0.98.2: B = 0: the radial integrals in closed form (I0 " + f(I0) + " / " + f(want0) + ", I+ " + f(Ip) + " / " + f(wantP) + ", I- " + f(Im) + " / " + f(wantM) + ")");
    }
    {   // 3
        for (const double a : {0.5, 0.9, 0.99}) {
            Settings s = settingsDefaults();
            setSpin(s, a);
            const double r = readout(s).photonOrbitM, res = r * std::sqrt(r) - 3 * std::sqrt(r) + 2 * s.spin;
            check(std::fabs(res) < 1e-12 && r < 3 - 1e-3 && r > horizon(s.spin), "0.98.2: the readout's photon orbit at spin " + f(s.spin) + " is the prograde one (" + f(r) + " M, r^1.5 - 3 r^0.5 + 2a = " + f(res) + ")");
        }
        Settings s0 = settingsDefaults();
        setSpin(s0, 0);
        check(readout(s0).photonOrbitM == 3, "0.98.2: the readout's photon orbit at spin 0 is still 3 M");
    }
    {   // 4
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, 0.9); setDistance(s, 20);
        s.pitch = (90 - 8) * kPi / 180;
        DiscGeom g;
        g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const Camera cam{s.dist, s.pitch, 0};
        int hits = 0, bad = 0, moved = 0;
        double worst = 0;
        for (int i = 0; i < 40; i++)
            for (int j = 0; j < 12; j++) {
                const Vec3 look = lookAt(0.05 + 0.6 * i / 40.0, 2 * kPi * j / 12.0);
                const ClosedEnd e = traceClosed(s.spin, cam, look, kClosedCross, true, &g);
                for (int k = 0; k < e.nCross && k < kSurfaceOrders; k++) {
                    if (!(e.uS[k] > 0)) continue;
                    ClosedState st, sc;
                    if (!closedStateAt(s.spin, cam, look, e.tauS[k], st)) continue;
                    hits++;
                    const double d = std::max(std::fabs(e.phi[k] - st.phi), std::fabs(e.t[k] - st.t) / std::max(1.0, std::fabs(st.t)));
                    worst = std::max(worst, d);
                    if (!(d < 1e-9)) bad++;
                    const ClosedEnd e0 = traceClosed(s.spin, cam, look, kClosedCross, true);   // (no surface: the crossing's)
                    if (k < e0.nCross && std::fabs(e0.phi[k] - e.phi[k]) > 1e-9) moved++;
                }
            }
        check(hits > 50 && bad == 0 && moved > 0, "0.98.2: the moving gas's phi and t at the thick disc's surface hit (" + std::to_string(hits) + " hits, worst " + f(worst) + ", " + std::to_string(moved) + " moved off the plane's)");
    }
}

static void testClosedTime() {
    // 1. GLb (72), a = 0: successive crossings of the plane by a ray just outside the shadow's edge are delayed by tau_0 = 3 sqrt(3) pi M, held to the limit of
    //    tools/movinggas's integrator check (1e-4: the delay tends to tau_0 as the ray nears the edge)
    {
        const Camera cam{1e4, 1.0, 0};
        const double edge = std::asin(3 * std::sqrt(3.0) * std::sqrt(1 - 2 / cam.r) / cam.r);   // Synge's edge (b = 3 sqrt(3) M; schwarzschild.h cameraImpact)
        const ClosedEnd e = traceClosed(0.0, cam, lookAt(edge * (1 + 4e-9), 0.3), kClosedCross, true);
        int kb = 0;
        for (int k = 0; k + 1 < e.nCross; k++)
            if (std::fabs(1 / e.u[k] - 3) + std::fabs(1 / e.u[k + 1] - 3) < std::fabs(1 / e.u[kb] - 3) + std::fabs(1 / e.u[kb + 1] - 3)) kb = k;
        const double tau0 = 3 * std::sqrt(3.0) * kPi, d = e.nCross >= 5 ? e.t[kb + 1] - e.t[kb] : 0;
        check(e.kind == RayEnd::Sky && e.nCross >= 5 && std::fabs(d / tau0 - 1) < 1e-4, "closed t: GLb (72), a = 0: the delay between successive crossings near the edge " + f(d) +
              " M against 3 sqrt(3) pi = " + f(tau0) + " (" + f(e.nCross) + " crossings, at r = " + f(1 / e.u[kb]) + ", " + f(1 / e.u[kb + 1]) + ")");
    }
    // 2. nearly radial light at a = 0 (psi = 1e-5 from the hole's direction: b = 1e-3 M; the radial ray itself is GLa's excluded principal ray (77)): from 100 M
    //    to r2 against t = r1 - r2 + 2 ln((r1 - 2)/(r2 - 2)) (dt/dr = 1 / (1 - 2/r)); the ray's angular momentum adds at most b^2 / (2 r2) (dt/dr =
    //    1 / ((1 - 2/r)(1 - b^2 (1 - 2/r) / r^2)^(1/2))): the limit b^2 / r2
    {
        const Camera cam{100, 1.2, 0};
        double worst = 0, lim = 0;
        for (double tau : {0.02, 0.09, 0.2}) {
            ClosedState st;
            if (!closedStateAt(0.0, cam, lookAt(1e-5, 0.4), tau, st)) { worst = 1e9; continue; }
            const double ref = cam.r - st.r + 2 * std::log((cam.r - 2) / (st.r - 2)), b = cam.r * 1e-5 / std::sqrt(1 - 2 / cam.r);
            worst = std::max(worst, std::fabs(st.t - ref) / (b * b / st.r));
            lim = b * b / st.r;
        }
        check(worst < 1, "closed t: nearly radial light at a = 0 against its closed form: the worst difference " + f(worst) + " of b^2 / r2 (" + f(lim) + " M at the last)");
    }
    // 3. against the integrator (KerrBLt at rtol 1e-12) for every radial substitution and both polar types, spins 0.01, 0.6, 0.9, 0.99 (testClosed's cameras):
    //    at the crossings (r, phi, t) and at three points along each ray (r, cos theta, phi, t at the integrator's own Mino time; vortical rays never cross).
    //    THE LIMIT is what the integrator reaches: per camera and per number, the largest difference between the integrator at 1e-10 and at 1e-12 (the same
    //    crossings; along the ray, at the same Mino time). The closed forms are held to it against the 1e-12 run. Plus, at spins 0.6, 0.9, 0.99 and 0.01 (camera at
    //    1000 M there), rays with lambda = 2 r+ / a exactly (r3 = r+, the cancellation 0.56.2 found) and at 1 +- 1e-6 of it.
    {
        unsigned seed = 5;
        const auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffffff) / 16777216.0; };
        struct Case { double a, rc, th; int nray; };
        int subs[6] = {}, vort = 0, crossAll = 0;
        for (const Case cs : {Case{0.01, 20, 1.3, 14}, Case{0.6, 74.1, 1.5107, 14}, Case{0.9, 20, 1.396, 14}, Case{0.99, 6, 1.4, 14}, Case{0.9, 8, 0.4, 14},
                              Case{0.9, 2.5, 1.2, 14}, Case{0.6, 3, 0.3, 14}, Case{0.6, 30, 1.3, -1}, Case{0.9, 30, 1.3, -1}, Case{0.99, 30, 1.3, -1}, Case{0.01, 1000, 1.3, -1}}) {
            const Camera cam{cs.rc, cs.th, 0};
            const KerrBLtz ch(cs.a);
            std::vector<Vec3> looks;
            if (cs.nray > 0) {
                for (int k = 0; k < cs.nray; k++) {
                    const double chi = k < 4 ? kPi / 2 * k : 2 * kPi * rnd(), pe = shadowEdge(cs.a, cam, chi);
                    for (int band = 0; band < 2; band++) for (int side = 0; side < 2; side++) {
                        const double x = pe * std::pow(10.0, band == 0 ? -5 + 2 * rnd() : -2 + 2 * rnd());
                        const double psi = side == 0 && band == 1 ? pe + (kPi - pe) * rnd() : side ? pe - x : pe + x;
                        if (psi > 0 && psi < kPi) looks.push_back(lookAt(psi, chi));
                    }
                }
                // and up to 3 rays of each substitution and of the vortical type that a 60 x 60 grid over the camera's sky meets (case II and (4) are rare)
                int found[7] = {};
                for (int i = 0; i < 60; i++)
                    for (int j = 0; j < 60; j++) {
                        const double psi = kPi * (j + 0.5) / 60, chi = 2 * kPi * (i + 0.5) / 60;
                        const ClosedEnd e = traceClosed(cs.a, cam, lookAt(psi, chi), 0);
                        const int kind = e.kind == RayEnd::Lost ? 0 : e.vortical ? 6 : e.radial;
                        if (kind > 0 && found[kind] < 3) { found[kind]++; looks.push_back(lookAt(psi, chi)); }
                    }
            } else {
                // lambda = 2 r+ / a: on the rows chi = +-pi/2, the first psi from the edge outward where lambda passes the target (a scan of 2000, then bisection),
                // times 1 and 1 +- 1e-6
                const double target = 2 * horizon(cs.a) / cs.a;
                for (double fac : {1.0, 1 - 1e-6, 1 + 1e-6}) {
                    bool got = false;
                    for (double chi : {kPi / 2, -kPi / 2}) {
                        const double pe = shadowEdge(cs.a, cam, chi);
                        const auto lamAt = [&](double psi) { Ray rr; ch.launch(cam, lookAt(psi, chi), rr); return rr.c[0] - fac * target; };
                        double lo = pe * (1 + 1e-9), slo = lamAt(lo), hi = lo;
                        for (int k = 1; k <= 2000 && !got; k++) {
                            hi = pe + (kPi - pe) * k / 2000.0;
                            if (lamAt(hi) * slo <= 0) got = true; else lo = hi;
                        }
                        if (!got) continue;
                        for (int it = 0; it < 200; it++) { const double mid = 0.5 * (lo + hi); if (lamAt(mid) * slo > 0) lo = mid; else hi = mid; }
                        const double psi = 0.5 * (lo + hi);
                        if (fac == 1.0) check(std::fabs(lamAt(psi) / target) < 1e-13, "closed t: the ray with lambda = 2 r+ / a found at spin " + f(cs.a) + ": " + f(lamAt(psi) / target));
                        looks.push_back(lookAt(psi, chi));
                        break;
                    }
                    if (!got) check(false, "closed t: no ray with lambda = 2 r+ / a seen from r " + f(cs.rc) + " at spin " + f(cs.a));
                }
            }
            // per number: [0] r (relative), [1] phi (rad), [2] t (M), [3] cos theta: the integrator's spread and the closed forms' difference
            double spread[4] = {0, 0, 0, 0}, diff[4] = {0, 0, 0, 0};
            int nC = 0, nP = 0, bad = 0;
            for (const Vec3& look : looks) {
                const ClosedEnd e = traceClosed(cs.a, cam, look, kClosedCross, true);
                if (e.kind == RayEnd::Lost) { bad++; continue; }
                subs[e.radial]++;
                vort += e.vortical;
                std::vector<double> cr12, cr10, path;
                TraceOptions o12;
                o12.rtol = 1e-12; o12.atol = 1e-12; o12.maxCross = kClosedCross; o12.cross = &cr12; o12.maxSteps = 400000;
                TraceOptions o10 = o12;
                o10.rtol = 1e-10; o10.atol = 1e-10; o10.cross = &cr10;
                const RayEnd end12 = trace(ch, cam, look, o12, &path);
                trace(ch, cam, look, o10);
                const int n12 = static_cast<int>(cr12.size() / 8), n10 = static_cast<int>(cr10.size() / 8);
                const double rEnd = horizon(cs.a) + 1e-3;
                for (int k = 0; k < n12 && k < n10; k++) {
                    double A[8], B[8];
                    std::copy(&cr12[8 * static_cast<std::size_t>(k)], &cr12[8 * static_cast<std::size_t>(k)] + 8, A);
                    std::copy(&cr10[8 * static_cast<std::size_t>(k)], &cr10[8 * static_cast<std::size_t>(k)] + 8, B);
                    foldAxis(A[1], A[2]);
                    foldAxis(B[1], B[2]);
                    if (!(A[0] > rEnd)) continue;
                    spread[0] = std::max(spread[0], std::fabs(B[0] / A[0] - 1));
                    spread[1] = std::max(spread[1], std::fabs(std::remainder(B[2] - A[2], 2 * kPi)));
                    spread[2] = std::max(spread[2], std::fabs(B[5] - A[5]));
                    if (k >= e.nCross) { bad++; continue; }
                    nC++;
                    diff[0] = std::max(diff[0], std::fabs(1 / e.u[k] / A[0] - 1));
                    diff[1] = std::max(diff[1], std::fabs(std::remainder(e.phi[k] - A[2], 2 * kPi)));
                    diff[2] = std::max(diff[2], std::fabs(e.t[k] - (-A[5])));
                }
                // three points along the ray (a quarter, half, three quarters of its accepted steps; outside 1.05 r+ and inside 200 M)
                const std::size_t ns = path.size() / 8;
                for (std::size_t q = 1; q <= 3 && ns > 8; q++) {
                    double A[8];
                    std::copy(&path[8 * (ns * q / 4)], &path[8 * (ns * q / 4)] + 8, A);
                    foldAxis(A[1], A[2]);
                    if (A[0] < 1.05 * horizon(cs.a) || A[0] > 200 || end12.kind == RayEnd::Lost) continue;
                    Ray rb;
                    ch.launch(cam, look, rb);
                    TraceOptions oS;
                    oS.rtol = 1e-10; oS.atol = 1e-10;
                    integrateSpan(ch, rb, A[7], oS);
                    // the looser run moved along its ray to the 1e-12 run's Mino time (the closed forms are compared at a Mino time, whose own integration error
                    // the comparison at one zeta would leave out): q(tau) = q + (dq/dzeta) / (dtau/dzeta) (tau_12 - tau_10)
                    double dy[8];
                    ch.rhs(rb, rb.y, dy);
                    const double sh = (A[6] - rb.y[6]) / dy[6];
                    double y10[8];
                    for (int q = 0; q < 8; q++) y10[q] = rb.y[q] + dy[q] * sh;
                    foldAxis(y10[1], y10[2]);
                    spread[0] = std::max(spread[0], std::fabs(y10[0] / A[0] - 1));
                    spread[1] = std::max(spread[1], std::fabs(std::remainder(y10[2] - A[2], 2 * kPi)));
                    spread[2] = std::max(spread[2], std::fabs(y10[5] - A[5]));
                    spread[3] = std::max(spread[3], std::fabs(std::cos(y10[1]) - std::cos(A[1])));
                    ClosedState st;
                    if (!closedStateAt(cs.a, cam, look, -A[6], st)) { bad++; continue; }
                    nP++;
                    diff[0] = std::max(diff[0], std::fabs(st.r / A[0] - 1));
                    diff[1] = std::max(diff[1], std::fabs(std::remainder(st.phi - A[2], 2 * kPi)));
                    diff[2] = std::max(diff[2], std::fabs(st.t - (-A[5])));
                    diff[3] = std::max(diff[3], std::fabs(st.mu - std::cos(A[1])));
                }
            }
            crossAll += nC;
            const std::string at = "closed t and phi, a " + f(cs.a) + " r " + f(cs.rc) + " theta " + f(cs.th) + (cs.nray < 0 ? " (lambda = 2 r+ / a and 1 +- 1e-6)" : "") + ", " +
                                   f(static_cast<double>(looks.size())) + " rays, " + f(nC) + " crossings, " + f(nP) + " points: ";
            check(bad == 0 && nC + nP > 0, at + "every crossing and point answered (" + f(bad) + " not)");
            check(diff[0] <= spread[0] && diff[1] <= spread[1] && diff[2] <= spread[2] && diff[3] <= spread[3],
                  at + "against the integrator at 1e-12: r " + f(diff[0]) + " (its own spread 1e-10 to 1e-12: " + f(spread[0]) + "), phi " + f(diff[1]) + " rad (" + f(spread[1]) +
                      "), t " + f(diff[2]) + " M (" + f(spread[2]) + "), cos theta " + f(diff[3]) + " (" + f(spread[3]) + ")");
        }
        std::printf("info: closed t and phi against the integrator: %d crossings; rays by substitution (1) %d, (2) %d, (3) %d, (4) %d, case II %d; vortical %d\n", crossAll,
                    subs[1], subs[2], subs[3], subs[4], subs[5], vort);
        check(subs[1] > 0 && subs[2] > 0 && subs[3] > 0 && subs[4] > 0 && subs[5] > 0 && vort > 0, "closed t and phi: every radial substitution, case II and both polar types met");
    }
    // 4. the processor's spin table (the fallback path) stores each ray's phi and t at its crossings: the same as the closed forms at its own entries
    {
        const double a = 0.9;
        const Camera cam{20, 1.396, 0};
        SpinFill timedFill = kSpinFineFill;   // 0.57.2: phi and t asked for
        timedFill.timed = true;
        const SpinTable tb(a, cam.r, cam.theta, 8, 12, 64, nullptr, 0, timedFill);
        double worst = 0;
        int n = 0, untimed = 0;
        for (int side = 0; side < 2; side++)
            for (int i = 0; i < tb.nChi(); i++)
                for (int j = 0; j < tb.nS(); j++) {
                    const SpinHit& h = tb.node(side, i, j);
                    if (!h.timed) { untimed++; continue; }
                    const ClosedEnd e = traceClosed(a, cam, lookAt(tb.nodePsi(side, i, j), tb.rowChi(i)), kSpinCross, true);
                    if (std::min(e.nCross, kSpinCross) != h.nCross) { worst = 1e9; continue; }
                    for (int k = 0; k < h.nCross; k++) { worst = std::max(worst, std::max(std::fabs(h.phi[k] - e.phi[k]), std::fabs(h.t[k] - e.t[k]))); n++; }
                }
        check(tb.ok() && n > 0 && worst == 0 && untimed == static_cast<int>(tb.fallbacks()), "spin table: phi and t at " + f(n) + " crossings of its entries = the closed forms (" +
              f(worst) + "); entries without them = the rays followed by the integrator (" + f(untimed) + ")");
    }
}

// 0.57.2: phi and t only on request (traceClosed's timed, SpinFill::timed). 0.56.4 took them at every crossing of every ray, and the spin tables took five times
// as long (REPORT 0.57.2). The reference is this build's own timed run: without the request every other number is the same bit for bit (the session that made
// 0.57.2 also compared the untimed numbers with 0.56.3's build on the same machine: equal bit for bit once 0.56.4's Psi_0 by atan2 is put back to asin, REPORT
// 0.57.2), and phi and t are not made (0, timed false); with it, the moving gas's tests above read them (testClosedTime, testDiscFlux's crossings).
static bool sameBits(double x, double y) { return std::memcmp(&x, &y, sizeof x) == 0; }
static bool sameBits(const Vec3& x, const Vec3& y) { return sameBits(x.x, y.x) && sameBits(x.y, y.y) && sameBits(x.z, y.z); }
static void testTimedOnRequest() {
    const double spins[4] = {0, 0.6, 0.9, 0.99};
    const Camera cams[4] = {{20, 80 * kPi / 180, 0}, {74.1, 86.56 * kPi / 180, 0}, {6, 1.2, 0}, {60, kPi / 2, 0}};   // the benchmark's, J15's far view, close, in the plane
    int rays = 0, diff = 0, made = 0, timedCross = 0;
    for (double a : spins)
        for (const Camera& c : cams)
            for (int j = 0; j < 24; j++) {
                const double chi = 2 * kPi * j / 24 + 0.01, pe = shadowEdge(a, c, chi);
                const double ps[10] = {0.3 * pe, 0.9 * pe, pe * (1 - 1e-6), pe * (1 - 1e-9), pe * (1 + 1e-9), pe * (1 + 1e-6), pe * (1 + 1e-3), 1.1 * pe, 2 * pe, 0.5 * (kPi + pe)};
                for (double psi : ps) {
                    const ClosedEnd u = traceClosed(a, c, lookAt(psi, chi), kClosedCross), w = traceClosed(a, c, lookAt(psi, chi), kClosedCross, true);
                    rays++;
                    bool same = u.kind == w.kind && sameBits(u.dir, w.dir) && sameBits(u.b, w.b) && sameBits(u.q, w.q) && u.nCross == w.nCross && sameBits(u.pz, w.pz) &&
                                sameBits(u.rEnd, w.rEnd) && sameBits(u.thEnd, w.thEnd) && sameBits(u.dthdr, w.dthdr) && u.radial == w.radial && u.vortical == w.vortical;
                    for (int k = 0; k < kClosedCross; k++) {
                        same = same && sameBits(u.u[k], w.u[k]);
                        if (u.phi[k] != 0 || u.t[k] != 0) made++;
                    }
                    if (u.timed || !w.timed) made++;
                    timedCross += w.nCross;
                    if (!same) diff++;
                }
            }
    check(diff == 0 && made == 0 && timedCross > 0, "traceClosed without phi and t: every other number the same bit for bit as with them (" + f(rays) + " rays, " + f(diff) +
                                                     " differ), phi and t not made (" + f(made) + ")");
    // the tables: the moving (coarse) one at every spin from the benchmark's and J15's far-view cameras, the fine one at the benchmark's spin 0.9
    for (double a : spins)
        for (int q = 0; q < 2; q++)
            for (int fine = 0; fine < 2; fine++) {
                if (fine && !(a == 0.9 && q == 0)) continue;
                const Camera& c = cams[q];
                SpinFill fu = fine ? kSpinFineFill : kSpinMoving, fw = fu;
                fw.timed = true;
                const int nChi = fine ? kSpinChiFine : kSpinChiCoarse, nS = fine ? kSpinSFine : kSpinSCoarse, nE = fine ? kSpinEdge : kSpinEdgeCoarse;
                const SpinTable U(a, c.r, c.theta, nChi, nS, nE, nullptr, 0, fu), W(a, c.r, c.theta, nChi, nS, nE, nullptr, 0, fw);
                int bad = 0, untimed = 0, timedBad = 0;
                for (int i = 0; i < nE; i++) bad += !sameBits(U.edgeSample(i), W.edgeSample(i));
                for (int i = 0; i < nChi; i++) bad += !sameBits(U.rowChi(i), W.rowChi(i)) + !sameBits(U.rowEdge(i), W.rowEdge(i));
                for (int s = 0; s < 2; s++)
                    for (int i = 0; i < nChi; i++)
                        for (int j = 0; j < nS; j++) {
                            const SpinHit &x = U.node(s, i, j), &y = W.node(s, i, j);
                            bool same = sameBits(U.nodePsi(s, i, j), W.nodePsi(s, i, j)) && x.sky == y.sky && sameBits(x.dir, y.dir) && sameBits(x.b, y.b) &&
                                        x.fallback == y.fallback && x.nCross == y.nCross;
                            for (int k = 0; k < kSpinCross; k++) same = same && sameBits(x.u[k], y.u[k]) && x.phi[k] == 0 && x.t[k] == 0;
                            bad += !same;
                            untimed += x.timed;
                            timedBad += y.timed == y.fallback;
                        }
                const std::vector<float>* tu[4] = {&U.texA(), &U.texB(), &U.texEdge(), &U.texTau()};
                const std::vector<float>* tw[4] = {&W.texA(), &W.texB(), &W.texEdge(), &W.texTau()};
                for (int k = 0; k < 4; k++) bad += *tu[k] != *tw[k];
                check(U.ok() && W.ok() && bad == 0 && untimed == 0 && timedBad == 0 && U.rays() == W.rays() && U.fallbacks() == W.fallbacks() && U.mismatches() == W.mismatches(),
                      std::string(fine ? "fine" : "moving") + " spin table at spin " + f(a) + " from r " + f(c.r) + " without phi and t: the same bit for bit as with them (" +
                          f(bad) + " numbers differ), none timed (" + f(untimed) + "); with them, every closed-form entry timed (" + f(timedBad) + " not)");
            }
}

// 0.58.0, "Light: All light" (lab.h allLight, disc.h allLightLinear). Tests written before the code's use in the picture:
// (a) the observed total intensity g^4 sigma T^4 / pi = g^4 F / pi (L79 p. 233, "the inverse 4th power of the redshift factor 1+z"; Riazuelo (53)) at chosen points,
//     spin 0 (F from L79 (15) with PT's factor sqrt(3)/2, written out here) and spin 0.9 (PT (15n)), against the Sun's sigma T_sun^4 / pi; the colour the eye's;
// (b) the whole disc's light over all directions against the efficiency: NOT tested, see below;
// (c) L79's Figs 9 and 10 for a far observer (spin 0), the direct image;
// (d) the eye's picture unchanged: What an eye sees (the default) is 0.57's rule bit for bit.
static void testAllLight() {
    const double sig = stefanBoltzmann(), Ts = sunTeff(), Ts4 = Ts * Ts * Ts * Ts;
    // (a)
    Settings s = settingsDefaults(); applyPreset(s, kFeedingKey);
    check(!s.allLight, "What an eye sees is the default");
    {   std::map<std::string, std::string> m; s.allLight = true; saveSettings(s, m);
        check(m["light"] == "all" && loadSettings(m).allLight && allLightOn(s) && !glareOn(s) && !trueSkyOn(s), "All light: saved, no eye's glare, no true sky beside it");
        m["light"] = "x"; check(!loadSettings(m).allLight, "a bad value: the eye's");
        s.allLight = false; }
    double worstY = 0, worstC = 0, worstLum = 0; int n = 0;
    for (double a : {0.0, 0.9}) {
        Settings q = s; q.spin = a;
        const DiscPhys P = discPhys(q);
        const double rIn = discInner(a);
        for (double r : {rIn * 1.05, 9.55, 30.0, 400.0, 1900.0})
            for (double g : {0.45, 0.8, 1.0, 1.3, 1.7}) {
                double Fc;                                                             // W/m^2, the closed forms
                if (a == 0) {
                    const double sr = std::sqrt(r), s3 = std::sqrt(3.0), s6 = std::sqrt(6.0);
                    Fc = 3 / (8 * kPi) / ((r - 3) * std::pow(r, 2.5)) * (sr - s6 + s3 / 2 * std::log((sr + s3) * (s6 - s3) / ((sr - s3) * (s6 + s3))));
                } else Fc = ptF(r, a) / (4 * kPi * r);
                Fc *= P.fluxScale();
                const double want = std::pow(g, 4) * Fc / kPi / (sig * Ts4 / kPi);      // g^4 sigma T^4 / pi over sigma T_sun^4 / pi
                DiscPixel e, all; Settings qa = q; qa.allLight = true;
                discLight(q, r, g, e); discLight(qa, r, g, all);
                worstY = std::max(worstY, std::fabs(all.Y / want - 1));
                const double lum = kLumR * all.rgb[0] + kLumG * all.rgb[1] + kLumB * all.rgb[2];
                worstLum = std::max(worstLum, std::fabs(lum / want - 1));
                const double se = e.rgb[0] + e.rgb[1] + e.rgb[2], sa = all.rgb[0] + all.rgb[1] + all.rgb[2];
                for (int k = 0; k < 3; k++) worstC = std::max(worstC, std::fabs(all.rgb[k] / sa - e.rgb[k] / se));
                check(all.Tobs == e.Tobs, "the same observed temperature in both modes");
                n++;
            }
    }
    check(n == 50 && worstY < 1e-9 && worstLum < 1e-9, "All light = g^4 sigma T^4 / pi against the Sun's sigma T_sun^4 / pi, spins 0 and 0.9, 50 points: " + f(worstY) + ", on the screen " + f(worstLum));
    check(worstC < 1e-12, "All light keeps the eye's colour: " + f(worstC));
    check(bolometricVsSun(Ts) == 1 && allLightLinear(100).at(1) == 0, "the Sun's surface is 1; below the colour table's range: no light");
    // (b) The light of the whole disc summed over every direction far away is NOT compared with the efficiency 1 - E(r_ms) (disc.h discLuminosity, tested in
    // testDiscFlux): part of the light falls into the hole and part falls back onto the disc, and no saved source gives those shares; far out, where neither
    // matters, the shift is too small (g - 1 ~ (M/r)^(1/2)) for the sum to tell g^4 from another power. The law itself is tested in (a) and by L79 in (c).
    // (c) L79 Figs 9, 10: the observed bolometric flux of the direct image in units of F_S max, a far observer 30 and 10 degrees above the plane
    const std::string ex = readExtract("blackhole/scans/luminet_1979_AA75_228.extract.txt");
    check(ex.find("the inverse 4th\npower of the redshift factor 1+z") != std::string::npos && ex.find("F0=FS/(1+z)4") != std::string::npos, "L79: F0 = FS / (1 + z)^4 (the extract)");
    const double Fmax = discFlux(fluxMaxRadius(0), 0);
    const auto maxF0 = [&](double aboveDeg, double& rAt, double& alphaAt) {
        const double th0 = (90 - aboveDeg) * kPi / 180, rO = 1e8;
        const auto at = [&](double b, double al, double& r) {
            const DiscHit h = discRay(rO, kPi - std::asin(b / rO), std::cos(th0), std::cos(al) * std::sin(th0), -std::sin(al) * std::sin(th0), DiscGeom{6, 1e9});
            if (h.order != 0) return -1.0;
            r = h.r;
            return std::pow(h.g, 4) * discFlux(h.r, 0) / Fmax;
        };
        double best = -1, bb = 0, ba = 0, r = 0;
        for (double b = 6; b <= 20; b += 0.5) for (int i = 0; i < 180; i++) { const double v = at(b, i * kPi / 90, r); if (v > best) { best = v; bb = b; ba = i * kPi / 90; rAt = r; } }
        double db = 0.5, da = kPi / 90;
        for (int it = 0; it < 60 && db > 1e-6; it++) {
            bool better = false;
            for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) {
                const double v = at(bb + i * db, ba + j * da, r);
                if (v > best) { best = v; bb += i * db; ba += j * da; rAt = r; better = true; }
            }
            if (!better) { db /= 2; da /= 2; }
        }
        alphaAt = ba;
        return best;
    };
    double r30, a30, r10, a10;
    const double m30 = maxF0(30, r30, a30), m10 = maxF0(10, r10, a10);
    // Fig. 9 (30 degrees): its largest labelled curve is 1.80, with a small unlabelled closed curve inside it (the next level of its steps of 0.30, 2.10): the largest
    // value just above 2.10. Fig. 10 (10 degrees): "The maximum value within the area limited by F0=2.10 is 2.62".
    check(ex.find("1.80, 1.50, 1.20, 0.90, 0.60, 0.30") != std::string::npos && m30 > 2.10 && m30 < 2.40, "L79 Fig. 9, 30 degrees: the largest value just above 2.10 (no 2.40 curve): " + f(m30));
    check(ex.find("The maximum value within the area limited by F0=2.10 is 2.62") != std::string::npos && m10 > 2.10, "L79 Fig. 10, 10 degrees: a region above 2.10: largest " + f(m10));
    // L79: "the flux is of course maximum in the regions where the spectral shift is a blueshift, occurring at a mean distance corresponding roughly to maximum
    // intrinsic luminosity" (r* ~ 9.55): on the approaching side (Lz > 0, here sin alpha < 0), near 9.55
    check(std::sin(a30) < 0 && std::sin(a10) < 0 && std::fabs(r30 - 9.55) < 1 && std::fabs(r10 - 9.55) < 1, "the largest where the gas approaches, at r " + f(r30) + " and " + f(r10));
    // NOT reproduced (REPORT 0.58.0): L79's 2.62 at 10 degrees; this app gives the number printed here. Its own Fig. 10 draws no 2.40 curve inside 2.10, which a
    // largest value of 2.62 (steps of 0.30) would need too; so the paper's figure and its sentence do not agree with each other either.
    std::printf("info: L79 Fig. 10 prints 2.62 as the largest F0 / F_S max at 10 degrees; here %.4f at r = %.3f (and %.4f at 30 degrees, r = %.3f)\n", m10, r10, m30, r30);
    // (d) the eye's picture: discLight is 0.57's rule bit for bit (0.87.0: with the real light off)
    const RealLightOff off;
    for (double r : {6.5, 9.55, 30.0, 1500.0}) for (double g : {0.6, 1.0, 1.4}) {
        DiscPixel e; discLight(s, r, g, e);
        const double T = discPhys(s).temperature(r) * g;
        const auto c = blackBodyLinearFast(T);
        check(e.Tobs == T && e.rgb == c && e.Y == visibleVsSunFast(T), "What an eye sees: unchanged at r " + f(r) + ", g " + f(g));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.87.0 (PLAN_REVIEW R9): the disc's colour-correction factor, Done, Davis, Jin, Blaes & Ward 2012 (arXiv:1107.5429; the extract). Written before the code.
// (a) conservation: Int f^-4 B_nu(f T) dnu = sigma T^4 / pi for f = 1.0, 1.7, 2.7 (the code's dilutedPlanck, integrated here in x = h nu / k T).
// (b) the rule: f = 1 at and below 3e4 K; at 1e5 K Equations (1) and (2) within 2 % of each other and each within half a printed digit of the paper's "2.7";
//     Equation (1) at the paper's own peak temperatures against its printed 2.34 (4e5 K) and 2.4 (3e5 K), both read from the extract.
// (c) the disc's colour (lab.h discLight, Real): f^-4 of a black body at g f T; with All light the luminance is g^4 sigma T^4 / pi, the same with and without f.
static double numberAfter(const std::string& text, const std::string& key) {
    const std::size_t p = text.find(key);
    return p == std::string::npos ? -1 : std::atof(text.c_str() + p + key.size());
}
static void testColourCorrection087() {
    const std::string ex = readExtract("blackhole/arxiv/1107.5429_done2012.extract.txt");
    // (a)
    for (double T : {2e4, 1e5, 1e7})
        for (double fc : {1.0, 1.7, 2.7}) {
            const double kT = 1.380649e-23 * T, h = 6.62607015e-34;
            double sum = 0;                                                     // Simpson in x from 1e-6 to 60 (the tail beyond: below 1e-20 of the whole)
            const int n = 200000;
            const double x0 = 1e-6, x1 = 60, dx = (x1 - x0) / n;
            for (int i = 0; i <= n; i++) {
                const double x = x0 + i * dx, w = (i == 0 || i == n) ? 1 : (i % 2 ? 4 : 2);
                sum += w * dilutedPlanck(x * kT / h, T, fc);
            }
            const double I = sum * dx / 3 * kT / h;                             // W m^-2 sr^-1
            const double want = stefanBoltzmann() * T * T * T * T / kPi;
            check(std::fabs(I / want - 1) < 1e-6, "R9 (a): Int f^-4 B_nu(f T) dnu = sigma T^4 / pi at T " + f(T) + ", f " + f(fc) + " (got " + f(I / want) + ")");
        }
    // (b)
    check(colourCorrection(2e4) == 1 && colourCorrection(3e4) == 1 && colourCorrection(5000) == 1, "R9 (b): f = 1 at and below 3e4 K");
    const double e1 = fcolDoneEq1(1e5), e2 = fcolDoneEq2(1e5);
    check(std::fabs(e1 / e2 - 1) < 0.02, "R9 (b): Equations (1) and (2) within 2 % at 1e5 K (" + f(e1) + ", " + f(e2) + ")");
    const double p27 = numberAfter(ex, "from unity to ");
    check(p27 == 2.7 && std::fabs(e1 - p27) <= 0.05 && std::fabs(e2 - p27) <= 0.05, "R9 (b): both are the paper's " + f(p27) + " to its printed digit");
    const double p234 = numberAfter(ex, "4 × 105 K gives fcol = "), p24 = numberAfter(ex, "so Equation 1 gives fcol = ");
    check(p234 == 2.34 && std::fabs(fcolDoneEq1(4e5) - p234) <= 0.005, "R9 (b): Equation (1) at 4e5 K = " + f(fcolDoneEq1(4e5)) + ", printed " + f(p234));
    check(p24 == 2.4 && std::fabs(fcolDoneEq1(3e5) - p24) <= 0.05, "R9 (b): Equation (1) at 3e5 K = " + f(fcolDoneEq1(3e5)) + ", printed " + f(p24));
    check(colourCorrection(5e4) == fcolDoneEq2(5e4) && colourCorrection(1e5) == fcolDoneEq1(1e5) && colourCorrection(1e7) == fcolDoneEq1(1e7),
          "R9 (b): Equation (2) from 3e4 K to 1e5 K, Equation (1) from 1e5 K up");
    // (c)
    Settings s = settingsDefaults(); applyPreset(s, kFeedingKey);
    s.massSun = 10;                                                             // a hot disc (stellar mass): f well above 1
    const DiscPhys P = discPhys(s);
    const DiscLightRules keep = discLightRules();
    discLightRules().limb = false; discLightRules().returning = false;         // (this test: the colour correction alone)
    double worstC = 0, worstAll = 0, fMax = 0;
    for (double r : {6.5, 9.55, 30.0, 400.0})
        for (double g : {0.6, 1.0, 1.4}) {
            const double T = P.temperature(r), fc = colourCorrection(T);
            fMax = std::max(fMax, fc);
            DiscPixel e; discLight(s, r, g, 1.0, e);
            const auto c = blackBodyLinearFast(g * fc * T);
            for (int k = 0; k < 3; k++) worstC = std::max(worstC, std::fabs(e.rgb[std::size_t(k)] - c[std::size_t(k)] / std::pow(fc, 4)) / (c[std::size_t(k)] / std::pow(fc, 4) + 1e-300));
            Settings sa = s; sa.allLight = true;
            DiscPixel a1, a0;
            discLight(sa, r, g, 1.0, a1);
            discLightRules().fcol = false; discLight(sa, r, g, 1.0, a0); discLightRules().fcol = true;
            worstAll = std::max(worstAll, std::fabs(a1.Y / a0.Y - 1));
        }
    check(fMax > 1.5, "R9 (c): the stellar-mass disc's inner part has f > 1.5 (" + f(fMax) + ")");
    check(worstC < 1e-12, "R9 (c): the disc's colour is f^-4 of a black body at g f T (worst " + f(worstC) + ")");
    check(worstAll < 1e-9, "R9 (c): All light keeps sigma T^4 (worst " + f(worstAll) + ")");
    discLightRules() = keep;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.87.0 (PLAN_REVIEW R10): the disc's limb darkening, Chandrasekhar 1946 Table 2 (the extract's column [Il(0,mu)+Ir(0,mu)]/F). Written before the code.
// (a) the code's 11 values are the extract's, and the table's own sums hold (Il/F + Ir/F = the column, to 1 unit of the last digit).
// (b) the flux normalisation: 2 Int_0^1 limbDarkening(mu) mu dmu = 1 (Gauss-Legendre, exact for the piecewise cubic).
// (c) face-on (mu = 1) and grazing (mu = 0) over each other: the table's 1.2628 / 0.4151; every node is the table's value over the one normalisation.
// (d) the emission angle (disc.h emissionCos: mu = g q^(1/2) / r on the equator): against the gas's 4-velocity written from the metric (u^t from
//     g_tt + 2 g_tphi Omega + g_phiphi Omega^2, E = -p.u) and p_theta / r of rays followed by KerrBL to the plane, at spins 0, 0.6 and 0.99.
// (e) discLight's light at mu is limbDarkening(mu) times its light with the rule off; a disc seen nearly edge on is fainter than seen face on.
static void testLimb087() {
    const std::string ex = readExtract("blackhole/scans/chandrasekhar_1946_ApJ103_351.extract.txt");
    std::istringstream in(ex.substr(ex.find("I(0,mu)/F-for-Rayleigh's-phase-function")));
    std::string line;
    std::getline(in, line);
    int rows = 0; double worstSum = 0;
    while (std::getline(in, line) && rows < kLimbN) {
        std::istringstream ls(line);
        double v[9];
        for (double& x : v) { std::string w; ls >> w; x = std::atof(w.c_str()); }
        check(std::fabs(v[0] - 0.1 * rows) < 1e-12 && v[7] == kLimbTable[rows], "R10 (a): row " + std::to_string(rows) + ": mu " + f(v[0]) + ", [Il+Ir]/F " + f(v[7]) + " in the code");
        worstSum = std::max(worstSum, std::fabs(v[1] + v[2] - v[7]));
        rows++;
    }
    check(rows == kLimbN && worstSum <= 1.0001e-4, "R10 (a): 11 rows; Il/F + Ir/F = the column within 1 unit of the last digit (" + f(worstSum) + ")");
    // (b)
    const double gx[3] = {-std::sqrt(0.6), 0, std::sqrt(0.6)}, gw[3] = {5.0 / 9, 8.0 / 9, 5.0 / 9};
    double I = 0;
    for (int k = 0; k < 10; k++)
        for (int j = 0; j < 3; j++) { const double mu = 0.1 * k + 0.05 * (1 + gx[j]); I += 0.05 * gw[j] * limbDarkening(mu) * mu; }
    check(std::fabs(2 * I - 1) < 1e-13, "R10 (b): 2 Int limbDarkening(mu) mu dmu = 1 (" + f(2 * I) + ")");
    check(std::fabs(limbNormRaw() - 0.991) < 0.005, "R10 (b): the table's own 2 Int [I/F] mu dmu = " + f(limbNormRaw()) + " (PLAN_REVIEW: 0.991 from a 4th-order fit)");
    // (c)
    check(std::fabs(limbDarkening(1) / limbDarkening(0) - 1.2628 / 0.4151) < 1e-14, "R10 (c): face-on over grazing = 1.2628 / 0.4151 = " + f(limbDarkening(1) / limbDarkening(0)));
    double worstNode = 0;
    for (int k = 0; k < kLimbN; k++) worstNode = std::max(worstNode, std::fabs(limbDarkening(0.1 * k) * limbNormRaw() / kLimbTable[k] - 1));
    check(worstNode < 1e-14, "R10 (c): the nodes are the table's values over one normalisation (" + f(worstNode) + ")");
    check(limbDarkening(-0.5) == limbDarkening(0) && limbDarkening(1.5) == limbDarkening(1), "R10 (c): mu held to [0, 1]");
    {   // the shaders' fine table, linear between its nodes, against the cubic: within h^2 / 8 max |L''| (the bound of linear interpolation), h = 1/40
        const auto fine = limbFine();
        double d2 = 0, worst = 0;
        for (int k = 1; k < 4000; k++) {
            const double mu = k / 4000.0, e = 1e-4;
            if (mu > e && mu < 1 - e) d2 = std::max(d2, std::fabs(limbDarkening(mu + e) - 2 * limbDarkening(mu) + limbDarkening(mu - e)) / (e * e));
            const double q = mu * (kLimbFineN - 1);
            const int i = std::min(static_cast<int>(q), kLimbFineN - 2);
            const double lin = fine[std::size_t(i)] + (q - i) * (fine[std::size_t(i + 1)] - fine[std::size_t(i)]);
            worst = std::max(worst, std::fabs(lin - limbDarkening(mu)));
        }
        const double h = 1.0 / (kLimbFineN - 1), bound = h * h / 8 * d2;
        check(worst <= bound * 1.01, "R10 (c): the shaders' table, linear, within " + f(worst) + " of the cubic (bound h^2/8 max|L''| = " + f(bound) + ")");
    }
    // (d)
    double worstMu = 0; int nMu = 0;
    for (double a : {0.0, 0.6, 0.99}) {
        const KerrBL ch(a);
        const Camera cam{30, 75 * kPi / 180, 0};
        for (double psi : {0.12, 0.2, 0.3, 0.45})
            for (double chi : {0.0, 1.0, 2.5, 4.0, 5.5}) {
                const Vec3 look = lookAt(psi, chi);
                Ray r0;
                if (!ch.launch(cam, look, r0)) continue;
                std::vector<double> cr;
                TraceOptions o; o.rtol = 1e-11; o.atol = 1e-12; o.maxCross = 1; o.cross = &cr;
                trace(ch, cam, look, o);
                if (cr.size() < 5 || !(cr[0] > discInner(a))) continue;
                const double r = cr[0], b = r0.c[0], q = r0.c[1];
                const KerrMetric m = kerrMetric(a, r, kPi / 2);
                const double gtt = -(m.alpha * m.alpha) + m.varpi * m.varpi * m.omega * m.omega, gtp = -m.varpi * m.varpi * m.omega, gpp = m.varpi * m.varpi;
                const double Om = 1 / (r * std::sqrt(r) + a), ut = 1 / std::sqrt(-(gtt + 2 * gtp * Om + gpp * Om * Om));
                const double E = ut * (1 - Om * b);                         // -p.u with p_t = -1, p_phi = b
                const double want = std::fabs(cr[4]) / std::sqrt(m.rho2) / E;   // p^(theta) = p_theta / rho over the gas's energy
                worstMu = std::max(worstMu, std::fabs(emissionCos(discShiftKerr(r, b, a), q, r) - want));
                nMu++;
            }
    }
    check(nMu > 30 && worstMu < 1e-8, "R10 (d): mu = g q^(1/2) / r against the gas's frame on " + std::to_string(nMu) + " KerrBL rays (worst " + f(worstMu) + ")");
    // (e)
    Settings s = settingsDefaults(); applyPreset(s, kFeedingKey);
    const DiscLightRules keep = discLightRules();
    discLightRules().returning = false;
    double worstL = 0;
    for (double mu : {0.0, 0.05, 0.33, 0.7, 1.0}) {
        DiscPixel e, e0;
        discLight(s, 9, 1.1, mu, e);
        discLightRules().limb = false; discLight(s, 9, 1.1, mu, e0); discLightRules().limb = true;
        worstL = std::max(worstL, std::fabs(e.Y / (e0.Y * limbDarkening(mu)) - 1));
        DiscPixel n; discLight(s, 9, 1.1, -1.0, n);
        check(n.Y == e0.Y, "R10 (e): no direction (mu < 0): no factor");
    }
    check(worstL < 1e-14, "R10 (e): discLight's light at mu = limbDarkening(mu) x its light without (" + f(worstL) + ")");
    discLightRules() = keep;
    {   // the CPU picture: the mean mu of the disc's pixels seen face on (from 5 degrees off the axis) and nearly edge on (85 degrees), at 50 M
        double m[2] = {0, 0}; long n[2] = {0, 0};
        for (int c = 0; c < 2; c++) {
            Settings q = s; setDistance(q, 50); setFov(q, 45); q.pitch = (c == 0 ? 5 : 85) * kPi / 180;
            const DiscTable T(q.dist);
            const HoleView v = holeView(q, 320, 200, 160, 100);
            for (int j = 0; j < 200; j += 3)
                for (int i = 0; i < 320; i += 3) {
                    const DiscPixel p = discPixel(T, q, v, i + 0.5, j + 0.5);
                    if (p.hit.order != 0) continue;
                    m[c] += p.mu; n[c]++;
                }
        }
        check(n[0] > 100 && n[1] > 100 && m[0] / n[0] > 0.9 && m[1] / n[1] < 0.35, "R10 (e): the pixels' mean mu face on " + f(m[0] / n[0]) + ", edge on " + f(m[1] / n[1]));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.87.0 (PLAN_REVIEW R11): returning radiation (returning.h), Cunningham 1976 Tables 1 and 2 (the extract: typed from the page image, each value read twice).
// (a) T_f(y_o, y_e) at the tables' grid. The estimate per cell: the rays' mean of r_o^3 g^4 r_e^-3 over a y_e bin of half-width h, over 2h; h = 0.03 and
//     0.015 joined by Richardson's rule (4 e(h/2) - e(h)) / 3 (the bin's own O(h^2) error taken out; no bin crosses y_ms, where the density jumps). Its
//     standard error sigma from the rays' scatter (taken conservatively: (4 s(h/2) + s(h)) / 3). Bound per cell: half a unit of the printed last digit (0.0005)
//     + 3 sigma. Two ways: the lab's own rays (returnPsiChi, spinRayClosed, returnHitOf) on the cells with r_o and r_e at or outside r_ms (the lab's disc), and
//     all 100 cells by KerrBL rays from a camera moving with the gas, inside r_ms the gas falling with r_ms's energy and angular momentum as Cunningham's
//     (p. 536: "inward spiraling geodesics which were circular at r_ms"; -p.u with the ray's p_r at the crossing). Isotropic emission (the tables').
//     DOUBTFUL PRINTED VALUES: two T_f cells were seen out of line with their column while typing (the extract's note, before any of this was computed):
//     Table 1 (y_o 0.65, y_e 0.55) 0.195 and Table 2 (0.85, 0.75) 0.234. Such a cell may miss its printed value only if the value computed here lies between
//     its neighbours above and below in the column (within its bound): it is then printed as doubtful and REPORT 0.87.0 names it. Every other cell must meet
//     its bound.
// (b) f_o at the innermost node (r_ms) grows with the spin, from 0 to 0.99 (the abstract: unimportant without spin, significant for a/M ~ 1).
// (c) the lab's grid (32 nodes, 32 x 1024 rays) against a finer one (48 nodes, 64 x 2048): F_g + F_o within 1 % everywhere on the disc from r_ms to 2000 M.
//     Derived: a flux off by e moves T by e/4 and the visible light by x e/4, x = d ln I / d ln T, about h c / (lambda k T) on the Wien side; 1 % keeps the light
//     within 3.76 % (8 levels of 255, REPORT 0.84.0's derivation) for x up to 15, i.e. T above about 2,100 K at 450 nm (cooler: next to no visible light).
// (d) the disc: DiscPhys::temperature is ((F + F_o) / sigma)^(1/4) with the spin's table; the returning flux is less than the flux the disc sends out.
namespace {
struct GasV { double gam, vr, vphi; };
GasV gasVel(double a, double r, double rms) {                                    // the gas's speed on the FIDO's axes at r on the equator
    const KerrMetric m = kerrMetric(a, r, kPi / 2);
    GasV g{};
    if (r >= rms) { const double Om = 1 / (r * std::sqrt(r) + a), V = (Om - m.omega) * m.varpi / m.alpha; g.vphi = V; g.gam = 1 / std::sqrt(1 - V * V); return g; }
    const double E = orbitEnergy(rms, a), L = orbitAngMom(rms, a), gam = (E - m.omega * L) / m.alpha, vphi = L / (m.varpi * gam);
    g.gam = gam; g.vphi = vphi; g.vr = -std::sqrt(std::max(1 - 1 / (gam * gam) - vphi * vphi, 0.0));
    return g;
}
double gasEnergy(double a, const GasV& G, const double* y, double b) {        // -p.u for the KerrBL state y = (r, theta, phi, p_r, p_theta), p_t = -1
    const KerrMetric m = kerrMetric(a, y[0], y[1]);
    const double EZ = (1 - m.omega * b) / m.alpha, pr = std::sqrt(m.Delta / m.rho2) * y[3], pph = b / m.varpi;
    return G.gam * (EZ - G.vr * pr - G.vphi * pph);
}
// jittered stratified directions (cosine-weighted: mu^2 = (i + u) / nMu, psi = 2 pi (j + v) / nPsi; u, v from a fixed 64-bit generator, the same on every
// build): the mean is then unbiased and the scatter's sigma is an upper bound of its error (stratification only lowers the variance)
Vec3 jitterLook(std::size_t q, int nMu, int nPsi, std::uint64_t& s) {
    const auto u01 = [&s] { s += 0x9E3779B97F4A7C15ULL; std::uint64_t z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
                            return double((z ^ (z >> 31)) >> 11) * 0x1.0p-53; };   // (splitmix64)
    const int im = static_cast<int>(q / std::size_t(nPsi)), jp = static_cast<int>(q % std::size_t(nPsi));
    const double mu = std::sqrt((im + u01()) / nMu), sn = std::sqrt(1 - mu * mu), ps = 2 * kPi * (jp + u01()) / nPsi;
    return Vec3{sn * std::cos(ps), -mu, sn * std::sin(ps)};
}
// one row of cells: samples (y_e, x = r_o^3 g^4 r_e^-3) per ray, N rays; the Richardson estimate and its sigma at each y_c
struct Cell { double est = 0, sig = 0; };
Cell cellOf(const std::vector<std::pair<double, double>>& s, std::size_t N, double yc) {
    const auto e = [&](double h, double& sg) {
        double m1 = 0, m2 = 0;
        for (const auto& p : s) if (std::fabs(p.first - yc) < h) { const double x = p.second / (2 * h); m1 += x; m2 += x * x; }
        m1 /= N; m2 /= N;
        sg = std::sqrt(std::max(m2 - m1 * m1, 0.0) / N);
        return m1;
    };
    double s1, s2;
    const double e1 = e(0.03, s1), e2 = e(0.015, s2);
    return Cell{(4 * e2 - e1) / 3, (4 * s2 + s1) / 3};
}
}  // namespace
static void testReturning087() {
    const std::string ex = readExtract("blackhole/scans/cunningham_1976_ApJ208_534.extract.txt");
    for (int tb = 1; tb <= 2; tb++) {
        const double a = tb == 1 ? 0.9 : 0.99, rp = horizon(a), rms = innermostStable(a, true), yms = returnY(a, rms);
        // the table from the extract
        double T[10][10]; int rowsRead = 0;
        {   std::istringstream in(ex);
            std::string line;
            const std::string key = std::string("T") + char('0' + tb) + "F ";
            while (std::getline(in, line)) {
                if (line.compare(0, key.size(), key) != 0) continue;
                std::istringstream ls(line.substr(key.size()));
                double yo, ro; ls >> yo >> ro;
                const int i = static_cast<int>(std::lround((yo - 0.05) / 0.1));
                check(std::fabs(ro - rp / std::sqrt(yo)) < 0.0051, "R11 (a): Table " + std::to_string(tb) + " r_o/M " + f(ro) + " = r+ y^-1/2 to its printed digit");
                for (int j = 0; j < 10; j++) ls >> T[i][j];
                rowsRead++;
            }
        }
        check(rowsRead == 10, "R11 (a): Table " + std::to_string(tb) + ": 10 rows of T_f in the extract");
        int labCells = 0, labOver = 0, allCells = 0, allOver = 0, doubt = 0; double labWorst = 0, allWorst = 0;
        const auto doubtful = [tb](int i, int j) { return (tb == 1 && i == 6 && j == 5) || (tb == 2 && i == 8 && j == 7); };
        std::string overList;
        const KerrBL ch(a);
        for (int i = 0; i < 10; i++) {
            const double yo = 0.05 + 0.1 * i, ro = rp / std::sqrt(yo);
            // the lab's rays (r_o >= r_ms)
            if (ro >= rms) {
                const int nMu = 200, nPsi = 4000;
                std::vector<Vec3> looks(static_cast<std::size_t>(nMu) * nPsi);
                std::uint64_t seed = 0x5eed0087ULL + static_cast<std::uint64_t>(100 * tb + i);
                for (std::size_t q = 0; q < looks.size(); q++) looks[q] = jitterLook(q, nMu, nPsi, seed);
                const std::vector<double> pc = returnPsiChi(a, ro, looks);
                const Camera cam{ro, kPi / 2, 0};
                std::vector<std::pair<double, double>> smp(pc.size() / 2, {-1.0, 0.0});
                std::atomic<std::size_t> next{0};
                const auto work = [&] {
                    for (std::size_t k; (k = next.fetch_add(256)) < smp.size();)
                        for (std::size_t q = k; q < std::min(smp.size(), k + 256); q++) {
                            const SpinHit h = spinRayClosed(a, cam, pc[2 * q], pc[2 * q + 1], 1e-10);
                            const ReturnHit rh = returnHitOf(a, ro, h.b, h.u, kSpinCross);
                            if (rh.rE > 0) smp[q] = {returnY(a, rh.rE), ro * ro * ro * rh.g4 / (rh.rE * rh.rE * rh.rE)};
                        }
                };
                std::vector<std::thread> th;
                for (unsigned t = 1; t < std::max(1u, std::thread::hardware_concurrency()); t++) th.emplace_back(work);
                work();
                for (auto& t : th) t.join();
                for (int j = 0; j < 10; j++) {
                    const double yc = 0.05 + 0.1 * j;
                    if (yc + 0.03 >= yms) continue;
                    const Cell c = cellOf(smp, smp.size(), yc);
                    const double d = std::fabs(c.est - T[i][j]), bound = 0.0005 + 3 * c.sig;
                    labCells++; labWorst = std::max(labWorst, d / bound);
                    if (d > bound && doubtful(i, j) && c.est > std::min(T[i - 1][j], T[i + 1][j]) - bound && c.est < std::max(T[i - 1][j], T[i + 1][j]) + bound) {
                        doubt++; std::printf("R11 doubtful printed value: Table %d (y_o %.2f, y_e %.2f) printed %.3f, computed %.4f +- %.4f (the lab's rays), between its neighbours %.3f and %.3f\n",
                                             tb, yo, yc, T[i][j], c.est, bound, T[i - 1][j], T[i + 1][j]);
                    } else if (d > bound) { labOver++; overList += " lab(" + f(yo) + "," + f(yc) + "): " + f(c.est) + " vs " + f(T[i][j]) + " +- " + f(bound) + ";"; }
                }
            }
            // every cell: KerrBL rays from the gas's frame, plunging gas inside r_ms
            {   const int nMu = 150, nPsi = 1200;
                std::vector<Vec3> looks(static_cast<std::size_t>(nMu) * nPsi);
                std::uint64_t seed = 0xa11ce087ULL + static_cast<std::uint64_t>(100 * tb + i);
                for (std::size_t q = 0; q < looks.size(); q++) looks[q] = jitterLook(q, nMu, nPsi, seed);
                const GasV Go = gasVel(a, ro, rms);
                const double v = std::hypot(Go.vr, Go.vphi);
                Camera cam; cam.r = ro; cam.theta = kPi / 2; cam.beta = v; cam.B = Vec3{Go.vr / v, 0, Go.vphi / v};
                std::vector<std::pair<double, double>> smp(static_cast<std::size_t>(nMu) * nPsi, {-1.0, 0.0});
                std::atomic<std::size_t> next{0};
                const auto work = [&] {
                    for (std::size_t k; (k = next.fetch_add(64)) < smp.size();)
                        for (std::size_t q = k; q < std::min(smp.size(), k + 64); q++) {
                            const Vec3 look = looks[q];
                            Ray r0;
                            if (!ch.launch(cam, look, r0)) continue;
                            const double b = r0.c[0], eo = gasEnergy(a, Go, r0.y, b);
                            std::vector<double> cr;
                            TraceOptions o; o.rtol = 1e-8; o.atol = 1e-9; o.maxCross = 2; o.cross = &cr;
                            trace(ch, cam, look, o);
                            for (std::size_t k2 = 0; k2 + 5 <= cr.size(); k2 += 5) {
                                const double re = cr[k2];
                                if (k2 == 0 && std::fabs(re - ro) < 1e-6 * ro) continue;   // (the start, where reported)
                                const double ge = eo / gasEnergy(a, gasVel(a, re, rms), &cr[k2], b);
                                smp[q] = {returnY(a, re), ro * ro * ro * ge * ge * ge * ge / (re * re * re)};
                                break;
                            }
                        }
                };
                std::vector<std::thread> th;
                for (unsigned t = 1; t < std::max(1u, std::thread::hardware_concurrency()); t++) th.emplace_back(work);
                work();
                for (auto& t : th) t.join();
                for (int j = 0; j < 10; j++) {
                    const double yc = 0.05 + 0.1 * j;
                    const Cell c = cellOf(smp, smp.size(), yc);
                    const double d = std::fabs(c.est - T[i][j]), bound = 0.0005 + 3 * c.sig;
                    allCells++; allWorst = std::max(allWorst, d / bound);
                    if (std::getenv("PL_BH_TFDUMP")) std::printf("TF a=%g yo=%.2f ye=%.2f lab=%.4f tab=%.3f sig=%.4f\n", a, yo, yc, c.est, T[i][j], c.sig);
                    if (d > bound && doubtful(i, j) && c.est > std::min(T[i - 1][j], T[i + 1][j]) - bound && c.est < std::max(T[i - 1][j], T[i + 1][j]) + bound) {
                        doubt++; std::printf("R11 doubtful printed value: Table %d (y_o %.2f, y_e %.2f) printed %.3f, computed %.4f +- %.4f (every cell's rays), between its neighbours %.3f and %.3f\n",
                                             tb, yo, yc, T[i][j], c.est, bound, T[i - 1][j], T[i + 1][j]);
                    } else if (d > bound) { allOver++; overList += " all(" + f(yo) + "," + f(yc) + "): " + f(c.est) + " vs " + f(T[i][j]) + " +- " + f(bound) + ";"; }
                }
            }
        }
        check(labCells > 10 && labOver == 0, "R11 (a): Table " + std::to_string(tb) + " (a/M = " + f(a) + "), the lab's rays: " + std::to_string(labCells) + " cells, " +
              std::to_string(labOver) + " over the bound (worst " + f(labWorst) + " of it)" + overList);
        check(allCells == 100 && allOver == 0, "R11 (a): Table " + std::to_string(tb) + " (a/M = " + f(a) + "), every cell: " + std::to_string(allOver) + " of 100 over the bound (worst " +
              f(allWorst) + " of it; doubtful printed values between their neighbours: " + std::to_string(doubt) + ")");
    }
    // (b)
    double last = -1; std::string fs;
    bool grows = true;
    for (double a : {0.0, 0.5, 0.9, 0.99}) {
        const ReturnFlux F = returnFluxCpu(a);
        fs += " " + f(F.fo.front());                                       // (the node at r_ms)
        grows = grows && F.fo.front() > last;
        last = F.fo.front();
        check(F.iterations < 500, "R11: (8a)'s iteration converged at a = " + f(a) + " (" + std::to_string(F.iterations) + " steps)");
    }
    check(grows, "R11 (b): f_o at the innermost node grows with the spin (a = 0, 0.5, 0.9, 0.99:" + fs + ")");
    // (c)
    for (double a : {0.0, 0.99}) {
        const ReturnFlux F = returnFluxCpu(a), G = returnFluxCpu(a, 48, 64, 2048);
        double w = 0;
        for (int k = 0; k <= 400; k++) {
            const double r = discInner(a) * std::exp(std::log(2000 / discInner(a)) * k / 400) * (k == 0 ? 1.0001 : 1.0);
            const double fg = discFlux(r, a);
            w = std::max(w, std::fabs((fg + F.fluxAt(r)) / (fg + G.fluxAt(r)) - 1));
        }
        check(w < 0.01, "R11 (c): a = " + f(a) + ": F + F_o of the lab's grid within " + f(w) + " of the finer grid's (48 nodes, 64 x 2048 rays; limit 1 %)");
    }
    // (d)
    {   Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setSpin(s, 0.99);
        const ReturnFlux* R = returnFluxNow(0.99);
        const DiscPhys P = discPhys(s);
        check(R && P.ret == R, "R11 (d): the Real look's disc carries the spin's table once made");
        double w = 0, share = 0;
        for (double r : {1.5, 2.0, 3.0, 6.0, 20.0}) {
            // (0.110.0: the reference changed on purpose: with the returning light's torque the added flux is F* (f_o + f_g - f_g0), ReturnFlux::addedAt,
            // Cunningham 1976 (8c); it was F_o alone)
            const double want = std::pow((P.flux(r) + P.fluxScale() * R->addedAt(r)) / stefanBoltzmann(), 0.25);
            w = std::max(w, std::fabs(P.temperature(r) / want - 1));
            share = std::max(share, R->fluxAt(r) / discFlux(r, 0.99));
        }
        check(w < 1e-14, "R11 (d): T = ((F + F_o + F* (f_g - f_g0)) / sigma)^(1/4)");
        check(R->fluxAt(1.4) == 0 && R->fluxAt(1.46) > 0, "R11 (d): no returning flux inside r_ms (" + f(discInner(0.99)) + ")");
        double sent = 0, back = 0;                                              // the whole disc's: Int 2 pi r F dr (flat measure, a check of size only)
        for (int k = 0; k < 4000; k++) {
            const double r0 = discInner(0.99) * std::exp(std::log(1000 / discInner(0.99)) * k / 4000.0), r1 = discInner(0.99) * std::exp(std::log(1000 / discInner(0.99)) * (k + 1) / 4000.0);
            const double rm = 0.5 * (r0 + r1);
            sent += 2 * kPi * rm * discFlux(rm, 0.99) * (r1 - r0); back += 2 * kPi * rm * R->fluxAt(rm) * (r1 - r0);
        }
        check(back > 0 && back < sent, "R11 (d): the returning light, " + f(back / sent) + " of the generated light at a = 0.99, is less than it");
        (void)share;
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.110.0: the emission angle on the thick disc's tilted surface |z| = h(R) (disc.h surfaceEmissionCos). Written before the code (0.109.0 has neither
// surfaceEmissionCos nor HeightTable::slope). The independent reference: the Kerr metric in Boyer-Lindquist coordinates written out here (Bardeen, Press
// and Teukolsky 1972, ApJ 178, 347, (2.1)), the gas's 4-velocity u = u^t (1, 0, 0, Omega), the photon's p_mu = (-1, p_r, p_theta, lambda) raised with the
// inverse metric, the surface's gradient by central differences of F(r, theta) = r |cos theta| - h(r sin theta), and mu = (p . n) / (-p . u) with n the
// unit normal (u . grad F = 0: u has no r or theta part).
static void testSurfaceEmission0110() {
    std::printf("-- 0.110.0: the emission angle on the tilted surface --\n");
    // (a) the plane: h = 0, dh/dR = 0 at the equator gives emissionCos exactly
    bool same = true;
    for (double g : {0.3, 0.8, 1.2, 1.7})
        for (double q : {0.5, 7.0, 27.0, 60.0})
            for (double r : {2.0, 6.5, 20.0, 300.0})
                for (double a : {0.0, 0.9, -0.9})
                    for (int sR : {-1, 1}) same = same && surfaceEmissionCos(g, a, 2.5, q, r, 0.0, sR, 1, 0.0) == emissionCos(g, q, r);
    check(same, "surface emission (a): |z| = 0 and dh/dR = 0 give disc.h emissionCos exactly (every g, q, r, spin and radial sign)");
    // (b) bounds: held to [0, 1] and finite over many inputs
    bool inBounds = true;
    std::uint32_t seed = 12345u;
    const auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) * (1.0 / 16777216.0); };
    for (int k = 0; k < 20000; k++) {
        const double mu = surfaceEmissionCos(0.1 + 2 * rnd(), 2 * rnd() - 1, 10 * rnd() - 5, 40 * rnd(), 1.5 + 50 * rnd(), 0.6 * rnd(), rnd() < 0.5 ? -1 : 1, rnd() < 0.5 ? -1 : 1,
                                             2 * rnd() - 0.5);
        inBounds = inBounds && std::isfinite(mu) && mu >= 0 && mu <= 1;
    }
    check(inBounds, "surface emission (b): within [0, 1] and finite (20000 random inputs)");
    // (c) the independent reference at a tilted surface: prograde and retrograde gas, both faces, both radial directions
    const auto hOf = [](double R) { return 0.08 * R + 0.003 * R * R; };
    const auto hpOf = [](double R) { return 0.08 + 0.006 * R; };
    double worst = 0, sizeMin = 1, sizeMax = 0;
    int n = 0;
    for (int gas = 0; gas < 3; gas++)
        for (double r : {5.0, 8.0, 15.0})
            for (double th0 : {1.40, 1.48})
                for (int side = 0; side < 2; side++)
                    for (int sR : {-1, 1})
                        for (int sM : {-1, 1}) {
                            const double a = gas == 0 ? 0.0 : 0.9, pro = gas == 2 ? -1.0 : 1.0;   // (spin 0; spin 0.9 with the gas along it, and against it)
                            const double th = side ? kPi - th0 : th0, lam = 2.0, eta = 18.0;
                            const double ct = std::cos(th), st = std::sin(th), S = r * r + a * a * ct * ct, D = r * r - 2 * r + a * a;
                            const double Rr = std::pow(r * r + a * a - a * lam, 2) - D * (eta + (lam - a) * (lam - a));
                            const double Th = eta + a * a * ct * ct - lam * lam * ct * ct / (st * st);
                            if (!(Rr > 0) || !(Th > 0)) continue;
                            // the metric (BPT (2.1)) and its t-phi block's inverse
                            const double gtt = -(1 - 2 * r / S), gtp = -2 * a * r * st * st / S, gpp = (r * r + a * a + 2 * a * a * r * st * st / S) * st * st;
                            const double det = gtt * gpp - gtp * gtp, Itt = gpp / det, Itp = -gtp / det, Ipp = gtt / det;
                            // the gas: Kepler's Omega at R = r sin theta, with or against the spin
                            const double R = r * st, Om = pro / (R * std::sqrt(R) + pro * a);
                            const double ut = 1 / std::sqrt(-(gtt + 2 * Om * gtp + Om * Om * gpp));
                            // the photon: p_r with the radial sign, p_theta moving away from the plane for sM = +1 (decreasing theta above, increasing below)
                            const double pr = sR * std::sqrt(Rr) / D, away = side ? 1.0 : -1.0, pth = away * sM * std::sqrt(Th);
                            const double pt = -1, pp = lam;
                            const double g = 1 / -(ut * (pt + Om * pp));   // E_inf / E_gas = 1 / (-p . u)
                            (void)Itt; (void)Itp; (void)Ipp;
                            // the surface's gradient by central differences
                            const auto F = [&](double rr, double tt) { return rr * std::fabs(std::cos(tt)) - hOf(rr * std::sin(tt)); };
                            const double e = 1e-5, Fr = (F(r + e, th) - F(r - e, th)) / (2 * e), Ft = (F(r, th + e) - F(r, th - e)) / (2 * e);
                            const double N = std::sqrt((D * Fr * Fr + Ft * Ft) / S);
                            const double pDotN = (D / S) * pr * Fr + (1 / S) * pth * Ft;   // p^r F_r + p^theta F_theta
                            const double want = g * pDotN / N;
                            if (!(want > 0.02 && want < 0.98)) continue;   // (the photon leaves the surface, away from the clamp)
                            const double got = surfaceEmissionCos(g, a, lam, eta, r, std::fabs(ct), sR, sM, hpOf(R));
                            worst = std::max(worst, std::fabs(got - want));
                            sizeMin = std::min(sizeMin, want); sizeMax = std::max(sizeMax, want);
                            n++;
                        }
    std::printf("surface emission (c): %d cases, mu from %.4f to %.4f, worst difference %.3g\n", n, sizeMin, sizeMax, worst);
    check(n >= 40 && worst < 1e-8, "surface emission (c): the tilted surface's mu = the full metric's (p . n) / (-p . u) in the gas's frame (prograde, retrograde and spin 0, both faces; limit 1e-8)");
    // (d) the tilt matters: the same ray on the tilted surface and on the plane through that point differ
    {
        const double a = 0.9, r = 8, th = 1.45, ct = std::cos(th), lam = 2, eta = 18, g = 0.9;
        const double flat = surfaceEmissionCos(g, a, lam, eta, r, std::fabs(ct), 1, 1, 0.0), tilt = surfaceEmissionCos(g, a, lam, eta, r, std::fabs(ct), 1, 1, hpOf(r * std::sin(th)));
        check(std::fabs(flat - tilt) > 1e-3, "surface emission (d): the tilt changes mu (" + f(flat) + " flat, " + f(tilt) + " tilted)");
    }
    // (e) the height table's slope: dh/dR of its line in ln R (HeightTable::at) between nodes
    {
        HeightTable t;
        t.ln0 = std::log(2.0); t.dln = 0.1;
        for (int i = 0; i < 30; i++) t.h.push_back(static_cast<float>(hOf(std::exp(t.ln0 + i * t.dln))));
        double w = 0;
        for (double R : {2.3, 4.1, 7.7, 15.2}) {
            const double e = 1e-6, fd = (t.at(R * (1 + e)) - t.at(R * (1 - e))) / (2 * R * e);
            w = std::max(w, std::fabs(t.slope(R) / fd - 1));
        }
        check(w < 1e-6 && t.slope(1.0) == 0 && t.slope(1e3) == 0, "surface emission (e): HeightTable::slope = d/dR of HeightTable::at (0 off the table)");
    }
    // (f) the light leaves the surface: at the thickest disc's surface hits (traceClosed, spin 0.99; discRayTable, spin 0) mu > 0 (the ray's signs right)
    {
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setSpin(s, kSpinTop); setMass(s, 1e11); setFeed(s, kThinMax);
        const DiscGeom g = discGeom(s);
        long hits = 0, zero = 0; double meanDiff = 0;
        for (double camDeg : {60.0, 80.0, 86.0, 94.0})
            for (int i = 0; i < 60; i++)
                for (int j = 0; j < 60; j++) {
                    const double th = 0.02 + 0.5 * i / 60.0, chi = 2 * kPi * j / 60.0;
                    const ClosedEnd e = traceClosed(s.spin, Camera{20, camDeg * kPi / 180, 0}, lookAt(th, chi), kClosedCross, false, &g);
                    for (int k = 0; k < kSurfaceOrders && k < e.nCross; k++) {
                        if (!(e.uS[k] > 0)) continue;
                        const double R = 1 / e.uS[k], ge = discShiftGas(R, e.b, s.spin, false);
                        const double mu = closedEmissionCos(e, k, s.spin, ge, R, &g);
                        hits++; if (!(mu > 0)) zero++;
                        meanDiff += std::fabs(mu - emissionCos(ge, e.q, R));
                        break;
                    }
                }
        std::printf("surface emission (f): %ld surface hits at spin %g, %ld with mu = 0, mean |mu - the plane's mu| %.4f, h(8 M) %.4f\n", hits, s.spin, zero, hits ? meanDiff / hits : 0.0, g.height ? g.height->at(8) : 0.0);
        check(hits >= 1000 && zero == 0, "surface emission (f): the light leaves the thickest disc's surface at every hit (mu > 0: the ray's signs at the hit right)");
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.110.0: the returning light's torque (returning.h; Cunningham 1976 (5), (6d), (7b), (8b), (8c), (A7f), (A7g), (A11): the extract, typed from the scan).
// Written before the code (0.109.0 has no returnCosPsi, ReturnFlux::s, rIn or dfg).
// (a) T_s(y_o, y_e) (7b) against Tables 1 and 2 (T1S, T2S in the extract), as R11 (a) does T_f: the lab's rays (returnPsiChi, spinRayClosed, returnHitOf)
//     with each ray's cos psi_o (returnCosPsi: the look's part along the gas's motion), the same bins, Richardson's rule and bound (half a printed unit + 3
//     sigma), on the cells with r_o and r_e at or outside r_ms. This also checks the reading of psi_o: the opposite sign would miss the tables.
// (b) the solve at a = 0.99: |s| <= f_o at every node (cos psi_o <= 1 on the same positive weights: (7a) against (7b)); s(r_ms) > 0 (p. 549: the light
//     comes mostly from ahead and slows the gas); r_in by (A11) written here with (A7g); f_g by (8b) as Cunningham prints it, in y = (r / r+)^-2, by
//     Simpson's rule on 4000 steps even in ln y (y^-1 dy = d ln y), against the lab's f_g (written in r, trapezoids in ln r) at every node outside r_in: within 1e-5 of f_g0's
//     largest value; where s >= 0 everywhere below a node, f_g < f_g0 there (p. 549: "will decrease the net flux everywhere").
// (c) the change grows with the spin: |f_g - f_g0| / f_g0 at 2 r_ms, and r_in - r_ms, at a = 0, 0.9, 0.99 (Cunningham: unimportant without spin).
// (d) against the spin (a = -0.9): the iteration converges, |s| <= f_o, r_in >= r_ms; the sent flux (DiscPhys::fluxOut) is F + F* (f_o + f_g - f_g0)
//     outside r_in and 0 between r_ms and r_in (the falling gas, dark).
static void testReturningTorque0110() {
    const std::string ex = readExtract("blackhole/scans/cunningham_1976_ApJ208_534.extract.txt");
    check(ex.find("Ts(ro, re) = (2 pi)^-1 r+^-2 ro^3 Integral cos psio cos no g^4 l [d Omega / d(g, re)] dg . (7b)") != std::string::npos &&
          ex.find("fg(yo) = fg0(yo) - fg0(yin) - (3/4)(r+/M)^-1/2 yo^1/4 C^-1 Integral_yo^yin D^1/2 s y^-1 dy , (8b)") != std::string::npos &&
          ex.find("rin ~ rms + 4 pi M0dot^-1 M^-1/2 r^7/2 D^1/2 T(phi)(z) |rms . (A11)") != std::string::npos,
          "torque: (7b), (8b) and (A11) are in the extract as typed from the scan");
    // (a)
    for (int tb = 1; tb <= 2; tb++) {
        const double a = tb == 1 ? 0.9 : 0.99, rp = horizon(a), rms = innermostStable(a, true), yms = returnY(a, rms);
        double T[10][10]; int rowsRead = 0;
        {   std::istringstream in(ex);
            std::string line;
            const std::string key = std::string("T") + char('0' + tb) + "S ";
            while (std::getline(in, line)) {
                if (line.compare(0, key.size(), key) != 0) continue;
                std::istringstream ls(line.substr(key.size()));
                double yo, ro; ls >> yo >> ro;
                const int i = static_cast<int>(std::lround((yo - 0.05) / 0.1));
                for (int j = 0; j < 10; j++) ls >> T[i][j];
                rowsRead++;
            }
        }
        check(rowsRead == 10, "torque (a): Table " + std::to_string(tb) + ": 10 rows of T_s in the extract");
        int cells = 0, over = 0; double worst = 0; std::string overList;
        for (int i = 0; i < 10; i++) {
            const double yo = 0.05 + 0.1 * i, ro = rp / std::sqrt(yo);
            if (ro < rms) continue;
            const int nMu = 200, nPsi = 4000;
            std::vector<Vec3> looks(static_cast<std::size_t>(nMu) * nPsi);
            std::uint64_t seed = 0x70e0110ULL + static_cast<std::uint64_t>(100 * tb + i);
            for (std::size_t q = 0; q < looks.size(); q++) looks[q] = jitterLook(q, nMu, nPsi, seed);
            const std::vector<double> pc = returnPsiChi(a, ro, looks), cp = returnCosPsi(a, looks);
            const Camera cam{ro, kPi / 2, 0};
            std::vector<std::pair<double, double>> smp(pc.size() / 2, {-1.0, 0.0});
            std::atomic<std::size_t> next{0};
            const auto work = [&] {
                for (std::size_t k; (k = next.fetch_add(256)) < smp.size();)
                    for (std::size_t q = k; q < std::min(smp.size(), k + 256); q++) {
                        const SpinHit h = spinRayClosed(a, cam, pc[2 * q], pc[2 * q + 1], 1e-10);
                        const ReturnHit rh = returnHitOf(a, ro, h.b, h.u, kSpinCross);
                        if (rh.rE > 0) smp[q] = {returnY(a, rh.rE), cp[q] * ro * ro * ro * rh.g4 / (rh.rE * rh.rE * rh.rE)};
                    }
            };
            std::vector<std::thread> th;
            for (unsigned t = 1; t < std::max(1u, std::thread::hardware_concurrency()); t++) th.emplace_back(work);
            work();
            for (auto& t : th) t.join();
            for (int j = 0; j < 10; j++) {
                const double yc = 0.05 + 0.1 * j;
                if (yc + 0.03 >= yms) continue;
                const Cell c = cellOf(smp, smp.size(), yc);
                const double d = std::fabs(c.est - T[i][j]), bound = 0.0005 + 3 * c.sig;
                cells++; worst = std::max(worst, d / bound);
                if (std::getenv("PL_BH_TSDUMP")) std::printf("TS a=%g yo=%.2f ye=%.2f lab=%.4f tab=%.3f sig=%.4f\n", a, yo, yc, c.est, T[i][j], c.sig);
                if (d > bound) { over++; overList += " (" + f(yo) + "," + f(yc) + "): " + f(c.est) + " vs " + f(T[i][j]) + " +- " + f(bound) + ";"; }
            }
        }
        check(cells > 10 && over == 0, "torque (a): Table " + std::to_string(tb) + " (a/M = " + f(a) + "), T_s from the lab's rays: " + std::to_string(cells) + " cells, " +
              std::to_string(over) + " over the bound (worst " + f(worst) + " of it)" + overList);
    }
    // (b)
    const ReturnFlux R = returnFluxCpu(0.99);
    {   const double a = 0.99, rms = R.rms;
        check(R.iterations < 500 && R.s.size() == R.fo.size() && !R.dfg.empty(), "torque (b): (8a), (8b), (8c) converged together at a = 0.99 (" + std::to_string(R.iterations) + " steps)");
        bool bounded = true;
        for (std::size_t k = 0; k < R.fo.size(); k++) bounded = bounded && std::fabs(R.s[k]) <= R.fo[k] * (1 + 1e-12);
        check(bounded, "torque (b): |s| <= f_o at every node (|cos psi_o| <= 1)");
        check(R.s.front() > 0, "torque (b): s(r_ms) = " + f(R.s.front()) + " > 0: the returning light slows the gas at the inner edge (p. 549)");
        const double D = 1 - 2 / rms + a * a / (rms * rms), want = rms + 1.5 * std::sqrt(rms) * std::sqrt(D) * R.s.front();
        check(std::fabs(R.rIn - want) < 1e-12 * rms && R.rIn > rms, "torque (b): r_in = " + f(R.rIn) + " = r_ms + (3/2) r^1/2 D^1/2 s at r_ms (A11 with T = s F*; r_ms " + f(rms) + ")");
        // (8b) as printed, in y, by Simpson's rule (an independent quadrature and variable)
        const double rp = horizon(a), yIn = returnY(a, R.rIn);
        double fmax = 0;
        for (double l = std::log(rms); l < std::log(2000.0); l += 0.01) fmax = std::max(fmax, returnFg(a, std::exp(l)));
        double worst = 0; bool lower = true, sPos = true;
        for (std::size_t k = 0; k < R.lr.size(); k++) {
            const double ro = std::exp(R.lr[k]);
            sPos = sPos && R.s[k] >= 0;
            if (ro <= R.rIn || ro > 2000) continue;
            const double yo = returnY(a, ro);
            const int N = 4000;
            double I = 0;
            const double lo = std::log(yo), lh = std::log(yIn);              // (y^-1 dy = d ln y: Simpson's steps even in ln y, else 1/y near y_o is not followed)
            for (int q = 0; q <= N; q++) {
                const double y = std::exp(lo + (lh - lo) * q / N), r = rp / std::sqrt(y), Dr = 1 - 2 / r + a * a / (r * r);
                const double g = std::sqrt(std::max(Dr, 0.0)) * R.sAt(r), wq = (q == 0 || q == N) ? 1 : (q % 2 ? 4 : 2);
                I += wq * g;
            }
            I *= (lh - lo) / N / 3;
            const double C = 1 - 3 / ro + 2 * a / (ro * std::sqrt(ro));
            const double fg = returnFg(a, ro) - returnFg(a, R.rIn) - 0.75 / std::sqrt(rp) * std::pow(yo, 0.25) / C * I;
            worst = std::max(worst, std::fabs(R.fgAt(ro) - fg));
            if (sPos) lower = lower && R.fgAt(ro) < returnFg(a, ro);
        }
        check(worst < 1e-5 * fmax, "torque (b): the lab's f_g = (8b) as printed (y, Simpson) at every node outside r_in, within " + f(worst / fmax) + " of f_g0's largest (limit 1e-5)");
        check(lower, "torque (b): f_g < f_g0 at every node outside r_in where s >= 0 below it (p. 549)");
    }
    // (c)
    {   double lastC = -1, lastR = -1; bool grows = true; std::string t;
        for (double a : {0.0, 0.9, 0.99}) {
            const ReturnFlux& Q = a == 0.99 ? R : returnFluxCpu(a);
            const double r2 = 2 * Q.rms, ch = std::fabs(Q.fgAt(r2) / returnFg(a, r2) - 1), dr = Q.rIn - Q.rms;
            grows = grows && ch > lastC && dr >= lastR;
            lastC = ch; lastR = dr;
            t += " " + f(ch) + " (r_in - r_ms " + f(dr) + ")";
        }
        check(grows, "torque (c): the change of f_g at 2 r_ms grows with the spin (a = 0, 0.9, 0.99:" + t + ")");
    }
    // (d)
    {   const ReturnFlux Q = returnFluxCpu(-0.9);
        bool bounded = true;
        for (std::size_t k = 0; k < Q.fo.size(); k++) bounded = bounded && std::fabs(Q.s[k]) <= Q.fo[k] * (1 + 1e-12);
        check(Q.iterations < 500 && bounded && Q.rIn >= Q.rms && Q.rms > 8.7, "torque (d): against the spin (a = -0.9): converged (" + std::to_string(Q.iterations) + "), |s| <= f_o, r_in " + f(Q.rIn) + " >= r_ms " + f(Q.rms));
        Settings st = settingsDefaults(); applyPreset(st, kFeedingKey); setSpin(st, 0.99);
        const ReturnFlux* Rp = returnFluxNow(0.99);
        const DiscPhys P = discPhys(st);
        double w = 0;
        for (double r : {R.rIn * 1.0001, 2.0, 3.0, 6.0, 20.0, 300.0}) {
            const double want = P.flux(r) + P.fluxScale() * (Rp->fluxAt(r) + (Rp->fgAt(r) - returnFg(0.99, r)) * 3 / (8 * kPi * r * r * r));
            w = std::max(w, std::fabs(P.fluxOut(r) / want - 1));
        }
        const double mid = 0.5 * (Rp->rms + Rp->rIn);
        check(P.ret == Rp && w < 1e-12 && P.fluxOut(mid) == 0 && P.fluxOut(Rp->rms * 0.999) == P.flux(Rp->rms * 0.999),
              "torque (d): the disc sends F + F* (f_o + f_g - f_g0) outside r_in (" + f(w) + "), nothing between r_ms and r_in");
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.70.0, the Real look's tone curve (tone.h): Reinhard, Stark, Shirley & Ferwerda 2002 (the extract; the saved original with PL_SOURCES_DIR): the key value
// and the default burn-out white read from the paper's lines; eqs. (1), (2), (4) written here again at hand-picked inputs; monotonic; chromaticity kept
static void testTone() {
    const std::string w = checkedExtract("blackhole/tone/reinhard2002_uucs-02-01.extract.txt", "blackhole/tone/reinhard2002_uucs-02-01.txt.gz", "Reinhard et al. 2002");
    check(numbersAfter(w, "is a scaled luminance and a = ", 1) == std::vector<double>{kToneKey}, "the key value a = 0.18 (eq. (2))");
    check(w.find("By default we set Lwhite to the") != std::string::npos && w.find("maximum luminance in the scene. If this default") != std::string::npos,
          "the burn-out white's default: the scene's largest luminance (eq. (4))");
    check(w.find("is a small value to avoid") != std::string::npos && w.find("log (\xce\xb4 + Lw (x, y))") != std::string::npos, "eq. (1): log(delta + L_w), delta small");
    // eq. (1): the log-average (delta 0: the geometric mean)
    check(std::fabs(logAverage({1, 100, 10000}, 0) / 100 - 1) < 1e-14 && std::fabs(logAverage({2, 8}, 0) / 4 - 1) < 1e-14, "eq. (1): the log-average of 1, 100, 10^4 is 100");
    check(std::fabs(logAverage({0, 3}, 1) / 2 - 1) < 1e-14, "eq. (1) with delta: exp((ln 1 + ln 4) / 2) = 2");
    // eq. (4), written here: Ld = L (1 + L / Lw^2) / (1 + L)
    bool same = true;
    for (double L : {1e-6, 0.01, 0.18, 0.5, 1.0, 3.0, 47.0, 1e4})
        for (double Lw : {0.3, 1.0, 5.0, 1e3}) {
            const double want = L * (1 + L / (Lw * Lw)) / (1 + L);
            same = same && std::fabs(toneCurve(L, Lw) / want - 1) < 1e-14;
        }
    check(same, "eq. (4) at 32 hand-picked (L, Lwhite)");
    check(std::fabs(toneCurve(5, 5) - 1) < 1e-15 && std::fabs(toneCurve(0.4, 0.4) - 1) < 1e-15 && toneCurve(4.999, 5) < 1, "eq. (4): Lwhite is the smallest luminance mapped to white");
    check(std::fabs(toneCurve(3, 0) - 0.75) < 1e-15, "eq. (3) when Lwhite is infinite: L / (1 + L)");
    // eq. (2) through the exposure: the log-average is drawn at the key (middle grey), one stop doubles it; the brightest sample is the burn-out white
    const std::vector<double> Y{0.5, 2, 30, 400, 0};
    const ToneExposure e = toneFromSamples(Y, 0), e1 = toneFromSamples(Y, 1);
    const double lb = logAverage(Y, 400 * kToneDelta);
    check(e.ok && std::fabs(e.k * lb - kToneKey) < 1e-15 && std::fabs(e1.k / e.k - 2) < 1e-14 && std::fabs(e.lw - e.k * 400) < 1e-12 && e.logAvg == lb,
          "eq. (2): k Lbar = a (" + f(e.k * lb) + "), +1 stop = twice, Lwhite = k Ymax");
    check(!toneFromSamples({0, 0}, 0).ok && !toneFromSamples({}, 0).ok, "no light: no exposure (the caller keeps the last good one)");
    // monotonic: a brighter input is never shown darker (each channel and the luminance), also where the colour is scaled down
    bool mono = true;
    for (double Lw : {0.4, 2.0, 50.0}) {
        double prevL = -1;
        std::array<double, 3> prev{-1, -1, -1};
        for (int i = 0; i <= 4000; i++) {
            const double t = std::pow(10.0, -6 + 10.0 * i / 4000);
            const double L = toneCurve(t, Lw);
            mono = mono && L >= prevL;
            prevL = L;
            const std::array<double, 3> o = toneScaled({0.6 * t, 0.9 * t, 1.3 * t}, Lw);
            for (int k = 0; k < 3; k++) mono = mono && o[static_cast<std::size_t>(k)] >= prev[static_cast<std::size_t>(k)] - 1e-15;
            prev = o;
        }
    }
    check(mono, "monotonic: the curve and every channel never fall as the light grows");
    // the approaching side stays brighter: the feeding hole's disc at r = 10 seen with shift 1.3 and 0.7, through the curve at the exposure of its brightest
    {   Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        DiscPixel a, b;
        discLight(s, 10, 1.3, a);
        discLight(s, 10, 0.7, b);
        const ToneExposure x = toneExposure(b.Y, a.Y * 1.2, 0);
        const auto ta = toneRGB(a.rgb, x), tb = toneRGB(b.rgb, x);
        check(lumaSrgb(ta) > lumaSrgb(tb) && a.Y > b.Y, "the approaching side (g = 1.3) is shown brighter than the receding one (g = 0.7): " + f(lumaSrgb(ta)) + " > " + f(lumaSrgb(tb)));
    }
    // chromaticity kept (before 8-bit rounding) inside the screen's gamut: x and y of the output = the input's within 1e-6 (0.99.0: a colour the curve takes
    // past the gamut moves towards the white at its luminance, testBlackHole0990; 0.98.3 kept it there too, darker)
    double worst = 0;
    int inGamut = 0;
    for (double T : {3000.0, 6500.0, 2e4, 1e5})
        for (double sc : {1e-3, 1e-2, 0.1, 1.0, 1e3, 1e6}) {
            const auto c0 = blackBodyLinear(T);
            const std::array<double, 3> c{c0[0] * sc, c0[1] * sc, c0[2] * sc};
            const auto o = toneRGB(c, toneExposure(1.0, 1e3, 0));
            if (std::max({o[0], o[1], o[2]}) >= 1 - 1e-9) continue;
            inGamut++;
            const double si = c[0] + c[1] + c[2], so = o[0] + o[1] + o[2];
            for (int k = 0; k < 2; k++) worst = std::max(worst, std::fabs(c[static_cast<std::size_t>(k)] / si - o[static_cast<std::size_t>(k)] / so));
        }
    check(worst < 1e-6 && inGamut >= 8, "chromaticity kept through the curve inside the gamut (" + f(worst) + ", " + std::to_string(inGamut) + " colours)");
}


// 0.99.0 (written before the code; limits fixed before looking). On 0.98.3 the tone, colour, sky and height checks fail (cardColour and skyBehind are new:
// written first in 0.98.3's own rules, which fail here).
//  1. THE TONE CURVE'S GAMUT (tone.h toneScaled): the shown luminance is eq. (4)'s, capped at the white, for every colour: a hotter (bluer) pixel with more
//     light is never shown darker than a cooler one with less. 0.98.3 scaled the three channels down by the largest: a 10^7 K black body (Rayleigh-Jeans,
//     blue-white) then never passed 1 / (its blue over its Y) of the white's luminance. Past the gamut the colour moves straight towards D65 white
//     (linear sRGB (1, 1, 1)) at that luminance: the hue's line through the white is kept, the white is reached at L_white.
//  2. THE CARD'S BLACK-BODY TABLE (sky_card.h cardColour, the shaders' lookup): log Y and the channels over Y interpolated (as disc.h blackBodyLinearFast),
//     against blackBodyLinear(T) at every point halfway between nodes and 2000 more, 300 K to 10^9 K: within 1e-3 of the brightest channel and of Y.
//  3. A COOL BLACK BODY'S LUMINANCE (disc.h blackBodyLinear): past the sRGB gamut (blue < 0 below about 1900 K) it moves towards D65 white at its own
//     luminance, not clipped at 0 (which added light): lumaSrgb = CIE Y / Y_sun within 1e-4 (the IEC matrix's four digits: its Y row is 1.00003 Y + 1.05e-5 X).
//  4. THE SKY IN LINEAR LIGHT (tone.h skyBehind; kLensFS, kKerrFS, kKerrSkyFS): half a pixel covered shows half the sky's light (0.98.3: the encoded value
//     halved, 0.5^2.2 of the light at mid grey).
//  5. THE SPINNING SHADOW'S HEIGHT (lab.h readout): its full height on the picture (the highest and lowest edge points), not the chord through the hole's
//     direction. At spin 0.99 seen side-on from 10^4 M: taller than wide, and 2 beta_max / r of GLb's far-away curve (the earthHighMuas of the readout) within 1e-3.
static void testBlackHole0990() {
    // 1. the tone curve's gamut
    {   const std::array<double, 3> hot = blackBodyLinear(1e7);
        const double yh = lumaSrgb(hot);
        bool mono = true, inside = true, same = true;
        double worstY = 0, topY = 0;
        for (double Lw : {1.0, 30.0}) {
            double prev = -1;
            for (int i = 0; i <= 3000; i++) {
                const double t = Lw * std::pow(10.0, -3 + 6.0 * i / 3000);
                const std::array<double, 3> o = toneScaled({hot[0] * t / yh, hot[1] * t / yh, hot[2] * t / yh}, Lw);
                const double Y = lumaSrgb(o);
                mono = mono && Y >= prev;
                prev = Y;
                for (double v : o) inside = inside && v <= 1 + 1e-12 && v >= 0;
                worstY = std::max(worstY, std::fabs(Y - std::min(toneCurve(t, Lw), 1.0)));
                if (t >= Lw) topY = std::max(topY, std::fabs(Y - 1));
            }
            // every colour: the shown luminance is the curve's, whatever the chromaticity
            for (double T : {1500.0, 3000.0, 6500.0, 2e4, 1e5, 1e7})
                for (int i = 0; i <= 200; i++) {
                    const auto c0 = blackBodyLinear(T);
                    const double t = Lw * std::pow(10.0, -3 + 6.0 * i / 200), y0 = lumaSrgb(c0);
                    const auto o = toneScaled({c0[0] * t / y0, c0[1] * t / y0, c0[2] * t / y0}, Lw);
                    same = same && std::fabs(lumaSrgb(o) - std::min(toneCurve(t, Lw), 1.0)) < 1e-12;
                }
        }
        check(mono, "10^7 K: the shown luminance never falls as the light grows");
        check(worstY < 1e-12 && same, "the shown luminance is eq. (4)'s capped at 1 for every colour (10^7 K worst " + f(worstY) + ")");
        check(topY < 1e-12, "10^7 K at and past L_white is the screen's white (Y = 1; worst " + f(topY) + ")");
        check(inside, "every channel stays in [0, 1]");
        {   const double Lw = 30, t = 0.5 * Lw;       // half the burn-out white: eq. (4) gives 0.953 of the white
            const auto o = toneScaled({hot[0] * t / yh, hot[1] * t / yh, hot[2] * t / yh}, Lw);
            check(lumaSrgb(o) > 0.9, "10^7 K at half L_white is shown at " + f(lumaSrgb(o)) + " of the white (eq. (4): 0.953), not capped below 0.5");
            // the hue's line through the white: o - Y (1,1,1) is parallel to the input's c / y - (1,1,1)
            const double Y = lumaSrgb(o);
            const double u[3] = {o[0] - Y, o[1] - Y, o[2] - Y}, w[3] = {hot[0] / yh - 1, hot[1] / yh - 1, hot[2] / yh - 1};
            const double cx = u[1] * w[2] - u[2] * w[1], cy = u[2] * w[0] - u[0] * w[2], cz = u[0] * w[1] - u[1] * w[0];
            const double nu = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), nw = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            check(std::sqrt(cx * cx + cy * cy + cz * cz) < 1e-12 * nu * nw && u[2] * w[2] > 0 && nu < nw * Y, "past the gamut the colour moves straight towards D65 white (hue's line kept, less saturated)");
        }
    }
    // 2. the card's black-body table against the exact colour
    {   int n; double l0, dl;
        cardColourTable(n, l0, dl);
        double worst = 0, worstY = 0, atT = 0;
        auto at = [&](double T) {
            const auto e = blackBodyLinear(T), g = cardColour(T);
            const double top = std::max({e[0], e[1], e[2]});
            if (!(top > 0)) return;
            double d = 0;
            for (int k = 0; k < 3; k++) d = std::max(d, std::fabs(g[static_cast<std::size_t>(k)] - e[static_cast<std::size_t>(k)]) / top);
            if (d > worst) { worst = d; atT = T; }
            worstY = std::max(worstY, std::fabs(lumaSrgb(g) / lumaSrgb(e) - 1));
        };
        for (int i = 0; i + 1 < n; i++) at(std::pow(10.0, l0 + (i + 0.5) * dl));
        for (int i = 0; i <= 2000; i++) at(std::pow(10.0, l0 + (n - 1) * dl * (i + 0.37) / 2001));
        check(worst < 1e-3 && worstY < 1e-3, "the card's black-body table within 1e-3 of the exact colour, 300 K to 10^9 K: channels " + f(worst) + " (at " + f(atT) + " K), Y " + f(worstY));
    }
    // 3. a cool black body's luminance
    {   double worst = 0, atT = 0;
        bool pos = true;
        for (int i = 0; i <= 600; i++) {
            const double T = std::pow(10.0, std::log10(kTmin) + (std::log10(kTmax) - std::log10(kTmin)) * i / 600);
            const auto l = blackBodyLinear(T);
            for (double v : l) pos = pos && v >= 0;
            const double e = std::fabs(lumaSrgb(l) / visibleVsSun(T) - 1);
            if (e > worst) { worst = e; atT = T; }
        }
        check(worst < 1e-4 && pos, "a black body's screen luminance is its CIE Y over the Sun's within 1e-4, 300 K to 10^9 K (worst " + f(worst) + " at " + f(atT) + " K), no channel below 0");
        const auto c = blackBodyLinear(1000);
        check(c[0] > c[1] && c[1] > c[2] && c[2] >= 0, "1000 K stays red-orange (R > G > B >= 0)");
    }
    // 4. the sky in linear light
    {   const std::array<double, 3> t{0.6, 0.3, 0.02};
        const auto h = skyBehind(t, 1, 0.5), w = skyBehind(t, 1, 1), b = skyBehind(t, 0.25, 1);
        bool half = true;
        for (int k = 0; k < 3; k++) half = half && std::fabs(h[static_cast<std::size_t>(k)] - 0.5 * w[static_cast<std::size_t>(k)]) < 1e-15 && std::fabs(b[static_cast<std::size_t>(k)] - 0.25 * w[static_cast<std::size_t>(k)]) < 1e-15;
        check(half && std::fabs(w[0] - std::pow((0.6 + 0.055) / 1.055, 2.4)) < 1e-15 && std::fabs(w[2] - 0.02 / 12.92) < 1e-15,
              "half a pixel covered shows half the sky's linear light, a quarter brightness a quarter (IEC 61966-2-1 decoding first)");
        int found = 0, doubleDec = 0;
        for (const char* sh : {render::kLensMainPart, render::kKerrMainPart, render::kKerrSkyMainPart}) {
            const std::string s = sh;
            found += s.find("c * uBright * cover") != std::string::npos;
            doubleDec += s.find("decS(c)") != std::string::npos;
        }
        check(found == 3 && doubleDec == 0, "kLensFS, kKerrFS and kKerrSkyFS use hardware sRGB-decoded sky c * uBright * cover without double-decoding (" + std::to_string(found) + " of 3)");
    }
    // 5. the spinning shadow's height
    {   Settings e = settingsDefaults();
        setSpin(e, 0.99);
        e.pitch = kPi / 2;
        e.dist = 1e4;
        const Readout q = readout(e);
        const double perM = q.earthShadowMuas / (2 * std::sqrt(27.0));
        const double farHigh = q.earthHighMuas / perM / e.dist * 180 / kPi;          // 2 beta_max / r, in degrees
        check(q.shadowHighDeg > q.shadowWideDeg, "spin 0.99 side-on: the shadow is taller than wide (" + f(q.shadowWideDeg) + " x " + f(q.shadowHighDeg) + " deg)");
        check(std::fabs(q.shadowHighDeg / farHigh - 1) < 1e-3, "spin 0.99 side-on from 10^4 M: the height is 2 beta_max / r of the far-away curve (" + f(q.shadowHighDeg) + " against " + f(farHigh) + " deg)");
        // close in: the highest and lowest edge points over 4096 azimuths (up on the picture: chi = 0)
        Settings c = settingsDefaults();
        setSpin(c, 0.9);
        setDistance(c, 20);
        c.pitch = 1.2;
        const Readout r = readout(c);
        const Camera cam{20, c.pitch, 0};
        double top = 0, bot = 0;
        for (int k = 0; k < 4096; k++) {
            const double chi = 2 * kPi * k / 4096, y = shadowEdge(0.9, cam, chi) * std::cos(chi);
            top = std::max(top, y); bot = std::max(bot, -y);
        }
        const double scan = (top + bot) * 180 / kPi;
        check(r.shadowHighDeg >= scan - 1e-9 && r.shadowHighDeg - scan < 1e-6 * scan, "spin 0.9 at 20 M: the height is the highest to the lowest edge point (" + f(r.shadowHighDeg) + " against 4096 azimuths' " + f(scan) + " deg)");
    }
}

// 0.79.0 (written before the code; limits fixed before looking; PLAN_DISC.md section 7, rows "thickness", "streak field", "surface hit"). On 0.78.1 these do
// not build: disc.h had no thickness or surface, gas.h no streak field.
// THE THICKNESS (disc.h DiscPhys::height, Zhu et al. 2012 App. B):
//  1. far out, radiation pressure: h_rad -> (3/4) (l / eta) (kappa / kappa_es) M (the algebra of disc.h's comment: F -> 3 Mdot / (8 pi r^3), Q -> 1 / r^3),
//     at r = 10^8 M within 1e-3 (PT's f = 1 - (r_ms / r)^(1/2) + ... : 2.4e-4 there)
//  2. h = 0 at r_ms (PT's zero torque: F = 0), and h -> 0 as r -> r_ms
//  3. h_rad / M is the same at 10^6 and 10^9 Suns at fixed r / M (1e-12): it scales with M
//  4. h / R near 20 M against Zhu Fig. 3's L / L_Edd = 0.1 curve, read from the plot: about 0.02 (TLUSTY's density-weighted mean |z| of the full vertical
//     structure, a different measure from the one-zone half thickness; their L_Edd's opacity is not stated): within a factor 1.5 either way
//  5. the solution satisfies Zhu's (B1a)-(B1f) (each equation's two sides within 1e-9) at 50, 800 and 2000 M (10^8 Suns, 0.1 L_Edd); far out, where the
//     gas's pressure wins, it meets the closed form of (B1) with P_rad left out of the balance, h = [k T-free form] (below), within 1 % at 10^6 M
static void testDiscHeight() {
    DiscPhys p;                                         // 10^8 Suns, 0.1 L_Edd, spin 0 (the feeding preset)
    const double eta = discEfficiency(0), l = p.lEdd, rms = discInner(0);
    {
        const double want = 0.75 * (l / eta) * (kZhuKappa / kKappaEs), got = p.heightRad(1e8);
        check(std::fabs(got / want - 1) < 1e-3, "thickness: far out h_rad = " + f(got) + " M against (3/4)(l/eta)(kappa/kappa_es) M = " + f(want) + " (1e-3)");
    }
    check(p.height(rms) == 0 && p.heightRad(rms) == 0 && p.height(rms * (1 + 1e-6)) < 1e-3 && p.height(rms * 1.01) > 0,
          "thickness: h = 0 at r_ms (" + f(rms) + " M), " + f(p.height(rms * (1 + 1e-6))) + " M just outside, " + f(p.height(rms * 1.01)) + " M at 1.01 r_ms");
    {
        DiscPhys a = p, b = p;
        a.massSun = 1e6; b.massSun = 1e9;
        double worst = 0;
        for (double r : {7.0, 20.0, 300.0}) worst = std::max(worst, std::fabs(a.heightRad(r) / b.heightRad(r) - 1));
        check(worst < 1e-12, "thickness: h_rad in units of M the same at 10^6 and 10^9 Suns at 7, 20, 300 M (" + f(worst) + ")");
    }
    {
        double hr = 0, at = 0, hf = 0;
        for (double r = rms * 1.001; r < 60; r *= 1.001) { const double q = p.heightRad(r) / r; if (q > hr) { hr = q; at = r; } hf = std::max(hf, p.height(r) / r); }
        check(hr > 0.02 / 1.5 && hr < 0.02 * 1.5, "thickness: largest h/R " + f(hr) + " at " + f(at) + " M (with the gas's pressure " + f(hf) + ") against Zhu Fig. 3's about 0.02 near 20 M at 0.1 L_Edd (a plot reading; factor 1.5)");
    }
    {
        // (B1) by hand in SI: Q, Omega_k, R_F, F from the module's flux; then P_tot, rho, Sigma, T, P_rad, P_gas from h, each equation checked
        const double c = 299792458.0, kB = 1.380649e-23, sig = stefanBoltzmann(), aR = 4 * sig / c, mH = 1.00782503223 * 1.66053906892e-27;
        const double rg = gravRadiusM(p.massSun);
        double worst = 0, share800 = 0, shareFar = 0, closedFar = 0, hFar = 0;
        for (double r : {50.0, 800.0, 2000.0, 1e6}) {
            double share = 0;
            const double h = p.height(r, &share) * rg, F = p.flux(r), Q = (c / rg) * (c / rg) * zhuQ(r), Om = c / rg / std::pow(r, 1.5), RF = (1 - 2 / r) / (1 - 3 / r);
            const double W = 4 * F / (3 * Om * RF);                     // (B1d)
            const double Pt = W / (2 * h * kDiscAlpha);                 // (B1c)
            const double rho = Pt / (Q * h * h);                        // (B1a)
            const double Sig = 2 * h * rho;                             // (B1f)
            const double Prad = F * kZhuKappa * Sig / (4 * c);          // (B1b), right side
            const double T = std::pow(3 * Prad / aR, 0.25);             // (B1b), left side
            const double Pg = rho * kB * T / (kZhuMu * mH);
            if (r < 1e5) worst = std::max(worst, std::fabs((Pg + Prad) / Pt - 1));   // (B1e)
            if (r == 800) share800 = share;
            if (r == 1e6) {
                shareFar = share; hFar = h;
                // P_tot = P_gas: Q h^2 = (k / mu m_H) T, T^4 = 3 F kappa A / (2 a c Q h^2), A = 2 F / (3 alpha Omega_k R_F): h^(5/2) = (k / mu m_H) (3 F kappa A / (2 a c))^(1/4) / Q^(5/4)
                const double A = 2 * F / (3 * kDiscAlpha * Om * RF);
                closedFar = std::pow(kB / (kZhuMu * mH) * std::pow(3 * F * kZhuKappa * A / (2 * aR * c), 0.25) / std::pow(Q, 1.25), 0.4);
            }
        }
        check(worst < 1e-9 && shareFar > 0.99 && std::fabs(hFar / closedFar - 1) < 0.01,
              "thickness: Zhu (B1a)-(B1f) hold at 50, 800, 2000 M (" + f(worst) + "); P_gas / P_tot " + f(share800) + " at 800 M; at 10^6 M (" + f(shareFar) +
              ") h against the gas-pressure closed form: " + f(hFar / closedFar));
        double rHalf = 0;
        for (double r = 50; r < 1e5; r *= 1.01) { double sh = 0; p.height(r, &sh); if (sh >= 0.5) { rHalf = r; break; } }
        std::printf("  thickness (10^8 Suns, 0.1 L_Edd): h at 10, 20, 50, 200, 2000 M: %.4f %.4f %.4f %.4f %.4f M (radiation only: %.4f %.4f %.4f %.4f %.4f); the gas's pressure half the total from %.0f M\n",
                    p.height(10), p.height(20), p.height(50), p.height(200), p.height(2000), p.heightRad(10), p.heightRad(20), p.heightRad(50), p.heightRad(200), p.heightRad(2000), rHalf);
    }
}

// 0.86.0 (PLAN_REVIEW.md R12), THE THICKNESS'S SPIN TERM (disc.h, SPIN). Written before the change (the old zhuQ took no spin and heightOn was a = 0 only):
//  1. the midplane restoring term Q = (L^2 - a^2 (E^2 - 1)) / r^4 (AF13 (92)) equals (u^t)^2 omega_theta^2, omega_theta^2 = Omega_K^2 (1 - 4 a r^-3/2 + 3 a^2 r^-2)
//     (AF13 (40), "measured at infinity"), Omega_K = 1 / (r^3/2 + a) (BPT (2.16)), u^t = 1 / (E - Omega_K L) (u.u = -1 on the circular orbit, E and L of BPT
//     (2.12), (2.13)): the restoring term per unit proper time squared. a = 0, 0.5, 0.9, 0.99; r from r_ms to 100 M (200 radii, even in ln r); 1e-10.
//     The two other printed forms (Zhu (6): a^2 (u_t - 1) with u_t = -E; ALP97 (27): a^2 (E - 1)) are shown to differ at a = 0.99 (the reason for the choice).
//  2. a = 0: Q is 0.79.0's L^2 / r^4 to the bit, and R_F is (1 - 2/r) / (1 - 3/r) to the bit, so the thickness at spin 0 is today's.
//  3. heightOn holds for every spin the lab reaches (0 to kSpinTop); the thickness at a = 0.5 and 0.99 is 0 at r_ms and positive outside it.
//  4. Zhu's (B1a)-(B1f) hold with the spin's R_F and Q at a = 0.5 and 0.99 (each equation's two sides within 1e-9) at 20, 300, 2000 M.
static void testDiscHeightSpin() {
    double worst = 0, zhuOff = 0, alpOff = 0;
    for (double a : {0.0, 0.5, 0.9, 0.99}) {
        const double rms = discInner(a);
        for (int i = 0; i < 200; i++) {
            const double r = rms * std::exp(std::log(100.0 / rms) * i / 199.0);
            const double E = orbitEnergy(r, a), L = orbitAngMom(r, a), Om = orbitOmega(r, a), ut = 1 / (E - Om * L);
            const double wth2 = Om * Om * (1 - 4 * a / std::pow(r, 1.5) + 3 * a * a / (r * r));
            const double want = ut * ut * wth2;
            worst = std::max(worst, std::fabs(zhuQ(r, a) / want - 1));
            if (a == 0.99) {
                zhuOff = std::max(zhuOff, std::fabs((L * L + a * a * (-E - 1)) / std::pow(r, 4) / want - 1));
                alpOff = std::max(alpOff, std::fabs((L * L - a * a * (E - 1)) / std::pow(r, 4) / want - 1));
            }
        }
    }
    check(worst < 1e-10, "thickness, spin: Q = (L^2 - a^2 (E^2 - 1)) / r^4 against (u^t)^2 x AF13 (40)'s omega_theta^2 for a = 0, 0.5, 0.9, 0.99, r_ms to 100 M: " + f(worst) + " (1e-10)");
    check(zhuOff > 1e-3 && alpOff > 1e-3, "thickness, spin: the other printed forms miss AF13 (40) at a = 0.99: Zhu (6) by " + f(zhuOff) + ", ALP97 (27) by " + f(alpOff) + " (the reason for AF13 (92)'s)");
    bool bit = true;
    for (double r = 6.001; r < 3000; r *= 1.07) {
        const double L = orbitAngMom(r, 0);
        bit = bit && zhuQ(r, 0) == L * L / (r * r * r * r) && zhuRF(r, 0) == (1 - 2 / r) / (1 - 3 / r) && zhuQ(r) == zhuQ(r, 0);
    }
    check(bit, "thickness, spin: at a = 0 Q and R_F are 0.79.0's to the bit (the thickness without spin is unchanged)");
    bool on = true;
    for (double a = 0; a <= kSpinTop + 1e-12; a += 0.01) on = on && heightOn(a);
    check(on && heightOn(kSpinTop), "thickness, spin: heightOn holds for every spin from 0 to " + f(kSpinTop) + " (the Spin slider's range, 0.01 steps)");
    const double c = 299792458.0, kB = 1.380649e-23, sig = stefanBoltzmann(), aR = 4 * sig / c, mH = 1.00782503223 * 1.66053906892e-27;
    double worstB = 0;
    bool edge = true;
    for (double a : {0.5, 0.99}) {
        DiscPhys p;
        p.aSigned = a;
        const double rms = discInner(a), rg = gravRadiusM(p.massSun);
        edge = edge && p.height(rms) == 0 && p.height(rms * 1.01) > 0 && p.heightRad(rms * 1.01) > 0;
        for (double r : {20.0, 300.0, 2000.0}) {
            const double h = p.height(r) * rg, F = p.flux(r), Q = (c / rg) * (c / rg) * zhuQ(r, a), Om = c / rg / std::pow(r, 1.5);
            const double RF = (1 - 2 / r + a * a / (r * r)) / (1 - 3 / r + 2 * a / std::pow(r, 1.5));   // (B1d) as Zhu prints it
            const double W = 4 * F / (3 * Om * RF), Pt = W / (2 * h * kDiscAlpha), rho = Pt / (Q * h * h), Sig = 2 * h * rho;
            const double Prad = F * kZhuKappa * Sig / (4 * c), T = std::pow(3 * Prad / aR, 0.25), Pg = rho * kB * T / (kZhuMu * mH);
            worstB = std::max(worstB, std::fabs((Pg + Prad) / Pt - 1));
        }
    }
    check(edge && worstB < 1e-9, "thickness, spin: h = 0 at r_ms and > 0 outside at a = 0.5 and 0.99; Zhu (B1a)-(B1f) hold with the spin's R_F and Q at 20, 300, 2000 M: " + f(worstB) + " (1e-9)");
    for (double a : {0.0, 0.5, 0.99}) {
        DiscPhys p;
        p.aSigned = a;
        double hr = 0, at = 0;
        for (double r = discInner(a) * 1.001; r < 200; r *= 1.01) { const double t = p.height(r) / r; if (t > hr) { hr = t; at = r; } }
        std::printf("  thickness at spin %.2f (10^8 Suns, 0.1 L_Edd): largest h/R %.4f at %.3g M, h at 2000 M %.3g M\n", a, hr, at, p.height(2000));
    }
}

// 0.86.0 (Part A), THE WORDS FOLLOW THE PICTURE (lab.h discShapeWords, discEdgeOnWords, discThicknessWords). Written before the change (until 0.85 "What is
// real" said "flat, thin" and the edge-on caption "infinitely thin, a line" while the Real disc at spin 0 was drawn thick). For both looks and spins 0, 0.5,
// 0.99: the picture's thickness is discGeom(s).height (what the CPU and GPU pictures draw from); the words name a thickness exactly when it is drawn and say
// "no thickness" (and the edge-on "line") exactly when it is not.
static void testDiscWords() {
    int bad = 0, n = 0;
    std::string why;
    const auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
    for (Look look : {Look::Real})                                      // (0.100.2: the Film look is gone)
        for (double a : {0.0, 0.5, 0.99}) {
            Settings s = settingsDefaults();
            applyPreset(s, kFeedingKey);
            setLook(s, look);
            setSpin(s, a);
            const Settings v = shown(s);
            const bool thick = discGeom(v).height != nullptr && discGeom(v).height->on();
            const std::string shape = discShapeWords(v), edge = discEdgeOnWords(v), thk = discThicknessWords(v);
            const bool saysThick = has(shape, "calculated thickness (") && has(edge, "drawn at its calculated thickness") && has(thk, "drawn at its calculated thickness");
            const bool saysFlat = has(shape, "no thickness") && has(edge, "no thickness") && has(edge, "it is a line") && has(thk, "no thickness");
            const bool flatWords = has(shape, "no thickness") || has(edge, "it is a line") || has(edge, "no thickness") || has(shape, "thin,");
            const bool thickWords = has(shape, "calculated thickness (") || has(edge, "drawn at its calculated thickness");
            n++;
            if (thick ? !(saysThick && !flatWords) : !(saysFlat && !thickWords)) { bad++; why += std::string(" ") + lookKey(look) + "@" + f(a); }
        }
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    check(discThickDrawn(s) && discGeom(s).height, "words: the feeding preset at spin 0 (Real) is drawn thick (the case the old words got wrong)");
    check(bad == 0, "words: for Real at spins 0, 0.5, 0.99 the disc's words name a thickness exactly when it is drawn (" + std::to_string(n) + " cases, wrong:" + (why.empty() ? std::string(" none") : why) + ")");
}

// THE STREAKS (gas.h StreakField):
//  1. the field at level 0: mean 0 and variance 1 over its texels (1e-3: the values are normal quantiles of their ranks)
//  2. the mean of S = exp(c f - c^2 s^2 / 2) over 2^20 points spread evenly (another hash) at random times up to 10^9 M: 1 within 3 standard errors of the
//     sample (level 0; the first limit, 5e-3, was below the sample's own error, 2e-3 at c = 1.3: corrected before it ever ran green, REPORT.md); and weighted by the disc's
//     light (r F(r)) at 20000 independent places and times (each 10 lifetimes apart: a new copy) on 6-25 M: 1 within 3 standard errors
//  3. the measured correlation of level 0 (its autocovariance by FFT): the distance where it falls to 1/2 along u1 and u2 against lambda1 s_h and lambda2 s_h
//     (s_h: s K_1(s) = 1/2, LG21 (7) with nu = 1) within 5 %; the direction of the longest half-distance against u1 (15 degrees from the orbit, trailing) within 1
//     degree
//  4. SKH06's radial size (section 4's open point): the full width at half correlation along ln R, printed against SKH06's dR/R = 0.3
//  5. the face-on 6-10 M ring's light varies by SKH06 Table 2's 43.8 % rms within the plan's 20 % (as 0.72's patches)
//  6. no jump where a copy is reborn (its weight is 0 there): f just before and just after a rebirth within 1e-6 at 1000 places
static void fftLine(std::vector<double>& re, std::vector<double>& im, int n, int stride, int off, bool inv) {   // radix 2, the test's own
    std::vector<double> a(static_cast<std::size_t>(n)), b(static_cast<std::size_t>(n));
    for (int i = 0; i < n; i++) { a[static_cast<std::size_t>(i)] = re[static_cast<std::size_t>(off + i * stride)]; b[static_cast<std::size_t>(i)] = im[static_cast<std::size_t>(off + i * stride)]; }
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(a[static_cast<std::size_t>(i)], a[static_cast<std::size_t>(j)]); std::swap(b[static_cast<std::size_t>(i)], b[static_cast<std::size_t>(j)]); }
    }
    for (int len = 2; len <= n; len <<= 1)
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                const double ang = 2 * kPi * k / len * (inv ? 1 : -1), wr = std::cos(ang), wi = std::sin(ang);
                const std::size_t p = static_cast<std::size_t>(i + k), q = p + static_cast<std::size_t>(len / 2);
                const double vr = a[q] * wr - b[q] * wi, vi = a[q] * wi + b[q] * wr;
                a[q] = a[p] - vr; b[q] = b[p] - vi; a[p] += vr; b[p] += vi;
            }
    for (int i = 0; i < n; i++) { re[static_cast<std::size_t>(off + i * stride)] = a[static_cast<std::size_t>(i)]; im[static_cast<std::size_t>(off + i * stride)] = b[static_cast<std::size_t>(i)]; }
}
static void testStreaks() {
    const StreakField& F = streakField();
    const int NX = StreakField::kNx, NY = StreakField::kNy;
    {
        double m = 0, v = 0;
        for (float x : F.lev[0]) { m += x; v += static_cast<double>(x) * x; }
        m /= static_cast<double>(F.lev[0].size()); v = v / static_cast<double>(F.lev[0].size()) - m * m;
        check(std::fabs(m) < 1e-3 && std::fabs(v - 1) < 1e-3, "streaks: the field's texels have mean " + f(m) + " and variance " + f(v) + " (0 and 1 within 1e-3; made in " + f(F.makeMs) + " ms)");
    }
    {
        double sum = 0, sum2 = 0;
        const int n = 1 << 20;
        for (int i = 0; i < n; i++) {
            const std::uint32_t h = gasHash(4242u, 77u, static_cast<std::uint32_t>(i));
            const double R = std::exp(StreakField::kLnSpan * gasU01(h)), phi = 2 * kPi * gasU01(h * 747796405u + 1u), t = 1e9 * gasU01(h * 2891336453u + 7u);
            const double x = F.factor(R, phi, t, 0);
            sum += x; sum2 += x * x;
        }
        std::string lv;
        for (int L : {2, 4, 6}) {                                          // (printed: the mean at coarser levels, the footprint's)
            double s2 = 0;
            for (int i = 0; i < 1 << 18; i++) {
                const std::uint32_t h = gasHash(4243u, static_cast<std::uint32_t>(L), static_cast<std::uint32_t>(i));
                const double R = std::exp(StreakField::kLnSpan * gasU01(h)), phi = 2 * kPi * gasU01(h * 747796405u + 1u), t = 1e9 * gasU01(h * 2891336453u + 7u);
                s2 += F.factor(R, phi, t, 0, std::ldexp(StreakField::kLnSpan / NX, L), 0);
            }
            lv += " " + f(s2 / (1 << 18));
        }
        const double mean = sum / n, se = std::sqrt((sum2 / n - mean * mean) / n);
        check(std::fabs(mean - 1) < 3 * se, "streaks: the mean of S over 2^20 places and times is " + f(mean) + " (1 within 3 standard errors, " + f(3 * se) + "); at levels 2, 4, 6:" + lv);
        double sw = 0, sx = 0, sx2 = 0, sw2 = 0;
        for (int i = 0; i < 20000; i++) {
            const std::uint32_t h = gasHash(19u, 23u, static_cast<std::uint32_t>(i));
            const double rr = 6 + 19 * gasU01(h * 2891336453u + 7u), w = rr * discFlux(rr, 0), life = StreakField::kLife * gasPeriod(rr, 0);
            const double x = F.factor(rr, 2 * kPi * gasU01(h), 10 * life * (i + 0.37), 0);
            sw += w; sx += w * x; sx2 += w * x * x; sw2 += w * w;
        }
        const double m = sx / sw, sew = std::sqrt((sx2 / sw - m * m) * sw2) / sw;
        check(std::fabs(m - 1) < 3 * sew, "streaks: S weighted by the disc's light at 20000 independent places and times on 6-25 M averages " + f(m) + " (1 within 3 standard errors, " + f(3 * sew) + ")");
    }
    {
        std::vector<double> re(static_cast<std::size_t>(NX) * NY), im(re.size(), 0.0);
        for (std::size_t i = 0; i < re.size(); i++) re[i] = F.lev[0][i];
        for (int y = 0; y < NY; y++) fftLine(re, im, NX, 1, y * NX, false);
        for (int x = 0; x < NX; x++) fftLine(re, im, NY, NX, x, false);
        for (std::size_t i = 0; i < re.size(); i++) { re[i] = re[i] * re[i] + im[i] * im[i]; im[i] = 0; }
        for (int x = 0; x < NX; x++) fftLine(re, im, NY, NX, x, true);
        for (int y = 0; y < NY; y++) fftLine(re, im, NX, 1, y * NX, true);
        const double c0 = re[0];
        const double dx = StreakField::kLnSpan / NX, dy = 2 * kPi / NY;
        const auto C = [&](double X, double Y) {                           // the covariance at (ln R, phi) offsets, bilinear on the grid
            const double gx = X / dx, gy = Y / dy, fx = std::floor(gx), fy = std::floor(gy), ax = gx - fx, ay = gy - fy;
            const auto at = [&](int i, int j) { i = ((i % NX) + NX) % NX; j = ((j % NY) + NY) % NY; return re[static_cast<std::size_t>(j) * NX + i] / c0; };
            const int i = static_cast<int>(fx), j = static_cast<int>(fy);
            return (1 - ay) * ((1 - ax) * at(i, j) + ax * at(i + 1, j)) + ay * ((1 - ax) * at(i, j + 1) + ax * at(i + 1, j + 1));
        };
        const auto halfAlong = [&](double ang) {                           // the distance along (cos ang, sin ang) in (ln R, phi) where C falls to 1/2
            double lo = 0, hi = 2;
            for (int it = 0; it < 60; it++) { const double m = 0.5 * (lo + hi); if (C(m * std::cos(ang), m * std::sin(ang)) > 0.5) lo = m; else hi = m; }
            return lo;
        };
        double sh = 1;                                                     // s K_1(s) = 1/2
        { double lo = 0.1, hi = 5; for (int it = 0; it < 80; it++) { const double m = 0.5 * (lo + hi); if (m * std::cyl_bessel_k(1.0, m) > 0.5) lo = m; else hi = m; } sh = lo; }
        const double a1 = std::atan2(std::cos(StreakField::kTilt), -std::sin(StreakField::kTilt)), a2 = a1 - kPi / 2;   // u1, u2 in (ln R, phi)
        const double l1 = halfAlong(a1), l2 = halfAlong(a2), w1 = StreakField::kLam1 * sh, w2 = StreakField::kLam1 * StreakField::kRatio * sh;
        double best = 0, bestAng = 0;
        for (double ang = a1 - 0.2; ang < a1 + 0.2; ang += 0.0005) { const double d = halfAlong(ang); if (d > best) { best = d; bestAng = ang; } }
        const double tiltDeg = (bestAng - kPi / 2) * 180 / kPi;            // from the orbit (the phi axis), positive: phi grows as ln R falls (trailing)
        check(std::fabs(l1 / w1 - 1) < 0.05 && std::fabs(l2 / w2 - 1) < 0.05 && std::fabs(tiltDeg - 15) < 1,
              "streaks: half-correlation lengths " + f(l1) + " along the streak and " + f(l2) + " across (inputs lambda s_h: " + f(w1) + ", " + f(w2) +
              "; 5 %); the longest direction " + f(tiltDeg) + " degrees from the orbit, trailing (G09: 15; 1 degree)");
        const double xr = halfAlong(0);
        std::printf("  streaks: the full width at half correlation along ln R (dR/R) is %.4f (SKH06 section 5: delta r / r = 0.3); along phi %.4f rad (SKH06: 25 degrees = 0.436)\n",
                    2 * xr, 2 * halfAlong(kPi / 2));
        check(xr > 0, "streaks: the radial width measured (SKH06's open point, REPORT.md): " + f(2 * xr));
    }
    {
        std::vector<double> Ls;
        for (int i = 0; i < 400; i++) {
            double s = 0;
            for (double rr = 6.1; rr < 10; rr += 0.2)
                for (int j = 0; j < 90; j++) s += discFlux(rr, 0) * rr * F.factor(rr, 2 * kPi * j / 90, 2000 + i * 8.0, 0);
            Ls.push_back(s);
        }
        double m = 0, v = 0;
        for (double x : Ls) m += x;
        m /= static_cast<double>(Ls.size());
        for (double x : Ls) v += (x - m) * (x - m);
        const double rms = std::sqrt(v / static_cast<double>(Ls.size())) / m;
        const std::vector<double> row = numbersAfter(readExtract("blackhole/arxiv/astro-ph_0606615_schnittman_krolik_hawley2006.extract.txt"), "   6-10 ", 1);
        check(row.size() == 1 && row[0] == 43.8 && std::fabs(rms / (row[0] / 100) - 1) < 0.2, "streaks: the face-on 6-10 M ring (c " + f(kStreakC) + ") varies by " + f(100 * rms) +
              " % rms over 3200 M against SKH06 Table 2's " + (row.empty() ? std::string("?") : f(row[0])) + " % (the plan's 20 %)");
    }
    {
        double worst = 0;
        for (int i = 0; i < 1000; i++) {
            const std::uint32_t h = gasHash(31u, 37u, static_cast<std::uint32_t>(i));
            const double R = 6 + 100 * gasU01(h), phi = 2 * kPi * gasU01(h * 747796405u + 1u);
            const int k = std::clamp(static_cast<int>(std::log(R) / kStreakBinW - 0.5) + (i % 4) / 2, 0, kStreakBins - 1);
            const double life = streakLife(k, 0), tb = life * (17 + (i % 2) * 0.5);   // a rebirth in either bin (copy 0; odd i: copy 1)
            worst = std::max(worst, std::fabs(F.field(R, phi, tb - 1e-9, 0, 0, 0, nullptr) - F.field(R, phi, tb + 1e-9, 0, 0, 0, nullptr)));
        }
        check(worst < 1e-6, "streaks: no jump where a copy is reborn (" + f(worst) + ", 1e-6)");
    }
}

// THE SURFACE (disc.h surfaceStep through the table, lab.h discPixel) against the full path in double (disc.h rayU: Dormand-Prince on Binet's equation, 1e-13),
// the surface |z| = h(R) of DiscPhys::height (not the table): the first point of each pixel's ray inside |z| <= h(R) on the disc, found on 3000 steps of the
// swept angle and refined by bisection, at every 4th pixel each way. Two views of the feeding preset (480 x 300): the lab's start (50 M, 10 degrees above the disc, 45 degrees) and close in
// (20 M, 5 degrees above, 90 degrees). In pixels: the hit's R and azimuth on the disc each moved by |difference| / |gradient| (the gradient from the reference
// at +-0.5 pixel through the table: a scale only). Limits (fixed before looking): 99 % of the disc's pixels within 0.5 pixel; at most 1 % of them seen by one and not the other (rays that
// graze the surface without crossing the plane near it).
static void testDiscSurface() {
    struct Vw { double dist, aboveDeg, fov; };
    for (const Vw& w : {Vw{50, 10, 45}, Vw{20, 5, 90}}) {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setDistance(s, w.dist); setFov(s, w.fov);
        s.pitch = (90 + w.aboveDeg) * kPi / 180;
        const int W = 480, H = 300;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        const DiscTable T(s.dist);
        const DiscGeom g = discGeom(s);
        const DiscPhys P = discPhys(s);
        if (!g.height) { check(false, "surface: the feeding preset has a thickness table"); return; }
        const Vec3 N = discAxisView(v);
        // the reference at picture point (X, Y): ok, R, azimuth (in the ray's plane frame turned to the disc's: atan2 of the hit's position on the disc's axes)
        struct Ref { bool ok = false; double R = 0, az = 0; };
        const auto ref = [&](double X, double Y) {
            Ref o;
            const double dx = X - v.cx, dy = v.cy - Y, d = std::hypot(dx, dy), th = d / v.K;
            if (!(th <= kPi) || d <= 0) return o;
            const double x = th - T.alphaSh(), psi = (kPi - T.alphaSh()) - x, nx = dx / d, ny = dy / d;
            const double A = N.z, B = nx * N.x + ny * N.y;
            const RayEnd2 e = rayEndAngle(s.dist, psi);
            const double end = std::min(e.phiEnd, 6 * kPi) - 1e-9;
            const int n = 1500;
            std::vector<double> ph(static_cast<std::size_t>(n)), u(static_cast<std::size_t>(n));
            for (int i = 0; i < n; i++) ph[static_cast<std::size_t>(i)] = end * (i + 1) / n;
            rayU(s.dist, psi, ph.data(), n, u.data());
            const auto inside = [&](double phi, double uu) {
                if (!(uu > 0)) return false;
                const double r = 1 / uu, z = r * (A * std::cos(phi) + B * std::sin(phi)), R = std::sqrt(std::max(r * r - z * z, 0.0));
                return R >= g.rIn && R <= g.rOut && std::fabs(z) <= P.height(R);
            };
            for (int i = 0; i < n; i++) {
                if (!inside(ph[static_cast<std::size_t>(i)], u[static_cast<std::size_t>(i)])) continue;
                double lo = i ? ph[static_cast<std::size_t>(i - 1)] : 0, hi = ph[static_cast<std::size_t>(i)];
                for (int it = 0; it < 30; it++) { const double m = 0.5 * (lo + hi); double uu; rayU(s.dist, psi, &m, 1, &uu); if (inside(m, uu)) hi = m; else lo = m; }
                double uu;
                rayU(s.dist, psi, &hi, 1, &uu);
                const double r = 1 / uu, z = r * (A * std::cos(hi) + B * std::sin(hi));
                const Vec3 pos{std::sin(hi) * nx * r, std::sin(hi) * ny * r, std::cos(hi) * r};   // (view frame)
                Vec3 ex{1, 0, 0};                                                                 // the disc's own axes: N, e1 = x minus its N part, e2 = N x e1
                ex = Vec3{ex.x - N.x * N.x, ex.y - N.y * N.x, ex.z - N.z * N.x};
                const double el = std::sqrt(ex.x * ex.x + ex.y * ex.y + ex.z * ex.z);
                ex = Vec3{ex.x / el, ex.y / el, ex.z / el};
                const Vec3 ey{N.y * ex.z - N.z * ex.y, N.z * ex.x - N.x * ex.z, N.x * ex.y - N.y * ex.x};
                o.ok = true; o.R = std::sqrt(std::max(r * r - z * z, 0.0));
                o.az = std::atan2(pos.x * ey.x + pos.y * ey.y + pos.z * ey.z, pos.x * ex.x + pos.y * ex.y + pos.z * ex.z);
                return o;
            }
            return o;
        };
        const auto tab = [&](double X, double Y) {                         // the table's surface at (X, Y), as Ref
            Ref o;
            const DiscPixel q = discPixelG(T, s, g, v, X, Y, false);
            if (q.hit.order < 0) return o;
            const double dx = X - v.cx, dy = v.cy - Y, d = std::hypot(dx, dy), nx = dx / d, ny = dy / d;
            double u2 = 0;
            T.lookup(d / v.K - T.alphaSh(), q.hit.psi, u2);
            const double rr = 1 / u2;
            const Vec3 pos{std::sin(q.hit.psi) * nx * rr, std::sin(q.hit.psi) * ny * rr, std::cos(q.hit.psi) * rr};
            Vec3 ex{1 - N.x * N.x, -N.y * N.x, -N.z * N.x};
            const double el = std::sqrt(ex.x * ex.x + ex.y * ex.y + ex.z * ex.z);
            ex = Vec3{ex.x / el, ex.y / el, ex.z / el};
            const Vec3 ey{N.y * ex.z - N.z * ex.y, N.z * ex.x - N.x * ex.z, N.x * ex.y - N.y * ex.x};
            o.ok = true; o.R = q.hit.r;
            o.az = std::atan2(pos.x * ey.x + pos.y * ey.y + pos.z * ey.z, pos.x * ex.x + pos.y * ex.y + pos.z * ex.z);
            return o;
        };
        long disc = 0, within = 0, oneSided = 0;
        double worst = 0;
        std::vector<double> errs;
        for (int j = 0; j < H; j += 4)
            for (int i = 0; i < W; i += 4) {
                const double X = i + 0.5, Y = j + 0.5;
                const Ref q = tab(X, Y), r0 = ref(X, Y);
                if (!r0.ok && !q.ok) continue;
                disc++;
                if (r0.ok != q.ok) { oneSided++; continue; }
                const Ref rx0 = tab(X - 0.5, Y), rx1 = tab(X + 0.5, Y), ry0 = tab(X, Y - 0.5), ry1 = tab(X, Y + 0.5);   // (the gradient's scale only)
                if (!(rx0.ok && rx1.ok && ry0.ok && ry1.ok)) { within++; continue; }   // (at an edge of the image: the coverage's business)
                const double gR = std::hypot(rx1.R - rx0.R, ry1.R - ry0.R), gA = std::hypot(std::remainder(rx1.az - rx0.az, 2 * kPi), std::remainder(ry1.az - ry0.az, 2 * kPi));
                const double e = std::max(gR > 0 ? std::fabs(q.R - r0.R) / gR : 0.0, gA > 0 ? std::fabs(std::remainder(q.az - r0.az, 2 * kPi)) / gA : 0.0);
                errs.push_back(e);
                worst = std::max(worst, e);
                if (e <= 0.5) within++;
                else if (std::getenv("PL_SURFDBG")) std::printf("SURFDBG %g %g R %g ref %g az %g ref %g gR %g gA %g e %g\n", X, Y, q.R, r0.R, q.az, r0.az, gR, gA, e);
            }
        std::sort(errs.begin(), errs.end());
        const double p99 = errs.empty() ? 0 : errs[static_cast<std::size_t>(0.99 * static_cast<double>(errs.size() - 1))];
        check(disc > 1000 && within >= 0.99 * static_cast<double>(disc - oneSided) && oneSided <= 0.01 * static_cast<double>(disc),
              "surface (" + f(w.dist) + " M, " + f(w.aboveDeg) + " degrees above, " + f(w.fov) + " degrees): " + f(static_cast<double>(within)) + " of " + f(static_cast<double>(disc - oneSided)) +
              " disc pixels within 0.5 pixel of the full path (99th percentile " + f(p99) + ", worst " + f(worst) + "); " + f(static_cast<double>(oneSided)) + " seen by one only (1 %)");
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.80.0: Sagittarius A*'s hot flow (blackhole/hot.h). Physics only: nothing is drawn (the checks in testHotSpectrum decide that).
static void testHotModel() {
    namespace H = blackhole::hot;
    const std::string bl = readExtract("blackhole/arxiv/astro-ph_0509237_broderick_loeb2006.extract.txt");
    const std::string bl05 = readExtract("blackhole/arxiv/astro-ph_0506433_broderick_loeb2005.extract.txt");
    check(!bl.empty() && !bl05.empty(), "hot flow: the extracts of BL06 and Broderick & Loeb 2005 can be read");
    // BL06 Table 1, row by row (the extract's text: "3 × 107" is 3 x 10^7 with the exponent lost)
    struct Row { double a; const char* text; };
    const Row rows[3] = {{0, "0       3 \xc3\x97 107      1.7 \xc3\x97 1011     8 \xc3\x97 104       \xe2\x88\x92" "2.9"},
                         {0.5, "0.5      3 \xc3\x97 107      1.4 \xc3\x97 1011     5 \xc3\x97 104       \xe2\x88\x92" "2.8"},
                         {0.998, "0.998     1 \xc3\x97 107      1.5 \xc3\x97 1011     1 \xc3\x97 105       \xe2\x88\x92" "2.8"}};
    const double want[3][4] = {{3e7, 1.7e11, 8e4, -2.9}, {3e7, 1.4e11, 5e4, -2.8}, {1e7, 1.5e11, 1e5, -2.8}};
    for (int k = 0; k < 3; k++) {
        H::Model m;
        const bool ok = H::modelFor(rows[k].a, m);
        check(ok && bl.find(rows[k].text) != std::string::npos && m.n0 == want[k][0] && m.T0 == want[k][1] && m.n0nth == want[k][2] && m.pnth == want[k][3] && m.unit == 1,
              "hot flow: BL06 Table 1 row a = " + f(rows[k].a));
        check(std::fabs(m.rIsco - innermostStable(rows[k].a, true)) < 1e-3, "hot flow: BL06's ISCO for a = " + f(rows[k].a) + " = BPT (2.21): " + f(m.rIsco));
    }
    H::Model none;
    check(!H::modelFor(0.3, none) && !H::modelFor(0.9, none), "hot flow: no model at spins Table 1 does not list");
    check(bl.find("index of 1.25 and a minimum Lorentz factor of 100") != std::string::npos && H::kSpectralIndex == 1.25 && H::kGammaMin == 100 && H::kP == 3.5,
          "hot flow: spectral index 1.25 (p = 3.5), gamma_min 100 (BL06 sect. 2.2)");
    check(bl.find("fixed fraction (30%)") != std::string::npos && H::kEquipShare == 0.3, "hot flow: 30 % of equipartition (BL06 sect. 2.2)");
    check(bl.find("4.233M and 1.237M") != std::string::npos, "hot flow: the ISCO radii in BL06's text");
    check(bl05.find("4 \xc3\x97 106 M\xe2\x8a\x99 and distance 8 kpc") != std::string::npos && H::kBl06MassSun == 4e6 && H::kBl06DistPc == 8000,
          "hot flow: BL06's mass and distance (Broderick & Loeb 2005 Fig. 7)");
    // the field: Broderick et al. 2011 (4), B^2 / 8 pi = beta^-1 n m_p c^2 r_S / (12 r), typed here from CODATA 2018 (m_p 1.67262192369e-24 g, c exact)
    H::Model m0;
    H::modelFor(0, m0);
    const double n6 = 3e7 * std::pow(6.0, -1.1), beq = std::sqrt(8 * kPi * n6 * 1.67262192369e-24 * 2.99792458e10 * 2.99792458e10 * 2 / (12 * 6));
    const H::Plasma pe = H::plasma(m0, 6, kPi / 2, H::BReading::Energy), pf = H::plasma(m0, 6, kPi / 2, H::BReading::Field);
    check(std::fabs(pe.ne - n6) < 1e-12 * n6 && std::fabs(pe.Te - 1.7e11 * std::pow(6.0, -0.84)) < 1e-3, "hot flow: n_e and T_e at the ISCO (BL06 (4))");
    check(std::fabs(pe.B - std::sqrt(0.3) * beq) < 1e-12 * beq && std::fabs(pf.B - 0.3 * beq) < 1e-12 * beq,
          "hot flow: B at the ISCO: " + f(pe.B) + " G (0.3 of the energy), " + f(pf.B) + " G (0.3 of the field)");
    // BL06 (6) writes the cooling time with B / 30 G: both readings are on that scale (within a factor 2); the energy reading is the closer (36 G)
    check(std::fabs(std::log(pe.B / 30)) < std::log(2.0) && std::fabs(std::log(pf.B / 30)) < std::log(2.0) && std::fabs(std::log(pe.B / 30)) < std::fabs(std::log(pf.B / 30)),
          "hot flow: BL06 (6)'s 30 G scale: energy reading " + f(pe.B / 30) + " of it, field reading " + f(pf.B / 30));
    // the profiles: Gaussian in z with width rho, power laws in rho and r, lengths in M (unit 1) or r_S (unit 2)
    const H::Plasma q = H::plasma(m0, 20, kPi / 4, H::BReading::Energy);
    const double R = 20 / std::sqrt(2.0), ex = std::exp(-0.5);
    check(std::fabs(q.ne - 3e7 * std::pow(R, -1.1) * ex) < 1e-12 * q.ne && std::fabs(q.nnth - 8e4 * std::pow(R, -2.9) * ex) < 1e-12 * q.nnth,
          "hot flow: n_e and n_nth at r 20, 45 degrees off the plane (exp(-z^2/2rho^2) = e^-1/2)");
    H::Model ms = m0;
    ms.unit = 2;
    const H::Plasma qs = H::plasma(ms, 20, kPi / 4, H::BReading::Energy);
    check(std::fabs(qs.ne / q.ne - std::pow(2.0, 1.1)) < 1e-12 && std::fabs(qs.Te / q.Te - std::pow(2.0, 0.84)) < 1e-12, "hot flow: lengths in r_S = 2M (Broderick et al. 2011)");
}

static void testHotEmissivity() {
    namespace H = blackhole::hot;
    // (26) and (27) against the direct integral of the one-electron spectrum (Rybicki & Lightman (6.17c), (6.18), (6.50)), far above gamma_min^2 nu_c
    double worstJ = 0, worstA = 0, printed = 0;
    for (double B : {3.0, 40.0})
        for (double sn : {0.3, 0.9})
            for (double X : {1e7, 1e9}) {
                const double nu = X * H::cE * B / (2 * kPi * H::cMe * H::cC) * sn;
                worstJ = std::max(worstJ, std::fabs(H::jPower(1, B, nu, sn) / H::jPowerIntegral(1, B, nu, sn) - 1));
                worstA = std::max(worstA, std::fabs(H::aPower(1, B, nu, sn) / H::aPowerIntegral(1, B, nu, sn) - 1));
                // (27) as printed: 3^(p/2) and Gamma((3p+12)/12)
                const double p = H::kP, nuc = H::cE * B / (2 * kPi * H::cMe * H::cC);
                const double ap = H::cE * H::cE / (nu * H::cMe * H::cC) * std::pow(3.0, p / 2) * (p - 1) / (4 * std::pow(H::kGammaMin, 1 - p)) *
                                  std::tgamma((3 * p + 12) / 12) * std::tgamma((3 * p + 22) / 12) * std::pow(nu / (nuc * sn), -(p + 2) / 2);
                printed = ap / H::aPowerIntegral(1, B, nu, sn);
            }
    check(worstJ < 1e-4, "hot flow: Pandya (26) = the direct integral (far above gamma_min): worst " + f(worstJ));
    check(worstA < 1e-4, "hot flow: (27) with 3^((p+1)/2), Gamma((3p+2)/12) = the direct integral: worst " + f(worstA));
    check(std::fabs(printed - std::tgamma((3 * H::kP + 12) / 12) / std::tgamma((3 * H::kP + 2) / 12) / std::sqrt(3.0)) < 1e-4,
          "hot flow: (27) as printed is 3^-1/2 Gamma((3p+12)/12) / Gamma((3p+2)/12) = " + f(printed) + " of it (REPORT 0.80.0)");
    // slopes: j ~ nu^-(p-1)/2 B^(p+1)/2, alpha ~ nu^-(p+4)/2 B^(p+2)/2 ((26), (27))
    const double nu = 5e14, B = 20, sn = 0.7;
    const double sj = std::log(H::jPower(1, B, 2 * nu, sn) / H::jPower(1, B, nu, sn)) / std::log(2.0);
    const double sa = std::log(H::aPower(1, B, 2 * nu, sn) / H::aPower(1, B, nu, sn)) / std::log(2.0);
    const double bj = std::log(H::jPower(1, 2 * B, nu, sn) / H::jPower(1, B, nu, sn)) / std::log(2.0);
    const double ba = std::log(H::aPower(1, 2 * B, nu, sn) / H::aPower(1, B, nu, sn)) / std::log(2.0);
    check(std::fabs(sj + (H::kP - 1) / 2) < 1e-12 && std::fabs(bj - (H::kP + 1) / 2) < 1e-12, "hot flow: j ~ nu^-(p-1)/2 B^(p+1)/2: " + f(sj) + ", " + f(bj));
    check(std::fabs(sa + (H::kP + 4) / 2) < 1e-12 && std::fabs(ba - (H::kP + 2) / 2) < 1e-12, "hot flow: alpha ~ nu^-1 (nu)^-(p+2)/2 B^(p+2)/2: " + f(sa) + ", " + f(ba));
    // the cut at gamma_min: the reference's j and alpha reach (26), (27) far above nu_c gamma_min^2 and fall far below it (1.3 mm is near it)
    const double nuc1 = H::cE * 1.0 / (2 * kPi * H::cMe * H::cC);
    check(std::fabs(H::jPowerCut(1, 1, 1e8 * nuc1, 1) / H::jPower(1, 1, 1e8 * nuc1, 1) - 1) < 1e-4 && std::fabs(H::aPowerCut(1, 1, 1e8 * nuc1, 1) / H::aPower(1, 1, 1e8 * nuc1, 1) - 1) < 1e-4,
          "hot flow: the cut power law = (26), (27) at nu = 1e8 nu_c");
    check(H::jPowerCut(1, 1, 100 * nuc1, 1) < 1e-2 * H::jPower(1, 1, 100 * nuc1, 1), "hot flow: the cut power law is under 1 % of (26) at nu = 100 nu_c (gamma about 8 < 100)");
    // thermal: Kirchhoff (Pandya (25)), j = alpha B_nu(T) for every sample
    double worstK = 0;
    for (double T : {3e9, 3e10, 1e11})
        for (double nuT : {1e10, 2.3e11, 1.4e14}) {
            const double j = H::jThermal(1e6, T, 30, nuT, 0.8), a = H::aThermal(1e6, T, 30, nuT, 0.8);
            if (j > 0) worstK = std::max(worstK, std::fabs(a * H::planckNu(nuT, T) / j - 1));
        }
    check(worstK < 1e-13, "hot flow: thermal alpha B_nu = j (Kirchhoff, Pandya (25)): " + f(worstK));
}

static void testHotTransfer() {
    namespace H = blackhole::hot;
    // a flat-space slab, g = 1, in 1000 steps: no absorption: I = j L; with absorption: I = (j / alpha)(1 - exp(-alpha L)); thick thermal: B_nu(T)
    const double L = 3e14, j = 2.5e-21, a = 4e-15;
    double I = 0, tau = 0;
    for (int k = 0; k < 1000; k++) H::addLight(1, j, 0, L / 1000, I, tau);
    check(std::fabs(I - j * L) < 1e-12 * j * L, "hot flow transfer: thin slab I = j L");
    I = 0; tau = 0;
    for (int k = 0; k < 1000; k++) H::addLight(1, j, a, L / 1000, I, tau);
    check(std::fabs(I - j / a * -std::expm1(-a * L)) < 1e-12 * I && std::fabs(tau - a * L) < 1e-12 * a * L, "hot flow transfer: absorbing slab I = (j/alpha)(1 - e^-tau)");
    // I / nu^3 is invariant: a thick thermal slab moving with shift g, its light at nu_obs: g^3 B_nu(nu_obs / g, T) = B_nu(nu_obs, g T) (Planck's law)
    for (double g : {0.4, 1.0, 1.7}) {
        const double T = 2e10, nuO = 2.3e11, nuG = nuO / g;
        const double jt = H::jThermal(1e7, T, 50, nuG, 0.9), at = H::aThermal(1e7, T, 50, nuG, 0.9);
        double Ig = 0, tg = 0;
        for (int k = 0; k < 200; k++) H::addLight(g, jt, at, 100 / at * g / 200, Ig, tg);   // tau = 100
        const double Bp = H::planckNu(nuO, g * T);
        check(std::fabs(Ig / Bp - 1) < 1e-12, "hot flow transfer: thick slab at shift " + f(g) + " gives B_nu(g T) (I/nu^3 invariant): " + f(Ig / Bp - 1));
    }
    // far from the hole the gas's g is special relativity's Doppler factor 1 / (gamma (1 - v n_phi)) and the field's angle its aberration
    double worstG = 0, worstC = 0;
    const double r = 1e8, v = std::pow(r, -0.5), gam = 1 / std::sqrt(1 - v * v);
    for (double ang : {0.3, 1.2, 2.0, 2.9}) {
        const double nr = std::cos(ang), nph = std::sin(ang);                                     // the light's direction (radial, along the motion)
        const H::Shift sh = H::shift0(r, kPi / 2, nr / std::sqrt(1 - 2 / r), r * nph);            // p_r = n_r / (1 - 2/r)^(1/2) (unit energy, static frame), Lz = r n_phi
        const double gSR = 1 / (gam * (1 - v * nph)), cSR = (nph - v) / (1 - v * nph);
        worstG = std::max(worstG, std::fabs((sh.g - gSR) / (gSR - 1)));
        worstC = std::max(worstC, std::fabs(sh.sinB - std::sqrt(1 - cSR * cSR)) / std::fabs(v));
    }
    check(worstG < 1e-3, "hot flow transfer: g -> the Doppler factor far away (r 1e8, v 1e-4): worst share of g - 1 " + f(worstG));
    check(worstC < 1e-3, "hot flow transfer: the field's angle -> special relativity's aberration far away: worst share of v " + f(worstC));
    // the far flux is converged in its grid (the spectrum test's grid against twice as fine)
    H::Model m;
    H::modelFor(0, m);
    for (double nu : {H::kNu13mm, H::kNu22um}) {
        const double F1 = H::farFluxJy(m, H::kBl06MassSun, H::kBl06DistPc, nu, 45, H::BReading::Energy, {}, 240, 48, 40, 0.01);
        const double F2 = H::farFluxJy(m, H::kBl06MassSun, H::kBl06DistPc, nu, 45, H::BReading::Energy, {}, 480, 96, 60, 0.005);
        check(std::fabs(F1 / F2 - 1) < 0.005, "hot flow transfer: the far flux's grid (the spectrum test's against twice as fine) at " + f(nu) + " Hz: " + f(F1) + " against " + f(F2) + " Jy");
    }
    // 0.97.3 (review of 28 Nov): the screen azimuth chi -> -chi flips B -> -B at the same A (viewGeometry): at a tilted view that swaps the flow's near and far sides, it is
    // not the flow's mirror z -> -z (which needs A -> -A as well). So a ray at -chi does not give the light of the ray at +chi: the far flux needs chi over the whole [0, 2 pi).
    // The reference: the flux as its definition, F = (r_g / D)^2 sum I b db dchi, on a midpoint grid of b in (0, bMax) and chi in (0, 2 pi), with rayLight per ray.
    {
        const double incl = 45, nu = H::kNu13mm, rO = 1e5;
        const auto ray = [&](double b, double chi) {
            H::RayIn in;
            in.rO = rO; in.psi = kPi - std::asin(b * std::sqrt(1 - 2 / rO) / rO);
            double lz;
            H::viewGeometry(incl, chi, in.A, in.B, lz);
            in.Lz = b * lz;
            return H::rayLight(m, H::kBl06MassSun, nu, in, 0.01).I;
        };
        double worstAsym = 0;
        for (double b : {3.0, 5.0, 8.0}) for (double chi : {0.6, 1.2, 2.2}) {
            const double p = ray(b, chi), q = ray(b, -chi);
            worstAsym = std::max(worstAsym, std::fabs(p - q) / std::max(p, q));
        }
        check(worstAsym > 0.05, "hot flow transfer: at 45 degrees a ray at -chi is not the ray at +chi (the near and far sides; largest difference " + f(worstAsym) + ")");
        const int nb = 24, nchi = 16;
        const double bMax = 40, rg = blackhole::gravRadiusM(H::kBl06MassSun) * 100, D = H::kBl06DistPc * blackhole::parsecM() * 100;
        double sum = 0;
        for (int k = 0; k < nb; k++) {
            const double b = (k + 0.5) * bMax / nb;
            for (int c = 0; c < nchi; c++) sum += ray(b, (c + 0.5) * 2 * kPi / nchi) * b * (bMax / nb) * (2 * kPi / nchi);
        }
        const double ref = sum * rg * rg / (D * D) / 1e-23, got = H::farFluxJy(m, H::kBl06MassSun, H::kBl06DistPc, nu, incl, H::BReading::Energy, {}, nb, nchi, bMax, 0.01);
        check(std::fabs(got / ref - 1) < 1e-12, "hot flow transfer: farFluxJy is the flux summed over chi in [0, 2 pi) (" + f(got) + " against " + f(ref) + " Jy)");
    }
}

static void testHotSpectrum() {
    namespace H = blackhole::hot;
    const std::string br = readExtract("blackhole/arxiv/1011.2770_broderick2011.extract.txt");
    const std::string gr = readExtract("blackhole/arxiv/2004.07185_gravity2020.extract.txt");
    check(br.find("typical 1.3 mm flux of \xe2\x88\xbc 3 Jy") != std::string::npos && H::k13mmJy == 3, "hot flow: 1.3 mm about 3 Jy (Broderick et al. 2011 sect. 2)");
    check(br.find("flux varied by") != std::string::npos && br.find("roughly 30%.") != std::string::npos && H::k13mmShare == 0.3, "hot flow: varied by about 30 % (sect. 3.1)");
    const auto pc = numbersAfter(gr, "2017, 2018 & 2019 average", 10);
    check(pc.size() == 10 && pc[0] == H::k22LowMJy && pc[8] == H::k22HighMJy, "hot flow: GRAVITY 2020 Table 1: 5 % 0.28 mJy, 95 % 6.9 mJy");
    check(gr.find("dereddened") != std::string::npos, "hot flow: GRAVITY's fluxes are dereddened (the model has no dust)");
    // the readings: lengths in M (BL06 as printed) or r_S (Broderick et al. 2011, Yuan et al. 2003 Fig. 2), 0.3 of the energy or of the field
    // f13 (Jy), f22 (mJy): REPORT 0.97.3's numbers (chi over [0, 2 pi)). REPORT 0.80.0's, from the doubled half [0, pi]: 4.54, 0.155; 2.13, 0.040; 19.8, 2.77; 13.4, 0.70
    struct Try { double unit; H::BReading rd; const char* name; double f13, f22; };
    const Try tries[4] = {{1, H::BReading::Energy, "M, energy", 4.74, 0.161}, {1, H::BReading::Field, "M, field", 2.23, 0.0416},
                          {2, H::BReading::Energy, "r_S, energy", 21.7, 2.88}, {2, H::BReading::Field, "r_S, field", 14.3, 0.733}};
    bool any = false;
    for (const Try& t : tries) {
        H::Model m;
        H::modelFor(0, m);
        m.unit = t.unit;
        const double f13 = H::farFluxJy(m, H::kBl06MassSun, H::kBl06DistPc, H::kNu13mm, 45, t.rd, {}, 240, 48, 40, 0.01);
        const double f22 = 1e3 * H::farFluxJy(m, H::kBl06MassSun, H::kBl06DistPc, H::kNu22um, 45, t.rd, {}, 240, 48, 40, 0.01);
        const bool p13 = std::fabs(f13 / H::k13mmJy - 1) <= H::k13mmShare, p22 = f22 >= H::k22LowMJy && f22 <= H::k22HighMJy;
        any = any || (p13 && p22);
        std::printf("  hot flow, lengths in %s: 1.3 mm %.4g Jy (%s), 2.2 um %.4g mJy (%s)\n", t.name, f13, p13 ? "passes" : "fails", f22, p22 ? "passes" : "fails");
        check(std::fabs(f13 / t.f13 - 1) < 0.02 && std::fabs(f22 / t.f22 - 1) < 0.02,
              std::string("hot flow: the reading ") + t.name + " gives REPORT 0.97.3's numbers: " + f(f13) + " Jy, " + f(f22) + " mJy");
    }
    // the gate: the flow is drawn only when a sourced reading passes both measurements (0.80.0: none does)
    check(H::kDrawn == any, std::string("hot flow: drawn (") + (H::kDrawn ? "yes" : "no") + ") only if a reading passes both the 1.3 mm and the 2.2 um checks");
}

static void testHotColour() {
    namespace H = blackhole::hot;
    // PLAN_DISC section 3 (0.78.1, CIE 1931): I_nu ~ nu^-alpha; GRAVITY 2020 sect. 5 item 4: nu F_nu ~ nu^0.5 in flares (alpha 0.5), ~nu^-2 quiet (alpha 3);
    // the model's alpha 1.25 (BL06)
    const std::string gr = readExtract("blackhole/arxiv/2004.07185_gravity2020.extract.txt");
    check(gr.find("\xce\xb1\xce\xbd" "F\xce\xbd \xe2\x88\xbc 0.5") != std::string::npos && gr.find("\xce\xb1\xce\xbd" "F\xce\xbd \xe2\x88\xbc \xe2\x88\x92" "2") != std::string::npos,
          "hot flow colour: GRAVITY's slopes 0.5 (flares) and -2 (quiet)");
    const double al[3] = {0.5, 1.25, 3}, xy[3][2] = {{0.2945, 0.2985}, {0.3135, 0.3165}, {0.3605, 0.3532}};
    for (int k = 0; k < 3; k++) {
        double x, y;
        H::powerLawColour(al[k], x, y);
        check(std::fabs(x - xy[k][0]) < 6e-5 && std::fabs(y - xy[k][1]) < 6e-5,
              "hot flow colour: alpha " + f(al[k]) + ": x " + f(x) + " y " + f(y) + " (PLAN_DISC section 3: " + f(xy[k][0]) + ", " + f(xy[k][1]) + ")");
    }
}

// 0.94.1 (the owner's decision, 27 Nov 2026): the camera stays outside the disc's thickness. The height |z| = dist |cos(pitch)| is at least h(R) + kCamDiscMargin
// where R = dist sin(pitch) lies on the disc, h from DiscPhys::height (Zhu App. B, the lab's own tested thickness); beyond the disc's edges the camera still
// crosses the plane. camDiscPitch and keepOutsideDisc are new: this does not build on 0.94.0.
// 0.95.0, CARLSON'S STOP AT 0.03 (render/shaders.h kEllipticPart kCarlsonStop): the sky shader's duplication (carlsonFJ: R_F and R_J stopped when every
// deviation from the mean is below eps, then the degree-5 series) written here in double, against elliptic.cpp (stopped at 1e-3: far below double's
// rounding), over arguments spanning 12 decades. The written bound: the relative error at most 0.11 eps^6 (R_F) and 2.8 eps^6 (R_J) to leading order; the
// test allows 10 % for the degree-7 rest (measured 2 % at eps = 0.03) and 1e-13 for double's rounding. At eps = 0.03 both are far below single precision.
static double cfRF(double x, double y, double z, double eps) {
    for (int it = 0; it < 64; it++) {
        const double A = (x + y + z) / 3, dx = (A - x) / A, dy = (A - y) / A, dz = (A - z) / A;
        if (std::max({std::fabs(dx), std::fabs(dy), std::fabs(dz)}) < eps) {
            const double e2 = dx * dy - dz * dz, e3 = dx * dy * dz;
            return (1 + (e2 / 24 - 0.1 - 3.0 / 44 * e3) * e2 + e3 / 14) / std::sqrt(A);
        }
        const double sx = std::sqrt(x), sy = std::sqrt(y), sz = std::sqrt(z), l = sx * sy + sy * sz + sz * sx;
        x = (x + l) / 4; y = (y + l) / 4; z = (z + l) / 4;
    }
    return std::nan("");
}
static double cfRJ(double x, double y, double z, double p, double eps) {
    double sum = 0, fac = 1;
    for (int it = 0; it < 64; it++) {
        const double A = (x + y + z + p + p) / 5, dx = (A - x) / A, dy = (A - y) / A, dz = (A - z) / A, dp = (A - p) / A;
        if (std::max({std::fabs(dx), std::fabs(dy), std::fabs(dz), std::fabs(dp)}) < eps) {
            const double C1 = 3.0 / 14, C2 = 1.0 / 3, C3 = 3.0 / 22, C4 = 3.0 / 26, C5 = 0.75 * C3, C6 = 1.5 * C4, C7 = 0.5 * C2, C8 = C3 + C3;
            const double ea = dx * (dy + dz) + dy * dz, eb = dx * dy * dz, ec = dp * dp, ed = ea - 3 * ec, ee = eb + 2 * dp * (ea - ec);
            return 3 * sum + fac * (1 + ed * (-C1 + C5 * ed - C6 * ee) + eb * (C7 + dp * (-C8 + dp * C4)) + dp * ea * (C2 - dp * C3) - C2 * dp * ec) / (A * std::sqrt(A));
        }
        const double sx = std::sqrt(x), sy = std::sqrt(y), sz = std::sqrt(z), l = sx * sy + sy * sz + sz * sx;
        const double al = p * (sx + sy + sz) + sx * sy * sz, be = p * (p + l) * (p + l);
        sum += fac * carlsonRC(al * al, be);
        fac /= 4;
        p = (p + l) / 4; x = (x + l) / 4; y = (y + l) / 4; z = (z + l) / 4;
    }
    return std::nan("");
}
static void testCarlsonStop095() {
    const double eps = 0.03, e6 = std::pow(eps, 6), bF = 1.1 * 0.11 * e6 + 1e-13, bJ = 1.1 * 2.8 * e6 + 1e-13;
    double wF = 0, wJ = 0;
    int n = 0;
    for (double x : {0.0, 1e-9, 1e-5, 0.02, 0.3, 1.0, 2.5, 40.0, 1e3})
        for (double y : {1e-6, 0.4, 1.0, 7.0})
            for (double z : {0.0, 1.0, 3.0})
                for (double p : {1e-3, 0.5, 1.0, 9.0}) {
                    if (x + z == 0) continue;
                    n++;
                    wF = std::max(wF, std::fabs(cfRF(x, y, z, eps) / carlsonRF(x, y, z) - 1));
                    wJ = std::max(wJ, std::fabs(cfRJ(x, y, z, p, eps) / carlsonRJ(x, y, z, p) - 1));
                }
    std::printf("Carlson stop 095: eps %.3g on %d argument sets: R_F %.3e (bound %.3e), R_J %.3e (bound %.3e)\n", eps, n, wF, bF, wJ, bJ);
    check(n > 300 && wF <= bF && wJ <= bJ, "Carlson's stop at 0.03: R_F within " + f(bF) + " (" + f(wF) + ") and R_J within " + f(bJ) + " (" + f(wJ) + "), below single precision");
}
// 0.110.3: the sky shader's Jacobi amplitude (shaders.h amAGM) in single precision, the same steps: it ends at c <= 1e-5 a (kAgmStop). The bounds: at most 8
// steps for every positive single-precision kc2 (its array holds 9; the old stop 3e-8 is below single precision's rounding and ran all 15 steps on many kc2),
// and what the stop leaves out, below single precision's rounding: the same steps in double, against elliptic.cpp jacobiAm
template <class T> static T agmStopAm(T u, T kc2, T stop, int most, int& N) {
    std::vector<T> q(static_cast<std::size_t>(most), T(0));
    T a = 1, b = std::sqrt(kc2), c = std::sqrt(T(1) - kc2);
    N = 0;
    for (int i = 0; i < most; i++) {
        if (std::fabs(c) <= stop * a) break;
        const T a1 = (a + b) * T(0.5);
        c = (a - b) * T(0.5); b = std::sqrt(a * b); a = a1;
        q[static_cast<std::size_t>(i)] = c / a; N = i + 1;
    }
    T phi = std::ldexp(a * u, N);
    for (int j = N - 1; j >= 0; j--) phi = (phi + std::asin(std::clamp(q[static_cast<std::size_t>(j)] * std::sin(phi), T(-1), T(1)))) * T(0.5);
    return phi;
}
static void testAgmStop1103() {
    int most = 0, oldStalled = 0, n = 0;
    double worst = 0, worstF = 0, worstFOld = 0;
    for (int e = 0; e <= 126; e++)                                        // (down to 2^-126, the smallest normal single)
        for (int m = 0; m < 400; m++) {
            const float kc2 = static_cast<float>(std::ldexp(1.0 - 0.5 * (m + 0.37) / 400, -e));
            const double u = 6.0 * ((m * 37 + e * 11) % 400 + 0.5) / 400;
            int N = 0, Nd = 0, No = 0;
            const float pf = agmStopAm(static_cast<float>(u), kc2, 1e-5f, 9, N);
            const float po = agmStopAm(static_cast<float>(u), kc2, 3e-8f, 15, No);
            const double uf = static_cast<float>(u), pd = agmStopAm(uf, static_cast<double>(kc2), 1e-5, 9, Nd), ref = jacobiAm(uf, kc2);
            n++;
            most = std::max(most, std::max(N, Nd));
            if (No == 15) oldStalled++;
            worst = std::max(worst, std::fabs(pd - ref));
            worstF = std::max(worstF, std::fabs(pf - ref)); worstFOld = std::max(worstFOld, std::fabs(po - ref));
        }
    std::printf("AGM stop 1103: %d arguments, at most %d steps (the old stop ran 15 on %d); in double the stop leaves %.3e rad; in single %.3e, the old stop %.3e\n", n, most, oldStalled, worst, worstF, worstFOld);
    check(most <= 8 && oldStalled > 0, "the sky shader's amplitude ends within 8 steps (" + std::to_string(most) + ")");
    check(worst < 6e-9, "the sky shader's AGM stop leaves " + f(worst) + " rad, a tenth of single precision's rounding at most");
    check(worstF <= 1.01 * worstFOld, "the sky shader's amplitude in single precision is no further from elliptic.cpp (" + f(worstF) + ") than with the old stop (" + f(worstFOld) + ")");
}
// 0.100.2: the spin table's line through a crossing (spin_sky.cpp spinDisc, kKerrFS) from the owner's view under the disc at the closest distance
// (spin 0.99, the feeding preset, 2.2 M, pitch 1.6301 rad). Crossings near the tangent (slopes 250 to 1100 beside 3) put surface hits far inside along
// the line (r 1.58 M for a crossing at 27 M, g 61.7): the bright blocks. Reference: the exact closed forms with the surface (traceClosed) on a grid of
// directions. No table hit may have a shift over 1.1 times the largest exact one (0.100.1: 26 to 38 times)
static void testSpinTableLine0100() {
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    setSpin(s, 0.99); setDistance(s, kDistMin);
    s.pitch = 1.6301427595412366;
    const double a = s.spin, thC = camTheta(s.pitch);
    DiscGeom g;
    g.rIn = discInner(a); g.rOut = s.outer;
    DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = a;
    const HeightTable ht = heightTable(P);
    g.height = &ht;
    const SpinTable T(a, s.dist, thC, kSpinChiFine, kSpinSFine, kSpinEdge, nullptr, 0, kSpinFineFill);
    const Camera cam{s.dist, thC, 0};
    double gExact = 0;
    for (int i = 0; i < 120; i++)
        for (int j = 0; j < 120; j++) {
            const ClosedEnd e = traceClosed(a, cam, lookAt(kPi * (i + 0.5) / 120, 2 * kPi * j / 120), kClosedCross, false, &g);
            for (int k = 0; k < e.nCross; k++) {
                const double R = k < kSurfaceOrders && e.uS[k] > 0 ? 1 / e.uS[k] : 1 / e.u[k];
                if (R >= g.rIn && R <= g.rOut) { gExact = std::max(gExact, discShiftKerr(R, e.b, a)); break; }
            }
        }
    double gTable = 0, worstTh = 0, worstChi = 0, worstR = 0;
    for (int i = 0; i < 900; i++)
        for (int j = 0; j < 900; j++) {
            const double th = kPi * (i + 0.5) / 900, chi = 2 * kPi * j / 900;
            const SpinDisc d = spinDisc(T.lookup(th, chi), a, g.rIn, g.rOut, &ht);
            if (d.order < 0) continue;
            if (d.g > gTable) { gTable = d.g; worstTh = th; worstChi = chi; worstR = d.r; }
        }
    // (the exact shift at the table's worst direction joins the grid's: the largest shift sits at the inner edge, finer than the grid)
    const ClosedEnd e = traceClosed(a, cam, lookAt(worstTh, worstChi), kClosedCross, false, &g);
    for (int k = 0; k < e.nCross; k++) {
        const double R = k < kSurfaceOrders && e.uS[k] > 0 ? 1 / e.uS[k] : 1 / e.u[k];
        if (R >= g.rIn && R <= g.rOut) { gExact = std::max(gExact, discShiftKerr(R, e.b, a)); break; }
    }
    check(gExact > 0 && gTable <= 1.1 * gExact, "0.100.2: the spin table's disc under the disc at 2.2 M (spin 0.99): its largest shift " + f(gTable) + " (psi " + f(worstTh) +
          ", chi " + f(worstChi) + ", r " + f(worstR) + ") within 1.1 x the exact largest " + f(gExact));
}

// 0.95.0, THE SPINNING HOLE'S DISC SURFACE (kerr_closed.h "THE DISC'S SURFACE"): traceClosed's surface hit against the integrator (geodesic.h KerrBL in double,
// rtol 1e-11) followed from the camera, in steps of at most 0.3 of its height above the surface, until it first meets |z| <= h(R) over the disc (R in
// [rIn, rOut]; z = r cos theta, R = r sin theta), then bisected to 1e-9 of the step. The feeding preset's thickness table (disc.h heightTable, the floats the
// shaders read). Views: spin 0 (the closed forms at a = 0 against the same reference, and against 0.94.1's spin-0 surface, below), 0.5, 0.9 and 0.99; near
// and far, above and below the plane, and grazing (the camera at the camera rule's lowest pitch, lab.h camDiscPitch). Compared as testDiscSurface (spin 0)
// compares: the hit's R and its azimuth phi (Boyer-Lindquist, the camera at phi = 0), each error divided by how much that quantity changes across a pixel
// there (the closed form's own hits half a pixel to either side), so the error is in pixels of a 480 x 300 picture.
// Every 8th pixel each way. LIMIT 0.5 px (testDiscSurface's): half a pixel is where a pixel's coverage of an edge changes (the shaders take one ray per pixel). At least 99 % of the
// disc pixels within it; at most 1 % seen on the disc by one side only (the hit lies across the disc's edge, or on a thin ring the closed form takes at the
// plane: kSurfaceOrders).
// Spin 0 through the new code: at a = 0 the closed forms' surface R against 0.94.1's (disc.h discRayTable through lab.h discPixelG, the DiscTable lookup),
// within the same 0.5 px at the same share of pixels: the paths differ (the closed forms against the spin-0 table's cubic), so not to the bit.
static void testSpinSurface095() {
    // aboveDeg > 0 above the plane, < 0 below; 0: grazing (the camera rule's limit, above); 1000: the camera rule's limit below. feed 0: the preset's
    struct Vw { const char* name; double a, dist, aboveDeg, fov, feed = 0, mass = 0; };
    // 0.99.7: the owner's views of 0.99.6 (Radeon RX 9060 XT): the feeding rate at 30 % of the Eddington limit (kThinMax, the thickest disc the lab draws),
    // 100 billion Suns, spin 0.36: close grazing above the surface, edge on from farther out (the camera rule's limit at 100 GM/c^2), close below the
    // surface; and grazing at spins 0 and 0.99. 0.99.6 folded, fell back to the plane and left holes there
    // 0.126.0: the views run on threads of their own (each view's work is unchanged; the results are printed and checked in order after). One after
    // another they took 220 s of blackhole_physics, which passed CTest's 600 s limit on a slow build machine.
    struct Out { bool ran = false, ok = false; std::string line, what; };
    const std::vector<Vw> views = {Vw{"spin 0, far above", 0, 50, 10, 45}, Vw{"spin 0, near above", 0, 20, 5, 90}, Vw{"near above", 0.5, 12, 8, 90}, Vw{"far above", 0.9, 50, 10, 45},
                        Vw{"below", 0.9, 20, -12, 90}, Vw{"near above", 0.99, 8, 10, 120}, Vw{"far below", 0.99, 40, -6, 60}, Vw{"grazing", 0.99, 20, 0, 90},
                        Vw{"30 % grazing", 0.36, 15, 0, 90, kThinMax, 1e11}, Vw{"30 % edge on", 0.36, 100, 0, 30, kThinMax, 1e11},
                        Vw{"30 % below", 0.36, 15, 1000, 90, kThinMax, 1e11}, Vw{"30 % grazing", 0, 15, 0, 90, kThinMax, 1e11},
                        Vw{"30 % grazing", 0.99, 15, 0, 90, kThinMax, 1e11},
                        Vw{"3.4 % grazing", 0.99, 12, 0, 60, 0.034, 1e11}};   // (0.99.9: the owner's 0.99.8 dotted loop's view)
    const auto runView = [](const Vw& w, Out& out) {
        if (const char* only = std::getenv("PL_SURFVIEW")) if (std::string(w.name) != only || (std::getenv("PL_SURFSPIN") && std::atof(std::getenv("PL_SURFSPIN")) != w.a)) return;   // (by hand: one view)
        out.ran = true;
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, w.a); setDistance(s, w.dist); setFov(s, w.fov);
        if (w.feed > 0) { setFeed(s, w.feed); setMass(s, w.mass); }
        s.pitch = w.aboveDeg == 0 ? camDiscPitch(s, w.dist, 1) : (w.aboveDeg == 1000 ? camDiscPitch(s, w.dist, -1) : (90 - w.aboveDeg) * kPi / 180);
        const int W = 480, H = 300;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        DiscGeom g;
        g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const double a = s.spin;
        const Camera cam{s.dist, s.pitch, 0};
        const KerrBL bl(a);
        struct Hit { bool ok = false; double R = 0, az = 0; };
        const auto lookOf = [&](double X, double Y, Vec3& look) {
            const double dx = X - v.cx, dy = v.cy - Y, d = std::hypot(dx, dy), th = d / v.K;
            if (!(th <= kPi) || d <= 0) return false;
            double chi = std::atan2(-dx / d, dy / d);
            if (chi < 0) chi += 2 * kPi;
            look = lookAt(th, chi);
            return true;
        };
        const auto closed = [&](double X, double Y) {
            Hit o;
            Vec3 look;
            if (!lookOf(X, Y, look)) return o;
            const ClosedEnd e = traceClosed(a, cam, look, kClosedCross, false, &g);
            static const bool lin = std::getenv("PL_SURFLIN") != nullptr;   // (by hand: the spin table's line through the crossing, spin_sky.cpp spinDisc)
            for (int k = 0; k < e.nCross; k++) {
                double R = k < kSurfaceOrders && e.uS[k] > 0 ? 1 / e.uS[k] : 1 / e.u[k];
                if (lin) {
                    SpinHit hh; hh.b = e.b; hh.cn = e.cn;
                    for (int q = 0; q < kSpinCross && q < e.nCross; q++) { hh.u[q] = e.u[q]; hh.sl[q] = e.slope[q]; }
                    const SpinDisc sd = spinDisc(hh, a, g.rIn, g.rOut, &ht);
                    if (sd.order < 0) return o;
                    o.ok = true; o.R = sd.r; o.az = 0;
                    ClosedState st;
                    if (closedStateAt(a, cam, look, e.tauS[sd.order], st)) o.az = st.phi;
                    return o;
                }
                if (!(R >= g.rIn && R <= g.rOut)) continue;
                ClosedState st;
                if (!closedStateAt(a, cam, look, e.tauS[k], st)) return o;
                o.ok = true; o.R = R; o.az = st.phi;
                return o;
            }
            return o;
        };
        const double rp = horizon(a), rStop = 1.5 * std::max(s.dist, g.rOut);
        const auto inside = [&](const double* y) {
            const double z = y[0] * std::cos(y[1]), R = y[0] * std::sin(y[1]);
            return R >= g.rIn && R <= g.rOut && std::fabs(z) <= ht.at(R);
        };
        const auto ref = [&](double X, double Y) {
            Hit o;
            Vec3 look;
            Ray ray;
            if (!lookOf(X, Y, look) || !bl.launch(cam, look, ray)) return o;
            TraceOptions opt;
            for (int st = 0; st < 20000; st++) {
                double dy[kMaxState];
                bl.rhs(ray, ray.y, dy);
                const double r = ray.y[0], z = r * std::cos(ray.y[1]), R = r * std::sin(ray.y[1]);
                const double gap = std::fabs(z) - (R >= 0.9 * g.rIn && R <= 1.1 * g.rOut ? ht.at(R) : 0.0);
                const double dz = std::fabs(dy[0] * std::cos(ray.y[1]) - r * std::sin(ray.y[1]) * dy[1]), dr = std::fabs(dy[0]);
                const double step = std::clamp(std::min(0.3 * std::max(gap, 0.0) / (dz + 1e-30), 0.05 * r / (dr + 1e-30)), 2e-3, 0.05 * r);
                const Ray prev = ray;
                integrateSpan(bl, ray, -step, opt);
                if (inside(ray.y)) {
                    double lo = 0, hi = step;
                    Ray m = ray;
                    for (int it = 0; it < 40 && hi - lo > 1e-9 * step; it++) {
                        const double mid = 0.5 * (lo + hi);
                        m = prev;
                        integrateSpan(bl, m, -mid, opt);
                        if (inside(m.y)) hi = mid; else lo = mid;
                    }
                    m = prev;
                    integrateSpan(bl, m, -hi, opt);
                    o.ok = true; o.R = m.y[0] * std::sin(m.y[1]); o.az = m.y[2];
                    return o;
                }
                if (ray.y[0] > rStop || ray.y[0] < rp + 1e-3 || !std::isfinite(ray.y[0])) break;
            }
            return o;
        };
        long disc = 0, within = 0, oneSided = 0, tabN = 0, tabWithin = 0, inner = 0, innerMiss = 0, innerJump = 0;
        double worst = 0;
        const DiscTable* T = a == 0 ? new DiscTable(s.dist) : nullptr;
        for (int j = 0; j < H; j += 8)
            for (int i = 0; i < W; i += 8) {
                const double X = i + 0.5, Y = j + 0.5;
                const Hit q = closed(X, Y), r0 = ref(X, Y);
                if (!r0.ok && !q.ok) continue;
                disc++;
                // 0.99.7: inside the integrator's silhouette (its surface met at the pixel and 1 px to either side each way): no pixel without the disc (0.99.6's
                // slits and holes) and none off by more than 2 px (its folds and seams). Limits fixed before looking: no miss, at most 1 in 1000 over 2 px
                bool in = r0.ok;
                for (int nb = 0; nb < 4 && in; nb++) in = ref(X + (nb == 0 ? -1 : nb == 1 ? 1 : 0), Y + (nb == 2 ? -1 : nb == 3 ? 1 : 0)).ok;
                if (in) { inner++; if (!q.ok) innerMiss++; }
                if (in && !q.ok && std::getenv("PL_SURFDBG")) {
                    Vec3 look; lookOf(X, Y, look);
                    const ClosedEnd e = traceClosed(a, cam, look, kClosedCross, false, &g);
                    std::printf("SURFMISS %s a=%g %g %g refR %g kind %d nCross %d r0 %g uS0 %g r1 %g uS1 %g\n", w.name, a, X, Y, r0.R, int(e.kind), e.nCross, e.nCross > 0 ? 1 / e.u[0] : 0.0, e.uS[0], e.nCross > 1 ? 1 / e.u[1] : 0.0, e.uS[1]);
                }
                if (r0.ok != q.ok) { oneSided++; continue; }
                const Hit rx0 = closed(X - 0.5, Y), rx1 = closed(X + 0.5, Y), ry0 = closed(X, Y - 0.5), ry1 = closed(X, Y + 0.5);   // (the gradient's scale only)
                if (!(rx0.ok && rx1.ok && ry0.ok && ry1.ok)) { within++; if (in && std::fabs(q.R - r0.R) > 0.05 * r0.R) innerJump++; continue; }   // (at an edge of the image: the coverage's business; 0.99.7: inside the integrator's silhouette a closed form's edge is a jump unless its R is within 5 % of the integrator's)
                const double gR = std::hypot(rx1.R - rx0.R, ry1.R - ry0.R), gA = std::hypot(std::remainder(rx1.az - rx0.az, 2 * kPi), std::remainder(ry1.az - ry0.az, 2 * kPi));
                const double e = std::max(gR > 0 ? std::fabs(q.R - r0.R) / gR : 0.0, gA > 0 ? std::fabs(std::remainder(q.az - r0.az, 2 * kPi)) / gA : 0.0);
                worst = std::max(worst, e);
                if (in && e > 2) innerJump++;
                if (e <= 0.5) within++;
                else if (std::getenv("PL_SURFDBG")) std::printf("SURFDBG %s a=%g %g %g R %g ref %g az %g ref %g gR %g gA %g e %g\n", w.name, a, X, Y, q.R, r0.R, q.az, r0.az, gR, gA, e);
                if (T) {                                                    // spin 0: against 0.94.1's surface (the table's), R in pixels
                    const DiscPixel t = discPixelG(*T, s, g, v, X, Y, false);
                    if (t.hit.order >= 0) { tabN++; if (gR > 0 && std::fabs(t.hit.r - q.R) / gR <= 0.5) tabWithin++; }
                }
            }
        delete T;
        const long cmp = disc - oneSided;
        const bool ok = disc > 200 && within >= 0.99 * static_cast<double>(cmp) && oneSided <= 0.01 * static_cast<double>(disc) && (a > 0 || (tabN > 200 && tabWithin >= 0.99 * static_cast<double>(tabN))) &&
                        innerMiss == 0 && innerJump <= 0.001 * static_cast<double>(inner);
        char buf[512];
        std::snprintf(buf, sizeof buf, "spin surface 095: %s, spin %g, %g M, %g deg: %ld of %ld within 0.5 px (worst %.3f px), %ld one-sided, spin-0 table %ld of %ld, inside %ld: %ld missed, %ld over 2 px\n", w.name, a, w.dist,
                      w.aboveDeg, within, cmp, worst, oneSided, tabWithin, tabN, inner, innerMiss, innerJump);
        out.line = buf;
        out.ok = ok;
        out.what = (std::string("spin surface (") + w.name + ", spin " + f(a) + ", " + f(w.dist) + " M, " + f(w.aboveDeg) + " degrees): " + f(static_cast<double>(within)) + " of " +
                  f(static_cast<double>(cmp)) + " disc pixels within 0.5 px of the integrator's surface (worst " + f(worst) + " px), " + f(static_cast<double>(oneSided)) +
                  " seen on the disc by one side only, inside the silhouette " + f(static_cast<double>(innerMiss)) + " missed and " + f(static_cast<double>(innerJump)) + " of " + f(static_cast<double>(inner)) + " over 2 px" + (a == 0 ? ", against 0.94.1's spin-0 surface " + f(static_cast<double>(tabWithin)) + " of " + f(static_cast<double>(tabN)) : std::string()));
    };
    std::vector<Out> outs(views.size());
    std::atomic<std::size_t> next{0};
    const unsigned nth = std::max(1u, std::min(static_cast<unsigned>(views.size()), std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < nth; t++)
        pool.emplace_back([&] { for (std::size_t k = next++; k < views.size(); k = next++) runView(views[k], outs[k]); });
    for (std::thread& t : pool) t.join();
    for (const Out& o : outs) {
        if (!o.ran) continue;
        std::fputs(o.line.c_str(), stdout);
        check(o.ok, o.what);
    }
}

// 0.95.0: the disc's words and switches at spin (lab.h discThickDrawn, discShapeWords, discEdgeOnWords, discThicknessWords; disc.h heightOn): Real at spins
// 0.5 and 0.99 is drawn thick (a thickness table for the passes) and every caption says "calculated thickness"; the old words "drawn flat", "drawn in its
// plane" and the light paths' "find only where they cross the plane" are gone. And the camera rule at spin 0.99 (lab.h keepOutsideDisc) against the slab as
// the picture draws it (the table's h, disc.h HeightTable): after the rule, at every distance and pitch tried, the camera is not inside it.
static void testDiscSpin095() {
    const auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
    for (double a : {0.5, 0.99}) {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, a);
        const Settings v = shown(s);
        const std::string shape = discShapeWords(v), edge = discEdgeOnWords(v), thk = discThicknessWords(v);
        check(heightOn(a) && discThickDrawn(v) && discGeom(v).height && discGeom(v).height->on(), "spin " + f(a) + ": the Real disc is drawn at its thickness (a table for the passes)");
        check(has(shape, "calculated thickness") && has(edge, "drawn at its calculated thickness") && has(thk, "drawn at its calculated thickness"),
              "spin " + f(a) + ": the three captions say the disc is drawn at its calculated thickness");
        bool old = false;
        for (const std::string* t : {&shape, &edge, &thk}) old = old || has(*t, "drawn flat") || has(*t, "drawn in its plane") || has(*t, "find only where they cross the plane");
        check(!old, "spin " + f(a) + ": the old words (drawn flat, in its plane, only where they cross the plane) are gone");
    }
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    setSpin(s, kSpinTop);
    DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
    const HeightTable ht = heightTable(P);
    const DiscGeom g = discGeom(shown(s));
    long tried = 0, inside = 0;
    double worst = 1e9;
    for (double d = kDistMin; d <= 200; d *= 1.07)
        for (int k = 0; k <= 400; k++) {
            Settings t = s;
            setDistance(t, d);
            t.pitch = kPi / 2 + (k - 200) * 0.0005;                      // (within 0.1 rad of the plane, both sides and in it)
            keepOutsideDisc(t);
            const double z = std::fabs(t.dist * std::cos(t.pitch)), R = t.dist * std::sin(t.pitch);
            if (R < g.rIn || R > g.rOut) continue;
            tried++;
            worst = std::min(worst, z - ht.at(R));
            if (z < ht.at(R)) inside++;
        }
    check(tried > 1000 && inside == 0, "spin 0.99: the camera rule keeps the camera outside the drawn slab (" + f(static_cast<double>(tried)) + " places over the disc, " +
          f(static_cast<double>(inside)) + " inside; the closest " + f(worst) + " GM/c^2 above the surface)");
}

static void testCameraOutsideDisc094() {
    const auto heightAt = [](const Settings& s) {                   // the camera's height and the disc's surface under it, independently of camDiscPitch
        const double z = std::fabs(s.dist * std::cos(s.pitch)), R = s.dist * std::sin(s.pitch);
        DiscPhys p; p.massSun = s.massSun; p.lEdd = s.feed; p.aSigned = s.spin;
        return std::make_pair(z, p.height(R) + kCamDiscMargin);
    };
    {   // 0.99.8 (owner decision, 30 Nov 2026, superseding 0.94.1's same-side trap): dragging into the disc crosses cleanly to the other side, never resting inside |z| < h(R) + margin
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setDistance(s, 30); s.pitch = 80 * kPi / 180;
        bool inside = false;
        for (int i = 0; i < 400; i++) {
            turn(s, 0, 0.001);
            const auto zh = heightAt(s);
            if (zh.first < zh.second - 1e-6) inside = true;
        }
        check(s.pitch > kPi / 2 && !inside, "camera 094/0998: dragging down through the disc crosses cleanly to below it without resting inside");
        Settings t = settingsDefaults(); applyPreset(t, kFeedingKey); setDistance(t, 30); t.pitch = 80 * kPi / 180;
        turn(t, 0, 40 * kPi / 180);                                   // one jump through the plane
        check(t.pitch > kPi / 2 && heightAt(t).first >= heightAt(t).second - 1e-6, "camera 094/0998: one large step through the plane lands cleanly below the disc");
        Settings u = settingsDefaults(); applyPreset(u, kFeedingKey); setDistance(u, 30); u.pitch = 100 * kPi / 180;
        turn(u, 0, -40 * kPi / 180);                                  // from below, upwards
        check(u.pitch < kPi / 2 && heightAt(u).first >= heightAt(u).second - 1e-6, "camera 094/0998: dragging up from below crosses cleanly above the disc");
        // cameraAtDisc still reports when keepOutsideDisc places the camera on the surface
        Settings at = settingsDefaults(); applyPreset(at, kFeedingKey); setDistance(at, 30); at.pitch = kPi / 2 - 0.001;
        keepOutsideDisc(at);
        check(cameraAtDisc(at), "camera 094/0998: cameraAtDisc reports when the camera sits on the disc's surface limit");
    }
    {   // a typed or saved pitch inside the thickness goes out to the surface on its own side
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey);
        std::map<std::string, std::string> m; saveSettings(s, m);
        m["dist"] = "57.5"; m["pitch"] = "1.5742";                    // 0.2 degrees below the plane: z = -0.20, h(57.5) = 0.66 (the ROADMAP's example)
        const Settings t = loadSettings(m);
        const auto zh = heightAt(t);
        check(t.pitch > kPi / 2 && std::fabs(zh.first - zh.second) < 1e-6, "camera 094: a typed pitch inside the thickness is moved out to the surface (below)");
        m["pitch"] = "1.5674";                                        // 0.2 degrees above
        const Settings v = loadSettings(m);
        check(v.pitch < kPi / 2 && std::fabs(heightAt(v).first - heightAt(v).second) < 1e-6, "camera 094: and above the plane, above");
        m["pitch"] = "1.4";                                           // far from the disc: unchanged
        check(loadSettings(m).pitch == 1.4, "camera 094: a pitch outside the thickness is kept as typed");
    }
    {   // the wheel: at the plane beyond the outer edge, moving in onto the disc lifts the camera out to the surface
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setOuter(s, 30); setDistance(s, 60); s.pitch = kPi / 2;
        check(!keepOutsideDisc(s) && s.pitch == kPi / 2, "camera 094: beyond the outer edge the camera may stand in the plane");
        setDistance(s, 25);
        check(heightAt(s).first >= heightAt(s).second - 1e-9, "camera 094: moved in over the disc, the camera is lifted out of its thickness");
    }
    {   // beyond the outer edge and inside the inner edge the camera still crosses the plane
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setOuter(s, 30); setDistance(s, 60); s.pitch = 80 * kPi / 180;
        for (int i = 0; i < 400; i++) turn(s, 0, 0.001);
        check(s.pitch > kPi / 2 + 0.1, "camera 094: beyond the disc's outer edge the camera crosses the plane");
        Settings t = settingsDefaults(); applyPreset(t, kFeedingKey); setDistance(t, 4); t.pitch = 80 * kPi / 180;
        for (int i = 0; i < 400; i++) turn(t, 0, 0.001);
        check(t.pitch > kPi / 2 + 0.1, "camera 094: inside the disc's inner edge (6 GM/c^2) the camera crosses the plane");
        Settings u = settingsDefaults(); setDistance(u, 30); u.pitch = 80 * kPi / 180;   // Sagittarius A*: no disc
        for (int i = 0; i < 400; i++) turn(u, 0, 0.001);
        check(u.pitch > kPi / 2 + 0.1, "camera 094: with no disc the camera crosses the plane");
    }
    {   // a spinning hole: the thickness with its spin term; 0.99.8: crosses cleanly to underside while never resting inside the calculated thickness
        Settings s = settingsDefaults(); applyPreset(s, kFeedingKey); setSpin(s, 0.9); setDistance(s, 20); s.pitch = 80 * kPi / 180;
        bool inside = false;
        for (int i = 0; i < 400; i++) { turn(s, 0, 0.001); const auto h = heightAt(s); if (h.first < h.second - 1e-6) inside = true; }
        check(s.pitch > kPi / 2 && !inside, "camera 094: at spin 0.9 the camera crosses cleanly without resting inside the calculated thickness");
    }
}

// 0.99.1: the Kerr principal null rays and the grazing thick disc's moving gas. Each part failed on 0.99.0.
// 1. B = 0 (eta = -(lambda - a)^2, lambda < a): then (1 - u) Theta(u) = -a^2 (u - u0)^2 with u0 = (a - lambda) / a (GLa (18), derived here from A = 2 a (a - lambda)),
//    so the polar motion has a double root and theta stays at theta_c = arccos(u0^(1/2)): the principal null rays, lambda = a sin^2 theta_c,
//    eta = -a^2 cos^4 theta_c. R(r) = (r^2 + a^2 - a lambda)^2 (B = 0). The camera's two such rays (into the hole and out to the sky) are found by
//    bisection on lambda along its rows chi = +-pi/2 (p_theta = 0 there). closedStateAt at three Mino times against mino.h's own equations (minoRhs, u'' and
//    mu'' in s) followed by fourth-order Runge-Kutta, with the far time dt/ds of gas.h KerrBLt ((r^2 + a^2) P / Delta + a (lambda - a sin^2 theta), times
//    rho^2 for the Mino time). The same steps on an ordinary ray first (the reference's own check). 0.99.0: no finite state (the polar root
//    (A^2 + 4 a^2 eta)^(1/2) of 0 or below rounding, and case (4)'s Q = a2 / g0 with g0 = 0).
// 2. Grazing rays of the thick disc at spin (spin 0.99, 20 M, 5 degrees above the plane, as toneCompare's thick99): some meet the disc's surface at R in
//    [r_in, r_out] while their plane crossing lies outside the radii the sky shader times (0.8 r_in, 1.25 r_out; blackhole_view.cpp, sky_card.cpp).
//    kKerrSkyFS (0.99.0) chose the timed crossings by the plane's radius, so these kept the still disc's light. The rule is now kerr_closed.h
//    gasTimedRadius (the surface hit's R where there is one), the shader's since 0.99.1; checked on the card by check_blackhole.py sky (PLBHSKYGRAZE).
//    Here: such rays exist, the rule keeps them, and their phi and t at the surface hit are finite and closedStateAt's.
static void testKerrFixes0991() {
    {   // 1
        // the reference: (u, du/ds, mu, dmu/ds, phi, t) in s by RK4 (mino.h: du/ds = u^2 Delta p_r, dmu/ds = sin theta p_theta at the launch)
        const auto refAt = [](double a, const Camera& cam, const Vec3& look, double tau, double* y, int n) {
            const KerrBL ch(a);
            Ray ray;
            if (!ch.launch(cam, look, ray)) return false;
            const double rc = ray.y[0], th = ray.y[1], b = ray.c[0], q = ray.c[1], u0 = 1 / rc, D = rc * rc - 2 * rc + a * a;
            y[0] = u0; y[1] = u0 * u0 * D * ray.y[3]; y[2] = std::cos(th); y[3] = std::sin(th) * ray.y[4]; y[4] = cam.phi; y[5] = 0;
            const auto f = [&](const double* s, double* d) {
                minoRhs(a, b, q, s, d);
                const double r = 1 / s[0], m2 = s[2] * s[2], Dl = r * r - 2 * r + a * a, P = r * r + a * a - a * b;
                d[5] = (r * r + a * a) * P / Dl + a * (b - a * (1 - m2));
            };
            const double hs = tau / n;
            for (int i = 0; i < n; i++) {
                double k1[6], k2[6], k3[6], k4[6], t[6];
                f(y, k1);
                for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k1[j];
                f(t, k2);
                for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k2[j];
                f(t, k3);
                for (int j = 0; j < 6; j++) t[j] = y[j] + hs * k3[j];
                f(t, k4);
                for (int j = 0; j < 6; j++) y[j] += hs / 6 * (k1[j] + 2 * k2[j] + 2 * k3[j] + k4[j]);
            }
            return true;
        };
        const auto diffOf = [&](double a, const Camera& cam, const Vec3& look, double tau, bool& fin) {
            ClosedState st;
            double y[6];
            fin = closedStateAt(a, cam, look, tau, st) && std::isfinite(st.r + st.mu + st.phi + st.t);
            if (!fin || !refAt(a, cam, look, tau, y, 20000)) return 1e9;
            return std::max({std::fabs(st.r * y[0] - 1), std::fabs(st.mu - y[2]), std::fabs(std::remainder(st.phi - y[4], 2 * kPi)), std::fabs(st.t - y[5]) / std::max(1.0, y[5])});
        };
        {   // the reference's own check: an ordinary ray (type A, case (2)) at spin 0.9 from 20 M
            const Camera cam{20, 1.2, 0};
            bool fin = false;
            double worst = 0;
            for (double tau : {0.01, 0.03, 0.05}) worst = std::max(worst, diffOf(0.9, cam, lookAt(0.6, 0.7), tau, fin));
            check(fin && worst < 1e-8, "0.99.1: the RK4 reference on mino.h's equations = closedStateAt on an ordinary ray (worst " + f(worst) + ")");
        }
        int rays = 0, bad = 0;
        double worst = 0, worstB = 0;
        for (const double a : {0.5, 0.9, 0.99})
            for (const double thc : {0.7, 1.2, 2.3})
                for (const double rc : {8.0, 20.0}) {
                    const Camera cam{rc, thc, 0};
                    const KerrBL ch(a);
                    const double target = a * std::sin(thc) * std::sin(thc);
                    double chi = kPi / 2;
                    {   Ray r1; ch.launch(cam, lookAt(kPi / 2, chi), r1); if (r1.c[0] < 0) chi = -kPi / 2; }
                    const auto lamAt = [&](double psi) { Ray rr; ch.launch(cam, lookAt(psi, chi), rr); return rr.c[0] - target; };
                    // the peak of lambda on the row, then a root on each side of it (into the hole, out to the sky)
                    double pk = kPi / 2, best = -1e300;
                    for (int k = 1; k < 2000; k++) { const double p = kPi * k / 2000, v = lamAt(p); if (v > best) { best = v; pk = p; } }
                    for (int side = 0; side < 2; side++) {
                        double lo = side == 0 ? 1e-9 : pk, hi = side == 0 ? pk : kPi - 1e-9;
                        const double slo = lamAt(lo);
                        if (slo * lamAt(hi) > 0) { bad++; continue; }
                        for (int it = 0; it < 200; it++) { const double mid = 0.5 * (lo + hi); if (lamAt(mid) * slo > 0) lo = mid; else hi = mid; }
                        const Vec3 look = lookAt(0.5 * (lo + hi), chi);
                        Ray rr;
                        ch.launch(cam, look, rr);
                        const double lam = rr.c[0], eta = rr.c[1];
                        worstB = std::max(worstB, std::fabs(eta + (lam - a) * (lam - a)));
                        // its Mino time to r+ + 0.5 (into the hole) or to 10 r_c (out): Int dr / (r^2 + c^2), c^2 = a^2 - a lambda (R = (r^2 + c^2)^2)
                        const double c = std::sqrt(a * a - a * lam), r1 = side == 0 ? horizon(a) + 0.5 : 10 * rc;
                        const double span = std::fabs(std::atan(r1 / c) - std::atan(rc / c)) / c;
                        for (double fr : {0.25, 0.5, 1.0}) {
                            bool fin = false;
                            const double d = diffOf(a, cam, look, fr * span, fin);
                            rays++;
                            worst = std::max(worst, d);
                            if (!(d < 1e-7)) bad++;
                        }
                    }
                }
        check(rays == 108 && bad == 0 && worstB < 1e-12, "0.99.1: principal null rays (B = 0, lambda < a): closedStateAt finite and = mino.h's equations (" + std::to_string(rays) +
              " points, " + std::to_string(bad) + " bad, worst " + f(worst) + ", |B / 2| at most " + f(worstB) + ")");
        // the exact case (no rounding in B): a = 0.5, lambda = 0.25, eta = -0.0625 (0.98.2's roots test), the radial integrals' g0 = 0 at Q = a2 / g0
        const double a = 0.5, lam = 0.25, eta = -0.0625;
        ClosedState st;
        const bool ok = closedStateOf(a, 10, std::acos(std::sqrt(0.5)), 0, lam, eta, 0, -1, 1, 0.05, st);   // (nu_r = -1: inward into its past)
        // and on it (lambda = a sin^2 theta_c: the a (lambda - a sin^2 theta) terms vanish, dtau = dr / (r^2 + c^2)) dt/dr = (r^2 + a^2) / Delta: t is the
        // difference of the tortoise coordinate r* = r + (2 r+ / (r+ - r-)) ln(r - r+) - (2 r- / (r+ - r-)) ln(r - r-) (M = 1); |dphi/dr| = a / Delta:
        // |phi| = (a / (r+ - r-)) |[ln((r - r+) / (r - r-))]| between the two radii
        const double c = std::sqrt(0.125), rWant = c * std::tan(std::atan(10 / c) - c * 0.05), rp = horizon(a), rm = 2 - rp;
        const auto rStar = [&](double r) { return r + 2 * rp / (rp - rm) * std::log(r - rp) - 2 * rm / (rp - rm) * std::log(r - rm); };
        const auto lnq = [&](double r) { return std::log((r - rp) / (r - rm)); };
        const double tWant = rStar(10) - rStar(rWant), phWant = a / (rp - rm) * std::fabs(lnq(10) - lnq(rWant));
        check(ok && std::fabs(st.r / rWant - 1) < 1e-13 && std::fabs(st.t / tWant - 1) < 1e-12 && std::fabs(std::fabs(st.phi) / phWant - 1) < 1e-12,
              "0.99.1: B = 0 exactly: closedStateOf finite, r = c tan(atan(r_c / c) - c tau), t the tortoise coordinate's difference, |phi| (r " + f(st.r) + " / " + f(rWant) +
              ", t " + f(st.t) + " / " + f(tWant) + ", phi " + f(st.phi) + " / " + f(phWant) + ")");
    }
    {   // 2
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop); setDistance(s, 20);
        s.pitch = 85 * kPi / 180;
        DiscGeom g;
        g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const Camera cam{s.dist, s.pitch, 0};
        const double lo = 0.8 * g.rIn, hi = 1.25 * g.rOut;
        int graze = 0, kept = 0, bad = 0;
        for (int i = 0; i < 400; i++)
            for (int j = 0; j < 24; j++) {
                const Vec3 look = lookAt(0.02 + 1.2 * i / 400.0, 2 * kPi * j / 24.0);
                const ClosedEnd e = traceClosed(s.spin, cam, look, kClosedCross, true, &g);
                for (int k = 0; k < e.nCross && k < kSurfaceOrders; k++) {
                    if (!(e.uS[k] > 0)) continue;
                    const double R = 1 / e.uS[k], rx = 1 / e.u[k];
                    if (!(R >= g.rIn && R <= g.rOut) || (rx >= lo && rx <= hi)) continue;
                    graze++;
                    const double tr = gasTimedRadius(e, k);
                    if (tr >= lo && tr <= hi) kept++;
                    ClosedState st;
                    if (!closedStateAt(s.spin, cam, look, e.tauS[k], st) || !std::isfinite(e.phi[k] + e.t[k]) ||
                        std::fabs(std::remainder(e.phi[k] - st.phi, 2 * kPi)) > 1e-9 || std::fabs(e.t[k] - st.t) > 1e-9 * std::max(1.0, st.t)) bad++;
                }
            }
        check(graze > 0 && kept == graze && bad == 0, "0.99.1: grazing rays meet the thick disc's surface inside it with their plane crossing outside the timed radii (" +
              std::to_string(graze) + "); timed by the surface hit (" + std::to_string(kept) + "), phi and t there finite and closedStateAt's (" + std::to_string(bad) + " not)");
    }
}

static void testBlackHole0998() {
    // 1. 360-degree camera over both poles: dragging vertically completes a full 2 pi loop smoothly with no 180-degree jump, no NaN, and BL theta in (0, pi).
    {
        Settings s = settingsDefaults();
        s.disc = false;
        setSpin(s, 0.9);
        const double pStart = s.pitch;
        auto camDir = [](const Settings& t) {
            const double sa = std::sin(t.yaw), ca = std::cos(t.yaw), sb = std::sin(t.pitch), cb = std::cos(t.pitch);
            return Vec3{sa * sb, ca * sb, cb};
        };
        const Vec3 startDir = camDir(s);
        Vec3 prev = startDir;
        bool sawNorth = false, sawSouth = false, sawUpside = false, smooth = true, finite = true;
        constexpr int N = 360;
        const double step = 2 * kPi / N;
        for (int i = 0; i < N; i++) {
            turn(s, 0, step);
            const Vec3 cur = camDir(s);
            if (!std::isfinite(cur.x) || !std::isfinite(cur.y) || !std::isfinite(cur.z)) finite = false;
            const double c = dot(prev, cur);
            if (c < std::cos(3 * step)) smooth = false;
            if (cur.z > 0.99) sawNorth = true;
            if (cur.z < -0.99) sawSouth = true;
            if (std::sin(s.pitch) < -0.1) sawUpside = true;
            // Boyer-Lindquist theta strictly in (0, pi)
            const double th = std::acos(std::clamp(std::cos(s.pitch), -1.0, 1.0));
            if (!(th > 0 && th < kPi)) finite = false;
            prev = cur;
        }
        const double endDot = dot(startDir, camDir(s));
        std::printf("camera 0998 poles: smooth=%d finite=%d north=%d south=%d upside=%d endDot=%.6f pStart=%.4f pEnd=%.4f\n",
                    smooth ? 1 : 0, finite ? 1 : 0, sawNorth ? 1 : 0, sawSouth ? 1 : 0, sawUpside ? 1 : 0, endDot, pStart, s.pitch);
        check(smooth && finite && sawNorth && sawSouth && sawUpside && endDot > 0.999,
              "camera 0998: 360-degree vertical orbit passes smoothly over both poles and returns to start");
    }
    // 2. 360-degree camera crossing the thick disc at dist = 15, 50, 500 GM/c^2 (outer = 2000, spin = 0.99)
    for (double d : {15.0, 50.0, 500.0}) {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop);
        setOuter(s, kOuterDefault);
        setDistance(s, d);
        s.pitch = 70 * kPi / 180;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        bool inside = false;
        for (int i = 0; i < 60; i++) {
            turn(s, 0, 0.02);
            const double z = std::fabs(s.dist * std::cos(s.pitch)), R = std::fabs(s.dist * std::sin(s.pitch));
            if (R >= discInner(s.spin) && R <= s.outer && z < P.height(R) - 1e-6) inside = true;
        }
        const bool crossedDown = std::cos(s.pitch) < -0.1;
        for (int i = 0; i < 60; i++) {
            turn(s, 0, -0.02);
            const double z = std::fabs(s.dist * std::cos(s.pitch)), R = std::fabs(s.dist * std::sin(s.pitch));
            if (R >= discInner(s.spin) && R <= s.outer && z < P.height(R) - 1e-6) inside = true;
        }
        const bool crossedUp = std::cos(s.pitch) > 0.1;
        std::printf("camera 0998 disc dist=%g: crossedDown=%d crossedUp=%d inside=%d\n", d, crossedDown ? 1 : 0, crossedUp ? 1 : 0, inside ? 1 : 0);
        check(crossedDown && crossedUp && !inside, "camera 0998: dist " + f(d) + " M crosses thick disc cleanly to underside and back without resting inside gas");
    }
    // 3. Outer-rim opacity at spin 0.99, 30 % Eddington edge-on: check that rays hitting the outer rim wall (R = rOut, |z| <= h(rOut)) are NOT missed by traceClosed
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop); setFeed(s, kThinMax); setMass(s, 1e11); setOuter(s, 50); setDistance(s, 100); setFov(s, 30);
        s.pitch = 88.5 * kPi / 180;
        DiscGeom g; g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const int W = 480, H = 300;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        const Camera cam{s.dist, s.pitch, 0};
        long rimHits = 0, rimMiss = 0, rimBleed = 0;
        for (int j = H / 2; j < H; j += 2)
            for (int i = W / 4; i < 3 * W / 4; i += 4) {
                const double dx = i + 0.5 - v.cx, dy = v.cy - (j + 0.5), d = std::hypot(dx, dy), th = d / v.K;
                if (!(th > 0 && th <= kPi)) continue;
                double chi = std::atan2(-dx / d, dy / d); if (chi < 0) chi += 2 * kPi;
                const Vec3 look = lookAt(th, chi);
                const ClosedEnd e = traceClosed(s.spin, cam, look, kClosedCross, false, &g);
                if (e.nCross > 0 && e.uS[0] > 0) {
                    const double R0 = 1 / e.uS[0];
                    if (R0 > g.rOut - 5.0) {
                        rimHits++;
                        if (R0 > g.rOut) rimMiss++;
                    }
                }
                if (e.nCross > 1 && e.uS[0] > 0 && 1 / e.uS[0] > g.rOut && e.uS[1] > 0 && 1 / e.uS[1] >= g.rIn && 1 / e.uS[1] <= g.rOut) rimBleed++;
            }
        std::printf("rim 0998: spin 0.99 30%% edge-on: rimHits=%ld rimMiss(R0>rOut)=%ld rimBleed=%ld\n", rimHits, rimMiss, rimBleed);
        check(rimHits > 20 && rimMiss == 0 && rimBleed == 0, "rim 0998: outer rim wall hits stay <= rOut with zero bleed-through (" + f(rimHits) + " hits, " + f(rimMiss) + " miss, " + f(rimBleed) + " bleed)");
    }
    // 4. Vertical shadow-edge seam at spin 0.99, 3.4 % Eddington, close up just above the disc: dense horizontal scan across the prograde critical curve
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop); setFeed(s, 0.034); setDistance(s, 12); setFov(s, 60);
        s.pitch = 86 * kPi / 180;
        DiscGeom g; g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const int W = 640, H = 400;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        const Camera cam{s.dist, s.pitch, 0};
        long lost = 0, discPts = 0, badTime = 0;
        for (int j = H / 2 + 10; j < H - 20; j += 10)
            for (int i = W / 4; i < 3 * W / 4; i++) {
                const double dx = i + 0.5 - v.cx, dy = v.cy - (j + 0.5), d = std::hypot(dx, dy), th = d / v.K;
                if (!(th > 0 && th <= kPi)) continue;
                double chi = std::atan2(-dx / d, dy / d); if (chi < 0) chi += 2 * kPi;
                const ClosedEnd e = traceClosed(s.spin, cam, lookAt(th, chi), kClosedCross, true, &g);
                if (e.kind == RayEnd::Lost) { lost++; continue; }
                for (int k = 0; k < e.nCross; k++) {
                    const double R = k < kSurfaceOrders && e.uS[k] > 0 ? 1 / e.uS[k] : 1 / e.u[k];
                    if (R >= g.rIn && R <= g.rOut) {
                        discPts++;
                        if (!std::isfinite(e.phi[k]) || !std::isfinite(e.t[k])) badTime++;
                        break;
                    }
                }
            }
        std::printf("seam 0998: spin 0.99 3.4%% close-up scan: discPts=%ld lost=%ld badTime=%ld\n", discPts, lost, badTime);
        check(discPts > 1000 && lost == 0 && badTime == 0, "seam 0998: no lost rays or NaN times across the vertical shadow-edge column on the front disc");
    }
    // 5. Measure top-down glare veil at spin 0.99, 3.4 % Eddington (diagnostic for REPORT.md)
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop); setFeed(s, 0.034); setDistance(s, 50); setFov(s, 45);
        s.pitch = 0.05;
        const int W = 320, H = 200;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        DiscGeom g; g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const Camera cam{s.dist, s.pitch, 0};
        std::vector<double> ys;
        std::vector<std::array<double, 3>> raw(W * H, {0, 0, 0});
        double ymax = 0;
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                const double dx = i + 0.5 - v.cx, dy = v.cy - (j + 0.5), d = std::hypot(dx, dy), th = d / v.K;
                if (!(th > 0 && th <= kPi)) continue;
                double chi = std::atan2(-dx / d, dy / d); if (chi < 0) chi += 2 * kPi;
                const ClosedEnd e = traceClosed(s.spin, cam, lookAt(th, chi), kClosedCross, false, &g);
                for (int k = 0; k < e.nCross; k++) {
                    const double R = k < kSurfaceOrders && e.uS[k] > 0 ? 1 / e.uS[k] : 1 / e.u[k];
                    if (!(R >= g.rIn && R <= g.rOut)) continue;
                    DiscPixel q;
                    const double gg = discShiftKerr(R, e.b, s.spin);
                    discLightSeen(s, R, gg, e.b, emissionCos(gg, e.q, R), q);
                    raw[j * W + i] = q.rgb;
                    const double Y = 0.2126 * q.rgb[0] + 0.7152 * q.rgb[1] + 0.0722 * q.rgb[2];
                    if (Y > 0) { ys.push_back(Y); ymax = std::max(ymax, Y); }
                    break;
                }
            }
        const double lavg = logAverage(ys, kToneDelta * ymax), kScale = kToneKey / lavg, lw = kScale * ymax;
        const GlareGrid G = glareGrid(W, H, v.cx, v.cy, v.K);
        std::vector<float> src(3 * G.nx * G.ny, 0.f), veil;
        for (int bj = 0; bj < G.ny; bj++)
            for (int bi = 0; bi < G.nx; bi++) {
                double sum[3] = {0, 0, 0}; int cnt = 0;
                for (int y = bj * G.b; y < std::min(H, (bj + 1) * G.b); y++)
                    for (int x = bi * G.b; x < std::min(W, (bi + 1) * G.b); x++) {
                        for (int c = 0; c < 3; c++) sum[c] += raw[y * W + x][c] * kScale;
                        cnt++;
                    }
                if (cnt > 0) for (int c = 0; c < 3; c++) src[3 * (bj * G.nx + bi) + c] = float(sum[c] / cnt);
            }
        glareVeil(G, src, veil);
        const int ci = G.nx / 2, cj = G.ny / 2;
        const double vMid = 0.2126 * veil[3 * (cj * G.nx + ci)] + 0.7152 * veil[3 * (cj * G.nx + ci) + 1] + 0.0722 * veil[3 * (cj * G.nx + ci) + 2];
        const double vCor = 0.2126 * veil[0] + 0.7152 * veil[1] + 0.0722 * veil[2];
        const auto tMid = toneRGB({veil[3 * (cj * G.nx + ci)], veil[3 * (cj * G.nx + ci) + 1], veil[3 * (cj * G.nx + ci) + 2]}, ToneExposure{kScale, lw, true});
        std::printf("glare 0998 top-down spin 0.99 3.4%%: peakL=%.2f lw=%.2f veilMid=%.4f veilCorner=%.4f toneMid=(%.3f,%.3f,%.3f)\n",
                    lw, lw, vMid, vCor, tMid[0], tMid[1], tMid[2]);
    }
}

// 0.99.9: the owner's 0.99.8 views (spin 0.99, 3.4 % of the Eddington limit, 100 billion Suns, moving gas on). Each part failed on 0.99.8 where said.
// 1. Pi(n; phi | m) for n just above 1, given with nc = 1 - n exactly (elliptic.h ellPiangNc): the difference between two amplitudes past pi/2 (no pole
//    between them) against the integral itself by Simpson's rule (4000 steps), the integrand written 1 / ((nc + n cos^2) (1 - m sin^2)^(1/2)) so that
//    n's rounding does not enter. Failed on 0.99.8 (ellPiang took n - 1 from n: NaN where n rounds to 1).
// 2. The dotted loop: in case (3) the substitution's alpha of r+, (B q2 + A q1) / (B q2 - A q1) (GLa (B70)), passes infinity on a curve across the front disc
//    below the shadow's prograde edge. On the column of 0.99.8's dots (toneCompare's 640 x 400 view, pixel x 382) the ray with alpha = infinity is found by
//    bisection, and its time from the first crossing (traceClosed, timed) must be finite and lie on the straight line through its neighbours 1e-4 px away
//    (the time is smooth there: the ray's path does not reach r+). Failed on 0.99.8 (NaN; the card left these pixels untimed: the still disc's light).
// 3. The streaks across the epoch (gas.h kGasEpochM): the field at T = 64 -+ 1e-3 changes no more than between 64 - 3e-3 and 64 - 1e-3 (times 3, plus
//    1e-9), for radii 1.5 to 300 M and light travel times 0 to 800 M; and the card's clock numbers (gasCard: E / T_life = K + f, tau = T - E) give the
//    same phase v + K on both sides of the epoch, within single precision. (Passed on 0.99.8: no jump at the epoch; the owner's jumps were the glare's veil.)
static void testBlackHole0999() {
    {   // 1
        double worst = 0;
        bool finite = true;
        for (double kc2 : {0.7, 0.05, 1e-3})
            for (double nc : {-1e-6, -1e-9, -1e-12, -1e-20, -1e-30})
                for (const std::array<double, 2>& ph : {std::array<double, 2>{1.9, 2.9}, std::array<double, 2>{-2.9, -1.7}, std::array<double, 2>{2.2, 3.1}}) {
                    const double n = 1 - nc, m = 1 - kc2;
                    const double p1 = ellPiangNc(n, nc, std::sin(ph[1]), std::cos(ph[1]), kc2), p0 = ellPiangNc(n, nc, std::sin(ph[0]), std::cos(ph[0]), kc2);
                    const int N = 4000;
                    const double h = (ph[1] - ph[0]) / N;
                    double sum = 0;
                    for (int i = 0; i <= N; i++) {
                        const double th = ph[0] + i * h, sn = std::sin(th), cs = std::cos(th);
                        const double fv = 1 / ((nc + n * cs * cs) * std::sqrt(1 - m * sn * sn));
                        sum += (i == 0 || i == N ? 1 : (i % 2 ? 4 : 2)) * fv;
                    }
                    const double want = sum * h / 3, got = p1 - p0;
                    finite = finite && std::isfinite(got);
                    worst = std::max(worst, std::isfinite(got) ? std::fabs(got - want) / std::fabs(want) : 1.0);
                }
        check(finite && worst < 1e-9, "0.99.9: Pi(n; phi | m) for n - 1 from 1e-6 down to 1e-30 (nc exact), past pi/2, against Simpson's rule: worst " + f(worst) + " (limit 1e-9)");
    }
    {   // 2
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop); setDistance(s, 12); setFov(s, 60);
        setFeed(s, 0.034); setMass(s, 1e11);
        s.pitch = camDiscPitch(s, 12, 1);
        const int W = 640, H = 400;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        DiscGeom g;
        g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const double a = s.spin, rp = horizon(a);
        const Camera cam{s.dist, camTheta(s.pitch), 0};
        const auto lookAtY = [&](double jy) {                           // (toneCompare's pixel x 382 at row jy from the bottom: Y = H - 1 - jy + 0.5)
            const double X = 382.5, Y = H - 1 - jy + 0.5, dx = X - v.cx, dy = v.cy - Y, d = std::hypot(dx, dy);
            double chi = std::atan2(-dx / d, dy / d);
            if (chi < 0) chi += 2 * kPi;
            return lookAt(d / v.K, chi);
        };
        const auto den = [&](double jy) {                               // B q2 - A q1 of r+ (case (3)); NaN elsewhere
            const ClosedEnd e = traceClosed(a, cam, lookAtY(jy), 0);
            const ClosedRadial c = closedRoots(a, e.b, e.q);
            if (c.sub != 3) return std::numeric_limits<double>::quiet_NaN();
            const double b1 = c.r3, a1 = std::fabs(c.im3), AA = std::hypot(b1 - c.r2, a1), BB = std::hypot(b1 - c.r1, a1);
            return BB * (rp - c.r2) - AA * (rp - c.r1);
        };
        double lo = 229, hi = 240, dlo = den(lo), dhi = den(hi);
        const bool bracket = dlo * dhi < 0;
        for (int it = 0; it < 200 && bracket; it++) { const double mid = 0.5 * (lo + hi), dm = den(mid); if (dm * dlo > 0) { lo = mid; dlo = dm; } else hi = mid; }
        const double jy = 0.5 * (lo + hi);
        const auto tAt = [&](double y) { const ClosedEnd e = traceClosed(a, cam, lookAtY(y), kClosedCross, true, &g); return e.nCross > 0 ? e.t[0] : std::numeric_limits<double>::quiet_NaN(); };
        const double t0 = tAt(jy), tm = tAt(jy - 1e-4), tq = tAt(jy + 1e-4), line = 0.5 * (tm + tq);
        check(bracket && std::isfinite(t0) && std::fabs(t0 - line) < 1e-7 * std::fabs(line) && t0 > 0,
              "0.99.9: the moving gas's time on the ray where alpha of r+ is infinite (the dotted loop, row " + f(jy) + ", B q2 - A q1 = " + f(den(jy)) + "): " + f(t0) +
              " M, on the line through its neighbours " + f(line) + " M (limit 1e-7)");
    }
    {   // 3
        const StreakField& sf = streakField();
        double worst = 0;
        for (double R : {1.5, 2.0, 6.0, 11.0, 30.0, 300.0})
            for (double tl : {0.0, 1.3, 40.0, 800.0})
                for (double E : {64.0, 128.0, 6400.0}) {
                    const auto S = [&](double T) { return sf.factor(R, 0.7, T - tl, 0.99); };
                    const double across = std::fabs(S(E + 1e-3) - S(E - 1e-3)), before = std::fabs(S(E - 1e-3) - S(E - 3e-3));
                    worst = std::max(worst, across / (3 * before + 1e-9));
                }
        check(worst <= 1, "0.99.9: the streaks change across the epoch no more than just before it (worst ratio " + f(worst) + ", limit 1)");
        double worstV = 0;
        for (int k = 0; k < kStreakBins; k++)
            for (double E : {64.0, 128.0, 1e6}) {
                GasCard g0, g1;
                gasCard(true, 0.99, nullptr, E - 1e-3, g0); gasCard(true, 0.99, nullptr, E + 1e-3, g1);
                const double life = streakLife(k, 0.99);
                for (double tt : {0.0, 40.0, 800.0}) {                   // (the shader's v = f + te / T_life with te = tau - t (float), plus K)
                    const auto ph = [&](const GasCard& gc) {
                        const float te = gc.tau - static_cast<float>(tt), vv = gc.B[4 * k] + te / static_cast<float>(life);
                        const double K = 65536.0 * gc.B[4 * k + 1] + gc.B[4 * k + 2];
                        return K + vv;
                    };
                    worstV = std::max(worstV, std::fabs(ph(g1) - ph(g0) - 2e-3 / life));
                }
            }
        check(worstV < 2e-5, "0.99.9: the card's streak phase is continuous across the epoch (worst " + f(worstV) + " of a lifetime, limit 2e-5)");
    }
}

static void testEquationsPaper0101() {
    // 0.101.1 (Option B, DECISIONS.md 1 Dec 2026; blackhole/equations_paper.h): the skin's numbers and the CPU twins of its shader functions. The atlas
    // itself (fonts) is checked by tests/test_eqpaper.cpp. Written before the code; 0.101.0 had none of these functions.
    // 1. the paper is #F5F0E6 decoded by IEC 61966-2-1 (its own formula here), and the grain moves it by at most 1.5 %
    const auto dec = [](double e) { return e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4); };
    const auto enc = [](double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; };
    double pl[3];
    paperLinear(pl);
    check(std::fabs(pl[0] - dec(245 / 255.0)) < 1e-12 && std::fabs(pl[1] - dec(240 / 255.0)) < 1e-12 && std::fabs(pl[2] - dec(230 / 255.0)) < 1e-12, "eqpaper: the paper is #F5F0E6");
    double p0[3], p1[3], pm[3];
    paperAt(0, p0); paperAt(255, p1); paperAt(128, pm);
    check(std::fabs(p0[0] / pl[0] - 0.985) < 1e-5 && std::fabs(p1[0] / pl[0] - 1.015) < 1e-5 && std::lround(255 * enc(pm[0])) == 245 && std::lround(255 * enc(pm[1])) == 240 && std::lround(255 * enc(pm[2])) == 230,
          "eqpaper: the grain is within 1.5 % and the middle grain gives #F5F0E6 again");
    // 2. the motion: Omega_i is BPT (2.16) (disc.h orbitOmega); Omega_H is J15's omega at r+ (kerr.h kerrMetric, its own formula); r+ is kerr.h horizon
    bool om = true;
    for (double a : {0.0, 0.3, 0.9, 0.99, 1.0})
        for (double r : {1.5, 3.0, 6.0, 30.0}) om = om && std::fabs(keplerOmega(r, a) - orbitOmega(r, a)) <= 1e-14 * orbitOmega(r, a);
    check(om, "eqpaper: ring Omega = BPT (2.16) (disc.h orbitOmega)");
    bool oh = true;
    for (double a : {0.1, 0.5, 0.9, 0.99}) {
        const double rp = horizon(a), w = kerrMetric(a, rp, kPi / 2).omega, w2 = kerrMetric(a, rp, 0.3).omega;
        oh = oh && std::fabs(horizonRadius(a) - rp) < 1e-13 && std::fabs(horizonOmega(a) - w) < 1e-12 && std::fabs(horizonOmega(a) - w2) < 1e-12;
    }
    check(oh && horizonOmega(0) == 0 && std::fabs(horizonOmega(1) - 0.5) < 1e-15, "eqpaper: Omega_H = J15 omega at r+ at every theta; 0 at a = 0, 1/2 at a = 1");
    // 3. paperFrame: ring i's phase is Omega_i T mod 2 pi; inner rings turn faster; the horizon's phase is Omega_H T mod 2 pi
    const double rows[9] = {1, 0, 0, 0, 0, 1, 0, -1, 0};
    const PaperFrame f0 = paperFrame(0.9, 0.9, 0, 0, 0, 0.1, rows), f1 = paperFrame(0.9, 0.9, 37.5, 0, 0, 0.1, rows);
    bool ph = true;
    for (int i = 0; i < kPaperRings; i++) {
        const double want = std::fmod(keplerOmega(std::exp((i + 0.5) * kPaperRingLn), 0.9) * 37.5, 2 * kPi);
        ph = ph && f0.R[i] == 0 && std::fabs(f1.R[i] - want) < 2e-6;
    }
    check(ph && std::fabs(f1.A[0] - std::fmod(horizonOmega(0.9) * 37.5, 2 * kPi)) < 2e-6, "eqpaper: ring and horizon phases are Omega T mod 2 pi");
    check(paperRingOf(1.0) == 0 && paperRingOf(std::exp(0.41)) == 1 && paperRingOf(1e9) == kPaperRings - 1 && std::fabs(paperRingRadius(0) - std::exp(0.2)) < 1e-14, "eqpaper: rings every 0.4 in ln r");
    // 4. 0.101.2: un-mirrored disc UV: u against phi and v = 1 - ln r / 6 so front-of-disc equations read left-to-right (decreasing phi -> increasing u)
    // and right-side-up (increasing r -> decreasing v, tops toward outer front edge), while orbiting prograde (dT adds +Omega_i dT / 2 pi; t subtracts Omega_i t / 2 pi)
    double ua, va, ub, vb, uc, vc, uLeft, vIn, uRight, vOut;
    paperDiscUV(f0, 6.5, 1.0, -1, ua, va);
    paperDiscUV(f1, 6.5, 1.0, -1, ub, vb);
    paperDiscUV(f1, 6.5, 1.0, 10, uc, vc);
    paperDiscUV(f0, 6.5, 1.2, -1, uLeft, vIn);
    paperDiscUV(f0, 10.0, 0.8, -1, uRight, vOut);
    const int ring = paperRingOf(6.5);
    const double wr = keplerOmega(paperRingRadius(ring), 0.9);
    const auto dwrap = [](double d) { return d - std::floor(d + 0.5); };
    check(va == vb && std::fabs(va - (1.0 - std::log(6.5) / kPaperLnSpan)) < 1e-15 && std::fabs(dwrap(ub - ua - wr * 37.5 / (2 * kPi))) < 1e-6 && std::fabs((uc - ub) + wr * 10 / (2 * kPi)) < 1e-8 &&
          uRight > uLeft && vOut < vIn,   // (the frame holds the spin in float, as the GPU gets it)
          "eqpaper: the disc's ink reads left-to-right & right-side-up on the front, orbits prograde at Omega_i, and is read at emission time");
    // 4a. 0.110.0 (the 0.109.0 fix in ROADMAP): gas against the spin (disc spin -0.9 round a hole of spin 0.9). The rings turn with the gas's signed Omega,
    //     -1 / (r^(3/2) - 0.9) (BPT (2.16) mirrored: the prograde Omega of spin 0.9 with its sign flipped, as returning.cpp and disc.h take it), the opposite way
    //     to the prograde rings; the horizon still turns with the hole (Omega_H of 0.9); at disc spin = hole spin the frame is the one of 0.109.0; spin 0 is unchanged.
    {   const PaperFrame g0 = paperFrame(0.9, -0.9, 0, 0, 0, 0.1, rows), g1 = paperFrame(0.9, -0.9, 37.5, 0, 0, 0.1, rows);
        bool rp = true, opp = true;
        for (int i = 0; i < kPaperRings; i++) {
            const double ri = paperRingRadius(i), om = -1 / (ri * std::sqrt(ri) - 0.9);
            rp = rp && std::fabs(paperRingOmega(ri, -0.9) - om) <= 1e-14 * std::fabs(om) && std::fabs(paperRingOmega(ri, 0.9) - keplerOmega(ri, 0.9)) <= 1e-15 * keplerOmega(ri, 0.9);
            const double want = std::fmod(om * 37.5, 2 * kPi) + (std::fmod(om * 37.5, 2 * kPi) < 0 ? 2 * kPi : 0);
            rp = rp && g0.R[i] == 0 && std::fabs(std::remainder(g1.R[i] - want, 2 * kPi)) < 2e-6;
            opp = opp && paperRingOmega(ri, -0.9) < 0 && paperRingOmega(ri, 0.9) > 0;
        }
        double ga, gva, gb, gvb, gc, gvc;
        paperDiscUV(g0, 6.5, 1.0, -1, ga, gva);
        paperDiscUV(g1, 6.5, 1.0, -1, gb, gvb);
        paperDiscUV(g1, 6.5, 1.0, 10, gc, gvc);
        const double wg = paperRingOmega(paperRingRadius(paperRingOf(6.5)), -0.9);
        const auto dw = [](double d) { return d - std::floor(d + 0.5); };
        check(rp && opp, "eqpaper 0.110.0: retrograde rings turn at the gas's signed Omega -1 / (r^1.5 - 0.9), opposite to the prograde rings");
        check(std::fabs(dw(gb - ga - wg * 37.5 / (2 * kPi))) < 1e-6 && std::fabs(dw(ub - ua - wr * 37.5 / (2 * kPi))) < 1e-6 &&
              std::fabs((gc - gb) + wg * 10 / (2 * kPi)) < 1e-8 && (gc - gb) * (uc - ub) < 0,
              "eqpaper 0.110.0: the retrograde disc's ink moves against the prograde one's, in the far time and in the light's travel time");
        check(g1.A[0] == f1.A[0] && g1.A[1] == f1.A[1] && g1.A[3] == -0.9f && f1.A[3] == 0.9f, "eqpaper 0.110.0: the horizon turns with the hole's own spin whatever the gas does");
        const PaperFrame z0 = paperFrame(0, 0, 37.5, 0, 0, 0.1, rows);
        bool z = true;
        for (int i = 0; i < kPaperRings; i++) z = z && std::fabs(z0.R[i] - std::fmod(keplerOmega(paperRingRadius(i), 0) * 37.5, 2 * kPi)) < 2e-6;
        check(z && z0.A[0] == 0 && z0.A[3] == 0, "eqpaper 0.110.0: spin 0 unchanged (rings at 1 / r^1.5, horizon still)");
    }
    // 4b. the disc's ink fades into the paper where the writing is too small to read (the atlas's mip level 3 to 5: 8 to 32 texels a pixel), not a grey smear
    const double tx = 1.0 / kPaperW;
    check(paperInkFade(4 * tx, 0, 0, 4 * tx) == 1 && paperInkFade(8 * tx, 0, 0, tx) == 1 && std::fabs(paperInkFade(16 * tx, 0, 0, tx) - 0.5) < 1e-12 &&
          paperInkFade(32 * tx, 0, 0, tx) == 0 && paperInkFade(0, 0, 0, 64.0 / kPaperH) == 0, "eqpaper: the disc's ink fades out between 8 and 32 atlas texels a pixel");
    // 5. the horizon's sphere: its centre is the point facing the camera; the ink turns at Omega_H
    double hu0, hv0, hu1, hv1;
    paperHorizonUV(f0, 0, 0, 0, 0, 100, hu0, hv0);
    paperHorizonUV(f1, 0, 0, 0, 0, 100, hu1, hv1);
    check(std::fabs(hv0 - 0.5) < 1e-6 && std::fabs(dwrap(hu1 - hu0 - horizonOmega(0.9) * 37.5 / (2 * kPi))) < 1e-6, "eqpaper: the horizon's ink turns at Omega_H (the facing point on its equator)");
    double hu2, hv2;
    paperHorizonUV(f0, 0, 50, 0, 0, 100, hu2, hv2);
    // (v = acos(-w_z) / pi. With these rows w_z = n_y, so the point above the centre has v > 1/2. The sign was set by looking at the 2560 x 1369 shots
    // of 0.101.1 (upright letters at the lab's cameras). This check holds it)
    check(hv2 > 0.5 && paperHorizonFade(0, 0, 0, 0, 100) == 1 && paperHorizonFade(0, 99.9, 0, 0, 100) == 0 && paperHorizonFade(0, 150, 0, 0, 100) == 0,
          "eqpaper: the horizon atlas's top row (the letters' tops) toward the screen's top; its ink fades out at the sphere's limb");
    // 6. the picture: clean paper far from the hole; a pitch-black shadow; white ink in it; the disc opaque, its ink black where it is bright, faint where it is dim
    const auto lv = [&](const double c[3]) { int m = 0; for (int k = 0; k < 3; k++) m = std::max(m, static_cast<int>(std::lround(255 * enc(c[k])))); return m; };
    double o[3], o2[3];
    paperFinal(pm, 200, 1, 0, 0, 0, o);
    check(std::lround(255 * enc(o[0])) == 245 && std::lround(255 * enc(o[1])) == 240 && std::lround(255 * enc(o[2])) == 230, "eqpaper: the background is clean paper (no ink even where the horizon atlas has some)");
    paperFinal(pm, -20, 0, 0, 0, 0, o);
    check(lv(o) < 8, "eqpaper: the shadow is pitch black without ink");
    paperFinal(pm, -20, 1, 0, 0, 0, o);
    check(lv(o) > 200, "eqpaper: white ink in the shadow");
    paperFinal(pm, 0.5, 1, 0, 0, 0, o);
    check(lv(o) < 8, "eqpaper: a black ink rim on the shadow's edge with no white ink in it");
    paperFinal(pm, -20, 1, 1, 0, 0.2, o); paperFinal(pm, 200, 0, 1, 0, 0.2, o2);
    check(std::fabs(o[0] - o2[0]) < 1e-15 && lv(o) > 200, "eqpaper: the disc is opaque (the same over the shadow and the paper)");
    double bright[3], mid[3], dim[3];
    paperFinal(pm, 200, 0, 1, 1, 1, bright); paperFinal(pm, 200, 0, 1, 1, 0.45, mid); paperFinal(pm, 200, 0, 1, 1, 0.002, dim);
    check(lv(bright) < 20 && lv(mid) < 35 && lv(dim) > 180 && lv(dim) < 240,
          "eqpaper: solid deep black ink on bright (" + std::to_string(lv(bright)) + ") and mid-bright (" + std::to_string(lv(mid)) + ") disc, faint grey where dim (" + std::to_string(lv(dim)) + ")");

    // 3. Settings save/load round-trip and glare/trueSky disabled in Equations paper mode
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    s.eqPaper = true;
    s.glare = true;
    s.trueSky = true;
    check(!glareOn(s) && !trueSkyOn(s), "eqpaper: glare and trueSky are disabled in Equations paper mode");
    std::map<std::string, std::string> saved;
    saveSettings(s, saved);
    check(saved["sky"] == "equations", "eqpaper: saveSettings writes sky=equations");
    const Settings loaded = loadSettings(saved);
    check(loaded.eqPaper && loaded == s, "eqpaper: loadSettings round-trips sky=equations");
    saved["sky"] = "ours";
    const Settings loadedOurs = loadSettings(saved);
    check(!loadedOurs.eqPaper && loadedOurs.skyOurs, "eqpaper: sky=ours clears eqPaper");

    // 4. Regression check for moving-gas toggle bug at spin 0: BlackHoleView::Key includes gasMoving, gasClump, gasPattern, gasClumpR
    const std::string bhViewH = readSrc("blackhole/blackhole_view.h");
    check(bhViewH.find("gasMoving") != std::string::npos && bhViewH.find("gasClump") != std::string::npos &&
          bhViewH.find("gasPattern") != std::string::npos && bhViewH.find("gasClumpR") != std::string::npos,
          "0.101.0: BlackHoleView::Key includes moving-gas fields (fixes spin-0 toggle bug)");
}

// 0.101.4: Kerr geodesic and spin-0 math bugs:
//   Bug #13: vortical (eta < 0) meridian (lambda = 0) rays: Polar::poles used offset 0 (equatorial turning point) instead of pi/2 (pole, sin^2 Upsilon = 1),
//            causing a spurious pi azimuth flip on equatorial bounce and missing the real pi flip when crossing the spin axis.
//   Bug #14: off-equatorial eta = 0 separatrix (cos theta_c != 0, a > 0): Polar::init set flat = true (freezing theta at theta_c) instead of hyperbolic sech motion.
//   Bug #15: spin a = 0 in trappedB / fromHorizon / cardParams: 0 / 0 = NaN at r1 = r2 = 3.
static void testKerrFixes01014() {
    const auto angDiff = [](const Vec3& u, const Vec3& v) { return std::atan2(length(cross(u, v)), dot(u, v)); };
    // RK4 reference on mino.h equations for (u, du/ds, mu, dmu/ds, phi, t) from an explicit state (rc, th, camPhi, b, q, pr, pth)
    const auto rk4Mino = [](double a, double rc, double th, double camPhi, double b, double q, double pr, double pth, double tau, double* y, int n) {
        const double u0 = 1 / rc, D = rc * rc - 2 * rc + a * a;
        y[0] = u0; y[1] = u0 * u0 * D * pr; y[2] = std::cos(th); y[3] = std::sin(th) * pth; y[4] = camPhi; y[5] = 0;
        const auto f = [&](const double* s, double* d) {
            minoRhs(a, b, q, s, d);
            const double r = 1 / s[0], m2 = s[2] * s[2], Dl = r * r - 2 * r + a * a, P = r * r + a * a - a * b;
            d[5] = (r * r + a * a) * P / Dl + a * (b - a * (1 - m2));
        };
        const double hs = tau / n;
        for (int i = 0; i < n; i++) {
            double k1[6], k2[6], k3[6], k4[6], t[6];
            f(y, k1);
            for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k1[j];
            f(t, k2);
            for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k2[j];
            f(t, k3);
            for (int j = 0; j < 6; j++) t[j] = y[j] + hs * k3[j];
            f(t, k4);
            for (int j = 0; j < 6; j++) y[j] += hs / 6 * (k1[j] + 2 * k2[j] + 2 * k3[j] + k4[j]);
        }
    };

    // Bug #13: meridian vortical rays (lambda = 0, eta < 0) from an off-equatorial camera at spin a > 0
    {
        TraceOptions opt;
        opt.rtol = 1e-11;
        opt.atol = 1e-12;
        opt.maxCross = 0;
        int bounceN = 0, poleN = 0;
        double worstBounce = 0, worstPole = 0;
        for (const double a : {0.9, 0.99}) {
            const KerrBL ch(a);
            // Case A: bounces at the equatorial turning point (pth < 0, northern hemisphere, chi = 0 => lambda = 0) without crossing the pole.
            // Outward ray (psi near pi) with small |pth| so eta = pth^2 - a^2 cos^2(th) < 0; starts close to equatorial turning point so ps crosses 0 without reaching pi/2.
            const Camera camB{1.8, 0.35, 0.0};
            for (const double dpsi : {0.02, 0.04, 0.06}) {
                const Vec3 look = lookAt(kPi - dpsi, 0.0);
                const ClosedEnd c = traceClosed(a, camB, look, 0);
                if (c.kind == RayEnd::Sky && c.vortical && std::fabs(c.b) < 1e-14) {
                    const RayEnd m = trace(ch, camB, look, opt);
                    if (m.kind == RayEnd::Sky) {
                        bounceN++;
                        worstBounce = std::max(worstBounce, angDiff(c.dir, m.dir));
                    }
                }
            }
            // Case B: crosses the spin axis (pth > 0, northern hemisphere, chi = pi => lambda = 0); compare against KerrBL trace at chi = pi +- 1e-4
            const Camera camP{2.0, 0.12, 0.0};
            for (const double dpsi : {0.03, 0.05, 0.07}) {
                const double psi = kPi - dpsi;
                const Vec3 look{-std::cos(psi), -std::sin(psi), 0.0};
                const ClosedEnd c = traceClosed(a, camP, look, 0);
                if (c.kind == RayEnd::Sky && c.vortical && std::fabs(c.b) < 1e-14) {
                    const RayEnd mp = trace(ch, camP, lookAt(psi, kPi + 1e-4), opt);
                    const RayEnd mm = trace(ch, camP, lookAt(psi, kPi - 1e-4), opt);
                    if (mp.kind == RayEnd::Sky && mm.kind == RayEnd::Sky) {
                        const Vec3 sum = mp.dir + mm.dir;
                        const Vec3 mid = sum * (1.0 / length(sum));
                        poleN++;
                        worstPole = std::max(worstPole, angDiff(c.dir, mid));
                    }
                }
            }
        }
        check(bounceN >= 2 && worstBounce < 1e-5, "0.101.4 Bug #13: meridian vortical rays bouncing at equatorial turning point match KerrBL (" +
              std::to_string(bounceN) + " rays, worst " + f(worstBounce) + " rad)");
        check(poleN >= 2 && worstPole < 2e-3, "0.101.4 Bug #13: meridian vortical rays crossing spin axis match KerrBL limit (" +
              std::to_string(poleN) + " rays, worst " + f(worstPole) + " rad)");
    }

    // Bug #14: off-equatorial eta = 0 separatrix rays (cos theta_c != 0, a > 0)
    {
        int sepN = 0, sepBad = 0;
        double worstSep = 0;
        for (const double a : {0.9, 0.99}) {
            const double rc = 2.5, th = 0.4, cth = std::cos(th), sth = std::sin(th);
            const double D = rc * rc - 2 * rc + a * a;
            // Test four separatrix regimes with exact eta = 0 (all taus < tau_inf ~ 0.42; kind 3 crosses the north pole around tau ~ 0.18):
            //   0: lam != 0, moving toward equator (pth < 0)
            //   1: lam != 0, moving toward apex and bouncing (pth > 0)
            //   2: lam != 0, starting right at apex (pth = 0, lam = a sin th)
            //   3: lam = 0, moving toward north pole and crossing it (pth > 0)
            for (int kind = 0; kind < 4; kind++) {
                const double lam = kind == 3 ? 0.0 : (kind == 2 ? a * sth : 0.4 * a * sth);
                const double pth2 = std::max(cth * cth * (a * a - lam * lam / (sth * sth)), 0.0);
                const double pth = kind == 2 ? 0.0 : (kind == 0 ? -std::sqrt(pth2) : std::sqrt(pth2));
                const double Rval = radialR(a, lam, 0.0, rc);
                const double pr = -std::sqrt(Rval) / D;   // outward into the past (nuR = +1)
                const double nuR = pr > 0 ? -1.0 : 1.0, nuTh = pth > 0 ? -1.0 : 1.0;
                for (const double tau : {0.05, 0.15, 0.30}) {
                    ClosedState st;
                    const bool ok = closedStateOf(a, rc, th, 0.0, lam, 0.0, pth, nuR, nuTh, tau, st) && std::isfinite(st.r + st.mu + st.phi + st.t);
                    double y[6];
                    if (kind == 3) {
                        // For lam = 0 crossing the pole, compare Cartesian direction against lam = +1e-5 neighbor integrated by RK4
                        const double lamN = 1e-5;
                        const double pthN = std::sqrt(std::max(cth * cth * (a * a - lamN * lamN / (sth * sth)), 0.0));
                        const double prN = -std::sqrt(radialR(a, lamN, 0.0, rc)) / D;
                        rk4Mino(a, rc, th, 0.0, lamN, 0.0, prN, pthN, tau, y, 40000);
                        const Vec3 dC{std::sqrt(std::max(1 - st.mu * st.mu, 0.0)) * std::cos(st.phi), std::sqrt(std::max(1 - st.mu * st.mu, 0.0)) * std::sin(st.phi), st.mu};
                        const Vec3 dR{std::sqrt(std::max(1 - y[2] * y[2], 0.0)) * std::cos(y[4]), std::sqrt(std::max(1 - y[2] * y[2], 0.0)) * std::sin(y[4]), y[2]};
                        const double err = ok ? std::max({std::fabs(st.r * y[0] - 1), angDiff(dC, dR), std::fabs(st.t - y[5]) / std::max(1.0, y[5])}) : 1e9;
                        sepN++;
                        worstSep = std::max(worstSep, err);
                        if (!(err < 1e-3)) sepBad++;
                    } else {
                        rk4Mino(a, rc, th, 0.0, lam, 0.0, pr, pth, tau, y, 20000);
                        const double err = ok ? std::max({std::fabs(st.r * y[0] - 1), std::fabs(st.mu - y[2]),
                                                          std::fabs(std::remainder(st.phi - y[4], 2 * kPi)), std::fabs(st.t - y[5]) / std::max(1.0, y[5])}) : 1e9;
                        sepN++;
                        worstSep = std::max(worstSep, err);
                        if (!(err < 1e-6)) sepBad++;
                    }
                }
            }
        }
        check(sepN == 24 && sepBad == 0, "0.101.4 Bug #14: off-equatorial eta = 0 separatrix matches mino.h RK4 (" +
              std::to_string(sepN) + " states, " + std::to_string(sepBad) + " bad, worst " + f(worstSep) + ")");
        // Equatorial plane eta = 0 (cos theta_c = 0, p_theta = 0) must still stay in the equatorial plane
        ClosedState eq;
        const double rc = 10.0, lam = 4.0, D = rc * rc - 2 * rc + 0.81, pr = -std::sqrt(radialR(0.9, lam, 0.0, rc)) / D;
        const bool okEq = closedStateOf(0.9, rc, kPi / 2, 0.0, lam, 0.0, 0.0, pr > 0 ? -1.0 : 1.0, 1.0, 0.1, eq);
        check(okEq && std::fabs(eq.mu) < 1e-14, "0.101.4 Bug #14: equatorial eta = 0 ray stays in equatorial plane (mu = " + f(eq.mu) + ")");
    }

    // Bug #15: spin a = 0 safety in trappedB and fromHorizon / shadowEdge
    {
        const double tb = trappedB(0.0, 3.0);
        check(std::isfinite(tb), "0.101.4 Bug #15: trappedB(0, 3) is finite (" + f(tb) + ")");
        const double rc = 10.0;
        const Camera cam{rc, 1.2, 0.0};
        const double refEdge = std::asin(std::sqrt(27.0) * std::sqrt(1.0 - 2.0 / rc) / rc);
        const double gotEdge = shadowEdge(0.0, cam, 0.5);
        check(std::isfinite(gotEdge) && std::fabs(gotEdge - refEdge) < 1e-12,
              "0.101.4 Bug #15: shadowEdge(0, 10 M) matches Schwarzschild asin(sqrt(27) sqrt(1 - 2/r) / r) (got " + f(gotEdge) + ", ref " + f(refEdge) + ")");
    }
}

// 0.102.1, WRITTEN BEFORE the code: kerr_closed.cpp Radial::init clamps rounding-induced rc < r4 at turning points
// instead of rejecting to Lost (matching kKerrSkyTracePart).
static void testKerrTurningPoint01021() {
    int lost = 0, tested = 0;
    double worstAng = 0;
    const auto angDiff = [](const Vec3& u, const Vec3& v) { return std::atan2(length(cross(u, v)), dot(u, v)); };
    TraceOptions opt; opt.rtol = 1e-11; opt.atol = 1e-12; opt.maxCross = 0;
    for (double a : {0.5, 0.9, 0.99}) {
        const KerrBL ch(a);
        for (double rc : {4.5, 6.0, 10.0, 20.0}) {
            const Camera cam{rc, 1.2, 0.0};
            for (int k = 0; k < 36; k++) {
                const double chi = k * 2 * kPi / 36;
                const Vec3 look = lookAt(kPi / 2, chi);
                const ClosedEnd c = traceClosed(a, cam, look, 0);
                tested++;
                if (c.kind == RayEnd::Lost) { lost++; continue; }
                if (c.kind == RayEnd::Sky && k % 9 == 0) {
                    const RayEnd m = trace(ch, cam, look, opt);
                    if (m.kind == RayEnd::Sky) worstAng = std::max(worstAng, angDiff(c.dir, m.dir));
                }
            }
        }
    }
    check(lost == 0 && worstAng < 1e-7, "0.102.1 kerr_closed turning-point guard: 0 of " + std::to_string(tested) +
          " sideways rays lost (" + std::to_string(lost) + " lost, worst ang diff " + f(worstAng) + ")");
    // Proper-time clocks: moving the camera closer mid-run must never jump the camera clock backwards or forwards
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        s.gasMoving = true; s.gasClump = true; s.gasRun = true; s.dist = 30.0; s.spin = 0.0;
        double T = 0;
        GasClocks c;
        for (int i = 0; i < 20; i++) gasTickClocks(s, 0.5, T, c);
        const double camBefore = c.cam, clumpBefore = c.clump, farBefore = c.far;
        s.dist = 4.0;   // much stronger gravitational time dilation (smaller qa)
        const double qaNew = cameraClockRate(s.spin, s.dist, camTheta(s.pitch));
        const double dFar = 0.5 * gasRateOf(s);
        gasTickClocks(s, 0.5, T, c);
        check(c.cam > camBefore && std::fabs((c.cam - camBefore) - dFar * qaNew) < 1e-12 * std::max(1.0, c.cam) &&
              c.clump > clumpBefore && std::fabs((c.far - farBefore) - dFar) < 1e-12 * std::max(1.0, c.far),
              "0.102.1 proper-time clocks: moving camera closer mid-run advances monotonically without jumping backwards");
    }
    // Magnified star brightness in True brightness mode is not capped at Sirius (-1.46)
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        const double cap = -1.46, mag = -3.8;
        s.trueSky = true;
        check(trueSkyOn(s) && starImageMag(s, mag, cap) == mag, "0.102.1 True brightness mode preserves magnified star magnitude without Sirius cap");
        s.trueSky = false;
        check(!trueSkyOn(s) && starImageMag(s, mag, cap) == cap, "0.102.1 Shown sky mode keeps Sirius magnitude cap");
    }
}

// 0.103.0: the glare's tables are made off the frame's thread (render/async_keyed.h). Asking never waits for a running job, the value comes for its
// own key, a new key starts a new job, and the owner's end waits for a job still running.
static void testAsyncKeyed01030() {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); };
    const auto make = [](const int& k, std::vector<int>& v) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); v.assign(3, k * 7); };
    {
        render::AsyncKeyed<int, std::vector<int>> a;
        auto t0 = Clock::now();
        const std::vector<int>* v = a.get(5, make);
        double worst = ms(t0);
        check(!v && a.busy() && a.starts() == 1, "async tables: the first ask starts a job and returns nothing");
        for (int i = 0; i < 20; i++) { t0 = Clock::now(); v = a.get(5, make); worst = std::max(worst, ms(t0)); }
        check(!v && a.starts() == 1, "async tables: asking again while it runs starts no second job");
        check(worst < 5, "async tables: asking while the job runs takes under 5 ms (worst " + std::to_string(worst) + " ms)");
        const auto tw = Clock::now();
        while (!v && ms(tw) < 5000) { v = a.get(5, make); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        check(v && v->size() == 3 && (*v)[0] == 35, "async tables: the value comes for its key");
        check(a.get(5, make) == v && a.starts() == 1, "async tables: the same key keeps the value without a new job");
        check(!a.get(6, make) && a.starts() == 2, "async tables: a new key starts a new job");
        while (a.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const std::vector<int>* w = a.get(6, make);
        check(w && (*w)[0] == 42, "async tables: the new key's value");
        check(!a.get(5, make) && a.starts() == 3, "async tables: going back to an older key makes it again");
        const auto te = Clock::now();
        a.join();
        check(ms(te) > 100, "async tables: the owner's end waits for a running job");
        check(a.get(5, make) && (*a.get(5, make))[0] == 35, "async tables: the joined job's value is kept");
    }
    {
        const auto te = Clock::now();
        { render::AsyncKeyed<int, std::vector<int>> b; b.get(1, make); }
        check(ms(te) > 150, "async tables: the destructor waits for a running job");
    }
}


// 0.106.1, WRITTEN BEFORE the code (fails on 0.106.0).
// (1) The manual exposure (tone.h): Reinhard et al. 2002 eq. (4) burns out at L_white. With stops from automatic the key a 2^stops scales the light (eq. (2)), but
//     L_white stays the automatic one, a Ymax / Lbar: the brightest sample is white at 0 stops, and darker than white when the exposure is turned down.
//     0.106.0 scaled L_white with the stops too (Lw = k Ymax), so the brightest sample was always exactly white, however far the exposure went down.
//     Reference values by hand: eq. (4) with L = a 2^s Ymax / Lbar and Lw = a Ymax / Lbar.
// (2) The spin-0 thick disc (disc.cpp discRayTable): a surface hit is kept only on the slab, R within [rIn x 0.999, rOut x 1.001] and |z| <= h(R) x 1.005 (the
//     Kerr path's own test, kerr_closed.cpp). Seven views at spin 0 at 30 % of the Eddington rate (the thickest disc drawn), every 2nd pixel each way.
static void testBlackHole01061() {
    const std::vector<double> Y{0.5, 2, 30, 400, 0};
    const double lb = logAverage(Y, 400 * kToneDelta), lwAuto = kToneKey * 400 / lb;
    for (double st : {0.0, -1.0, -4.0, -10.0, 3.0}) {
        const ToneExposure e = toneFromSamples(Y, st);
        const double L = kToneKey * std::exp2(st) * 400 / lb, want = L * (1 + L / (lwAuto * lwAuto)) / (1 + L);
        const double got = toneCurve(e.k * 400, e.lw);
        check(e.ok && std::fabs(e.lw / lwAuto - 1) < 1e-14 && std::fabs(got - want) < 1e-12 * std::max(1.0, want),
              "0.106.1 manual exposure " + f(st) + " stops: L_white stays a Ymax / Lbar (" + f(e.lw) + " / " + f(lwAuto) + "), the brightest sample shown at " + f(got) + " (by hand " + f(want) + ")");
    }
    {
        // At 0 stops the brightest sample is white (L = L_white gives 1). At -10 stops L = L_white / 1024 and the curve gives about L / (1 + L), here 0.022
        // (the exact value is the hand formula above). Until 0.106.0 L_white moved with the exposure, so the brightest sample stayed white
        const ToneExposure e = toneFromSamples(Y, -10), e0 = toneFromSamples(Y, 0);
        const double lo = toneCurve(e.k * 400, e.lw), hi = toneCurve(e0.k * 400, e0.lw);
        check(std::fabs(hi - 1) < 1e-12 && lo < 0.05, "0.106.1 -10 stops: the brightest sample is no longer white (" + f(lo) + " against " + f(hi) + " at 0 stops)");
    }
    // (2)
    long hits = 0, surf = 0, bad = 0;
    struct Vw { double dist, above, fov; };
    std::vector<Vw> views{Vw{8, 0, 90}, Vw{8, 1000, 90}, Vw{12, 0, 90}, Vw{15, 0, 90}, Vw{15, 1000, 90}, Vw{20, 5, 90}, Vw{50, 10, 45}};   // 8 M and 12 M grazing: where 0.106.0 put hits off the slab
    if (std::getenv("PL_THICKSCAN")) { views.clear(); for (double d : {8.0, 12.0, 20.0, 35.0, 60.0, 100.0}) for (double a : {0.0, 1000.0, 1.0, 3.0, 8.0, 20.0, -3.0, -20.0, 60.0}) views.push_back(Vw{d, a, d > 50 ? 30.0 : 90.0}); }
    for (const Vw& w : views) {
        const double vw[3] = {w.dist, w.above, w.fov};
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, 0); setDistance(s, vw[0]); setFov(s, vw[2]);
        setFeed(s, kThinMax); setMass(s, 1e11);
        s.pitch = vw[1] == 0 ? camDiscPitch(s, vw[0], 1) : (vw[1] == 1000 ? camDiscPitch(s, vw[0], -1) : (90 - vw[1]) * kPi / 180);
        const int W = 480, H = 300;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        DiscGeom g;
        g.rIn = discInner(s.spin); g.rOut = s.outer;
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        g.height = &ht;
        const DiscTable T(s.dist);
        for (int j = 0; j < H; j += 2)
            for (int i = 0; i < W; i += 2) {
                const DiscPixel q = discPixelG(T, s, g, v, i + 0.5, j + 0.5, false);
                if (q.hit.order < 0) continue;
                hits++;
                if (q.hit.z == 0) continue;
                surf++;
                const double R = q.hit.r, hz = ht.at(std::clamp(R, g.rIn, g.rOut));
                if (!(R >= g.rIn * 0.999 && R <= g.rOut * 1.001 && std::fabs(q.hit.z) <= hz * 1.005)) {
                    if (bad < 5) std::printf("  off the slab: view %g M %g deg, pixel %d %d: R %.6g, z %.6g, h %.6g\n", vw[0], vw[1], i, j, R, q.hit.z, hz);
                    bad++;
                }
            }
    }
    std::printf("spin-0 thick disc 0.106.1: %ld disc pixels, %ld on the surface, %ld off the slab\n", hits, surf, bad);
    check(surf > 1000 && bad == 0, "0.106.1 spin-0 thick disc: every surface hit lies on the slab (R in [rIn, rOut], |z| <= h(R)): " + f(static_cast<double>(bad)) + " of " + f(static_cast<double>(surf)) + " off it");
}

// 0.106.2, WRITTEN BEFORE the code (each part below fails on 0.106.1 except (4), which pins the sign convention the audit asked about).
// (1) The owner's edge-on view (Sagittarius A*, the disc fed at 0.11, 57.5 GM/c^2 at pitch 1.575: the camera inside the thick disc's slab, |z| 0.24 < h
//     0.66): no surface hit lies behind the camera. disc.cpp rootPiece's secant reached past the far end when that end was inside the slab (psi < 0).
// (2) Case (1) radial integrals I+- (GLa (B19), (B23)) against a direct quadrature of Int dr / ((r - r+-) sqrt R), also at lambda = 2 r- / a where r- = r2
//     (R(r-) = (2 r- - a lambda)^2 = 0) and q2 = 0 divided by 0 (kerr_closed.cpp Ipm). 0.106.1 gave 0 for case (1) to a finite r.
// (3) Above the colour table's top (kTmax = 1e9 K) the visible light grows as T (Rayleigh-Jeans: h c / (lambda k T) < 4e-5 at 380 nm): the table's
//     light at 4e9 K against the exact Planck integral (visibleVsSun) within 1e-3. 0.106.1 held it at 1e9 K's (a quarter).
// (4) orbitAngMom with a < 0 (BPT (2.13), the signed a: the gas turns along +phi about a hole spinning the other way): L = u_phi from the equatorial Kerr
//     metric (M = 1) with Omega = orbitOmega, u^t from u.u = -1, and E = -u_t. Positive: the orbit's own sense is +phi. No change; the audit's item is not a fault.
// (5) The readout's visible brightness of the hottest ring carries Done et al.'s colour correction as the picture does: visibleVsSun(f T) / f^4.
// (6) The shadow's width and height near the pole (pitch kPoleEps = 0.005 rad, spin 0.9, M87*): against 2,000,001 even points of the critical curve.
// (7) kKerrSkyTracePart: Psi_0 from its sine and cosine (atanS(ps0, pc0)), not asin(ps0), as pE (shader text).
static void testBlackHole01062() {
    {   // (1)
        Settings s = settingsDefaults();
        applyPreset(s, "sgra");
        s.disc = true; s.feed = 0.11;
        setDistance(s, 57.5);
        s.pitch = 1.575;
        const DiscGeom g = discGeom(s);
        const double camZ = std::fabs(s.dist * std::cos(s.pitch)), hCam = g.height ? g.height->at(s.dist * std::sin(s.pitch)) : 0;
        const int W = 400, H = 250;
        const HoleView v = holeView(s, W, H, W / 2.0, H / 2.0);
        const DiscTable T(s.dist);
        long hits = 0, behind = 0;
        double worst = 0;
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                const DiscPixel q = discPixel(T, s, v, i + 0.5, j + 0.5, false);
                if (q.hit.order != 0) continue;
                hits++;
                if (q.hit.psi < -1e-12) { behind++; worst = std::min(worst, q.hit.psi); }
            }
        check(camZ < hCam && hits > 1000 && behind == 0, "0.106.2 edge on, 57.5 M at pitch 1.575 (camera |z| " + f(camZ) + " inside the slab h " + f(hCam) + "): no surface hit behind the camera (" +
              f(static_cast<double>(behind)) + " of " + f(static_cast<double>(hits)) + ", worst psi " + f(worst) + ")");
    }
    {   // (2)
        const double a = 0.9, rp = horizon(a), rm = 2 - rp;
        const auto Rof = [&](double lam, double eta, double r) { const double P = r * r + a * a - a * lam, D = r * r - 2 * r + a * a; return P * P - D * (eta + (lam - a) * (lam - a)); };
        int cases = 0, singular = 0;
        double worst = 0;
        for (const double dl : {0.0, 1e-9, -1e-9, 1e-6, 0.05})
            for (const double eta : {14.0, 17.0, 20.0, 24.0, 27.0, 31.0, 35.0}) {
                const double lam = 2 * rm / a + dl;
                const ClosedRadial c = closedRoots(a, lam, eta);
                if (c.im1 != 0 || c.im3 != 0 || !(c.r4 > rp) || !(c.r3 > rp + 0.2)) continue;
                const double rs = 0.5 * (rp + c.r3), r = rp + 0.25 * (rs - rp);
                if (!(Rof(lam, eta, r) > 0) || !(Rof(lam, eta, rs) > 0)) continue;
                double I0 = 0, Ip = 0, Im = 0;
                const bool ok = closedRadialIntegrals(a, lam, eta, rs, r, I0, Ip, Im);
                double q[3];
                for (int j = 0; j < 3; j++) q[j] = gauss5([&](double x) { const double g0 = 1 / std::sqrt(Rof(lam, eta, x)); return j == 0 ? g0 : g0 / (x - (j == 1 ? rp : rm)); }, r, rs, 4000);
                const double sg = I0 * q[0] < 0 ? -1 : 1;
                const double e = std::max({std::fabs(sg * I0 / q[0] - 1), std::fabs(sg * Ip / q[1] - 1), std::fabs(sg * Im / q[2] - 1)});
                cases++;
                if (std::fabs(c.r2 - rm) < 1e-6) singular++;
                worst = std::max(worst, ok && std::isfinite(Ip + Im) ? e : 1.0);
            }
        check(cases >= 6 && singular >= 3 && worst < 1e-8, "0.106.2 case (1) radial integrals I0, I+, I- against quadrature, " + f(cases) + " rays (" + f(singular) + " with r2 = r-, lambda = 2 r- / a): worst " + f(worst));
    }
    {   // (3)
        const double T = 4e9, Y = visibleVsSun(T);
        const std::array<double, 3> fast = blackBodyLinearFast(T), ex = blackBodyLinear(T), card = cardColour(T);
        double ec = 0;
        for (int k = 0; k < 3; k++) ec = std::max({ec, std::fabs(fast[static_cast<std::size_t>(k)] / ex[static_cast<std::size_t>(k)] - 1), std::fabs(card[static_cast<std::size_t>(k)] / ex[static_cast<std::size_t>(k)] - 1)});
        check(std::fabs(visibleVsSunFast(T) / Y - 1) < 1e-3 && ec < 1e-3, "0.106.2 a black body at 4e9 K (past the table's 1e9 K): the tables' light = Planck's (Y " + f(visibleVsSunFast(T) / Y) + ", channels within " + f(ec) + ")");
    }
    {   // (4)
        for (const double a : {-0.5, -0.9})
            for (const double r : {10.0, 20.0, 100.0}) {
                const double gtt = -(1 - 2 / r), gtp = -2 * a / r, gpp = r * r + a * a + 2 * a * a / r, Om = orbitOmega(r, a);
                const double ut = 1 / std::sqrt(-(gtt + 2 * gtp * Om + gpp * Om * Om)), uphi = (gtp + gpp * Om) * ut, E = -(gtt + gtp * Om) * ut;
                check(Om > 0 && orbitAngMom(r, a) > 0 && std::fabs(orbitAngMom(r, a) / uphi - 1) < 1e-12 && std::fabs(orbitEnergy(r, a) / E - 1) < 1e-12,
                      "0.106.2 a = " + f(a) + ", r = " + f(r) + ": L = u_phi (" + f(orbitAngMom(r, a)) + " / " + f(uphi) + ") and E = -u_t of the orbit at Omega = orbitOmega (> 0: along +phi)");
            }
    }
    {   // (5)
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, 0); setMass(s, 10);
        const Readout r = readout(s);
        const double f0 = colourCorrection(r.tHot), want = visibleVsSun(f0 * r.tHot) / std::pow(f0, 4);
        check(r.fcolHot > 1.2 && std::fabs(r.fcolHot / f0 - 1) < 1e-15 && std::fabs(r.hotVsSun / want - 1) < 1e-12,
              "0.106.2 the readout's hottest ring (" + f(r.tHot) + " K, f " + f(r.fcolHot) + "): visible brightness " + f(r.hotVsSun) + " = visibleVsSun(f T) / f^4 " + f(want));
    }
    {   // (6)
        Settings s = settingsDefaults();
        applyPreset(s, "m87");
        setSpin(s, 0.9);
        s.pitch = 0.005;
        const Readout r = readout(s);
        const double a = s.spin, th = camTheta(s.pitch), rm = criticalRadiusMinus(a), rp = criticalRadiusPlus(a);
        double amin = 1e9, amax = -1e9, bmax = 0;
        for (int i = 0; i <= 2000000; i++) {
            double al, b2;
            if (!criticalScreen(a, rm + (rp - rm) * i / 2000000.0, th, al, b2)) continue;
            amin = std::min(amin, al); amax = std::max(amax, al); bmax = std::max(bmax, std::sqrt(b2));
        }
        const double perM = r.earthShadowMuas / (2 * std::sqrt(27.0)), wide = (amax - amin) * perM, high = 2 * bmax * perM;
        check(r.realPreset && std::fabs(r.earthWideMuas / wide - 1) < 2e-4 && std::fabs(r.earthHighMuas / high - 1) < 2e-4,
              "0.106.2 M87* at spin 0.9 seen 0.005 rad off the pole: shadow " + f(r.earthWideMuas) + " x " + f(r.earthHighMuas) + " uas against the dense curve's " + f(wide) + " x " + f(high));
    }
    {   // (7)
        const std::string src = render::kKerrSkyTracePart;
        check(src.find("float ph0 = atanS(ps0, pc0);") != std::string::npos && src.find("asin(clamp(ps0") == std::string::npos, "0.106.2 kKerrSkyTracePart: Psi_0 = atanS(ps0, pc0)");
    }
}

// 0.106.3, WRITTEN BEFORE the code (the shader checks fail on 0.106.2).
// (1) Case (4)'s time integrals where g0 = 0 (kerr_closed.cpp Radial::timeInts; kKerrSkyTracePart, where g0 rounds to 0 in single precision and a2 / g0 divided
//     by 0): r = a2 tan(phi) - b1 and dtau = pref dphi / d, d = (cos^2 phi + kc2 sin^2 phi)^(1/2). The closed forms used, I1 = pref a2 kc2^(-1/2)
//     ln((kc2^(1/2) + d) / cos phi) - b1 pref F and I2 = pref a2^2 (tan phi d - E) / kc2 - 2 b1 pref a2 kc2^(-1/2) ln(...) + b1^2 pref F, against Simpson's rule on
//     Int r dtau and Int r^2 dtau (independent: the integrands themselves), between phi = -0.4 and 1.2, for kc2 = 1, 0.3 and 0.05. (F, E by the same quadrature.)
// (2) The moving gas's polar part at a thick disc's surface hit: the shader takes D and Pi(u+) at the hit's own amplitude j pi - phi (2 j D(pi/2) - D(phi)),
//     as traceClosed (0.106.2: at the plane's crossing j pi). The card against traceClosed: check_blackhole.py sky (PLBHSKYGRAZE hits, tover).
static void testBlackHole01063() {
    double worst = 0;
    for (const double kc2 : {1.0, 0.3, 0.05}) {
        const double pref = 0.37, a2 = 1.9, b1 = 0.6, p0 = -0.4, p1 = 1.2;
        const auto dOf = [&](double p) { return std::sqrt(std::cos(p) * std::cos(p) + kc2 * std::sin(p) * std::sin(p)); };
        const int n = 20000;
        double q1 = 0, q2 = 0, qF = 0, qE = 0;
        for (int i = 0; i <= n; i++) {
            const double p = p0 + (p1 - p0) * i / n, w = (i == 0 || i == n) ? 1 : (i % 2 ? 4 : 2), d = dOf(p), r = a2 * std::tan(p) - b1;
            q1 += w * pref * r / d; q2 += w * pref * r * r / d; qF += w / d; qE += w * d;
        }
        const double hh = (p1 - p0) / n / 3;
        q1 *= hh; q2 *= hh; qF *= hh; qE *= hh;
        const auto L = [&](double p) { return std::log((std::sqrt(kc2) + dOf(p)) / std::cos(p)); };
        const auto T = [&](double p) { return std::tan(p) * dOf(p); };
        const double pa = pref * a2, rq = std::sqrt(kc2);
        const double c1 = pa / rq * (L(p1) - L(p0)) - b1 * pref * qF;
        const double c2 = pa * a2 * (T(p1) - T(p0) - qE) / kc2 - 2 * b1 * pa / rq * (L(p1) - L(p0)) + b1 * b1 * pref * qF;
        worst = std::max({worst, std::fabs(c1 / q1 - 1), std::fabs(c2 / q2 - 1)});
    }
    std::printf("b01063: g0 = 0 time integrals against quadrature, worst relative %.3e\n", worst);
    check(worst < 1e-9, "0.106.3 case (4), g0 = 0: the closed forms of I1 and I2 equal Simpson's rule on their integrands (kc2 = 1, 0.3, 0.05; 1e-9)");
    const std::string sky = render::kKerrSkyTracePart;
    check(sky.find("if (g0 == 0.0) {") != std::string::npos && sky.find("i1 = pa / rq * L - b1 * Fr;") != std::string::npos,
          "0.106.3 kKerrSkyTracePart: case (4) has the g0 = 0 form of the time integrals (no a2 / g0)");
    check(sky.find("(2.0 * fj * PiFull - hPi - G0) * gscale") != std::string::npos && sky.find("(2.0 * fj * Dh - hD - D0)") != std::string::npos,
          "0.106.3 kKerrSkyTracePart: a surface hit's moving gas takes the polar G_phi and G_t at the hit's own amplitude (traceClosed)");
}

// 0.107.2 (3rd PhD audit C2): the camera curve at or past L_white is the white (Reinhard et al. 2002 eq. (4): L_white "the smallest luminance that will be
// mapped to pure white"), an infinite light too (0.107.1: NaN), and at +50 stops on a faint disc the exposure stays finite in double. The four shader copies of
// cardExposure and toneRGB (kLensFS, kKerrFS, kGlareAddFS, kKerrSkyFS) are one text, so vk_compare's check of kKerrSkyFS's covers them all.
static void testTone01072() {
    const double inf = std::numeric_limits<double>::infinity();
    const std::array<double, 3> a = toneScaled({inf, inf, inf}, 30), b = toneScaled({0.6 * inf, 0.9 * inf, 1.3 * inf}, 0), c = toneScaled({30, 30, 30}, 30);
    check(a == std::array<double, 3>{1, 1, 1} && b == std::array<double, 3>{1, 1, 1} && c == std::array<double, 3>{1, 1, 1},
          "0.107.2 toneScaled: infinite light and light at L_white are the white (" + f(a[0]) + ", " + f(b[0]) + ", " + f(c[0]) + ")");
    const ToneExposure e = toneExposure(1e-25, 1e-23, kEvMax);           // a faint disc: Lbar 1e-25, the brightest 100 times it, +50 stops
    const std::array<double, 3> o = toneRGB({1e-23, 0.9e-23, 0.7e-23}, e), q = toneRGB({1e-40, 1e-40, 1e-40}, e);
    check(e.ok && std::isfinite(e.k) && e.k > 3.4e38 && o == std::array<double, 3>{1, 1, 1} && q[0] > 0 && q[0] < 1,
          "0.107.2 +50 stops on a faint disc: k = " + f(e.k) + " (past float's largest) gives the white at the brightest and grey below (" + f(q[0]) + ")");
    const auto part = [](const char* src) {
        const std::string t(src);
        const std::size_t i = t.find("float gEvF = 1.0;"), j = t.find("return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;", i);
        return i == std::string::npos || j == std::string::npos ? std::string() : t.substr(i, j - i);
    };
    const std::string l = part(render::kLensHeadPart), k = part(render::kKerrMainPart), g = part(render::kGlareAddFS), sk = part(render::kKerrSkyMainPart);
    check(!l.empty() && l == k && l == g && l == sk && l.find("isinf(y) || (lw > 0.0 && y >= lw)") != std::string::npos && l.find("inv = a0;") != std::string::npos,
          "0.107.2 the four shader copies of cardExposure and toneRGB are one text, with the white past L_white and the stops applied last");
}

// 0.107.2 (3rd PhD audit M10): Radial::Ipm where r4 = r+- (lambda = 2 r+- / a with r+- the largest root of R: eta = 0, lambda = 2 r- / a in case (2)).
// (B39), (B43) divide by r4_ = r+- - r4 = 0 there (0.107.1: NaN or a number far off). Reference: the integrals by quadrature (Gauss 5 points, 4000 panels)
// and the ray's phi and t by RK4 on mino.h's equations from the same state (the 0.101.4 check's integrator).
static void testRadialR4_01072() {
    int cases = 0, singular = 0;
    double worst = 0;
    for (const double a : {0.5, 0.9, 0.99}) {
        const double rp = horizon(a), rm = 2 - rp;
        for (const double dl : {0.0, 1e-12, -1e-12, 1e-9, -1e-9, 1e-6, -1e-6, 1e-4}) {
            const double lam = 2 * rm / a + dl, eta = 0;
            const auto Rof = [&](double r) { const double P = r * r + a * a - a * lam, D = r * r - 2 * r + a * a; return P * P - D * (eta + (lam - a) * (lam - a)); };
            const ClosedRadial c = closedRoots(a, lam, eta);
            if (c.sub != 5 || std::fabs(c.r4 - rm) > 1e-5) continue;
            const double rs = 10, r = rp + 0.5;
            double I0 = 0, Ip = 0, Im = 0;
            const bool ok = closedRadialIntegrals(a, lam, eta, rs, r, I0, Ip, Im);
            double q[3];
            for (int j = 0; j < 3; j++) q[j] = gauss5([&](double x) { const double g0 = 1 / std::sqrt(Rof(x)); return j == 0 ? g0 : g0 / (x - (j == 1 ? rp : rm)); }, r, rs, 4000);
            const double sg = I0 * q[0] < 0 ? -1 : 1;
            const double e = std::max({std::fabs(sg * I0 / q[0] - 1), std::fabs(sg * Ip / q[1] - 1), std::fabs(sg * Im / q[2] - 1)});
            cases++;
            if (std::fabs(c.r4 - rm) < 1e-12) singular++;
            worst = std::max(worst, ok && std::isfinite(I0 + Ip + Im) ? e : 1.0);
        }
    }
    check(cases == 24 && singular >= 15 && worst < 2e-7, "0.107.2 r4 = r- (eta 0, lambda = 2 r- / a, case (2)): I0, I+, I- against quadrature, " + f(cases) + " rays (" + f(singular) +
          " with |r4 - r-| < 1e-12): worst " + f(worst));
    // the ray's phi and t there (they use I+-), inward into its past from 10 M in the equator, against RK4
    const auto rk4 = [](double a, double rc, double b, double pr, double tau, double* y, int n) {
        const double u0 = 1 / rc, D = rc * rc - 2 * rc + a * a;
        y[0] = u0; y[1] = u0 * u0 * D * pr; y[2] = 0; y[3] = 0; y[4] = 0; y[5] = 0;
        const auto fn = [&](const double* s, double* d) {
            minoRhs(a, b, 0.0, s, d);
            const double r = 1 / s[0], m2 = s[2] * s[2], Dl = r * r - 2 * r + a * a, P = r * r + a * a - a * b;
            d[5] = (r * r + a * a) * P / Dl + a * (b - a * (1 - m2));
        };
        const double hs = tau / n;
        for (int i = 0; i < n; i++) {
            double k1[6], k2[6], k3[6], k4[6], t[6];
            fn(y, k1);
            for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k1[j];
            fn(t, k2);
            for (int j = 0; j < 6; j++) t[j] = y[j] + 0.5 * hs * k2[j];
            fn(t, k3);
            for (int j = 0; j < 6; j++) t[j] = y[j] + hs * k3[j];
            fn(t, k4);
            for (int j = 0; j < 6; j++) y[j] += hs / 6 * (k1[j] + 2 * k2[j] + 2 * k3[j] + k4[j]);
        }
    };
    int states = 0, bad = 0;
    double worstS = 0;
    for (const double a : {0.5, 0.9, 0.99}) {
        const double rm = 2 - horizon(a), lam = 2 * rm / a, rc = 10, D = rc * rc - 2 * rc + a * a;
        const double pr = std::sqrt(radialR(a, lam, 0.0, rc)) / D;    // (nu_r = -1: inward into its past)
        for (const double tau : {0.1, 0.25, 0.35}) {
            ClosedState st;
            const bool ok = closedStateOf(a, rc, kPi / 2, 0.0, lam, 0.0, 0.0, -1.0, 1.0, tau, st);
            double y[6];
            rk4(a, rc, lam, pr, tau, y, 20000);
            const double err = ok ? std::max({std::fabs(st.r * y[0] - 1), std::fabs(std::remainder(st.phi - y[4], 2 * kPi)), std::fabs(st.t - y[5]) / std::max(1.0, std::fabs(y[5]))}) : 1e9;
            states++;
            worstS = std::max(worstS, err);
            if (!(err < 1e-7)) { bad++; std::printf("  a %g tau %g: ok %d r %g / %g phi %g / %g t %g / %g\n", a, tau, ok ? 1 : 0, st.r, 1 / y[0], st.phi, y[4], st.t, y[5]); }
        }
    }
    check(states == 9 && bad == 0, "0.107.2 r4 = r-: the ray's r, phi and t (closed forms) against RK4, " + f(states) + " states: worst " + f(worstS));
}

// 0.109.0: the disc orbiting against the spin (lab.h discSpin, discRetroOn), the special radii (lab.h specialRadii) and their settings
static void testRetroDisc0109() {
    // (a) BPT (2.21) with the lower sign = PT (15k) at a signed spin; its root condition (BPT p. 351); BPT's limits "for a = M, r_ms = M (direct) or 9M (retrograde)"
    for (double a : {0.3, 0.5, 0.9, 0.99}) {
        const double rr = iscoPageThorne(-a), rp = iscoPageThorne(a);
        check(std::fabs(iscoCondition(rr, a, false)) < 1e-9 * rr * rr, "retrograde r_ms is the root of BPT p. 351's condition, a " + f(a) + ": " + f(iscoCondition(rr, a, false)));
        check(std::fabs(rr / innermostStable(a, false) - 1) < 1e-12, "PT (15k) at -a = BPT (2.21) lower sign, a " + f(a));
        check(rr > 6 && 6 > rp, "r_ms(-a) > r_ms(0) = 6 > r_ms(+a), a " + f(a) + ": " + f(rr) + ", " + f(rp));
    }
    check(std::fabs(iscoPageThorne(-1.0) - 9) < 1e-12 && std::fabs(iscoPageThorne(0.0) - 6) < 1e-12, "BPT: r_ms = 9M retrograde at a = M, 6M at a = 0");
    // (b) the light of the whole disc against the spin: Int_{r_ms}^inf 4 pi r F E dr = Mdot (1 - E(r_ms)) (PT (30), (31a)), and less light than with the spin
    for (double a : {0.9, 0.99}) {
        const double L = discLuminosity(-a, 1e300), eta = discEfficiency(-a);
        check(std::fabs(L / eta - 1) < 1e-8, "retrograde light = (1 - E(r_ms)) Mdot, a " + f(a) + ": " + f(L) + " vs " + f(eta));
        check(eta < discEfficiency(0) && discEfficiency(0) < discEfficiency(a), "efficiency: retrograde < spin 0 < prograde, a " + f(a));
        // BPT (2.20) at r_ms with equality: 1 - E^2 = (2/3)(M / r_ms), the lower sign too
        const double r = discInner(-a), E = orbitEnergy(r, -a);
        check(std::fabs((1 - E * E) / (2.0 / 3.0 / r) - 1) < 1e-10, "BPT (2.20) at the retrograde r_ms, a " + f(a));
    }
    // (c) the gas's shift against the spin: C75 (A9) by the mirror (discShiftGas) = 1 / (u^t (1 - Omega b)) with BPT's lower sign written out:
    //     Omega = -1 / (r^(3/2) - a) (2.16), E (2.12), L = -|L| (2.13), u^t = 1 / (E - Omega L) (u.u = -1 on a circular orbit)
    for (double a : {0.5, 0.9, 0.99})
        for (double r : {discInner(-a) * 1.001, 12.0, 40.0})
            for (double b : {-6.0, -1.0, 0.0, 2.5, 7.0}) {
                const double Om = -1 / (r * std::sqrt(r) - a), E = orbitEnergy(r, -a), L = -orbitAngMom(r, -a), ut = 1 / (E - Om * L);
                const double want = 1 / (ut * (1 - Om * b)), got = discShiftGas(r, b, a, true);
                check(std::fabs(got / want - 1) < 1e-12, "retrograde g by the mirror = BPT lower sign, a " + f(a) + " r " + f(r) + " b " + f(b) + ": " + f(got) + " vs " + f(want));
                check(discShiftGas(r, b, a, false) == discShiftKerr(r, b, a), "prograde g unchanged (discShiftGas = discShiftKerr)");
            }
    // the bright (approaching) side flips, the shadow does not: rays from a camera 100 degrees from the axis at 50 M, either side of the shadow (chi = pi/2 and
    // 3 pi/2), out from the shadow's edge to the first crossing of the disc's plane outside r_ms; its g with the gas with and against the spin
    {
        const double a = 0.9, thC = 100 * kPi / 180;
        const Camera cam{50, thC, 0};
        double gPro[2] = {0, 0}, gRet[2] = {0, 0}, edge[2] = {0, 0};
        for (int side = 0; side < 2; side++) {
            const double chi = side == 0 ? kPi / 2 : 3 * kPi / 2;
            edge[side] = shadowEdge(a, cam, chi);
            for (double psi = edge[side] * 1.001; psi < 0.6; psi *= 1.002) {
                const ClosedEnd e = traceClosed(a, cam, lookAt(psi, chi), kClosedCross, false, nullptr);
                if (e.nCross < 1 || !(e.u[0] > 0)) continue;
                const double r = 1 / e.u[0];
                if (r < discInner(-a)) continue;                             // (outside both inner edges: the same ring for both)
                gPro[side] = discShiftGas(r, e.b, a, false); gRet[side] = discShiftGas(r, e.b, a, true);
                break;
            }
        }
        check(gPro[0] > 0 && gPro[1] > 0 && gRet[0] > 0 && gRet[1] > 0, "the inner disc is seen either side of the shadow");
        check((gPro[0] - gPro[1]) * (gRet[0] - gRet[1]) < 0, "the brighter (bluer) side flips with the gas's direction: pro " + f(gPro[0]) + " / " + f(gPro[1]) +
              ", retro " + f(gRet[0]) + " / " + f(gRet[1]));
        check(std::max(gPro[0], gPro[1]) > 1 && std::max(gRet[0], gRet[1]) > 1, "both have a blueshifted side (C75 p. 791)");
        check(std::fabs(edge[0] - edge[1]) > 1e-3 * edge[0], "the shadow stays lopsided by the hole's own spin: " + f(edge[0]) + " vs " + f(edge[1]));
        std::printf("info: 0.109.0 g either side, a 0.9 at 100 deg: pro %.4f / %.4f, retro %.4f / %.4f; shadow edge %.6f / %.6f rad\n", gPro[0], gPro[1], gRet[0], gRet[1], edge[0], edge[1]);
    }
    // (d) the settings: the switch, the readout, and spin 0
    {
        Settings s = settingsDefaults();
        setDisc(s, true); setSpin(s, 0.9);
        const Readout rp = readout(s);
        s.discRetro = true;
        const Readout rr = readout(s);
        check(discRetroOn(s) && discSpin(s) == -0.9 && discSign(s) == -1, "against the spin: discSpin = -a");
        check(rr.rIn == discInner(-0.9) && rr.efficiency == discEfficiency(-0.9) && rr.retro, "the readout's inner edge and efficiency against the spin");
        check(rr.tHot < rp.tHot && rr.rIn > rp.rIn, "against the spin: a cooler disc with its edge farther out: " + f(rr.tHot) + " K vs " + f(rp.tHot) + " K");
        check(rr.shadowWideDeg == rp.shadowWideDeg && rr.shadowHighDeg == rp.shadowHighDeg && rr.horizonM == rp.horizonM, "the shadow and horizon do not change with the gas");
        check(discGeom(s).rIn == discInner(-0.9), "the drawn inner edge is the retrograde r_ms");
        // the moving gas against the spin: the clump's Omega and the card's numbers
        Clump c; c.a = 0.9; c.sgn = -1; c.rc = 12; c.init();
        check(std::fabs(c.omega + 1 / (12 * std::sqrt(12.0) - 0.9)) < 1e-15, "the clump against the spin: Omega = -1 / (r^(3/2) - a)");
        check(std::fabs(c.density(12, c.phi0 + c.omega * 37.0, 37.0) - 1) < 1e-12, "the clump moves with its Omega");
        GasCard k; gasCard(false, discSpin(s), &c, 100, k);
        check(k.G[2] == -0.9f && k.G[3] == -1.0f && k.C[2] < 0, "the card's gas numbers against the spin (uGasG.zw, uGasC.z)");
        GasCard kp; Clump cp; cp.a = 0.9; cp.rc = 12; cp.init(); gasCard(false, 0.9, &cp, 100, kp);
        check(kp.G[3] == 1.0f && kp.C[2] > 0, "with the spin: uGasG.w = 1");
        // at spin 0 the switch is off: the same disc bit for bit
        Settings z = settingsDefaults(); setDisc(z, true); setSpin(z, 0);
        const Readout z0 = readout(z);
        z.discRetro = true;
        const Readout z1 = readout(z);
        check(!discRetroOn(z) && discSpin(z) == 0 && z0.rIn == z1.rIn && z0.efficiency == z1.efficiency && z0.tHot == z1.tHot && !z1.retro, "spin 0: against the spin changes nothing");
        // saved and loaded; a 0.108.0 file (without the two keys) loads both off
        Settings w = settingsDefaults(); setSpin(w, 0.7); w.discRetro = true; w.showRadii = true;
        std::map<std::string, std::string> m;
        saveSettings(w, m);
        check(m["discdir"] == "retrograde" && m["radii"] == "on", "saved: discdir, radii");
        const Settings back = loadSettings(m);
        check(back.discRetro && back.showRadii && back == w, "loaded back the same");
        m.erase("discdir"); m.erase("radii");
        const Settings old = loadSettings(m);
        check(!old.discRetro && !old.showRadii, "a 0.108.0 settings file: prograde, no special radii");
        m["discdir"] = "sideways"; m["radii"] = "maybe";
        const Settings bad = loadSettings(m);
        check(!bad.discRetro && !bad.showRadii, "bad values keep the defaults");
    }
    // (e) the returning light against the spin (returning.h with a signed spin), on a small grid: finite, never more than the disc sends, continuous through
    // spin 0 (a = +-0.01 within 1 % of each other), and a smaller share against the spin than with it (its inner edge is farther from the hole)
    {
        const int nodes = 10, nMu = 12, nPsi = 192;
        const ReturnFlux fp = returnFluxCpu(0.9, nodes, nMu, nPsi), fr = returnFluxCpu(-0.9, nodes, nMu, nPsi);
        const ReturnFlux sp = returnFluxCpu(0.01, nodes, nMu, nPsi), sr = returnFluxCpu(-0.01, nodes, nMu, nPsi);
        const ReturnFlux tp = returnFluxCpu(0.001, nodes, nMu, nPsi), tr = returnFluxCpu(-0.001, nodes, nMu, nPsi);
        bool finite = true, below = true;
        double worst = 0, worst3 = 0, sentP = 0, backP = 0, sentR = 0, backR = 0;
        for (double r = 9.2; r < 900; r *= 1.07) {
            const double Fo = fr.fluxAt(r), F = discFlux(r, -0.9);
            finite = finite && std::isfinite(Fo) && Fo >= 0;
            below = below && Fo < F;
            sentR += 4 * kPi * r * F * r; backR += 4 * kPi * r * Fo * r;                  // (d ln r steps: r dr = r^2 d ln r)
            sentP += 4 * kPi * r * discFlux(r, 0.9) * r; backP += 4 * kPi * r * fp.fluxAt(r) * r;
            worst = std::max(worst, std::fabs(sr.fluxAt(r) / std::max(sp.fluxAt(r), 1e-300) - 1));
            worst3 = std::max(worst3, std::fabs(tr.fluxAt(r) / std::max(tp.fluxAt(r), 1e-300) - 1));
        }
        check(finite && fr.iterations > 0 && fr.a == -0.9 && std::fabs(fr.rms - discInner(-0.9)) < 1e-9, "returning light against the spin: made, finite, from the retrograde r_ms");
        check(below && backR < sentR, "the light coming back is less than the light sent, at every radius and in all: " + f(backR / sentR));
        check(backR / sentR < backP / sentP, "a smaller share comes back against the spin: " + f(backR / sentR) + " vs " + f(backP / sentP));
        check(worst < 0.1 && worst3 < 0.2 * worst && worst3 < 0.01, "continuous through spin 0: against and with the spin differ in proportion to a: " + f(worst) + " at 0.01, " + f(worst3) + " at 0.001");
        std::printf("info: 0.109.0 returning share (small grid): with the spin %.4g, against %.4g; a = +-0.01 differ by %.3g, +-0.001 by %.3g\n", backP / sentP, backR / sentR, worst, worst3);
    }
    // (f) the special radii: every point finite, at spins 0, 0.5, 0.99 and three tilts; each ring's point a ray that first crosses the plane at that radius
    // (traceClosed again, within 1e-6); the shadow's points on its edge; face on (8e-3 rad from the axis, spin 0) each ring a circle
    for (double a : {0.0, 0.5, 0.99})
        for (double thDeg : {20.0, 100.0, 160.0}) {
            const double th = thDeg * kPi / 180, aD = a > 0 ? -a : 0.0;
            const std::vector<RadiusCurve> cs = specialRadii(a, aD, 50, th);
            check(cs.size() == (a > 0 ? 5u : 3u), "the curves: shadow, ergosphere, two photon orbits, r_ms (spin 0: shadow, photon orbit, r_ms)");
            const Settings sv = [&] { Settings q = settingsDefaults(); setSpin(q, a); q.pitch = th; return q; }();
            const HoleView hv = holeView(sv, 1280, 800, 640, 400);
            int bad = 0, onRing = 0, rays = 0, valid = 0;
            double worstR = 0;
            for (const RadiusCurve& c : cs) {
                check(c.psi.size() == static_cast<std::size_t>(kRadiiChi) && c.chi.size() == c.psi.size(), "one point an azimuth");
                for (std::size_t i = 0; i < c.psi.size(); i++) {
                    if (!(std::isfinite(c.psi[i]) && (c.psi[i] > 0 || c.psi[i] == -1))) bad++;
                    if (!(c.psi[i] > 0)) continue;
                    valid++;
                    double X, Y;
                    radiiScreen(hv, c.psi[i], c.chi[i], X, Y);
                    if (!std::isfinite(X) || !std::isfinite(Y)) bad++;
                    if (c.kind == RadiusKind::Shadow || i % 8) continue;
                    const ClosedEnd e = traceClosed(a, Camera{50, th, 0}, lookAt(c.psi[i], c.chi[i]), 1, false, nullptr);
                    rays++;
                    if (e.nCross >= 1 && e.u[0] > 0) { onRing++; worstR = std::max(worstR, std::fabs(1 / (e.u[0] * c.r) - 1)); }
                }
                if (c.kind == RadiusKind::Shadow || c.kind == RadiusKind::Isco) {
                    int n = 0;
                    for (double p : c.psi) n += p > 0 ? 1 : 0;
                    check(n == kRadiiChi, "the shadow's edge and r_ms are seen all round, a " + f(a) + " tilt " + f(thDeg) + ": " + std::to_string(n));
                }
            }
            check(bad == 0 && valid > 0, "special radii: finite, no NaN, a " + f(a) + " tilt " + f(thDeg));
            check(onRing == rays && worstR < 1e-6, "each ring's point is where its ray crosses the plane at that radius, a " + f(a) + " tilt " + f(thDeg) + ": " + f(worstR));
            const RadiusCurve& isco = cs.back();
            check(isco.kind == RadiusKind::Isco && std::fabs(isco.r - discInner(aD)) < 1e-15, "the last curve: r_ms of the disc's own direction");
        }
    {
        // a camera at angle e from the axis sees the ring's image off a circle by an amount in proportion to e (measured: 3.4e-3 at e = 1e-2)
        double dev[2] = {0, 0};
        for (int i = 0; i < 2; i++) {
            const std::vector<RadiusCurve> c2 = specialRadii(0, 0, 50, i == 0 ? 1e-2 : 1e-4);
            double lo = 1e9, hi = 0;
            for (double p : c2.back().psi) { lo = std::min(lo, p); hi = std::max(hi, p); }
            dev[i] = lo > 0 ? hi / lo - 1 : 1;
        }
        check(dev[1] < 1e-4 && std::fabs(dev[0] / dev[1] / 100 - 1) < 0.05, "towards face on at spin 0 the r_ms ring becomes a circle, in proportion to the tilt: " + f(dev[0]) + ", " + f(dev[1]));
        const std::vector<RadiusCurve> cs = specialRadii(0, 0, 50, kPitchMin);
        check(std::fabs(cs[0].psi[0] - shadowAngle(50)) < 1e-15, "spin 0: the shadow's edge is alpha_sh");
        check(std::fabs(cs[1].r - 3) < 1e-15 && cs[1].kind == RadiusKind::Photon, "spin 0: one photon orbit, 3M");
    }
    {
        const std::vector<RadiusCurve> cs = specialRadii(0.9, 0.9, 50, 100 * kPi / 180);
        check(cs[1].kind == RadiusKind::Ergo && std::fabs(cs[1].r - 2) < 1e-15, "the equatorial ergosphere at 2M (BPT (2.7))");
        check(cs[2].r < 3 && cs[3].r > 3 && std::fabs(cs[2].r - photonOrbit(0.9, true)) < 1e-15, "the photon orbits either side of 3M");
    }
}

// 0.113.0: the clocks paced by the far clock (r -> infinity, Boyer-Lindquist t) or by the hovering camera's own clock (gasPaceCam).
// References: the hovering (FIDO) camera's dtau/dt = alpha (J15 (A.1)-(A.3), testGas checks it against hoverShift), the gas's dtau/dt = gasClockRate
// (C75 (A7a), testGas), and at spin 0 alpha = (1 - 2M/r)^(1/2), the Schwarzschild lapse (textbook closed form).
static void testClockPacing0113() {
    const auto tick = [](const Settings& s, double dt, double& dT, GasClocks& d) {
        double T = 0;
        GasClocks c;
        gasTickClocks(s, dt, T, c);
        dT = T; d = c;
    };
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);
    s.gasMoving = true; s.gasClump = true; s.gasRun = true; s.spin = 0.6; s.dist = 30; s.pitch = 1.2;
    check(!s.gasPaceCam, "0.113.0 pacing: the far clock (r -> infinity) paces by default");
    const double dt = 0.5, mt = massTimeSeconds(s.massSun), rate = gasRateOf(s);
    const double qa = cameraClockRate(s.spin, s.dist, camTheta(s.pitch)), qc = gasClockRate(gasClumpRadius(s), discSpin(s));
    // 1. exact ratios in both modes
    {
        double dT = 0; GasClocks d;
        tick(s, dt, dT, d);
        check(d.far == dt * rate && std::fabs(d.cam / d.far / qa - 1) < 1e-14 && std::fabs(d.clump / d.far / qc - 1) < 1e-14 && std::fabs(dT / (d.far / mt) - 1) < 1e-14,
              "0.113.0 paced by the far clock: dFar = dt rate, dCam / dFar = alpha, dClump / dFar = qc, dT = dFar / (GM/c^3)");
        s.gasPaceCam = true;
        tick(s, dt, dT, d);
        check(d.cam == dt * rate && std::fabs(d.far * qa / d.cam - 1) < 1e-14 && std::fabs(d.clump / d.far / qc - 1) < 1e-14 &&
              std::fabs(d.clump / d.cam / (qc / qa) - 1) < 1e-14 && std::fabs(dT / (d.far / mt) - 1) < 1e-14,
              "0.113.0 paced by your clock: dCam = dt rate, dFar = dCam / alpha, dClump = dCam qc / alpha, dT = dFar / (GM/c^3)");
        check(camRateOf(s) == qa, "0.113.0 camRateOf is the camera's alpha where the floor does not bind");
        s.gasPaceCam = false;
    }
    // 2. zooming in: paced by your clock the far clock and the gas speed up (1 / alpha); paced by the far clock yours slows (alpha)
    {
        bool upFar = true, upT = true, downCam = true;
        double lastFar = 0, lastT = 0, lastCam = 1e300;
        for (double r : {1000.0, 200.0, 50.0, 20.0, 10.0, 5.0, 3.0, kDistMin}) {
            s.dist = r;
            double dT = 0; GasClocks d;
            s.gasPaceCam = true;
            tick(s, dt, dT, d);
            upFar = upFar && d.far / dt > lastFar; upT = upT && dT / dt > lastT;
            lastFar = d.far / dt; lastT = dT / dt;
            s.gasPaceCam = false;
            tick(s, dt, dT, d);
            downCam = downCam && d.cam / dt < lastCam;
            lastCam = d.cam / dt;
        }
        check(upFar && upT, "0.113.0 paced by your clock: zooming in, the far clock and the gas's time T run strictly faster");
        check(downCam, "0.113.0 paced by the far clock: zooming in, your clock runs strictly slower");
        s.dist = 30;
    }
    // 3. the closest zoom: alpha is smallest at spin 0, sqrt(1 - 2/2.2) at any theta; the floor stays below it; nothing is NaN or infinite
    {
        bool ok = true, exact = true;
        double qMin = 1;
        for (double a : {0.0, 0.5, 0.9, kSpinTop})
            for (double p : {kPitchMin, 0.7, kPi / 2, 2.4, kPitchMax}) {
                Settings e = s;
                e.spin = a; e.dist = kDistMin; e.pitch = p; e.gasPaceCam = true; e.massSun = 1; setGasRate(e, kGasRateMax);
                const double q = camRateOf(e);
                qMin = std::min(qMin, q);
                exact = exact && q == cameraClockRate(a, kDistMin, camTheta(p));
                double T = 0; GasClocks c;
                for (int i = 0; i < 2000; i++) gasTickClocks(e, 0.05, T, c);
                ok = ok && q > 0 && std::isfinite(T) && std::isfinite(c.far) && std::isfinite(c.cam) && std::isfinite(c.clump) && T > 0 &&
                     std::fabs(c.cam / c.far / q - 1) < 1e-12;
            }
        check(std::fabs(qMin - std::sqrt(1 - 2 / kDistMin)) < 1e-12, "0.113.0 the camera's slowest clock: spin 0 at the closest zoom, (1 - 2M/r)^(1/2) = " + f(qMin));
        check(kCamRateFloor > 0 && kCamRateFloor < qMin && exact, "0.113.0 the floor on alpha (" + f(kCamRateFloor) + ") is positive and never binds in reach");
        check(ok, "0.113.0 the closest zoom at spin 0 to 0.99, pole to equator, paced by your clock: finite clocks, dCam / dFar = alpha");
        Settings bad = s; bad.gasPaceCam = true; bad.dist = 1.0; bad.spin = 0;   // inside the horizon (not reachable): the guard holds
        check(camRateOf(bad) == kCamRateFloor, "0.113.0 the floor guards a distance the controls never reach");
    }
    // 4. saved and loaded; a 0.112.0 file (without the key) paces by the far clock; a bad value keeps the default
    {
        Settings w = settingsDefaults(); w.gasPaceCam = true;
        std::map<std::string, std::string> m;
        saveSettings(w, m);
        check(m["gaspace"] == "you", "0.113.0 saved: gaspace=you");
        const Settings back = loadSettings(m);
        check(back.gasPaceCam && back == w, "0.113.0 loaded back the same");
        Settings w2 = back; w2.gasPaceCam = false;
        check(!(w2 == back), "0.113.0 the pacing counts in Settings ==");
        m.erase("gaspace");
        check(!loadSettings(m).gasPaceCam, "0.113.0 a 0.112.0 file: paced by the far clock");
        m["gaspace"] = "sometimes";
        check(!loadSettings(m).gasPaceCam, "0.113.0 a bad value keeps the default");
        m["gaspace"] = "far";
        check(!loadSettings(m).gasPaceCam, "0.113.0 gaspace=far");
    }
}

// 0.122.0: spin-0 thick-disc surface hits use spherical radius hypot(R, z) in discShift; Clump::density includes g_thth dtheta^2 on the thick disc's surface
static void testAudit0122() {
    // 1. discRayTable thick-disc h.g at nonzero z uses spherical radius hypot(R, z)
    {
        const double rO = 30.0;
        DiscTable T(rO);
        DiscPhys phys;
        phys.massSun = 1e8; phys.lEdd = 0.3; phys.aSigned = 0.0;
        const HeightTable ht = heightTable(phys);
        DiscGeom g{discInner(0.0), 30.0, &ht};
        const double inc = 70.0 * kPi / 180.0;
        const Vec3 er = {0, std::sin(inc), std::cos(inc)};
        const Vec3 ex = {1, 0, 0}, ey = {0, -std::cos(inc), std::sin(inc)};
        int tested = 0;
        for (int j = -8; j <= 8; j++)
            for (int i = -8; i <= 8; i++) {
                const double th = std::hypot(i, j) * 0.04;
                if (th < 1e-4) continue;
                const double ph = std::atan2(j, i);
                const Vec3 t = ex * std::cos(ph) + ey * std::sin(ph);
                const double x = (kPi - T.alphaSh()) - (kPi - th);
                const DiscHit h = discRayTable(T, x, er.z, t.z, cross(t, er).z, g);
                if (!h.surf || std::fabs(h.z) < 0.1) continue;
                const double rSph = std::hypot(h.r, h.z);
                const double gSph = discShift(rSph, h.Lz);
                const double gCyl = discShift(h.r, h.Lz);
                check(std::fabs(h.g - gSph) < 1e-12 && std::fabs(h.g - gCyl) > 1e-5,
                      "0.122.0 discRayTable thick-disc h.g uses spherical radius hypot(R, z) (h.g=" + f(h.g) + ", gSph=" + f(gSph) + ", gCyl=" + f(gCyl) + ")");
                tested++;
                if (tested >= 8) break;
            }
        check(tested >= 4, "0.122.0 discRayTable: found thick-disc surface hits with |z| >= 0.1 M (" + std::to_string(tested) + ")");
    }
    // 2. Clump::density includes g_thth dtheta^2 at nonzero thick-disc height
    {
        Clump c;
        c.a = 0.9; c.rc = 8.0; c.RS = 1.5; c.init();
        const double dth = std::asin(0.2);
        const double nEq = c.density(8.0, 0.0, 0.0);
        const double nSurf = c.density(8.0, 0.0, 0.0, dth);
        const double want = nEq * std::exp(-c.rc * c.rc * dth * dth / (2.0 * c.RS * c.RS));
        check(nSurf < nEq * 0.9 && std::fabs(nSurf - want) < 1e-12,
              "0.122.0 Clump::density: polar metric g_thth dtheta^2 lowers surface density cleanly (nSurf=" + f(nSurf) + ", want=" + f(want) + ")");
    }
}

// 0.125.0: the stars' two lookups (SpinTable::lookupDir, lookupB: the far direction and b alone, no atan or tan of the slopes) give lookup()'s .dir and
// .b to the last bit, over both sides of the edge, close to it, at the columns' cut-off and past psi = pi, at three spins and tilts. SpinStars::images
// reads only lookupDir, so its images are those of 0.124.0 (also checked: each image's place sends the table's far direction there, the same bits both
// ways). And the kept threads (low_priority.cpp parallelFor): every job once, nested calls, calls from several threads at once, no new thread per call.
static void testStars0125() {
    struct V { double a, rC, thC; };
    const V vs[3] = {{0.9, 20, 1.2}, {0.99, 2.6, 1.5707963267948966}, {0.5, 1000, 0.3}};
    long pts = 0, diffDir = 0, diffB = 0, imgs = 0, diffImg = 0;
    for (const V& v : vs) {
        const SpinTable T(v.a, v.rC, v.thC, kSpinChiCoarse, kSpinSCoarse, kSpinEdgeCoarse, nullptr, 0, kSpinMoving);
        if (!T.ok()) { check(false, "0.125.0: the coarse spin table is made"); continue; }
        const auto one = [&](double psi, double chi) {
            const SpinHit h = T.lookup(psi, chi);
            const Vec3 d = T.lookupDir(psi, chi);
            const double b = T.lookupB(psi, chi);
            pts++;
            if (!(d.x == h.dir.x && d.y == h.dir.y && d.z == h.dir.z)) diffDir++;
            if (!(b == h.b)) diffB++;
        };
        for (int i = 0; i <= 400; i++)
            for (int j = 0; j < 97; j++) one(3.2 * i / 400.0, 2 * kPi * j / 97.0 + 1e-3 * i);
        for (int j = 0; j < 500; j++) {                                    // at the edge: inside, outside, within the cut-off
            const double chi = 2 * kPi * (j + 0.37) / 500, e = T.edge(chi);
            for (const double x : {-1e-3, -1e-7, -1e-9, 0.0, 1e-9, 1e-7, 1e-3}) one(e + x, chi);
        }
        const SpinStars St(T);
        std::vector<SpinImage> im;
        for (int k = 0; k < 600; k++) {
            const double z = 1 - 2 * (k + 0.5) / 600, ph = k * 2.399963229728653, sn = std::sqrt(1 - z * z);
            im.clear();
            St.images(Vec3{sn * std::cos(ph), sn * std::sin(ph), z}, im);
            for (const SpinImage& q : im) {
                imgs++;
                const Vec3 a = T.lookup(q.psi, q.chi).dir, c = T.lookupDir(q.psi, q.chi);
                if (!(a.x == c.x && a.y == c.y && a.z == c.z) || !(T.lookup(q.psi, q.chi).b == T.lookupB(q.psi, q.chi))) diffImg++;
            }
        }
    }
    check(pts > 100000 && diffDir == 0 && diffB == 0, "0.125.0: SpinTable::lookupDir and lookupB = lookup()'s .dir and .b to the last bit (" + f(pts) + " points, " + f(diffDir) + " and " + f(diffB) + " differ)");
    check(imgs > 500 && diffImg == 0, "0.125.0: at every star image the two lookups agree to the last bit (" + f(imgs) + " images, " + f(diffImg) + " differ)");
    // the kept threads
    {
        std::vector<std::atomic<int>> hit(5000);
        for (std::atomic<int>& h : hit) h = 0;
        parallelFor(5000, [&](int k) { hit[static_cast<std::size_t>(k)]++; });
        bool once = true;
        for (const std::atomic<int>& h : hit) once = once && h.load() == 1;
        check(once, "0.125.0: parallelFor runs every job once");
        std::atomic<long> sum{0};
        parallelFor(16, [&](int a) { parallelFor(100, [&](int b) { sum += a * 100 + b; }); });   // (nested: each outer job runs an inner one)
        check(sum.load() == 1600L * 1599L / 2, "0.125.0: parallelFor inside a parallelFor job: every inner job once (" + f(sum.load()) + ")");
        std::atomic<long> tot{0};
        std::vector<std::thread> callers;
        for (int c = 0; c < 4; c++) callers.emplace_back([&tot, c] { for (int r = 0; r < 50; r++) parallelFor(200, [&tot, c](int k) { tot += c + k; }); });
        for (std::thread& t : callers) t.join();
        check(tot.load() == 50L * (4L * 19900L + 200L * 6L), "0.125.0: parallelFor from four threads at once: every job once (" + f(tot.load()) + ")");
#ifdef __linux__
        const auto threads = [] { long n = 0; if (std::FILE* fp = std::fopen("/proc/self/status", "r")) { char line[256]; while (std::fgets(line, sizeof line, fp)) if (!std::strncmp(line, "Threads:", 8)) n = std::atol(line + 8); std::fclose(fp); } return n; };
        // 0.126.0: counted from inside the jobs, while each call runs (a thread started per call shows there). Until 0.125.0 the count after the calls
        // had to equal the count before. On a slow build machine another test's thread ended in between (5 before, 4 after) and failed it.
        parallelFor(64, [](int) {});                                     // (the pool made first)
        const long before = threads();
        std::atomic<long> most{0};
        for (int r = 0; r < 300; r++)
            parallelFor(64, [&](int k) { if (k % 8 == 0) { const long n = threads(); long m = most.load(); while (n > m && !most.compare_exchange_weak(m, n)) {} } });
        check(most.load() > 0 && most.load() <= before, "0.125.0: 300 calls of parallelFor start no new threads (" + f(before) + " threads before, at most " + f(most.load()) + " during the calls)");
#endif
    }
}

int main() {
    if (const char* only = std::getenv("PL_BH_ONLY")) {             // (by hand: one of 0.79.0's tests)
        if (!std::strcmp(only, "audit0122")) { testAudit0122(); std::printf("blackhole_tests (audit0122): %d checks, %d failed\n", g_checks, g_failed); return g_failed ? 1 : 0; }
        if (!std::strcmp(only, "height")) { testDiscHeight(); testDiscHeightSpin(); testDiscWords(); }
        if (!std::strcmp(only, "streaks")) testStreaks();
        if (!std::strcmp(only, "real")) { testColourCorrection087(); testLimb087(); testReturning087(); }   // 0.87.0: the disc's real light
        if (!std::strcmp(only, "surface")) testDiscSurface();
        if (!std::strcmp(only, "lookfilm")) { testLooks(); testLookFilmLoad(); }   // 0.100.2
        if (!std::strcmp(only, "fix0982")) testKerrFixes0982();
        if (!std::strcmp(only, "fix0991")) testKerrFixes0991();
        if (!std::strcmp(only, "fix01014")) testKerrFixes01014();
        if (!std::strcmp(only, "fix01021")) testKerrTurningPoint01021();
        if (!std::strcmp(only, "audit01072")) { testRadialR4_01072(); testTone01072(); }   // 0.107.2
        if (!std::strcmp(only, "async01030")) testAsyncKeyed01030();
        if (!std::strcmp(only, "spinsurface")) testSpinSurface095();
        if (!std::strcmp(only, "tableline")) testSpinTableLine0100();
        if (!std::strcmp(only, "discspin")) testDiscSpin095();
        if (!std::strcmp(only, "carlson")) { testCarlsonStop095(); testAgmStop1103(); }
        if (!std::strcmp(only, "b0990")) { testTone(); testBlackHole0990(); }
        if (!std::strcmp(only, "b0998")) testBlackHole0998();
        if (!std::strcmp(only, "b0999")) testBlackHole0999();
        if (!std::strcmp(only, "b01061")) testBlackHole01061();
        if (!std::strcmp(only, "b01062")) testBlackHole01062();
        if (!std::strcmp(only, "b01063")) testBlackHole01063();
        if (!std::strcmp(only, "retro")) testRetroDisc0109();   // 0.109.0
        if (!std::strcmp(only, "eqpaper")) testEquationsPaper0101();   // 0.110.0 (by hand)
        if (!std::strcmp(only, "torque")) testReturningTorque0110();   // 0.110.0
        if (!std::strcmp(only, "surfmu")) testSurfaceEmission0110();   // 0.110.0
        if (!std::strcmp(only, "stars0125")) testStars0125();   // 0.126.0 (by hand)
        if (!std::strcmp(only, "hot")) { testHotModel(); testHotEmissivity(); testHotTransfer(); testHotSpectrum(); testHotColour(); }
        std::printf("%d checks, %d failed\n", g_checks, g_failed);
        return g_failed ? 1 : 0;
    }
    testCameraOutsideDisc094();
    testBlackHole0998();
    testBlackHole0999();
    testElliptic();
    testRadii();
    testLightPath();
    testIntegratorVsClosed();
    testCaptureEdge();
    testConservation();
    testShadow();
    testShift();
    testCameraShift();
    testRepeatedImages();
    testStars();
    testFlatLimit();
    testPresets();
    testPhotonOrbitCamera();
    testHoleView();
    testStarsFast();
    testStarCutAfterShift0983();
    testCameraNumbers();
    testLabSettings();
    testDiscFlux();
    testDiscNumbers();
    testDiscLight();
    testDiscRays();
    testDiscShift();
    testDiscTable();
    testDiscSettings();
    testSpinClosedForms();
    testSpinShadow();
    testSpinFarEdge();
    testSpinImages();
    testSpinShift();
    testSpinCamera();
    testSpinSymmetry();
    testSpinTable();
    testMino();
    testClosed();
    testMovingTable();
    testSpinLab();
    testLooks();
    testLookFilmLoad();
    testCameraMotion();
    testTrueLight();
    testGlare();
    testGlareA101291();
    testGas();
    testGasCard();
    testDiscHeight();
    testDiscHeightSpin();
    testDiscWords();
    testStreaks();
    testDiscSurface();
    testCarlsonStop095();
    testAgmStop1103();
    testSpinSurface095();
    testSpinTableLine0100();
    testDiscSpin095();
    testHotModel();
    testHotEmissivity();
    testHotTransfer();
    testHotSpectrum();
    testHotColour();
    testClosedTime();
    testKerrFixes0982();
    testKerrFixes0991();
    testKerrFixes01014();
    testKerrTurningPoint01021();
    testTimedOnRequest();
    testAllLight();
    testTone();
    testBlackHole0990();
    testColourCorrection087();
    testLimb087();
    testReturning087();
    testReturningTorque0110();   // 0.110.0
    testSurfaceEmission0110();   // 0.110.0
    testEquationsPaper0101();
    testAsyncKeyed01030();
    testBlackHole01061();
    testBlackHole01062();
    testBlackHole01063();
    testRadialR4_01072();
    testTone01072();
    testRetroDisc0109();
    testClockPacing0113();
    testAudit0122();
    testStars0125();   // 0.125.0
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

