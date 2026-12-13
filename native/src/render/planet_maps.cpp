// The built-in picture maps (see planet_maps.h; sources in assets/maps/README.md).
#include "planet_maps.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG                    // 0.94.0: NASA SDO/HMI's photo of the day (orbit/sun_photo.cpp), a grey PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"

namespace render {

struct EmbeddedMap { const char* name; const unsigned char* data; std::size_t size; };
extern const EmbeddedMap kEmbeddedMaps[];   // embedded_maps.cpp, made by cmake/embed_maps.cmake

namespace {
constexpr double kPi = 3.14159265358979323846;
// lonCentreDeg: the USGS files' own metadata (Mercury, Mars: central meridian 0; Pluto: 180), the NASA SVS Moon
// Kit page ("centered on 0° longitude"), Blue Marble (-180 to 180). Jupiter (0.112.0: Hubble OPAL, Dec 2025, tools/map_opal.py; was Cassini's PIA07782):
// System III east longitude 0..360 from the left edge, so 180 E in the middle. Its clouds drift against System III, so the place of a feature is that of the
// day the map was made (said in the app).
// 0.112.0: Mercury, Earth, the Moon, Mars, Jupiter and Pluto are 4096 x 2048 (were 2048 x 1024; assets/maps/README.md).
// Saturn, Uranus and Neptune (0.26): true colour from the Hubble OPAL FITS maps (tools/map_opal.py), turned to 0..360° E left
// to right, so 180° E is in the middle (Saturn: System III; Uranus: mirrored from its right-to-left layout).
const MapInfo kInfo[] = {
    {Map::None, "", 0, 0, 0},
    {Map::Mercury, "mercury", 0, 4096, 2048},
    {Map::Earth, "earth", 0, 4096, 2048},
    {Map::Moon, "moon", 0, 4096, 2048},
    {Map::Mars, "mars", 0, 4096, 2048},
    {Map::Jupiter, "jupiter", 180, 4096, 2048},
    {Map::Saturn, "saturn", 180, 2048, 1024},
    {Map::Uranus, "uranus", 180, 2048, 1024},
    {Map::Neptune, "neptune", 180, 2048, 1024},
    // 0.88.0: Pluto's bytes are linear light: USGS's page for the mosaic says "The original 32bit pixel values were linearly stretched to 8bit (1-255) using the input range of
    // 0.03344 to 0.99981" (saved data/maps/usgs_pluto_new_horizons_lorri_mvic_global_mosaic_300m_2026-11-23.html). Until 0.87.x they were decoded as sRGB.
    {Map::Pluto, "pluto", 180, 4096, 2048, true},
    // 0.50: the moons, 1024 x 512, black and white (tools/map_moon.py; assets/maps/README.md). Rhea's mosaic starts at 0 degrees, so its middle is 180 E.
    {Map::Io, "io", 0, 1024, 512},
    {Map::Europa, "europa", 0, 1024, 512},
    {Map::Ganymede, "ganymede", 0, 1024, 512},
    {Map::Callisto, "callisto", 0, 1024, 512},
    {Map::Rhea, "rhea", 180, 1024, 512},
    {Map::Triton, "triton", 0, 1024, 512},
    {Map::Charon, "charon", 0, 1024, 512},
    {Map::Phobos, "phobos", 0, 1024, 512},
    {Map::Sky, "gaia_sky", 0, 4000, 2000},
};
}  // namespace

const MapInfo& mapInfo(Map m) {
    const int i = static_cast<int>(m);
    return kInfo[(i >= 0 && i < static_cast<int>(Map::Count)) ? i : 0];
}

double mapDecode(Map m, int byte) {
    const double c = byte / 255.0;
    if (mapInfo(m).linear) return c;   // 0.88.0: Pluto (USGS: "linearly stretched to 8bit"): the byte is proportional to the measured value
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);   // IEC 61966-2-1, as render/shading.h srgbDecode
}

Map mapForBody(const std::string& name) {
    for (int i = 1; i < static_cast<int>(Map::Sky); i++) {
        const MapInfo& mi = kInfo[i];
        if (name.size() == std::strlen(mi.file) && std::equal(name.begin(), name.end(), mi.file, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; }))
            return mi.id;
    }
    return Map::None;
}

