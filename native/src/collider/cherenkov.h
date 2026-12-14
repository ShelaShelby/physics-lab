// 0.106.0: Cherenkov light for the Collider Lab's RICH particle identification (double precision, no graphics).
// Physics (PDG 2025, Review 34, Sec. 34.7.1, Eqs. (34.41) and (34.43)):
//   cos theta_c = 1 / (n beta); light only above the threshold beta_t = 1/n, i.e. p_thr = m / sqrt(n^2 - 1).
//   The photon yield per length and photon energy is proportional to sin^2 theta_c = 1 - 1/(n^2 beta^2).
//   The lab shows it relative to its largest value (beta -> 1): sin^2 theta_c / (1 - 1/n^2) = 1 - (p_thr / p)^2.
// The angle is worked out as atan2(sqrt((n^2 - 1) p^2 - m^2), sqrt(p^2 + m^2)): the same angle as acos(1/(n beta)),
// without the loss of digits of acos near 1 (gas radiators: a few tens of mrad).
// Limits (said in the app): an ideal ring (no multiple scattering, no detector resolution).
// 0.118.0: chromatic dispersion. n(lambda) from the Sellmeier formula n^2 - 1 = sum B_i lambda^2 / (lambda^2 - C_i^2) (lambda in um) where a published
// fit is saved: fused silica (Malitson 1965, data/collider/dispersion_silica_malitson.extract.txt, 0.21-6.7 um) and liquid C6F14 (Chang et al. 2024,
// data/collider/dispersion_c6f14_chang.extract.txt, 0.4-2.0 um). C5F12 gas: no published dispersion saved, so its one n (PDG 2025 Review 35) at every
// wavelength (said in the app). The lab's photon band is kLambdaMin..kLambdaMax (visible light, inside both fits' ranges).
// The photons: Frank-Tamm, d^2N / dx dlambda = (2 pi alpha z^2 / lambda^2) (1 - 1 / (beta^2 n(lambda)^2)) (PDG 2025 Review 34, Eq. (34.44)).
// Radiator::n stays the single value of Review 35 (the angles of cherenkovAngle and the hypotheses).
#pragma once

#include <vector>

namespace collider {

struct Radiator {
    const char* key;          // "c5f12", "c6f14", "silica"
    const char* name;         // shown in the app
    const char* phase;        // "gas", "liquid", "solid"
    double n;                 // refractive index (PDG 2025, Review 35, Sec. 35.5)
    int sellmeierTerms;       // 0.118.0: 0: no dispersion saved (n at every wavelength)
    double B[3], C[3];        // 0.118.0: Sellmeier B_i and C_i (um)
    const char* dispersionSource;   // 0.118.0: shown in the app ("" if none)
};
constexpr double kLambdaMin = 400.0, kLambdaMax = 700.0;   // nm: the lab's photon band (the lab's choice: visible light)
double refractiveIndex(const Radiator& r, double lambdaNm);             // n(lambda)
double frankTammPerNm(double beta, double n);                           // Eq. (34.44) times lambda^2 (z = 1): 2 pi alpha (1 - 1/(beta^2 n^2)); 0 below threshold
double frankTammDensity(const Radiator& r, double p, double m, double lambdaNm);   // d^2N / dx dlambda, photons per m per nm
double frankTammYield(const Radiator& r, double p, double m, double l0 = kLambdaMin, double l1 = kLambdaMax);   // photons per m in [l0, l1]
double cherenkovAngleAt(const Radiator& r, double p, double m, double lambdaNm);   // theta_c(lambda), rad
// a photon's wavelength drawn from the Frank-Tamm spectrum in the band (accept-reject; u01 gives uniform numbers in [0, 1)); -1 below threshold
template <class U> double sampleWavelength(const Radiator& r, double p, double m, U&& u01) {
    const double fmax = frankTammDensity(r, p, m, kLambdaMin) * 1.05;   // the density falls with lambda (1/lambda^2 and n falling): its largest value is at the band's start
    if (!(fmax > 0)) return -1;
    for (int i = 0; i < 10000; i++) {
        const double l = kLambdaMin + (kLambdaMax - kLambdaMin) * u01();
        if (u01() * fmax <= frankTammDensity(r, p, m, l)) return l;
    }
    return kLambdaMin;
}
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

// 0.125.0: the RICH readout's numbers for one track in one radiator (the Collider panel drew them anew every frame: 600 Simpson steps and 48 photons
// at 255 Hz while nothing changed, idle.collider_still busy). The same calls in the same order as the panel made them, so the same numbers.
struct RichPhoton { double lambda = 0, theta = 0, azimuth = 0; };
struct RichReadout {
    double theta = 0, threshold = 0, yieldRel = 0, thetaMax = 0;
    std::vector<Hypothesis> hyp;
    double perM = 0;                                         // frankTammYield (photons per m, 400-700 nm); 0 below threshold
    double th400 = 0, th700 = 0, n400 = 0, n700 = 0;         // only with a dispersion fit and light
    bool chroma = false;
    std::vector<RichPhoton> photons;                         // up to 48 (a photon whose angle is not above 0 is left out, as before)
};
// gen seeds the photons (the track's number): Rng((gen + 7) * 0x9E3779B97F4A7C15 ^ (uint64) (p 1e6))
RichReadout richReadout(const Radiator& r, double p, double m, int gen);
// the last readout, kept while the track (gen, id), its momentum and the radiator are the same
class RichCache {
public:
    const RichReadout& get(const Radiator& r, double p, double m, int gen, int id);
    long made() const { return made_; }
private:
    bool have_ = false;
    const Radiator* r_ = nullptr;
    double p_ = 0, m_ = 0;
    int gen_ = 0, id_ = 0;
    long made_ = 0;
    RichReadout v_;
};

}  // namespace collider
