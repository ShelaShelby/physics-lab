// 0.43: the Accurate quark style's clouds: where a proton's (or neutron's) up and down quarks and its gluons are found, from measured form factors.
// The tables come from native/tools/make_quark_density.py (method and sources: native/data/qcd/densities/README.txt): the transverse densities of
// Miller, PRL 99, 112001 (2007), i.e. seen along the direction of a very fast nucleon's motion (the only frame where a density is model independent).
// The quark clouds are NET densities (quarks minus antiquarks of each flavour): the sea's pairs cancel in them. The gluon cloud is the transverse
// density of the gluons' share of the momentum (the gravitational form factor A_g, lattice tripole). All are normalised to 1, per quark.
#pragma once
#include "quark_density_data.h"
#include <algorithm>
#include <cmath>

namespace atom {

enum class QdKind { U, D, G };   // the proton's u profile, its d profile, the gluons (in a neutron the u and d profiles swap: its d quarks have the proton's u profile)

inline const double* qdRho(QdKind k) { return k == QdKind::U ? kQdRhoU : k == QdKind::D ? kQdRhoD : kQdRhoG; }
inline const double* qdCum(QdKind k) { return k == QdKind::U ? kQdCumU : k == QdKind::D ? kQdCumD : kQdCumG; }

// the density at b (fm), fm^-2 (one quark, or the gluons, normalised to 1); 0 beyond the table's 4 fm. Linear between the 0.01 fm steps.
inline double quarkDensity(QdKind k, double b) {
    if (!(b >= 0)) b = 0;
    const double x = b / kQdStep;
    const int i = int(x);
    if (i >= kQdN - 1) return 0;
    const double f = x - i, *r = qdRho(k);
    return r[i] + f * (r[i + 1] - r[i]);
}

// the radius b (fm) inside which the fraction u (0..1) of the cloud lies: for drawing dots at random with the cloud's own spread (u uniform on 0..1)
inline double quarkDensityRadius(QdKind k, double u) {
    const double* c = qdCum(k);
    u = std::min(1.0, std::max(0.0, u));
    const int i = int(std::upper_bound(c, c + kQdN, u) - c);
    if (i <= 0) return 0;
    if (i >= kQdN) return (kQdN - 1) * kQdStep;
    const double d = c[i] - c[i - 1];
    return ((i - 1) + (d > 0 ? (u - c[i - 1]) / d : 0)) * kQdStep;
}

// <b^2> of the table, fm^2 (trapezoid on 2 pi b^3 rho, inside 4 fm)
inline double quarkDensityMeanB2(QdKind k) {
    const double* r = qdRho(k);
    double s = 0;
    for (int i = 0; i + 1 < kQdN; i++) {
        const double b0 = i * kQdStep, b1 = b0 + kQdStep;
        s += 0.5 * kQdStep * (2 * 3.14159265358979323846 * (b0 * b0 * b0 * r[i] + b1 * b1 * b1 * r[i + 1]));
    }
    return s;
}

// 0.129.0: the nucleon's transverse CHARGE density rho_ch(b), e / fm^2 (Miller, PRL 99, 112001 (2007), Eq. (2) applied to F1), from the per-quark profiles above.
// The flavour densities are rho_u = 2 rho_p + rho_n and rho_d = rho_p + 2 rho_n (README), so per quark u~ = rho_p + rho_n / 2 and d~ = rho_p + 2 rho_n, and back:
//   proton  rho_p = (2/3) (2 u~) - (1/3) d~ = (4/3) u~ - (1/3) d~
//   neutron rho_n = (2/3) d~ - (1/3) (2 u~) = (2/3) (d~ - u~)   (its one u quark has the proton's d profile, its two d quarks the u profile)
// The table's neutron: negative to 0.37 fm, positive to 1.21 fm, negative to 2.68 fm (beyond, below 1e-5 e/fm^2: the fits' extrapolated tails).
inline double nucleonChargeDensity(bool proton, double b) {
    const double u = quarkDensity(QdKind::U, b), d = quarkDensity(QdKind::D, b);
    return proton ? (4.0 * u - d) / 3.0 : 2.0 * (d - u) / 3.0;
}
// the charge inside radius b, e (trapezoid on 2 pi b rho, the table's 0.01 fm steps)
inline double nucleonChargeInside(bool proton, double b) {
    double s = 0;
    for (int i = 0; i + 1 < kQdN && (i + 1) * kQdStep <= b + 1e-12; i++) {
        const double b0 = i * kQdStep, b1 = b0 + kQdStep;
        s += 0.5 * kQdStep * 2 * 3.14159265358979323846 * (b0 * nucleonChargeDensity(proton, b0) + b1 * nucleonChargeDensity(proton, b1));
    }
    return s;
}

// 0.129.0: the charge slice's colour scale: -1..1, the sign of rho kept. asinh, so the neutron's tail (-7e-4 e/fm^2 at 1.5 fm, -1.5e-4 at 2 fm) shows beside the
// proton's centre (1.95): linear below kSliceRho0, logarithmic above; 1 at kSliceRhoMax. Monotonic and odd. A display choice, not physics.
constexpr double kSliceRho0 = 1e-4, kSliceRhoMax = 2.0;   // e / fm^2
inline double chargeSliceScale(double rho) {
    const double v = std::asinh(rho / kSliceRho0) / std::asinh(kSliceRhoMax / kSliceRho0);
    return std::max(-1.0, std::min(1.0, v));
}

}  // namespace atom
