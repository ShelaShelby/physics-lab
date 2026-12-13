#include "blackhole/lab.h"
#include "blackhole/gas.h"
#include "blackhole/low_priority.h"

#include <algorithm>
#include <array>
#include <list>
#include <chrono>
#include <future>
#include <map>
#include <mutex>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "blackhole/kerr.h"
#include "blackhole/kerr_closed.h"
#include "blackhole/presets.h"
#include "blackhole/returning.h"
#include "blackhole/spin.h"
#include "blackhole/spin_sky.h"
#include "orbit/sky.h"
#include "orbit/star_spectra.h"
#include "render/cie1931.h"
#include "orbit/camera_motion.h"
#include "orbit/sky.h"
#include "orbit/units.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;

bool num(const std::map<std::string, std::string>& in, const char* key, double lo, double hi, double& out) {
    const auto it = in.find(key);
    if (it == in.end() || it->second.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    if (!end || *end || !(v >= lo && v <= hi)) return false;
    out = v;
    return true;
}
std::string text(double v) { char b[40]; std::snprintf(b, sizeof b, "%.17g", v); return b; }
double logT(double v, double lo, double hi) { return std::clamp((std::log(v) - std::log(lo)) / (std::log(hi) - std::log(lo)), 0.0, 1.0); }
double logV(double t, double lo, double hi) { return std::exp(std::log(lo) + std::clamp(t, 0.0, 1.0) * (std::log(hi) - std::log(lo))); }
}  // namespace

bool Settings::operator==(const Settings& o) const {
    return preset == o.preset && massSun == o.massSun && dist == o.dist && fovDeg == o.fovDeg && yaw == o.yaw && pitch == o.pitch && bend == o.bend && skyOurs == o.skyOurs &&
           eqPaper == o.eqPaper &&
           disc == o.disc && feed == o.feed && outer == o.outer && expAuto == o.expAuto && expEV == o.expEV && spin == o.spin && look == o.look &&
           trueSky == o.trueSky && glare == o.glare && allLight == o.allLight && gasMoving == o.gasMoving && gasRun == o.gasRun && gasRateAuto == o.gasRateAuto &&
           gasClump == o.gasClump && gasPattern == o.gasPattern && gasRate == o.gasRate && gasClumpR == o.gasClumpR && discRetro == o.discRetro && gasPaceCam == o.gasPaceCam &&
           showRadii == o.showRadii;
}

Settings settingsDefaults() {
    Settings s;
    applyPreset(s, "sgra");
    resetView(s);
    return s;
}

void resetView(Settings& s) {
    s.dist = kDistDefault;
    s.fovDeg = kFovDefault;
    // looking at the galactic centre, as Sagittarius A* is seen from Earth (the yaw and pitch of skyScreen that put that direction in the middle:
    // skyDirection at the middle is (-sb sa, -sb ca, -cb))
    const orbit::Vec3 g = orbit::skyData().galCentre;
    const double cb = -g.z, sb = std::sqrt(std::max(0.0, 1 - cb * cb));
    s.yaw = std::atan2(-g.x / sb, -g.y / sb);
    s.pitch = kTiltDefaultDeg * kPi / 180;                              // 0.70.0: the camera 100 degrees from the disc's axis (lab.h); the yaw still towards the
                                                                        // galactic centre, now 15.5 degrees from the middle (until 0.69 the pitch, 84.4
                                                                        // degrees, put it in the middle, the camera above the disc)
}

bool applyPreset(Settings& s, const std::string& key) {
    if (key == kFeedingKey) {
        s.preset = kFeedingKey;
        s.massSun = kFeedingMass;
        s.disc = true;
        s.outer = kOuterDefault;                                        // 0.58.0: Goodman 2003's edge (lab.h)
        s.spin = 0;                                                     // (no invented spin: the model's start, as the real holes')
        s.expEV = 0;                                                    // 0.70.0: the manual exposure starts from automatic again
        s.gasRateAuto = true;                                           // 0.72.0: the moving gas's automatic rate again
        resetView(s);                                                   // 0.70.0: the starting view (lab.h)
        keepOutsideDisc(s);                                             // 0.94.1 (the starting view is far above the surface: no change)
        return true;
    }
    const Preset* p = preset(key.c_str());
    if (!p) return false;
    s.preset = p->key;
    s.massSun = p->massSun;
    s.disc = false;                                                     // (owner's decision of 15 Nov 2026: the real holes open with no disc)
    s.spin = 0;                                                         // (owner's decision of 15 Nov 2026: spin not measured; it starts at 0)
    s.expEV = 0;                                                        // 0.70.0: the manual exposure starts from automatic again
    s.gasRateAuto = true;                                               // 0.72.0: the moving gas's automatic rate again
    return true;
}

double gasRateOf(const Settings& s) {
    if (!s.gasRateAuto) return s.gasRate;
    const Settings v = shown(s);
    const double rIn = discGeom(v).rIn;
    return std::clamp(gasPeriod(rIn, discSpin(v)) * massTimeSeconds(v.massSun) / kGasAutoSeconds, kGasRateMin, kGasRateMax);
}
void setGasRate(Settings& s, double r) { s.gasRate = std::clamp(r, kGasRateMin, kGasRateMax); s.gasRateAuto = false; }
double gasRateToSlider(double r) { return logT(r, kGasRateMin, kGasRateMax); }
double sliderToGasRate(double t) { return logV(t, kGasRateMin, kGasRateMax); }
bool gasOn(const Settings& s) { const Settings v = shown(s); return v.disc && v.bend && v.gasMoving && (v.gasClump || v.gasPattern); }
bool paperClockOn(const Settings& s) { const Settings v = shown(s); return v.eqPaper && v.bend && (v.disc || v.spin > 0); }
void gasTick(const Settings& s, double dt, double& T) {
    if (!(gasOn(s) || paperClockOn(s)) || !s.gasRun || !(dt > 0)) return;
    T += dt * gasRateOf(s) / massTimeSeconds(shown(s).massSun);
}
double camRateOf(const Settings& s) {
    const Settings v = shown(s);
    const double q = cameraClockRate(v.spin, v.dist, camTheta(v.pitch));
    return q >= kCamRateFloor ? q : kCamRateFloor;                     // (NaN fails the test and gets the floor too)
}
GasClocks gasClocksAt(const Settings& s, double T) {
    const Settings v = shown(s);
    const double far = T * massTimeSeconds(v.massSun);
    const double qc = gasClockRate(gasClumpRadius(s), discSpin(v)), qa = camRateOf(s);
    return {far, far * qc, far * qa};
}
void gasTickClocks(const Settings& s, double dt, double& T, GasClocks& c) {
    if (!(gasOn(s) || paperClockOn(s)) || !s.gasRun || !(dt > 0)) return;
    const Settings v = shown(s);
    const bool gas = gasOn(s);
    if (T > 0 && c.far == 0 && gas) c = gasClocksAt(s, T);
    const double qa = camRateOf(s);
    // 0.113.0: paced by your clock only while the gas's clocks are drawn (the Equations paper's clock alone keeps the far clock's pace)
    const bool byCam = gas && s.gasPaceCam;
    const double dCam = byCam ? dt * gasRateOf(s) : 0;
    const double dFar = byCam ? dCam / qa : dt * gasRateOf(s);
    T += dFar / massTimeSeconds(v.massSun);
    if (!gas) return;
    const double qc = gasClockRate(gasClumpRadius(s), discSpin(v));
    c.far += dFar;
    c.clump += dFar * qc;
    c.cam += byCam ? dCam : dFar * qa;
}
double gasClumpRadius(const Settings& s) {
    const DiscGeom g = discGeom(shown(s));
    return std::clamp(s.gasClumpR, g.rIn, std::max(g.rIn, g.rOut));
}

