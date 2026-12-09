#include "blackhole/sky_card.h"
#include "blackhole/tone.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "blackhole/disc.h"
#include "blackhole/elliptic.h"
#include "blackhole/kerr.h"
#include "blackhole/kerr_closed.h"
#include "blackhole/lab.h"
#include "blackhole/looks.h"
#include "blackhole/low_priority.h"
#include "blackhole/spin.h"
#include "blackhole/spin_sky.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;
double msSince(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
}  // namespace

void skyCamera(render::Renderer2D::LensSky& L, double a, double r, double th) {
    const KerrMetric m = kerrMetric(a, r, th);
    const double rp = horizon(a);
    const float cam[4] = {static_cast<float>(a), static_cast<float>(r), static_cast<float>(std::cos(th)), static_cast<float>(std::sin(th))};
    const float met[4] = {static_cast<float>(m.alpha), static_cast<float>(m.omega), static_cast<float>(m.varpi), static_cast<float>(std::sqrt(m.rho2))};
    const float met2[4] = {static_cast<float>(std::sqrt(m.Delta)), static_cast<float>(rp), static_cast<float>(a * a / rp), static_cast<float>(rp + 1e-3)};
    std::copy(cam, cam + 4, L.skyCam); std::copy(met, met + 4, L.skyMet); std::copy(met2, met2 + 4, L.skyMet2);
    L.spin = a;
}

render::Renderer2D::LensSky skyProbeLens(const SkyCase& c) {
    render::Renderer2D::LensSky L;
    L.cx = c.w / 2.0; L.cy = c.h / 2.0; L.kRad = c.K;
    L.bend = true; L.kerrSky = true; L.sky = false;
    L.kO[0] = 0; L.kO[1] = 1; L.kO[2] = -1; L.kO[3] = 0;                 // e_theta up, e_phi left
    L.rIn = c.rIn; L.rOut = c.rOut;
    skyCamera(L, c.a, c.r, c.th);
    double l0, dl;                                                         // 0.58.0: the light check's colour table (skyLightCompare)
    L.discCol = &cardColourTable(L.discC, l0, dl);
    L.colLog0 = l0; L.colDlog = dl; L.colVersion = 1;
    L.allInvTsun = 1 / sunTeff();
    L.toneLw = kSkyToneLw;                                                 // 0.70.0: the camera curve's check (skyToneCompare)
    GasCard k;                                                             // 0.72.0: the moving gas at kSkyGasT (skyCompare: uMode 5)
    const Clump cl = skyGasClump(c);
    gasCard(true, c.a, &cl, kSkyGasT, k);                                  // 0.79.0: the streaks (gas.h) in place of 0.72's patches
    L.gas = true;
    std::copy(k.T, k.T + 4, L.gasT); std::copy(k.C, k.C + 4, L.gasC); std::copy(k.G, k.G + 4, L.gasG);
    std::copy(k.V, k.V + 32, L.strkV); std::copy(k.W, k.W + 8, L.strkW); std::copy(k.B, k.B + 4 * kStreakBins, L.strkB);
    { static int w = 0, h = 0; static const std::vector<float> atlas = streakField().atlas(w, h); L.streak = &atlas; L.streakW = w; L.streakH = h; }
    L.gasTau = k.tau; L.gasCam = 0;
    L.timeR[0] = static_cast<float>(0.8 * c.rIn); L.timeR[1] = static_cast<float>(1.25 * c.rOut);
    return L;
}

Clump skyGasClump(const SkyCase& c) { Clump k; k.a = c.a; k.rc = std::clamp(8.0, c.rIn, c.rOut); k.init(); return k; }

