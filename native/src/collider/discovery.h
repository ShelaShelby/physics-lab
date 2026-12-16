// 0.105.0: Collider Lab Discovery Mode (CPU double-precision reference, no graphics).
// Runs batch event generation for invariant-mass histograms (runBurstCpu) and energy scans across the PDG 2025
// resonance windows phi(1020), J/psi, Upsilon(1S), and Z0 (runScanCpu).
//
// Physics and limits (stated in the app):
//   - Lowest-order e+e- cross sections from ee_sim.h and PDG 2025 masses/widths/branching ratios (pdg.h).
//   - 0.106.0: optional initial-state radiation (ISR) for the energy scans (ScanInput::isr), below. Off: the Born curve.
//   - Measured-resolution mode applies a simple parametric Gaussian smearing model (not a Geant4 simulation):
//       charged tracks:  sigma(p)/p = sqrt((trackA * p_T)^2 + trackB^2)
//       calorimeters:    sigma(E)/E = sqrt(calStoch^2 / E + calConst^2)
//     0.107.1: the four numbers are the lab's illustrative choice, not measured data. PDG 2025 Review 35 (saved: data/collider/pdg2025/
//     rpp2025-rev-particle-detectors-accel.txt.gz) gives no single typical pair: its Table 35.13 lists each experiment's own calorimeter resolution,
//     and a tracker's momentum resolution depends on its layout (Sec. 35.12). So no value here is cited as measured.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <functional>

#include "collider/ee_sim.h"
#include "collider/pdg.h"