void setMass(Settings& s, double m) {
    s.massSun = std::clamp(m, kMassMin, kMassMax);
    if (s.preset == kFeedingKey) { if (s.massSun != kFeedingMass) s.preset.clear(); return; }
    const Preset* p = s.preset.empty() ? nullptr : preset(s.preset.c_str());
    if (!p || p->massSun != s.massSun) s.preset.clear();
}
void setFeed(Settings& s, double l) { s.feed = std::clamp(l, kThinMin, kThinMax); }
void setOuter(Settings& s, double r) { s.outer = std::clamp(r, kOuterMin, kOuterMax); }
void setExposure(Settings& s, double e) { s.expEV = std::clamp(e, kEvMin, kEvMax); s.expAuto = false; }
double exposureStops(const Settings& s) { return s.expAuto ? 0 : s.expEV; }
void setDisc(Settings& s, bool on) { if (s.disc != on) s.expEV = 0; s.disc = on; }
void setSpin(Settings& s, double a) { s.spin = std::clamp(a, 0.0, kSpinTop); }
bool discRetroOn(const Settings& s) { return s.discRetro && s.spin > 0; }
double discSpin(const Settings& s) { return discRetroOn(s) ? -s.spin : s.spin; }
void setLook(Settings& s, Look l) { if (s.look != l) s.expEV = 0; s.look = l; }
bool allLightOn(const Settings& s) { return s.look == Look::Real && s.disc && s.allLight; }
bool trueSkyOn(const Settings& s) { return s.look == Look::Real && s.disc && s.bend && s.skyOurs && !s.eqPaper && s.trueSky && !s.allLight; }
bool glareOn(const Settings& s) { return s.look == Look::Real && s.disc && s.bend && !s.eqPaper && s.glare && !s.allLight; }
Settings shown(const Settings& s) { return s; }                         // 0.100.2: Real only (looks.h)
constexpr double kPoleEps = 0.005;                                      // 0.99.8: stays off exact 0 and pi so sin(theta) never divides by zero
double wrapPitch(double p, double dir) {
    p = std::fmod(p, 2 * kPi);
    if (p < 0) p += 2 * kPi;
    if (p < kPoleEps || p > 2 * kPi - kPoleEps) p = dir < 0 ? 2 * kPi - kPoleEps : kPoleEps;
    else if (std::fabs(p - kPi) < kPoleEps) p = dir < 0 ? kPi - kPoleEps : kPi + kPoleEps;
    return p;
}
double camTheta(double pitch) {
    double p = std::fmod(pitch, 2 * kPi);
    if (p < 0) p += 2 * kPi;
    const double th = p <= kPi ? p : 2 * kPi - p;
    return std::clamp(th, kPoleEps, kPi - kPoleEps);
}
void setDistance(Settings& s, double d) { s.dist = std::clamp(d, kDistMin, kDistMax); keepOutsideDisc(s); }
void setFov(Settings& s, double f) { s.fovDeg = std::clamp(f, kFovMin, kFovMax); }
void turn(Settings& s, double dy, double dp) {
    s.yaw = std::remainder(s.yaw + dy, 2 * kPi);
    double p = wrapPitch(s.pitch + dp, dp != 0 ? dp : 1.0);
    const double lim = camDiscPitch(s, s.dist, 1);
    if (lim < kPi / 2) {
        if (p > lim && p < kPi - lim) {
            if (dp > 0) p = kPi - lim;
            else if (dp < 0) p = lim;
            else p = p <= kPi / 2 ? lim : kPi - lim;
        } else if (p > kPi + lim && p < 2 * kPi - lim) {
            if (dp > 0) p = 2 * kPi - lim;
            else if (dp < 0) p = kPi + lim;
            else p = p <= 1.5 * kPi ? kPi + lim : 2 * kPi - lim;
        }
    }
    s.pitch = p;
}

// 0.94.1, updated 0.99.8: the camera outside the disc's thickness (lab.h)
double camDiscPitch(const Settings& s, double dist, int side) {
    const Settings v = shown(s);
    if (!v.disc || side == 0) return kPi / 2;
    const DiscGeom g = discGeom(v);
    const bool thick = v.look == Look::Real && heightOn(discSpin(v));
    DiscPhys dp; dp.massSun = v.massSun; dp.lEdd = v.feed; dp.aSigned = discSpin(v);   // (as discPhys, without the returning light's table: h does not use it)
    const auto h = [&](double R) { return thick ? dp.height(R) : 0.0; };
    // |cos(pitch)| = (h(R) + margin) / dist with R = dist sin(pitch): a fixed point (h changes slowly with R: 6 steps are far below a pixel)
    double c = std::min(1.0, (h(dist) + kCamDiscMargin) / dist);
    for (int i = 0; i < 6; i++) c = std::min(1.0, (h(dist * std::sqrt(std::max(0.0, 1 - c * c))) + kCamDiscMargin) / dist);
    const double R = dist * std::sqrt(std::max(0.0, 1 - c * c));
    if (R < g.rIn || R > g.rOut) return kPi / 2;                        // beyond the disc's edges: nothing stops the camera
    const double th = std::acos(c);
    return side > 0 ? std::max(kPitchMin, th) : std::min(kPitchMax, kPi - th);
}
bool keepOutsideDisc(Settings& s, int side) {
    const double p0 = s.pitch;
    double p = wrapPitch(s.pitch, 1.0);
    const bool upside = p > kPi;
    if (side == 0) side = std::cos(p) < 0 ? -1 : 1;
    const double lim = camDiscPitch(s, s.dist, 1);
    if (lim < kPi / 2) {
        if (!upside && p > lim && p < kPi - lim) p = side > 0 ? lim : kPi - lim;
        else if (upside && p > kPi + lim && p < 2 * kPi - lim) p = side > 0 ? 2 * kPi - lim : kPi + lim;
    }
    s.pitch = p;
    return p != p0;
}
bool cameraAtDisc(const Settings& s) {
    const double lim = camDiscPitch(s, s.dist, 1);
    if (lim == kPi / 2) return false;
    const double th = camTheta(s.pitch);
    return std::fabs(th - lim) < 1e-9 || std::fabs(th - (kPi - lim)) < 1e-9;
}