void skyLightCompare(const std::vector<float>& P, int w, int h, SkyLight out[2]) {
    out[0] = out[1] = SkyLight{};
    if (P.size() < static_cast<std::size_t>(32) * w * h) return;
    int nC; double l0d, dld;
    const std::vector<float>& tab = cardColourTable(nC, l0d, dld);
    const double u = std::ldexp(1.0, -24), l0 = static_cast<float>(l0d), dl = static_cast<float>(dld), lg = static_cast<float>(0.43429448);
    const double ua = static_cast<float>(1 / sunTeff());
    for (int m = 0; m < 2; m++)
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                const float* p = &P[(static_cast<std::size_t>(h + j) * 4 * w + static_cast<std::size_t>(m * w + i)) * 4];
                const double T = p[3];
                SkyLight& o = out[m];
                o.px++;
                if (!(T > 0)) { o.bad++; o.worst = 1e9; continue; }
                const double lnT = std::log(T), ulpLn = std::ldexp(1.0, std::ilogb(lnT) - 23);
                double c = (lnT * lg - l0) / dl;
                if (c < 0) continue;                                       // (below the table: no light on either side; T here is 10^3 K or more)
                c = std::min(c, nC - 1 - 0.001);
                const int k = static_cast<int>(c);
                const double f = c - k;
                double ref[3], top = 0, D = 0;
                const float* a = &tab[4 * static_cast<std::size_t>(k)];          // 0.99.0: (channels / Y, ln Y) per node (disc.h cardColourTable)
                const double lnY = a[3] + f * (a[7] - a[3]), Y = std::exp(lnY), L = std::max(std::fabs(static_cast<double>(a[3])), std::fabs(static_cast<double>(a[7])));
                for (int q = 0; q < 3; q++) {
                    ref[q] = Y * (a[q] + f * (a[4 + q] - a[q]));
                    top = std::max(top, ref[q]);
                    D = std::max(D, static_cast<double>(std::fabs(a[4 + q] - a[q])));
                }
                if (!(top > 0)) continue;
                D = D * Y / top + std::fabs(a[7] - a[3]);
                const double dc = (3 * ulpLn * lg + 4 * u * std::fabs(lnT * lg) + 2 * u * std::fabs(c * dl)) / dl;
                double lim = D * dc + (7 + 5 * L) * u;
                if (m == 1) {
                    const double y = kLumR * ref[0] + kLumG * ref[1] + kLumB * ref[2], q = T * ua, k4 = q * q * q * q / y;
                    for (double& v : ref) v *= k4;
                    top *= k4;
                    lim = 2 * lim + 15 * u;
                }
                lim *= 2;
                double e = 0;
                for (int q = 0; q < 3; q++) e = std::max(e, std::fabs(p[q] - ref[q]) / top);
                o.worst = std::max(o.worst, e / lim);
                if (e > lim) o.bad++;
            }
}

SkyLight skyToneCompare(const std::vector<float>& P, int w, int h) {
    SkyLight o;
    if (P.size() < static_cast<std::size_t>(32) * w * h) return o;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const float* p = &P[(static_cast<std::size_t>(h + j) * 4 * w + static_cast<std::size_t>(2 * w + i)) * 4];
            const double x = p[3];                                          // (the card's own input: its pow's rounding is not the curve's)
            o.px++;
            if (!(x > 0)) { o.bad++; o.worst = 1e9; continue; }
            const std::array<double, 3> ref = toneScaled({static_cast<double>(0.6f) * x, static_cast<double>(0.9f) * x, static_cast<double>(1.3f) * x}, kSkyToneLw);
            double e = 0;
            for (int q = 0; q < 3; q++) e = std::max(e, std::fabs(p[q] - ref[static_cast<std::size_t>(q)]));
            o.worst = std::max(o.worst, e / kSkyToneLimit);
            if (e > kSkyToneLimit) o.bad++;
        }
    return o;
}

// 0.57.2: the reference (traceClosed at every pixel's centre, the ends, each pixel's distance from the edge) apart from the comparison: it needs no probe, so
// the start-up check makes it on a thread of its own while the card draws (blackhole_view.cpp skyReady), and the frame only compares
SkyRef skyReference(const SkyCase& c) {
    SkyRef R;
    const auto t0 = std::chrono::steady_clock::now();
    const int w = c.w, h = c.h, n = w * h;
    const Camera cam{c.r, c.th, 0};
    const double cx = std::round(w / 2.0), cy = h - std::round(h / 2.0);
    std::vector<ClosedEnd>& ref = R.ref;
    std::vector<signed char>& kind = R.kind;
    ref.resize(static_cast<std::size_t>(n));
    kind.resize(static_cast<std::size_t>(n));
    const auto row = [&](int j) {
        for (int i = 0; i < w; i++) {
            const double ox = i + 0.5 - cx, oy = j + 0.5 - cy, d = std::hypot(ox, oy), th = std::min(d / c.K, kPi);
            const double chi = std::atan2(d > 0 ? -ox / d : 0, d > 0 ? oy / d : 1);
            const ClosedEnd e = traceClosed(c.a, cam, lookAt(th, chi), kClosedCross, true);   // 0.72.0: with phi and t (the moving gas)
            ref[static_cast<std::size_t>(j * w + i)] = e;
            kind[static_cast<std::size_t>(j * w + i)] = static_cast<signed char>(e.kind == RayEnd::Sky ? 1 : e.kind == RayEnd::Horizon ? 2 : 0);
        }
    };
    if (n > 20000) parallelFor(h, row);                                    // (the full-size pictures of the tests)
    else for (int j = 0; j < h; j++) row(j);
    const auto edgeDist = [&](int i, int j) {
        const int k0 = kind[static_cast<std::size_t>(j * w + i)];
        double best = 12;
        for (int jj = std::max(0, j - 12); jj <= std::min(h - 1, j + 12); jj++)
            for (int ii = std::max(0, i - 12); ii <= std::min(w - 1, i + 12); ii++)
                if (kind[static_cast<std::size_t>(jj * w + ii)] != k0) best = std::min(best, std::hypot(ii - i, jj - j) - 0.5);
        return best;
    };
    std::vector<float>& edge = R.edge;
    edge.resize(static_cast<std::size_t>(n));
    const auto edgeRow = [&](int j) { for (int i = 0; i < w; i++) edge[static_cast<std::size_t>(j * w + i)] = static_cast<float>(edgeDist(i, j)); };
    if (n > 20000) parallelFor(h, edgeRow);
    else for (int j = 0; j < h; j++) edgeRow(j);
    R.ms = msSince(t0);
    return R;
}

