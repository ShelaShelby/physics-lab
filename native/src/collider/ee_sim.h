// 0.104.0: the Collider Lab's electron-positron collisions at lowest order. No graphics: unit-tested in tests/test_collider.cpp.
//
// Channels:
//   e+e- -> mu+mu-, tau+tau-   photon + Z at lowest order (Born). The Z propagator 1 / (s - M^2 + i sqrt(s) Gamma) with the measured M and Gamma
//                              (PDG (51.25)'s (s - M^2)^2 + s Gamma^2); couplings from G_F and the effective angle sin^2 theta_eff (PDG
//                              Review 51, Eq. (51.25) and the couplings under it).
//                              0.118.0: the fermion's mass is kept in every term (bornVA): the vector current goes as beta (3 - beta^2) / 2
//                              (Actis et al. 2010, Eq. (25); PDG (51.2)) and the axial current as beta^3. The photon's coupling runs:
//                              alpha(s) = alpha(0) / (1 - Delta alpha_lep(s) - Delta alpha_had(s)) (PDG 2025 Review 10, Eq. (10.20); alphaQED).
//                              mu+mu- (0.118.0): the J/psi and the Upsilon(1S) are added to the photon's amplitude coherently, as the narrow
//                              resonance's part of the photon's self-energy (Actis et al. 2010, Eqs. (21), (22), (24)): below the peak the sum dips
//                              under the continuum, above it the sum is larger. Their separate J/psi -> mu mu and Upsilon -> mu mu channels are then
//                              left out of the Natural mix (they are inside MuMu).
//   e+e- -> gamma gamma        QED (Eq. (51.8)), the photons within |cos theta| < kGammaCosMax (real photons: alpha(0)).
//   e+e- -> e+e- (Bhabha)      0.118.0: the photon in the s and t channels with their interference (Actis et al. 2010, Eq. (61), its self-energies as
//                              alpha(s) and alpha(t)), plus the Z in the s channel. 0.129.0: every tree-level term: the massless helicity sum
//                              (ee_sim.cpp bhabhaFullDsdc) with the photon (alpha(q^2)) and the Z (PDG (51.25)'s couplings) in each channel. New against
//                              0.118.0: the Z in the t channel, and the s-channel Z's interference with the t-channel photon. The photon alone gives
//                              Actis (61), the s channel alone gives bornVA (tested). Within |cos theta| <= kBhabhaCosMax.
//   e+e- -> q qbar             0.118.0: u, d, s, c, b by bornVA with N_c = 3 and a QCD factor (PDG 2025 Review 9, Eqs. (9.7)-(9.9a)).
//                              0.129.0: alpha_s runs (alphaS below) and the factor takes the alpha_s^2 term (qcdFactor). u, d, s are massless and made from
//                              kQQMinSqrtS; c and b take the masses of the lightest open-flavour mesons (D0, B+), so they start at 2 m(D0) and
//                              2 m(B+) (the lab's choice). The quarks become hadrons by the lab's own simple fragmentation (fragment), which keeps
//                              four-momentum and charge exactly: no parton shower, no tuning to data.
//   e+e- -> nu nubar           0.118.0: the Z alone, three neutrino kinds. Nothing in the detector sees these events.
//   e+e- -> J/psi, Upsilon(1S), phi(1020) -> X   Eq. (51.1) (J = 1, two spin-1/2 beams) with the relativistic Breit-Wigner
//                              [(E - E0)^2 + Gamma^2/4] -> [(s - M^2)^2 + M^2 Gamma^2] / 4M^2, B_in = B(R -> e+ e-), B_out the decay's fraction.
//                              0.118.0: the phi's kaon widths grow from 0 at threshold as p_K^3 (P wave): Gamma_KK(s) = Gamma B_KK (p_K(s) / p_K(M))^3,
//                              the rest of its width held fixed (phiWidth).
//                              Lepton pairs go as Eq. (51.2)'s vector shape, kaon pairs as sin^2 theta (Y_1^1, PDG Review 45).
// Every unstable particle decays by its table modes (pdg.cpp); its proper decay length is c tau (-ln u), so in the lab it flies
// beta gamma c tau (-ln u) along its path. 0.118.0: tau -> pi pi0 nu by the rho(770)'s Breit-Wigner in m(pi pi0) on the flat Dalitz plot (rhoShape).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "collider/kinematics.h"

