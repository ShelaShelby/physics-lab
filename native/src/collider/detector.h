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
// Model limits (said in the app): no energy loss, multiple scattering or showers. Every calorimeter stops its particles at its inner surface and
// takes their whole energy. The field is uniform everywhere. The geometry is the lab's own choice, sized like a general-purpose detector.
#pragma once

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
enum class End { Decay, Ecal, Hcal, Exit, Looper, Rest };   // (0.107.3 Rest: a stable particle with no momentum stays where it was made)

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
};
struct Deposit { int track = -1; Layer layer = Layer::None; V3 pos; double E = 0; double t = 0; };   // t: lab time it is made (its track's t1), s
struct Hit { int track = -1; V3 pos; bool muon = false; double t = 0; };                           // t: lab time the path reaches it, s

struct Reco {
    double B = 0;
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
Reco reconstruct(const Event& e, double B);
// 0.108.0: the flight. speed(t): beta = p / E (0 with no momentum). flightS: the path length reached at lab time `time`, beta c (time - t0) clamped
// to [0, length]; -1 before t0. flightPath: the drawn part of the path at that time, the stored points before s and then the exact helix point at s
// (tip); false (nothing to draw) before t0. At or after t1 it is the whole stored path.
double speed(const Track& t);
double flightS(const Track& t, double time);
bool flightPath(const Track& t, double B, double time, std::vector<V3>& out, V3& tip);
const char* layerName(Layer l);
const char* endName(End e);

}  // namespace collider
