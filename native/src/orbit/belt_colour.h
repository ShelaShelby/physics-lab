// 0.121.0: the colours of the belts' dots from published reflectance, not chosen hex strings (until 0.120.0: #8a7f72, #c4783a, #4a6f9e).
//
// Each group's reflectance spectrum p R(lambda) (p the geometric albedo, R = 1 at 0.55 um) is seen under the CIE D65 white and the CIE 1931 observer
// (render/cie1931.h), giving its colour in linear sRGB (a grey surface of p = 1 is white):
//  * main belt: the drawn rocks that have a JPL Small-Body Database albedo and a Bus (SMASSII) class that is also a Bus-DeMeo class (590 of the 1,800): the
//    mean of their classes' Bus-DeMeo mean spectra (DeMeo, Binzel, Slivan & Bus 2009, Icarus 202, 160), each rock weighted by its albedo; p = the mean SBDB albedo
//    of the 1,782 drawn rocks that have one (0.129);
//  * Jupiter's Trojans: the Bus-DeMeo D-type mean (17 of the 21 drawn Trojans with a Tholen class are D types in SBDB); p = their mean SBDB albedo (0.072);
//  * Kuiper belt: a straight reflectance line of slope S = 19.86 % per 100 nm (Hainaut, Boehnhardt & Protopapa 2012, A&A 546, A115, Table 7: the six TNO classes'
//    mean spectral gradients weighted by their counts); p = 0.083 (Mueller, Lellouch & Fornasier 2020, Table 1, median of 170 TNOs and Centaurs).
// The values: belt_colour.inc (tools/make_belt_colours.py).
// LIMITS: Bus-DeMeo spectra start at 0.45 um and Hainaut's gradient holds from B to I: below 0.45 um (0.44 for the line) the reflectance is held flat. A group has one
// colour, the mean of its rocks (the dots do not show each rock's class). The dots are markers: one display scale for all three groups keeps the main belt as
// bright as its 0.120.0 colour (#8a7f72); the groups' brightness against each other follows p and colour. The light does not fall as 1/r^2 on the dots (the Kuiper
// belt's would be 1/100 of the main belt's and not visible); a dot's real light waits for each rock's H and G (ROADMAP).
#pragma once

#include <string>

namespace orbit {
namespace beltcolour {
#include "belt_colour.inc"

struct Rgb { double r = 0, g = 0, b = 0; };
// the group's reflectance p R(lambda) at lambda (nm): key "main", "trojan" or "kuiper"
double reflectance(const std::string& key, double nm);
// its colour under D65, linear sRGB, before the display scale (a white surface: (1, 1, 1))
Rgb linearColour(const std::string& key);
// the display scale (above) and the hex string drawn ("#rrggbb", sRGB-encoded); "" for another key
double displayScale();
std::string hex(const std::string& key);
}  // namespace beltcolour
}  // namespace orbit
