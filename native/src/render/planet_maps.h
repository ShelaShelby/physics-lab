// The picture maps built into the program (0.26): the surfaces of Mercury, Earth, the Moon, Mars, Jupiter and
// Pluto, and the Gaia all-sky map behind the Orbit Lab. The JPEG files are in assets/maps (their sources, credits
// and how they were made are in assets/maps/README.md); cmake/embed_maps.cmake builds them into the .exe.
// All are equirectangular (simple cylindrical): latitude +90 at the top row to -90 at the bottom, longitude growing
// to the right, the map's middle column at lonCentreDeg. The Gaia map is in galactic coordinates and, as ESA
// draws the sky, galactic longitude grows to the LEFT, with l = 0 (the galactic centre) in the middle.
// No graphics here: decoding is plain C++ (stb_image), so the tests can read the maps.
#pragma once

#include <cmath>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace render {

enum class Map { None = 0, Mercury, Earth, Moon, Mars, Jupiter, Saturn, Uranus, Neptune, Pluto, Io, Europa, Ganymede, Callisto, Rhea, Triton, Charon, Phobos, Sky, Count };   // 0.50: 8 moons

struct MapInfo {
    Map id;
    const char* file;        // assets/maps/<file>.jpg
    double lonCentreDeg;     // the longitude of the map's middle column (planets: east longitude)
    int w, h;                // the expected size, checked when decoded
    bool linear = false;     // 0.88.0: the bytes are linear light (proportional to the measured value), not sRGB: Pluto (USGS: "linearly stretched to 8bit")
};
const MapInfo& mapInfo(Map m);
// 0.88.0: the linear light (0..1) of one byte (0..255) of a map's colour: byte / 255 for a linear map (MapInfo::linear), else the sRGB decode (IEC 61966-2-1). The GPU's
// texture format is chosen the same way (renderer2d_vk.cpp), so the card and its CPU twin read a map alike.
double mapDecode(Map m, int byte);

// The map of a body by its name ("Earth", "Moon", ...); Map::None for a body without one (Venus: no true-colour
// map exists; its clouds have no visible markings). Those are drawn in their measured colour (below).
Map mapForBody(const std::string& name);

// 0.26: a planet's colour in sunlight from its measured geometric albedos (Mallama, Krobusek & Pavlov 2017, Icarus 282, 19,
// arXiv:1609.05048, Table 7, all 12 bands), made into sRGB by tools/map_albedo_colour.py (CIE 1931 2°, D65).
// Used for a planet drawn without a map. False for a body not in the table. rgb: 0..255.
bool measuredColour(const std::string& body, int rgb[3]);
// 0.52.1: the colour a body is drawn in when it is smaller than a pixel: its measured colour where it has one (measuredColour, as its ball), else its
// marker colour ("#rrggbb", solar_data's hand-picked colour), so a planet keeps one colour at every zoom
void pointColour(const std::string& body, const char* markerHex, int rgb[3]);

// 0.77.0 (outside review): the measured brightness of each body with a map. p: its geometric albedo, V band (planets: Mallama, Krobusek & Pavlov 2017,
// Icarus 282, 19, arXiv:1609.05048, Table 7; the moons, the Moon and Pluto: the NASA NSSDC fact sheets, data/SOURCES.md). factor: the one number every
// pixel of the map's linear colour is multiplied by, so the app's ball seen fully lit has the albedo p (tools/map_albedo_scale.py, its output in
// tools/map_albedo_scale.txt). A Lambert ball's geometric albedo is 2/3 of its surface's albedo (Madhusudhan & Burrows 2012, ApJ 747, 25, Sec. 3.1);
// the Moon's law (McEwen) is flat at full phase, p = its mean. A pixel pushed above 1 in a channel is divided by its largest channel (render/shading.h
// albedoScaled). reached: false where no factor can reach p (Europa, Rhea, Triton; Neptune until 0.111.0: the ball stays darker, drawnP). Earth: factor 1 (its p
// is of the whole planet with clouds and air; the ground map alone is scaled by nothing). Map::None and the sky: nullptr.
struct MapAlbedo { double p; double factor; double drawnP; bool reached; const char* source; };
const MapAlbedo* mapAlbedo(Map m);

