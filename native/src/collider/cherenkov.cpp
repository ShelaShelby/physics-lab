// 0.106.0: see cherenkov.h.
#include "collider/cherenkov.h"

#include <algorithm>
#include <cmath>

#include "collider/pdg.h"

namespace collider {

const std::vector<Radiator>& radiators() {
    // PDG 2025, Review 35 (Particle Detectors at Accelerators), Sec. 35.5: "a fused silica radiator (n = 1.474), or a fluorocarbon gas
    // radiator (C5F12, n = 1.0017)"; DELPHI and SLD "have both liquid (C6F14, n = 1.276) and gas (C5F12, n = 1.0017) radiators".
    // Saved lines: data/collider/pdg2025_detectors.extract.txt. Silica aerogel is given only as a range (about 1.003 to 1.26): left out.
    static const std::vector<Radiator> v = {
        {"c5f12", "C₅F₁₂ gas", "gas", 1.0017},
        {"c6f14", "C₆F₁₄ liquid", "liquid", 1.276},
        {"silica", "Fused silica", "solid", 1.474},
    };
    return v;
}

namespace {
double nn1(double n) { return (n - 1.0) * (n + 1.0); }   // n^2 - 1 without losing digits for a gas (n - 1 ~ 1e-3)
}  // namespace

double cherenkovBeta(double p, double m) { return p > 0 ? p / std::sqrt(p * p + m * m) : 0.0; }

bool cherenkovEmits(double p, double m, double n) { return p > 0 && n > 1 && nn1(n) * p * p > m * m; }   // n beta > 1 <=> (n^2 - 1) p^2 > m^2

double cherenkovAngle(double p, double m, double n) {
    // Eq. (34.41): cos theta = 1/(n beta), tan theta = sqrt(beta^2 n^2 - 1) = sqrt((n^2 - 1) p^2 - m^2) / sqrt(p^2 + m^2)
    if (!cherenkovEmits(p, m, n)) return 0.0;
    return std::atan2(std::sqrt(nn1(n) * p * p - m * m), std::sqrt(p * p + m * m));
}

double cherenkovMaxAngle(double n) { return n > 1 ? std::atan(std::sqrt(nn1(n))) : 0.0; }   // acos(1/n)

double cherenkovThreshold(double m, double n) { return n > 1 ? m / std::sqrt(nn1(n)) : 0.0; }

double cherenkovYieldRel(double p, double m, double n) {
    // Eq. (34.43): d2N / dE dx proportional to sin^2 theta_c = 1 - 1/(n^2 beta^2) = ((n^2 - 1) p^2 - m^2) / (n^2 p^2); its largest value
    // (beta -> 1) is (n^2 - 1) / n^2, so the ratio is 1 - m^2 / ((n^2 - 1) p^2) = 1 - (p_thr / p)^2
    if (!cherenkovEmits(p, m, n)) return 0.0;
    return 1.0 - m * m / (nn1(n) * p * p);
}

std::vector<Hypothesis> cherenkovHypotheses(double p, double n) {
    std::vector<Hypothesis> v;
    for (int id : {kElectron, kMuon, kPiPlus, kKPlus, kProton}) {
        Hypothesis h;
        h.id = id;
        h.mass = mass(id);
        h.theta = cherenkovAngle(p, h.mass, n);
        h.threshold = cherenkovThreshold(h.mass, n);
        h.yield = cherenkovYieldRel(p, h.mass, n);
        h.emits = h.theta > 0;
        v.push_back(h);
    }
    return v;
}

}  // namespace collider
