#pragma once
// 0.115.0: a star's light from measured stellar spectra: A. J. Pickles, "A Stellar Spectral Flux Library: 1150-25000 A", PASP 110, 863 (1998), the 36
// solar-metallicity dwarf (V) spectra of its UVKLIB, O5V to M6V, as STScI's CDBS serves them (saved in the sources repo, data/stars/pickles1998;
// star_spectra.inc, written by tools/star_colour.py, holds each file's 32-bit values exactly). Used for the sky's colours (Orbit Lab, Black Hole Lab) and
// for the Black Hole Lab's shifted stars. Until 0.114.0 both took a black body at the Ballesteros (2012) eq. (14) temperature of the B-V, far too cool
// for B and O stars (B0V: 16,640 K against Teff 31,400 K).
// The rule (tools/star_colour.py, the same):
//  - Each template's synthetic B-V: Bessell (1990) B and V, the SVO's Vega zero points, the energy-counter mean (as tools/bv_blackbody.py). The templates are
//    sorted by it: it is not in spectral-type order at O9V/B0V and K7V/M0V. It runs from -0.413 (O5V) to +1.800 (M6V). Against Mamajek's sequence for the
//    same types (version 2022.04.16) it is 0.047 bluer on average (rms 0.069; O5V -0.090, M6V -0.210: REPORT 0.115.0).
//  - A star of B-V x between neighbours i and j: S = (1 - w) F_i / <F_i>_V + w F_j / <F_j>_V, w set so S's synthetic B-V is exactly x. Bluer than O5V or redder
//    than M6V: that template alone.
// Limits: STScI's README of the library (data/stars/pickles1998.extract.txt): "only half of all spectral types in the library (mainly later types of solar
// abundance) have longer spectral coverages available" than 1150-10620 A, so for the other types UVKLIB's infrared is Pickles' own fill (his paper says
// how; it could not be reached). A shift f above 1.28 takes part of the visible from beyond 10620 A (f = 1.28 x 830 nm).
// Dwarf (V) spectra of solar metallicity only, indexed by B-V alone: a giant or supergiant of the same B-V takes the dwarf's spectrum; no
// interstellar reddening is taken out. Between 1150 and 24950 A the measured values (linear between the 5 A points; in most files the last 2 to 4 points,
// 24985-25000 A, fall towards 0, so nothing above 24950 A is used). Outside: a Planck tail at the template's Teff (Mamajek's for its type; B5-7V takes B6V), scaled so its mean over 24500-24950 A (red
// end) or 1150-1300 A (blue end) is the measured mean there (a step of a few % is left at 24950 A; real hot stars have far less light below 912 A, the Lyman limit).
#include <array>
#include <cstdint>

namespace orbit {

struct PicklesTemplate {
    const char* spt;       // Pickles' type (the file's COMMENT1 card)
    int file;              // pickles_uk_<file>.fits
    const char* teffSpt;   // Mamajek's type its Teff is taken from
    double teffK;          // Teff, K (Mamajek 2022.04.16, Pecaut & Mamajek 2013)
    double meanB, meanV;   // <F>_B and <F>_V, erg/s/cm2/A (tools/star_colour.py)
    double bv;             // synthetic B-V
    double mamajekBv;      // Mamajek's B-V for the type (for comparison only)
    const char* sha256;    // the saved file's sha256 (native/data/SOURCES.md)
};
int picklesCount();                                        // 36
int picklesPoints();                                       // 4771
double picklesLambda0A();                                  // 1150 A
double picklesStepA();                                     // 5 A
const PicklesTemplate& picklesTemplate(int i);             // sorted by synthetic B-V
float picklesValue(int i, int k);                          // the file's own value at 1150 + 5 k A, erg/s/cm2/A
constexpr double kPicklesUseHiA = 24950, kPicklesFitHiA = 24500, kPicklesFitLoA = 1300;
double picklesFlux(int i, double lambdaA);                 // measured inside 1150-24950 A, Planck tails outside (above)

struct StarMix { int i = 0, j = 0; double a = 0, b = 0; };   // S = a F_i + b F_j
StarMix starMix(double bv);
double starFlux(const StarMix& m, double lambdaA);
// The star seen shifted by f (f > 1 bluer): S_f(lambda) = f^5 S(f lambda) (I_nu / nu^3 is invariant; a black body at T becomes one at f T). Its CIE 1931 XYZ:
// int S_f(lambda) cmf(lambda) dlambda = f^4 int S(L) cmf(L / f) dL, summed over the spectrum's own 5 A points L (the observer of render/cie1931.h, linear
// between its 1 nm rows, 0 outside 360-830 nm; units erg/s/cm2/A x nm). f = 1: the rest colour.
std::array<double, 3> starXYZ(double bv, double f = 1);
// XYZ -> linear sRGB (IEC 61966-2-1, D65); outside the gamut towards D65 white at fixed luminance (0.102.0); then scaled to unit CIE luminance Y = 1
std::array<double, 3> unitLinearRgb(const std::array<double, 3>& xyz);
std::array<int, 3> srgbBytes(const std::array<double, 3>& linear);   // largest channel 1, sRGB-encoded, 0-255

}  // namespace orbit