SkyCompare skyCompare(const SkyCase& c, const std::vector<float>& P, double dirLimit, double rLimit) {
    if (P.size() < static_cast<std::size_t>(16) * c.w * c.h) return SkyCompare{};
    return skyCompare(c, skyReference(c), P, dirLimit, rLimit);
}

SkyCompare skyCompare(const SkyCase& c, const SkyRef& R, const std::vector<float>& P, double dirLimit, double rLimit) {
    SkyCompare m;
    const auto t0 = std::chrono::steady_clock::now();
    const int w = c.w, h = c.h, n = w * h;
    if (P.size() < static_cast<std::size_t>(16) * n || R.ref.size() != static_cast<std::size_t>(n)) return m;
    const std::vector<ClosedEnd>& ref = R.ref;
    const std::vector<signed char>& kind = R.kind;
    const std::vector<float>& edge = R.edge;
    const bool dump = std::getenv("PL_BH_SKYDUMP") != nullptr;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const std::size_t q = static_cast<std::size_t>(j * w + i);
            const ClosedEnd& e = ref[q];
            const float* p1 = &P[(static_cast<std::size_t>(j) * 4 * w + i) * 4];               // (dir, xpx)
            const float* p2 = &P[(static_cast<std::size_t>(j) * 4 * w + w + i) * 4];           // (order, r, g, xpx)
            const float* p3 = &P[(static_cast<std::size_t>(j) * 4 * w + 2 * w + i) * 4];       // (kind, b, q, sub)
            m.px++;
            if (kind[q] == 0) { m.refLost++; continue; }
            const int gk = static_cast<int>(std::lround(p3[0]));
            if (gk == 0) {
                m.lost++;
                if (dump) std::printf("SKYLOST %s i=%d j=%d sub=%d refsub=%d b=%.6g q=%.6g gb=%.6g gq=%.6g edge=%.1f\n", c.name, i, j, static_cast<int>(p3[3]), e.radial, e.b, e.q, p3[1], p3[2], edge[q]);
                continue;
            }
            const double ed = edge[q];
            if (gk != kind[q]) {
                m.ends++;
                if (ed > 1.5) { m.endsFar++; m.endsFarPx = std::max(m.endsFarPx, ed);
                    if (dump) std::printf("SKYENDS %s i=%d j=%d kind=%d refkind=%d sub=%d refsub=%d b=%.6g q=%.6g edge=%.1f\n", c.name, i, j, gk, kind[q], static_cast<int>(p3[3]), e.radial, e.b, e.q, ed); }
                continue;
            }
            m.b = std::max(m.b, std::fabs(p3[1] - e.b) / std::max(1.0, std::fabs(e.b)));
            if (gk == 1) {
                m.sky++;
                const Vec3 g{p1[0], p1[1], p1[2]};
                const double ang = std::atan2(length(cross(g, e.dir)), dot(g, e.dir));
                if (ed >= 2) {
                    m.dir = std::max(m.dir, ang);
                    if (ang > dirLimit) { m.dirBad++; m.dirBadFar = std::max(m.dirBadFar, ed);
                        if (dump) std::printf("SKYDIRBAD %s i=%d j=%d ang=%.3g sub=%d refsub=%d b=%.6g q=%.6g edge=%.1f\n", c.name, i, j, ang, static_cast<int>(p3[3]), e.radial, e.b, e.q, ed); }
                } else m.dirNear = std::max(m.dirNear, ang);
            }
            // 0.56.2: every crossing of the disc's plane the reference makes (up to four) at a radius in [rIn, rOut] on either side: 1/u within rLimit
            if (ed >= 2) {
                const float* p4 = &P[(static_cast<std::size_t>(j) * 4 * w + 3 * w + i) * 4];   // (u0..u3)
                for (int k = 0; k < 4; k++) {
                    const bool rk = k < e.nCross && e.u[k] > 0, gIn = p4[k] > 0 && 1 / p4[k] >= c.rIn && 1 / p4[k] <= c.rOut;
                    const bool rIn = rk && 1 / e.u[k] >= c.rIn && 1 / e.u[k] <= c.rOut;
                    if (!rIn && !(gIn && (gk == 1 || k < e.nCross))) continue;
                    const double rr = rk ? 1 / e.u[k] : 0, rel = rk && p4[k] > 0 ? std::fabs(1 / p4[k] - rr) / rr : 1;
                    m.u = std::max(m.u, rel);
                    if (rel > rLimit) { m.uBad++;
                        if (dump) std::printf("SKYUBAD %s i=%d j=%d k=%d r=%.6g gr=%.6g sub=%d refsub=%d b=%.6g q=%.6g edge=%.1f\n", c.name, i, j, k, rr, p4[k] > 0 ? 1 / p4[k] : 0.0, static_cast<int>(p3[3]), e.radial, e.b, e.q, ed); }
                }
            }
            // the disc's first image in [rIn, rOut]
            int ro = -1;
            double rr = 0;
            for (int k = 0; k < e.nCross && k < 4; k++) { const double r = 1 / e.u[k]; if (e.u[k] > 0 && r >= c.rIn && r <= c.rOut) { ro = k; rr = r; break; } }
            const int go = static_cast<int>(std::lround(p2[0]));
            if (ro < 0 && go < 0) continue;
            m.discPx++;
            if (ro != go) {
                const double rel = ro >= 0 ? std::min(std::fabs(rr - c.rIn), std::fabs(rr - c.rOut)) / rr
                                           : std::min(std::fabs(p2[1] - c.rIn), std::fabs(p2[1] - c.rOut)) / std::max(1.0, static_cast<double>(p2[1]));
                m.discWrong++;
                m.discWrongFar = std::max(m.discWrongFar, ed);
                if (ed >= 2 && rel > rLimit) m.discWrongOut++;   // (a radius within rLimit of the disc's edge is within the radius's own limit)
                if (dump && ed >= 2 && rel > rLimit) std::printf("SKYDISCWRONG %s i=%d j=%d order=%d reforder=%d r=%.6g gr=%.6g b=%.6g q=%.6g edge=%.1f\n", c.name, i, j, go, ro, rr, static_cast<double>(p2[1]), e.b, e.q, ed);
                m.discWrongEdge = std::min(m.discWrongEdge, rel);
                continue;
            }
            // 0.72.0: the moving gas (uMode 5, the probe's upper row, its fourth w columns): phi and t at the first disc image against traceClosed's (2 pixels
            // or more from the edge), and the card's factor and clump at the card's own r, phi, t against gas.cpp's in double
            if (P.size() >= static_cast<std::size_t>(32) * w * h) {
                const float* p5 = &P[(static_cast<std::size_t>(h + j) * 4 * w + 3 * w + i) * 4];
                if (p5[1] >= 0 && ro >= 0 && ed >= 2) {
                    m.timePx++;
                    const double dphi = std::fabs(std::remainder(p5[0] - e.phi[ro], 2 * kPi)), dt = std::fabs(p5[1] - e.t[ro]) / std::max(1.0, e.t[ro]);
                    m.phi = std::max(m.phi, dphi); m.t = std::max(m.t, dt);
                    if (dphi > kSkyPhiLimit || dt > kSkyTLimit) { m.timeBad++;
                        if (dump) std::printf("SKYTIMEBAD %s i=%d j=%d dphi=%.3g dt=%.3g phi=%.6g t=%.6g gphi=%.6g gt=%.6g k=%d b=%.6g q=%.6g sub=%d\n", c.name, i, j, dphi, dt, e.phi[ro], e.t[ro], p5[0], p5[1], ro, e.b, e.q, e.radial); }
                }
                if (p5[1] >= 0) {
                    const Clump cl = skyGasClump(c);
                    const double rc = std::clamp(static_cast<double>(p2[1]), c.rIn, c.rOut), te = kSkyGasT - static_cast<double>(p5[1]);
                    const double f = streakField().factor(rc, p5[0], te, c.a), n = cl.density(rc, p5[0], te);   // (0.79.0: the streaks)
                    const double df = std::fabs(p5[2] - f) / f, dn = std::fabs(p5[3] - n);
                    m.gasPx++;
                    m.gas = std::max(m.gas, std::max(df, dn));
                    if (df > kSkyGasLimit || dn > kSkyGasLimit) { m.gasBad++;
                        if (dump) std::printf("SKYGASBAD %s i=%d j=%d df=%.3g dn=%.3g f=%.6g n=%.6g\n", c.name, i, j, df, dn, f, n); }
                }
            }
            const double dr = std::fabs(p2[1] - rr) / rr, dg = std::fabs(p2[2] - discShiftKerr(rr, e.b, c.a)) / discShiftKerr(rr, e.b, c.a);
            if (ed >= 2) { m.r = std::max(m.r, dr); m.g = std::max(m.g, dg); if (dr > rLimit || dg > rLimit) { m.rBad++;
                if (dump) std::printf("SKYRBAD %s i=%d j=%d dr=%.3g dg=%.3g r=%.6g b=%.6g q=%.6g edge=%.1f\n", c.name, i, j, dr, dg, rr, e.b, e.q, ed); } }
        }
    m.ms = R.ms + msSince(t0);
    return m;
}

