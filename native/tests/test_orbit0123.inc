// 0.123.0: the accurate step made faster (orbit.saturn_real_fast fell to 8.4 frames a second on the owner's PC in 0.122.0). The speed-up must not change one bit of the
// result. The reference below is 0.122.0's accurateAccel and nbodyStepAccurateN, copied unchanged (renamed into this namespace): the app's step must give the same
// states bit for bit, with and without relativity, with the Earth-Moon split, the Sun's J2, Pluto, the four dwarf planets and the three asteroids.
namespace t0123 {
using namespace orbit;
using namespace units;
static void accurateAccel(int n, const double* gm, const Vec3* x, const Vec3* v, Vec3* a, bool gr, int emb, const Vec3& moon, bool sunJ2 = false) {
    // (0.36: two test particles, GM 0, do not pull on each other; the pair is skipped)
    for (int i = 0; i < n; i++) a[i] = Vec3{};
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++) {
            if (gm[i] == 0 && gm[j] == 0) continue;
            const Vec3 d = x[j] - x[i];
            const double r2 = dot(d, d), inv3 = 1.0 / (r2 * std::sqrt(r2));
            a[i] = a[i] + d * (gm[j] * inv3);
            a[j] = a[j] - d * (gm[i] * inv3);
        }
    Vec3 aN[kNBodyMax];                                    // the Newtonian point-mass pulls, for the 1PN terms that hold the other body's acceleration
    if (gr) for (int i = 0; i < n; i++) aN[i] = a[i];
    if (emb >= 0) {
        // The Earth and the Moon are pulled separately: the barycentre's acceleration is the GM-weighted mean of the pulls at the Earth's and the Moon's real places,
        // not the pull at the barycentre (the difference is the Sun's and planets' tide on the Earth-Moon pair). Every other body feels the Earth and the Moon at their
        // own places in return, so the total momentum stays exactly as in the point-mass sum.
        const double gE = kRealGMEarthAlone, gMoon = kRealGMMoon, gSum = gE + gMoon;
        const Vec3 xe = x[emb] - moon * (gMoon / gSum), xm = x[emb] + moon * (gE / gSum);
        for (int j = 0; j < n; j++) {
            if (j == emb) continue;
            const Vec3 de = x[j] - xe, dm = x[j] - xm, db = x[j] - x[emb];
            const double re = dot(de, de), rm = dot(dm, dm), rb = dot(db, db);
            const Vec3 pe = de * (1.0 / (re * std::sqrt(re))), pm = dm * (1.0 / (rm * std::sqrt(rm))), pb = db * (1.0 / (rb * std::sqrt(rb)));   // per unit GM of j
            const Vec3 diff = (pe * gE + pm * gMoon) * (1.0 / gSum) - pb;
            a[emb] = a[emb] + diff * gm[j];
            a[j] = a[j] - diff * gSum;
        }
    }
    if (sunJ2) {
        // 0.121.0: the Sun's J2 (Folkner et al. 2014, IPN Progress Report 42-196, sect. III.B, eq. (28) with n = 2 and eq. (29); written here as the gradient of the
        // potential -GM J2 R^2 P2(s) / r^3): a point mass at r from the Sun gets a = -(3/2) J2 GM_sun R^2 / r^4 [(1 - 5 s^2) r_hat + 2 s k], s = r_hat . k, k the Sun's pole.
        // The Sun takes the opposite pull times GM_i / GM_sun (eq. (29)), so the momentum is unchanged. The Sun's spin (Lense-Thirring) is left out.
        static const Vec3 k = sunPoleEcliptic();
        const double pre = 1.5 * kSunJ2 * gm[0] * kSunJ2Radius * kSunJ2Radius;
        for (int i = 1; i < n; i++) {
            const Vec3 r = x[i] - x[0];
            const double rr = std::sqrt(dot(r, r)), sk = dot(r, k) / rr;
            const Vec3 g = (r * ((1 - 5 * sk * sk) / rr) + k * (2 * sk)) * (-pre / (rr * rr * rr * rr));
            a[i] = a[i] + g;
            a[0] = a[0] - g * (gm[i] / gm[0]);
        }
    }
    if (gr) {
        // 0.121.0: the Einstein-Infeld-Hoffmann equations, the 1PN point-mass terms of every pair, beta = gamma = 1: Folkner, Williams, Boggs, Park & Kuchynka 2014, "The
        // Planetary and Lunar Ephemerides DE430 and DE431", IPN Progress Report 42-196, eq. (27) (the equations JPL's ephemerides integrate; data/jpl/folkner_2014...). For body A:
        //   sum_B GM_B (r_B - r_A) / r_AB^3 { -4/c^2 sum_{C!=A} GM_C / r_AC - 1/c^2 sum_{C!=B} GM_C / r_BC + v_A^2/c^2 + 2 v_B^2/c^2 - 4/c^2 v_A . v_B
        //                                   - 3/(2c^2) [(r_A - r_B) . v_B / r_AB]^2 + 1/(2c^2) (r_B - r_A) . a_B }
        //   + 1/c^2 sum_B GM_B / r_AB^3 [(r_A - r_B) . (4 v_A - 3 v_B)] (v_A - v_B) + 7/(2c^2) sum_B GM_B a_B / r_AB,
        // a_B the Newtonian point-mass acceleration (enough at this order, as the report says). The Newtonian term itself is above. With one body at rest this is the
        // Sun's Schwarzschild field of 0.29-0.120 (IERS 2010 eq. 10.12). The Earth-Moon barycentre enters as one point; test particles (GM 0) feel the terms and add none.
        const double c2 = kLightSpeed * kLightSpeed;
        double phi[kNBodyMax];
        for (int i = 0; i < n; i++) phi[i] = 0;
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++) {
                const double r = length(x[j] - x[i]);
                phi[i] += gm[j] / r; phi[j] += gm[i] / r;
            }
        for (int A = 0; A < n; A++) {
            Vec3 add;
            const double vA2 = dot(v[A], v[A]);
            for (int B = 0; B < n; B++) {
                if (B == A || gm[B] == 0) continue;
                const Vec3 d = x[B] - x[A];                   // r_B - r_A
                const double r2 = dot(d, d), r = std::sqrt(r2), inv3 = 1.0 / (r2 * r);
                const double nvB = -dot(d, v[B]) / r;          // (r_A - r_B) . v_B / r_AB
                const double br = -4 * phi[A] - phi[B] + vA2 + 2 * dot(v[B], v[B]) - 4 * dot(v[A], v[B]) - 1.5 * nvB * nvB + 0.5 * dot(d, aN[B]);
                add = add + d * (gm[B] * inv3 * br);
                add = add + (v[A] - v[B]) * (gm[B] * inv3 * -dot(d, v[A] * 4.0 - v[B] * 3.0));
                add = add + aN[B] * (3.5 * gm[B] / r);
            }
            a[A] = a[A] + add * (1.0 / c2);
        }
    }
}

