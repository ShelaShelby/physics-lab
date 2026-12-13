// 0.78.0: comet tails calculated, not drawn for show.
//
// The dust tail (Finson & Probstein 1968, ApJ 154, 327, "A theory of dust comets. I. Model and equations", sect. II: the tail as dust grains on Kepler
// orbits): a grain leaves the nucleus at a past time t0 with the nucleus' own velocity (no ejection speed) and then moves on a Kepler orbit around a Sun
// whose GM is reduced to (1 - beta) GM. beta is the ratio of the sunlight's radiation force to the Sun's gravity on that grain (both fall as 1/r^2).
// A syndyne is all grains of one beta, released at every t0. A synchrone is all grains released at one t0, of every beta. The lab draws a grid of grains:
// kBetas values of beta times one release every kReleaseStepDays for kReleases releases.
//
// The gas (ion) tail points along the solar wind as the comet sees it: w = V r_hat - v (the wind blows straight out from the Sun at speed V, the comet
// moves at v). V = 400 km/s: NASA Marshall Space Flight Center, "The Solar Wind" (https://solarscience.msfc.nasa.gov/SolarWind.shtml, read 2026-11-24:
// "speeds of about 400 km/s"; "high (800 km/s) over coronal holes and low (300 km/s) over streamers"; data/comets/msfc_solarwind_2026-11-24.extract.txt).
//
// 0.121.0, three measured parts:
//  * the grains leave the coma with an ejection speed v = kEjectV0 sqrt(beta) (B. Liu & X. Liu 2024, A&A, arXiv:2405.15351, sect. 3.1: "vej ~ 139 beta^1/2 m s-1"
//    for comet C/2022 E3 (ZTF) at 1.7-3.4 au, from Jewitt & Meech 1987's eq. (4)), the same for every comet and distance. The direction of each grain is spread evenly
//    over the sunward half (the day side; a drawing choice), fixed for each release and beta (an integer hash), so the tail gets a width;
//  * the production follows the water-ice sublimation law g(r) = ALN (r/r0)^-m (1 + (r/r0)^n)^-k (Marsden, Sekanina & Yeomans 1973; the form: Sekanina & Kracht 2017,
//    arXiv:1703.00928, eq. (1); the constants: JPL's Horizons manual, the defaults r0 = 2.808 au, ALN = 0.1112620426, m = 2.15, n = 5.093, k = 4.6142, so g(1 au) = 1).
//    A grain of a release is made when its hash number u < g(r) / g(q) (q the perihelion): at perihelion every grain, at 3 au about 1 in 10 for Halley, so the dust
//    tapers smoothly (until 0.120.0: all grains inside 4 au, none beyond);
//  * Poynting-Robertson drag: d2r/dt2 = -GM (1 - beta) r / r^3 - (beta GM / (c r^2)) ((rdot / r) r + v) (Moro-Martin 2012, arXiv:1203.0005, eq. (3), after Burns, Lamy &
//    Soter 1979). The drag is added by kicks around the exact Kepler drift (kick, drift half the age, kick, drift half the age), on the CPU and the GPU alike.
// What is a choice, not a measurement (the app's text says so): the range of beta (0 to 1), the release grid (every 6 hours, 40 days back), the brightness (every
// grain the same), the gas tail's length (as long as the dust tail). Left out: grain sizes beyond beta, the solar wind's drag on the grains (about 35 % of the
// Poynting-Robertson drag, Moro-Martin 2012 sect. 5.3), the ion tail's kinks, jets and outbursts, the Parker spiral of the field the ion tail drapes over
// (no saved formula; ROADMAP), activity of ices other than water (Hale-Bopp and C/2017 K2 far out).
// The CPU path here, in double, is the reference. The GPU twin is kGrainsCS (render/shaders.h), run by the rocks' program object (render/vk_card.cpp).
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "vec3.h"