std::string skyCompareText(const SkyCase& c, const SkyCompare& m) {
    char b[1100];
    std::snprintf(b, sizeof b, "case=%s a=%g dist=%g th=%.5f px=%ld sky=%ld ends=%ld endsfar=%ld endsfarpx=%.1f lost=%ld reflost=%ld dir=%.2e dirnear=%.2e dirbad=%ld "
                  "dirbadfar=%.1f b=%.2e discpx=%ld discwrong=%ld discwrongfar=%.1f discwrongedge=%.2e discwrongout=%ld r=%.2e g=%.2e rbad=%ld u=%.2e ubad=%ld "
                  "timepx=%ld phi=%.2e t=%.2e timebad=%ld gaspx=%ld gas=%.2e gasbad=%ld",
                  c.name, c.a, c.r, c.th, m.px, m.sky, m.ends, m.endsFar, m.endsFarPx, m.lost, m.refLost, m.dir, m.dirNear, m.dirBad, m.dirBadFar, m.b, m.discPx,
                  m.discWrong, m.discWrongFar, m.discWrongEdge, m.discWrongOut, m.r, m.g, m.rBad, m.u, m.uBad, m.timePx, m.phi, m.t, m.timeBad, m.gasPx, m.gas, m.gasBad);
    return b;
}