// 0.82.0: the camera's motion (lab.h CameraMotion), as orbit_view.cpp's drag, grab, release and tick
void dragTurn(Settings& s, CameraMotion& m, double dx, double dy) {
    double oYaw = 0, oPitch = 0;
    orbit::dragAngles(dx, dy, oYaw, oPitch);                             // the Orbit Lab's turn for this drag; this lab's picture is turned half a turn from it
    const double dYaw = std::sin(s.pitch) < 0 ? oYaw : -oYaw, dPitch = -oPitch;   // 0.99.8: keep horizontal drag consistent when upside down
    turn(s, dYaw, dPitch);
    m.turnYaw += dYaw; m.turnPitch += dPitch; m.turned = true;
}
void grab(CameraMotion& m) { m.pressed = true; m.vYaw = m.vPitch = 0; }
void release(CameraMotion& m, bool reduceMotion) { m.pressed = false; orbit::momentumRelease(m.vYaw, m.vPitch, reduceMotion); }
void stepDistance(Settings& s, CameraMotion& m, double notches, bool reduceMotion) {
    const double from = m.zoomOn ? m.zoomTo : s.dist;                    // from where a running step is going
    const double to = std::clamp(from * std::pow(kNotch, -notches), kDistMin, kDistMax);
    if (reduceMotion || to == s.dist) { m.zoomOn = false; setDistance(s, to); return; }   // (at the end of the range: nothing to ease)
    m.zoomOn = true; m.zoomFrom = s.dist; m.zoomTo = to; m.zoomS = 0; m.zoomLast = s.dist;
}
void stopMotion(CameraMotion& m) { m.vYaw = m.vPitch = 0; m.turnYaw = m.turnPitch = 0; m.turned = false; m.zoomOn = false; }
bool cameraMoving(const CameraMotion& m) { return m.vYaw != 0 || m.vPitch != 0 || m.zoomOn; }
void cameraTick(Settings& s, CameraMotion& m, double dt, bool reduceMotion) {
    // a turn or tilt set by someone else since the last tick (Reset view, the paper's view, a loaded setting) stops the coasting
    if ((!m.turned && (s.yaw != m.heldYaw || s.pitch != m.heldPitch)) || reduceMotion) { if (!m.pressed) m.vYaw = m.vPitch = 0; }
    if (m.pressed) orbit::momentumFollow(m.vYaw, m.vPitch, m.turnYaw, m.turnPitch, dt);
    else if (m.vYaw != 0 || m.vPitch != 0) {                             // a released turn coasts, fading; turn keeps the pitch inside its limits
        const double g = orbit::momentumCoastSeconds(dt);
        turn(s, m.vYaw * g, m.vPitch * g);
        orbit::momentumFade(m.vYaw, m.vPitch, dt);
    }
    m.turnYaw = m.turnPitch = 0; m.turned = false;
    if (m.zoomOn) {                                                      // the eased step, in ln distance; it ends exactly on its value
        if (s.dist != m.zoomLast || reduceMotion) m.zoomOn = false;     // the slider, Reset view or a preset moved the camera: that wins
        else {
            m.zoomS += dt / orbit::kWheelZoomSeconds;
            const double e = orbit::ease01(m.zoomS);
            const double d = std::exp(std::log(m.zoomFrom) + (std::log(m.zoomTo) - std::log(m.zoomFrom)) * e);
            setDistance(s, m.zoomS >= 1 ? m.zoomTo : std::clamp(d, std::min(m.zoomFrom, m.zoomTo), std::max(m.zoomFrom, m.zoomTo)));   // (exp of ln may miss by a bit)
            m.zoomLast = s.dist;
            if (m.zoomS >= 1) m.zoomOn = false;
        }
    }
    keepOutsideDisc(s);                                                  // 0.94.1: whatever else moved the disc or the camera this frame (a setting that grows or
                                                                         // thickens the disc, the spin, the look, a preset): out to the surface on the side it is on
    m.heldYaw = s.yaw; m.heldPitch = s.pitch;
}

void saveSettings(const Settings& s, std::map<std::string, std::string>& out) {
    out.clear();
    out["preset"] = s.preset.empty() ? "none" : s.preset;
    out["mass"] = text(s.massSun);
    out["dist"] = text(s.dist);
    out["fov"] = text(s.fovDeg);
    out["yaw"] = text(s.yaw);
    out["pitch"] = text(s.pitch);
    out["bend"] = s.bend ? "on" : "off";
    out["sky"] = s.eqPaper ? "equations" : (s.skyOurs ? "ours" : "black");
    out["disc"] = s.disc ? "on" : "off";
    out["feed"] = text(s.feed);
    out["outer"] = text(s.outer);
    out["exposure"] = s.expAuto ? "auto" : "stops";                    // 0.70.0: your choice in stops from automatic (exposurestops)
    out["exposurestops"] = text(s.expEV);
    out["spin"] = text(s.spin);
    out["look"] = lookKey(s.look);
    out["skybeside"] = s.trueSky ? "true" : "shown";                   // 0.55.4 (light.h)
    out["glare"] = s.glare ? "eye" : "off";
    out["light"] = s.allLight ? "all" : "eye";                         // 0.58.0
    out["gas"] = s.gasMoving ? "on" : "off";                           // 0.72.0: the moving gas
    out["gasrun"] = s.gasRun ? "on" : "off";
    out["gasrate"] = s.gasRateAuto ? "auto" : text(s.gasRate);
    out["gasclump"] = s.gasClump ? "on" : "off";
    out["gaspattern"] = s.gasPattern ? "on" : "off";
    out["gasclumpr"] = text(s.gasClumpR);
    out["discdir"] = s.discRetro ? "retrograde" : "prograde";          // 0.109.0 (a file without it: prograde)
    out["radii"] = s.showRadii ? "on" : "off";                          // 0.109.0 (a file without it: off)
    out["gaspace"] = s.gasPaceCam ? "you" : "far";                     // 0.113.0 (a file without it: far)
}

Settings loadSettings(const std::map<std::string, std::string>& in) { return loadSettings(in, settingsDefaults()); }
Settings loadSettings(const std::map<std::string, std::string>& in, const Settings& base) {
    Settings s = base;
    double v;
    if (const auto it = in.find("preset"); it != in.end()) { if (it->second == "none") s.preset.clear(); else applyPreset(s, it->second); }
    if (num(in, "mass", kMassMin, kMassMax, v)) setMass(s, v);
    if (num(in, "dist", kDistMin, kDistMax, v)) s.dist = v;
    if (num(in, "fov", kFovMin, kFovMax, v)) s.fovDeg = v;
    if (num(in, "yaw", -kPi - 1e-9, kPi + 1e-9, v)) s.yaw = v;
    if (num(in, "pitch", -2 * kPi, 2 * kPi, v)) s.pitch = wrapPitch(v, 1.0);
    if (const auto it = in.find("bend"); it != in.end() && (it->second == "on" || it->second == "off")) s.bend = it->second == "on";
    if (const auto it = in.find("sky"); it != in.end()) {
        if (it->second == "ours") { s.skyOurs = true; s.eqPaper = false; }
        else if (it->second == "black") { s.skyOurs = false; s.eqPaper = false; }
        else if (it->second == "equations") { s.eqPaper = true; }
    }
    if (const auto it = in.find("disc"); it != in.end() && (it->second == "on" || it->second == "off")) s.disc = it->second == "on";
    if (num(in, "feed", kThinMin, kThinMax, v)) s.feed = v;
    if (num(in, "outer", kOuterMin, kOuterMax, v)) s.outer = v;
    if (const auto it = in.find("exposure"); it != in.end() && it->second == "auto") s.expAuto = true;
    else if (it != in.end() && it->second == "stops") s.expAuto = false;
    else if (num(in, "exposure", -1e300, 1e300, v)) { s.expAuto = false; s.expEV = 0; }   // 0.70.0: an old file's absolute screen white: your choice at 0 stops
    if (num(in, "exposurestops", kEvMin, kEvMax, v)) s.expEV = v;
    if (num(in, "spin", 0, kSpinTop, v)) s.spin = v;
    if (const auto it = in.find("look"); it != in.end()) { Look l; if (lookFromKey(it->second, l)) s.look = l; }   // (a file without the line: Real)
    if (const auto it = in.find("skybeside"); it != in.end() && (it->second == "true" || it->second == "shown")) s.trueSky = it->second == "true";   // 0.55.4 (0.96.0: a file without it keeps base: the app's True brightness)
    if (const auto it = in.find("glare"); it != in.end() && (it->second == "eye" || it->second == "off")) s.glare = it->second == "eye";            // (without it: the eye's, the default)
    if (const auto it = in.find("light"); it != in.end() && (it->second == "all" || it->second == "eye")) s.allLight = it->second == "all";          // 0.58.0 (without it: the eye's)
    const auto onOff = [&](const char* key, bool& b) { if (const auto it = in.find(key); it != in.end() && (it->second == "on" || it->second == "off")) b = it->second == "on"; };
    onOff("gas", s.gasMoving); onOff("gasrun", s.gasRun); onOff("gasclump", s.gasClump); onOff("gaspattern", s.gasPattern);   // 0.72.0 (0.96.0: without them, base: the app's clump and streaks off)
    if (const auto it = in.find("gasrate"); it != in.end() && it->second == "auto") s.gasRateAuto = true;
    else if (num(in, "gasrate", kGasRateMin, kGasRateMax, v)) { s.gasRate = v; s.gasRateAuto = false; }
    if (num(in, "gasclumpr", 1, kGasClumpRMax, v)) s.gasClumpR = v;
    if (const auto it = in.find("discdir"); it != in.end() && (it->second == "retrograde" || it->second == "prograde")) s.discRetro = it->second == "retrograde";
    onOff("radii", s.showRadii);
    if (const auto it = in.find("gaspace"); it != in.end() && (it->second == "you" || it->second == "far")) s.gasPaceCam = it->second == "you";   // 0.113.0
    keepOutsideDisc(s);                                                 // 0.94.1: a saved or typed pitch inside the disc's thickness goes out to its surface
    return s;
}

