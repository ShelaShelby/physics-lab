// 0.104.0: the Collider Lab's picture. It is drawn with the 2D renderer (render/renderer2d.h), whose lines, triangles and dots the GPU draws
// (Vulkan). The CPU only projects the event's points (lab.h Projection), a few thousand a frame. The detector is a cut-away of concentric
// cylinders: the beam pipe, the silicon tracker's layers, the electromagnetic and hadron calorimeters and the muon chambers. Charged tracks
// curve in the field. Neutral particles are dashed lines to their decay points. Neutrinos are dotted. Energy deposits are bars on the layer
// they hit. The missing transverse momentum is an arrow in the plane across the beam.
// 0.108.0: the 3D view through a pinhole camera, its walls and cut faces lit, the parts sorted far to near; deposits are 3D towers; the
// tracks fade a little with depth; Collide's flight draws the event at the lab time lab.h shownTime gives.
#pragma once

#include "app/prefs.h"
#include "collider/lab.h"
#include "render/renderer2d.h"

namespace collider {

struct ViewStats {
    int segments = 0;                            // lines drawn this frame
    int tracks = 0, deposits = 0, hits = 0;
};

class ColliderView {
public:
    // w, h: the picture (canvas units); cx, cy: where the collision point is drawn
    void draw(render::Renderer2D& r, const Settings& s, const State& st, double w, double h, double cx, double cy, const app::ThemeColors& c);
    const ViewStats& stats() const { return stats_; }
    const Projection& lastProjection() const { return proj_; }
private:
    ViewStats stats_;
    Projection proj_;
};

// the colour the picture gives a particle (the card's swatch uses the same)
render::Color particleColor(int id, const app::ThemeColors& c);

}  // namespace collider
