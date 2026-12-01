// 0.101.0: Procedural "Equations paper" visual skin for the Black Hole Lab (DECISIONS.md 1 Dec 2026; PLAN_BLACKHOLE.md step 7).
// Generates a seamless equirectangular warm off-white matte paper map covered in the real, verified equations used by the lab
// (Kerr metric, horizon r+-, ergosphere, photon orbits, ISCO, Carter's Q, null geodesics, elliptic integrals, Page-Thorne flux,
// Synge's shadow, Doppler shift g, Reinhard tone curve, Done et al. colour correction, CIE glare), with 1/cos(latitude)
// horizontal compensation and clean polar caps. No external image asset or font library dependency.
#pragma once

#include <cstdint>
#include <vector>

namespace blackhole {

struct EqPaperImage {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;   // sRGB RGBA8, w * h * 4 bytes, row 0 = north pole (matches render::Map::Sky)
};

// Generates the procedural equirectangular Equations paper texture (default 4096 x 2048).
EqPaperImage generateEquationsPaper(int w = 4096, int h = 2048);

// Lazily generated, thread-safe cached 4096 x 2048 paper texture (generated once on first use).
const EqPaperImage& equationsPaper();

// Whether the cached texture has already been generated.
bool equationsPaperReady();

// CPU reference sampler at a unit direction in the sky/galactic frame (gx, gy, gz), matching shader mapUV + bilinear + decS.
void sampleEquationsPaper(const EqPaperImage& img, double gx, double gy, double gz, double outLin[3]);

// Monochrome black-ink / charcoal wash compositing for the gas disc on Equations paper (linear light; exact twin of shaders.h).
void paperInkBlend(const double backLin[3], const double discLin[3], double tr, double outLin[3]);

}  // namespace blackhole
