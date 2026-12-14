#include "blackhole/scene_presets.h"

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;
void gasAllOn(Settings& s, bool fastest) {
    s.gasMoving = true; s.gasRun = true; s.gasClump = true; s.gasPattern = true;
    if (fastest) setGasRate(s, kGasRateMax);
}
}  // namespace

const std::vector<std::string>& scenePresetNames() {
    static const std::vector<std::string> v = {"kerr_spin_orbit", "kerr_horizon_360", "kerr_dolly_radii", "kerr_equations_ink", "kerr_all_light",
                                               "kerr_moving_gas", "kerr_resize", "static_spin", "live_gas"};
    return v;
}

Settings scenePreset(const std::string& id, bool& ok) {
    ok = true;
    Settings s = settingsDefaults();
    applyPreset(s, kFeedingKey);                       // every preset: a feeding hole, the disc on, Real
    if (id == "kerr_spin_orbit") {                     // (0.95.0's thick_spin view) the camera at the disc's surface from above (lab.h camDiscPitch)
        setSpin(s, kSpinTop); setDistance(s, kDistMin); setFov(s, kFovMax);
        s.pitch = camDiscPitch(s, kDistMin, 1);
        s.glare = true; s.allLight = false;
    } else if (id == "kerr_horizon_360") {
        setSpin(s, kSpinTop);
        setOuter(s, kOuterMax);
        gasAllOn(s, true);
        setDistance(s, kDistMin);
        setFov(s, kFovMax);
        s.glare = true; s.allLight = false;
    } else if (id == "kerr_dolly_radii") {
        setSpin(s, kSpinTop); setDistance(s, kDistMax);
        s.discRetro = true; s.showRadii = true;
        gasAllOn(s, true);
    } else if (id == "kerr_equations_ink") {
        setSpin(s, 0.9); setDistance(s, 10); setFov(s, 60);
        s.pitch = 80 * kPi / 180;
        s.eqPaper = true;
        gasAllOn(s, true);
    } else if (id == "kerr_all_light") {
        s.allLight = true;
        setDistance(s, 20); setFov(s, 90);
        s.pitch = 80 * kPi / 180;
        setSpin(s, 0.9);
    } else if (id == "kerr_moving_gas") {
        setDistance(s, 10); setFov(s, 60);
        s.pitch = 80 * kPi / 180;
        setSpin(s, 0.9);
        gasAllOn(s, true);
    } else if (id == "kerr_resize") { setSpin(s, 0.9); gasAllOn(s, false); }
    else if (id == "static_spin") { setSpin(s, 0.9); s.glare = true; s.allLight = false; s.gasMoving = false; }
    else if (id == "live_gas") { setSpin(s, 0.9); s.glare = true; s.allLight = false; gasAllOn(s, false); }
    else { ok = false; s = settingsDefaults(); }
    return s;
}

}  // namespace blackhole
