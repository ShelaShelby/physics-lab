// Tests for "Planet physics: Real" (orbit/nbody.*): independent checks of the integrator, the conserved quantities and the clock. Prints the real numbers.
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "au_legacy.h"
#include "orbit/ephem_table.h"
#include "orbit/moon_elp.h"
#include "orbit/nbody.h"
#include "orbit/solar_system.h"
#include "orbit/units.h"

using namespace orbit;

static int g_checks = 0, g_failed = 0;
static void check(const std::string& name, bool ok) { g_checks++; if (!ok) { g_failed++; std::printf("FAIL %s\n", name.c_str()); } }

static const double kYearS = 365.25 * 86400;      // Julian year
static double msSince(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }

// ---- an independent exact two-body (Kepler) solution: the relative orbit with mu = GM1 + GM2, started at perihelion ----
static Vec3 keplerRel(double a, double e, double mu, double t, Vec3* vel) {
    const double n = std::sqrt(mu / (a * a * a)), M = n * t;
    double E = M;
    for (int i = 0; i < 100; i++) E -= (E - e * std::sin(E) - M) / (1 - e * std::cos(E));            // Newton's method on Kepler's equation
    const double b = a * std::sqrt(1 - e * e), Ed = n / (1 - e * std::cos(E));
    if (vel) *vel = Vec3{-a * std::sin(E) * Ed, b * std::cos(E) * Ed, 0};
    return Vec3{a * (std::cos(E) - e), b * std::sin(E), 0};
}

static void testTwoBody() {
    const double gm[2] = {kRealGM[0], kRealGM[5]};                  // the Sun and the Jupiter system
    const double a = 5.2 * units::kAU, e = 0.3, mu = gm[0] + gm[1], T = 2 * units::kPi * std::sqrt(a * a * a / mu);
    Vec3 rv;
    const Vec3 r0 = keplerRel(a, e, mu, 0, &rv);
    Vec3 x[2], v[2];
    x[0] = r0 * (-gm[1] / mu); x[1] = r0 * (gm[0] / mu);            // barycentric, centre of mass at the origin, zero momentum
    v[0] = rv * (-gm[1] / mu); v[1] = rv * (gm[0] / mu);
    const double h = kNBodyStep;
    const long orbits = 20;
    double t = 0, worst = 0, tCross = 0;
    double prevAng = 0, unwrapped = 0;
    int crossings = 0;
    const long nSteps = long(orbits * T / h) + 1;
    for (long i = 1; i <= nSteps; i++) {
        nbodyStepN(2, gm, x, v, h);
        t += h;
        const Vec3 rel = x[1] - x[0];
        if (i % 97 == 0) {                                          // compare with the exact solution now
            const Vec3 ex = keplerRel(a, e, mu, t, nullptr);
            worst = std::max(worst, length(rel - ex) / a);
        }
        double ang = std::atan2(rel.y, rel.x), d = ang - prevAng;
        if (d < -units::kPi) d += 2 * units::kPi; else if (d > units::kPi) d -= 2 * units::kPi;
        const double before = unwrapped; unwrapped += d; prevAng = ang;
        if (std::floor(unwrapped / (2 * units::kPi)) > std::floor(before / (2 * units::kPi)) && unwrapped > 0) {   // passed another full turn: time by interpolation
            crossings++;
            const double target = 2 * units::kPi * std::floor(unwrapped / (2 * units::kPi));
            tCross = t - h * (unwrapped - target) / d;
        }
    }
    const double Tmeasured = tCross / crossings;
    std::printf("two-body (Sun + Jupiter system, a = 5.2 AU, e = 0.3), %ld orbits (%.0f years): worst position error vs the exact Kepler solution %.2e of a; period measured %.6f d, exact 2*pi*sqrt(a^3/mu) = %.6f d (relative difference %.2e)\n",
                orbits, orbits * T / kYearS, worst, Tmeasured / 86400, T / 86400, std::fabs(Tmeasured / T - 1));
    check("two-body: positions match the exact Kepler solution to 1e-6 of a over 20 orbits", worst < 1e-6);
    check("two-body: the period matches 2 pi sqrt(a^3 / (GM_sun + GM_planet)) to 1e-7", crossings == orbits && std::fabs(Tmeasured / T - 1) < 1e-7);
}

static void testEightPlanets() {
    NBodyState s = nbodyStartState();
    const double h = kNBodyStep;
    const double e0 = nbodyEnergy(s);
    const Vec3 l0 = nbodyAngularMomentum(s), p0 = nbodyMomentum(s);
    double scaleP = 0; for (int i = 0; i < kNBodies; i++) scaleP += kRealGM[i] * length(s.v[i]);
    double maxE = 0, maxL = 0, maxP = 0, maxCom = 0;
    const long n = long(1000 * kYearS / h);
    const auto t0 = std::chrono::steady_clock::now();
    for (long i = 1; i <= n; i++) {
        nbodyStep(s, h);
        if (i % 50 == 0) {
            maxE = std::max(maxE, std::fabs(nbodyEnergy(s) / e0 - 1));
            maxL = std::max(maxL, length(nbodyAngularMomentum(s) - l0) / length(l0));
            maxP = std::max(maxP, length(nbodyMomentum(s)) / scaleP);
            maxCom = std::max(maxCom, length(nbodyCentreOfMass(s)));
        }
    }
    std::printf("eight planets, 1,000 years, step %.1f d (%ld steps, %.0f ms): max |dE/E| = %.3e, max |dL|/|L| = %.3e, max |P| / sum(GM |v|) = %.3e (start %.1e), max |centre of mass| = %.3e m (the Sun is %.2e m across)\n",
                h / 86400, n, msSince(t0), maxE, maxL, maxP, length(p0) / scaleP, maxCom, 2 * 6.957e8);
    check("energy: relative error bounded below 1e-8 over 1,000 years", maxE < 1e-8);
    check("angular momentum: relative error below 1e-12 (rounding level)", maxL < 1e-12);
    check("momentum: total momentum stays at rounding level (below 1e-13 of sum GM |v|)", maxP < 1e-13);
    check("centre of mass stays within 1 km of the origin over 1,000 years", maxCom < 1e3);
}

static double maxRelDiff(const NBodyState& a, const NBodyState& b) {                // the biggest position difference, as a fraction of the body's distance from the Sun
    double w = 0;
    for (int i = 1; i < kNBodies; i++) w = std::max(w, length(a.x[i] - b.x[i]) / length(a.x[i] - a.x[0]));
    return w;
}

static void testReversal() {
    NBodyState s = nbodyStartState();
    const NBodyState start = s;
    const double h = kNBodyStep;
    const long n = long(100 * kYearS / h);
    for (long i = 0; i < n; i++) nbodyStep(s, h);
    const double fwd = maxRelDiff(s, start);
    for (long i = 0; i < n; i++) nbodyStep(s, -h);
    const double back = maxRelDiff(s, start);
    std::printf("time reversal: 100 years forward then 100 years back (%ld + %ld steps): the planets moved %.2e (relative to their distance) and came back to within %.2e\n", n, n, fwd, back);
    check("time reversal: back at the start to within 1e-9 of the planets' distances (the planets had moved by order 1); rounding errors of 73,000 steps, mostly Mercury's phase, are about 1e-10", fwd > 0.1 && back < 1e-9);
}

static void testConvergence() {
    const double daysRun = 3652;                                                     // about 10 years; a whole number of steps for every step size below
    auto run = [&](double hDays) {
        NBodyState s = nbodyStartState();
        const double h = hDays * 86400;
        const long n = long(std::llround(daysRun / hDays));
        for (long i = 0; i < n; i++) nbodyStep(s, h);
        return s;
    };
    const NBodyState ref = run(0.125);                                               // the reference: a step 8 times smaller than the app's
    const double e4 = maxRelDiff(run(4), ref), e2 = maxRelDiff(run(2), ref), e1 = maxRelDiff(run(1), ref), e05 = maxRelDiff(run(0.5), ref);
    const double p1 = std::log2(e4 / e2), p2 = std::log2(e2 / e1), p3 = std::log2(e1 / e05);
    std::printf("convergence over 3,652 days vs a 0.125 d reference: errors %.3e (4 d), %.3e (2 d), %.3e (1 d), %.3e (0.5 d): orders %.2f, %.2f, %.2f (the scheme is 2nd order)\n", e4, e2, e1, e05, p1, p2, p3);
    check("convergence: halving the step reduces the error by about 2^2 (order between 1.8 and 2.2)", p1 > 1.8 && p1 < 2.2 && p2 > 1.8 && p2 < 2.2 && p3 > 1.8 && p3 < 2.2);
}