// 0.120.0: the opposition surge of a moon (kPlanetFS uSurge): its Lambert light times s(alpha) = 1 + (Ip / Ib) exp(-alpha / 2w) at the pixel's phase angle alpha
// (the angle between the Sun and the viewer at the point). Deau, Dones, Rodriguez, Charnoz & Brahic 2009 (arXiv:0902.0345), Eq. (5) and Table 3, the
// linear-exponential fit of each moon's measured phase curve near opposition (data/planets/photometry/0902.0345_deau2009.extract.txt): Io, Europa,
// Ganymede, Callisto, Rhea, Triton. Fully lit the ball's albedo is then (2/3)(1 + Ip / Ib) <rho>, so Europa, Rhea and Triton, brighter than any Lambert ball
// can be (2/3), reach their measured p (tools/map_albedo_scale.py law 'surge'). Limits: the fits are of whole discs (the same factor at every point);
// the slope Is and the phase law beyond the surge are left out (Lambert there). nullptr: no surge (every other body).
struct MoonSurge { double ip, ib, wDeg; };
const MoonSurge* moonSurge(Map m);
inline double moonSurgeAmp(const MoonSurge& s) { return s.ip / s.ib; }
inline double moonSurgeK(const MoonSurge& s) { return 1.0 / (2.0 * s.wDeg * 3.14159265358979323846 / 180.0); }   // 1 / 2w in 1/rad
inline double moonSurgeAt(const MoonSurge* s, double alpha) { return s ? 1.0 + moonSurgeAmp(*s) * std::exp(-alpha * moonSurgeK(*s)) : 1.0; }

struct MapImage { int w = 0, h = 0; std::vector<uint8_t> rgba; };
// Decodes a built-in map to RGBA (4 bytes per pixel). False if it is missing or not the expected size. 0.77.0: Earth's alpha is its cloud cover
// (NASA Earth Observatory, Blue Marble 2002 cloud layer, assets/maps/earth_clouds.jpg: byte / 255); every other map's alpha is 255 and unused.
bool decodeMap(Map m, MapImage& out);
// 0.112.0: NASA's cloud layer as stored (assets/maps/earth_clouds.jpg, 2048 x 1024, one grey byte a texel); decodeMap puts it in Earth's alpha on the ground's grid
bool decodeEarthClouds(int& w, int& h, std::vector<std::uint8_t>& grey);
// 0.99.3: the map's texels times its factor (mapAlbedo), each texel over 1 divided by its largest channel (render/shading.h albedoScaled), back to bytes in
// the map's own code (sRGB, or linear for Pluto), the nearest byte. Done before the GPU makes the mip levels, so a coarse level is the mean of the clipped
// texels in linear light (the clip is not linear: clipping a mean is brighter than the mean of the clipped texels). Until 0.99.2 kPlanetFS scaled and clipped
// the sampled colour. No change for a map without a factor (the sky) or with factor 1 (Earth). The bytes kept by decodeMap stay the files' own.
void albedoPrescale(Map m, MapImage& img);
bool decodeGreyPng(const unsigned char* data, std::size_t size, int& w, int& h, std::vector<std::uint8_t>& grey);   // 0.94.0: a grey PNG (orbit/sun_photo.cpp)

// Where a direction falls on a map, as the shader does it: (u, v) in 0..1, u from the left edge, v from the top.
// Planets: east longitude and latitude in radians. The sky: galactic longitude l and latitude b in radians.
void planetUV(Map m, double lonRad, double latRad, double& u, double& v);
void skyUV(double lRad, double bRad, double& u, double& v);

}  // namespace render
