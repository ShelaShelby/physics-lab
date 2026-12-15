// 0.129.0: the glow's shoulder tone curve, the nucleon at one Bjorken x and Miller's transverse charge density. Written before the code: on 0.128.0 none of
// glowShoulderT, pkXfAt, pkGlowAt, pkMeanB2At, pkSharesAt, nucleonChargeDensity, nucleonChargeInside or chargeSliceScale existed (the build failed).
// References are typed here, never taken from the module under test:
//  - hydrogen-like radial functions R_nl(r) ~ rho^l e^(-rho/2) L_(n-l-1)^(2l+1)(rho), rho = 2 Z r / n (Bethe & Salpeter 1957, eq. 3.17), normalised here
//    numerically. Helium 1s6p: the 1s electron sees Z = 2, the 6p electron the screened charge Z = 1 (Bethe & Salpeter, the helium section: a highly excited
//    electron outside the 1s core). The cloud seen on the screen is the column density, the density summed along the line of sight.
//  - the sRGB transfer function (IEC 61966-2-1) and 8-bit screens: a level below 0.5 / 255 shows as 0.
//  - a Gaussian mixture's <b^2> is the weighted mean of its parts' <b^2>; the shares of the momentum add up to 1.
//  - the transverse charge density integrates to the nucleon's charge (Miller, PRL 99, 112001 (2007): rho(b) is the 2D Fourier transform of F1, F1(0) = charge).
//    Proton centre: the independent fit of Venkat et al. 2011 gives 1.97 e/fm^2 (native/data/qcd/densities/README.txt). Neutron: Miller 2007's
//    abstract: "the central neutron charge density is negative".
#include "render/shading.h"
#include "atom/quark_density.h"

namespace {
// R_nl(r) unnormalised, hydrogen-like (associated Laguerre by its recurrence)
double radialR_0129(int n, int l, double Z, double r) {
    const double rho = 2 * Z * r / n;
    const int k = n - l - 1, a = 2 * l + 1;
    double L0 = 1, L1 = 1 + a - rho, L = k == 0 ? L0 : L1;
    for (int j = 1; j < k; j++) { L = ((2 * j + 1 + a - rho) * L1 - (j + a) * L0) / (j + 1); L0 = L1; L1 = L; }
    return std::pow(rho, l) * std::exp(-rho / 2) * L;
}
double radial2_0129(int n, int l, double Z, double r) { const double R = radialR_0129(n, l, Z, r); return R * R * r * r; }
// the spherically averaged density rho(r) = R^2 / (4 pi), normalised to one electron
struct Shell0129 {
    int n, l; double Z, norm = 1;
    Shell0129(int n_, int l_, double Z_) : n(n_), l(l_), Z(Z_) {
        double s = 0; const double rmax = 6.0 * n * n / Z; const int N = 200000;
        for (int i = 0; i < N; i++) { const double r = (i + 0.5) * rmax / N; s += radial2_0129(n, l, Z, r) * rmax / N; }
        norm = 1 / s;
    }
    double rho(double r) const { const double R = radialR_0129(n, l, Z, r); return norm * R * R / (4 * 3.14159265358979323846); }
    double column(double b) const {   // the density summed along the line of sight, a0^-2
        double s = 0; const double zmax = 6.0 * n * n / Z; const int N = 4000;
        for (int i = 0; i < N; i++) { const double z = (i + 0.5) * zmax / N; s += 2 * rho(std::sqrt(b * b + z * z)) * zmax / N; }
        return s;
    }
};
}  // namespace

