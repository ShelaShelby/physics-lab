// 0.104.0: the Collider Lab's detector. It follows the particles of one generated event (ee_sim.h) through a fixed set of concentric
// cylinders in a uniform magnetic field along the beam (z). No graphics: unit-tested in tests/test_collider.cpp.
//
// Physics (exact for the model):
//   A charged particle moves on a helix about z. Radius R = p_T / (0.299792458 |q| B) (m, GeV, T; PDG 2025 Review 49 / the SI value of c).
//   A positive charge in B > 0 turns clockwise seen from +z. Its |p| and p_z stay fixed. A neutral particle moves on a straight line.
//   An unstable particle decays after a lab path of beta gamma x its proper decay length (ee_sim.h). Its daughters' rest-frame momenta are
//   boosted with the parent's four-momentum at the decay point, so every vertex conserves four-momentum.
// 0.108.0: the clock. Every track carries its lab times: t0 when it starts (0 for the collision's own particles, its parent's decay time for a
//   daughter) and t1 = t0 + length / (beta c) when it ends, with beta = p / E (fixed: the field does no work). Hits and deposits carry the time the
//   path reaches them. The beams' bunches before t = 0 are drawn only as a sketch (collider_view.cpp); from t = 0 on every time is exact for the model.
// Model limits of the ideal detector (DetectorModel::Ideal, the 0.104.0 model, kept for the tests and as a choice in the app): no energy loss,
// multiple scattering or showers. Every calorimeter stops its particles at its inner surface and takes their whole energy. The field is uniform.
// 0.118.0: the realistic detector (DetectorModel::Realistic, the app's default). Materials from the PDG 2025 Atomic and Nuclear Properties pages
// (data/collider/pdg2025_anp_*.extract.txt): a beryllium beam pipe, silicon layers, a PbWO4 ECAL, an iron HCAL (a sampling HCAL drawn as solid iron:
// the lab's choice) and an iron return yoke in the muon region. The particle is stepped (2 cm at most) and in each step:
//   - the field: B inside the coil (r < kSolenoidR, |z| < kSolenoidH); in the yoke's barrel (kMuonIn.r < r < kMuonOut.r) the returned flux,
//     B_yoke = -B kSolenoidR^2 / (kMuonOut.r^2 - kMuonIn.r^2) (all the coil's flux returns through the yoke; the end caps' field is left out);
//     no field elsewhere. A muon's track bends back the other way in the yoke.
//   - charged particles lose the mean energy of the Bethe equation (PDG 2025 Review 34, Eq. (34.5) with W_max (34.4) and the density effect's
//     high-energy form (34.6), taken as 0 where it is negative); electrons and positrons the material's minimum ionisation instead (the Bethe equation
//     is for heavy particles). Losses are mean values (no Landau fluctuations).
//   - multiple scattering: a Gaussian turn of rms theta_0 (Highland, Eq. (34.16)) in each of two planes, per step or per thin layer.
//   - in the thin layers (pipe, silicon): an electron radiates photons (Eq. (34.29), complete screening, the number with y > kBremsYMin from (34.30));
//     a photon converts with probability 1 - exp(-7/9 x / X0) (Eq. (34.32)), the pair sharing its energy by (34.31) along its direction (the nucleus
//     takes the recoil).
//   - electrons and photons shower where they enter thick material: the longitudinal Gamma profile (34.35) with b = 0.5, t_max = ln(E/E_c) + C_j (34.36),
//     the start material's X_0 and E_c; each slice of depth is placed about the axis, 90 % of them within the Moliere radius (34.37).
//   - hadrons interact after an exponential number of interaction lengths lambda_I. From there the lab's sketch of a hadron shower: energy deposited as
//     exp(-lambda) along the axis (no published profile saved: a source is needed for a better one). Energy past the HCAL leaks.
//   - unstable particles decay when their proper path is used up (the momentum changes as they lose energy).
// Thin layers: the pipe 0.8 mm of beryllium, each silicon layer 300 um (the lab's choices, of the order of real trackers).
#pragma once

