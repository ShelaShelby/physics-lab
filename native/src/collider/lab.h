// 0.104.0: the Collider Lab's settings and state (no graphics): what the user chose, the event on screen, its detector picture at the chosen field,
// and the camera's projection (an orthographic view of the detector). Tested in tests/test_collider.cpp.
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

struct Settings {
    double sqrtS = 91.1880;                      // the collision energy, GeV (default: the Z's mass, PDG 2025 mc.23)
    double B = 2.0;                              // the magnetic field along the beam, T
    Process process = Process::Natural;
    bool tracker = true, ecal = true, hcal = true, muon = true;   // which layers are drawn
    bool showNeutrinos = false;                  // 0.105.0: invisible neutrino paths (teaching aid; default off)
    bool showMet = true;                         // 0.105.0: missing transverse momentum arrow (default on)
    int radiator = 0;                            // 0.106.0: the RICH radiator, an index into cherenkov.h radiators() (0: C5F12 gas)
    bool endOn = false;                          // the view along the beam
    double yaw = 1.15, pitch = 0.32, zoom = 1.0; // the 3D camera (radians) and the zoom (both views)
    std::uint64_t seed = 1;                      // the event on screen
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
    std::uint64_t madeSeed = 0;
    int selTrack = -1;                           // the clicked track (or the track of a clicked deposit)
    int selDeposit = -1;
};
void collide(Settings& s, State& st);            // a new event: the next seed
bool refresh(const Settings& s, State& st);      // brings the state up to the settings; true if anything changed

// the camera: world (m, z along the beam) to screen (pixels from the picture's top left), and the depth (larger: nearer)
struct Projection {
    double cx = 0, cy = 0, scale = 1;            // pixels per metre
    double ca = 1, sa = 0, cp = 1, sp = 0;       // cos and sin of yaw and pitch (end-on: 1, 0, 1, 0)
    bool endOn = false;
    void toScreen(const V3& w, double& x, double& y, double& depth) const;
    V3 viewDir() const;                          // the direction the camera looks (world), towards the scene
};
Projection projection(const Settings& s, double w, double h, double cx, double cy);
// the track or deposit under a screen point (within tol pixels); -1 if none
int pickTrack(const Reco& r, const Projection& P, double x, double y, double tol);
int pickDeposit(const Reco& r, const Projection& P, double x, double y, double tol);

}  // namespace collider
