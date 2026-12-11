// Black Hole Lab (0.55.1): the thin gas disc (plan section 2, step 2). Physics only, no graphics, double precision. Units: G = c = 1, lengths in M.
// Every formula below was read from the paper's page (the scans in the private sources repo, data/blackhole/scans) or its PDF text (data/blackhole/arxiv).
//
// THE GAS. The standard thin disc of Novikov & Thorne as written by D. N. Page, K. S. Thorne, ApJ 191, 499 (1974) ("PT"): gas on circular orbits in the
// equatorial plane, all heat radiated from the two faces where it is made, no torque at the innermost stable orbit, nothing emitted inside it (PT section II).
//   Flux out of EACH face, measured by the gas:  F(r) = (Mdot / 4 pi) e^-(nu + psi + mu) f,  e^(nu + psi + mu) = r                     PT (11b), (15d)
//   f = (3 / 2M) 1 / (x^2 (x^3 - 3x + 2a*)) [ x - x0 - (3/2) a* ln(x/x0) - 3 (x1 - a*)^2 / (x1 (x1 - x2)(x1 - x3)) ln((x - x1)/(x0 - x1))
//         - 3 (x2 - a*)^2 / (x2 (x2 - x1)(x2 - x3)) ln((x - x2)/(x0 - x2)) - 3 (x3 - a*)^2 / (x3 (x3 - x1)(x3 - x2)) ln((x - x3)/(x0 - x3)) ]   PT (15n)
//   x = (r/M)^(1/2), x0 = (r_ms/M)^(1/2) (PT (15k), kerr.h iscoPageThorne), x1, x2, x3 the roots of x^3 - 3x + 2a* = 0:
//   x1 = 2 cos(acos(a*)/3 - pi/3), x2 = 2 cos(acos(a*)/3 + pi/3), x3 = -2 cos(acos(a*)/3) (PT p. 502). a* = a/M > 0: the gas orbits with the hole's spin.
//   At a* = 0 the roots are sqrt(3), 0, -sqrt(3): x2 = 0 and its term is the limit (x2 - a*)^2 / x2 -> 0 (x2 ~ 2a*/3): the code drops a term whose root is 0.
//   J.-P. Luminet, A&A 75, 228 (1979) ("L79") prints the a = 0 case as (15): F = (3 M Mdot / 8 pi) / ((r* - 3) r*^(5/2)) [ r*^(1/2) - 6^(1/2)
//   + (3^(1/2)/3) Log{ ((r*^(1/2) + 3^(1/2))(6^(1/2) - 3^(1/2))) / ((r*^(1/2) - 3^(1/2))(6^(1/2) + 3^(1/2))) } ]  and states (p. 233) "The flux is maximum at
//   r* ~ 9.55, for which (8 pi / 3 M Mdot) F_max ~ 1.146 10^-4". The printed factor 3^(1/2)/3 is a misprint: PT (15n) at a* = 0 gives 3^(1/2)/2, and only
//   3^(1/2)/2 reproduces L79's own maximum (tests/test_blackhole.cpp testDiscFlux). luminetFlux takes the factor as an argument so the test can show both.
//   The total light (energy at infinity, both faces): PT (30), (31a) [Mdot E - 2 pi r W Omega],r = 4 pi r F E with the torque W = 0 at r_ms, so
//   Int_{r_ms}^{inf} 4 pi r F E dr = Mdot (1 - E(r_ms)): the efficiency 1 - E(r_ms) (a conservation law; tested by quadrature).
//   The orbits: E/mu = (r^(3/2) - 2M r^(1/2) +- a M^(1/2)) / (r^(3/4) (r^(3/2) - 3M r^(1/2) +- 2a M^(1/2))^(1/2)),
//   L/mu = +-M^(1/2) (r^2 -+ 2a M^(1/2) r^(1/2) + a^2) / (r^(3/4) (...)^(1/2)), Omega = +-M^(1/2) / (r^(3/2) +- a M^(1/2))
//   (J. M. Bardeen, W. H. Press, S. A. Teukolsky, ApJ 178, 347 (1972) ("BPT") (2.12), (2.13), (2.16); upper sign: with the spin). At r_ms BPT (2.20) holds with
//   equality: 1 - E^2 = (2/3)(M/r_ms) (a check).
//
// IN NUMBERS. M. A. Abramowicz, P. C. Fragile, Living Rev. Relativ. 16, 1 (2013), arXiv:1104.5499 ("AF") section 5.3: F = [7 x 10^26 erg cm^-2 s^-1] (m^-1 mdot)
//   r*^-3 B^-1 C^-1/2 Q with m = M/M_sun, mdot = Mdot c^2 / L_Edd, and its footnote 3: L_Edd = 1.2 x 10^38 M/M_sun erg/s. F. Yuan, R. Narayan, Annu. Rev. Astron.
//   Astrophys. 52, 529 (2014), arXiv:1401.0586 ("YN") footnote 1: L_Edd = 4 pi G M c / kappa_es, kappa_es "usually taken to be 0.4 cm^2 g^-1"; Mdot_Edd = 10 L_Edd / c^2
//   = 1.39 x 10^18 (M/M_sun) g s^-1. The app computes L_Edd by YN's formula with the Sun's GM (orbit/units.h, JPL DE440) and checks both reviews' numbers.
//   Restoring G and c, PT's F in W/m^2 is Mdot c^2 / r_g^2 times the M = 1, Mdot = 1 value (r_g = GM/c^2).
//   Temperature: each face a black body, sigma T^4 = F (plan section 2; YN section 1: "the gas is optically thick and radiates thermal blackbody-like radiation";
//   T in "the range 10^4 - 10^7 K" depending on the mass). sigma = 2 pi^5 k^4 / (15 h^3 c^2) from the exact SI h, k, c (CODATA 2018 and 2022: exact).
//   Where the model applies, as a share of L_Edd: YN section 4.2.1: the thin-disc (soft, thermal) state "is found at luminosities down to ~1.5% L_Edd"; AF section 6:
//   "At some luminosity (L ~ 0.3 L_Edd), however, ... advection", beyond which "the standard, thin disk approach can no longer be applied". So 0.015 to 0.3.
//
// WHERE A RAY MEETS THE DISC (the lab's hovering camera at rO, plan step 2 item 3). The ray seen at angle psi from the outward radial direction moves in the plane of
//   e_r and its look direction; followed back from the camera it sweeps the angle phi from e_r towards t (schwarzschild.h). Its u = 1/r obeys Binet's form of
//   L79 (3), (du/dphi)^2 = 2M u^3 - u^2 + 1/b^2, i.e. d^2u/dphi^2 = 3M u^2 - u, with u(0) = 1/rO and du/dphi(0) = -u0 (1 - 2M u0)^(1/2) cot(psi)
//   (from b = rO sin psi / (1 - 2M/rO)^(1/2), schwarzschild.h cameraImpact). It ends at u = 0 (it came from the far sky; the swept angle is then the closed form
//   bendFromCamera's dphi, tested) or at u = 1/(2M) (the horizon). Integrated here in double precision by an embedded Runge-Kutta pair (Dormand-Prince 5(4)) with
//   a relative error per step of 1e-13: the reference. Its crossings of the disc's plane are where the unit position cos(phi) e_r + sin(phi) t is
//   perpendicular to the disc's axis N: phi_k = phi_0 + k pi, phi_0 in (0, pi]. The disc is opaque: the first crossing with r_in <= r <= r_out is what is seen.
//   Checked against L79's isoradials (direct and secondary image, (5), (10), (12), (13)) for a far camera and against the ray integrator (geodesic.h) close in.
// THE SHIFT. A photon of axial angular momentum L_z (per unit energy at infinity) from gas on a circular orbit arrives with g = 1 / (1 + z) = 1 / (u^t (1 - Omega L_z))
//   (L79 (16): E_em = p_t u^t (1 + Omega p_phi / p_t); at a = 0 u^t = (1 - 3M/r)^(-1/2), Omega = (M/r^3)^(1/2), so (19): 1 + z = (1 - 3M/r)^(-1/2) (1 + (M/r^3)^(1/2)
//   b sin theta0 sin alpha) for a far observer). This g is against a clock at rest far away; the held camera's own factor (kerr.h hoverShift; lab.h heldCameraShift)
//   multiplies it. 0.84.0: drawn (until 0.83.0 a readout only): the colour temperature seen is g f T.
// WHAT THE EYE GETS. A black body at T seen with the shift g is a black body at g T (A. Riazuelo, IJMPD 28, 1950042 (2019) (53): T_obs = T / (1 + z); I_nu / nu^3 is
//   the same along a ray). Its colour and visible brightness by the rule of tools/star_colour.py: Planck's law at 1 nm steps from 360 to 830 nm under the CIE 1931
//   2-degree observer (render/cie1931_data.inc), XYZ to linear sRGB (IEC 61966-2-1). The visible brightness is the luminance Y (the ybar-weighted sum), compared with
//   the Sun's surface by the same rule at the Sun's effective temperature (orbit/sun_facts.h kSunTeffK).
#pragma once

