// Black Hole Lab (0.55.0): the lab's settings, its camera and its readout, as plain data and pure functions (no graphics; blackhole_view.cpp draws,
// ui/shell_blackhole.cpp has the panel). Every number the readout shows comes from the physics module (kerr.h, schwarzschild.h, presets.h); nothing
// here is a formula of its own except unit changes (metres to km and AU, radians to degrees).
//
// The camera is held at a fixed distance in units of the hole's own length GM/c^2 (not falling, not orbiting). Without spin it hovers: a static observer.
// Round a spinning hole it is a FIDO (zero angular momentum observer, J15 (A.3)): held at this distance and turned round with the space at the rate omega.
// 0.84.0: its own shift of colour and brightness is drawn (heldCameraShift below). It always looks at the hole, which
// stays in the middle of the picture. Turning moves the camera round the hole: the sky behind it changes, the hole stays put (yaw and pitch of the
// night sky's projection, orbit/sky.h skyScreen). The field of view is the angle across the picture's height.
// Settings file: the prefix "blackhole." (app/prefs.h), one key each; a bad value keeps the default.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "blackhole/disc.h"
#include "blackhole/looks.h"
#include "blackhole/schwarzschild.h"
#include "blackhole/tone.h"

namespace blackhole {

constexpr int kLabIndex = 3;               // AppState::lab (0.55.0: Orbit 0, Atom 1, Molecule 2, Black Hole 3; app::labName)

// The camera's distance, in GM/c^2. The closest is the closest distance the module's closed forms are tested at against the ray integrator
// (tests/test_blackhole.cpp testIntegratorVsClosed: 2.2 M); the farthest is where the shadow is 0.6 degrees across.
// 0.70.0: the starting view, 50 GM/c^2 and 45 degrees, 80 degrees from the disc's axis (100 from its north: the disc below, its image over the top of
// the shadow), turned towards the galactic centre: picked from 5 distances x 3 fields of view x 3 tilts rendered (REPORT 0.70.0): the shadow about a
// quarter of the picture's height, the disc and its image over the shadow both in view. Until 0.69: 20 GM/c^2 and 90 degrees, inside the disc.
constexpr double kDistMin = 2.2, kDistMax = 1000, kDistDefault = 50;
// the pitch (the camera's angle from the spin axis) stays 0.01 rad from each pole: straight up or down the view's roll would be undefined
constexpr double kPitchMin = 0.01, kPitchMax = 3.14159265358979323846 - 0.01;
constexpr double kTiltDefaultDeg = 100;    // the camera's angle from the disc's (the sky frame's z) axis
constexpr double kFovMin = 10, kFovMax = 360, kFovDefault = 45;     // degrees across the picture's height (above 180: a fisheye; the corners reach at most pi from the middle)
constexpr double kMassMin = 1, kMassMax = 1e11;                      // Suns: the range of the slider (the picture does not depend on it)

// 0.55.1, the gas disc (disc.h). The feeding rate as L / L_Edd, inside the range where the thin-disc model applies (kThinMin..kThinMax, disc.h: YN 4.2.1, AF 6);
// its default 0.1 L_Edd is the plan's (section 2: inside YN's range). The outer edge in GM/c^2: the model leaves it free (PT section II); the default 30 is where
// L79 p. 233 says most of the light comes from inside of ("between the inner edge r = 6M and r ~ 30M ... the 'living core'"). The exposure: the screen's white as
// a multiple of the Sun's surface in visible light (log10), automatic = the brightest part of the disc in the picture is drawn at full brightness.
// The third preset, "A feeding black hole (model)": the disc on and 10^8 Suns, inside AF section 1's quasar range (10^6 to 10^9 Suns) where YN section 1 says
// luminous AGNs are modelled as thin discs; of AF's two ranges (about 10 Suns, and quasars) the quasar's gives the cooler disc (about 7 x 10^4 K at 0.1 L_Edd),
// whose visible light is the larger share of its light.
constexpr double kFeedDefault = 0.1;
// 0.58.0: the outer edge's default (and the feeding preset's) and top, 2000 GM/c^2 = 1000 Schwarzschild radii: J. Goodman, MNRAS 339, 937 (2003),
// arXiv:astro-ph/0201001 (data/blackhole/arxiv/astro-ph_0201001_goodman2003.extract.txt): its abstract, "thin disks may not exist beyond a thousand Schwarzshild
// radii or so (0.01 parsec)", and section 1: the Toomre Q "falls to unity at a distance r ~ 10^-2 pc from a central black hole of mass 10^8 M_sun accreting at the
// Eddington rate" (beyond it the disc's own gravity breaks it up). Until 0.57 the default was 30 (L79's "living core", above): a cut, not the disc's end.
// The same Page-Thorne flux all the way out: the disc fades by its own physics (T ~ r^-3/4 far out), no fade is added.
constexpr double kOuterMin = 7, kOuterMax = 2000, kOuterDefault = 2000;
constexpr double kFeedingMass = 1e8;
constexpr const char* kFeedingKey = "feeding";
constexpr const char* kFeedingName = "A feeding black hole (model)";
// The disc's plane: a chosen reference plane, the plane of the Earth's orbit (the ecliptic) of the sky behind: its axis is the sky frame's z (orbit/sky.h);
// the gas goes round anticlockwise seen from the north (as the planets do). Neither is measured: the guide says so.

struct Settings {
    std::string preset = "sgra";           // "sgra", "m87", "feeding", or "" (the user's own mass)
    double massSun = 0;                    // set from the preset when the lab is made (settingsDefaults)
    double dist = kDistDefault;            // GM/c^2
    double fovDeg = kFovDefault;
    double yaw = 0, pitch = 0;             // the view (orbit/sky.h skyScreen's angles), radians
    bool bend = true;                      // gravity bends light (off: the plain sky, to compare)
    bool skyOurs = true;                   // the sky behind: ours (the Gaia map and the catalogue stars) or black
    bool eqPaper = false;                  // 0.101.0: visual skin: warm off-white paper with the lab's real equations bent by the hole (monochrome black-ink disc when disc is on)
    bool disc = false;                     // 0.55.1: the gas disc (model)
    double feed = kFeedDefault;            // L / L_Edd
    double outer = kOuterDefault;          // the disc's outer edge, GM/c^2
    bool expAuto = true;                   // exposure: automatic, or expEV
    double expEV = 0;                      // 0.70.0: your choice, in photographic stops brighter (+) or darker (-) than automatic (tone.h kEvMin..kEvMax); back to 0
                                           // when the preset, the look or the disc changes. (Until 0.69: an absolute screen's white, kept across presets.)
    double spin = 0;                       // 0.55.2: a / M, 0 .. kSpinTop (spin_sky.h); 0 is exactly the non-spinning hole of 0.55.1 (its closed forms)
    Look look = Look::Real;                // 0.55.3 (looks.h). 0.100.2: Real is the only look (the Film look was removed)
    // 0.55.4 (light.h), only while the disc is on and the look is Real: the sky beside the disc on the disc's own exposure (trueSky; off: Shown, today's
    // picture) and the eye's glare (on by default; off: 0.55.3's picture)
    bool trueSky = false;
    bool glare = true;
    // 0.58.0, Real only: "Light": What an eye sees (false, the default: the visible light by the CIE observer) or All light (true: each point's brightness the
    // total light of all wavelengths, disc.h allLightLinear; its colour the eye's). All light is not an eye's picture: no glare, the sky beside the disc as Shown.
    bool allLight = false;
    // 0.72.0 (gas.h; PLAN_MOVINGGAS.md; owner's choice of 17 Nov 2026): the moving gas, while the disc is drawn. gasMoving off: 0.71's still
    // disc. gasRun: Pause / play. gasRate: seconds of the far clock per second on the screen (1: real time); gasRateAuto: set so that one turn of the innermost
    // gas takes kGasAutoSeconds on the screen at the hole shown (the start; any choice of the rate ends it, a preset starts it again). gasClump, gasPattern:
    // the clump (BL06) and the disc's streaks (0.79.0, gas.h; 0.72-0.78: SKH06 patches), both labelled models; gasClumpR: the clump's orbit (GM/c^2, at least the disc's inner edge)
    bool gasMoving = true, gasRun = true, gasRateAuto = true, gasClump = true, gasPattern = true;
    double gasRate = 1, gasClumpR = 8;
    // 0.109.0: the gas disc's direction. discRetro: the gas orbits against the hole's spin (retrograde). It counts only while spin > 0 (at spin 0 there is
    // no "against"; the switch is hidden and the picture is the prograde one bit for bit). showRadii: the special radii drawn over the picture (specialRadii).
    bool discRetro = false, showRadii = false;
    // 0.113.0: which clock the moving gas's rate paces. false: the far clock (r -> infinity, Boyer-Lindquist t) ticks at gasRate. true: the hovering camera's
    // own clock ticks at gasRate, so the far clock and the gas run 1 / alpha as fast (gasTickClocks).
    bool gasPaceCam = false;
    bool operator==(const Settings& o) const;
};
Settings settingsDefaults();               // Sagittarius A*, the starting view (kDistDefault, kFovDefault, kTiltDefaultDeg, towards the galactic centre), bending on, our sky
void resetView(Settings& s);               // distance, field of view and turn back to the defaults (mass, preset, bending and sky stay)
bool applyPreset(Settings& s, const std::string& key);   // mass from presets.h, the disc off; "feeding": kFeedingMass, the disc on, the starting view (0.70.0); false if unknown
void setFeed(Settings& s, double lEdd);    // clamps to kThinMin..kThinMax
void setOuter(Settings& s, double r);      // clamps to kOuterMin..kOuterMax
void setExposure(Settings& s, double stops);    // manual (0.70.0: stops from automatic): clamps, expAuto off
double exposureStops(const Settings& s);   // 0 when automatic, else expEV
void setDisc(Settings& s, bool on);        // 0.70.0: the disc on or off; a change sets the manual exposure back to 0 stops
// 0.109.0: THE DISC'S SIGNED SPIN. A disc orbiting against the spin round a hole of spin +a is the mirror image (phi -> -phi) of a disc orbiting with
// the spin round a hole of spin -a (the Kerr metric changes only by a -> -a under phi -> -phi, J15 (A.1)). So every number of the gas that does not
// depend on its direction (r_ms, E, |L|, |Omega|, F(r), T(r), h(r), the efficiency, the returning light) is the prograde formula at aSigned = -a: the
// signed spin a* of Page & Thorne (1974) (15k)-(15n), the lower sign of BPT (2.12)-(2.21). The gas's direction is the sign: Omega = sgn / (r^(3/2) + aSigned),
// sgn = -1 against the spin (BPT (2.16), lower sign). The hole's spacetime (horizon, frame dragging, rays, shadow) stays at +a.
bool discRetroOn(const Settings& s);         // discRetro and spin > 0
double discSpin(const Settings& s);         // aSigned: -spin when discRetroOn, else spin
inline double discSign(const Settings& s) { return discRetroOn(s) ? -1.0 : 1.0; }
void setSpin(Settings& s, double a);       // 0.55.2: clamps to 0 .. kSpinTop (the presets set 0: the real holes' spin is not measured)
void setMass(Settings& s, double massSun); // clamps; the preset is dropped unless the mass is the preset's own
// 0.72.0: the moving gas's rate (log slider kGasRateMin .. kGasRateMax: from 10^-6 of real time, for a 1-Sun hole whose innermost orbit is a tenth of a
// millisecond, to 10^7, for 10^11 Suns whose takes a year); gasRateOf: the rate in use (the automatic one: one innermost turn in kGasAutoSeconds)
constexpr double kGasRateMin = 1e-6, kGasRateMax = 1e7, kGasAutoSeconds = 20, kGasClumpRMax = 30;
double gasRateOf(const Settings& s);
void setGasRate(Settings& s, double rate); // clamps; the automatic rate ends
double gasRateToSlider(double rate);
double sliderToGasRate(double t);
double gasClumpRadius(const Settings& s);  // gasClumpR, at least the shown disc's inner edge and at most its outer
bool gasOn(const Settings& s);             // the moving gas is drawn: the shown disc on, bending on, gasMoving, the clump or the patches
// 0.101.1: the Equations paper's clock: its disc ink orbits and its horizon ink turns (shown eqPaper, bending on, the disc or a spin), moving gas or not
bool paperClockOn(const Settings& s);
void gasTick(const Settings& s, double dt, double& T);   // T (GM/c^3) on by dt seconds of the screen at gasRateOf while gasOn or paperClockOn, and gasRun
// 0.102.1: accumulated proper-time clocks (seconds) integrated over dt using the current instantaneous rates so moving the camera or clump never causes a clock jump.
// 0.113.0: gasTickClocks paces either clock (Settings::gasPaceCam). Paced by the far clock: dFar = dt gasRateOf, dCam = dFar alpha. Paced by yours:
// dCam = dt gasRateOf, dFar = dCam / alpha. Both: dClump = dFar qc, T += dFar / (GM/c^3).
// camRateOf: the camera's alpha (cameraClockRate at shown dist, spin, camTheta(pitch)), never below kCamRateFloor. The smallest alpha the controls reach is
// (1 - 2/kDistMin)^(1/2) = 0.3015 (spin 0, any theta; a larger spin gives a larger alpha at kDistMin: tests/test_blackhole.cpp testClockPacing0113),
// so the floor only guards a distance the controls never reach (1 / alpha at most 3.32 in reach).
constexpr double kCamRateFloor = 0.25;
double camRateOf(const Settings& s);
struct GasClocks { double far = 0, clump = 0, cam = 0; };
GasClocks gasClocksAt(const Settings& s, double T);
void gasTickClocks(const Settings& s, double dt, double& T, GasClocks& c);
// 0.55.3, the look (looks.h). shown: the settings the picture and the readout use (0.100.2: s itself, Real is the only look).
void setLook(Settings& s, Look l);
Settings shown(const Settings& s);
// 0.55.4: whether the true exposure and the eye's glare are drawn: Real, the disc on and bending on (the true sky also needs our sky)
bool trueSkyOn(const Settings& s);
// 0.102.1: in True brightness mode, do not cap gravitationally magnified stars at the brightest catalogue star (Sirius).
inline double starImageMag(const Settings& s, double mag, double cap) { return trueSkyOn(s) ? mag : (mag < cap ? cap : mag); }
bool glareOn(const Settings& s);
bool allLightOn(const Settings& s);        // 0.58.0: Real, the disc on and allLight
void setDistance(Settings& s, double dist);
void setFov(Settings& s, double fovDeg);
double camTheta(double pitch);                             // 0.99.8: Boyer-Lindquist theta in (0, pi) for any wrapped 360-degree camera pitch
double wrapPitch(double pitch, double dir = 1.0);          // 0.99.8: wraps pitch into [0, 2 pi) and keeps it kPoleEps off the exact poles (0, pi)
void turn(Settings& s, double dYaw, double dPitch);       // 0.99.8: 360-degree orbit over both poles, hopping cleanly across the opaque disc
// 0.94.1, updated 0.99.8 (owner, 30 Nov 2026, DECISIONS.md): THE CAMERA STAYS OUTSIDE THE DISC'S THICKNESS, BUT CROSSES CLEANLY TO THE OTHER SIDE.
// Where the shown disc is (on, and the camera's distance from the axis R = dist |sin(pitch)| between its inner and outer edges), the camera never rests
// inside |z| < h(R) + kCamDiscMargin. Dragging into the disc hops cleanly from the top surface (+h + margin) to the bottom surface (-h - margin) and back.
// side: +1 above the plane (cos(pitch) >= 0), -1 below, 0 the side it is on now. camDiscPitch: the pitch in (0, pi) nearest the plane allowed on that side.
constexpr double kCamDiscMargin = 0.1;                      // GM/c^2: a stated margin above the surface (about a quarter of h at 20 GM/c^2 in the feeding preset)
double camDiscPitch(const Settings& s, double dist, int side);
bool keepOutsideDisc(Settings& s, int side = 0);           // true when the pitch was moved
bool cameraAtDisc(const Settings& s);                       // the camera is on that limit
void saveSettings(const Settings& s, std::map<std::string, std::string>& out);

// 0.82.0: the camera handles as the Orbit Lab's (orbit/camera_motion.h holds the shared numbers). A drag circles the camera round the hole at
// orbit::kTurnPerPoint rad a point, the same way as the Orbit Lab's for the same drag: right, the camera goes to its left; down, the camera goes down
// (orbit_view.cpp puts its camera at (sin yaw sin pitch, cos yaw sin pitch, cos pitch) with its picture turned half a turn from this lab's, so its yaw
// and pitch go up where these go down). On release the turn keeps its speed, fading (none with Reduce motion); a press stops it. The wheel and + -
// move the camera in eased steps (orbit::kWheelZoomSeconds, eased in ln distance) that end exactly where 0.81.0's 15 % jump ended.
// The camera still hovers at each place it is put (J15 (A.3)): this is how the view is moved, not a moving camera. Not saved.
struct CameraMotion {
    bool pressed = false;                  // a press on the picture is held
    double vYaw = 0, vPitch = 0;           // the turn's speed (rad/s): while pressed the drag's, after release the coasting one
    double turnYaw = 0, turnPitch = 0;     // the turn the drag made since the last tick
    bool turned = false;
    double heldYaw = 0, heldPitch = 0;     // the view after the last tick (a change by someone else stops the coasting)
    bool zoomOn = false;                   // an eased step of the distance
    double zoomFrom = 0, zoomTo = 0, zoomS = 0, zoomLast = 0;   // GM/c^2 (zoomLast: the distance the step set last; a change by someone else stops it)
};
constexpr double kNotch = 1.15;            // a wheel notch or a key: 15 % of the distance (0.55.0)
void dragTurn(Settings& s, CameraMotion& m, double dx, double dy);   // a drag of dx, dy points (y down)
void grab(CameraMotion& m);                // a press on the picture: a coasting turn stops
void release(CameraMotion& m, bool reduceMotion);   // the press ends
void stepDistance(Settings& s, CameraMotion& m, double notches, bool reduceMotion);   // + closer, - farther; at once with Reduce motion
void stopMotion(CameraMotion& m);          // Reset view, Escape, the benchmark: no coasting, no eased step (the view stays where it is)
void cameraTick(Settings& s, CameraMotion& m, double dt, bool reduceMotion);
bool cameraMoving(const CameraMotion& m);  // coasting or in an eased step
Settings loadSettings(const std::map<std::string, std::string>& in);
Settings loadSettings(const std::map<std::string, std::string>& in, const Settings& base);   // 0.96.0: a key the file does not have keeps base's value (the app: app/realistic.h freshBlackHole)    // unknown keys and bad values are ignored

// The log sliders: position 0..1 <-> value
double distToSlider(double dist);
double sliderToDist(double t);
double massToSlider(double massSun);
double sliderToMass(double t);
double feedToSlider(double lEdd);
double sliderToFeed(double t);
double outerToSlider(double r);
double sliderToOuter(double t);

// 0.55.1: the disc's numbers for a picture (from disc.h): the physical disc of these settings and its edges (0.55.2: at the settings' spin, the gas orbiting with it)
DiscPhys discPhys(const Settings& s);
// 0.87.0 R11: the returning flux the disc is drawn with (returning.h): the Real look, the rule on and the spin's table made (else null: none yet)
const ReturnFlux* discReturn(const Settings& s);
DiscGeom discGeom(const Settings& s);
// 0.55.3: the light of the disc at r for a ray with shift g, Real: the thin disc's T(r) seen at g T (Riazuelo (53)),
// true colour. T, Tobs, rgb, Y of a DiscPixel (hit untouched).

// the disc's axis on the view frame (right, up, towards the camera) of a view with these yaw and pitch: the sky frame's z, (0, -sin pitch, cos pitch)
Vec3 discAxisView(const HoleView& v);
// One pixel of the picture through the disc's table (as the card draws it, in double): x is the pixel's angle from the shadow's edge, (dx, dy) the unit direction
// from the middle (right, up). The hit, its observed temperature and its colour (linear sRGB in units of the Sun's surface luminance).
struct DiscPixel { DiscHit hit; double T = 0, Tobs = 0; std::array<double, 3> rgb{0, 0, 0}; double Y = 0; double fcol = 1, mu = -1, limb = 1; };   // 0.87.0: fcol, mu, limb (discLight)
DiscPixel discPixel(const DiscTable& t, const Settings& s, const HoleView& v, double X, double Y, bool light = true, bool plane = false);   // light false: the hit only
// 0.79.0: the same with the disc's geometry given (discGeom(s), made once for many pixels); plane above: the crossing of the plane even where the surface is drawn
DiscPixel discPixelG(const DiscTable& t, const Settings& s, const DiscGeom& g, const HoleView& v, double X, double Y, bool light = true);
// 0.79.0: the disc's thickness table (disc.h heightTable) for these settings: where discThickDrawn; null otherwise. Kept for the last 64 discs.
const HeightTable* discHeight(const Settings& s);
// 0.86.0: the disc is drawn at its calculated thickness: the Real look (0.95.0: at every spin, kerr_closed.h "THE DISC'S SURFACE"; 0.86.0 to 0.94: spin 0
// only).
bool discThickDrawn(const Settings& s);
// 0.86.0: the words that say which shape the disc is drawn with, so they follow the picture (tests/test_blackhole.cpp testDiscWords):
//   discShapeWords: the disc's shape in "What is real in this picture" (Real look); discEdgeOnWords: the caption when the camera is exactly in the disc's plane;
//   discThicknessWords: the Disc section's caption under the thickness numbers (Real look).
std::string discShapeWords(const Settings& s);
std::string discEdgeOnWords(const Settings& s);
std::string discThicknessWords(const Settings& s);
// 0.55.3: the light of the disc at r for a ray with shift g, Real: the thin disc's T(r) seen at g T (Riazuelo (53)),
// true colour. Sets T, Tobs, rgb and Y (the hit is left as it is).
// 0.87.0 (disc.h, THE DISC'S REAL LIGHT): Real: T(r) includes the returning light (R11), the colour is f^-4 of a black body at g f T (R9: Tobs = g f T, the
// colour temperature seen; T stays the effective temperature), times the limb-darkening factor at mu (R10). mu: the cosine of the angle from the disc's
// normal at which the gas sends this ray, in the gas's own frame (disc.h emissionCos); mu < 0: no direction (numbers that are not a pixel's): factor 1.
void discLight(const Settings& s, double r, double g, double mu, DiscPixel& o);
inline void discLight(const Settings& s, double r, double g, DiscPixel& o) { discLight(s, r, g, -1.0, o); }
// 0.87.0: the same from the gas's own effective temperature T (K) in place of T(r) (the moving gas: T x its factor^(1/4)); Real only
void discLightT(const Settings& s, double T, double g, double mu, DiscPixel& o);
// 0.84.0: THE CAMERA'S OWN SHIFT, drawn. The lab's camera is held at a fixed distance (not falling, not orbiting). Without spin it is a static observer;
// round a spinning hole it is a FIDO (J15 (A.3)): held at this distance and carried round by the turning space at the rate omega. A ray with axial angular
// momentum b per unit energy (p_t = -1) reaches it at f_c/f' = (1 - b omega) / alpha over the frequency sent at rest far away (J15 (A.16) with beta = 0;
// kerr.h hoverShift). At spin 0 that is (1 - 2M/r)^(-1/2) for every ray; with spin it changes across the picture with each ray's b.
// Exact for that camera.
double heldCameraShift(const Settings& s, double b);
// the disc's light as the camera sees it: discLight at g x heldCameraShift(s, b), g against far away (Riazuelo (53): the colour temperature g f T; a black
// body stays a black body, so its whole light goes up by f^4 and the eye's light as the black body's at that temperature, R19 (52))
void discLightSeen(const Settings& s, double r, double g, double b, double mu, DiscPixel& o);
inline void discLightSeen(const Settings& s, double r, double g, double b, DiscPixel& o) { discLightSeen(s, r, g, b, -1.0, o); }
// 0.87.0 R10: the emission angle's cosine (disc.h emissionCos) round a spinning hole, for the ray the held camera sees at th from the hole's direction and
// azimuth chi (spin.h lookAt): its Carter constant q by KerrBL::launch at the camera (J15 (A.12); the shaders do the same in single precision, kKerrFS
// emitCosK, kKerrSkyFS from traceRay's q); g the disc's own shift (without the camera's), r the crossing's radius
// 0.110.0: sd on the surface (spin_sky.h SpinDisc surf): the tilted surface's angle (disc.h surfaceEmissionCos, dh/dR from the disc's height table)
struct SpinDisc;
double spinEmissionCos(const Settings& s, double th, double chi, double g, double r, const SpinDisc* sd = nullptr);
// a catalogue star seen by the camera at factor f (0.115.0): its spectrum is the Pickles (1998) dwarf spectrum of its B-V (orbit/star_spectra.h; until 0.114.0
// a black body at the Ballesteros eq. (14) temperature, too cool for B and O stars), seen as S_f(lambda) = f^5 S(f lambda) (I_nu / nu^3 invariant; outside
// Pickles' measured 1150-24950 A a Planck tail at the template's Teff: f above 3.0 takes part of the visible from the red tail, above 6.9 all of it).
// Its colour: unit-Y linear sRGB and sRGB bytes (largest channel 255) of S_f under the CIE 1931 observer; its V light by the eye's light Y of S_f over that
// of S (vRatio; dmag = -2.5 log10 vRatio: Y stands for V, as before); its whole light by f^4 (boloRatio, exact for any spectrum). f = 1: the catalogue's
// dot, unchanged (orbit::skyData's bucket colours are the same numbers).
struct StarSeen { std::array<int, 3> rgb{0, 0, 0}; std::array<double, 3> linearRgb{1, 1, 1}; double vRatio = 1, boloRatio = 1, dmag = 0; };
StarSeen starSeen(double bv, double f);                 // direct: the CIE sums of the shifted spectrum (the reference)
StarSeen starSeenBucket(int bucket, double f);          // the sky bucket's star (orbit::bucketBV) from a table made once (lab.cpp; within 1e-4 of starSeen)
void starSeenWarm();                                    // starts that table on a worker below normal priority (main.cpp, at start-up: about 75 ms on 4 cores)
// 0.98.3 (28 Nov review): a star image is drawn when its magnitude after the camera's shift is within the catalogue's faint end: mag + dmag <= kImageMagLimit.
// The lens search (starImagesFast, SpinSky::images) is cut before the shift at kImageMagLimit - dmag, so an image brightened by the blueshift (dmag < 0)
// is not dropped first (until 0.98.2 it was cut at kImageMagLimit before the shift).
inline double imageLimitBeforeShift(double dmag) { return kImageMagLimit - dmag; }
inline bool imageSeen(double mag, double dmag) { return mag + dmag <= kImageMagLimit; }
// The picture's brightest part of the disc (sampled every `step` pixels): its visible brightness Y and its largest linear sRGB channel, both in units of the Sun's surface
// (0.58.0: in All light (allLightOn) both are the total light against the Sun's surface's total light, disc.h bolometricVsSun)
// 0.70.0: logAvg, Reinhard et al.'s log-average of the samples' Y (tone.h, delta = kToneDelta x brightY); k and lw: Real's exposure (L = k Y, the burn-out white
// lw = k brightY; tone.h toneExposure at exposureStops). white: the screen's white in units of the Sun's surface for the faint light, which the curve shows
// linearly (1 / k, the stars' true exposure, light.h).
struct DiscLook { double brightY = 0, brightMax = 0, white = 1; bool any = false; double logAvg = 0, k = 0, lw = 0; };
DiscLook discLook(const DiscTable& t, const Settings& s, const HoleView& v, double W, double H, int step = 4);   // (the light from disc.h's tables: *Fast)
// white, k and lw of L from its brightY, brightMax and logAvg (the card's read-back too); false: nothing to expose by (L keeps white, k and lw)
bool finishLook(DiscLook& L, const Settings& s);

// The view for a picture of W x H pixels with the hole at (cx, cy): K from the field of view (at most so that every corner is within pi of the middle)
HoleView holeView(const Settings& s, double W, double H, double cx, double cy);
// 0.82.0 (moved from the Camera section's caption): the shadow covers the whole W x H picture round (cx, cy): its half-height (spin: readout's, latest as
// there; spin 0: shadowAngle) times holeView's K reaches the farthest corner. Bending off: no shadow.
bool shadowFillsPicture(const Settings& s, double W, double H, double cx, double cy, bool latest = false);

// What the readout shows. All from the module: gravRadiusM (presets.h), horizon (kerr.h, BPT (2.6)), shadowAngle (Synge, Perlick & Tsupko (7)),
// hoverClockRate, hoverBlueshift, hoverBrightening, shadowSkyFraction (schwarzschild.h), shadowDiameterMuas and the measured rings (presets.h).
struct Readout {
    double massSun = 0, rgM = 0;               // the mass and its GM/c^2 in metres
    double horizonM = 0;                       // GM/c^2
    double horizonKm = 0, horizonAU = 0;
    double dist = 0, distKm = 0, distAU = 0;   // the camera's distance
    double shadowDeg = 0;                      // the shadow's diameter on the camera's sky
    double skyShare = 0;                       // the share of the whole sky it covers
    double clockRate = 0;                      // the camera's clock against one far away (1 hour far away = clockRate hours here)
    double blueshift = 0, brightening = 0;     // the starlight's frequency and brightness factors (not drawn)
    double photonOrbitM = 0;                   // the prograde circular photon orbit, in the disc's plane (kerr.h photonOrbit(spin, true); 3 M at spin 0, where inside it the shadow covers more than half the sky)
    bool hasPreset = false;
    std::string presetName;
    double earthShadowMuas = 0, ringMuas = 0, ringErr = 0, presetDistPc = 0;
    // 0.55.1, the disc (when on): its inner edge (r_ms; nothing shines inside it), the hottest ring (in the gas's own frame) and where, the efficiency,
    // the light in watts (feed x L_Edd), and the hottest ring's visible brightness against the Sun's surface
    bool disc = false, realPreset = false;     // realPreset: Sagittarius A* or M87*, which have no such disc
    double rIn = 0, rInKm = 0, rOut = 0, tHot = 0, rHot = 0, rHotKm = 0, efficiency = 0, lumW = 0, feed = 0, hotVsSun = 0;
    double fcolHot = 1;                      // 0.87.0 R9: the colour-correction factor at the hottest ring (disc.h colourCorrection; 1 when off)
    double retShare = -1;                    // 0.87.0 R11: the returning flux over the disc's own at the hottest ring; -1: its table not made yet (or off)
    double torqueShare = 0;                  // 0.110.0: the returning light's torque there, F* (f_g - f_g0) over the disc's own flux (returning.h; <= 0 outside r_in)
    // 0.55.2, spin: the spin; the shadow's width (left-right) and height (up-down) on the camera's sky by the closed test (spin.h shadowEdge) and the share of the
    // sky inside its edge; the camera (a FIDO, J15 (A.3)) is carried round the axis by the dragged space at omega (J15 (A.2)): one turn in dragDays days of
    // far-away time (2 pi / omega, in GM/c^3 times the mass's GM/c^3); the disc's inner edge, efficiency and hottest ring above are at this spin.
    double spin = 0, shadowWideDeg = 0, shadowHighDeg = 0, omega = 0, turnSeconds = 0;
    // a real hole's shadow seen from Earth at this spin, the spin axis at the camera's latitude to the line of sight: GLb's critical curve (55) across and up-down
    // (in GM/c^2) times the preset's GM/c^2 over its distance, in microarcseconds
    double earthWideMuas = 0, earthHighMuas = 0;
    // 0.55.3: the look; the disc's drawn edges (rIn and rOut above)
    Look look = Look::Real;
    double discEdgeIn = 0, discEdgeOut = 0;
    // 0.109.0: the gas orbits against the spin (discRetroOn); rIn, tHot, efficiency above are then the retrograde disc's (discSpin)
    bool retro = false;
    double photonOrbitRetroM = 0;            // the retrograde circular photon orbit (kerr.h photonOrbit(spin, false); 3 M at spin 0)
};
// latest (0.67.0; the panels): a spinning hole's shadow size from a worker (the last finished one, a few frames behind while spin, distance or tilt move;
// the same numbers once it has caught up); false: worked out at once (the tests, the Data panel)
Readout readout(const Settings& s, bool latest = false);
// 0.109.0: a far observer's view of the shadow at inclination thetaO (0 < thetaO < pi) and spin a > 0: the critical curve's extent on the screen in GM/c^2
// (S. E. Gralla, A. Lupsasca, PRD 101, 044031 (2020) ("GLb") (38)-(40), (55)): alpha from amin to amax, beta up to bmax (the readout's Earth view, the Data panel)
void farShadowExtent(double a, double thetaO, double& amin, double& amax, double& bmax);

// 0.109.0, "Show special radii": circles of the equatorial plane drawn where the camera sees them (their direct image, lensed by the exact rays of
// kerr_closed.h traceClosed: the first crossing of the plane at that radius), and the shadow's edge (spin.h shadowEdge; spin 0: shadowAngle).
// Kinds: the shadow's edge (the event horizon's shadow), the equatorial ergosphere r = 2M (BPT (2.7) at theta = pi/2; spin > 0), the circular photon
// orbits (BPT (2.18): one at spin 0, with and against the spin at spin > 0), and the disc's innermost stable orbit (discInner(discSpin)).
// Each curve: points (psi, chi) on the camera's sky (the angle from the hole's direction and the azimuth from e_theta, spin.h lookAt), NaN-free;
// a curve may be open (no image where the rays miss that radius). radiiScreen turns them into points of the picture (as spinPixelExact's chi).
enum class RadiusKind { Shadow, Ergo, PhotonPro, PhotonRetro, Photon, Isco };
struct RadiusCurve { RadiusKind kind = RadiusKind::Shadow; double r = 0; std::vector<double> psi, chi; };
constexpr int kRadiiChi = 96;                // azimuths per curve (a choice: under a degree of the curve's angle per segment at the default view)
std::vector<RadiusCurve> specialRadii(double spin, double aDisc, double dist, double thetaCam);
std::vector<RadiusCurve> specialRadiiLatest(const Settings& s);   // the same from a worker (the last finished set; empty until the first)
bool specialRadiiReady(const Settings& s);                         // the set for these settings is made (the benchmark's response.blackhole_radii waits for it)
void radiiScreen(const HoleView& v, double psi, double chi, double& X, double& Y);
const char* radiusName(RadiusKind k);

}  // namespace blackhole