double distToSlider(double d) { return logT(d, kDistMin, kDistMax); }
double sliderToDist(double t) { return logV(t, kDistMin, kDistMax); }
double massToSlider(double m) { return logT(m, kMassMin, kMassMax); }
double sliderToMass(double t) { return logV(t, kMassMin, kMassMax); }
double feedToSlider(double l) { return logT(l, kThinMin, kThinMax); }
double sliderToFeed(double t) { return logV(t, kThinMin, kThinMax); }
double outerToSlider(double r) { return logT(r, kOuterMin, kOuterMax); }
double sliderToOuter(double t) { return logV(t, kOuterMin, kOuterMax); }

DiscPhys discPhys(const Settings& s) {
    DiscPhys p; p.massSun = s.massSun; p.lEdd = s.feed; p.aSigned = discSpin(s);
    p.ret = discReturn(s);                                              // 0.87.0 R11
    return p;
}
const ReturnFlux* discReturn(const Settings& s) {
    return s.look == Look::Real && discLightRules().returning ? returnFluxFor(discSpin(s)) : nullptr;
}
DiscGeom discGeom(const Settings& s) {
    DiscGeom g;
    g.rIn = discInner(discSpin(s)); g.rOut = s.outer;
    g.height = discHeight(s);
    return g;
}
// 0.95.0: every spin (the spinning hole's surface: kerr_closed.h "THE DISC'S SURFACE"; 0.79.0 to 0.94: spin 0 only)
bool discThickDrawn(const Settings& s) { return s.look == Look::Real && heightOn(discSpin(s)); }
std::string discShapeWords(const Settings& s) {
    if (discThickDrawn(s)) return "at its calculated thickness (Zhu et al. 2012, App. B), its surface opaque";
    return "flat in its plane, with no thickness, opaque";
}
std::string discEdgeOnWords(const Settings& s) {
    if (discThickDrawn(s))
        return "You are exactly in the disc's plane. The disc is drawn at its calculated thickness (Zhu et al. 2012, App. B), so edge on it is a band as high "
               "as the disc is thick, not a line; gravity bends the light of its far side's faces into view above and below the hole.";
    return "You are exactly in the disc's plane: this look's disc has no thickness, so seen exactly edge on it is a line.";
}
std::string discThicknessWords(const Settings& s) {
    if (discThickDrawn(s))
        return "The disc is drawn at its calculated thickness: its surface sits at the height h where the pressure of its light and gas holds it up against the hole's pull "
               "(Zhu et al. 2012, one zone in height; round a spinning hole with the spin's own term, Abramowicz and Fragile 2013). It thins to nothing at the "
               "innermost stable orbit, where the gas stops making heat. Its light leaves at its angle to the tilted surface where each ray meets it. Limits: one "
               "zone in height, the surface drawn opaque at h, the rim's walls lit as the face next to them, no light from inside the innermost orbit; the faint rings of light that circled "
               "the hole more than once are drawn where they cross the plane.";
    return "This look's disc has no thickness: it is drawn flat in its plane.";
}
const HeightTable* discHeight(const Settings& s) {
    if (!discThickDrawn(s)) return nullptr;
    static std::mutex mx;
    static std::list<std::pair<std::array<double, 3>, HeightTable>> kept;      // (the last 64 discs: a pointer stays good for many frames)
    std::lock_guard<std::mutex> lk(mx);
    const std::array<double, 3> key{s.feed, s.massSun, s.spin};
    for (auto& e : kept) if (e.first == key) return &e.second;
    if (kept.size() >= 64) kept.pop_back();
    kept.emplace_front(key, heightTable(discPhys(s)));
    return &kept.front().second;
}
void discLight(const Settings& s, double r, double g, double mu, DiscPixel& o) {
    o.fcol = 1; o.mu = mu; o.limb = 1;
    discLightT(s, discPhys(s).temperature(r), g, mu, o);
}
void discLightT(const Settings& s, double T, double g, double mu, DiscPixel& o) {
    o.fcol = 1; o.mu = mu; o.limb = 1;
    o.T = T;
    const DiscLightRules& R = discLightRules();
    o.fcol = R.fcol ? colourCorrection(o.T) : 1;                        // 0.87.0 R9: f^-4 B(f T) (disc.h)
    o.limb = R.limb && mu >= 0 ? limbDarkening(mu) : 1;                 // 0.87.0 R10 (disc.h)
    o.Tobs = g * o.fcol * o.T;                                          // Riazuelo (53): the colour temperature seen
    const double k = 1 / (o.fcol * o.fcol * o.fcol * o.fcol) * o.limb;
    if (s.allLight) {                                                   // 0.58.0: all light, the eye's colour (disc.h allLightLinear)
        o.rgb = allLightLinear(o.Tobs);
        o.Y = o.rgb[0] > 0 || o.rgb[1] > 0 || o.rgb[2] > 0 ? bolometricVsSun(o.Tobs) : 0;
        if (k != 1) { for (double& c : o.rgb) c *= k; o.Y *= k; }
        return;
    }
    o.rgb = blackBodyLinearFast(o.Tobs);
    o.Y = visibleVsSunFast(o.Tobs);
    if (k != 1) { for (double& c : o.rgb) c *= k; o.Y *= k; }
}
// 0.84.0 (lab.h): the held camera's own shift, the disc and the stars as it sees them
double heldCameraShift(const Settings& s, double b) {
    return hoverShift(s.spin, s.dist, camTheta(s.pitch), b);            // J15 (A.16), beta = 0: (1 - b omega) / alpha at the camera (r = dist, theta = camTheta)
}
double spinEmissionCos(const Settings& s, double th, double chi, double g, double r, const SpinDisc* sd) {
    const KerrBL ch(s.spin);
    const Camera cam{s.dist, camTheta(s.pitch), 0};
    Ray ray;
    if (!ch.launch(cam, lookAt(std::min(th, kPi), chi), ray)) return -1;
    const DiscGeom dg = discGeom(s);
    if (sd && sd->surf && dg.height && dg.height->on())
        return surfaceEmissionCos(g, s.spin, ray.c[0], ray.c[1], r / std::sqrt(std::max(1 - sd->m * sd->m, 1e-300)), sd->m, sd->sgR, sd->sgM, dg.height->slope(r));
    return emissionCos(g, ray.c[1], r);
}
void discLightSeen(const Settings& s, double r, double g, double b, double mu, DiscPixel& o) { discLight(s, r, g * heldCameraShift(s, b), mu, o); }
// 0.115.0: the star's Pickles spectrum (orbit/star_spectra.h) shifted by f: S_f(lambda) = f^5 S(f lambda), under the CIE 1931 observer (orbit::starXYZ)
StarSeen starSeen(double bv, double f) {
    StarSeen o;
    const std::array<double, 3> rest = orbit::starXYZ(bv, 1);
    o.linearRgb = orbit::unitLinearRgb(rest);
    o.rgb = orbit::srgbBytes(o.linearRgb);
    if (f == 1 || !(f > 0)) return o;
    const std::array<double, 3> x = orbit::starXYZ(bv, f);
    o.linearRgb = orbit::unitLinearRgb(x);
    o.rgb = orbit::srgbBytes(o.linearRgb);
    o.vRatio = rest[1] > 0 ? x[1] / rest[1] : 1;
    o.boloRatio = f * f * f * f;
    o.dmag = o.vRatio > 0 ? -2.5 * std::log10(o.vRatio) : 99;
    return o;
}
namespace {
// The 12 sky buckets' shifted light, made once (one thread a bucket; about 75 ms on 4 cores, started at start-up by starSeenWarm): each bucket's mixed spectrum at the 5 A points orbit::starXYZ sums
// over (the same numbers, so a node is exactly starSeen there), then for kSeenN shifts even in ln f from 0.9 to 10 (the lab reaches about 0.98 to 8.9):
// ln Y and the unit-Y linear colour. Between the shifts: linear (within 1e-4: tests/test_blackhole.cpp testCameraShift). Outside: starSeen itself.
constexpr int kSeenN = 1025;
constexpr double kSeenLo = 0.9, kSeenHi = 10;
struct SeenTable { double l0 = 0, dl = 0; std::array<double, orbit::kSkyColourBuckets> lnY1{}; std::array<StarSeen, orbit::kSkyColourBuckets> rest{};
                   std::array<std::vector<double>, orbit::kSkyColourBuckets> lnY, c; };
const SeenTable& seenTable() {
    static const SeenTable t = [] {
        SeenTable r;
        r.l0 = std::log(kSeenLo); r.dl = (std::log(kSeenHi) - r.l0) / (kSeenN - 1);
        const double nm0 = cie::kCmfNm0, nm1 = cie::kCmfNm0 + (cie::kCmfN - 1) * cie::kCmfStepNm;
        const long kLo = static_cast<long>(std::ceil(nm0 * 10 * kSeenLo / 5)) - 1, kHi = static_cast<long>(std::floor(nm1 * 10 * kSeenHi / 5)) + 1;
        std::vector<std::future<void>> jobs;
        for (int k = 0; k < orbit::kSkyColourBuckets; k++)
            jobs.push_back(std::async(std::launch::async, [&r, k, kLo, kHi, nm0, nm1] {
                const double bv = orbit::bucketBV(k);
                const orbit::StarMix m = orbit::starMix(bv);
                std::vector<double> G(static_cast<std::size_t>(kHi - kLo + 1));
                for (long q = kLo; q <= kHi; q++) G[std::size_t(q - kLo)] = orbit::starFlux(m, 5.0 * q);
                r.rest[std::size_t(k)] = starSeen(bv, 1);
                r.lnY1[std::size_t(k)] = std::log(orbit::starXYZ(bv, 1)[1]);
                r.lnY[std::size_t(k)].resize(kSeenN); r.c[std::size_t(k)].resize(3 * kSeenN);
                for (int i = 0; i < kSeenN; i++) {
                    const double f = std::exp(r.l0 + i * r.dl);
                    std::array<double, 3> x{0, 0, 0};
                    const long k0 = static_cast<long>(std::ceil(nm0 * 10 * f / 5)), k1 = static_cast<long>(std::floor(nm1 * 10 * f / 5));
                    for (long q = k0; q <= k1; q++) {
                        const double F = G[std::size_t(q - kLo)];
                        const cie::V3 cc = cie::cmf(5.0 * q / (10 * f));
                        for (int a = 0; a < 3; a++) x[std::size_t(a)] += F * cc[std::size_t(a)];
                    }
                    const double w = f * f * f * f * 0.5;
                    for (double& v : x) v *= w;
                    const std::array<double, 3> l = orbit::unitLinearRgb(x);
                    r.lnY[std::size_t(k)][std::size_t(i)] = x[1] > 0 ? std::log(x[1]) : -700;
                    for (int a = 0; a < 3; a++) r.c[std::size_t(k)][std::size_t(3 * i + a)] = l[std::size_t(a)];
                }
            }));
        for (auto& j : jobs) j.get();
        return r;
    }();
    return t;
}
}  // namespace
void starSeenWarm() {
    static std::future<void> job = std::async(std::launch::async, [] { lowerThisThread(); seenTable(); });   // (the future waits at exit if still busy)
    (void)job;
}
StarSeen starSeenBucket(int bucket, double f) {
    const int k = std::clamp(bucket, 0, orbit::kSkyColourBuckets - 1);
    const SeenTable& t = seenTable();
    if (f == 1 || !(f > 0)) return t.rest[std::size_t(k)];
    const double q = (std::log(f) - t.l0) / t.dl;
    if (!(q >= 0) || q > kSeenN - 1) return starSeen(orbit::bucketBV(k), f);
    const int i = std::min(static_cast<int>(q), kSeenN - 2);
    const double w = q - i;
    StarSeen o;
    const std::vector<double>& L = t.lnY[std::size_t(k)];
    const std::vector<double>& C = t.c[std::size_t(k)];
    for (int a = 0; a < 3; a++) o.linearRgb[std::size_t(a)] = C[std::size_t(3 * i + a)] + w * (C[std::size_t(3 * i + 3 + a)] - C[std::size_t(3 * i + a)]);
    o.rgb = orbit::srgbBytes(o.linearRgb);
    o.vRatio = std::exp(L[std::size_t(i)] + w * (L[std::size_t(i) + 1] - L[std::size_t(i)]) - t.lnY1[std::size_t(k)]);
    o.boloRatio = f * f * f * f;
    o.dmag = o.vRatio > 0 ? -2.5 * std::log10(o.vRatio) : 99;
    return o;
}
Vec3 discAxisView(const HoleView& v) { return Vec3{0, -v.sb, v.cb}; }