// 0.100.2: the "film" case is a far view kept as a geometry after the Film look's removal: spin 0.6, the camera at 74.1 M and 86.56 degrees from the spin
// axis, the disc from 9.26 to 18.70 M (J15, arXiv:1502.03808v2: section 4.1.1 p. 26 and Figure 13's caption p. 24; the numbers the Film look had)
constexpr SkyCase kFarView{"film", 0.6, 74.1, 86.56 * kPi / 180, kSkyCheckW, kSkyCheckH, kSkyCheckH / (30 * kPi / 180), 9.26, 18.70};
const SkyCase& skyCheckCase(int k) {
    static const SkyCase cases[2] = {{"benchmark", 0.9, 20, 80 * kPi / 180, kSkyCheckW, kSkyCheckH, kSkyCheckH / (60 * kPi / 180), 2.32, 30}, kFarView};
    return cases[k == 0 ? 0 : 1];
}

SkyCheck skyCheckOf(const std::vector<float>* probes[2], const SkyRef* refs) {
    SkyCheck c;
    const auto t0 = std::chrono::steady_clock::now();
    c.ok = true;
    double refMs = 0;
    for (int k = 0; k < 2; k++) {
        const SkyCase& cs = skyCheckCase(k);
        c.m[k] = refs ? skyCompare(cs, refs[k], *probes[k], kSkyDirLimit, kSkyRLimit) : skyCompare(cs, *probes[k], kSkyDirLimit, kSkyRLimit);
        if (refs) refMs += refs[k].ms;
        const SkyCompare& m = c.m[k];
        std::string bad;
        if (m.px != static_cast<long>(cs.w) * cs.h) bad = "no probe picture";
        else if (m.lost > 0) bad = std::to_string(m.lost) + " rays lost";
        else if (m.endsFar > 0) bad = std::to_string(m.endsFar) + " pixels end elsewhere away from the shadow's edge";
        else if (m.dirBad > 0) bad = "the far direction off by " + std::to_string(m.dir) + " rad";
        else if (m.b > 1e-4) bad = "b off by " + std::to_string(m.b);
        else if (m.rBad > 0) bad = "the disc's radius or shift off by " + std::to_string(std::max(m.r, m.g));
        else if (m.timePx == 0 || m.gasPx == 0) bad = "no moving-gas probe";                                   // 0.72.0
        else if (m.timeBad > 0) bad = "the light's travel time or azimuth off (" + std::to_string(m.timeBad) + " pixels)";
        else if (m.gasBad > 0) bad = "the moving gas's light off (" + std::to_string(m.gasBad) + " pixels)";
        SkyLight L[2];
        skyLightCompare(*probes[k], cs.w, cs.h, L);                        // 0.58.0: the light, both modes (summed over the two cases)
        for (int q = 0; q < 2; q++) { c.light[q].px += L[q].px; c.light[q].bad += L[q].bad; c.light[q].worst = std::max(c.light[q].worst, L[q].worst); }
        if (bad.empty() && (L[0].px != static_cast<long>(cs.w) * cs.h || L[1].px != static_cast<long>(cs.w) * cs.h)) bad = "no light probe";
        else if (bad.empty() && (L[0].bad > 0 || L[1].bad > 0))
            bad = "the disc's light off (" + std::to_string(L[0].bad) + " eye, " + std::to_string(L[1].bad) + " all light pixels over their limit)";
        const SkyLight T = skyToneCompare(*probes[k], cs.w, cs.h);         // 0.70.0: the camera curve
        c.tone.px += T.px; c.tone.bad += T.bad; c.tone.worst = std::max(c.tone.worst, T.worst);
        if (bad.empty() && T.px != static_cast<long>(cs.w) * cs.h) bad = "no curve probe";
        else if (bad.empty() && T.bad > 0) bad = "the camera curve off (" + std::to_string(T.bad) + " pixels over its limit)";
        if (!bad.empty() && c.ok) { c.ok = false; c.why = std::string("the start-up check on this graphics card failed (") + cs.name + ": " + bad + ")"; }
    }
    c.ms = msSince(t0) + refMs;
    return c;
}

