// 0.101.1: the Equations paper skin's atlas (blackhole/equations_paper.h THE ATLAS; Option B, DECISIONS.md 1 Dec 2026), made with the bundled fonts.
// Written before the atlas code. What 0.101.0's sky map failed: writing everywhere on the background (now the paper has none: the atlas has no background
// channel at all), giant tilted stick-figure lines (now font glyphs at a fixed size per ring), no structure tied to the disc (now rings in ln r with
// orbital lines on their edges). Checks:
//   1. the atlas is made from the bundled fonts with every glyph found (no missing code point), at kPaperW x kPaperH, in under 0.5 s (printed; the owner's
//      PC is the reference: GitHub's machines are slower, so the time is checked against 2 s there)
//   2. r (the disc): every ring band holds ink; each ring's edge has an orbital line across the whole width; the ink is crisp (most inked pixels nearly full)
//      and the text is not giant (no vertical stroke in a ring's text is taller than 0.8 of the band: a glyph fits its ring)
//   3. g (the horizon): ink near the equator, none in the polar caps (theta < 25 deg or > 155 deg)
//   4. b (the grain): centred on 128 and gentle
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "blackhole/equations_paper.h"

using namespace blackhole;

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
    if (!ok) failures++;
}

int main() {
    EqAtlasInfo info;
    const EqPaperImage img = generateEquationsPaper(kPaperW, kPaperH, &info);
    const int W = img.w, H = img.h;
    const auto at = [&](int x, int y, int c) { return static_cast<int>(img.rgba[(static_cast<std::size_t>(y) * W + x) * 4 + c]); };
    check(W == kPaperW && H == kPaperH && img.rgba.size() == static_cast<std::size_t>(W) * H * 4, "1. the atlas is " + std::to_string(W) + " x " + std::to_string(H));
    std::string miss;
    for (std::uint32_t cp : info.missing) { char b[16]; std::snprintf(b, sizeof b, "U+%04X ", static_cast<unsigned>(cp)); miss += b; }
    check(info.missing.empty(), "1. every glyph is in the bundled fonts (missing: " + (miss.empty() ? std::string("none") : miss) + ")");
    check(info.glyphs > 1000, "1. glyphs drawn: " + std::to_string(info.glyphs));
    std::printf("PLEQATLAS ms=%.1f glyphs=%d rings=%d lines=%d\n", info.ms, info.glyphs, info.discRings, info.horizonLines);
    check(info.ms < 2000, "1. made in " + std::to_string(info.ms) + " ms (the owner's PC: under 500)");

    // 2. the disc
    check(info.discRings == kPaperRings, "2. every ring has equations (" + std::to_string(info.discRings) + " of " + std::to_string(kPaperRings) + ")");
    const double band = static_cast<double>(H) / kPaperRings;
    int ringsInked = 0, ringsLined = 0;
    long inked = 0, full = 0;
    int tallest = 0;
    for (int i = 0; i < kPaperRings; i++) {
        const int y0 = static_cast<int>(std::ceil(i * band)), y1 = static_cast<int>(std::floor((i + 1) * band));
        long ink = 0;
        bool lined = false;
        for (int y = y0; y < y1; y++) {
            int across = 0;
            for (int x = 0; x < W; x++) {
                const int v = at(x, y, 0);
                if (v > 128) across++;
                if (v > 30) { inked++; if (v > 200) full++; }
            }
            if (across > 0.98 * W) lined = true;
            if (y > y0 + 0.15 * band && y < y1 - 0.15 * band) for (int x = 0; x < W; x++) if (at(x, y, 0) > 128) ink++;
        }
        if (ink > 20000) ringsInked++;
        if (lined) ringsLined++;
        for (int x = 0; x < W; x += 2) {                  // the tallest vertical run of ink between the ring's line rows
            int run = 0;
            for (int y = y0 + static_cast<int>(0.1 * band); y < y1 - static_cast<int>(0.1 * band); y++) { run = at(x, y, 0) > 128 ? run + 1 : 0; if (run > tallest) tallest = run; }
        }
    }
    check(ringsInked == kPaperRings, "2. ink in the text part of every ring (" + std::to_string(ringsInked) + ")");
    check(ringsLined == kPaperRings, "2. an orbital line all the way round every ring (" + std::to_string(ringsLined) + ")");
    check(inked > 0 && full > 0.35 * inked, "2. crisp ink: " + std::to_string(full) + " of " + std::to_string(inked) + " inked texels nearly full");
    check(tallest > 0.15 * band && tallest < 0.8 * band, "2. glyphs fit their ring (tallest stroke " + std::to_string(tallest) + " texels, band " + std::to_string(static_cast<int>(band)) + ")");

    // 3. the horizon
    long cap = 0, eq = 0;
    for (int y = 0; y < H; y++) {
        const double th = (y + 0.5) / H * 180.0;
        for (int x = 0; x < W; x++) {
            const int v = at(x, y, 1);
            if ((th < 25 || th > 155) && v > 0) cap++;
            if (th > 80 && th < 100 && v > 128) eq++;
        }
    }
    check(info.horizonLines == 5, "3. five lines of equations on the horizon (" + std::to_string(info.horizonLines) + ")");
    check(eq > 20000, "3. white ink near the horizon's equator (" + std::to_string(eq) + ")");
    check(cap == 0, "3. empty polar caps (" + std::to_string(cap) + " inked texels)");

    // 4. the grain
    double sum = 0, sum2 = 0;
    for (int y = 0; y < H; y += 3)
        for (int x = 0; x < W; x += 3) { const double g = at(x, y, 2); sum += g; sum2 += g * g; }
    const double n = static_cast<double>((H + 2) / 3) * ((W + 2) / 3), mean = sum / n, sd = std::sqrt(std::max(sum2 / n - mean * mean, 0.0));
    check(std::fabs(mean - 128) < 10 && sd > 5 && sd < 60, "4. grain mean " + std::to_string(mean) + ", spread " + std::to_string(sd));

    // 5. 0.101.2: strict physical placement (disc vs horizon equation sets are disjoint and match their region)
    std::set<std::string> discSet, horSet;
    for (const char* t : discEquationTags()) discSet.insert(t);
    for (const char* t : horizonEquationTags()) horSet.insert(t);
    bool disjoint = true;
    for (const std::string& t : discSet) if (horSet.count(t)) disjoint = false;
    check(disjoint && discSet.count("omega_orbit") && discSet.count("isco_rms") && discSet.count("flux_Iobs_Teff") && discSet.count("radial_R_Delta") &&
          !discSet.count("horizon_rpm") && !discSet.count("horizon_omegaH") && !discSet.count("static_limit") && !discSet.count("photon_orbit") && !discSet.count("synge_shadow") && !discSet.count("kerr_metric"),
          "5. disc equations contain only orbital/disc/ray formulas (no horizon/shadow/metric)");
    check(horSet.count("horizon_rpm") && horSet.count("horizon_omegaH") && horSet.count("kerr_metric") && horSet.count("frame_dragging") &&
          horSet.count("static_limit") && horSet.count("photon_orbit") && horSet.count("synge_shadow"),
          "5. horizon equations contain horizon, spacetime, and shadow formulas");

    // 6. 0.102.2: generateEquationsPaper() returns a local buffer without retaining the 33.5 MB static global cache
    check(!equationsPaperReady(), "6. generateEquationsPaper() does not populate the static CPU equationsPaper() cache");

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