static void testClock() {
    NBodyClock clock;
    Vec3 x[kNBodies], v[kNBodies];
    const NBodyState start = nbodyStartState(true);      // 0.32: the clock's start has the Pluto system
    clock.stateAt(0, x, v);
    double d0 = 0; for (int i = 0; i < kNBodies; i++) d0 = std::max(d0, length(x[i] - start.x[i]) + length(v[i] - start.v[i]));
    check("clock: at the reference epoch the state is the start state", d0 == 0);
    // 0.10.3: the default start is the JPL state (tests/test_jpl.cpp checks it against the table). The LEGACY elements start (the 0.10.2 start, tests only) is still
    // what it was: heliocentric positions are the elements' positions, velocities scaled by sqrt((GM_sun + GM_i) / kGMSun)
    const NBodyState legacy = nbodyElementsStartState();
    double dpos = 0, dvel = 0;
    for (int i = 1; i < kNBodies; i++) {
        const State st = planetStateAt(std::size_t(i - 1), kNBodyRefJD);
        dpos = std::max(dpos, length((legacy.x[i] - legacy.x[0]) - st.pos) / length(st.pos));
        dvel = std::max(dvel, length((legacy.v[i] - legacy.v[0]) - st.vel * std::sqrt((kRealGM[0] + kRealGM[i]) / units::kGMSun)) / length(st.vel));
    }
    std::printf("legacy elements start vs the app's orbital elements at the reference epoch: heliocentric positions differ by %.1e, velocities (after the GM scaling) by %.1e (relative)\n", dpos, dvel);
    check("clock: the legacy elements start is the elements' state (positions and scaled velocities), to rounding", dpos < 1e-12 && dvel < 1e-12);
    // the default start is not the elements' state: Mercury is thousands of km from where the mean elements put it (the JPL state, not the elements, is the app's start)
    check("clock: the default start is the JPL state, not the elements' (Mercury's heliocentric position differs by more than 1,000 km)", length((start.x[1] - start.x[0]) - (legacy.x[1] - legacy.x[0])) > 1e6);
    // a jump 100 years on and 100 years back, against stepping directly
    const double h = kNBodyStep;
    NBodyState direct = start;
    const long n = long(std::llround(100 * kYearS / h));
    for (long i = 0; i < n; i++) nbodyStepAccurate(direct, h, false, kNBodyRefJD + double(i));          // 0.29: the clock uses the accurate step
    clock.stateAt(n * h, x, v);
    NBodyState viaClock; for (int i = 0; i < kNBodies; i++) { viaClock.x[i] = x[i]; viaClock.v[i] = v[i]; }
    const double fw = maxRelDiff(viaClock, direct);
    NBodyState dback = start;
    for (long i = 0; i < n; i++) nbodyStepAccurate(dback, -h, false, kNBodyRefJD - double(i));
    clock.stateAt(-n * h, x, v);
    for (int i = 0; i < kNBodies; i++) { viaClock.x[i] = x[i]; viaClock.v[i] = v[i]; }
    const double bw = maxRelDiff(viaClock, dback);
    std::printf("clock: a jump 100 years forward differs from stepping directly by %.1e, 100 years back by %.1e (relative to the planets' distances)\n", fw, bw);
    check("clock: jumps forward and back agree with stepping directly (below 1e-10)", fw < 1e-10 && bw < 1e-10);
    // between grid steps: the interpolated position against a much finer integration of the same flow, started from the grid state
    {
        const long k = 2461;
        clock.stateAt(k * h, x, v);
        NBodyState g0; for (int i = 0; i < kNBodies; i++) { g0.x[i] = x[i]; g0.v[i] = v[i]; }
        const double frac = 0.31;
        NBodyState fine = g0;
        const int sub = 64, nf = int(std::llround(frac * sub));
        for (int i = 0; i < nf; i++) nbodyStepAccurate(fine, h / sub, false, kNBodyRefJD + k + double(i) / sub);
        clock.stateAt((k + double(nf) / sub) * h, x, v);
        NBodyState itp; for (int i = 0; i < kNBodies; i++) { itp.x[i] = x[i]; itp.v[i] = v[i]; }
        const double ie = maxRelDiff(itp, fine);
        std::printf("clock: the Hermite interpolation (0.31 of a step on) differs from a 64-times-finer integration of the same flow by %.1e\n", ie);
        check("clock: interpolated positions are good to 1e-6 of the planets' distances", ie < 1e-6);
    }
    // time of a jump in this machine: the first visit to the far ends of the app's date range (1800 and 2100), then again
    NBodyClock c2;
    const double j1800 = (-226.0 * kYearS), j2100 = 75.0 * kYearS;   // 1800-01-01 and 2100-12-31 are 226 years before and 75 years after the reference epoch (2026-01-01)
    auto t0 = std::chrono::steady_clock::now(); c2.stateAt(j1800, x, v); const double ms1 = msSince(t0);
    t0 = std::chrono::steady_clock::now(); c2.stateAt(j2100, x, v); const double ms2 = msSince(t0);
    const long long s2 = c2.stepsTaken();
    t0 = std::chrono::steady_clock::now(); c2.stateAt(j1800 + 12345.0 * 86400, x, v); const double ms3 = msSince(t0);
    const long long s3 = c2.stepsTaken();
    t0 = std::chrono::steady_clock::now(); c2.stateAt(j2100 - 5.0 * kYearS, x, v); const double ms4 = msSince(t0);
    const long long s4 = c2.stepsTaken();
    std::printf("clock timing here (software, one core): first jump to 1800 %.0f ms (%lld steps), then to 2100 %.0f ms, a second jump near 1800 %.1f ms, near 2100 %.1f ms; %zu checkpoints kept\n", ms1, static_cast<long long>(c2.stepsTaken()), ms2, ms3, ms4, c2.checkpoints());
    // 0.38.1: counted in STEPS, not milliseconds: the 50 ms limit failed on a GitHub Windows runner at 50.6 ms (a busy machine, not the clock). From the nearest checkpoint
    // (one every NBodyClock::kEvery = 256 steps) a jump needs less than one stretch of steps; 2 stretches leave room for the stretch being finished.
    std::printf("clock: the second jumps took %lld and %lld new steps\n", s3 - s2, s4 - s3);
    check("clock: checkpoints make a second jump cheap (a few hundred steps at most)", s3 - s2 <= 512 && s4 - s3 <= 512);
    // 0.29: playing time backwards uses the kept stretches: 2 years backwards, one day at a time, after the first visit costs no new steps
    {
        NBodyClock c3;
        c3.stateAt(-3.0 * kYearS, x, v);
        for (double d = 0; d <= 730; d += 1) c3.stateAt(-3.0 * kYearS + 300 * 86400.0 - d * 86400.0, x, v);
        const long long before = c3.stepsTaken();
        for (double d = 0; d <= 730; d += 1) c3.stateAt(-3.0 * kYearS + 300 * 86400.0 - d * 86400.0, x, v);
        std::printf("clock: playing 2 years backwards a second time took %lld new steps\n", c3.stepsTaken() - before);
        check("clock: playing the same 2 years backwards again takes no new steps (the stretches are kept)", c3.stepsTaken() == before);
    }
    // 0.40: playing on PAST the kept checkpoints (|index| > kKeep, about 1,100 years from the epoch: the year 3126) must cost one stretch of steps per stretch, as before it.
    // Until 0.40 each new stretch there was walked again from the last kept checkpoint, so the cost grew with every stretch: at 1 s = 50 years the Orbit Lab fell to
    // 1 frame a second after the year 3000 or so (the owner, 7 Nov 2026, on a fast PC).
    {
        NBodyClock far; far.setPrefetch(false);
        const double edge = double(NBodyClock::kKeep) * NBodyClock::kEvery * kNBodyStep;   // seconds from the epoch to the last kept checkpoint
        far.stateAt(edge - 86400.0, x, v);
        const long long before = far.stepsTaken();
        const int stretches = 31;                                   // the loop below visits stretches kKeep .. kKeep + 30
        const double stretchS = NBodyClock::kEvery * kNBodyStep;
        for (double t = edge; t < edge + 30 * stretchS; t += 0.4 * stretchS) far.stateAt(t, x, v);   // about 0.3 years a frame, as 1 s = 50 years at 150 frames a second
        const long long used = far.stepsTaken() - before;
        std::printf("clock: 30 stretches past the kept checkpoints took %lld steps (%d stretches of %ld)\n", used, stretches, NBodyClock::kEvery);
        check("clock: playing on past the kept checkpoints (after the year 3126) costs about one stretch of steps per stretch, not more and more", used <= (stretches + 2) * NBodyClock::kEvery);
        // and those far states are the ones a fresh clock walks to directly (the same steps from the same state)
        NBodyClock fresh; fresh.setPrefetch(false);
        Vec3 xa[kNBodies], va[kNBodies];
        const double t = edge + 17.3 * stretchS;
        far.stateAt(t, x, v); fresh.stateAt(t, xa, va);
        check("clock: a far state is bit for bit the same however the clock got there", std::memcmp(x, xa, sizeof xa) == 0 && std::memcmp(v, va, sizeof va) == 0);
    }
    // 0.67.0: a jump far from every kept checkpoint is walked on a worker (prepare), so the frame does not stop; afterwards stateAt there costs the drawing
    // thread no steps, and the states are bit for bit those of the walk made on the drawing thread (both directions, across the epoch's sides)
    {
        const double far1 = -176.4 * kYearS, far2 = 69.0 * kYearS, near1 = 10.0 * 86400;
        NBodyClock direct, worker;
        Vec3 xa[kNBodies], va[kNBodies], xb[kNBodies], vb[kNBodies];
        worker.stateAt(near1, xb, vb);
        check("clock: a state near a kept checkpoint needs no walk", !worker.needsWalk(near1 + 30 * 86400.0));
        bool same = true, cheap = true, flagged = true;
        for (double tau : {far1, far2, far1 + 3000 * 86400.0}) {
            // the first two are far from every kept checkpoint; the third lies between the epoch and far1, whose checkpoints the first walk kept
            flagged = flagged && worker.needsWalk(tau) == (tau != far1 + 3000 * 86400.0);
            worker.prepare(tau);
            while (!worker.prepared()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            check("clock: after the worker's walk the jump needs no walk", !worker.needsWalk(tau));
            const long long before = worker.stepsTaken();
            worker.stateAt(tau, xb, vb);
            direct.stateAt(tau, xa, va);
            if (tau != far1 + 3000 * 86400.0) cheap = cheap && worker.stepsTaken() == before;   // (the third is an ordinary jump: one stretch on the drawing thread)
            std::printf("clock: jump to %.1f years: %lld steps on the drawing thread after the worker's walk\n", tau / kYearS, worker.stepsTaken() - before);
            same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0;
            for (double d = 1; d < 400; d += 37) { worker.stateAt(tau + d * 86400.0, xb, vb); direct.stateAt(tau + d * 86400.0, xa, va); same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0; }
        }
        check("clock: far jumps are said to need a walk, a jump inside the kept checkpoints not", flagged);
        check("clock: a far jump walked on the worker costs the drawing thread no steps at the new date", cheap);
        check("clock: a far jump walked on the worker gives bit for bit the states of the walk on the drawing thread", same);
    }
    // 0.29: the stretch made ahead on a background thread is bit for bit the one made on the drawing thread (forwards and backwards, across the epoch)
    {
        NBodyClock on, off; off.setPrefetch(false);
        Vec3 xa[kNBodies], va[kNBodies], xb[kNBodies], vb[kNBodies];
        bool same = true;
        for (double d = -1200; d <= 1200; d += 3.7) { on.stateAt(d * 86400.0, xa, va); off.stateAt(d * 86400.0, xb, vb); same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0; }
        for (double d = 1200; d >= -1200; d -= 2.9) { on.stateAt(d * 86400.0, xa, va); off.stateAt(d * 86400.0, xb, vb); same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0; }
        check("clock: the background stretch gives bit for bit the same states as stepping on the drawing thread", same);
    }
    // 0.90.0: the stretches made ahead, a chain of kAhead each from the end of the one before: at the fastest time (orbit.real_fast: 1 s = about 50 years,
    // several stretches a frame) the drawing thread finds them made and does not wait, and the states are bit for bit those of stepping on the drawing
    // thread (forwards after the epoch with relativity on, backwards before it, and back again)
    {
        NBodyClock on(kNBodyStep, true), off(kNBodyStep, true); off.setPrefetch(false);
        Vec3 xa[kNBodies], va[kNBodies], xb[kNBodies], vb[kNBodies];
        bool same = true, full = true, noWait = true;
        const double stretchDays = double(NBodyClock::kEvery) * kNBodyStep / 86400.0;
        double d = 10;
        on.stateAt(d * 86400.0, xa, va); off.stateAt(d * 86400.0, xb, vb);
        for (int frame = 0; frame < 40; frame++) {
            while (!on.aheadReady()) std::this_thread::sleep_for(std::chrono::milliseconds(1));   // (the rest of a frame: the workers keep making)
            full = full && on.ahead() == NBodyClock::kAhead;
            const long w0 = on.waits();
            for (int k = 0; k < 4; k++) {                                     // four stretches a frame, each looked at a few times
                d += 0.9 * stretchDays;
                on.stateAt(d * 86400.0, xa, va); off.stateAt(d * 86400.0, xb, vb);
                same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0;
            }
            noWait = noWait && on.waits() == w0;
        }
        for (double e = -10; e > -10 - 60 * stretchDays; e -= 0.7 * stretchDays) { on.stateAt(e * 86400.0, xa, va); off.stateAt(e * 86400.0, xb, vb); same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0; }
        for (double e = -10 - 60 * stretchDays; e < 20 * stretchDays; e += 1.3 * stretchDays) { on.stateAt(e * 86400.0, xa, va); off.stateAt(e * 86400.0, xb, vb); same = same && std::memcmp(xa, xb, sizeof xa) == 0 && std::memcmp(va, vb, sizeof va) == 0; }
        check("clock: kAhead stretches are made ahead in the direction of travel", full);
        check("clock: at four stretches a frame the drawing thread never waits for a stretch made ahead", noWait);
        check("clock: the chain of stretches made ahead gives bit for bit the states of stepping on the drawing thread (relativity on, both ways)", same);
    }
}

// Mercury's perihelion advance caused by the other planets in this model (no general relativity). Published value for the planetary perturbations:
// about 532 arcseconds per century (Clemence 1947, Reviews of Modern Physics 19, "The Relativity Effect in Planetary Motions"; the 532 is as quoted in secondary
// text, Clemence's own number was not read). The 43 arcseconds per century of general relativity are NOT in this model.
static void testMercuryPerihelion() {
    NBodyState s = nbodyStartState();
    const double h = kNBodyStep;
    const double years = 500;
    const long n = long(years * kYearS / h);
    std::vector<double> ts, ws;
    double unwrap = 0, prev = 0;
    for (long i = 0; i <= n; i++) {
        if (i % 40 == 0) {
            const Vec3 r = s.x[1] - s.x[0], vv = s.v[1] - s.v[0];
            const double mu = kRealGM[0] + kRealGM[1];
            const Vec3 hv = cross(r, vv), ev = cross(vv, hv) * (1.0 / mu) - r * (1.0 / length(r));       // eccentricity vector (points to perihelion)
            const double w = std::atan2(ev.y, ev.x);
            double d = w - prev; if (d < -units::kPi) d += 2 * units::kPi; else if (d > units::kPi) d -= 2 * units::kPi;
            unwrap = ts.empty() ? w : unwrap + d; prev = w;
            ts.push_back(i * h / (100 * kYearS)); ws.push_back(unwrap);
        }
        if (i < n) nbodyStep(s, h);
    }
    double sx = 0, sy = 0, sxx = 0, sxy = 0; const double m = double(ts.size());           // least-squares line: slope in rad per century
    for (std::size_t i = 0; i < ts.size(); i++) { sx += ts[i]; sy += ws[i]; sxx += ts[i] * ts[i]; sxy += ts[i] * ws[i]; }
    const double slope = (m * sxy - sx * sy) / (m * sxx - sx * sx), arcsec = slope * 180 / units::kPi * 3600;
    std::printf("Mercury's perihelion advance in this model over %.0f years: %.1f arcseconds per century (published, planetary perturbations: about 532; general relativity adds about 43 more and is not in this model)\n", years, arcsec);
    check("Mercury's perihelion advance from the planets is within 5 % of the published 532 arcseconds per century", std::fabs(arcsec / 532 - 1) < 0.05);
}

// ================= General relativity (1PN) for the planets, 0.10.1 =================
// The option adds the Nobili & Roxburgh (1986) potential of the Sun, Phi(r) = -3 (GM_sun)^2 / (c^2 r^2), to the planets (the same method as REBOUNDx's
// "gr_potential", Tamayo et al. 2020, MNRAS 491, 2885). Everything below is checked against things that do not come from the code: the standard 1PN formula,
// a published number, the 0.10 results saved before the change, and conservation laws.
static const double kC = units::kLightSpeed;                 // speed of light, m/s: CODATA exact value 299,792,458 (units.h)
static const double kCenturyS = 36525.0 * 86400;             // Julian century, s
static const double kArcsecPerRad = 180.0 / units::kPi * 3600;

// The standard first-order (1PN) extra advance of the perihelion per orbit, in radians: delta_omega = 6 pi GM / (c^2 a (1 - e^2)) (the standard result; not read from a source in this session; the tests below check it against the published 42.98 arcseconds per century).
static double grAdvancePerOrbit(double gm, double a, double e) { return 6 * units::kPi * gm / (kC * kC * a * (1 - e * e)); }

static double lineSlope(const std::vector<double>& t, const std::vector<double>& y) {      // least-squares slope
    double mt = 0, my = 0; const double m = double(t.size());
    for (std::size_t i = 0; i < t.size(); i++) { mt += t[i]; my += y[i]; }
    mt /= m; my /= m;
    double sxy = 0, sxx = 0;
    for (std::size_t i = 0; i < t.size(); i++) { sxy += (t[i] - mt) * (y[i] - my); sxx += (t[i] - mt) * (t[i] - mt); }
    return sxy / sxx;
}

// A planet-sized test body (Mercury's GM) alone with the Sun on an orbit (a, e), started at perihelion, for `orbits` orbits with step hDays. Returns the
// advance of the perihelion per orbit (rad) as the slope of the eccentricity-vector direction, sampled every step.
static double measuredAdvancePerOrbit(bool gr, double a, double e, long orbits, double hDays, bool accurate = false) {
    const double gm[2] = {kRealGM[0], kRealGM[1]};
    const double mu = gm[0] + gm[1], T = 2 * units::kPi * std::sqrt(a * a * a / mu), h = hDays * 86400;
    Vec3 rv; const Vec3 r0 = keplerRel(a, e, mu, 0, &rv);
    Vec3 x[2], v[2];
    x[0] = r0 * (-gm[1] / mu); x[1] = r0 * (gm[0] / mu);
    v[0] = rv * (-gm[1] / mu); v[1] = rv * (gm[0] / mu);
    const long nSteps = long(std::llround(orbits * T / h));
    std::vector<double> ts, ws; ts.reserve(std::size_t(nSteps) + 1); ws.reserve(std::size_t(nSteps) + 1);
    double prev = 0, unwrap = 0;
    for (long i = 0; i <= nSteps; i++) {
        const Vec3 r = x[1] - x[0], vv = v[1] - v[0], hv = cross(r, vv);
        const Vec3 ev = cross(vv, hv) * (1.0 / mu) - r * (1.0 / length(r));                // points to the perihelion
        const double w = std::atan2(ev.y, ev.x);
        double d = w - prev; if (d < -units::kPi) d += 2 * units::kPi; else if (d > units::kPi) d -= 2 * units::kPi;
        unwrap += d; prev = w;
        ts.push_back(i * h); ws.push_back(unwrap);
        if (i < nSteps) { if (accurate) nbodyStepAccurateN(2, gm, x, v, h, gr); else nbodyStepN(2, gm, x, v, h, gr); }
    }
    return lineSlope(ts, ws) * T;
}

static void testGRFormula() {
    struct Orbit { const char* name; double a, e; long orbits; } orbitsToTry[] = {
        {"Mercury (a = 0.38709927 AU, e = 0.20563593: the app's elements)", 0.38709927 * units::kAU, 0.20563593, 500},
        {"an eccentric orbit (a = 0.5 AU, e = 0.5)", 0.5 * units::kAU, 0.5, 400},
    };
    for (const Orbit& o : orbitsToTry) {
        const double want = grAdvancePerOrbit(kRealGM[0], o.a, o.e);
        double rel[2];
        const double steps[2] = {0.25, 1.0};                            // 0.25 d: close to the exact flow; 1 d: the app's step
        for (int k = 0; k < 2; k++) {
            const double on = measuredAdvancePerOrbit(true, o.a, o.e, o.orbits, steps[k]), off = measuredAdvancePerOrbit(false, o.a, o.e, o.orbits, steps[k]);
            rel[k] = (on - off) / want - 1;
            std::printf("GR advance, %s, %ld orbits, step %.2f d: GR on - GR off = %.5e rad/orbit, formula 6 pi GM/(c^2 a (1-e^2)) = %.5e (relative difference %+.2e; GR off alone drifts %.1e rad/orbit)\n",
                        o.name, o.orbits, steps[k], on - off, want, rel[k], off);
        }
        // Limit for the fine step: the fit sees the short-period wobble of the osculating perihelion (amplitude of order GM/(c^2 p) ~ 1e-7 rad) against a total
        // advance of order 1e-4 rad, so about 1e-3; terms of the next order in GM/(c^2 p) are ~1e-7 and negligible.
        check(std::string("GR: perihelion advance for ") + o.name + " matches 6 pi GM / (c^2 a (1-e^2)) to 1e-3 at a 0.25 d step", std::fabs(rel[0]) < 1e-3);
        // The app's own 1-day step, same limit and same reason. (My first limit here was 2 %, a guess for a splitting error; the measured difference is ~1e-5, no
        // different from the 0.25 d step, so I use the fit-noise limit.)
        check(std::string("GR: the 1-day step (the app's) reproduces the formula for ") + o.name + " to 1e-3", std::fabs(rel[1]) < 1e-3);
    }
}

// Published value: Will, C. M., "The Confrontation between General Relativity and Experiment", Living Reviews in Relativity 17 (2014) 4: Mercury's perihelion
// shift is 42.98 arcseconds per century times (2 + 2 gamma - beta)/3, i.e. 42.98 for general relativity (gamma = beta = 1). Quoted from a search-engine excerpt of
// that review (the paper itself, on arXiv, could not be opened from the session that wrote this).
static void testGRPublished() {
    const double a = 0.38709927 * units::kAU, e = 0.20563593;
    const double mu = kRealGM[0] + kRealGM[1], T = 2 * units::kPi * std::sqrt(a * a * a / mu);
    const double on = measuredAdvancePerOrbit(true, a, e, 500, 0.25), off = measuredAdvancePerOrbit(false, a, e, 500, 0.25);
    const double perCentury = (on - off) * (kCenturyS / T) * kArcsecPerRad;
    std::printf("GR advance of Mercury (Sun + Mercury, 500 orbits, step 0.25 d): %.3f arcseconds per century; published (Will 2014): 42.98\n", perCentury);
    // Limit 1e-3 (0.043 arcsec): the published number is rounded to 0.01 (1.2e-4), and it uses Mercury's real orbit while the app uses its own AU (149.6e9 m, 1.0e-4
    // below the IAU value; the advance goes as a^(-5/2): 2.5e-4) and J2000 mean elements; the fit adds up to 4e-4 (see above).
    check("GR: Mercury's advance agrees with the published 42.98 arcseconds per century to 1e-3", std::fabs(perCentury / 42.98 - 1) < 1e-3);
}

// ---- with the option off, nothing changes from 0.10 ----
// The Sun and planets' positions after 3,652 one-day steps from the start state, saved from version 0.10.0 (the code before this change; GCC, x86-64) as exact
// binary floating-point numbers. A saved result of our own earlier code, so it only shows that nothing changed.
static const double kSaved010[kNBodies][3] = {
    {-0x1.638f6fb9a1d14p+28, -0x1.ee3a0b8fe0f08p+29, 0x1.7fb0240dcebcap+23},
    {0x1.966afe98afa3cp+34, 0x1.10773d66b151p+35, 0x1.06ed1a08bbd4ep+29},
    {0x1.8f072c99051b7p+36, 0x1.8ea0604a855f4p+33, -0x1.650e805ae7bbdp+32},
    {-0x1.840f53424fe74p+34, 0x1.0bdd617c266bp+37, 0x1.1e8381ebb942p+19},
    {0x1.cab293c3e134p+36, 0x1.566fed0116907p+37, 0x1.9af765981a926p+29},
    {0x1.bf8a50fb2bbd8p+38, 0x1.09a679ee1da6cp+39, -0x1.8737ce4b5c018p+33},
    {-0x1.b9bc6fbf15bbbp+39, 0x1.c9c8147d84afcp+39, 0x1.348b9c64fe403p+34},
    {-0x1.1a544d638f698p+39, 0x1.3fc3ac025f8b1p+41, 0x1.0c8946c0a10c9p+34},
    {0x1.ddddbd265929ep+41, 0x1.97fad46569454p+40, -0x1.e6c6434004e1fp+36},
};

static void testGROffIsOld() {
    NBodyState a = legacyStartRoundedAu(), b = legacyStartRoundedAu();   // 0.10.5 stage 4: the au is the IAU one, see au_legacy.h)
    for (int i = 0; i < 3652; i++) { nbodyStep(a, kNBodyStep); nbodyStep(b, kNBodyStep, false); }
    bool same = true;
    for (int i = 0; i < kNBodies; i++) same = same && a.x[i].x == b.x[i].x && a.x[i].y == b.x[i].y && a.x[i].z == b.x[i].z && a.v[i].x == b.v[i].x;
    double worst = 0;
    for (int i = 1; i < kNBodies; i++)
        worst = std::max(worst, length(a.x[i] - Vec3{kSaved010[i][0], kSaved010[i][1], kSaved010[i][2]}) / length(a.x[i] - a.x[0]));
    std::printf("GR off: after 3,652 steps the positions differ from the saved 0.10.0 ones by at most %.1e of the planets' distances (default argument equals an explicit 'off': %s)\n", worst, same ? "yes" : "NO");
    // 1e-9: the same compiled code gives 0; another compiler or CPU may round differently, and 3,652 steps can grow that to about 1e-12 at most.
    check("GR off: the default (no argument) is the same as an explicit off, bit for bit", same);
    check("GR off: positions equal the ones saved from 0.10.0 (to 1e-9 of the distances, for other compilers' rounding)", worst < 1e-9);
    NBodyState c = nbodyElementsStartState(); for (int i = 0; i < 3652; i++) nbodyStep(c, kNBodyStep, true);
    check("GR on really changes the motion (Mercury's place after 10 years is not the 'off' place)", length(c.x[1] - a.x[1]) > 1e3);
}

// ---- conserved quantities with GR on: energy including the GR potential energy, angular momentum, momentum, centre of mass ----
static void testGRConservation() {
    NBodyState s = nbodyStartState();
    const double h = kNBodyStep, e0 = nbodyEnergyGR(s);
    const Vec3 l0 = nbodyAngularMomentum(s), p0 = nbodyMomentum(s);
    double scaleP = 0; for (int i = 0; i < kNBodies; i++) scaleP += kRealGM[i] * length(s.v[i]);
    double maxE = 0, maxL = 0, maxP = 0, maxCom = 0;
    const long n = long(1000 * kYearS / h);
    for (long i = 1; i <= n; i++) {
        nbodyStep(s, h, true);
        if (i % 50 == 0) {
            maxE = std::max(maxE, std::fabs(nbodyEnergyGR(s) / e0 - 1));
            maxL = std::max(maxL, length(nbodyAngularMomentum(s) - l0) / length(l0));
            maxP = std::max(maxP, length(nbodyMomentum(s)) / scaleP);
            maxCom = std::max(maxCom, length(nbodyCentreOfMass(s)));
        }
    }
    std::printf("GR on, eight planets, 1,000 years: max |dE/E| = %.3e (E includes the GR potential), max |dL|/|L| = %.3e, max |P| / sum(GM |v|) = %.3e (start %.1e), max |centre of mass| = %.3e m\n",
                maxE, maxL, maxP, length(p0) / scaleP, maxCom);
    // The limits are the ones used without GR (REPORT 0.10.0): the GR kick is a force from a potential that depends only on the distance to the Sun, so it is
    // time-symmetric, central (no torque) and momentum-conserving, and the energy it adds to the error is far below the planets' own splitting error.
    check("GR on: energy (with the GR potential) bounded below 1e-8 over 1,000 years", maxE < 1e-8);
    check("GR on: angular momentum to rounding level (1e-12)", maxL < 1e-12);
    check("GR on: momentum stays at rounding level (1e-13 of sum GM |v|)", maxP < 1e-13);
    check("GR on: the centre of mass stays within 1 km of the origin over 1,000 years", maxCom < 1e3);
}

static void testGRReversal() {
    NBodyState s = nbodyStartState();
    const NBodyState start = s;
    const double h = kNBodyStep;
    const long n = long(100 * kYearS / h);
    for (long i = 0; i < n; i++) nbodyStep(s, h, true);
    for (long i = 0; i < n; i++) nbodyStep(s, -h, true);
    const double back = maxRelDiff(s, start);
    std::printf("GR on, time reversal: 100 years forward then back: the planets are back to within %.2e of their distances\n", back);
    check("GR on: time reversal still works (back at the start to within 1e-9, as without GR)", back < 1e-9);
}

// Eight planets: Mercury's perihelion advance with GR on minus the same run with GR off, which removes the planets' pull (about 526 arcseconds per century here).
static double mercuryRateArcsecPerCentury(bool gr, double years) {
    NBodyState s = nbodyStartState();
    const double h = kNBodyStep;
    const long n = long(years * kYearS / h);
    std::vector<double> ts, ws;
    double unwrap = 0, prev = 0;
    for (long i = 0; i <= n; i++) {
        if (i % 40 == 0) {
            const Vec3 r = s.x[1] - s.x[0], vv = s.v[1] - s.v[0];
            const double mu = kRealGM[0] + kRealGM[1];
            const Vec3 hv = cross(r, vv), ev = cross(vv, hv) * (1.0 / mu) - r * (1.0 / length(r));
            const double w = std::atan2(ev.y, ev.x);
            double d = w - prev; if (d < -units::kPi) d += 2 * units::kPi; else if (d > units::kPi) d -= 2 * units::kPi;
            unwrap = ts.empty() ? w : unwrap + d; prev = w;
            ts.push_back(i * h / kCenturyS); ws.push_back(unwrap);
        }
        if (i < n) nbodyStep(s, h, gr);
    }
    return lineSlope(ts, ws) * kArcsecPerRad;
}

static void testGRMercuryEightPlanets() {
    const double on = mercuryRateArcsecPerCentury(true, 500), off = mercuryRateArcsecPerCentury(false, 500);
    std::printf("Mercury in the eight-planet model, 500 years: perihelion advance %.2f arcseconds per century with GR, %.2f without; difference %.2f (published GR value 42.98, Will 2014)\n", on, off, on - off);
    // Limit 2 %: the same fit in both runs (so the planets' wobble cancels); what is left is the fit's own noise and a tiny cross effect of GR and the planets.
    check("GR: in the eight-planet model GR adds 42.98 arcseconds per century to Mercury's advance (to 2 %)", std::fabs((on - off) / 42.98 - 1) < 0.02);
}

// ================= The Sun's motion round the barycentre (0.10.1) =================
// The Sun is not fixed: the integrator keeps the total momentum zero, so the Sun moves against the planets. Checked with exact relations, not with our own earlier output.

// (1) Through the clock (what the app uses, with the Hermite interpolation): the centre of mass stays at the origin and the total momentum at zero.
static void testBarycentreStays() {
    for (int gr = 0; gr < 2; gr++) {
        NBodyClock clock(kNBodyStep, gr == 1);
        Vec3 x[kNBodies], v[kNBodies];
        double maxCom = 0, maxP = 0, scaleP = 0;
        for (int i = 0; i < kNBodies; i++) scaleP += kRealGM[i] * length(nbodyStartState().v[i]);
        int n = 0;
        std::vector<double> ts; std::vector<Vec3> rs;                       // 0.121.0, GR on: the 1PN centre of mass/energy (below)
        for (double years = -226; years <= 75; years += 0.37, n++) {            // 1800 to 2100 (the app's date range), at odd times between the grid steps
            NBodyState s; s.pluto = true;                                    // 0.32: with the Pluto system
            s.dwarfs = true;                                                 // 0.121.0: and Ceres, Pallas, Vesta, Hygiea, which pull (the clock's state has them)
            clock.stateAt(years * kYearS, x, v, &s.px, &s.pv, s.dx, s.dv, s.ax, s.av);
            for (int i = 0; i < kNBodies; i++) { s.x[i] = x[i]; s.v[i] = v[i]; }
            maxCom = std::max(maxCom, length(nbodyCentreOfMass(s)));
            maxP = std::max(maxP, length(nbodyMomentum(s)) / scaleP);
            if (gr) {   // Folkner et al. 2014 eqs. (1)-(4): mu*_A = GM_A (1 + v_A^2 / (2 c^2) - sum_B GM_B / (2 c^2 r_AB)), R = sum mu* r / sum mu*
                double g[14]; Vec3 p[14], w[14];
                for (int i = 0; i < kNBodies; i++) { g[i] = kRealGM[i]; p[i] = s.x[i]; w[i] = s.v[i]; }
                g[9] = kRealGMPluto; p[9] = s.px; w[9] = s.pv; g[10] = kRealGMCeres; p[10] = s.dx[0]; w[10] = s.dv[0];
                for (int i = 0; i < kNBodyAst; i++) { g[11 + i] = kRealGMAsteroid[i]; p[11 + i] = s.ax[i]; w[11 + i] = s.av[i]; }
                const double c2 = units::kLightSpeed * units::kLightSpeed;
                double M = 0; Vec3 R;
                for (int a = 0; a < 14; a++) {
                    double pot = 0;
                    for (int b = 0; b < 14; b++) if (b != a) pot += g[b] / length(p[a] - p[b]);
                    const double mu = g[a] * (1 + dot(w[a], w[a]) / (2 * c2) - pot / (2 * c2));
                    M += mu; R = R + p[a] * mu;
                }
                ts.push_back(years * kYearS); rs.push_back(R * (1 / M));
            }
        }
        if (gr) {   // the 1PN centre of mass/energy moves in a straight line at a constant speed (its velocity P / M is invariant): the largest distance from the fitted line
            double mt = 0; Vec3 mr;
            for (std::size_t i = 0; i < ts.size(); i++) { mt += ts[i]; mr = mr + rs[i]; }
            mt /= double(ts.size()); mr = mr * (1.0 / double(ts.size()));
            double stt = 0; Vec3 str;
            for (std::size_t i = 0; i < ts.size(); i++) { stt += (ts[i] - mt) * (ts[i] - mt); str = str + (rs[i] - mr) * (ts[i] - mt); }
            const Vec3 V = str * (1 / stt);
            double off = 0;
            for (std::size_t i = 0; i < ts.size(); i++) off = std::max(off, length(rs[i] - mr - V * (ts[i] - mt)));
            std::printf("barycentre, GR on: the 1PN centre of mass/energy (Folkner et al. 2014 eq. 4) moves at %.2e m/s, at most %.2e m off its straight line; Newtonian centre %.2e m, momentum %.2e\n",
                        length(V), off, maxCom, maxP);
            // (0.121.0, on purpose: with the EIH equations the Newtonian sum of GM x is no longer a constant, so the Newtonian centre wanders by metres: 4.1 m measured)
            check("barycentre: with GR on the 1PN centre of mass/energy moves uniformly, within 1 m over 1800-2100 (Folkner et al. 2014 eqs. 1-4)", off < 1.0 && length(V) < 1e-6);
            continue;
        }
        std::printf("barycentre through the clock (GR %s), %d times in 1800-2100: max |centre of mass| = %.2e m, max |P| / sum(GM |v|) = %.2e\n", gr ? "on" : "off", n, maxCom, maxP);
        // Limit 1 m (the Sun's own motion is ~1e9 m): the sum of GM_i x_i is a constant of the motion and the Hermite interpolation keeps a constant exactly; what is left
        // is rounding (measured 1.2 mm after 1,000 years of stepping, REPORT 0.10.0). Momentum: rounding level, 1e-12.
        check(std::string("barycentre: the centre of mass stays within 1 m of the origin over 1800-2100 (GR ") + (gr ? "on" : "off") + ")", maxCom < 1.0);
        check(std::string("barycentre: the total momentum stays zero (below 1e-12 of sum GM |v|), GR ") + (gr ? "on" : "off"), maxP < 1e-12);
    }
}

// (2) The Sun and Jupiter alone: the Sun's distance from the centre of mass is GM_J / (GM_S + GM_J) times the distance between them, at every moment (exact for two bodies:
// the centre of mass lies on the line between them at that ratio). The GM values are JPL's DE440 ones (nbody.cpp).
static void testSunJupiterBarycentre() {
    const double gm[2] = {kRealGM[0], kRealGM[5]};
    const double a = 5.2 * units::kAU, e = 0.3, mu = gm[0] + gm[1], T = 2 * units::kPi * std::sqrt(a * a * a / mu);
    Vec3 rv; const Vec3 r0 = keplerRel(a, e, mu, 0, &rv);
    Vec3 x[2], v[2];
    x[0] = r0 * (-gm[1] / mu); x[1] = r0 * (gm[0] / mu); v[0] = rv * (-gm[1] / mu); v[1] = rv * (gm[0] / mu);
    const double ratio = gm[1] / mu, h = kNBodyStep;
    double worst = 0, maxSun = 0, minSun = 1e30;
    const long n = long(5 * T / h);
    for (long i = 0; i < n; i++) {
        nbodyStepN(2, gm, x, v, h);
        const double dSun = length(x[0]), dSep = length(x[1] - x[0]);                         // the centre of mass is at the origin
        worst = std::max(worst, std::fabs(dSun / (ratio * dSep) - 1));
        maxSun = std::max(maxSun, dSun); minSun = std::min(minSun, dSun);
    }
    std::printf("Sun + Jupiter (a = 5.2 AU, e = 0.3), 5 orbits: |Sun - centre of mass| / (GM_J/(GM_S+GM_J) x separation) differs from 1 by at most %.1e; the Sun's distance runs from %.3e to %.3e m (formula: ratio x a(1-+e) = %.3e to %.3e)\n",
                worst, minSun, maxSun, ratio * a * (1 - e), ratio * a * (1 + e));
    // Limit 1e-9: rounding of ~1e11 m positions (1e-16 of them, about 1e-5 m) against the Sun's 1e9 m distance is 1e-14; the integrator's own error does not enter the ratio.
    check("Sun + Jupiter: the Sun's distance from the barycentre is GM_J/(GM_S+GM_J) times the separation, at every step (to 1e-9)", worst < 1e-9);
    check("Sun + Jupiter: the Sun's nearest and farthest distance are ratio x a(1-e) and ratio x a(1+e) (to 1e-6, from sampling every day)",
          std::fabs(minSun / (ratio * a * (1 - e)) - 1) < 1e-6 && std::fabs(maxSun / (ratio * a * (1 + e)) - 1) < 1e-6);
}

// (3) The eight planets, 1800 to 2100: how far the Sun gets from the barycentre. A sanity bound, not a published value (none could be reached: see REPORT.md):
// since sum GM_i x_i = 0, x_sun = -sum_{i>=1} GM_i (x_i - x_sun) / sum GM, so |x_sun| <= sum GM_i |x_i - x_sun| / sum GM <= sum GM_i a_i (1 + e_i) / sum GM
// (if every planet stayed inside its orbit's far point, with the app's elements). The planets' orbits change a little in 300 years, so the bound gets 5 % extra.
static void testSunWobbleRange() {
    NBodyClock clock;
    Vec3 x[kNBodies], v[kNBodies];
    double total = 0, bound = 0, maxD = 0, minD = 1e30, maxAt = 0;
    for (int i = 0; i < kNBodies; i++) total += kRealGM[i];
    for (int i = 1; i < kNBodies; i++) bound += kRealGM[i] * kPlanets[i - 1].el[0] * units::kAU * (1 + kPlanets[i - 1].el[2]) / total;
    for (double years = -226; years <= 75; years += 0.02) {
        clock.stateAt(years * kYearS, x, v);
        const double d = length(x[0]);
        if (d > maxD) { maxD = d; maxAt = years; }
        minD = std::min(minD, d);
    }
    std::printf("the Sun's distance from the barycentre, 1800-2100 (Real, no GR): from %.2f to %.2f Sun radii (largest at %.0f years from 2026); upper bound from the planets' far points %.2f Sun radii (Sun radius %.0f km, units.h)\n",
                minD / units::kSunRadius, maxD / units::kSunRadius, maxAt, bound / units::kSunRadius, units::kSunRadius / 1e3);
    check("Sun's wobble: always below the upper bound from the planets' far points (+5 %)", maxD < 1.05 * bound);
    check("Sun's wobble: it does reach more than one Sun radius in 300 years (Jupiter alone gives about 1.07 at its mean distance)", maxD > 1.0 * units::kSunRadius);
}

// ================= 0.29: the accurate step (Gragg-Bulirsch-Stoer, the Earth-Moon split, the Sun's 1PN field) =================

// (1) the Sun's 1PN field gives the textbook perihelion advance per orbit, 6 pi GM / (c^2 a (1 - e^2)), and Mercury's published 42.98 arcseconds per century (Will 2014, see above)
static void testAccurateGR() {
    const double a = 0.38709927 * units::kAU, e = 0.20563593;
    const double want = grAdvancePerOrbit(kRealGM[0], a, e);
    const double on = measuredAdvancePerOrbit(true, a, e, 400, 1.0, true), off = measuredAdvancePerOrbit(false, a, e, 400, 1.0, true);
    const double mu = kRealGM[0] + kRealGM[1], T = 2 * units::kPi * std::sqrt(a * a * a / mu);
    const double perCentury = (on - off) * (kCenturyS / T) * kArcsecPerRad;
    std::printf("accurate step, Sun + Mercury, 400 orbits, 1-day step: GR on - off = %.5e rad/orbit, formula %.5e (relative %+.2e); %.3f arcseconds per century (published 42.98); off alone drifts %.1e rad/orbit\n",
                on - off, want, (on - off) / want - 1, perCentury, off);
    // the same limits as for the old potential (fit noise, see testGRFormula and testGRPublished)
    check("accurate step: the 1PN field reproduces 6 pi GM / (c^2 a (1-e^2)) for Mercury to 1e-3", std::fabs((on - off) / want - 1) < 1e-3);
    check("accurate step: Mercury's relativistic advance is the published 42.98 arcseconds per century to 1e-3", std::fabs(perCentury / 42.98 - 1) < 1e-3);
    // without GR a lone planet's perihelion must not move: the Newtonian two-body orbit is a fixed ellipse
    check("accurate step: with GR off a lone planet's perihelion stays put (drift under 1e-9 rad per orbit)", std::fabs(off) < 1e-9);
}

// (2) the step against the exact two-body (Kepler) solution: 100 orbits of an eccentric orbit at the app's 1-day step
static void testAccurateKepler() {
    const double gm[2] = {kRealGM[0], kRealGM[1]};
    const double a = 0.38709927 * units::kAU, e = 0.20563593, mu = gm[0] + gm[1];
    Vec3 rv; const Vec3 r0 = keplerRel(a, e, mu, 0, &rv);
    Vec3 x[2] = {r0 * (-gm[1] / mu), r0 * (gm[0] / mu)}, v[2] = {rv * (-gm[1] / mu), rv * (gm[0] / mu)};
    const double T = 2 * units::kPi * std::sqrt(a * a * a / mu), h = 86400;
    const long n = long(100 * T / h);
    for (long i = 0; i < n; i++) nbodyStepAccurateN(2, gm, x, v, h, false);
    const Vec3 exact = keplerRel(a, e, mu, n * h, nullptr);
    const double err = length((x[1] - x[0]) - exact);
    std::printf("accurate step, Sun + Mercury, %ld one-day steps (about 100 orbits): %.3f m from the exact Kepler orbit\n", n, err);
    // 1 km: far below the 30-km level at which the model meets Horizons (tests/test_jpl.cpp); the old Wisdom-Holman step is exact for two bodies, so this is the new step's own error
    check("accurate step: within 1 km of the exact two-body orbit after 100 of Mercury's orbits", err < 1e3);
}

// (3) the eight planets: energy and momentum (Newtonian, no split: the split's Moon is moved by time, not by the planets, so energy alone is not conserved with it),
// time reversal, and the step's own error (the same 100 years at half the step)
static void testAccurateEightPlanets() {
    NBodyState s = nbodyStartState();
    const double e0 = nbodyEnergy(s);
    double scaleP = 0; for (int i = 0; i < kNBodies; i++) scaleP += kRealGM[i] * length(s.v[i]);
    double maxE = 0, maxP = 0;
    const long n = long(100 * kYearS / 86400);
    for (long i = 0; i < n; i++) {
        nbodyStepAccurateN(kNBodies, kRealGM, s.x, s.v, 86400, false);
        if (i % 50 == 0) { maxE = std::max(maxE, std::fabs(nbodyEnergy(s) / e0 - 1)); maxP = std::max(maxP, length(nbodyMomentum(s)) / scaleP); }
    }
    std::printf("accurate step, eight planets, Newtonian, 100 years: max |dE/E| = %.3e, max |P| / sum(GM |v|) = %.3e\n", maxE, maxP);
    check("accurate step: energy conserved to 1e-11 over 100 years (the Wisdom-Holman map: about 3e-9)", maxE < 1e-11);
    check("accurate step: momentum stays at rounding level (1e-13 of sum GM |v|)", maxP < 1e-13);
    // time reversal with the split and GR on (what the app runs): 100 years forward, then back
    NBodyState f = nbodyStartState();
    const NBodyState start = f;
    for (long i = 0; i < n; i++) nbodyStepAccurate(f, 86400, true, kNBodyRefJD + double(i));
    for (long i = n; i > 0; i--) nbodyStepAccurate(f, -86400, true, kNBodyRefJD + double(i));
    double back = 0; for (int i = 1; i < kNBodies; i++) back = std::max(back, length(f.x[i] - start.x[i]));
    std::printf("accurate step (split, GR on), 100 years forward then back: back to within %.3f m (%.1e of the distances)\n", back, maxRelDiff(f, start));
    // the step's own error: the same 100 years at a half-day step
    NBodyState one = nbodyStartState(), half = nbodyStartState();
    for (long i = 0; i < n; i++) nbodyStepAccurate(one, 86400, true, kNBodyRefJD + double(i));
    for (long i = 0; i < 2 * n; i++) nbodyStepAccurate(half, 43200, true, kNBodyRefJD + 0.5 * double(i));
    double conv = 0; for (int i = 1; i < kNBodies; i++) conv = std::max(conv, length((one.x[i] - one.x[0]) - (half.x[i] - half.x[0])));
    std::printf("accurate step: after 100 years the 1-day and half-day steps differ by %.3f km at most (heliocentric)\n", conv / 1e3);
    check("accurate step: the 1-day step is converged to 1 km over 100 years (half the step changes no planet by more)", conv < 1e3);
    // the round trip (200 years of steps): the step is not exactly symmetric, so it comes back within its own error, not to rounding as the Wisdom-Holman map does.
    // Limit: twice the 100-year step error measured just above. (0.29 first used the Wisdom-Holman tests' 1e-9 of the distances: Linux 4.6e-10, but Windows
    // (MSVC's maths library) 2.0e-9 = 140 m, so that limit measured the maths library, not the step.)
    check("accurate step: 100 years forward then back returns to the start within twice the step's own 100-year error (" + std::to_string(back) + " m, limit " + std::to_string(2 * conv) + " m)", back <= 2 * conv);
}

// 0.97.3 (review of 28 Nov): what the accurate step with gr really conserves. Its pull is IERS 2010 eq. 10.12 (beta = gamma = 1, Schwarzschild term), not the Nobili-Roxburgh
// potential of the Wisdom-Holman map. That pull is the Euler-Lagrange equation, to order 1/c^2, of the 1PN test-body Lagrangian of the Sun's field
// L = v^2/2 + mu/r + (v^4/8 + 3 mu v^2 / (2 r) - mu^2 / (2 r^2)) / c^2 (r, v relative to the Sun). Its constants (written out here, independent of nbody.cpp):
// energy v^2/2 - mu/r + (3 v^4/8 + 3 mu v^2 / (2 r) + mu^2 / (2 r^2)) / c^2, angular momentum (r x v) (1 + (v^2/2 + 3 mu / r) / c^2). For the nine bodies: the Newtonian
// sums (barycentric) plus each planet's 1PN terms, weighted by its GM. Exact for one test body; with the planets' pulls and the Sun's recoil (the Sun takes the opposite pull)
// left over at order (GM_planet / GM_sun) / c^2. The Nobili-Roxburgh energy (nbodyEnergyGR) is not a constant of this pull: it swings at order v^2 / c^2 of the planets' energy.
static double test1pnEnergy(int n, const double* gm, const Vec3* x, const Vec3* v) {
    double e = 0;
    for (int i = 0; i < n; i++) {
        e += 0.5 * gm[i] * dot(v[i], v[i]);
        for (int j = i + 1; j < n; j++) e -= gm[i] * gm[j] / length(x[j] - x[i]);
    }
    const double mu = gm[0];
    for (int i = 1; i < n; i++) {
        const Vec3 r = x[i] - x[0], w = v[i] - v[0];
        const double rr = length(r), w2 = dot(w, w);
        e += gm[i] * (0.375 * w2 * w2 + 1.5 * mu * w2 / rr + 0.5 * mu * mu / (rr * rr)) / (kC * kC);
    }
    return e;
}
static Vec3 test1pnAngular(int n, const double* gm, const Vec3* x, const Vec3* v, bool pn = true) {
    Vec3 l;
    for (int i = 0; i < n; i++) l = l + cross(x[i], v[i]) * gm[i];
    const double mu = gm[0];
    for (int i = 1; i < n && pn; i++) {
        const Vec3 r = x[i] - x[0], w = v[i] - v[0];
        l = l + cross(r, w) * (gm[i] * (0.5 * dot(w, w) + 3 * mu / length(r)) / (kC * kC));
    }
    return l;
}
static double testNREnergy(int n, const double* gm, const Vec3* x, const Vec3* v) {   // nbody.h: the Newtonian energy and -3 GM_sun^2 / (c^2 r^2) per unit GM
    double e = 0;
    for (int i = 0; i < n; i++) {
        e += 0.5 * gm[i] * dot(v[i], v[i]);
        for (int j = i + 1; j < n; j++) e -= gm[i] * gm[j] / length(x[j] - x[i]);
    }
    for (int i = 1; i < n; i++) { const Vec3 d = x[i] - x[0]; e -= gm[i] * 3 * gm[0] * gm[0] / (kC * kC * dot(d, d)); }
    return e;
}
struct GRConst { double e = 0, l = 0, nr = 0, ln = 0; };
static GRConst runGRConstants(int n, const double* gm, Vec3* x, Vec3* v, long steps) {
    GRConst m;
    const double e0 = test1pnEnergy(n, gm, x, v), n0 = testNREnergy(n, gm, x, v);
    const Vec3 l0 = test1pnAngular(n, gm, x, v), ln0 = test1pnAngular(n, gm, x, v, false);
    for (long i = 1; i <= steps; i++) {
        nbodyStepAccurateN(n, gm, x, v, 86400, true);
        if (i % 50 == 0) {
            m.e = std::max(m.e, std::fabs(test1pnEnergy(n, gm, x, v) / e0 - 1)); m.l = std::max(m.l, length(test1pnAngular(n, gm, x, v) - l0) / length(l0));
            m.nr = std::max(m.nr, std::fabs(testNREnergy(n, gm, x, v) / n0 - 1)); m.ln = std::max(m.ln, length(test1pnAngular(n, gm, x, v, false) - ln0) / length(ln0));
        }
    }
    return m;
}
static void testAccurateGRConstants() {
    const long n = 36500;                                         // 100 years of one-day steps (the drift check's)
    {   // the Sun and Mercury alone (the lab's GMs, Mercury's real start relative to the Sun): the left-over terms are of order GM_Mercury / GM_sun = 1.7e-7 of the 1PN terms
        const NBodyState s = nbodyStartState();
        const double gm[2] = {kRealGM[0], kRealGM[1]};
        const double mt = gm[0] + gm[1];
        const Vec3 r = s.x[1] - s.x[0], w = s.v[1] - s.v[0];
        Vec3 x[2] = {r * (-gm[1] / mt), r * (gm[0] / mt)}, v[2] = {w * (-gm[1] / mt), w * (gm[0] / mt)};
        const GRConst m = runGRConstants(2, gm, x, v, n);
        std::printf("accurate step, GR on, Sun and Mercury, 100 years: 1PN energy |dE/E| %.3e, 1PN |dL|/|L| %.3e; Nobili-Roxburgh energy %.3e, Newtonian L %.3e\n", m.e, m.l, m.nr, m.ln);
        check("accurate step, GR on, Sun and Mercury: the 1PN energy and angular momentum are constant to 1e-12 over 100 years", m.e < 1e-12 && m.l < 1e-12);
        check("accurate step, GR on, Sun and Mercury: the 1PN energy is kept 100 times tighter than the Nobili-Roxburgh energy, the 1PN L than the Newtonian L",
              m.e * 100 < m.nr && m.l * 100 < m.ln);
    }
    // the nine bodies: the planets' pulls on each other leave terms of order (GM_Jupiter / GM_sun) (v_Jupiter / c)^2 = 1e-3 x 2e-9 = 2e-12 (larger for Saturn's pull on Jupiter
    // over a near resonance): the limits are the Newtonian step's own 1e-11 for both
    NBodyState s = nbodyStartState();
    const GRConst m = runGRConstants(kNBodies, kRealGM, s.x, s.v, n);
    std::printf("accurate step, GR on, nine bodies, 100 years: 1PN energy |dE/E| %.3e, 1PN |dL|/|L| %.3e; Nobili-Roxburgh energy %.3e, Newtonian L %.3e\n", m.e, m.l, m.nr, m.ln);
    check("accurate step, GR on, nine bodies: the 1PN energy and angular momentum are constant to 1e-11 over 100 years", m.e < 1e-11 && m.l < 1e-11);
    check("accurate step, GR on, nine bodies: the 1PN energy is kept 100 times tighter than the Nobili-Roxburgh energy (not a constant of this pull)", m.e * 100 < m.nr);
    // the drift check of the Data panel measures these same constants (ephem_table.cpp)
    const orbit::ephem::DriftResult R = orbit::ephem::driftCheckSteps(orbit::ephem::Integrator::Accurate, true, n);
    std::printf("drift check, accurate step, GR on: |dE/E| %.3e, |dL|/|L| %.3e\n", R.maxRelEnergy, R.maxRelAngular);
    check("accurate step, GR on: the drift check reports the 1PN energy and angular momentum (this loop's numbers, 1e-3)", R.done && std::fabs(R.maxRelEnergy - m.e) <= 1e-3 * m.e + 1e-16 &&
          std::fabs(R.maxRelAngular - m.l) <= 1e-3 * m.l + 1e-16);
}

// 0.99.2: the conserved quantities of the app's ten-body state (the nine and the Pluto system, nbodyStartState(true)). Each sum is written out here over all
// ten bodies (GM_Pluto = kRealGMPluto), and the integrations must keep them: the accurate step (Newton + 1PN constants) and the Wisdom-Holman step with n = 10.
// 0.99.1 left Pluto out of the energy and angular momentum (nbodyMomentum and nbodyCentreOfMass had it) and nbodyStepN's buffers held 9 bodies.
static void testPlutoDiagnostics0992() {
    NBodyState s = nbodyStartState(true);
    check("0.99.2: the start state has the Pluto system", s.pluto);
    double gm[14]; Vec3 x[14], v[14];
    // 0.121.0: the sums also hold the bodies that pull since 0.121.0: Ceres (dx[0]) and Pallas, Vesta, Hygiea (GM from gm_de440.tpc, nbody.cpp)
    const auto load = [&](const NBodyState& st) {
        for (int i = 0; i < kNBodies; i++) { gm[i] = kRealGM[i]; x[i] = st.x[i]; v[i] = st.v[i]; }
        gm[9] = kRealGMPluto; x[9] = st.px; v[9] = st.pv;
        gm[10] = kRealGMCeres; x[10] = st.dx[0]; v[10] = st.dv[0];
        for (int i = 0; i < kNBodyAst; i++) { gm[11 + i] = kRealGMAsteroid[i]; x[11 + i] = st.ax[i]; v[11 + i] = st.av[i]; }
    };
    load(s);
    check("0.121.0: the start state has Ceres and the three asteroids", s.dwarfs);
    double E = 0; Vec3 L;
    for (int i = 0; i < 14; i++) {
        E += 0.5 * gm[i] * dot(v[i], v[i]);
        for (int j = i + 1; j < 14; j++) E -= gm[i] * gm[j] / length(x[j] - x[i]);
        L = L + cross(x[i], v[i]) * gm[i];
    }
    double EGR = E;
    const double c2 = units::kLightSpeed * units::kLightSpeed;
    for (int i = 1; i < 14; i++) { const Vec3 d = x[i] - x[0]; EGR -= gm[i] * 3.0 * gm[0] * gm[0] / c2 / dot(d, d); }
    double E1 = E; Vec3 L1 = L;
    for (int i = 1; i < 14; i++) {
        const Vec3 r = x[i] - x[0], w = v[i] - v[0];
        const double rr = length(r), w2 = dot(w, w);
        E1 += gm[i] * (0.375 * w2 * w2 + 1.5 * gm[0] * w2 / rr + 0.5 * gm[0] * gm[0] / (rr * rr)) / c2;
        L1 = L1 + cross(r, w) * (gm[i] * (0.5 * w2 + 3 * gm[0] / rr) / c2);
    }
    const double eP = std::fabs(nbodyEnergy(s) / E - 1), eG = std::fabs(nbodyEnergyGR(s) / EGR - 1), e1 = std::fabs(nbodyEnergy1PN(s) / E1 - 1);
    const double lP = length(nbodyAngularMomentum(s) - L) / length(L), l1 = length(nbodyAngularMomentum1PN(s) - L1) / length(L1);
    std::printf("  ten-body sums: energy %.1e, GR %.1e, 1PN %.1e, L %.1e, L 1PN %.1e (Pluto's share of L: %.1e)\n", eP, eG, e1, lP, l1,
                length(cross(s.px, s.pv)) * kRealGMPluto / length(L));
    check("0.99.2: nbodyEnergy, nbodyEnergyGR, nbodyEnergy1PN include the Pluto system (0.121.0: and Ceres, Pallas, Vesta, Hygiea) (1e-14)", eP < 1e-14 && eG < 1e-14 && e1 < 1e-14);
    check("0.99.2: nbodyAngularMomentum and its 1PN form include the Pluto system (0.121.0: and Ceres, Pallas, Vesta, Hygiea) (1e-14)", lP < 1e-14 && l1 < 1e-14);
    // the nine-body state means what it always meant
    const NBodyState s9 = nbodyStartState(false);
    double E9 = 0;
    for (int i = 0; i < kNBodies; i++) { E9 += 0.5 * kRealGM[i] * dot(s9.v[i], s9.v[i]); for (int j = i + 1; j < kNBodies; j++) E9 -= kRealGM[i] * kRealGM[j] / length(s9.x[j] - s9.x[i]); }
    check("0.99.2: a nine-body state's energy is the nine bodies' sum", std::fabs(nbodyEnergy(s9) / E9 - 1) < 1e-14);
    // the accurate step with GR (IERS 1PN) on all ten bodies (no Earth-Moon split) over 100 years of one-day steps: the 1PN constants stay, to the nine-body
    // check's 1e-11 (testAccurateGRConstants)
    {
        NBodyState t = s;
        t.dwarfs = false;
        load(t);
        const double e0 = nbodyEnergy1PN(t); const Vec3 l0 = nbodyAngularMomentum1PN(t);
        double maxE = 0, maxL = 0;
        for (int k = 1; k <= 36500; k++) {
            nbodyStepAccurateN(10, gm, x, v, kNBodyStep, true);
            if (k % 365 == 0) {
                for (int i = 0; i < kNBodies; i++) { t.x[i] = x[i]; t.v[i] = v[i]; }
                t.px = x[9]; t.pv = v[9];
                maxE = std::max(maxE, std::fabs(nbodyEnergy1PN(t) / e0 - 1)); maxL = std::max(maxL, length(nbodyAngularMomentum1PN(t) - l0) / length(l0));
            }
        }
        std::printf("  ten bodies, accurate step with 1PN, 100 years: energy %.1e, L %.1e\n", maxE, maxL);
        check("0.99.2: ten bodies (Pluto in), accurate step with GR, 100 years: the 1PN energy and L constant to 1e-11", maxE < 1e-11 && maxL < 1e-11);
    }
    // nbodyStepN with n = 10 (Wisdom-Holman, Newton): the ten bodies' energy, momentum and angular momentum written out above
    {
        load(s);
        const auto energy = [&]() { double e = 0; for (int i = 0; i < 10; i++) { e += 0.5 * gm[i] * dot(v[i], v[i]); for (int j = i + 1; j < 10; j++) e -= gm[i] * gm[j] / length(x[j] - x[i]); } return e; };
        const auto angular = [&]() { Vec3 l; for (int i = 0; i < 10; i++) l = l + cross(x[i], v[i]) * gm[i]; return l; };
        const double e0 = energy(); const Vec3 l0 = angular();
        double maxE = 0, maxL = 0;
        for (int k = 0; k < 365 * 100; k++) {
            nbodyStepN(10, gm, x, v, kNBodyStep, false);
            if (k % 365 == 0) { maxE = std::max(maxE, std::fabs(energy() / e0 - 1)); maxL = std::max(maxL, length(angular() - l0) / length(l0)); }
        }
        bool finite = true;
        for (int i = 0; i < 10; i++) finite = finite && std::isfinite(x[i].x + x[i].y + x[i].z + v[i].x + v[i].y + v[i].z);
        std::printf("  nbodyStepN n = 10, 100 years: energy %.1e, L %.1e\n", maxE, maxL);
        check("0.99.2: nbodyStepN with n = 10 (Pluto in), 100 years: finite, energy to 1e-8, L to 1e-12", finite && maxE < 1e-8 && maxL < 1e-12);
    }
}

// 0.101.5 Bug #12: outside 1800-2100, nbodyStepAccurate (and stateAccel) must use the same bounded Moon model (moonGeocentricEllipse) as SolarSystem::updateMoon,
// never diverging or producing NaN at extreme epochs.
static void testMoonOutside01015() {
    const double hStep = 4 * kNBodyStep;
    // 1. Extreme epoch (T = 5000 centuries): ELP2000-82B overflows 1 - pw^2 - qw^2 < 0 -> NaN on 0.101.4
    {
        NBodyState s = nbodyStartState();
        const double jdFar = 2451545.0 + 36525.0 * 5000.0;
        nbodyStepAccurate(s, hStep, true, jdFar);
        bool finite = true;
        for (int i = 0; i < kNBodies; i++)
            finite = finite && std::isfinite(s.x[i].x + s.x[i].y + s.x[i].z + s.v[i].x + s.v[i].y + s.v[i].z);
        check("0.101.5 Bug #12: nbodyStepAccurate at T = 5000 centuries stays finite", finite);
    }
    // 2. Date outside 1800-2100 (year 2600): nbodyStepAccurate matches nbodyStepAccurateN fed with moonGeocentricEllipse
    {
        const double jdOut = kMoonElpLastJD + 36525.0 * 5.0;
        NBodyState s1 = nbodyStartState(), s2 = s1;
        nbodyStepAccurate(s1, hStep, true, jdOut);
        const double days = hStep / 86400.0;
        const Vec3 m3[3] = {moonGeocentricEllipse(jdOut), moonGeocentricEllipse(jdOut + 0.5 * days), moonGeocentricEllipse(jdOut + days)};
        nbodyStepAccurateN(kNBodies, kRealGM, s2.x, s2.v, hStep, true, 3, m3, true);   // 0.121.0: the clock's step has the Sun's J2
        double maxDiff = 0;
        for (int i = 0; i < kNBodies; i++) maxDiff = std::max(maxDiff, length(s1.x[i] - s2.x[i]));
        check("0.101.5 Bug #12: nbodyStepAccurate outside 1800-2100 matches moonGeocentricEllipse (diff " + std::to_string(maxDiff) + " m)", maxDiff < 1e-9);
    }
}

#include "test_orbit0123.inc"    // 0.123.0: the faster accurate step against 0.122.0's, bit for bit

int main() {
    t0123::testAccelParity0123();
    testMoonOutside01015();
    testPlutoDiagnostics0992();
    testTwoBody();
    testEightPlanets();
    testReversal();
    testConvergence();
    testClock();
    testMercuryPerihelion();
    testGRFormula();
    testGRPublished();
    testGROffIsOld();
    testGRConservation();
    testGRReversal();
    testGRMercuryEightPlanets();
    testBarycentreStays();
    testSunJupiterBarycentre();
    testSunWobbleRange();
    testAccurateGR();
    testAccurateKepler();
    testAccurateEightPlanets();
    testAccurateGRConstants();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
