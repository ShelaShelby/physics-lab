// 0.75.1: Saturn's drawn bands and their values at a ring point's own slant (shared by the Orbit Lab's drawing, the card's check and the tests; no graphics code).
#pragma once

#include <vector>

#include "orbit/giant_rings.h"
#include "orbit/ring_draw.h"
#include "orbit/ring_light.h"

namespace orbit {

// Saturn's drawn bands from Cassini's profile (orbit/saturn_profile.h) for a planet of r points: groups of whole 10 km measurements at least a pixel wide (and at
// most 700 over the profile), each with its place (planet radii; a narrow one widened to a pixel, none overlapping), its measurements (i0, n) and the share of its
// drawn width that is its own (cover). 0.75.1: no opacity and light here: those are the means over the measurements at each point's own slant (ringBandValue);
// kept while the two inputs stay the same
const std::vector<RingBand>& saturnDrawnBands(double eqKm, double r);
// 0.111.0: the same profile in at most 70 bins: for the processor's triangles in the moment before the card's rings have passed their start-up check
const std::vector<RingBand>& saturnWaitBands(double eqKm, double r);
// 0.75.0's bands, for the tests: the opacity and light at one slant for the whole system (mu, mu0, the face), neighbours that look the same merged
const std::vector<RingBand>& saturnDrawnBandsFlat(double eqKm, double r, double mu, double mu0, bool sunlitFace);
// 0.75.2: the drawn bands of Jupiter's, Uranus's or Neptune's rings for a planet of r points (giant_rings.h; a narrow ring widened to a pixel, a band too faint to show left out):
// each carries its tau and albedo (tauBand) and takes each point's own slant through ringBandValue, as Saturn's do
// 0.120.0: phaseLaw, the system's change with phase angle (ring_phase.h RingPhaseLaw; giant_rings.h GiantRings::phaseLaw), kept in each band
std::vector<RingBand> giantDrawnBands(const std::vector<rings::Band>& bands, double eqKm, double r, int phaseLaw);
// a band's opacity (blocked share x cover) and light at the slant mu, with the Sun's mu0 and face of f (f.mu0, f.sunlit); light: albedo x shine x cover, in the
// planets' unit (orbit/ring_light.h; 0.98.0: never capped; until 0.97 k = light / opacity capped at 1); faint: both under 0.002 (nothing to see)
struct RingValue { float alpha, light; bool faint; };
// 0.120.0: alpha, the point's phase angle (radians; ring_phase.h ringPhaseAngle): the light times the phase law (Saturn: each region's opposition surge; the other
// giants: the band's phaseLaw). alpha < 0: no phase law (the opacity alone is wanted: far_occlusion.h, and 0.75 to 0.119's tests)
RingValue ringBandValue(const RingFrame& f, const RingBand& b, double mu, double alpha = -1);

}  // namespace orbit