// ---- tests ----
namespace {
double ellE(double s, double c, double kc2) {                          // E(phi | m), any phi in (-pi, pi] (as kerr_closed.cpp's nearR2)
    const double j = 1 - kc2, as = std::fabs(s), c2 = c * c, d2 = c2 + kc2 * s * s;
    double E = as * carlsonRF(c2, d2, 1) - j / 3 * as * as * as * carlsonRJ(c2, d2, 1, 1);
    if (c < 0) E = 2 * (carlsonRF(0, kc2, 1) - j / 3 * carlsonRJ(0, kc2, 1, 1)) - E;
    return s < 0 ? -E : E;
}
}  // namespace

void skyCompareHook(render::Renderer2D& R) {
    render::KerrSky& K = R.kerrSky();
    struct NoSteps : render::KerrSteps { void begin(const std::string&) override {} void end(const std::string&, const std::string&) override {} } steps;
    std::string why;
    for (int st = 0; st < render::KerrSky::kStages; st++)
        for (int t = 0;; t++) {                                       // (0.69.0: on Vulkan a stage is made on a thread: asked again until made)
            if (!K.build(st, &steps, why) || t > 6000) { std::printf("PLBHSKYNONE why=%s\n", why.c_str()); return; }
            if (!K.building()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    std::printf("PLBHSKYBUILD tinyms=%.1f mathms=%.1f wholems=%.1f id=%s\n", K.buildMs(0), K.buildMs(1), K.buildMs(2), render::kerrSkyShaderId().c_str());
    // 0.100.2 (PL_BH_SKYREST, check_blackhole.py part skyfull): only the checks after this hook (the exposures, the camera at rest). It replaces PL_BH_SKYFULL,
    // the Film look's hole at a whole window's size, gone with the look
    if (std::getenv("PL_BH_SKYREST")) return;
    // 1. the elliptic functions: R_F, R_J, R_C on arguments over 12 decades, am(u | m) for m from -4 to 1 - 1e-6, F, Pi (n < 1, and n > 1 on both sides of the
    //    pole), E for amplitudes over (-pi, pi]. Errors relative to the value (am: absolute, over 1 + |u|); Pi's error relative to max(|Pi|, |F|) (near the
    //    pole Pi's own size is the log's, which the antiderivative carries exactly; its single-precision rounding is that of the terms)
    {
        std::vector<float> in;
        std::vector<double> ref;
        const double xs[] = {0, 1e-9, 1e-5, 0.02, 0.3, 1, 2.5, 40, 1e3};
        for (double x : xs) for (double y : {1e-6, 0.4, 1.0, 7.0}) for (double z : {0.0, 1.0, 3.0}) for (double p : {1e-3, 0.5, 1.0, 9.0}) {
            if (x + z == 0) continue;
            in.insert(in.end(), {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), static_cast<float>(p), 0, 1, 0, 1, 1, 0, 0, 0});
            ref.insert(ref.end(), {carlsonRF(x, y, z), carlsonRJ(x, y, z, p), carlsonRC(x, y), 0, 0, 0, 0, 0});
        }
        const int nRC = static_cast<int>(ref.size() / 8);
        for (double kc2 : {1e-6, 1e-3, 0.2, 0.7, 0.999, 1.0, 1.5, 5.0})
            for (int iu = 0; iu <= 40; iu++) {
                const double u = -12 + 24.0 * iu / 40;
                for (int ip = 0; ip < 12; ip++) {
                    const double ph = -kPi + 2 * kPi * (ip + 0.37) / 12, s = std::sin(ph), c = std::cos(ph);
                    for (double n : {-3.0, 0.4, 0.97, 1.6, 4.0, 1 + 1e-6, 1 + 1e-9}) {   // (0.99.9: n just above 1, nc = 1 - n exact: case (3)'s r+ at large alpha)
                        if (iu % 8 != 0) { if (ip > 0 || n != 0.4) continue; }   // (am on the fine u grid; the integrals on the coarse one)
                        in.insert(in.end(), {1, 1, 1, 1, static_cast<float>(n), static_cast<float>(1 - n), static_cast<float>(s), static_cast<float>(c),
                                             static_cast<float>(kc2), static_cast<float>(u), 0, 0});
                        ref.insert(ref.end(), {0, 0, 0, kc2 <= 1 && kc2 >= 1 ? u : jacobiAm(u, kc2), ellFang(s, c, kc2), ellPiang(n, s, c, kc2), ellE(s, c, kc2), ellKc(kc2)});
                    }
                }
            }
        std::vector<float> out;
        R.skyMath(in, out);
        double e[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        const char* names[8] = {"rf", "rj", "rc", "am", "f", "pi", "e", "k"};
        const int n = static_cast<int>(ref.size() / 8);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 8; k++) {
                if ((i < nRC) != (k < 3)) continue;
                const double r = ref[static_cast<std::size_t>(8 * i + k)], g = out[static_cast<std::size_t>(8 * i + k)];
                if (!std::isfinite(r)) continue;
                double d;
                if (k == 3) d = std::fabs(g - r) / (1 + std::fabs(in[static_cast<std::size_t>(12 * i + 9)]));
                else if (k == 5) d = std::fabs(g - r) / std::max({std::fabs(r), std::fabs(ref[static_cast<std::size_t>(8 * i + 4)]), 1e-30});
                else d = std::fabs(g - r) / std::max(std::fabs(r), 1e-30);
                e[k] = std::max(e[k], std::isfinite(d) ? d : 1.0);
                if (std::getenv("PL_BH_SKYMATHDUMP") && d > 1e-5) std::printf("SKYMATHBAD k=%d kc2=%g u=%g n=%g s=%g c=%g ref=%.9g got=%.9g\n", k, in[12 * i + 8], in[12 * i + 9], in[12 * i + 4], in[12 * i + 6], in[12 * i + 7], r, g);
            }
        std::printf("PLBHSKYMATH n=%d", n);
        for (int k = 0; k < 8; k++) std::printf(" %s=%.2e", names[k], e[k]);
        std::printf("\n");
    }
    // 2. pictures per pixel against traceClosed in double: the benchmark's case, the far view ("film"), spin 0.99 close in, a camera in the disc's plane
    {
        const SkyCase cases[] = {{"benchmark", 0.9, 20, 80 * kPi / 180, 320, 200, 200 / (90 * kPi / 180), 2.32, 30},
                                 {"film", kFarView.a, kFarView.r, kFarView.th, 320, 200, 200 / (30 * kPi / 180), kFarView.rIn, kFarView.rOut},
                                 {"top", kSpinTop, 6, 1.4, 320, 200, 200 / (120 * kPi / 180), 1.46, 30},
                                 {"plane", 0.9, 20, kPi / 2, 320, 200, 200 / (60 * kPi / 180), 2.32, 30}};
        for (const SkyCase& c : cases) {
            std::vector<float> probe;
            R.skyProbe(skyProbeLens(c), c.w, c.h, false, &probe);
            const SkyCompare m = skyCompare(c, probe, kSkyDirLimit, kSkyRLimit);
            std::printf("PLBHSKYPIC %s\n", skyCompareText(c, m).c_str());
        }
    }
    // 0.99.1, the grazing thick disc's moving gas (test_blackhole.cpp testKerrFixes0991 part 2): the feeding preset at the top spin, 20 M, 5 degrees above the
    // plane (toneCompare's thick99), with its surface. Counted: pixels whose first disc image (the card's order = traceClosed's, at its surface hit's R,
    // kerr_closed.h gasTimedRadius, 1e-3 or more inside the disc and the timed radii) has its plane crossing outside the timed radii (graze), those the card
    // left untimed (miss: uMode 5's t < 0, 0.99.0's rule), and any probe value not finite (nan). The limits, fixed before looking: graze > 0, miss 0, nan 0.
    {
        Settings s = settingsDefaults();
        applyPreset(s, kFeedingKey);
        setSpin(s, kSpinTop);
        const SkyCase c{"graze", s.spin, 20, 85 * kPi / 180, 320, 200, 200 / (60 * kPi / 180), discInner(s.spin), s.outer};
        DiscPhys P; P.massSun = s.massSun; P.lEdd = s.feed; P.aSigned = s.spin;
        const HeightTable ht = heightTable(P);
        DiscGeom g;
        g.rIn = c.rIn; g.rOut = c.rOut; g.height = &ht;
        render::Renderer2D::LensSky L = skyProbeLens(c);
        L.hgt = &ht.h;
        L.hgtR[0] = static_cast<float>(ht.ln0); L.hgtR[1] = static_cast<float>(ht.dln); L.hgtR[2] = static_cast<float>(ht.h.size()); L.hgtR[3] = 1; L.hgtC = static_cast<float>(ht.cosMax);
        L.hgtVersion = 0x991u;                                                // (even: never a lab table's, blackhole_view.cpp heightFields sets the low bit)
        std::vector<float> probe;
        R.skyProbe(L, c.w, c.h, false, &probe);
        long graze = 0, miss = 0, nan = 0;
        // 0.106.3: every timed first image with a surface hit (not only the grazing ones), 2 pixels or more from its edge: the card's phi and t (uMode 5) against traceClosed's at the hit
        // (both its radial and its polar part there; the card took the polar part at the plane's crossing until 0.106.2). hits: such pixels, worst: the
        // largest relative t and absolute phi differences, tOver: those over the moving gas's limits of 0.72.0 (sky_card.h kSkyTLimit, kSkyPhiLimit)
        long hits = 0, tOver = 0;
        double worstT = 0, worstPhi = 0;
        for (float v : probe) if (!std::isfinite(v)) nan++;
        const int w = c.w, h = c.h;
        const double lo = L.timeR[0], hi = L.timeR[1], cx = std::round(w / 2.0), cy = h - std::round(h / 2.0);
        const Camera cam{c.r, c.th, 0};
        const auto inside = [](double r, double a, double b) { return r >= a * (1 + 1e-3) && r <= b * (1 - 1e-3); };
        if (probe.size() >= static_cast<std::size_t>(32) * w * h)
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) {
                    const double ox = i + 0.5 - cx, oy = j + 0.5 - cy, d = std::hypot(ox, oy), th = std::min(d / c.K, kPi);
                    const double chi = std::atan2(d > 0 ? -ox / d : 0, d > 0 ? oy / d : 1);
                    const ClosedEnd e = traceClosed(c.a, cam, lookAt(th, chi), kClosedCross, true, &g);
                    int ro = -1;
                    for (int k = 0; k < e.nCross && k < 4; k++) { const double r = gasTimedRadius(e, k); if (r >= c.rIn && r <= c.rOut) { ro = k; break; } }
                    if (ro < 0 || ro >= kSurfaceOrders || !(e.uS[ro] > 0)) continue;
                    const double R = gasTimedRadius(e, ro), rx = 1 / e.u[ro];
                    const float* p2 = &probe[(static_cast<std::size_t>(j) * 4 * w + w + i) * 4];
                    const float* p5 = &probe[(static_cast<std::size_t>(h + j) * 4 * w + 3 * w + i) * 4];
                    if (!inside(R, c.rIn, c.rOut) || !inside(R, lo, hi)) continue;
                    if (std::lround(p2[0]) != ro || std::fabs(p2[1] / R - 1) > 1e-3) continue;   // (the same image at the same place on the card)
                    bool inner = i >= 2 && j >= 2 && i + 2 < w && j + 2 < h;   // (2 pixels or more from the image's edge on the card, as the 0.72.0 limits)
                    for (int dj = -2; inner && dj <= 2; dj++)
                        for (int di = -2; inner && di <= 2; di++) inner = std::lround(probe[(static_cast<std::size_t>(j + dj) * 4 * w + w + i + di) * 4]) == ro;
                    if (p5[1] >= 0 && e.timed && inner) {
                        const double dT = std::fabs(p5[1] / e.t[ro] - 1), dP = std::fabs(std::remainder(p5[0] - e.phi[ro], 2 * kPi));
                        hits++; worstT = std::max(worstT, dT); worstPhi = std::max(worstPhi, dP);
                        if (dT > kSkyTLimit || dP > kSkyPhiLimit) tOver++;
                    }
                    if (rx >= lo && rx <= hi) continue;
                    graze++;
                    if (!(p5[1] >= 0)) miss++;
                }
        std::printf("PLBHSKYGRAZE case=%s a=%g dist=%g graze=%ld miss=%ld nan=%ld px=%zu hits=%ld worstt=%.4g worstphi=%.4g tover=%ld\n", c.name, c.a, c.r, graze, miss, nan,
                    probe.size() / 4, hits, worstT, worstPhi, tOver);
    }
    {   std::vector<float> a, b;
        R.skyProbe(skyProbeLens(skyCheckCase(0)), kSkyCheckW, kSkyCheckH, false, &a);
        R.skyProbe(skyProbeLens(skyCheckCase(1)), kSkyCheckW, kSkyCheckH, false, &b);
        const std::vector<float>* p[2] = {&a, &b};
        const SkyCheck c = skyCheckOf(p);
        std::printf("PLBHSKYCHECK ok=%d ms=%.1f why=%s\n", c.ok ? 1 : 0, c.ms, c.ok ? "-" : c.why.c_str());
        for (int k = 0; k < 2; k++) std::printf("PLBHSKYCHECKCASE %s\n", skyCompareText(skyCheckCase(k), c.m[k]).c_str());
        std::printf("PLBHSKYCHECKLIGHT eyepx=%ld eyebad=%ld eyeworst=%.3f allpx=%ld allbad=%ld allworst=%.3f\n", c.light[0].px, c.light[0].bad, c.light[0].worst,
                    c.light[1].px, c.light[1].bad, c.light[1].worst);
        std::printf("PLBHSKYCHECKTONE px=%ld bad=%ld worst=%.3f\n", c.tone.px, c.tone.bad, c.tone.worst);   // 0.70.0: the camera curve
    }
    std::fflush(stdout);
}

}  // namespace blackhole