namespace orbit {

struct CometData;

namespace tail {

constexpr double kSolarWindKmS = 400;        // NASA MSFC "The Solar Wind" (see above)
constexpr double kEjectV0 = 139;             // m/s at beta = 1: Liu & Liu 2024 (above)
// the water-ice sublimation law (above): JPL Horizons manual's defaults
constexpr double kSubR0 = 2.808, kSubALN = 0.1112620426, kSubM = 2.15, kSubN = 5.093, kSubK = 4.6142;
double sublimation(double rAU);                // g(r), 1 at 1 au
double cAuDay();                               // the speed of light in AU/day
// the Poynting-Robertson acceleration (AU/day^2) on a grain of this beta at r (AU), v (AU/day): -(beta GM / (c r^2)) ((rdot / r) r + v)
Vec3 prAccel(const Vec3& r, const Vec3& v, double beta);
// a grain's state after dt days from (r0, v0): Kepler around (1 - beta) GM with the drag's kicks (above). The CPU twin of kGrainsCS.
void grainPropagate(const Vec3& r0, const Vec3& v0, double beta, double dt, Vec3& r, Vec3& v);
// the hash numbers of grain i of release k: u[0], u[1] the ejection direction, u[2] the production draw (all in [0, 1))
void grainHash(std::int64_t k, int i, double u[3]);
constexpr double kReleaseStepDays = 0.25;    // a drawing choice: one release every 6 hours of simulated time
constexpr int kReleases = 160;               // a drawing choice: 160 releases, so the oldest grains drawn are 40 days old
constexpr int kBetas = 40;                   // a drawing choice: beta = (i + 0.5) / 40, i = 0..39 (0.0125 to 0.9875)
constexpr int kGrains = kReleases * kBetas;
constexpr int kStride = 8;                   // floats a grain for the GPU: r0 (3, AU), v0 (3, AU/day), mu (AU^3/day^2; below 0: no grain), 0
constexpr double kJ2000 = 2451545.0;         // the release times are days since JD 2451545.0 (TDB)

double gmSunAuDay();                          // units::kGMSun in AU^3/day^2
inline double betaOf(int i) { return (i + 0.5) / kBetas; }

// Kepler motion by the universal-variable formulation with Stumpff functions and Lagrange's f and g (the textbook method: H. D. Curtis, "Orbital Mechanics
// for Engineering Students", chapter 3): the state dt after (r0, v0) around a centre of gravitational parameter mu (any units that agree). Ellipses,
// parabolas and hyperbolas alike. mu <= 0: a straight line. Checked by tests/test_orbit.cpp testCometTail078 against conservation of energy and angular
// momentum and against the elliptic Kepler solution (orbit::keplerState).
void propagate(const Vec3& r0, const Vec3& v0, double mu, double dt, Vec3& r, Vec3& v);

// The gas tail's direction (a unit vector): along V r_hat - v. pos, m (Sun at the origin); vel, m/s; windKmS the solar wind's speed.
Vec3 ionTailDirection(const Vec3& pos, const Vec3& vel, double windKmS = kSolarWindKmS);

// One comet's grains: a ring of kReleases releases, kBetas grains each. Release k (time k * kReleaseStepDays after J2000) lives in ring row k mod kReleases.
class CometGrains {
public:
    // brings the ring to the time jdTDB: the releases k = kNow - kReleases + 1 .. kNow, kNow = floor((jdTDB - J2000) / step). Rows whose release changed
    // are worked out again and listed in dirty() (grain ranges: first, count). A grain that was not made (its draw above g(r) / g(q)) has mu < 0.
    void update(const CometData& c, double jdTDB);
    void clearDirty() { dirty_.clear(); }
    const std::vector<std::pair<int, int>>& dirty() const { return dirty_; }
    const std::vector<float>& el() const { return el_; }          // kGrains x kStride floats (the GPU's copy)
    const std::vector<double>& t0() const { return t0_; }         // kGrains release times, days since J2000 (TDB)
    int live() const { return live_; }                            // how many grains exist now
    double now() const { return now_; }                           // days since J2000 of the last update
    // the CPU reference: grain g's place at the last update's time, AU, Sun at the origin (false: no grain there)
    bool position(int g, Vec3& r) const;
    // the dust tail's reach: of each release's largest beta that was made, the grain farthest from the nucleus now (false: none). Until 0.120.0: the oldest release's largest beta
    bool farthest(Vec3& r) const;
    std::uint64_t serial() const { return serial_; }
    void setSerial(std::uint64_t s) { serial_ = s; }
private:
    struct Row { std::int64_t k = INT64_MIN; bool on = false; Vec3 r0, v0; Vec3 dv[kBetas]; bool made[kBetas] = {}; };   // dv: each grain's ejection (AU/day)
    std::vector<Row> rows_ = std::vector<Row>(kReleases);
    std::vector<float> el_ = std::vector<float>(std::size_t(kGrains) * kStride, 0.f);
    std::vector<double> t0_ = std::vector<double>(std::size_t(kGrains), 0.0);
    std::vector<std::pair<int, int>> dirty_;
    double now_ = 0;
    Vec3 nucNow_;                     // the nucleus at the last update, AU
    int live_ = 0;
    std::uint64_t serial_ = 0;
};

}  // namespace tail
}  // namespace orbit
