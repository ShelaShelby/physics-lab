// 0.112.0 (the owner, 12 Dec 2026: Neptune and Jupiter zoomed in at 2560 x 1369): the marks drawn over a ball step back when the ball fills the window.
// The pink selection ring (orbit_view.cpp hiRing, hiEllipse) and the moons' orbit lines (drawn after their planet, so they cross its face) are multiplied
// by this factor. A drawing choice, not physics: s is the ball's drawn radius over half the window's short side (1: the ball touches the short edges);
// the marks are full up to s = 0.35, gone from s = 0.7, and smoothstep between. At the system and moon zooms the balls are far smaller, so nothing changes there.
#pragma once

#include <algorithm>

namespace orbit {

inline double closeUpFade(double ballRadiusPx, double windowW, double windowH) {
    const double half = 0.5 * std::max(1.0, std::min(windowW, windowH));
    const double t = std::clamp((ballRadiusPx / half - 0.35) / (0.7 - 0.35), 0.0, 1.0);
    return 1.0 - t * t * (3.0 - 2.0 * t);
}

}  // namespace orbit