const MoonSurge* moonSurge(Map m) {
    // Deau et al. 2009, Table 3, linear-exponential fit: Ip, Ib (I/F) and w (degrees)
    static const struct { Map m; MoonSurge s; } kSurge[] = {
        {Map::Io, {0.100, 0.699, 0.600}}, {Map::Europa, {0.076, 0.572, 0.230}}, {Map::Ganymede, {0.100, 0.349, 0.500}},
        {Map::Callisto, {0.070, 0.140, 1.500}}, {Map::Rhea, {0.085, 0.573, 0.379}}, {Map::Triton, {0.140, 0.560, 0.200}},
    };
    for (const auto& e : kSurge)
        if (e.m == m) return &e.s;
    return nullptr;
}

const MapAlbedo* mapAlbedo(Map m) {
    // tools/map_albedo_scale.txt (0.77.0; 0.112.0 the 4096 x 2048 maps and the OPAL Jupiter, Uranus and Neptune laws; 0.120.0 the moons' opposition surge, moonSurge): p, factor, drawn p (the ball's albedo with the clip), reached
    static const struct { Map m; MapAlbedo a; } kAlbedo[] = {
        {Map::Mercury, {0.142, 1.9326, 0.1420, true, "Mallama et al. 2017, Table 7, V"}},
        {Map::Earth, {0.226, 2.1269, 0.2260, true, "Robinson 2025, V band (0.5-0.6 um), the whole planet: clouds and air"}},   // 0.120.0: factor solved so the full disc with its clouds and air gives 0.226 (tests/test_orbit0120.inc); 0.119.0: Mallama 2017 0.434, factor 1, drawn 0.208
        {Map::Mars, {0.170, 1.9102, 0.1700, true, "Mallama et al. 2017, Table 7, V"}},
        {Map::Jupiter, {0.538, 1.0766, 0.5380, true, "Mallama et al. 2017, Table 7, V"}},   // 0.112.0: the OPAL map (calibrated I/F); 2.9245 with Cassini's display picture (40 % of texels clipped)
        {Map::Saturn, {0.499, 1.3606, 0.4990, true, "Mallama et al. 2017, Table 7, V"}},
        {Map::Uranus, {0.488, 1.0800, 0.4880, true, "Mallama et al. 2017, Table 7, V"}},   // 0.112.0: OPAL's Minnaert law (render/giant_photometry.h); 1.2779 under Lambert
        {Map::Neptune, {0.442, 1.0889, 0.4420, true, "Mallama et al. 2017, Table 7, V"}},   // 0.112.0: as Uranus; under Lambert 1.2897 and not reached (0.4338)
        {Map::Moon, {0.12, 0.2487, 0.1200, true, "NSSDC Moon fact sheet"}},
        {Map::Pluto, {0.52, 2.1535, 0.5200, true, "NSSDC Pluto fact sheet"}},   // 0.88.0: 7.6678 with the bytes decoded as sRGB (mean 0.161); linear: mean 0.397
        {Map::Charon, {0.42, 2.7341, 0.4200, true, "NSSDC Pluto fact sheet (Charon)"}},
        {Map::Io, {0.62, 5.6917, 0.6200, true, "NSSDC Jovian satellite fact sheet"}},
        {Map::Europa, {0.68, 3.5404, 0.6800, true, "NSSDC Jovian satellite fact sheet"}},
        {Map::Ganymede, {0.44, 7.3085, 0.4400, true, "NSSDC Jovian satellite fact sheet"}},
        {Map::Callisto, {0.19, 3.9446, 0.1900, true, "NSSDC Jovian satellite fact sheet"}},
        {Map::Rhea, {0.7, 7.2634, 0.7000, true, "NSSDC Saturnian satellite fact sheet"}},
        {Map::Triton, {0.72, 3.1124, 0.7200, true, "NSSDC Neptunian satellite fact sheet"}},
        {Map::Phobos, {0.07, 0.3799, 0.0700, true, "NSSDC Mars fact sheet (Phobos)"}},
    };
    for (const auto& e : kAlbedo)
        if (e.m == m) return &e.a;
    return nullptr;
}