static void testShoulder0129() {
    using render::glowShoulderT; using render::glowShoulder; using render::srgbEncode;
    // the curve: 0 at 0, rising, below 1, T(1) = 0.85, the hue kept
    checkTrue("0.129.0 glow shoulder: T(0) = 0", glowShoulderT(0) == 0);
    checkNum("0.129.0 glow shoulder: the exposure's peak (1) shows as 0.85", glowShoulderT(1), 0.85, 1e-12);
    bool rising = true, below = true;
    double prev = 0;
    for (int i = 0; i <= 1100; i++) {
        const double m = std::pow(10.0, -8 + 11.0 * i / 1100), t = glowShoulderT(m);
        rising = rising && t > prev; below = below && t < 1; prev = t;
    }
    checkTrue("0.129.0 glow shoulder: strictly rising from 1e-8 to 1e3", rising);
    checkTrue("0.129.0 glow shoulder: never reaches 1 (no channel clips)", below);
    bool hue = true;
    for (const auto& c : std::vector<std::array<double, 3>>{{1, 0.5, 0.25}, {0.02, 0.2, 0.1}, {3, 3, 1}, {1e-4, 5e-5, 0}}) {
        double v[3] = {c[0], c[1], c[2]};
        glowShoulder(v);
        const int big = c[0] >= c[1] && c[0] >= c[2] ? 0 : c[1] >= c[2] ? 1 : 2;
        for (int k = 0; k < 3; k++) hue = hue && std::fabs(v[k] * c[big] - c[k] * v[big]) <= 1e-12 * v[big] * c[big];
    }
    checkTrue("0.129.0 glow shoulder: the channels keep their ratios (the hue)", hue);

    // He 1s6p: the core and the outer shell on one picture. The 6p cloud fills the picture (400 points to 120 a0), the core is capped at the exposure's peak
    // as glowCapExposure does; each dot is the glow's soft disc of radius kGlow3DRadius points (cloud_dots.h), so the sums are blurred by it.
    const Shell0129 core(1, 0, 2.0), outer(6, 1, 1.0);
    const double a0PerPt = 120.0 / 400, R = atom::kGlow3DRadius;
    const auto blurred = [&](double X) {   // the light at (X, 0) points from the centre: both electrons' columns under the soft disc
        double s = 0, wsum = 0;
        for (int i = -24; i <= 24; i++) for (int j = -24; j <= 24; j++) {
            const double dx = R * i / 24, dy = R * j / 24, q = (dx * dx + dy * dy) / (R * R);
            if (q >= 1) continue;
            const double k = std::exp(-4 * q) - 0.0183156;
            const double b = std::hypot(X + dx, dy) * a0PerPt;
            s += k * (core.column(b) + outer.column(b)); wsum += k;
        }
        return s / wsum;
    };
    double bPeak = 0, best = 0;   // the 6p's outer (largest) lobe: the r where r^2 R^2 is largest
    for (int i = 1; i <= 6000; i++) { const double r = 120.0 * i / 6000, c = radial2_0129(6, 1, 1.0, r); if (c > best) { best = c; bPeak = r; } }
    const double centre = blurred(0), shell = blurred(bPeak / a0PerPt);
    const double v = shell / centre;   // the shell's light where the core is capped at 1
    const int oldLevel = int(std::lround(255 * srgbEncode(v))), newLevel = int(std::lround(255 * srgbEncode(glowShoulderT(v))));
    std::printf("  He 1s6p (column densities, blurred by the glow's dot): the 6p's outer lobe at b = %.1f a0, shell / core light %.3g: 8-bit level %d before 0.129.0, %d with the shoulder\n",
                bPeak, v, oldLevel, newLevel);
    checkTrue("0.129.0 He 1s6p: the outer 6p shell is far fainter than the 1s core (below 1e-3 of it)", v < 1e-3 && v > 0);
    checkTrue("0.129.0 He 1s6p: before the shoulder the shell showed as 8-bit level 0 or 1 (black)", oldLevel <= 1);
    checkTrue("0.129.0 He 1s6p: with the shoulder the shell shows at level 40 or more of 255", newLevel >= 40);
    checkTrue("0.129.0 He 1s6p: the core is not clipped (below 255) and stays brighter than the shell", int(std::lround(255 * srgbEncode(glowShoulderT(1.0)))) < 255 && glowShoulderT(1.0) > glowShoulderT(v));
}

