// The worst error of each planet in "Planet physics: Real" against JPL Horizons over 1800-2100, in km, as quoted in the app's note (0.10.3). Heliocentric position
// (planet minus Sun) after integrating from the JPL start of 2026-01-01 12:00 TDB with a 1-day step (0.29: the accurate step of nbody.h, re-measured;
// 0.28's Wisdom-Holman numbers were off {29231, 4762, 3960, 7293, 728, 151, 620, 2653} and on {70045, 45430, 22081, 22341, 2823, 1068, 876, 2791}), against Horizons' vector tables (source {source: DE441}, not DE440),
// measured by tests/test_jpl.cpp at the 301 tabulated dates (1 January 12:00 of every year). Each number is the measured maximum plus 0.2 km, rounded UP to a whole km, so it
// holds on Linux AND Windows (their maths libraries move the maxima by up to 0.17 km). 0.35: the Earth-Moon split uses every kept Moon term (nbody.h kMoonSplitTerms):
// Earth 14 km with relativity on (was 75), 13,726 off (was 13,655), Venus off 20,309 (was 20,310); the rest unchanged.
// 0.32: with the Pluto system (nbody.h); 0.29-0.31 were off {40962, 20309, 13655, 9286,
// 726, 150, 623, 2652} and on {24, 5, 75, 125, 379, 336, 515, 2582}; the test
// checks that every one of them is that, so the text can only change together with a re-measurement. Between the tabulated dates the error is not measured.
// 0.10.4 stage 2, Earth: the Earth entries below were measured for the Earth-Moon barycentre (the N-body body). The app now draws Earth itself (barycentre minus the Moon's share);
// tests/test_moon_real.cpp measures that against Horizons' Earth (399): 3,959.9 km (relativity off) and 22,080.1 km (on), which round up to the same two numbers, 3,960 and 22,081.
// 0.121.0: the full EIH 1PN equations for all bodies, the Sun's J2 along its IAU pole, and Ceres, Pallas, Vesta, Hygiea pulling (nbody.h). Re-measured: on {6, 3, 22, 26, 190, 7,
// 351, 1676} (0.120.0: {25, 5, 14, 125, 378, 360, 134, 1436}), off {40986, 20312, 13711, 9401, 912, 489, 516, 1746} (0.120.0: {40962, 20309, 13726, 9286, 728, 128, 298, 1506}),
// Pluto {1879, 1893} (0.120.0: {1889, 1908}), Ceres, Haumea, Makemake, Eris off {2203, 46, 21, 14} and on {525, 10, 12, 22} (0.120.0: {12051, 186, 187, 71}, {9324, 150, 163, 78}).
// The J2 brings Mercury from 31 to 5 km; the asteroids bring Mars, Jupiter, Saturn and Ceres closer, and Earth (+8 km), Uranus (+218) and Neptune (+240) further
// (measured by switching each part off; REPORT.md 0.121.0). Left out: the rest of the asteroid belt's mass (JPL integrates 343 asteroids and a ring), 2PN and higher.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>

#include "format.h"
#include "moon_elp.h"

