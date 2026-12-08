// 0.106.0: Cherenkov light for the Collider Lab's RICH particle identification (double precision, no graphics).
// Physics (PDG 2025, Review 34, Sec. 34.7.1, Eqs. (34.41) and (34.43)):
//   cos theta_c = 1 / (n beta); light only above the threshold beta_t = 1/n, i.e. p_thr = m / sqrt(n^2 - 1).
//   The photon yield per length and photon energy is proportional to sin^2 theta_c = 1 - 1/(n^2 beta^2).
//   The lab shows it relative to its largest value (beta -> 1): sin^2 theta_c / (1 - 1/n^2) = 1 - (p_thr / p)^2.
// The angle is worked out as atan2(sqrt((n^2 - 1) p^2 - m^2), sqrt(p^2 + m^2)): the same angle as acos(1/(n beta)),
// without the loss of digits of acos near 1 (gas radiators: a few tens of mrad).
// Limits (said in the app): one fixed n per radiator (no chromatic dispersion), an ideal single ring (no multiple
// scattering, no photon counting, no detector resolution).
#pragma once

#include <vector>

namespace collider {

struct Radiator {
    const char* key;          // "c5f12", "c6f14", "silica"
    const char* name;         // shown in the app
    const char* phase;        // "gas", "liquid", "solid"
    double n;                 // refractive index (PDG 2025, Review 35, Sec. 35.5)
};
const std::vector<Radiator>& radiators();

double cherenkovBeta(double p, double m);                    // v/c = p / sqrt(p^2 + m^2)
bool cherenkovEmits(double p, double m, double n);          // n beta > 1
double cherenkovAngle(double p, double m, double n);        // theta_c in rad; 0 when n beta <= 1
double cherenkovMaxAngle(double n);                         // acos(1/n): beta -> 1
double cherenkovThreshold(double m, double n);              // p_thr = m / sqrt(n^2 - 1), GeV/c
double cherenkovYieldRel(double p, double m, double n);     // sin^2 theta_c / (1 - 1/n^2); 0 below the threshold

struct Hypothesis {
    int id = 0;               // PDG number of the positive particle (e+ shown as e)
    double mass = 0;          // GeV
    double theta = 0;         // rad (0: below threshold)
    double threshold = 0;     // GeV/c
    double yield = 0;         // relative, as cherenkovYieldRel
    bool emits = false;
};
// e, mu, pi, K, p at momentum p (GeV/c) in a radiator of index n
std::vector<Hypothesis> cherenkovHypotheses(double p, double n);

}  // namespace collider
