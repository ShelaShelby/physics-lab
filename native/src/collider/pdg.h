// 0.104.0: the Collider Lab's particle table and constants. Every number is copied from a saved source and tests/test_collider.cpp checks it
// against the saved line (native/data/collider/*.extract.txt, and codata2022_allascii.txt for the CODATA values):
//   masses and total widths: PDG 2025, mass_width_2025.txt (the table for Monte Carlo programs; GeV)
//   mean lives and decay fractions: PDG 2025 Lepton and Meson Summary Tables
//   G_F and the effective weak mixing angle: PDG 2025 Review 1, Table 1.1 (and its footnote ††)
//   c, e, h, alpha, m_e, m_p: CODATA 2022 (NIST, https://physics.nist.gov/cuu/Constants/Table/allascii.txt)
// S. Navas et al. (Particle Data Group), Phys. Rev. D 110, 030001 (2024) and 2025 update.
// Units: GeV for energies, masses and widths; seconds for mean lives; metres for lengths; tesla for the field.
#pragma once

#include <string>
#include <vector>

namespace collider {

// ---- constants (CODATA 2022 unless named otherwise) ----
constexpr double kPi = 3.14159265358979323846;
constexpr double kC = 299792458.0;                      // speed of light, m/s (exact)
constexpr double kE = 1.602176634e-19;                  // elementary charge, C (exact)
constexpr double kH = 6.62607015e-34;                   // Planck constant, J s (exact)
constexpr double kHbarGeVs = kH / (2 * kPi * kE) * 1e-9;   // hbar in GeV s (exact from h and e: 6.582 119 569...e-25)
constexpr double kAlpha = 7.2973525643e-3;              // fine-structure constant at Q^2 = 0 (CODATA 2022)
constexpr double kMe = 0.51099895069e-3;                // electron mass, GeV (CODATA 2022: 0.510 998 950 69 MeV)
constexpr double kMp = 938.27208943e-3;                 // proton mass, GeV (CODATA 2022: 938.272 089 43 MeV)
constexpr double kGF = 1.1663785e-5;                    // Fermi constant G_F/(hbar c)^3, GeV^-2 (PDG 2025 Table 1.1)
constexpr double kSin2Eff = 0.23154;                    // effective leptonic weak mixing angle sin^2 theta_eff (PDG 2025 Table 1.1, footnote ††)
constexpr double kGeVm = 0.299792458;                   // c x 1e-9: p_T [GeV] = kGeVm |q| B [T] R [m] (exact from the SI definition of c)
constexpr double kPhiBee = 2.964e-4;                   // phi(1020) -> e+ e- (PDG 2025 Meson Summary Table, phi.br.ee): its coupling to the beams
constexpr double kGeV2mb = 0.3893793721;                // (hbar c)^2 in GeV^2 mbarn (PDG 2025 Table 1.1: 0.389 379 372 1... exact*), for showing cross sections in nb

// ---- particles (PDG Monte Carlo numbers; a negative number is the antiparticle) ----
enum Id {
    kElectron = 11, kNuE = 12, kMuon = 13, kNuMu = 14, kTau = 15, kNuTau = 16, kPhoton = 22, kZ = 23, kW = 24,
    kPi0 = 111, kPiPlus = 211, kRhoPlus = 213, kD0 = 421, kBPlus = 521, kKL = 130, kKS = 310, kKPlus = 321, kPhi = 333, kJpsi = 443, kUpsilon = 553, kProton = 2212
};

enum class Kind { Electron, Muon, Tau, Neutrino, Photon, ChargedHadron, NeutralHadron, Boson, Resonance };

struct Mode {                     // one decay of the particle (its PDG number positive)
    double br;                    // the measured fraction (PDG 2025 summary table)
    int n;                        // 2 or 3 daughters
    int d[3];                     // daughters' PDG numbers
    int me;                       // 0: isotropic two-body or flat three-body phase space; 1: V-A (d[0] the charged lepton, d[1] its antineutrino, d[2] the parent's neutrino);
                                  // 2 (0.118.0): the flat Dalitz plot weighted by the rho(770)'s shape in m^2(d[0] d[1]) (ee_sim.h rhoShape)
};

struct Particle {
    int id;                       // PDG number (the particle; the antiparticle is -id)
    const char* name;             // "muon"
    const char* symbol;           // "μ⁻" (the particle's; Info::symbol gives the antiparticle's)
    const char* antiSymbol;       // "μ⁺" ("" for a particle that is its own antiparticle)
    int charge;                   // in units of e (the particle's)
    double mass;                  // GeV
    double width;                 // total width, GeV (0: stable, or given by its mean life)
    double life;                  // mean life, s (0: stable or none measured; then hbar / width)
    Kind kind;
    std::vector<Mode> modes;      // the decays the lab makes (their fractions renormalised among themselves when it picks one)
    double modesShare;            // the sum of their measured fractions (how much of the particle's decays the lab shows)
};

const Particle* find(int id);                           // by PDG number of either sign; nullptr for an unknown one
const std::vector<Particle>& table();
int charge(int id);                                     // with the antiparticle's sign
double mass(int id);
const char* symbol(int id);
std::string name(int id);                               // "muon", "antimuon" style names are not used: "muon (μ⁺)"
Kind kind(int id);
bool stable(int id);                                    // no decay in the lab (e, p, photon, neutrinos)
double meanLife(int id);                                // s: the measured mean life, else hbar / width (stable: 0)
double cTau(int id);                                    // c x mean life, m (stable: 0)
bool selfConjugate(int id);
int conjugate(int id);                                  // the antiparticle's number (itself if self-conjugate)

// ---- the source lines (for the test that checks pdg.cpp against the saved extracts) ----
struct Quote { const char* file; const char* block; double value; int column; };   // column: which number of the line (0: the first), or -1 for the MC table's mass, -2 its width
const std::vector<Quote>& quotes();

}  // namespace collider