namespace collider {

enum class Channel { MuMu, TauTau, GammaGamma, JpsiEE, JpsiMuMu, UpsEE, UpsMuMu, UpsTauTau, PhiKK, PhiKSKL, Bhabha, QQbar, NuNu, WW, Count };   // (0.118.0: Bhabha .. NuNu; 0.129.0: WW, collider/ww.h)
enum class Process { Natural, MuMu, TauTau, GammaGamma, PhiKaons, Hadrons, Bhabha, WW, Count };   // (0.118.0: Hadrons, Bhabha; 0.129.0: WW)

constexpr double kGammaCosMax = 0.95;          // e+e- -> gamma gamma: the photons are made within this |cos theta| (the lab's choice: away from the beams)
constexpr double kSqrtSMin = 1.0, kSqrtSMax = 250.0;   // the beam-energy control's range, GeV (the lab's choice)

// ---- 0.118.0 ----
constexpr double kBhabhaCosMax = 0.95;         // e+e- -> e+e-: made within this |cos theta| (the lab's choice: a forward detector's edge)
constexpr double kQQMinSqrtS = 2.0;            // u, d, s pairs from here (the lab's choice: below it e+e- -> hadrons goes through rho, omega, phi ...)
constexpr double kAlphaS = 0.1180;             // alpha_s(M_Z^2), PDG 2025 Review 9, Eq. (9.25)
// ---- 0.129.0: the running of alpha_s (PDG 2025 Review 9) ----
// The renormalisation group equation (9.3), mu^2 d alpha_s / d mu^2 = -(b0 alpha_s^2 + b1 alpha_s^3 + b2 alpha_s^4), MS-bar, with the coefficients written
// under it: b0 = (33 - 2 n_f) / (12 pi), b1 = (153 - 19 n_f) / (24 pi^2), b2 = (2857 - 5033 n_f / 9 + 325 n_f^2 / 27) / (128 pi^3) (three loops: b3 and
// b4 are only cited there). Solved numerically (fourth-order Runge-Kutta in ln mu^2) from alpha_s(M_Z^2) = kAlphaS with n_f = 5, and n_f = 4 below the
// b quark's MS-bar mass m_b(m_b) = 4.183 GeV (PDG 2025 masses for Monte Carlo programs, the b line, data/collider/pdg2025_mass_width.extract.txt mc.5; the same as the PDG 2024 quark summary table), matched there by Eq. (9.4)
// at mu = m_h: c10 = 0, the log terms vanish, c20 = -11 / (72 pi^2) for the MS-bar mass: alpha^(5) = alpha^(4) (1 + c20 alpha^(4)^2).
constexpr double kMbMSbar = 4.183;
double alphaS(double q2);                      // alpha_s(mu^2 = q2), q2 in GeV^2 (from 1 GeV^2 up; below that: its value at 1 GeV^2)
int activeFlavours(double q2);                 // 5 above m_b^2, else 4 (the lab's range starts at 2 GeV, above the c quark)
// R's QCD factor, Eqs. (9.7)-(9.9a): 1 + alpha_s(s) / pi + c2 (alpha_s(s) / pi)^2, c2 = 1.9857 - 0.1152 n_f (the photon's R; the lab uses it for
// every quark pair, the Z's included: the terms the review sends to Refs. [31-33] are left out)
double qcdFactor(double sqrtS);
constexpr double kDeltaAlphaHadMZ = 0.02760;   // Delta alpha_had^(5)(M_Z^2), PDG 2025 Review 10 (the value of its fit)
// the running of alpha. deltaAlphaLoop: one fermion loop of mass m and unit charge at q^2 (GeV^2, > 0 timelike, < 0 spacelike), the real part, on
// shell (alpha(0) / 3 pi) F(q^2, m) with F = -8/3 + beta^2 + (beta/2)(3 - beta^2) ln|(1 + beta)/(1 - beta)|, beta^2 = 1 - 4 m^2 / q^2 (below the threshold
// beta = i b: -8/3 - b^2 + b (3 + b^2) atan(1 / b)). It is the dispersion integral of R_f (Actis et al. 2010, Eqs. (21), (22), (25)); the tests check
// that integral. Leptons: e, mu, tau, one loop (three loops give 0.031497686 at M_Z^2: Actis Sec. 1; one loop 0.03142).
// Hadrons: the measured Delta alpha_had(M_Z^2) and the quark loops' change from M_Z^2 (N_c Q^2 (1 + alpha_s / pi), the quark masses as above) down
// to |q^2| = kQQMinSqrtS^2; below that a straight line in q^2 to 0 at q^2 = 0 (the lab's choice: the real low-energy part comes from the measured
// rho, omega, phi ... cross sections, which the lab does not hold).
double deltaAlphaLoop(double q2, double m);
double deltaAlphaLep(double q2);
double deltaAlphaHad(double q2);
double alphaQED(double q2);                    // alpha(0) / (1 - Delta alpha_lep - Delta alpha_had)
// e+e- -> f fbar through the photon (alpha(s)) and the Z with the fermion's mass in every term: dsigma/dcos. Nc the colour factor (times the QCD factor
// for quarks), vmd: the J/psi and Upsilon(1S) in the photon's amplitude (mu pairs).
double bornVA(double sqrtS, double c, double mf, double Qf, double T3f, double Nc, bool photon, bool z, bool vmd = false);
double sigmaVA(double sqrtS, double mf, double Qf, double T3f, double Nc, bool photon, bool z, bool vmd = false);
// the quarks: 1 d, 2 u, 3 s, 4 c, 5 b
constexpr int kQuarkKinds = 5;
double quarkCharge(int q);
double quarkMass(int q);                       // 0 for u, d, s; m(D0) for c, m(B+) for b (see above)
double sigmaQuark(int q, double sqrtS);        // e+e- -> q qbar with N_c and 1 + alpha_s / pi, GeV^-2
double bhabhaDsdc(double sqrtS, double c);     // dsigma/dcos of the electron, GeV^-2 (0 outside kBhabhaCosMax)
double bhabhaQedDsdc(double sqrtS, double c, double alphaS, double alphaT);   // Actis (61) at z1 = z2 = 1 with the given couplings (tests)
// 0.129.0: the photon and the Z in both channels. parts (tests): 1 the photon in s, 2 the Z in s, 4 the photon in t, 8 the Z in t
constexpr int kBhabhaAll = 15;
double bhabhaFullDsdc(double sqrtS, double c, int parts = kBhabhaAll);
// the accept-reject bound of dsigma/dcos (1 - c)^2 over the Bhabha range (ee_sim.cpp); the GPU's burst is given the same number (ColliderJob::bhabhaMax)
double bhabhaBound(double sqrtS);
// the phi(1020): its K+ K- (charged) or K0S K0L width at s, and its total width at s (GeV)
double phiWidthKK(double s, bool charged);
double phiWidth(double s);
// the rho(770)+'s shape in m^2 = s of pi+ pi0: M^4 / ((s - M^2)^2 + M^2 Gamma(s)^2), Gamma(s) = Gamma (p(s) / p(M))^3 (P wave), its largest value
double rhoShape(double s);
double rhoShapeMax();
// the lab's fragmentation of a quark pair (flavour q along +axis, its antiquark along -axis) into mesons at the energy sqrtS: see ee_sim.cpp. false if
// it found no set of hadrons lighter than sqrtS in kFragTries tries. Exactly four-momentum (sqrtS, 0, 0, 0) and charge 0.
constexpr int kFragMax = 40, kFragTries = 64;
constexpr double kFragA = 1.0, kFragPt = 0.35, kFragStop = 1.0, kFragStrange = 0.3;   // f(z) = (1 + a)(1 - z)^a, sigma(p_T) per axis GeV, stop below
                                                                                   // GeV, s-quark weight against u and d (the lab's choices, not tuned)
bool fragment(int q, double sqrtS, const V3& axis, Rng& r, std::vector<int>& ids, std::vector<P4>& ps);
// 0.129.0: the same for a quark q along +axis and an antiquark of another flavour qb along -axis (a W's q qbar'): charge Q(q) - Q(qb) exactly.
// fragment(q, ...) is fragmentPair(q, q, ...), the same random numbers.
bool fragmentPair(int q, int qb, double sqrtS, const V3& axis, Rng& r, std::vector<int>& ids, std::vector<P4>& ps);
bool inNaturalMix(Channel c);                  // false for J/psi -> mu mu and Upsilon -> mu mu (inside MuMu since 0.118.0)

const char* channelName(Channel c);            // "e⁺e⁻ → μ⁺μ⁻"
const char* processName(Process p);
int channelResonance(Channel c);               // the resonance's PDG number, or 0 (continuum)

// cross sections (natural units, GeV^-2; times kGeV2mb for mbarn)
double bwShape(double s, double M, double G);  // M^2 G^2 / ((s - M^2)^2 + M^2 G^2): 1 at s = M^2
double dsigmaDcos(Channel c, double sqrtS, double cosTheta);   // dsigma / dcos(theta), theta the angle of the fermion (photon 1) from the e- beam
double sigma(Channel c, double sqrtS);         // integrated over the angles the channel is made in
double sigmaBorn(double sqrtS, double mf, double Qf, double T3f, bool photon, bool z);   // e+e- -> f fbar over all angles, either part alone (tests)
// 0.107.1: a resonance's channel more than kFarOffPeak of the resonance's mass from its peak. There the fixed-width Breit-Wigner tail is a formula, not
// physics (the real width changes with energy, other states and the continuum take over), so the app does not list it. The lab's choice. Continuum: false.
constexpr double kFarOffPeak = 0.10;
bool farOffPeak(Channel c, double sqrtS);
// 0.126.0: every channel's sigma at one energy, made again only when the energy changes. The Controls panel asked for all 13 every frame
// (255 Hz). Bhabha's alone is a 20-point Gauss-Legendre integral with alphaQED at each point: a quarter of a CPU thread at idle.
class SigmaCache {
public:
    static constexpr int kN = static_cast<int>(Channel::Count);
    const std::array<double, kN>& at(double sqrtS);   // sigma(c, sqrtS) for every channel, the same bits
    double total(double sqrtS);                       // their sum, in channel order
    long made() const { return made_; }               // the times the table was made (the tests)
private:
    bool have_ = false;
    double sqrtS_ = 0, total_ = 0;
    long made_ = 0;
    std::array<double, kN> v_{};
};

// One generated event. Its particles' momenta do not depend on the magnetic field: a primary's is its lab momentum at the collision point; a
// daughter's is its momentum in its parent's rest frame (lab axes), boosted into the lab at the parent's decay point by detector.h, so a changed
// field re-curves the same event.
struct GenParticle {
    int id = 0;
    int parent = -1;
    int kids[3] = {-1, -1, -1};
    int nKids = 0;
    P4 p;                                      // see above
    double properLength = 0;                   // c tau (-ln u), m (0: stable)
};
struct Event {
    double sqrtS = 0;
    Channel channel = Channel::MuMu;
    int quark = 0;                             // 0.118.0: QQbar: the quark (1 d ... 5 b)
    int wMode[2] = {-1, -1};                   // 0.129.0: WW: each W's decay (collider/ww.h WMode: 0 e nu, 1 mu nu, 2 tau nu, 3 hadrons), [0] the W+
    int wQuarks[2][2] = {{0, 0}, {0, 0}};      // 0.129.0: a hadronic W's quark and antiquark (PDG numbers)
    double wMass[2] = {0, 0};                  // 0.129.0: the two W masses, GeV
    std::uint64_t seed = 0;
    std::vector<GenParticle> parts;
    bool ok = false;
};

// Natural: in proportion to the cross sections; a named process: its channel. 0.129.0: withWW false leaves e+e- -> W+W- out (Discovery's pair-mass
// histogram: a four-fermion event has no single pair to show; Process::WW then gives no event).
Channel pickChannel(Process p, double sqrtS, Rng& r, bool& ok, bool withWW = true);
Event generate(Channel c, double sqrtS, std::uint64_t seed);
Event generate(Process p, double sqrtS, std::uint64_t seed, bool withWW = true);
void decayAll(Event& e, Rng& r);               // gives every unstable particle its decay and proper length (generate calls it)
// a single particle with a given lab momentum and all its decays (tests: time dilation, signatures)
Event single(int id, const V3& p, std::uint64_t seed);

}  // namespace collider