bool measuredColour(const std::string& body, int rgb[3]) {
    // tools/map_albedo_colour.py: the albedo spectrum of Table 7, all 12 bands (Johnson U B V R I, Cousins Rc Ic, Sloan u' g' r' i' z'),
    // linear between their effective wavelengths and flat outside them -> CIE 1931 XYZ under D65 -> sRGB. The Sun's light is taken as
    // white, as a screen's white. (Venus is almost exactly white: CIE x, y 0.318, 0.336 against D65's 0.313, 0.329.)
    static const struct { const char* name; int r, g, b; } kColour[] = {
        {"Mercury", 114, 106, 95}, {"Venus", 218, 216, 211}, {"Earth", 165, 177, 190}, {"Mars", 140, 114, 85},
        {"Jupiter", 197, 194, 182}, {"Saturn", 209, 188, 164}, {"Uranus", 149, 186, 198}, {"Neptune", 138, 178, 197},
    };
    for (const auto& c : kColour)
        if (body == c.name) { rgb[0] = c.r; rgb[1] = c.g; rgb[2] = c.b; return true; }
    return false;
}

void pointColour(const std::string& body, const char* markerHex, int rgb[3]) {
    if (measuredColour(body, rgb)) return;
    unsigned v = 0;
    const char* h = markerHex && markerHex[0] == '#' ? markerHex + 1 : "a4a4a4";
    for (int i = 0; i < 6 && h[i]; i++) v = v * 16 + unsigned(std::isdigit(static_cast<unsigned char>(h[i])) ? h[i] - '0' : std::tolower(static_cast<unsigned char>(h[i])) - 'a' + 10);
    rgb[0] = int(v >> 16 & 255); rgb[1] = int(v >> 8 & 255); rgb[2] = int(v & 255);
}

bool decodeMap(Map m, MapImage& out) {
    out = MapImage{};
    const MapInfo& mi = mapInfo(m);
    if (mi.id == Map::None) return false;
    for (const EmbeddedMap* e = kEmbeddedMaps; e->name; e++) {
        if (std::strcmp(e->name, mi.file) != 0) continue;
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load_from_memory(e->data, static_cast<int>(e->size), &w, &h, &n, 4);
        if (!px) return false;
        if (w == mi.w && h == mi.h) { out.w = w; out.h = h; out.rgba.assign(px, px + static_cast<std::size_t>(w) * h * 4); }
        stbi_image_free(px);
        if (out.w > 0 && m == Map::Earth) {   // 0.77.0: the clouds (assets/maps/earth_clouds.jpg) in the alpha channel: each byte / 255 is the cloud cover (render/shading.h cloudsOver)
            // 0.112.0: the ground is 4096 x 2048 and NASA's cloud layer only 2048 x 1024 (no larger one is published with the 2002 Blue Marble): each ground texel takes the
            // layer bilinearly at its own centre (weights 9, 3, 3, 1 over 16 of the four layer texels around it; longitude wraps, latitude is clamped). No detail is added.
            int cw = 0, ch = 0;
            std::vector<std::uint8_t> cl;
            const bool same = decodeEarthClouds(cw, ch, cl) && cw == w && ch == h, half = !same && cw > 0 && 2 * cw == w && 2 * ch == h;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    std::uint8_t a = 0;   // no clouds rather than a white Earth (the layer missing)
                    if (same) a = cl[std::size_t(y) * cw + x];
                    else if (half) {
                        const int sx = x / 2, sy = y / 2, nx = (x % 2 ? sx + 1 : sx - 1 + cw) % cw, ny = std::clamp(y % 2 ? sy + 1 : sy - 1, 0, ch - 1);
                        a = static_cast<std::uint8_t>((9 * cl[std::size_t(sy) * cw + sx] + 3 * cl[std::size_t(sy) * cw + nx] + 3 * cl[std::size_t(ny) * cw + sx] + cl[std::size_t(ny) * cw + nx] + 8) / 16);
                    }
                    out.rgba[4 * (std::size_t(y) * w + x) + 3] = a;
                }
        }
        if (out.w > 0 && out.h >= 2 && m != Map::Sky) {   // 0.102.1: unify equirectangular polar rows (row 0 and last row) so poles (e.g. earth_clouds.jpg) show no radial starburst pinch
            for (const int row : {0, out.h - 1}) {
                std::size_t sum[4] = {0, 0, 0, 0};
                const std::size_t base = static_cast<std::size_t>(row) * static_cast<std::size_t>(out.w) * 4;
                for (int x = 0; x < out.w; x++)
                    for (int ch = 0; ch < 4; ch++) sum[ch] += out.rgba[base + static_cast<std::size_t>(x) * 4 + ch];
                std::uint8_t mean[4];
                for (int ch = 0; ch < 4; ch++) mean[ch] = static_cast<std::uint8_t>((sum[ch] + static_cast<std::size_t>(out.w) / 2) / static_cast<std::size_t>(out.w));
                for (int x = 0; x < out.w; x++)
                    for (int ch = 0; ch < 4; ch++) out.rgba[base + static_cast<std::size_t>(x) * 4 + ch] = mean[ch];
            }
        }
        return out.w > 0;
    }
    return false;
}