DiscPixel discPixel(const DiscTable& t, const Settings& s, const HoleView& v, double X, double Y, bool light, bool plane) {
    DiscGeom g = discGeom(s);
    if (plane) g.height = nullptr;
    return discPixelG(t, s, g, v, X, Y, light);
}
DiscPixel discPixelG(const DiscTable& t, const Settings& s, const DiscGeom& g, const HoleView& v, double X, double Y, bool light) {
    DiscPixel o;
    const double dx = X - v.cx, dy = v.cy - Y, d = std::hypot(dx, dy);
    const double th = d / v.K;
    if (!(th <= kPi)) return o;
    const double x = th - t.alphaSh();
    const double nx = d > 0 ? dx / d : 0, ny = d > 0 ? dy / d : 0;
    const Vec3 N = discAxisView(v);
    o.hit = discRayTable(t, x, N.z, nx * N.x + ny * N.y, ny * N.x - nx * N.y, g);
    if (o.hit.order < 0 || !light) return o;
    const double mu = discHitEmissionCos(o.hit, g);                      // 0.87.0 R10: spin 0, q = b^2 - Lz^2 (disc.h); 0.110.0: on the tilted surface
    discLightSeen(s, o.hit.r, o.hit.g, o.hit.b, mu, o);                 // 0.84.0: with the camera's own shift (spin 0: one factor for all rays)
    return o;
}

