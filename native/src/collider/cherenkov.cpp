// 0.106.0: see cherenkov.h.
#include "collider/cherenkov.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "collider/kinematics.h"
#include "collider/pdg.h"

namespace collider {

const std::vector<Radiator>& radiators() {
    // PDG 2025, Review 35 (Particle Detectors at Accelerators), Sec. 35.5: "a fused silica radiator (n = 1.474), or a fluorocarbon gas
    // radiator (C5F12, n = 1.0017)"; DELPHI and SLD "have both liquid (C6F14, n = 1.276) and gas (C5F12, n = 1.0017) radiators".
    // Saved lines: data/collider/pdg2025_detectors.extract.txt. Silica aerogel is given only as a range (about 1.003 to 1.26): left out.
    // 0.118.0: the Sellmeier fits (n^2 - 1 = sum B lambda^2 / (lambda^2 - C^2), lambda in um), refractiveindex.info's "formula 1" coefficients
    // 0 B1 C1 B2 C2 ...: fused silica, Malitson 1965 (0.6961663 0.0684043 0.4079426 0.1162414 0.8974794 9.896161); C6F14 liquid, Chang et al.
    // 2024 (0.5532 0.0901). C5F12: none saved.
    static const std::vector<Radiator> v = {
        {"c5f12", "C₅F₁₂ gas", "gas", 1.0017, 0, {0, 0, 0}, {0, 0, 0}, ""},
        {"c6f14", "C₆F₁₄ liquid", "liquid", 1.276, 1, {0.5532, 0, 0}, {0.0901, 0, 0}, "Chang et al. 2024"},
        {"silica", "Fused silica", "solid", 1.474, 3, {0.6961663, 0.4079426, 0.8974794}, {0.0684043, 0.1162414, 9.896161}, "Malitson 1965"},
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

double refractiveIndex(const Radiator& r, double lambdaNm) {
    if (r.sellmeierTerms <= 0 || !(lambdaNm > 0)) return r.n;
    const double l2 = (lambdaNm * 1e-3) * (lambdaNm * 1e-3);
    double n2 = 1;
    for (int i = 0; i < r.sellmeierTerms && i < 3; i++) n2 += r.B[i] * l2 / (l2 - r.C[i] * r.C[i]);
    return std::sqrt(n2);
}
double frankTammPerNm(double beta, double n) {
    // Eq. (34.44) without its 1/lambda^2: 2 pi alpha (1 - 1/(beta^2 n^2)); divided by lambda^2 in m^2 times 1e-9 m per nm it is photons per m per nm
    const double s2 = 1 - 1 / (beta * beta * n * n);
    return s2 > 0 ? 2 * kPi * kAlpha * s2 : 0.0;
}
double frankTammDensity(const Radiator& r, double p, double m, double lambdaNm) {
    if (!(lambdaNm > 0)) return 0;
    const double l = lambdaNm * 1e-9;                                   // m
    return frankTammPerNm(cherenkovBeta(p, m), refractiveIndex(r, lambdaNm)) / (l * l) * 1e-9;
}
double frankTammYield(const Radiator& r, double p, double m, double l0, double l1) {
    // Simpson's rule, 600 intervals (the integrand is smooth: the test checks it against a finer sum)
    const int N = 600;
    const double h = (l1 - l0) / N;
    double s = frankTammDensity(r, p, m, l0) + frankTammDensity(r, p, m, l1);
    for (int i = 1; i < N; i++) s += (i % 2 ? 4 : 2) * frankTammDensity(r, p, m, l0 + i * h);
    return s * h / 3;
}
double cherenkovAngleAt(const Radiator& r, double p, double m, double lambdaNm) { return cherenkovAngle(p, m, refractiveIndex(r, lambdaNm)); }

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

// 0.125.0 (shell_collider.cpp richSection's numbers until 0.124.0, moved here unchanged)
RichReadout richReadout(const Radiator& rd, double pm, double m, int gen) {
    RichReadout o;
    const double n = rd.n;
    o.theta = cherenkovAngle(pm, m, n);
    o.threshold = cherenkovThreshold(m, n);
    o.yieldRel = cherenkovYieldRel(pm, m, n);
    o.thetaMax = cherenkovMaxAngle(n);
    o.hyp = cherenkovHypotheses(pm, n);
    o.chroma = rd.sellmeierTerms > 0 && o.theta > 0;
    if (o.chroma) {
        o.th400 = cherenkovAngleAt(rd, pm, m, kLambdaMin); o.th700 = cherenkovAngleAt(rd, pm, m, kLambdaMax);
        o.n400 = refractiveIndex(rd, kLambdaMin); o.n700 = refractiveIndex(rd, kLambdaMax);
        Rng rr(static_cast<std::uint64_t>(gen + 7) * 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(pm * 1e6));
        for (int k = 0; k < 48; k++) {
            const double l = sampleWavelength(rd, pm, m, [&rr] { return rr.uniform(); });
            const double tl = cherenkovAngleAt(rd, pm, m, l);
            if (!(tl > 0)) continue;
            o.photons.push_back({l, tl, 2 * kPi * rr.uniform()});
        }
    }
    if (o.theta > 0) o.perM = frankTammYield(rd, pm, m);
    return o;
}

const RichReadout& RichCache::get(const Radiator& r, double p, double m, int gen, int id) {
    if (!have_ || r_ != &r || p_ != p || m_ != m || gen_ != gen || id_ != id) {
        v_ = richReadout(r, p, m, gen);
        have_ = true; r_ = &r; p_ = p; m_ = m; gen_ = gen; id_ = id;
        made_++;
    }
    return v_;
}

}  // namespace collider