bool decodeEarthClouds(int& w, int& h, std::vector<std::uint8_t>& grey) {
    w = h = 0; grey.clear();
    for (const EmbeddedMap* c = kEmbeddedMaps; c->name; c++) {
        if (std::strcmp(c->name, "earth_clouds") != 0) continue;
        int n = 0;
        unsigned char* cp = stbi_load_from_memory(c->data, static_cast<int>(c->size), &w, &h, &n, 1);
        if (!cp) { w = h = 0; return false; }
        grey.assign(cp, cp + std::size_t(w) * std::size_t(h));
        stbi_image_free(cp);
        return true;
    }
    return false;
}

void albedoPrescale(Map m, MapImage& img) {
    const MapAlbedo* a = mapAlbedo(m);
    if (!a || img.w <= 0 || img.h <= 0 || a->factor == 1.0) return;   // (factor 1, no texel over 1: the same bytes; the alpha channel (Earth's clouds) is never changed)
    const double k = a->factor;
    const bool lin = mapInfo(m).linear;
    double dec[256], thr[255];
    for (int b = 0; b < 256; b++) dec[b] = mapDecode(m, b);
    for (int b = 0; b < 255; b++) {   // the byte whose code value is nearest: its encoded value rounded, as lround(255 x encode(v)) (ties aside)
        const double c = (b + 0.5) / 255.0;
        thr[b] = lin ? c : (c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
    }
    // 0.112.0: the bytes of a texel with no channel over 1 come from a table (the same nearest byte as the search below, without the search: most texels are not clipped)
    std::uint8_t direct[256];
    for (int b = 0; b < 256; b++) direct[b] = static_cast<std::uint8_t>(std::upper_bound(thr, thr + 255, dec[b] * k) - thr);
    const std::size_t n = std::size_t(img.w) * std::size_t(img.h);
    for (std::size_t i = 0; i < n; i++) {
        std::uint8_t* p = &img.rgba[4 * i];
        double v[3] = {dec[p[0]] * k, dec[p[1]] * k, dec[p[2]] * k};
        if (v[0] <= 1.0 && v[1] <= 1.0 && v[2] <= 1.0) { for (int c = 0; c < 3; c++) p[c] = direct[p[c]]; continue; }
        const double mx = std::max(1.0, std::max(v[0], std::max(v[1], v[2])));   // render/shading.h albedoScaled: over 1, divided by its largest channel
        for (int c = 0; c < 3; c++) p[c] = static_cast<std::uint8_t>(std::upper_bound(thr, thr + 255, v[c] / mx) - thr);
    }
}

void planetUV(Map m, double lon, double lat, double& u, double& v) {
    const double c = mapInfo(m).lonCentreDeg * kPi / 180;
    u = (lon - c) / (2 * kPi) + 0.5;
    u -= std::floor(u);
    v = 0.5 - lat / kPi;
}

void skyUV(double l, double b, double& u, double& v) {
    u = 0.5 - l / (2 * kPi);
    u -= std::floor(u);
    v = 0.5 - b / kPi;
}

// 0.94.0: one grey channel from a PNG in memory (orbit/sun_photo.cpp); false when it cannot be read
bool decodeGreyPng(const unsigned char* data, std::size_t size, int& w, int& h, std::vector<std::uint8_t>& grey) {
    w = h = 0; grey.clear();
    if (!data || size < 8 || size > 0x7fffffffu || std::memcmp(data, "\x89PNG", 4) != 0) return false;
    int n = 0;
    unsigned char* px = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &n, 1);
    if (!px || w <= 0 || h <= 0) { if (px) stbi_image_free(px); w = h = 0; return false; }
    grey.assign(px, px + std::size_t(w) * std::size_t(h));
    stbi_image_free(px);
    return true;
}

}  // namespace render