DiscLook discLook(const DiscTable& t, const Settings& s, const HoleView& v, double W, double H, int step) {
    DiscLook L;
    // 0.55.6: the rows on all cores (only largest values are kept: the same result in any order); 0.70.0: each sample's Y kept in row order for the
    // log-average (tone.h), which needs the largest first (its delta)
    std::vector<double> rows;
    for (double Y = step / 2.0; Y < H; Y += step) rows.push_back(Y);
    const int nJob = static_cast<int>((rows.size() + 15) / 16);
    std::vector<DiscLook> part(static_cast<std::size_t>(nJob));
    std::vector<std::vector<double>> ys(static_cast<std::size_t>(nJob));
    const DiscGeom g = discGeom(s);
    parallelFor(nJob, [&](int k) {
        DiscLook& P = part[static_cast<std::size_t>(k)];
        for (std::size_t j = static_cast<std::size_t>(k) * 16; j < std::min(rows.size(), static_cast<std::size_t>(k + 1) * 16); j++)
            for (double X = step / 2.0; X < W; X += step) {
                const DiscPixel q = discPixelG(t, s, g, v, X, rows[j]);
                if (q.hit.order < 0) continue;
                P.any = true;
                P.brightY = std::max(P.brightY, q.Y);
                P.brightMax = std::max({P.brightMax, q.rgb[0], q.rgb[1], q.rgb[2]});
                ys[static_cast<std::size_t>(k)].push_back(q.Y);
            }
    });
    for (const DiscLook& P : part) { L.any = L.any || P.any; L.brightY = std::max(L.brightY, P.brightY); L.brightMax = std::max(L.brightMax, P.brightMax); }
    if (L.brightY > 0) {
        const double delta = kToneDelta * L.brightY;
        double sum = 0;
        std::size_t n = 0;
        for (const std::vector<double>& y : ys) { for (double q : y) sum += std::log(delta + q); n += y.size(); }
        L.logAvg = std::exp(sum / static_cast<double>(n));
    }
    if (!finishLook(L, s)) L.white = 1;
    return L;
}

bool finishLook(DiscLook& L, const Settings& s) {
    const double stops = exposureStops(s);
    if (s.look == Look::Real) {
        const ToneExposure e = toneExposure(L.logAvg, L.brightY, stops);
        if (!e.ok) return false;
        L.k = e.k; L.lw = e.lw; L.white = 1 / e.k;
        return true;
    }
    if (!(L.brightMax > 0)) return false;
    L.white = L.brightMax / std::exp2(stops);
    L.k = 1 / L.white; L.lw = 0;
    return true;
}

HoleView holeView(const Settings& s, double W, double H, double cx, double cy) {
    HoleView v;
    v.cx = cx; v.cy = cy;
    v.K = (H / 2) / (s.fovDeg * kPi / 360);
    double far = 0;                                                      // the farthest corner from the middle
    for (double x : {0.0, W}) for (double y : {0.0, H}) far = std::max(far, std::hypot(x - cx, y - cy));
    v.K = std::max(v.K, far / kPi);
    v.ca = std::cos(s.yaw); v.sa = std::sin(s.yaw); v.cb = std::cos(s.pitch); v.sb = std::sin(s.pitch);
    return v;
}

bool shadowFillsPicture(const Settings& s, double W, double H, double cx, double cy, bool latest) {
    const HoleView hv = holeView(s, W, H, cx, cy);
    double far = 0;
    for (double x : {0.0, W}) for (double y : {0.0, H}) far = std::max(far, std::hypot(x - cx, y - cy));
    return s.bend && (s.spin > 0 ? readout(s, latest).shadowHighDeg / 2 * kPi / 180 : shadowAngle(s.dist)) * hv.K > far;
}

namespace {
// the spinning hole's shadow on the camera's sky (the closed test along 128 azimuths), kept for the last settings: the readout is asked several times a frame
struct SpinShadow { double a = -1, r = 0, th = 0, wide = 0, high = 0, share = 0; };
SpinShadow makeSpinShadow(double a, double r, double th) {             // (no shared state: 0.67.0 runs it on a worker too)
    SpinShadow c;
    c.a = a; c.r = r; c.th = th;
    const Camera cam{r, th, 0};
    constexpr int n = 128;
    double share = 0, up[n];
    for (int k = 0; k < n; k++) {
        const double chi = 2 * kPi * (k + 0.5) / n, e = shadowEdge(a, cam, chi);
        share += (1 - std::cos(e)) / (2.0 * n);                          // the cap under the edge over 4 pi
        up[k] = e * std::cos(chi);
    }
    c.share = share;
    // chi = 0 along e_theta (up on the picture, holeView), pi/2 along e_phi. The width: the chord across through the hole's direction (the shadow is
    // mirror-symmetric up-down and convex, so its widest points lie on that chord). 0.99.0, the height: from the highest edge point to the lowest on the
    // picture (the night sky's projection: psi cos chi up), each found from the best of the 128 azimuths by a golden-section search over the two
    // neighbouring steps (24 steps: within 2e-6 rad of chi). 0.55.2 to 0.98.3 took the chord at chi = 0 and pi, which misses the top of a spinning
    // hole's shadow shifted sideways (spin 0.99 side-on from 10^4 M: 9 % low; testBlackHole0990).
    auto height = [&](double sign) {
        int b = 0;
        for (int k = 1; k < n; k++) if (sign * up[k] > sign * up[b]) b = k;
        const double h = 2 * kPi / n, g = 0.5 * (std::sqrt(5.0) - 1);
        double lo = 2 * kPi * (b + 0.5) / n - h, hi = lo + 2 * h;
        auto y = [&](double chi) { return sign * shadowEdge(a, cam, chi) * std::cos(chi); };
        double x1 = hi - g * (hi - lo), x2 = lo + g * (hi - lo), y1 = y(x1), y2 = y(x2);
        for (int i = 0; i < 24; i++) {
            if (y1 < y2) { lo = x1; x1 = x2; y1 = y2; x2 = lo + g * (hi - lo); y2 = y(x2); }
            else { hi = x2; x2 = x1; y2 = y1; x1 = hi - g * (hi - lo); y1 = y(x1); }
        }
        return std::max({y1, y2, sign * up[b]});
    };
    c.high = (height(1) + height(-1)) * 180 / kPi;
    c.wide = (shadowEdge(a, cam, kPi / 2) + shadowEdge(a, cam, -kPi / 2)) * 180 / kPi;
    return c;
}
const SpinShadow& spinShadow(double a, double r, double th) {
    static SpinShadow c;
    if (!(c.a == a && c.r == r && c.th == th)) c = makeSpinShadow(a, r, th);
    return c;
}
// 0.67.0: the panel's readout while spin, distance or tilt move (blackhole.extreme, all_light: 132 edges of 48 bisection steps, about 4 ms of each moving frame
// on the owner's PC, on the frame's thread): made on a worker, the last finished one shown meanwhile (a few frames behind while dragging; at rest, once the
// worker has caught up, the same numbers as made at once). The first one ever is made at once.
SpinShadow spinShadowLatest(double a, double r, double th) {
    static std::mutex mx;
    std::lock_guard<std::mutex> lk(mx);
    static SpinShadow done;
    static std::future<SpinShadow> job;
    if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) done = job.get();
    if (done.a == a && done.r == r && done.th == th) return done;
    static const bool fixedDt = std::getenv("PL_FIXED_DT") && std::atof(std::getenv("PL_FIXED_DT")) > 0;   // (the automatic checks: at once, as before)
    if (done.a < 0 || fixedDt) { done = makeSpinShadow(a, r, th); return done; }
    if (!job.valid()) job = std::async(std::launch::async, [a, r, th] { lowerThisThread(); return makeSpinShadow(a, r, th); });
    return done;
}
}  // namespace

