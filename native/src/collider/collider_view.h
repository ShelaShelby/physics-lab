// Shared, timed world geometry. One upload for the three projections.
#pragma once
#include <vector>
#include <string>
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
    void draw(render::Renderer2D&,const Settings&,const State&,const Layout&,const app::ThemeColors&,bool gpu);
    const ViewStats& stats() const { return stats_; }
    Layout panes;
    bool onCard=false;
private:
    ViewStats stats_;
    std::vector<float> vertices_;
    std::vector<int> indices_;
    std::string theme_;
    Settings last_;
    double time_=-1;
    int track_=-1, deposit_=-1;
    std::uint64_t revision_=0;
};

// the colour the picture gives a particle (the card's swatch uses the same)
render::Color particleColor(int id, const app::ThemeColors& c);

}  // namespace collider