#include <cstdint>
#include <vector>

#include "collider/ee_sim.h"
#include "collider/kinematics.h"

namespace collider {

// Each part is a closed cylinder: radius r and half-length h about the collision point (m).
struct Cyl { double r, h; };
constexpr double kPipeR = 0.03;                                         // the beam pipe (drawn only)
constexpr Cyl kTracker{1.10, 2.70};
constexpr Cyl kEcalIn{1.25, 3.00}, kEcalOut{1.55, 3.30};
constexpr Cyl kHcalIn{1.60, 3.40}, kHcalOut{2.90, 4.60};
constexpr Cyl kMuonIn{3.20, 5.00}, kMuonOut{5.50, 7.00};                // the outside of the detector: the muons' and neutrinos' exit
constexpr int kSiliconLayers = 7;
constexpr double kSiliconR[kSiliconLayers] = {0.04, 0.07, 0.11, 0.25, 0.50, 0.75, 1.00};
constexpr int kMuonStations = 3;
constexpr Cyl kMuonStation[kMuonStations] = {{3.6, 5.35}, {4.4, 6.04}, {5.2, 6.74}};
constexpr double kMaxTurns = 3;                                        // a track that never leaves the tracker is drawn for this many turns

enum class Layer { None, Ecal, Hcal, Muon };
// (0.107.3 Rest: a stable particle with no momentum stays where it was made; 0.118.0 Convert: a photon made an e+ e- pair in a thin layer;
// Stopped: it lost all its kinetic energy in the material)
enum class End { Decay, Ecal, Hcal, Exit, Looper, Rest, Convert, Stopped };

// 0.118.0: the realistic detector
enum class DetectorModel { Ideal, Realistic };
struct DetectorOptions { DetectorModel model = DetectorModel::Ideal; std::uint64_t seed = 1; };
constexpr double kSolenoidR = 3.0, kSolenoidH = 4.8;                    // the coil: between the HCAL and the muon region (the lab's choice)
constexpr double kPipeThick = 0.0008, kSiliconThick = 0.0003;           // m (the lab's choices)
constexpr double kBremsYMin = 0.01;                                     // the smallest photon energy fraction made (the lab's cut)
constexpr double kStopKinetic = 0.001;                                  // GeV: below this kinetic energy a particle stops
// a material (PDG 2025 Atomic and Nuclear Properties): density g/cm^3, <Z/A>, I eV, X_0 cm, lambda_I cm, E_c MeV (e-), R_M cm, plasma energy eV,
// minimum ionisation MeV/cm
struct Material { const char* name; double density, ZA, I, X0, lambdaI, Ec, RM, plasma, mip; };
const Material& materialBe();
const Material& materialSi();
const Material& materialPbWO4();
const Material& materialFe();
const Material* materialAt(const V3& x, Layer* layer = nullptr);       // the thick material at x (ECAL, HCAL, yoke), nullptr in the open
double yokeField(double B);                                              // T
double fieldAt(const V3& x, double B, DetectorModel m);                  // B_z at x, T
double betheDedx(const Material& m, double betaGamma, double M, int z);  // mean -dE/dx, MeV/cm (Eq. (34.5), (34.4), (34.6))
double highlandTheta0(double p, double beta, double xOverX0, int z);    // rad (p in GeV)
double bremsCount(double xOverX0, double yMin);                          // mean number of photons with k / E in [yMin, 1] (Eq. (34.30))
double conversionProb(double xOverX0);                                   // 1 - exp(-7/9 x / X0)
double emShowerA(double E, double Ec, bool photon);                      // the Gamma profile's a (b = 0.5): a = 1 + b t_max, at least 1
double gammaP(double a, double x);                                       // the regularised lower incomplete gamma function P(a, x)

struct Track {
    int gen = -1;                    // the index in Event::parts
    int id = 0;
    int parentTrack = -1;
    int charge = 0;
    V3 start, end;                   // m
    P4 p0, p1;                       // four-momentum at the start and at the end (lab)
    double radius = 0;               // helix radius, m (0: a straight line)
    int turn = 0;                    // +1: anticlockwise seen from +z, -1: clockwise, 0: straight
    double length = 0;               // the lab path length drawn, m
    double decayLength = 0;          // beta gamma x proper length: the lab path to its decay (0: stable)
    End end_ = End::Exit;
    bool visible = false;            // a final particle the detector sees (not a neutrino)
    bool final_ = false;             // it does not decay inside the detector
    std::vector<V3> pts;             // the path, for drawing
    std::vector<double> ptS;         // 0.108.0: the path length at each point of pts, m
    double t0 = 0, t1 = 0;           // 0.108.0: lab time at the start and at the end, s
    std::vector<double> ptT;         // 0.118.0: the realistic detector: the lab time at each point (its speed changes), s; empty: constant speed
    bool stepped = false;            // 0.118.0: its path is a chain of steps (not one helix from its start)
    bool material = false;           // 0.118.0: made in the material (a bremsstrahlung photon, a conversion's electron): not in the event
    double eDep = 0;                 // 0.118.0: the energy it left in the calorimeters (its deposits), GeV
    double eLost = 0;                // 0.118.0: the energy it gave the material and nothing records (pipe, silicon, yoke, leakage), GeV
};
// t: lab time it is made (its track's t1), s. 0.118.0: a slice of a shower or of a track's ionisation: dir and len its extent (len 0: a point)
struct Deposit { int track = -1; Layer layer = Layer::None; V3 pos; double E = 0; double t = 0; V3 dir; double len = 0; };
struct Hit { int track = -1; V3 pos; bool muon = false; double t = 0; };                           // t: lab time the path reaches it, s

struct Reco {
    double B = 0;
    DetectorModel model = DetectorModel::Ideal;   // 0.118.0
    std::vector<Track> tracks;
    std::vector<Deposit> deposits;
    std::vector<Hit> hits;
    P4 visible;                      // the sum of the visible final particles' four-momenta where they were made
    P4 invisible;                    // the same for the neutrinos
    double visibleE = 0;             // calorimeter energy plus the muons' energy, GeV
    double metX = 0, metY = 0, met = 0;   // missing transverse momentum, GeV: minus the visible p_T sum, the magnet's impulse on decaying charged parents taken out (0.107.2)
    double pairMass = 0;             // invariant mass of the two most energetic visible final particles, GeV
    int pairA = -1, pairB = -1;      // their tracks
    double sqrtS = 0;                // 0.108.0: the event's collision energy, GeV (the towers' height scale)
    double tEnd = 0;                 // 0.108.0: the latest end time of a drawn track (neutrinos aside) or a deposit, s
};

// the helix (or line) of a particle: position and momentum after a lab path s
void helixAt(const V3& x0, const P4& p, int charge, double B, double s, V3& x, P4& ps);
double helixRadius(double pt, int charge, double B);                  // m (0 for a neutral particle or B = 0)
Reco reconstruct(const Event& e, double B);                              // the ideal detector
Reco reconstruct(const Event& e, double B, const DetectorOptions& o);    // 0.118.0
// 0.108.0: the flight. speed(t): beta = p / E (0 with no momentum). flightS: the path length reached at lab time `time`, beta c (time - t0) clamped
// to [0, length]; -1 before t0. flightPath: the drawn part of the path at that time, the stored points before s and then the exact helix point at s
// (tip); false (nothing to draw) before t0. At or after t1 it is the whole stored path.
double speed(const Track& t);
double flightS(const Track& t, double time);
bool flightPath(const Track& t, double B, double time, std::vector<V3>& out, V3& tip);
const char* layerName(Layer l);
const char* endName(End e);

}  // namespace collider