namespace orbit {

constexpr int kRealErrCount = 8;                                                     // Mercury, Venus, Earth (the Earth-Moon barycentre), Mars, Jupiter, Saturn, Uranus, Neptune
constexpr const char* kRealErrName[kRealErrCount] = {"Mercury", "Venus", "Earth", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune"};
constexpr long kRealErrKmRelOff[kRealErrCount] = {40986, 20312, 13711, 9401, 912, 489, 516, 1746};      // general relativity off: plain Newtonian gravity (0.29: on is the default)
constexpr long kRealErrKmPluto[2] = {1879, 1893};                                                  // 0.32: the Pluto system {off, on}, measured the same way (Horizons' Pluto Barycenter)
constexpr long kRealErrKmDwarf[2][4] = {{2203, 46, 21, 14}, {525, 10, 12, 22}};    // 0.36: Ceres, Haumea, Makemake, Eris {off, on}, measured the same way (0.121.0: Ceres pulls; the other three are test particles, nbody.h)
constexpr long kRealErrKmRelOn[kRealErrCount] = {6, 3, 22, 26, 190, 7, 351, 1676};                    // general relativity on (0.121.0: the full EIH equations, all bodies)


// 0.10.5 stage 3: the same for "Planet physics: Simple" (planets from JPL's approximate Keplerian elements, 1800-2050 table, running time (until 0.75.1) followed a Sun-only leapfrog from them, so it drifted; since 0.75.2 it places each planet from the table at every date), quoted in the Simple note.
// Heliocentric position error against the same Horizons tables at the same 301 dates, measured by tests/test_jpl.cpp (the "Simple" block; the maximum over all 301 dates, so it includes
// 2050-2100, which the table is not made for; Saturn's worst is in 2067), each rounded UP to a whole km; the test checks they are the measured maxima. Earth = the Earth-Moon barycentre.
// 0.10.5 stage 4: they were 7641, 13959, 16314, 90248, 1840647, 7999511, 2912393, 2302277 km before; tests/test_jpl.cpp checks that no
// planet got worse by more than the au change can explain (1.42e-5 of its greatest distance from the Sun).
constexpr long kSimpleErrKm[kRealErrCount] = {7618, 13858, 16112, 90493, 1839933, 8000757, 2942873, 2341475};

// "Saturn 8.0, Uranus 2.9, Neptune 2.3, Jupiter 1.8, Mars 0.09, Earth 0.016, Venus 0.014, Mercury 0.0076": Simple's worst errors in million km, largest first
inline std::string simpleWorstErrorList() {
    int order[kRealErrCount];
    for (int i = 0; i < kRealErrCount; i++) order[i] = i;
    std::sort(order, order + kRealErrCount, [](int a, int b) { return kSimpleErrKm[a] > kSimpleErrKm[b]; });
    std::string t;
    for (int k = 0; k < kRealErrCount; k++) {
        const double mkm = kSimpleErrKm[order[k]] / 1e6;
        t += (k ? ", " : "") + std::string(kRealErrName[order[k]]) + " " + (mkm >= 1 ? fmt::fixed(mkm, 1) : fmt::precision(mkm, 2));
    }
    return t;
}


// "Mercury 29,231 km, Venus 4,762, ..., Neptune 2,653 km": Real's worst errors from the table above (0.10.5 stage 5: moved here from ui/orbit_panel.cpp)
inline std::string realWorstErrorList(bool relativityOn) {
    const long* km = relativityOn ? kRealErrKmRelOn : kRealErrKmRelOff;
    std::string t;
    for (int i = 0; i < kRealErrCount; i++) t += (i ? ", " : "") + std::string(kRealErrName[i]) + " " + fmt::commas(double(km[i])) + (i == kRealErrCount - 1 ? " km" : "");
    return t;
}

// The notes under "Planet physics" (0.10.5 stage 2/3: one paragraph each; the Real one showed as 10 lines at 1280 x 800, normal text size).
inline std::string realNoteText(bool relativityOn) {
    char moon[32];
    std::snprintf(moon, sizeof moon, "%.1f km", kMoonElpWorstKm);
    return std::string("Real: Sun, 8 planets and Pluto pull on each other. "
                       "Start: JPL Horizons (DE441), 1 Jan 2026 12:00 TDB; shown dates are UT, turned into TDB inside. "
                       "Moon: ELP2000-82B, 1800 to 1 Jan 2100 only; other moons as in Simple. "
                       "Ceres, Pallas, Vesta, Hygiea pull too. "
                       "Worst error vs Horizons, 1800-2100: Moon ") + moon + ", Pluto " + fmt::commas(double(kRealErrKmPluto[relativityOn ? 1 : 0])) + " km; planets, relativity " + (relativityOn ? "on" : "off") + ": " + realWorstErrorList(relativityOn) + ".";
}
inline std::string simpleNoteText() {
    return "Simple: each planet is put where JPL's table of approximate elements (with their slow rates) says for the date, running or jumped; the planets do not pull on each other. Worst error vs JPL Horizons, 1800-2100 (JPL's table is made for 1800-2050), "
           "in million km: " + simpleWorstErrorList() + ".";
}

}  // namespace orbit
