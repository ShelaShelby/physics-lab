// 0.51.2: Saturn's rings drawn from Cassini's measured profile (normal optical depth every 10 km of radius), not from four bands with the middle of a range.
// Source: Cassini UVIS stellar occultation of beta Centauri, 18 Aug 2008 (NASA PDS Ring-Moon Systems Node, COUVIS_8001,
// UVIS_HSP_2008_231_BETCEN_I_TAU10KM; Colwell et al. 2010, Icarus 205, 1); tools/make_ring_profile.py, src/orbit/saturn_profile.inc.
// What it is and is not (the app says so): one cut through the rings at one longitude in ultraviolet light (110-190 nm), used here for visible light
// (the ring particles, centimetres to metres, are far bigger than either wavelength); the rings' brightness per region still uses the NSSDC fact sheet's
// middle albedo (saturn_rings.h), and their colour is the one drawn tint. Structure finer than 10 km, the azimuthal wakes and the F ring's eccentricity are not in it.
#pragma once

#include <vector>

namespace orbit::rings {

int saturnProfileCount();
double saturnProfileKm(int i);      // ring-plane radius of bin i, km (its middle)
double saturnProfileTau(int i);     // normal optical depth of bin i (0 where the data are below 0, the maximum detectable where above it)
double saturnAlbedoAt(double rKm);  // the NSSDC fact sheet's middle albedo of the ring region at this radius (saturn_rings.h; D ring: C's; beyond A: the F ring's)

// The profile averaged over bins at least wKm wide (adjacent bins whose blocked share and light differ by under tol are merged): each bin's blocked share
// (1 - exp(-tau / mu), averaged over the 10 km bins in it) and light (albedo x shine(tau, mu, mu0, sunlitFace), averaged; 0.98.0, until 0.97 albedo / 0.5 x): area averages, so a
// bin drawn wide shows the same total light as the fine structure in it.
struct ProfileBin { double innerKm, outerKm, blocked, shine; };
std::vector<ProfileBin> saturnProfileBins(double wKm, double mu, double mu0, bool sunlitFace, double tol = 0.004);

// 0.75.1: the profile cut into groups of whole 10 km measurements at least wKm wide (the same cut as saturnProfileBins before it merges): group g is the
// measurements i0 .. i0 + n - 1, spanning innerKm .. outerKm. The groups do not depend on mu, so each pixel of a ring seen at its own slant (orbit/ring_draw.h
// ringMu) takes the mean over its group's measurements at that slant: the card's loop (kRingsFS) and the processor's reference are this function.
struct ProfileGroup { int i0, n; double innerKm, outerKm; };
std::vector<ProfileGroup> saturnProfileGroups(double wKm);
// The mean over measurements i0 .. i0 + n - 1 of the blocked share 1 - exp(-tau / mu) and of the light (albedo x shine(tau, mu, mu0, sunlitFace); 0.98.0): every
// measurement counts alike (they are 10 km apart to within 0.04 km, so the area weights saturnProfileBins uses differ from these by under 0.4 % of a term).
// 0.120.0: alpha >= 0, the phase angle (radians): each measurement's light times its region's opposition surge (ring_phase.h saturnRegionSurge); alpha < 0: none
ProfileBin saturnGroupMeans(int i0, int n, double mu, double mu0, bool sunlitFace, double alpha = -1);
// 0.120.0: the region of a radius as saturnAlbedoRegions numbers them (0 C and D, 1 B, 2 Cassini Division, 3 A, 4 beyond)
int saturnRegionAt(double rKm);
// The measurement indices where the albedo's ring region changes (the first measurement of the B ring, the Cassini Division, the A ring and beyond it) and the
// albedos of the five regions (C and D, B, Division, A, beyond), for the card: saturnAlbedoAt(km) = albedo[number of bounds the index has passed].
void saturnAlbedoRegions(int bounds[4], double albedo[5]);

// The rings' shadow on the ball: n equal bins from the C ring's inner edge to the A ring's outer edge, each with the optical depth that gives the
// bin's mean transmission along the Sun's slanted path: tau_eff = -mu0 ln(mean exp(-tau / mu0)). Out: inner, outer (planet radii), tau_eff, 3 floats a bin.
int saturnShadowBands(double mu0, double eqKm, int n, float* out);
// 0.102.0: high-resolution Cassini UVIS optical depth profile for Saturn's ring shadow on the globe (n uniform bins from C inner edge to A outer edge).
// Each bin holds the mean tau of its measurements, independent of the Sun's height mu0, so the card's exp(-tau / mu0) is the transmission of that mean,
// not the mean transmission (exp is convex: the shadow is too dark where tau varies inside a bin). 0.106.2, measured with 1024 bins (61 km): at
// mu0 = 0.45 at most 0.44 in transmission (one bin, the ringlet at 77,873 km), 0.004 on average over the bins; at mu0 = 0.05 at most 0.71 (the
// Cassini Division's inner edge, 117,731 km), 0.008 on average. The exact form, -mu0 ln(mean exp(-tau / mu0)) as saturnShadowBands, depends on mu0 and
// would need the table made again whenever the Sun's height changes (ROADMAP).
void saturnShadowProfile(double eqKm, int n, float* out, float& rLo, float& invStep);

}  // namespace orbit::rings