static Vec3 moonAt(const Vec3* m3, double u) {
    const double l0 = 2 * (u - 0.5) * (u - 1), l1 = -4 * u * (u - 1), l2 = 2 * u * (u - 0.5);
    return m3[0] * l0 + m3[1] * l1 + m3[2] * l2;
}

static void refStep(int n, const double* gm, Vec3* x, Vec3* v, double h, bool gr, int emb, const Vec3* moon3, bool sunJ2) {
    // Gragg's modified midpoint rule with n_q = 2, 4, ..., 2 kGbsStages substeps, extrapolated to substep 0 in powers of the substep squared (Aitken-Neville):
    // E. Hairer, S. P. Norsett & G. Wanner, Solving Ordinary Differential Equations I, 2nd ed. (Springer 1993), section II.9.
    Vec3 tx[kGbsStages][kNBodyMax], tv[kGbsStages][kNBodyMax];
    const Vec3 noMoon{};
    for (int q = 0; q < kGbsStages; q++) {
        const int steps = 2 * (q + 1);
        const double sub = h / steps;
        Vec3 x0[kNBodyMax], v0[kNBodyMax], x1[kNBodyMax], v1[kNBodyMax], a[kNBodyMax];
        for (int i = 0; i < n; i++) { x0[i] = x[i]; v0[i] = v[i]; }
        accurateAccel(n, gm, x0, v0, a, gr, emb, moon3 ? moonAt(moon3, 0.0) : noMoon, sunJ2);
        for (int i = 0; i < n; i++) { x1[i] = x0[i] + v0[i] * sub; v1[i] = v0[i] + a[i] * sub; }
        for (int m = 1; m < steps; m++) {
            accurateAccel(n, gm, x1, v1, a, gr, emb, moon3 ? moonAt(moon3, double(m) / steps) : noMoon, sunJ2);
            for (int i = 0; i < n; i++) {
                const Vec3 nx = x0[i] + v1[i] * (2 * sub), nv = v0[i] + a[i] * (2 * sub);
                x0[i] = x1[i]; v0[i] = v1[i]; x1[i] = nx; v1[i] = nv;
            }
        }
        accurateAccel(n, gm, x1, v1, a, gr, emb, moon3 ? moonAt(moon3, 1.0) : noMoon, sunJ2);
        for (int i = 0; i < n; i++) { tx[q][i] = (x0[i] + x1[i] + v1[i] * sub) * 0.5; tv[q][i] = (v0[i] + v1[i] + a[i] * sub) * 0.5; }
        for (int p = q - 1; p >= 0; p--) {
            const double ratio = double(q + 1) / double(p + 1), f = 1.0 / (ratio * ratio - 1);
            for (int i = 0; i < n; i++) { tx[p][i] = tx[p + 1][i] + (tx[p + 1][i] - tx[p][i]) * f; tv[p][i] = tv[p + 1][i] + (tv[p + 1][i] - tv[p][i]) * f; }
        }
    }
    // The pulls are equal and opposite, so the total momentum and the motion of the centre of mass are exact properties of the flow; the extrapolation keeps them only to
    // rounding, which adds up over a long run (2e-12 of sum GM |v| in 300 years, measured). As in the Wisdom-Holman step, the Sun is put where the balance says.
    // 0.121.0: not with gr: the Einstein-Infeld-Hoffmann pulls keep the 1PN momentum (Folkner et al. 2014 eq. (3)), not sum GM v, so the Sun is stepped like every body.
    Vec3 p0, c0;
    double mt = 0;
    for (int i = 0; i < n; i++) { p0 = p0 + v[i] * gm[i]; c0 = c0 + x[i] * gm[i]; mt += gm[i]; }
    for (int i = 0; i < n; i++) { x[i] = tx[0][i]; v[i] = tv[0][i]; }
    if (gr) return;
    Vec3 p1, c1;
    for (int i = 1; i < n; i++) { p1 = p1 + v[i] * gm[i]; c1 = c1 + x[i] * gm[i]; }
    v[0] = (p0 - p1) * (1.0 / gm[0]);
    x[0] = (c0 + p0 * h - c1) * (1.0 / gm[0]);
}

