// 0.129.0: e+e- -> W+W- at lowest order (tree level), with the W's finite width (CC03) and its decays to four fermions. No graphics: tests/test_collider.cpp.
//
// Source: W. Beenakker, F. A. Berends et al., "WW cross-sections and distributions", in Physics at LEP2, CERN 96-01, Vol. 1, p. 79 (1996),
// arXiv:hep-ph/9602351 (saved: physics-lab-sources data/collider/ww/; extract native/data/collider/ww_beenakker1996.extract.txt).
//   Kinematics Eq. (4)-(5), polarisation vectors Eq. (6), dsigma/dOmega Eq. (9), the three lowest-order diagrams (nu_e in the t channel, photon and Z in
//   the s channel) Eqs. (11)-(13): every helicity amplitude is worked out here with explicit Dirac matrices (Dirac representation, the paper's metric
//   and gamma_5, Eq. (2)). The gauge cancellation between the three diagrams is therefore exact (the tests check that the sum falls at high energy
//   while each part alone grows).
//   The finite W width: Eq. (43)-(44), sigma(s) = int ds+ int ds- rho(s+) rho(s-) sigma0(s; s+, s-), rho(s) = (1/pi) M Gamma / |s - M^2 + i M Gamma|^2.
//   sigma0 here is the doubly resonant (CC03) Born cross section of two W bosons of masses sqrt(s+-), with each W's decay width at its own mass
//   (Gamma(m) = Gamma_W m / M_W for massless decay products): sigma0 = sigma_prod(s; s+, s-) (s+ / M_W^2)(s- / M_W^2). The tests check this
//   sigma0's shape in s+ and s- against the paper's analytic functions G^ff and G^33 (Eqs. (47), (48), (50), (51)).
//   Table 2 (the Born cross section at 161, 175, 184, 190, 205 GeV for unpolarised, left- and right-handed electrons) is the tests' reference, with the
//   paper's input values (Sec. 2.1: alpha(0), M_Z = 91.1884 GeV, M_W = 80.26 GeV, s_W from Eq. (10)).
// The app's values: M_W, Gamma_W, M_Z (PDG 2025 Monte Carlo table), G_F (PDG 2025 Table 1.1), s_W^2 = 1 - M_W^2 / M_Z^2 (Eq. (10)), and the
// coupling in the "G_mu scheme" of Sec. 2.3: alpha -> sqrt(2) G_mu M_W^2 s_W^2 / pi ("G_mu-Born", which takes in the leading weak corrections).
// Left out (said in the app): initial-state radiation, the Coulomb correction, the singly resonant and non-resonant four-fermion diagrams (CC11,
// CC20 ...), the Higgs diagram (suppressed by m_e / M_W, Sec. 2.2).
// Decays: W+ -> e+ nu, mu+ nu, tau+ nu, hadrons (PDG 2025 fractions); the quark flavours of W -> hadrons by |V_ij|^2 (PDG 2025 Review 12, Eq. (12.27)).
// The decay angles of both W follow the full CC03 matrix element (production and V-A decays together, massless decay fermions), so the W's
// polarisation is carried into the leptons' and jets' directions.
#pragma once

#include <complex>
#include <cstdint>
#include <vector>

#include "collider/kinematics.h"