static void testBjorkenX0129() {
    using namespace atom;
    // <b^2>(x) of everything drawn (+ Sea) falls as x rises across the slider's range
    // Below x = 1.2e-3 (H1's smallest measured x) the sea's and the gluons' widths are held at their measured values (quark_tomo.h pkMeanB2), so there the mixture is flat:
    // it moves only as the sea's share changes (within 0.1 %). From 1.2e-3 on it falls strictly.
    bool falls = true;
    double prev = 1e9;
    for (int i = 0; i <= 120; i++) {
        const double x = std::pow(10.0, std::log10(1.2e-3) + (std::log10(kBjMax) - std::log10(1.2e-3)) * i / 120), b2 = pkMeanB2At(7, x);
        falls = falls && b2 < prev && b2 > 0; prev = b2;
    }
    checkTrue("0.129.0 Bjorken x: <b^2>(x) of all partons falls monotonically from x = 0.0012 to 0.8", falls);
    checkNum("0.129.0 Bjorken x: below x = 0.0012 (widths held at the measured values) the mixture's <b^2> stays flat", pkMeanB2At(7, kBjMin), pkMeanB2At(7, 1.2e-3), 1e-3);
    checkTrue("0.129.0 Bjorken x: the nucleon at x = 0.8 is far smaller than at x = 0.001 (rms below half)", std::sqrt(pkMeanB2At(7, kBjMax)) < 0.5 * std::sqrt(pkMeanB2At(7, kBjMin)));
    // the mixture's <b^2> is the momentum-weighted mean of its parts' (each part pkMeanB2(kind, x), weight x f(x))
    {
        const double x = 0.05;
        double s = 0, m = 0;
        for (int k = 0; k < 7; k++) { const double w = pkXfAt(pkDrawOrder()[k], x); s += w * pkMeanB2(pkDrawOrder()[k], x); m += w; }
        checkNum("0.129.0 Bjorken x: pkMeanB2At at x = 0.05 is the momentum-weighted mean of the kinds' <b^2>", pkMeanB2At(7, x), s / m, 1e-12);
    }
    // integrated over every x, the one-x pictures give back the all-x picture (pkGlow(7), the default)
    for (const int nk : {2, 3, 7}) {
        double s = 0, m = 0;
        const int N = 20000;
        const double l0 = std::log(1e-5);
        for (int i = 0; i < N; i++) {
            const double x = std::exp(l0 * (1 - (i + 0.5) / N));
            for (int k = 0; k < nk; k++) { const double w = x * pkXfAt(pkDrawOrder()[k], x) * (-l0 / N); s += w * pkMeanB2(pkDrawOrder()[k], x); m += w; }   // momentum per ln x: x (x f(x))
        }
        const PkGlow G = pkGlow(nk);
        double g = 0;
        for (int i = 0; i < G.n; i++) g += G.weight[i] * G.w[i];
        checkNum("0.129.0 Bjorken x: the x-integral of <b^2>(x), weighted by the momentum, equals the all-x glow's <b^2> (" + std::to_string(nk) + " kinds)", s / m, g, 0.01);
    }
    // the shares at one x: they add up to 1; the valence quarks carry most at large x, the gluons most at small x; up valence about twice down valence at x ~ 0.3
    for (const double x : {1e-3, 0.01, 0.1, 0.3, 0.8}) {
        const PkShares S = pkSharesAt(x);
        checkNum("0.129.0 Bjorken x: the shares at x = " + fmt::shortestNumber(x) + " add up to 1", S.u + S.d + S.sea + S.g, 1.0, 1e-12);
    }
    checkTrue("0.129.0 Bjorken x: the gluons carry more than half at x = 0.001", pkSharesAt(1e-3).g > 0.5);
    checkTrue("0.129.0 Bjorken x: the valence quarks carry more than 80 % at x = 0.5", pkSharesAt(0.5).u + pkSharesAt(0.5).d > 0.8);
    { const PkShares S = pkSharesAt(0.3); checkTrue("0.129.0 Bjorken x: at x = 0.3 up valence carries more than down valence (2 up quarks, 1 down)", S.u > 1.5 * S.d); }
    // the AtomLab slider: clamped to the range, the choices accepted
    {
        AtomLab L; L.nowMs = [] { return 0.0; };
        L.setParam("bjlog", -9.0); checkNum("0.129.0 Bjorken x: the slider stops at x = 0.001", L.p.bjlog, -3.0, 1e-12);
        L.setParam("bjlog", 3.0); checkNum("0.129.0 Bjorken x: the slider stops at x = 0.8", L.p.bjlog, std::log10(0.8), 1e-12);
        L.setParam("bjmode", std::string("One x")); L.setParam("nview", std::string("2D Charge Slice"));
        checkTrue("0.129.0 Bjorken x: One x and 2D Charge Slice are accepted", L.p.bjmode == "One x" && L.p.nview == "2D Charge Slice");
        L.setParam("bjmode", std::string("Some x")); checkTrue("0.129.0 Bjorken x: an unknown choice is refused", L.p.bjmode == "One x");
    }
}