// 0.109.0 (moved from readout, 0.106.2's search unchanged): the far-away edge's extent (lab.h farShadowExtent)
void farShadowExtent(double a, double thC, double& amin, double& amax, double& bmax) {
    // 0.106.2: the visible arc of the critical curve (beta^2 >= 0) is one stretch of r; near the poles it is narrow (|lambda| <~ sin theta), so
    // 4,001 even steps over [r~-, r~+] put only a few points on it and the width came out about 5 % small. Now: the steps find the top of
    // beta^2, golden-section search refines it (the height), and bisection finds both ends where beta^2 = 0 (the width's extremes, at beta = 0)
    amin = 1e9; amax = -1e9; bmax = 0;
    const double rm = criticalRadiusMinus(a), rp = criticalRadiusPlus(a);
    const auto b2At = [&](double r) { double al, b2; criticalScreen(a, r, thC, al, b2); return b2; };
    const auto alAt = [&](double r) { double al, b2; criticalScreen(a, r, thC, al, b2); return al; };
    int best = 0;
    double bestB2 = -1e300;
    for (int i = 0; i <= 4000; i++) {
        const double r = rm + (rp - rm) * i / 4000.0, b2 = b2At(r);
        if (b2 > bestB2) { bestB2 = b2; best = i; }
        if (b2 >= 0) { const double al = alAt(r); amin = std::min(amin, al); amax = std::max(amax, al); }
    }
    double lo = rm + (rp - rm) * std::max(best - 1, 0) / 4000.0, hi = rm + (rp - rm) * std::min(best + 1, 4000) / 4000.0;
    for (int it = 0; it < 100; it++) {                                  // golden section on beta^2 (one top on the stretch)
        const double g = 0.3819660112501051, x1 = lo + g * (hi - lo), x2 = hi - g * (hi - lo);
        if (b2At(x1) < b2At(x2)) lo = x1; else hi = x2;
    }
    const double rTop = 0.5 * (lo + hi), b2Top = std::max(b2At(rTop), bestB2);
    if (b2Top >= 0) {
        bmax = std::sqrt(b2Top);
        for (const double end : {rm, rp}) {                             // each end of the visible stretch: beta^2 = 0 (or the curve's own end)
            double in = rTop, out = end;
            if (b2At(out) >= 0) in = out;
            else for (int it = 0; it < 100; it++) { const double mid = 0.5 * (in + out); (b2At(mid) >= 0 ? in : out) = mid; }
            const double al = alAt(in);
            amin = std::min(amin, al); amax = std::max(amax, al);
        }
    }
}

