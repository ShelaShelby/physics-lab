// 0.105.0: Collider Lab Discovery Mode (CPU double-precision reference, no graphics).
// Runs batch event generation for invariant-mass histograms (runBurstCpu) and energy scans across the PDG 2025
// resonance windows phi(1020), J/psi, Upsilon(1S), and Z0 (runScanCpu).
//
// Physics and limits (stated in the app):
//   - Lowest-order e+e- cross sections from ee_sim.h and PDG 2025 masses/widths/branching ratios (pdg.h).
//   - No initial-state radiation (ISR) or radiative return tail yet, so the Z0 peak is symmetric.
//   - Measured-resolution mode applies a simple parametric Gaussian smearing model (not a Geant4 simulation):
//       charged tracks:  sigma(p)/p = sqrt((trackA * p_T)^2 + trackB^2)
//       calorimeters:    sigma(E)/E = sqrt(calStoch^2 / E + calConst^2)
#pragma once

#include <cstdint>
#include <vector>

#include "collider/ee_sim.h"

namespace collider {

enum class ScanWindow { Phi, Jpsi, Upsilon, Z, Count };
enum class Resolution { Ideal, Measured };
enum class DiscoveryMode { Histogram, EnergyScan };

const char* scanWindowName(ScanWindow w);        // "φ(1020)", "J/ψ", "Υ(1S)", "Z⁰"
const char* resolutionName(Resolution r);        // "Ideal detector", "Measured resolution"

// Parametric Gaussian detector resolution (simple model, documented in Discovery panel)
struct ResolutionParams {
    double trackA = 0.0005;                      // GeV^-1: magnetic curvature term
    double trackB = 0.015;                       // 1.5 % multiple-scattering floor
    double calStoch = 0.05;                      // GeV^(1/2): 5 % / sqrt(E) stochastic term
    double calConst = 0.01;                      // 1 % constant term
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
    int targetPeakCounts = 400;                  // sets integrated luminosity per energy point
    Resolution resolution = Resolution::Ideal;
    ResolutionParams resParams;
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
void windowRange(ScanWindow w, int& pdgId, double& M, double& G, double& eMin, double& eMax);
// Total cross section in nb for the chosen process at sqrt(s) (GeV).
double sigmaProcessNb(Process p, double sqrtS);
// Default invariant-mass histogram range (GeV/c^2) for a process and collision energy.
void defaultMassRange(Process p, double sqrtS, double& massMin, double& massMax);

// Reconstructed invariant mass of the two most energetic visible final particles of one event (GeV/c^2).
// Returns 0 if fewer than two visible final particles exist.
double pairMassEvent(const Event& e, Resolution res, const ResolutionParams& rp, Rng& r);

// CPU double-precision reference implementations (also the fallback when GPU compute is unavailable).
BurstResult runBurstCpu(const BurstInput& in);
void mergeBurst(BurstResult& accum, const BurstResult& batch);
ScanResult runScanCpu(const ScanInput& in);

}  // namespace collider