static void testChargeSlice0129() {
    using namespace atom;
    checkNum("0.129.0 charge slice: the proton's charge, integrated over the plane, is +1 e", nucleonChargeInside(true, 4.0), 1.0, 1e-3);
    checkNum("0.129.0 charge slice: the neutron's charge, integrated over the plane, is 0", nucleonChargeInside(false, 4.0), 0.0, 0, 1e-3);
    checkNum("0.129.0 charge slice: the proton's centre, against Venkat et al. 2011 (1.97 e/fm^2)", nucleonChargeDensity(true, 0), 1.97, 0.02);
    checkTrue("0.129.0 charge slice: the neutron's centre is negative (Miller 2007)", nucleonChargeDensity(false, 0) < 0);
    checkTrue("0.129.0 charge slice: the neutron has a positive ring (between 0.5 and 1 fm)", nucleonChargeDensity(false, 0.5) > 0 && nucleonChargeDensity(false, 0.8) > 0 && nucleonChargeDensity(false, 1.0) > 0);
    checkTrue("0.129.0 charge slice: the neutron's outer tail is negative (1.5 to 2.5 fm)", nucleonChargeDensity(false, 1.5) < 0 && nucleonChargeDensity(false, 2.0) < 0 && nucleonChargeDensity(false, 2.5) < 0);
    bool pos = true;
    for (int i = 0; i <= 300; i++) pos = pos && nucleonChargeDensity(true, 3.0 * i / 300) >= 0;
    checkTrue("0.129.0 charge slice: the proton's density is nowhere negative", pos);
    // the charge inside b: negative for the neutron's core, so the ring's charge is positive and the tail's negative
    checkTrue("0.129.0 charge slice: the neutron's charge inside 0.37 fm is negative and inside 1.2 fm positive", nucleonChargeInside(false, 0.3) < 0 && nucleonChargeInside(false, 1.2) > 0);
    // the colour scale: odd, rising, -1 .. 1
    bool odd = true, up = true;
    double prev = -2;
    for (int i = -400; i <= 400; i++) {
        const double r = kSliceRhoMax * i / 400, v = chargeSliceScale(r);
        odd = odd && std::fabs(v + chargeSliceScale(-r)) < 1e-12; up = up && v > prev && std::fabs(v) <= 1; prev = v;
    }
    checkTrue("0.129.0 charge slice: the colour scale is odd (the sign kept) and rising", odd && up);
    checkTrue("0.129.0 charge slice: the neutron's tail (1.5 and 2 fm) still has a visible colour (above 5 % of full)", std::fabs(chargeSliceScale(nucleonChargeDensity(false, 1.5))) > 0.05 &&
              std::fabs(chargeSliceScale(nucleonChargeDensity(false, 2.0))) > 0.05);
}

static void testAtom0129() {
    testShoulder0129();
    testBjorkenX0129();
    testChargeSlice0129();
}
