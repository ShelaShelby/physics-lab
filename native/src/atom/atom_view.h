// Drawing the Atom Lab picture: the electron's orbit or cloud, the nucleus at its real size, the
// nucleons and their quarks, photons, the spectral-line strip, decays, the scale bar, the readout.
// decDraw) and the engine's readout. Clouds, glows and gluon fields are instanced draws.
#pragma once

#include <string>
#include <vector>

#include "app/prefs.h"
#include "atom_sim.h"
#include "chart_draw.h"
#include "outline.h"
#include "render/renderer2d.h"

struct ImDrawList;

namespace atom {

struct Theme { render::Color fg, muted, accent, card, line, onacc; bool light; };
Theme theme(bool light);
Theme theme(const app::ThemeColors& c);          // the colours of the theme picked with 🎨

// 0.15 stage 5e: what the last frame drew for the marks, in the picture's own units (Bohr radii, counts), not in pixels: the automatic checks compare the old and the new UI with it
// (their pictures are different sizes). Filled by AtomView::draw; reading it costs nothing.
struct MarksDrawn {
    std::string outline = "none";          // which 90 % outline was drawn: none / side (Cloud) / slice / wire (Cloud 3D)
    int outlineOrb = -1;                   // its state (outlineStateId)
    double outlineMass = 0, outlineReach = 0;   // the probability inside it and how far it reaches, a0 (outline.h)
    std::size_t outlineSegs = 0;           // how many line pieces were drawn
    int phaseGroups = 0;                   // the cloud's colour groups (Sign: the two signs; Wheel: the phase steps); 0 = no cloud drawn
    bool cloudGpu = false;                 // 0.46 (C4): the Cloud 3D Glow dots were drawn by the GPU path (Renderer2D::cloudGpu)
    bool cloudOffView = false;             // 0.128.0: Cloud 3D at Quarks zoom with no dot on the picture: the cloud's groups and dots were not made (nothing of it shows)
    bool wheel = false;
    double info[4] = {0, 0, 0, 0};          // the info text's plate at the top left (x, y, w, h in points); w = 0: none
    double centre[2] = {-1, -1};            // 0.15 stage 5h: the picture's drawing centre (points)
    double label[4] = {0, 0, 0, 0};         // 0.15 stage 5h: the nucleus label's box (x, y, w, h in points); w = 0: none drawn
    double decayLog[4] = {0, 0, 0, 0};      // 0.107.1: the decay lines' block (x, y, w, h in points); w = 0: none drawn
    double scale[4] = {0, 0, 0, 0};         // 0.15 stage 5q: the scale bar with its label (x, y, w, h in points); for the automatic checks
    double infoPx = 0;                      // 0.15 stage 5h: the font size the info text asks for, in pixels (points x scale x text size)
    double ring[4] = {0, 0, 0, 0};          // the phase ring with its labels (x, y, w, h in points) when drawn; w = 0: not drawn
    int chainNodes = -1, chainEdges = -1;  // the decay chain drawn on the chart (-1: none)
    double nucleus[3] = {0, 0, 0};          // 0.20: the nucleus disc in the Nucleus, Nucleon and Quarks views (centre x, y and radius, points; radius 0: not one of those views)
    bool infoFoldable = false;              // 0.20: the info text is folded (or unfolded) because it would cover the nucleus: a click on its plate toggles it
    int chargeSlice = 0;                    // 0.129.0: the 2D charge slice was drawn (the discs drawn, 2: proton and neutron)
    int infoFolded = 0;                     // 0.20: how many of its rows are folded away now
};
const MarksDrawn& marksDrawn();
// 0.16 stage 5: what the nucleus part of the last frame cost, in counts and CPU time (for automatic checks and PL_DRAWSTAT; not GPU time)
// 0.66.0: cover = the blobs' quads' area inside the picture, summed (square points: what the card's fragment shader runs on, each layer's own quads), layers = the
// float or soft layers put on the picture (each a pass over the whole picture besides its quads)
struct NucleusStats { long blobs = 0, lines = 0, ringCalls = 0, blobRuns = 0; double cpuMs = 0, cover = 0; int layers = 0; long culled = 0; };   // culled: glow stacks left out (0.66.0)
const NucleusStats& nucleusStats();

class AtomView {
public:
    // Draws one frame of a picture w × h points at (originX, originY) in the window; uiScale turns
    // points into window pixels (for the text, which Dear ImGui draws). Also sets lab.s.layer, the
    void draw(render::Renderer2D& r, ImDrawList* text, double originX, double originY, double uiScale,
              AtomLab& lab, double w, double h, const app::ThemeColors& colours, double textScale = 1);
    // 0.56.1 (the benchmark): how many times the Slice view's outline contour was made (new pictures of atom.slice_drag) and the nucleus's Density grid
    long sliceContoursMade() const { return olSlice_.made(); }
    long densityGridsMade() const { return densGridsMade_; }

private:
    long densGridsMade_ = 0;
    std::string quarkKey_;                 // which nucleus the quark bookkeeping below belongs to
    std::vector<int> qset_;                // nucleons that show their quarks, in the order they were added
    std::string densKey_;                  // 0.22: which nucleus, axis (and deuteron spin state) the Density look's density belongs to
    NucleusChargeDensity densModel_;       // 0.54.1: the density itself (atom::nucleusChargeDensity) for the exact projection, and the projected grid with the view it belongs to
    std::string densGridKey_;
    std::vector<float> densGrid_;
    std::vector<render::Renderer2D::Blob> densBlobs_;
    std::string densBlobsKey_;             // 0.67.0: the grid and its place the squares were made for (a still picture makes them once)
    std::vector<float> densTable_;         // 0.67.0: the card's copy of the model's table (render/nucdens_card.h), and the model's number
    std::uint64_t densVersion_ = 0;
    std::vector<float> qf_;                // how far each nucleon's quarks have faded in
    double qNow_ = 0;
    ChartCache chartCache_;                // the chart's tiles / blocks and ground on the GPU (0.13 stage 4 part B); only used while lab.gpuChart is on
    SliceContour olSlice_;                 // the 90 % outline in the Slice view: kept until the orbital, the plane or the cut changes; with the GPU (0.13 stage 3) made by a compute job and a frame behind the cut (outline.h)
    std::vector<render::Renderer2D::Blob> blobs_;   // the blobs of one frame, kept so their buffer is not allocated again every frame (0.13 stage 4 part C)
    double cloudExpo_ = 0;                 // the cloud's exposure (Glow), smoothed over frames; 0 = not set yet
};

}  // namespace atom