Readout readout(const Settings& s, bool latest) {
    Readout r;
    const double a = s.spin;
    r.spin = a;
    r.massSun = s.massSun;
    r.rgM = gravRadiusM(s.massSun);
    r.horizonM = horizon(a);
    r.horizonKm = r.horizonM * r.rgM / 1000;
    r.horizonAU = r.horizonM * r.rgM / units::kAU;
    r.dist = s.dist;
    r.distKm = s.dist * r.rgM / 1000;
    r.distAU = s.dist * r.rgM / units::kAU;
    if (a == 0) {
        r.shadowDeg = 2 * shadowAngle(s.dist) * 180 / kPi;
        r.shadowWideDeg = r.shadowHighDeg = r.shadowDeg;
        r.skyShare = shadowSkyFraction(s.dist);
        r.clockRate = hoverClockRate(s.dist);
        r.blueshift = hoverBlueshift(s.dist);
        r.brightening = hoverBrightening(s.dist);
    } else {
        const double thC = camTheta(s.pitch);
        const SpinShadow sh = latest ? spinShadowLatest(a, s.dist, thC) : spinShadow(a, s.dist, thC);
        r.shadowWideDeg = sh.wide; r.shadowHighDeg = sh.high;
        r.shadowDeg = 0.5 * (sh.wide + sh.high);
        r.skyShare = sh.share;
        const KerrMetric m = kerrMetric(a, s.dist, thC);
        r.clockRate = m.alpha;                                               // the FIDO's proper time per far-away time: the lapse (J15 (A.1))
        r.blueshift = hoverShift(a, s.dist, thC, 0);                         // (A.16) for light with b = 0 (from the poles' and the hole's direction)
        r.brightening = std::pow(r.blueshift, 4);
        r.omega = m.omega;
        r.turnSeconds = 2 * kPi / m.omega * r.rgM / 299792458.0;             // GM/c^3 = r_g / c
    }
    r.photonOrbitRetroM = photonOrbit(a, false);                            // 0.109.0
    r.photonOrbitM = photonOrbit(a, true);                                  // 0.98.2: the prograde circular photon orbit at this spin (was spin 0's, 3 M, at every spin)
    if (const Preset* p = s.preset.empty() ? nullptr : preset(s.preset.c_str())) {
        r.hasPreset = true;
        r.presetName = p->name;
        r.earthShadowMuas = shadowDiameterMuas(*p);
        r.ringMuas = p->ringMuas;
        r.ringErr = p->ringErr;
        r.presetDistPc = p->distPc;
        r.realPreset = true;
        if (a > 0) {                                                         // GLb (38)-(40), (55): the far-away edge's extent at inclination = the camera's latitude
            // 0.57.2: kept for the last spin and tilt (the readout is asked several times a frame; 4,001 points each time was 0.1 ms a call here)
            static double ca = -1, cth = 0, camin = 0, camax = 0, cbmax = 0;
            const double thC = camTheta(s.pitch);
            if (ca != a || cth != thC) {
                double amin = 1e9, amax = -1e9, bmax = 0;
                farShadowExtent(a, thC, amin, amax, bmax);   // 0.109.0: moved unchanged to its own function (the Data panel's table too)
                ca = a; cth = thC; camin = amin; camax = amax; cbmax = bmax;
            }
            const double amin = camin, amax = camax, bmax = cbmax;
            const double perM = r.earthShadowMuas / (2 * std::sqrt(27.0));   // microarcseconds per GM/c^2 at the preset's distance (its a = 0 shadow is 2 sqrt(27) of them, GLb (71))
            r.earthWideMuas = (amax - amin) * perM; r.earthHighMuas = 2 * bmax * perM;
        }
    }
    if (s.preset == kFeedingKey) { r.hasPreset = true; r.presetName = kFeedingName; }
    r.disc = s.disc;
    r.feed = s.feed;
    const DiscPhys dp = discPhys(s);
    const double aD = discSpin(s);                                          // 0.109.0: the disc's signed spin (lab.h discSpin)
    r.retro = discRetroOn(s);
    r.rIn = discInner(aD);
    r.rInKm = r.rIn * r.rgM / 1000;
    r.rOut = s.outer;
    r.tHot = dp.hottest(&r.rHot);
    r.rHotKm = r.rHot * r.rgM / 1000;
    r.fcolHot = s.look == Look::Real && discLightRules().fcol ? colourCorrection(r.tHot) : 1;   // 0.87.0
    // 0.106.2: the hottest ring's visible surface brightness as the picture draws it (disc.h, Done et al. 2012): a black body at f T, its light f^-4
    // (until 0.106.1 the plain black body at T, f left out)
    r.hotVsSun = visibleVsSun(r.fcolHot * r.tHot) / std::pow(r.fcolHot, 4);
    if (dp.ret) {
        r.retShare = dp.ret->fluxAt(r.rHot) / std::max(discFlux(r.rHot, aD), 1e-300);
        r.torqueShare = (dp.ret->addedAt(r.rHot) - dp.ret->fluxAt(r.rHot)) / std::max(discFlux(r.rHot, aD), 1e-300);
    }
    r.efficiency = discEfficiency(aD);
    r.lumW = s.feed * eddingtonLuminosity(s.massSun);
    r.look = s.look;
    const DiscGeom dg = discGeom(s);
    r.discEdgeIn = dg.rIn; r.discEdgeOut = dg.rOut;
    return r;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// 0.109.0: the special radii (lab.h specialRadii)
namespace {
// the radius of the ray's first crossing of the equatorial plane (traceClosed, exact), or -1 where it has none (it reaches the sky or the horizon first)
double firstCrossing(double a, const Camera& cam, double psi, double chi) {
    const ClosedEnd e = traceClosed(a, cam, lookAt(psi, chi), 1, false, nullptr);
    if (e.nCross < 1 || !(e.u[0] > 0) || !std::isfinite(e.u[0])) return -1;
    return 1 / e.u[0];
}
}  // namespace

const char* radiusName(RadiusKind k) {
    switch (k) {
    case RadiusKind::Shadow: return "Shadow's edge (event horizon)";
    case RadiusKind::Ergo: return "Ergosphere (equator)";
    case RadiusKind::PhotonPro: return "Photon orbit, with the spin";
    case RadiusKind::PhotonRetro: return "Photon orbit, against the spin";
    case RadiusKind::Photon: return "Photon orbit";
    case RadiusKind::Isco: return "Innermost stable orbit";
    }
    return "";
}

std::vector<RadiusCurve> specialRadii(double a, double aDisc, double dist, double thC) {
    std::vector<RadiusCurve> out;
    const Camera cam{dist, thC, 0};
    RadiusCurve sh;
    sh.kind = RadiusKind::Shadow; sh.r = horizon(a);
    for (int k = 0; k < kRadiiChi; k++) {
        const double chi = 2 * kPi * k / kRadiiChi, pe = a > 0 ? shadowEdge(a, cam, chi) : shadowAngle(dist);
        sh.chi.push_back(chi); sh.psi.push_back(pe > 0 && pe < kPi && std::isfinite(pe) ? pe : -1);
    }
    std::vector<RadiusCurve> rings;
    const auto ring = [&](RadiusKind kind, double r) { RadiusCurve c; c.kind = kind; c.r = r; rings.push_back(c); };
    if (a > 0) {
        ring(RadiusKind::Ergo, staticLimit(a, kPi / 2));                       // BPT (2.7) at the equator: 2M
        ring(RadiusKind::PhotonPro, photonOrbit(a, true));                     // BPT (2.18)
        ring(RadiusKind::PhotonRetro, photonOrbit(a, false));
    } else {
        ring(RadiusKind::Photon, photonOrbit(0, true));                        // 3M
    }
    ring(RadiusKind::Isco, discInner(aDisc));                                  // PT (15k) at the disc's signed spin
    // each azimuth: the first crossing's radius along psi (160 points even in ln psi from 0.05 of the shadow's edge there to 4 times its widest, at most 0.97 pi), then for each
    // ring the first change of sign of r - r_ring between two grid points that both cross, refined by bisection (48 steps)
    constexpr int kN = 160;
    double edgeMax = 0;
    for (double p : sh.psi) edgeMax = std::max(edgeMax, p);
    if (!(edgeMax > 0)) edgeMax = shadowAngle(dist);
    for (int k = 0; k < kRadiiChi; k++) {
        const double chi = sh.chi[std::size_t(k)], edge = sh.psi[std::size_t(k)] > 0 ? sh.psi[std::size_t(k)] : shadowAngle(dist);
        const double lo = std::log(0.05 * edge), hi = std::log(std::min(0.97 * kPi, 4 * edgeMax));
        double ps[kN + 1], rr[kN + 1];
        for (int j = 0; j <= kN; j++) { ps[j] = std::exp(lo + (hi - lo) * j / kN); rr[j] = firstCrossing(a, cam, ps[j], chi); }
        for (RadiusCurve& c : rings) {
            double found = -1;
            for (int j = 0; j < kN && found < 0; j++) {
                if (!(rr[j] > 0 && rr[j + 1] > 0) || (rr[j] - c.r) * (rr[j + 1] - c.r) > 0) continue;
                double p0 = ps[j], p1 = ps[j + 1], f0 = rr[j] - c.r;
                bool ok = true;
                for (int it = 0; it < 48; it++) {
                    const double pm = 0.5 * (p0 + p1), rm = firstCrossing(a, cam, pm, chi);
                    if (!(rm > 0)) { ok = false; break; }                  // (a gap in the crossings: not one image)
                    if ((rm - c.r) * f0 > 0) { p0 = pm; f0 = rm - c.r; } else p1 = pm;
                }
                if (ok) found = 0.5 * (p0 + p1);
            }
            c.chi.push_back(chi); c.psi.push_back(std::isfinite(found) ? found : -1);
        }
    }
    out.push_back(sh);
    for (RadiusCurve& c : rings) out.push_back(std::move(c));
    return out;
}

namespace {
std::vector<RadiusCurve> radiiLatest(const Settings& s, bool& ready) {
    struct Key { double a = -1, aD = 0, r = 0, th = 0; bool operator==(const Key& o) const { return a == o.a && aD == o.aD && r == o.r && th == o.th; } };
    static std::mutex mx;
    std::lock_guard<std::mutex> lk(mx);
    static Key doneKey, jobKey;
    static std::vector<RadiusCurve> done;
    static std::future<std::vector<RadiusCurve>> job;
    const Key want{s.spin, discSpin(s), s.dist, camTheta(s.pitch)};
    if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { done = job.get(); doneKey = jobKey; }
    ready = doneKey == want;
    if (ready) return done;
    static const bool fixedDt = std::getenv("PL_FIXED_DT") && std::atof(std::getenv("PL_FIXED_DT")) > 0;   // (the automatic checks: at once)
    if (fixedDt) { if (job.valid()) job.wait(); done = specialRadii(want.a, want.aD, want.r, want.th); doneKey = want; job = {}; ready = true; return done; }
    if (!job.valid()) { jobKey = want; job = std::async(std::launch::async, [want] { lowerThisThread(); return specialRadii(want.a, want.aD, want.r, want.th); }); }
    return done;
}
}  // namespace

std::vector<RadiusCurve> specialRadiiLatest(const Settings& s) { bool ready = false; return radiiLatest(s, ready); }
bool specialRadiiReady(const Settings& s) { bool ready = false; radiiLatest(s, ready); return ready; }

void radiiScreen(const HoleView& v, double psi, double chi, double& X, double& Y) {
    // the inverse of spinPixelExact's (dx, dy) -> (th, chi): chi = atan2(-flip nx, flip ny)
    const double flip = v.sb < 0 ? -1.0 : 1.0, d = psi * v.K;
    X = v.cx - flip * std::sin(chi) * d;
    Y = v.cy - flip * std::cos(chi) * d;
}

}  // namespace blackhole