// the app's 17 bodies in the accurate step's order (nbody.cpp kAccurateGM): the nine, the Pluto system, Ceres (with mass), Haumea, Makemake, Eris (test particles), Pallas, Vesta, Hygiea
static int packState(const NBodyState& s, double* gm, Vec3* x, Vec3* v) {
    for (int i = 0; i < kNBodies; i++) { gm[i] = kRealGM[i]; x[i] = s.x[i]; v[i] = s.v[i]; }
    gm[kNBodies] = kRealGMPluto; x[kNBodies] = s.px; v[kNBodies] = s.pv;
    for (int i = 0; i < kNBodyTest; i++) { gm[kNBodies + 1 + i] = i == 0 ? kRealGMCeres : 0.0; x[kNBodies + 1 + i] = s.dx[i]; v[kNBodies + 1 + i] = s.dv[i]; }
    for (int i = 0; i < kNBodyAst; i++) { gm[kNBodies + 1 + kNBodyTest + i] = kRealGMAsteroid[i]; x[kNBodies + 1 + kNBodyTest + i] = s.ax[i]; v[kNBodies + 1 + kNBodyTest + i] = s.av[i]; }
    return kNBodyMax;
}

static void testAccelParity0123() {
    const NBodyState s0 = nbodyStartState(true);
    check("0.123.0: the app's start state has the 17 bodies of the accurate step", s0.pluto && s0.dwarfs);
    for (const bool gr : {true, false}) {
        double gm[kNBodyMax]; Vec3 xa[kNBodyMax], va[kNBodyMax], xb[kNBodyMax], vb[kNBodyMax];
        const int n = packState(s0, gm, xa, va);
        for (int i = 0; i < n; i++) { xb[i] = xa[i]; vb[i] = va[i]; }
        bool same = true;
        double worst = 0;
        for (int k = 0; k < 400; k++) {                                   // 400 days, both ways of the clock (forwards, then 100 days back)
            const double h = k < 300 ? 86400.0 : -86400.0, jd = kNBodyRefJD + (k < 300 ? k : 600 - k);
            const Vec3 m3[3] = {moonGeocentricEllipse(jd), moonGeocentricEllipse(jd + 0.5 * h / 86400), moonGeocentricEllipse(jd + h / 86400)};
            nbodyStepAccurateN(n, gm, xa, va, h, gr, 3, m3, true);
            refStep(n, gm, xb, vb, h, gr, 3, m3, true);
            for (int i = 0; i < n; i++) worst = std::max(worst, length(xa[i] - xb[i]) / std::max(1.0, length(xb[i])));
        }
        same = std::memcmp(xa, xb, sizeof(Vec3) * std::size_t(n)) == 0 && std::memcmp(va, vb, sizeof(Vec3) * std::size_t(n)) == 0;
        check(std::string("0.123.0: the faster accurate step gives bit for bit 0.122.0's states over 400 days, 17 bodies, relativity ") + (gr ? "on" : "off") +
              " (largest relative difference " + std::to_string(worst) + ")", same && worst == 0);
    }
    // the speed on the build machine (printed, not checked: the owner's PC measures the frame rate, pc_tests.ps1)
    {
        double gm[kNBodyMax]; Vec3 x[kNBodyMax], v[kNBodyMax];
        const int n = packState(s0, gm, x, v);
        const Vec3 m3[3] = {moonGeocentricEllipse(kNBodyRefJD), moonGeocentricEllipse(kNBodyRefJD + 0.5), moonGeocentricEllipse(kNBodyRefJD + 1)};
        const int steps = 2000;
        auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < steps; k++) refStep(n, gm, x, v, 86400.0, true, 3, m3, true);
        const double tOld = msSince(t0);
        t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < steps; k++) nbodyStepAccurateN(n, gm, x, v, 86400.0, true, 3, m3, true);
        const double tNew = msSince(t0);
        std::printf("0.123.0 timing: the accurate step, 17 bodies, relativity on: %.1f us (0.122.0's code: %.1f us), %.2f times faster\n", 1e3 * tNew / steps, 1e3 * tOld / steps, tOld / tNew);
    }
}
}  // namespace t0123