#include <array>
#include <cmath>
#include <vector>

namespace blackhole {

// ---- the gas (aSigned: the spin a/M, negative when the gas orbits against it; this step draws 0) ----
double orbitEnergy(double r, double aSigned);       // BPT (2.12), E/mu
double orbitAngMom(double r, double aSigned);       // BPT (2.13), L/mu
double orbitOmega(double r, double aSigned);        // BPT (2.16)
double discInner(double aSigned);                   // r_ms (PT (15k) = BPT (2.21))
double discEfficiency(double aSigned);              // 1 - E(r_ms)
double ptF(double r, double aSigned);               // PT's f (15n), M = 1 (0 at and inside r_ms)
double discFlux(double r, double aSigned);          // F per face for Mdot = 1, M = 1: f / (4 pi r) (PT (11b), (15d))
double luminetFlux(double r, double logFactor);     // L79 (15) for Mdot = 1, M = 1, with the factor before Log given (sqrt(3)/2 correct, sqrt(3)/3 as printed)
double discLuminosity(double aSigned, double rOut); // Int_{r_ms}^{rOut} 4 pi r F E dr by quadrature (rOut = infinity allowed), Mdot = 1
double fluxMaxRadius(double aSigned);               // where F is largest (golden-section search to 1e-10)

// ---- in numbers (SI) ----
constexpr double kKappaEs = 0.04;                   // m^2/kg: YN footnote 1, 0.4 cm^2/g
constexpr double kThinMin = 0.015, kThinMax = 0.3;  // L / L_Edd where the thin-disc model applies (YN 4.2.1, AF 6)
double stefanBoltzmann();                           // W m^-2 K^-4
double eddingtonLuminosity(double massSun);         // W: 4 pi G M c / kappa_es (YN footnote 1)
double eddingtonRate(double massSun);               // kg/s: YN's Mdot_Edd = 10 L_Edd / c^2 (only to check YN's printed number)
struct ReturnFlux;
struct DiscPhys {                                   // a disc in numbers
    double massSun = 1e8, lEdd = 0.1, aSigned = 0;  // mass, L / L_Edd, spin
    const ReturnFlux* ret = nullptr;                // 0.87.0 R11 (returning.h): the returning flux; temperature() adds it (flux() stays the generated flux)
    double mdot() const;                            // kg/s: L = (1 - E(r_ms)) Mdot c^2 = lEdd L_Edd
    double fluxScale() const;                       // W/m^2 per unit of discFlux: Mdot c^2 / r_g^2
    double flux(double r) const;                    // W/m^2, per face
    double temperature(double r) const;             // K: (F / sigma)^(1/4); 0.87.0: ((F + F_o) / sigma)^(1/4) with the returning flux F_o (ret)
    double fluxOut(double r) const;                 // 0.87.0: W/m^2 sent per face: F + F_o
    double hottest(double* where = nullptr) const;  // the largest temperature and its radius (M)
    // 0.79.0: the true thickness (below): h (M) at r, radiation pressure only (hRad) and with the gas's pressure (height); 0 at and inside r_ms
    double heightRad(double r) const;
    double height(double r, double* gasShare = nullptr) const;   // gasShare: P_gas / P_tot there
};
// 0.79.0, THE DISC'S TRUE THICKNESS (PLAN_DISC.md section 2). Y. Zhu, S. W. Davis, R. Narayan, A. K. Kulkarni, R. F. Penna, J. E. McClintock, MNRAS 424, 2504
//   (2012), arXiv:1202.1530 ("Zhu") App. B, the one-zone vertical structure: (B1a) P_tot / h = rho Q h, (B1b) P_rad = a T^4 / 3 = F kappa Sigma / (4 c),
//   (B1c) W = 2 h alpha P_tot, (B1d) F = (3/4) Omega_k R_F W, R_F = (1 - 2/r + a^2/r^2) / (1 - 3/r + 2a/r^(3/2)), (B1e) P_tot = rho k T / mu + a T^4 / 3,
//   (B1f) Sigma = 2 h rho. Q = Omega_k^2 R_z (their (5), (7)), Omega_k = (GM/r^3)^(1/2), R_z = (u_phi^2 + a^2 (u_t - 1)) / r (their (6)).
//   Solved here (the algebra in disc.cpp): with A = P_tot h = 2 F / (3 alpha Omega_k R_F) and h_rad = kappa F / (2 c Q):  h^2 - h_rad h - k T / (mu Q) = 0,
//   T^4 = 3 F kappa A / (2 a c Q h^2). Radiation pressure alone: h = h_rad. Far out (F -> 3 GM Mdot / (8 pi R^3), Q -> GM / R^3) h_rad -> (3/4) (l / eta)
//   (kappa / kappa_es) GM/c^2, with L = l L_Edd = eta Mdot c^2 and L_Edd by kKappaEs (tested).
//   Zhu's App. B numbers: kappa = kappa_es = 0.3383 cm^2/g and mu = 0.615 m_H ("a fluid composition of 70 per cent Hydrogen, 30 per cent Helium by mass").
//   The feeding rate stays L / L_Edd with the lab's L_Edd (kKappaEs = 0.4 cm^2/g, YN): the gas's own opacity sets the thickness.
//   alpha = 0.1: a CHOICE (Zhu's Model B; their models span 0.03 to 0.22, Table 1). It enters only where the gas's pressure counts (far out): there h goes as
//   alpha^(-1/10) (the gas-pressure limit below), 6 % between 0.1 and 0.055.
//   SPIN (0.86.0, PLAN_REVIEW.md R12): Zhu's (6) prints R_z's spin term as a^2 (u_t - 1), Abramowicz, Lanza & Percival 1997 (27) as L*^2 = L^2 - a^2 (E - 1),
//   Abramowicz & Fragile 2013 (92) as L^2 - a^2 (E^2 - 1), E = -u_t (extracts: data/blackhole/arxiv/astro-ph_9611101_abramowicz_lanza_percival1997.extract.txt,
//   1104.5499_abramowicz_fragile2013_vertical.extract.txt). Only AF13 (92)'s form gives AF13 (40)'s vertical epicyclic frequency, so it is used:
//   R_z = (L^2 - a^2 (E^2 - 1)) / r, Q = (L^2 - a^2 (E^2 - 1)) / r^4 (M = 1), E and L of the circular orbit (BPT (2.12), (2.13), signed a).
//   The test (tests/test_blackhole.cpp testDiscHeightSpin): Q = (u^t)^2 omega_theta^2, omega_theta^2 = Omega_K^2 (1 - 4 a r^-3/2 + 3 a^2 r^-2) (AF13 (40),
//   Omega_K = 1 / (r^3/2 + a), BPT (2.16)), u^t = 1 / (E - Omega_K L) (u.u = -1 on a circular orbit): the restoring term per unit proper time squared is the
//   squared vertical frequency at infinity times (dt/dtau)^2. Within 1e-10 for a = 0, 0.5, 0.9, 0.99 from r_ms to 100 M. At a = 0 Q is 0.79.0's L^2 / r^4 to the bit.
//   (B1d)'s R_F takes the spin as Zhu prints it. The thickness is computed for every spin (heightOn) and drawn at every spin (0.95.0, lab.h discThickDrawn;
//   round a spinning hole kerr_closed.h "THE DISC'S SURFACE" finds where each ray meets it). m_H: the hydrogen-1 atom, 1.00782503223 u (NIST, from AME2020,
//   as atom/atom_learn.cpp), u = 1.66053906892e-27 kg (CODATA 2022).
constexpr double kZhuKappa = 0.03383;               // m^2/kg (0.3383 cm^2/g), Zhu App. B
constexpr double kZhuMu = 0.615;                    // mean particle weight in m_H, Zhu App. B
constexpr double kDiscAlpha = 0.1;                  // CHOICE, labelled (Zhu Model B)
double zhuQ(double r, double aSigned = 0);         // Q for M = 1: Omega_k^2 R_z = (L^2 - a^2 (E^2 - 1)) / r^4 (AF13 (92)); a = 0: L^2 / r^4, L = BPT (2.13) = r / (r - 3)^(1/2)
double zhuRF(double r, double aSigned = 0);         // (B1d)'s R_F = (1 - 2/r + a^2/r^2) / (1 - 3/r + 2a/r^(3/2))
bool heightOn(double aSigned);                      // the thickness is modelled: every spin the lab reaches (|a| < 1); 0.79.0 to 0.85: a = 0 only
// the 1-D table the card reads (h in M, kHeightN values evenly in ln r from ln r_ms to ln(1.05 x 2000), linear between them): one table per disc (feeding
// rate and mass); the processor's reference reads the same floats
constexpr int kHeightN = 1024;
// 0.99.7: cosMax, a bound on |cos theta| = |z| / r inside the slab: the largest h / (R^2 + h^2)^(1/2) between two nodes, taken as max(h_i, h_i+1) over R at
// node i (a ray can meet the surface only where |cos theta| <= cosMax: disc.h THE SURFACE'S ROOT)
struct HeightTable {
    double ln0 = 0, dln = 1; std::vector<float> h; double cosMax = 1;
    double at(double r) const;
    double slope(double r) const;   // 0.110.0: dh/dR of at() (its line in ln R between nodes: (h[i+1] - h[i]) / (dln R)); 0 off the table
    bool on() const { return !h.empty(); }
};
HeightTable heightTable(const DiscPhys& p);
double afFluxCoefficient();                         // AF's [7 x 10^26 erg cm^-2 s^-1] computed: 3 L_Edd(1 M_sun) c^4 / (8 pi (G M_sun)^2), in erg cm^-2 s^-1

// ---- the light ----
constexpr double kTmin = 300, kTmax = 1e9;          // K: the colour table's range (below: no visible light to speak of)
std::array<double, 3> blackBodyXYZ(double T);       // W m^-2 sr^-1 under xbar, ybar, zbar (360-830 nm, 1 nm): tools/star_colour.py's sum
std::array<double, 3> blackBodyLinear(double T);    // linear sRGB of the same, in units of the Sun's surface luminance Y (so Y(Sun) = 1)
double visibleVsSun(double T);                      // Y(T) / Y(Sun's surface)
double sunTeff();                                   // orbit/sun_facts.h kSunTeffK
// the same two from a table made once (4096 temperatures evenly in log T from kTmin to kTmax; Y interpolated in log Y, the channels over Y linearly): for many pixels
// (lab.h discLook). Tested against the full sums.
double visibleVsSunFast(double T);
std::array<double, 3> blackBodyLinearFast(double T);
const std::vector<float>& cardColourTable(int& n, double& log0, double& dlog);   // the card's 2048 nodes even in log10 T from kTmin to kTmax: (R, G, B) / Y, ln Y (0.99.0)
std::array<double, 3> cardColour(double T);                                     // the shaders' lookup of that table, in double
// 0.58.0, "All light" (lab.h Settings::allLight): the total light of all wavelengths. A black body at T (each face of the disc: sigma T^4 = F, PT (11b)) has
// the intensity sigma T^4 / pi in every direction; seen with the shift g it is a black body at g T (Riazuelo (53)), so the observed total intensity is
// g^4 sigma T^4 / pi = g^4 F / pi (L79 p. 234: "the observed bolometric flux F0 = Fs/(1+z)^4"; C75 (A9) is the g of a spinning hole, the same law: I_nu / nu^3 is
// the same along a ray). bolometricVsSun: that intensity against the Sun's surface's own, sigma T_sun^4 / pi: (T / T_sun)^4.
// allLightLinear: the eye's colour of the black body at T (blackBodyLinearFast) scaled so that its luminance on the screen (the IEC 61966-2-1 row
// 0.2126 R + 0.7152 G + 0.0722 B of linear sRGB) is bolometricVsSun(T): brightness of all light, colour as the eye sees it. Black below kTmin (no colour).
constexpr double kLumR = 0.2126, kLumG = 0.7152, kLumB = 0.0722;   // IEC 61966-2-1: Y of linear sRGB
double bolometricVsSun(double T);
std::array<double, 3> allLightLinear(double T);

// 0.87.0, THE DISC'S REAL LIGHT (native/PLAN_REVIEW.md R9-R11). Each is on for the Real look. The switches are for the tests (the old rule bit for bit).
struct DiscLightRules { bool fcol = true, limb = true, returning = true; };
DiscLightRules& discLightRules();
// R9, THE COLOUR-CORRECTION FACTOR. C. Done, S. W. Davis, C. Jin, O. Blaes, M. Ward, MNRAS (2012), doi:10.1111/j.1365-2966.2011.19779.x, arXiv:1107.5429
//   (data/blackhole/arxiv, extract):
//   electron scattering makes a hot disc's light bluer than a black body at its effective temperature T, and dimmer for the same flux: each annulus emits
//   f^-4 B_nu(f T) in place of B_nu(T) (the "colour temperature corrected blackbody"; the integral over nu is sigma T^4 / pi for any f, so the flux is kept).
//   Equation (1) (p. 2): fcol ~ (72 / T_keV)^(1/9) where electron scattering dominates. Equation (2) (p. 4): fcol ~ (T_max / 3 x 10^4)^0.82 over
//   3 x 10^4 K < T_max < 10^5 K, "from unity to 2.7"; the paper combines "Equations 1 and 2 to calculate fcol at each radius in the disc" (p. 4), and fcol -> 1
//   as the disc's temperature drops below 3 x 10^4 K. Here T is the local effective temperature: (2) from 3e4 K to 1e5 K, (1) from 1e5 K up, 1 below.
//   At 1e5 K the two give 2.684 and 2.727 (a step of 1.6 %, the paper's own). k_B = 1.380649e-23 J/K / 1.602176634e-19 C (SI, exact) = 8.617333262e-8 keV/K.
//   Limits (the app says them): an approximate rule ("~" in the source) fitted to radiative-transfer models of non-spinning discs.
constexpr double kFcolLow = 3e4, kFcolMid = 1e5;    // K
double fcolDoneEq1(double T);                       // (72 / T_keV)^(1/9)
double fcolDoneEq2(double T);                       // (T / 3e4)^0.82
double colourCorrection(double T);                  // the rule above: 1, (2), (1)
double dilutedPlanck(double nu, double T, double f);   // f^-4 B_nu(nu, f T), W m^-2 sr^-1 Hz^-1
// R10, LIMB DARKENING. S. Chandrasekhar, ApJ 103, 351 (1946), "On the radiative equilibrium of a stellar atmosphere. X", Table 2, p. 365 (data/blackhole/scans,
//   typed from the page image; extract): the light leaving a semi-infinite atmosphere that only scatters by electrons (Rayleigh's phase function, with the
//   polarisation), [Il(0,mu) + Ir(0,mu)] / F at mu = 0, 0.1, ..., 1 (his "third approximation"). The disc's gas sends I(mu) = I_mean x [I/F](mu) / N in its own
//   frame, N = 2 Int_0^1 [I/F] mu dmu, so the flux it sends stays the thin disc's (N = 0.99142 for this table and cubic, not 1: the table is an approximation).
//   Between the nodes: the 4-point Lagrange cubic on the even grid (the end intervals from the first and last four nodes): a choice, stated in the app.
//   limbDarkening(mu): [I/F](mu) / N, the factor on the light of an isotropic emitter with the same flux. mu is held to [0, 1].
//   Limits (the app says them): grey, pure electron scattering, semi-infinite and plane-parallel; no absorption, not the disc's real vertical structure; the
//   polarisation is computed by the source but not drawn.
// THE EMISSION ANGLE: the gas orbits in the equator; its frame moves along e_phi only, so the ray's part along e_theta (p_theta / rho, rho = r on the
//   equator) is the same in its frame, where the ray's energy is 1 / g (g = C75 (A9), spin.h discShiftKerr; p_t = -1). On the equator p_theta^2 = q, the
//   Carter constant (J15 (A.12)): mu = g q^(1/2) / r. Spin 0: q = b^2 - Lz^2.
// 0.110.0, THE EMISSION ANGLE ON THE TILTED SURFACE (until 0.109.0 the thick disc took the plane's mu above). The surface is F = r |cos theta| - h(R) = 0,
//   R = r sin theta. The gas's 4-velocity has only t and phi parts, so u . grad F = 0 and the unit normal in its frame is grad F over its length,
//   |grad F|^2 = (Delta F_r^2 + F_theta^2) / Sigma. In its frame the ray's energy is 1 / g (p_t = -1). With p^r = Delta p_r / Sigma, p^theta = p_theta / Sigma:
//     mu = g (Delta p_r F_r + p_theta F_theta) / (Sigma^(1/2) (Delta F_r^2 + F_theta^2)^(1/2)).
//   In m = |cos theta|: F_r = m - h' (1 - m^2)^(1/2), F_m = r + h' r m / (1 - m^2)^(1/2), F_theta = -/+ sin theta F_m, h' = dh/dR. The Mino-time rates
//   (J15 (A.12), GLa (7)): Delta p_r = dr/dtau = sR R(r)^(1/2), R(r) = (r^2 + a^2 - a lambda)^2 - Delta (eta + (lambda - a)^2); dm/dtau = sM M^(1/2),
//   M = eta (1 - m^2) + a^2 m^2 (1 - m^2) - lambda^2 m^2. sR, sM: the signs along the ray towards the camera (sM = +1: away from the plane). Then
//     mu = g (k sR R^(1/2) + sM M^(1/2)) / (Sigma^(1/2) (Delta k^2 + 1 - m^2)^(1/2)), k = F_r / F_m.
//   At m = 0 and h' = 0 (the plane) k = 0 and M = eta, Sigma = r^2: g eta^(1/2) / r, emissionCos exactly. Tested against the full metric (tests:
//   testSurfaceEmission0110). The gas's g stays the plane's at R (spin.h discShiftKerr), as before: the gas above the plane is taken to orbit as at R.
//   The rim's walls (R = rIn, rOut) are lit with their face's mu.
constexpr int kLimbN = 11;
extern const double kLimbTable[kLimbN];             // [Il + Ir] / F at mu = 0.1 k
double limbRaw(double mu);                          // the cubic through the table
double limbNormRaw();                               // N = 2 Int_0^1 limbRaw(mu) mu dmu (Gauss-Legendre, 3 points a step: exact for the cubic times mu)
double limbDarkening(double mu);                    // limbRaw(mu) / N
double emissionCos(double g, double q, double r);   // g q^(1/2) / r, held to [0, 1]
// 0.110.0: the tilted surface's mu above (a: the hole's spin; lambda, eta: the ray's b and Carter q; r, m = |cos theta| at the hit; hp = dh/dR there)
double surfaceEmissionCos(double g, double a, double lambda, double eta, double r, double m, int sR, int sM, double hp);
// the shaders' table (render/shaders.h kDiscLightPart uLimb): limbDarkening at mu = k / 40, k = 0 .. 40; the card interpolates it linearly (its size limit
// left no room for the cubic). Tested: within (1/40)^2 / 8 of the largest |second derivative| of the cubic (the bound of linear interpolation).
constexpr int kLimbFineN = 41;
std::array<double, kLimbFineN> limbFine();

// ---- rays and the disc ----
// The ray of a hovering camera at rO seen at psi (from the outward radial direction): where it ends, and u = 1/r along it. Reference: Dormand-Prince on Binet's equation.
struct RayEnd2 { double phiEnd = 0; bool captured = false; };
RayEnd2 rayEndAngle(double rO, double psi);
// u at the increasing swept angles phis[0..n) (each below the end): one pass
void rayU(double rO, double psi, const double* phis, int n, double* u);
double rayRadius(double rO, double psi, double phi);
double rayTime(double rO, double psi, double phi);   // 0.72.0: the far time from the point at swept angle phi to the camera (M)
// the first crossing angle of the disc's plane: A = e_r . N, B = t . N; in (0, pi] (A = 0: pi, the camera is in the plane)
double firstCrossing(double A, double B);
// the photon's g from gas at r for a ray of axial angular momentum Lz (a = 0)
double discShift(double r, double Lz);

struct DiscGeom { double rIn = 6, rOut = 20; const HeightTable* height = nullptr; };   // 0.79.0: height: the surface at |z| = h (null: the plane)
constexpr int kDiscOrders = 4;                      // crossings looked at: the direct image, the underside's, and two thin rings (the cut-off; see DiscTable)
struct DiscHit {
    int order = -1;                                  // -1: no crossing on the disc (then ended tells where the ray went)
    double r = 0, g = 0, Lz = 0, b = 0;
    double psi = 0, z = 0;                           // 0.79.0: the swept angle where the ray meets the disc (the crossing's, or the surface's), its height there
    bool captured = false;                           // where the ray ends if it misses the disc
    // 0.110.0: on the surface (not a crossing): m = |cos theta| there and the signs of dr and d|cos theta| towards the camera (disc.h THE EMISSION ANGLE
    // ON THE TILTED SURFACE): sgR from the table's du/dpsi at the hit, sgM = the sign of cos(delta)
    bool surf = false;
    double m = 0;
    int sgR = 1, sgM = 1;
};
// 0.110.0: spin 0, the hit's emission angle: the tilted surface's (dh/dR from d.height) on the surface, else emissionCos with q = b^2 - Lz^2
double discHitEmissionCos(const DiscHit& h, const DiscGeom& d);
// the reference for one ray: camera at rO, look at psi, A = e_r . N, B = t . N, Lz from the caller's geometry (b (t x e_r) . N)
DiscHit discRay(double rO, double psi, double A, double B, double LzOverB, const DiscGeom& d);

// The table the graphics card looks up (plan section 6, way (c)): u = 1/r along every ray, against the pixel's angle from the shadow's edge and the swept angle.
// Rows: two halves, side 0 outside the shadow (x = th - alpha_sh > 0, th the angle from the hole's direction), side 1 inside (x < 0); row i of a side at
// s = ln|x| + |x| / kDiscXc = s0 + i ds, from |x| = 1e-9 to the side's largest |x| (pi - alpha_sh outside, alpha_sh inside): even in ln|x| close to the edge,
// where the rays wind, and even in |x| far from it. Columns j = 0..nT-1 at phi = (j / (nT-1)) Phi(row), Phi the swept angle where the ray ends.
// A 4-point cubic (LensTable's) in s and in the column, rows and columns clamped at the ends.
// The cut-off: kDiscOrders crossings (phi_0 + k pi, k < 4) are looked at; a ray with a 5th lies within about e^-(4 pi - 2 pi) of the shadow's edge in angle
// (each half turn about e^-pi, Gralla & Lupsasca 2020b (72)): the tests measure the 4th image's width in pixels.
constexpr double kDiscXc = 0.1;
class DiscTable {
public:
    explicit DiscTable(double rO, int nS = 768, int nT = 256);
    double rO() const { return rO_; }
    double alphaSh() const { return alpha_; }
    int rows() const { return nS_; }
    int cols() const { return nT_; }
    static double sOf(double ax) { return std::log(ax) + ax / kDiscXc; }   // |x| -> s
    double s0(int side) const { return s0_[side]; }
    double ds(int side) const { return ds_[side]; }
    // values for the card: [side][row][col] u, then Phi per row (side 0 rows then side 1 rows)
    const std::vector<float>& uValues() const { return uf_; }
    const std::vector<float>& phiValues() const { return pf_; }
    // 0.72.0 (the moving gas): the far time the light takes from each entry's point to the camera (M), as uValues (the last column carried on straight)
    const std::vector<float>& tValues() const { return tf_; }
    bool lookupT(double x, double phi, double& t) const;   // the same cubic as lookup
    // the same lookup the card does, in double; x = th - alpha_sh (radians)
    double phiEnd(double x) const;
    bool lookup(double x, double phi, double& u) const;   // false: phi beyond the row's Phi
    bool lookupD(double x, double phi, double& u, double& du) const;   // 0.79.0: u and du/dphi of the same cubic (the card's surface step)
    double fillMs() const { return ms_; }
private:
    double rO_, alpha_;
    int nS_, nT_;
    double s0_[2], ds_[2];
    std::vector<double> u_, p_, t_;
    std::vector<float> uf_, pf_, tf_;
    double ms_ = 0;
    double rowValue(const std::vector<double>& v, int side, double s, int col, int ncol) const;
};

// A hit seen through the table (as the card sees it, in double). 0.79.0: with d.height, the disc's surface at |z| = h(R) (0.99.7: surfaceHit, and THE LAST
// STRETCH as kerr_closed.h's with delta from the crossing past the ray's end)
DiscHit discRayTable(const DiscTable& t, double x, double A, double B, double LzOverB, const DiscGeom& d);
// 0.79.0, THE SURFACE (spin 0; the card does the same in single precision, render/shaders.h kLensMainPart). The ray moves in a plane; at swept angle psi its
//   point is r(psi) (cos psi e_r + sin psi t), its height above the disc's plane z = r (A cos psi + B sin psi) and its distance from the axis R = (r^2 - z^2)^(1/2).
//   At the crossing psi_k, A cos psi + B sin psi = 0, so before it (the ray followed back from the camera reaches the surface first) |z| = r C sin(delta),
//   delta = psi_k - psi, C = (A^2 + B^2)^(1/2). A spinning hole has the same form in Mino time (kerr_closed.h "THE DISC'S SURFACE": delta is the Jacobi
//   amplitude there). Tested against the full path (disc.h rayU, double; tests/test_blackhole.cpp testDiscSurface) in pixels.
// 0.99.7, THE SURFACE'S ROOT (replaces 0.79.0's fixed-point steps, which folded, overshot past the camera and fell back to the plane on thick discs).
//   f(delta) = |z| - H(R), H = h on [rIn, rOut] and 0 off it (the disc's rim is a wall). The ray meets the disc at the first delta, counted from the far end
//   delta_E (the camera, or the crossing before) towards the crossing (delta = 0), where f < 0. f(delta_E) >= 0 (the camera rule keeps the camera outside
//   the slab) and f(0) = -H(r_k) < 0 when the crossing is on the disc, so a crossing on the disc always has a hit, and no hit is ever behind the camera.
//   The search runs on a model of u = 1/r: the cubic (Hermite) in delta through u and du/ddelta at the crossing and at the far end (SurfModel; the spin
//   table, which has no far end, keeps the line r = r_k - (dr/ddelta)_k delta). kSurfMarch even steps from the far end find the first sign change, then
//   kSurfBisect halvings and a secant step. Where the exact r(delta) is known (the closed forms, the spin-0 table) it is taken at that root; the model is
//   moved to pass through it (a correction that vanishes at both ends) and the search repeated within one march step of it; the exact r at that root
//   is the hit (2 exact values per crossing, as 0.95.0's sky pass took). The march covers only the parts of the range the slab can be reached from:
//   |cos theta| = C sin(delta) <= HeightTable::cosMax, so delta <= a or delta >= pi - a with a = asin(cosMax / C) (the part nearer the far end first).
constexpr int kSurfaceOrders = 2;   // (orders: the direct and the underside's images; the thin rings beyond at the plane)
constexpr int kSurfMarch = 8, kSurfBisect = 6, kSurfMarch2 = 2;
constexpr double kSurfKeep = 2e-4;    // rad: a second root this close to the first keeps the first exact point (no second exact value)
constexpr double kSurfWall = 0.98;     // the probes just inside the rim's wall (surfaceRoot)
constexpr double kSurfLineEnd = 1.2;   // the line's search range (0.95.0's largest phi, kerr_closed.h): the line through a crossing is no ray far from it
// 0.100.2: the table's line through a crossing is trusted only while its surface hit stays within this factor of the crossing's radius. A crossing
// near the tangent (dr/ddelta of 250 to 1100 where its neighbours have 3) gave hits far inside along the line (r 1.58 for a crossing at 27 M, shift g 61.7),
// and the cubic stencil spread them over 4 x 4 cells (the owner's bright blocks under the disc at 2.2 M, spin 0.99). Beyond it: the plane crossing
constexpr double kSurfLineSpan = 2.0;
struct SurfModel {
    double p0 = 0;                   // the near end: the crossing (0), or the ray's end on a stretch with no crossing (THE LAST STRETCH, kerr_closed.h)
    double u0 = 0, d0 = 0;           // u and du/ddelta at the near end
    double uE = 0, dE = 0, pE = 0;   // the same at the far end delta = pE (cubic: herm)
    bool herm = false;               // false: the line r = 1/u0 - (dr/ddelta) delta, with dr/ddelta = -d0 / u0^2 (pE: the search's range)
    double e1 = 0, p1 = 0;           // the correction through an exact point: u += e1 x ((delta - p0) (pE - delta)) / ((p1 - p0) (pE - p1)) (cubic) or delta / p1 (line)
    double u(double delta) const;
};
double surfaceF(const SurfModel& m, double delta, double C, const HeightTable& h, const DiscGeom& d);
// the first root from the far end within [lo, hi] (nMarch steps); false: none
bool surfaceRoot(const SurfModel& m, double lo, double hi, int nMarch, double C, const HeightTable& h, const DiscGeom& d, double& delta);
// the hit: delta and r there (exact(delta) gives the exact u; null: the model's own); false: no hit
bool surfaceHit(SurfModel m, double C, const HeightTable& h, const DiscGeom& d, double (*exact)(double delta, const void* ctx), const void* ctx,
                double& delta, double& r);

}  // namespace blackhole
