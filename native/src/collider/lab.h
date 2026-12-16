// 0.104.0: the Collider Lab's settings and state (no graphics): what the user chose, the event on screen, its detector picture at the chosen field,
// and the camera's projection. Tested in tests/test_collider.cpp.
// 0.108.0: the 3D view is a pinhole camera (nearer things look larger); end-on stays orthographic, so circles and helix radii keep their shape.
// Collide plays the event's flight on the lab clock (detector.h t0, t1); Reduce motion shows it whole at once.
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "collider/detector.h"
#include "collider/ee_sim.h"

namespace collider {

constexpr int kLabIndex = 4;                    // the fifth lab (app/prefs.h kLabCount)
constexpr double kBMax = 4.0;                    // the field control's range, T (the lab's choice; the largest detector solenoids are about 4 T)
constexpr double kZoomMin = 1.0, kZoomMax = 2000.0;   // 2000 x: a tau's flight of a tenth of a millimetre is visible

enum class View { Split, XY, RZ, Space };
struct Camera { double x=0, y=0, zoom=1; }; // pan in metres in the projected plane
struct Settings {
    View view = View::Split;
    Camera xy, rz, space;
    double sqrtS = 91.1880;                      // the collision energy, GeV (default: the Z's mass, PDG 2025 mc.23)
    double B = 2.0;                              // the magnetic field along the beam, T
    Process process = Process::Natural;
    bool tracker = true, ecal = true, hcal = true, muon = true;   // which layers are drawn
    bool showNeutrinos = false;                  // 0.105.0: invisible neutrino paths (teaching aid; default off)
    bool showMet = true;                         // 0.105.0: missing transverse momentum arrow (default on)
    int radiator = 0;                            // 0.106.0: the RICH radiator, an index into cherenkov.h radiators() (0: C5F12 gas)
    bool endOn = false;                          // legacy single-view projection and settings
    double yaw = 0.94, pitch = 0.40, zoom = 1.0; // perspective orientation and magnification
    std::uint64_t seed = 1;                      // the event on screen
    bool realistic = true;                       // 0.118.0: the detector's material (detector.h DetectorModel::Realistic); false: the ideal detector
};
Settings settingsDefaults();
void saveSettings(const Settings& s, std::map<std::string, std::string>& out);
Settings loadSettings(const std::map<std::string, std::string>& in);   // unknown or bad values: the default
void clampSettings(Settings& s);

// The beam-energy presets: name, sqrt(s). The resonances' masses are PDG 2025's (mc.443, mc.553, mc.23); 240 GeV is the lab's high-energy choice.
struct EnergyPreset { const char* key; const char* name; double sqrtS; };
const EnergyPreset* energyPresets(int& n);
void setProcess(Settings& s, Process p);         // the phi showcase also sets sqrt(s) to the phi's mass

// The event on screen and its detector picture. The event depends on (process, sqrt s, seed) only; the picture on B as well, so a changed field
// re-curves the same event at once.
struct State {
    Event event;
    Reco reco;
    Process madeProcess = Process::Count;
    double madeSqrtS = -1, madeB = -1;
    int madeModel = -1;                          // 0.118.0: the detector model of reco
    std::uint64_t madeSeed = 0;
    int selTrack = -1;                           // track and deposit selections are exclusive
    int selDeposit = -1;
    bool flying = false;                         // 0.108.0: the flight is playing
    double flightWall = 0;                       // its wall-clock seconds so far
    double scrubT = -1;                          // a lab time picked by hand (s, >= 0), else -1: the whole event
};
void collide(Settings& s, State& st);            // a new event: the next seed (0.108.0: and its flight starts)
bool refresh(const Settings& s, State& st);      // brings the state up to the settings; true if anything changed

// 0.108.0: the flight. The bunches come in for kFlightInWall s of wall time, then the lab clock runs from 0 to the event's end in kFlightOutWall s,
// the same rate for every particle (so their true speeds compare). Before t = 0 the clock runs at the same rate backwards: the bunches, at
// about c, are drawn at z = -/+ c |t| (only their place is meant; their shape is a sketch).
constexpr double kFlightInWall = 0.35, kFlightOutWall = 1.2;
double flightEnd(const Reco& r, bool showNeutrinos);   // the lab time the flight runs to, s (tEnd, or a shown neutrino's later end)
void startFlight(State& st);                     // (nothing to play: the whole event at once)
void replay(State& st);                          // the bottom bar's Replay
void endFlight(State& st);                       // the whole event at once (Reduce motion)
void flightTick(State& st, double dt, bool reduceMotion, bool showNeutrinos = false);
double shownTime(const State& st, bool showNeutrinos = false);   // the lab time drawn, s: < 0 while the bunches come in; +infinity: the whole event

// the camera: world (m, z along the beam) to screen (pixels from the picture's top left), and the depth (larger: nearer)
// 0.108.0: the 3D view is a pinhole at camDist from the collision point. The zoom narrows the field of view (the eye does not move), so every point of
// the detector (all within kSceneR of the collision point) stays at least camDist - kSceneR = 2/3 camDist in front of the eye at every zoom and angle.
// A point farther out is held at kNearFrac camDist in front of the eye: it is never turned over and never divides by zero.
constexpr double kSceneR = 8.902247;             // just over hypot(kMuonOut.r, kMuonOut.h) = 8.90224690... m: the whole detector lies within it
constexpr double kCamDist = 3 * kSceneR;         // the eye's distance (the lab's choice: a point at the near edge looks 1.5 x larger than at the middle)
constexpr double kNearFrac = 0.05;
struct Projection {
    double cx = 0, cy = 0, scale = 1;            // pixels per metre at the collision point's depth
    double ca = 1, sa = 0, cp = 1, sp = 0;       // cos and sin of yaw and pitch (end-on: 1, 0, 1, 0)
    bool endOn = false;
    bool side = false;
    double camDist = 0;                          // 0.108.0: the eye's distance, m (0: orthographic, the end-on view)
    void toScreen(const V3& w, double& x, double& y, double& depth) const;
    double scaleAt(double depth) const;          // pixels per metre across the view at this depth
    V3 viewDir() const;                          // the direction the camera looks (world), towards the scene
    V3 toEye(const V3& w) const;                 // 0.108.0: the direction from w to the eye (unit; -viewDir end-on)
};
Projection projection(const Settings& s, double w, double h, double cx, double cy);
struct Pane {
    View view=View::XY;
    double x=0,y=0,w=0,h=0;
    Projection camera(const Settings&) const;
    void zoomAt(Settings&, double px,double py,double factor) const;
    void pan(Settings&,double dx,double dy) const;
};
struct Layout {
    Pane p[3];
    int count=1;
    int at(double x,double y) const;
};
Layout layout(const Settings&,double x,double y,double w,double h);
void resetView(Settings&,View);
double signedRadius(const V3&);
bool splitSeam(V3 a,V3 b,V3& from,V3& to);
struct Pick { int track=-1, deposit=-1; };
Pick pickVisible(const State&,const Settings&,const Projection&,double x,double y,double tol);
// the track or deposit under a screen point (within tol pixels); -1 if none
int pickTrack(const Reco& r, const Projection& P, double x, double y, double tol);
int pickDeposit(const Reco& r, const Projection& P, double x, double y, double tol);   // 0.108.0: on its 3D tower

// 0.108.0: a deposit's 3D tower: a square prism from the struck surface outward (base to tip), its side 2 half (m). Its height grows with the energy
// (log scale up to half the collision energy, from 12 % to the whole of the layer's depth). u, v: the base's two edges' directions (unit).
// The towers' size and the log scale are the lab's drawing choices, not a measured shower.
constexpr double kTowerHalfEcal = 0.05, kTowerHalfHcal = 0.08;
struct Tower { V3 base, tip, u, v; double half = 0; };
Tower depositTower(const Reco& r, int i);

}  // namespace collider