namespace collider {

struct WWParams {
    double alpha = 0;      // the coupling e^2 / 4 pi
    double MW = 0, MZ = 0, GW = 0;   // GeV
    double sw2() const { return 1 - MW * MW / (MZ * MZ); }   // Eq. (10)
};
WWParams wwPdg();          // the app's: PDG 2025, G_mu scheme
WWParams wwYellowReport(); // the paper's Sec. 2.1 input (alpha(0) = 1/137.0359895, M_Z = 91.1884, M_W = 80.26): its Table 2
// which diagrams: bit 1 the nu_e t channel, bit 2 the photon, bit 4 the Z (tests: each part alone)
constexpr int kWWAll = 7;
// dsigma/dcos(theta) of the W- from the e- beam (= W+ from e+), GeV^-2, W masses sqrt(sp), sqrt(sm). pol: -1 left-handed electrons, +1 right-handed,
// 0 unpolarised (positrons unpolarised).
double wwDsdc(const WWParams& P, double sqrtS, double c, double sp, double sm, int pol = 0, int parts = kWWAll);
double wwSigmaProd(const WWParams& P, double sqrtS, double sp, double sm, int pol = 0, int parts = kWWAll);   // integrated over the angle, GeV^-2
double wwSigmaOnShell(const WWParams& P, double sqrtS, int pol = 0, int parts = kWWAll);                       // sp = sm = M_W^2
double wwSigma0(const WWParams& P, double sqrtS, double sp, double sm);    // sigma_prod (sp / M_W^2)(sm / M_W^2): Eq. (43)'s sigma0
double wwSigmaCC03(const WWParams& P, double sqrtS, int nodes = 24);       // Eq. (43)-(44), GeV^-2
// the app's (wwPdg, CC03), cached per energy, GeV^-2; 0 below kWWMinSqrtS (the lab's choice: far below 2 M_W the doubly resonant diagrams alone are no
// longer the process, and the rate is under 1e-3 of its value at 161 GeV)
constexpr double kWWMinSqrtS = 140.0, kWWMaxSqrtS = 250.0, kWWStep = 0.25;
constexpr int kWWTableN = 441;                     // (kWWMaxSqrtS - kWWMinSqrtS) / kWWStep + 1
const std::vector<double>& wwTable();              // wwSigmaCC03(wwPdg()) at each node, made once
double wwTableRead(const double* table, double sqrtS);   // linear between nodes; 0 below kWWMinSqrtS, the last interval's line above (the GPU reads the same)
double sigmaWW(double sqrtS);
// Eq. (46) as sigma_prod(s; s+, s-) s+ s- = (sqrt(lambda) / s) (c33 G33 + c3f G3f + cff Gff) (see ww.cpp); the couplings at one energy
struct WWCoeffs { double c33 = 0, c3f = 0, cff = 0; };
WWCoeffs wwCoeffs(const WWParams& P, double sqrtS, int pol = 0);
double wwSigma0Of(const WWCoeffs& C, double sqrtS, double sp, double sm, double MW);   // = wwSigma0 from the three functions
// The paper's kinematic functions, Eqs. (47), (48), (50), (51) (tests)
double wwGff(double s, double sp, double sm);
double wwG33(double s, double sp, double sm);
double wwG3f(double s, double sp, double sm);

// W decays (PDG 2025 Gauge and Higgs Boson Summary Table, W+ decay modes): e nu, mu nu, tau nu, hadrons
constexpr double kWBrE = 0.1071, kWBrMu = 0.1063, kWBrTau = 0.1138, kWBrHad = 0.6741;
// |V_ij|, PDG 2025 Review 12, Eq. (12.27) (the global fit): u d, u s, u b, c d, c s, c b
constexpr double kVud = 0.97435, kVus = 0.22501, kVub = 0.003732, kVcd = 0.22487, kVcs = 0.97349, kVcb = 0.04183;
enum class WMode { ENu, MuNu, TauNu, Hadrons };
const char* wwFinalName(WMode a, WMode b);   // "fully hadronic", "semileptonic", "fully leptonic"

// One generated W+W- event: the primaries in the lab (leptons, neutrinos, hadrons of the two W's); four-momentum (sqrtS, 0, 0, 0) exactly.
struct WWEvent {
    bool ok = false;
    double sp = 0, sm = 0, cosT = 0;   // the W masses squared and the W-'s angle from the e- beam
    WMode mode[2] = {WMode::Hadrons, WMode::Hadrons};   // [0] the W+, [1] the W-
    int quarks[2][2] = {{0, 0}, {0, 0}};   // a hadronic W's quark and antiquark (PDG numbers, e.g. W+: 2, -1)
    P4 fermion[2][2];                  // each W's two massless decay fermions (the matrix element's), lab
    std::vector<int> ids;
    std::vector<P4> ps;
    std::vector<int> fromW;            // 0: from the W+, 1: from the W-
};
WWEvent generateWW(double sqrtS, Rng& r);

}  // namespace collider
