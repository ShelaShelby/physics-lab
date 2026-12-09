// 0.104.0: the Collider Lab's electron-positron collisions at lowest order. No graphics: unit-tested in tests/test_collider.cpp.
//
// Channels (s-channel annihilation only; e+ e- -> e+ e- (Bhabha, t-channel), W pairs and hadrons are not made):
//   e+e- -> mu+mu-, tau+tau-   photon + Z at lowest order (Born). The Z propagator 1 / (s - M^2 + i sqrt(s) Gamma) with the measured M and Gamma
//                              (PDG (51.25)'s (s - M^2)^2 + s Gamma^2); couplings from G_F and the effective angle sin^2 theta_eff (PDG
//                              Review 51, Eq. (51.25) and the couplings under it), the photon's with alpha(0). The photon part keeps the fermion's
//                              mass exactly (Eq. (51.2)); the Z parts use massless fermions times beta (they matter only far above the tau threshold).
//   e+e- -> gamma gamma        QED (Eq. (51.8)), the photons within |cos theta| < kGammaCosMax.
//   e+e- -> J/psi, Upsilon(1S), phi(1020) -> X   Eq. (51.1) (J = 1, two spin-1/2 beams) with the relativistic Breit-Wigner
//                              [(E - E0)^2 + Gamma^2/4] -> [(s - M^2)^2 + M^2 Gamma^2] / 4M^2, B_in = B(R -> e+ e-), B_out the decay's fraction.
//                              Lepton pairs go as Eq. (51.2)'s vector shape, kaon pairs as sin^2 theta (Y_1^1, PDG Review 45).
// Every unstable particle decays by its table modes (pdg.cpp); its proper decay length is c tau (-ln u), so in the lab it flies
// beta gamma c tau (-ln u) along its path.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "collider/kinematics.h"

namespace collider {

enum class Channel { MuMu, TauTau, GammaGamma, JpsiEE, JpsiMuMu, UpsEE, UpsMuMu, UpsTauTau, PhiKK, PhiKSKL, Count };
enum class Process { Natural, MuMu, TauTau, GammaGamma, PhiKaons, Count };

constexpr double kGammaCosMax = 0.95;          // e+e- -> gamma gamma: the photons are made within this |cos theta| (the lab's choice: away from the beams)
constexpr double kSqrtSMin = 1.0, kSqrtSMax = 250.0;   // the beam-energy control's range, GeV (the lab's choice)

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
// 0.107.1: the narrow resonances are added to the photon and Z continuum incoherently: their interference is left out. Whatever the phases, the omitted
// term of channel `res` with the continuum channel `cont` (the same final state) is at most 2 sqrt(sigma_cont sigma_res) (Cauchy-Schwarz). GeV^-2.
double interferenceBound(Channel cont, Channel res, double sqrtS);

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