namespace collider {

enum class ScanWindow { Phi, Jpsi, Upsilon, Z, WW, Count };   // (0.129.0: WW, the W-pair threshold)
enum class Resolution { Ideal, Measured };
enum class Theory { Born, Pending, ISR };
inline Theory theoryState(bool isr,bool ready) { return !isr ? Theory::Born : ready ? Theory::ISR : Theory::Pending; }
inline const char* countLabel(ScanWindow w) { return w==ScanWindow::WW ? "Maximum count" : "Peak energy"; }
constexpr double kWWScanMin = 150.0;
enum class DiscoveryMode { Histogram, EnergyScan };

const char* scanWindowName(ScanWindow w);        // "φ(1020)", "J/ψ", "Υ(1S)", "Z⁰"
const char* resolutionName(Resolution r);        // "Ideal detector", "Measured resolution"

// Parametric Gaussian detector resolution: an illustrative model, the lab's own choice of numbers (not measured; said in Discovery Mode and the guide)
// 0.118.0: separate ECAL (photons) and HCAL (neutral hadrons) terms, the tracker's terms scale as bRef / B (the curvature's and the multiple scattering's
// share of sigma(p_T)/p_T both go as 1/B for a fixed tracker; PDG 2025 Review 35, Sec. 35.12, sigma(p_T)/p_T proportional to p_T / (B L^2) and
// to 1 / (B L sqrt(X0)) ...), and the measured direction has Gaussian errors in theta and phi. Still the lab's illustrative numbers.
struct ResolutionParams {
    double trackA = 0.0005;                      // GeV^-1: magnetic curvature term (at bRef)
    double trackB = 0.015;                       // 1.5 % multiple-scattering floor (at bRef)
    double calStoch = 0.05;                      // GeV^(1/2): 5 % / sqrt(E) stochastic term (ECAL: photons)
    double calConst = 0.01;                      // 1 % constant term (ECAL)
    double hadStoch = 0.5;                       // 0.118.0: GeV^(1/2), 50 % / sqrt(E) (HCAL: neutral hadrons)
    double hadConst = 0.03;                      // 0.118.0: 3 % (HCAL)
    double sigTheta = 0.001, sigPhi = 0.001;     // 0.118.0: rad, the measured direction's errors
    double bRef = 2.0;                           // 0.118.0: T, the field the tracker terms are given at
};

struct BurstInput {
    Process process = Process::Natural;
    double sqrtS = 91.1880;                      // GeV
    std::uint64_t seed = 1;
    int count = 2000;                            // number of simulated events
    Resolution resolution = Resolution::Ideal;
    ResolutionParams resParams;
    int nBins = 60;
    double massMin = 0.0;                        // GeV/c^2 (0,0 => defaultMassRange)
    double massMax = 0.0;
    double B = 2.0;                              // 0.118.0: the field, T (the tracker's resolution scales as bRef / B)
};

struct BurstResult {
    BurstInput in;
    double massMin = 0.0, massMax = 0.0;
    int nBins = 0;
    std::vector<std::uint32_t> bins;
    std::uint32_t underflow = 0, overflow = 0;
    std::uint32_t total = 0;
    std::uint32_t channelCounts[static_cast<int>(Channel::Count)] = {};
    double meanMass = 0.0, stdMass = 0.0;        // sample mean and std dev of reconstructed pair masses (GeV/c^2)
    double m2 = 0.0;                             // Welford sum of squared deviations for exact mergeBurst
    bool usedGpu = false;
};

struct ScanInput {
    ScanWindow window = ScanWindow::Z;
    Process process = Process::Natural;
    std::uint64_t seed = 1;
    int nPoints = 41;
    int targetPeakCounts = 400;                  // sets integrated luminosity per energy point (from the Born peak, ISR or not)
    Resolution resolution = Resolution::Ideal;
    ResolutionParams resParams;
    bool isr = false;                            // 0.106.0: the theory and the sampled counts with initial-state radiation
    double beamSpread = 0.0;                     // 0.118.0: the Gaussian spread of sqrt(s), GeV (0: none; the user's choice)
};

struct ScanPoint {
    double sqrtS = 0.0;                          // GeV
    double sigmaTheoryNb = 0.0;                  // exact theory cross section, nb
    double sigmaMeasNb = 0.0;                    // simulated counts / lumi, nb
    double sigmaErrNb = 0.0;                     // Poisson sqrt(max(1, N)) / lumi, nb
    std::uint32_t counts = 0;
};

struct ScanResult {
    ScanInput in;
    int resonanceId = 0;
    double pdgMass = 0.0, pdgWidth = 0.0;        // GeV (PDG 2025)
    double lumiNbInv = 0.0;                      // integrated luminosity per point, nb^-1
    std::vector<ScanPoint> points;
    std::uint32_t totalCounts = 0;
    bool usedGpu = false;
};

// Resonance window parameters: PDG id, saved PDG mass M and total width G, and [M - 4G, M + 4G] scan bounds (GeV).
// 0.129.0: WW: the W (id 24), M = 2 M_W (the threshold: the energies are kept as shifts from it and the luminosity is set there), G = Gamma_W,
// from kWWScanMin to kSqrtSMax (the lab's choice: the threshold's rise and the plateau, as LEP2 ran from 161 to 209 GeV).
void windowRange(ScanWindow w, int& pdgId, double& M, double& G, double& eMin, double& eMax);
// Total cross section in nb for the chosen process at sqrt(s) (GeV).
double sigmaProcessNb(Process p, double sqrtS);
// Default invariant-mass histogram range (GeV/c^2) for a process and collision energy.
// 0 to 1.15 sqrt(s) where decays spread the pair mass down to 0: tau pairs, phi -> kaons, and the natural mix above the tau threshold or at the
// phi(1020) (sqrt(s) up to the top of its scan window, M + 4 Gamma). Otherwise 0.85 to 1.15 sqrt(s).
void defaultMassRange(Process p, double sqrtS, double& massMin, double& massMax);

// 0.107.1: text for the Discovery panel (here so the tests can check it)
std::string energyText(double gev);                       // 4 significant figures in GeV, MeV or keV: "92.6 keV"
// n + 1 equally spaced tick labels from lo to hi, fixed-point with the fewest decimals that keep each label within 1/20 of a step of its value
std::vector<std::string> axisTickLabels(double lo, double hi, int n);

// ---- 0.106.0: initial-state radiation (ISR) ----
// sigma(s) = integral_0^xMax W(s, x) sigma_0(s (1 - x)) dx (PDG 2025 Review 55, Eq. (55.1); Benayoun et al., Mod. Phys. Lett. A 14, 2605 (1999),
// Eqs. (3), (4), (8), after Kuraev and Fadin, Sov. J. Nucl. Phys. 41, 466 (1985)), x = E_gamma / E_beam, the radiator to first order:
//   W(s, x) = Delta beta x^(beta - 1) - (beta / 2)(2 - x),  L = ln(s / m_e^2),  beta = (2 alpha / pi)(L - 1) (also Actis et al. 2010, Eq. (34)),
//   Delta = 1 + (alpha / pi)(3 L / 2 + pi^2 / 3 - 2).
// The terms of order alpha^2 (Benayoun's beta^2 and delta_2), pair emission, vacuum polarisation and the beam-energy spread are left out.
// The photon may take at most kIsrXMax of one beam's energy (37.5 % of sqrt(s), so sqrt(s') >= sqrt(s) / 2): the lab's event selection, said in the app.
// Integration: u = x^beta turns beta x^(beta - 1) dx into du, so the endpoint singularity is gone. Midpoint rule with `nodes` points in
// u in [0, xMax^beta]: integrand sigma_0(x(u)) [Delta - (1/2)(2 - x) x / u] (x^(1 - beta) = x / u). The GPU (shaders.h kColliderCS) does the
// same sum in single precision with every resonance's energy kept as a shift from its mass (delta - sqrt(s) x / (1 + sqrt(1 - x))).
constexpr double kIsrXMax = 0.75;
constexpr int kIsrNodes = 2048;
double isrL(double s);                                   // ln(s / m_e^2), s in GeV^2
double isrBeta(double s, double alpha = kAlpha);
double isrDelta(double s, double alpha = kAlpha);
// sigma0(sqrtSPrime) in any unit; the result in the same unit
double isrConvolve(double sqrtS, const std::function<double(double)>& sigma0, double alpha = kAlpha, int nodes = kIsrNodes);
double sigmaProcessIsrNb(Process p, double sqrtS, double alpha = kAlpha, int nodes = kIsrNodes);

// Reconstructed invariant mass of the two most energetic visible final particles of one event (GeV/c^2).
// Returns 0 if fewer than two visible final particles exist.
// 0.106.0: an unstable particle decays inside when its lab flight is shorter than the straight path from its vertex to the surface of the
// closed cylinder that would stop it (detector.h: kEcalIn for e and photons, kHcalIn for hadrons, kMuonOut otherwise): barrel or end cap,
// whichever it meets first (r / sin theta or h / |cos theta| from the collision point). The helix's longer path in the field is left out.
// 0.118.0: B, the field (T), sets the tracker's resolution (ResolutionParams::bRef / B).
double pairMassEvent(const Event& e, Resolution res, const ResolutionParams& rp, Rng& r, double B);

// ---- 0.118.0: the beams' energy spread ----
// sigma_obs(E) = integral G(E' - E; sigmaE) sigma(E') dE' (G a normal density). Nodes: E' = M + (Gamma / 2) sinh(v), v uniform (midpoint rule, kSpreadNodes)
// over the range that maps to E +- kSpreadSigmas sigmaE, (M, Gamma) the scan window's resonance: dense across the resonance's width and spread out over
// the Gaussian's. The GPU (kColliderCS job mode 3) takes one node per thread, one workgroup per energy.
constexpr int kSpreadNodes = 64;
constexpr double kSpreadSigmas = 6.0;
// 0.129.0: uniform = true (the W pair threshold, no narrow peak): the nodes evenly spaced over +-kSpreadSigmas sigmaE around E. The arcsinh map lost
// 1e-4 in float on the GPU at 90 GeV from its centre (E_k - E as a difference of two large numbers); evenly spaced, E_k - E is exact.
void spreadNode(double E, double sigmaE, double M, double G, int k, double& Ek, double& wk, bool uniform = false);   // node k's energy and weight (sum wk ~ 1)
double spreadConvolve(double E, double sigmaE, double M, double G, const std::function<double(double)>& sigma0, bool uniform = false);

// CPU double-precision reference implementations (also the fallback when GPU compute is unavailable).
BurstResult runBurstCpu(const BurstInput& in);
void mergeBurst(BurstResult& accum, const BurstResult& batch);
ScanResult runScanCpu(const ScanInput& in);

}  // namespace collider
