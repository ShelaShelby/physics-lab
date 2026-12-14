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
//                              alpha(s) and alpha(t)), plus the Z in the s channel (its square and its interference with the s-channel photon). The Z's
//                              interference with the t-channel photon and the Z in the t channel are left out. Within |cos theta| <= kBhabhaCosMax.
//   e+e- -> q qbar             0.118.0: u, d, s, c, b by bornVA with N_c = 3 and the leading QCD factor 1 + alpha_s / pi (PDG 2025 Review 9,
//                              Eqs. (9.7)-(9.9a), alpha_s(M_Z^2) = 0.1180, held fixed: it does not run). u, d, s are massless and made from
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

enum class Channel { MuMu, TauTau, GammaGamma, JpsiEE, JpsiMuMu, UpsEE, UpsMuMu, UpsTauTau, PhiKK, PhiKSKL, Bhabha, QQbar, NuNu, Count };   // (0.118.0: the last three)
enum class Process { Natural, MuMu, TauTau, GammaGamma, PhiKaons, Hadrons, Bhabha, Count };   // (0.118.0: Hadrons, Bhabha)

constexpr double kGammaCosMax = 0.95;          // e+e- -> gamma gamma: the photons are made within this |cos theta| (the lab's choice: away from the beams)
constexpr double kSqrtSMin = 1.0, kSqrtSMax = 250.0;   // the beam-energy control's range, GeV (the lab's choice)

// ---- 0.118.0 ----
constexpr double kBhabhaCosMax = 0.95;         // e+e- -> e+e-: made within this |cos theta| (the lab's choice: a forward detector's edge)
constexpr double kQQMinSqrtS = 2.0;            // u, d, s pairs from here (the lab's choice: below it e+e- -> hadrons goes through rho, omega, phi ...)
constexpr double kAlphaS = 0.1180;             // alpha_s(M_Z^2), PDG 2025 Review 9, Eq. (9.25)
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
    std::uint64_t seed = 0;
    std::vector<GenParticle> parts;
    bool ok = false;
};

Channel pickChannel(Process p, double sqrtS, Rng& r, bool& ok);   // Natural: in proportion to the cross sections; a named process: its channel
Event generate(Channel c, double sqrtS, std::uint64_t seed);
Event generate(Process p, double sqrtS, std::uint64_t seed);
void decayAll(Event& e, Rng& r);               // gives every unstable particle its decay and proper length (generate calls it)
// a single particle with a given lab momentum and all its decays (tests: time dilation, signatures)
Event single(int id, const V3& p, std::uint64_t seed);

}  // namespace collider
