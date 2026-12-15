#pragma once
#include "sandbox.h"
#include "camera.h"
#include "label_clip.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace orbit {
struct SandboxView {
    sandbox::World world;
    sandbox::Kind tool=sandbox::Select;
    bool automatic=false, aiming=false, tracking=false, gpu=false, inspect=false;
    Vec3 start, velocity;
    ViewCam cam;
    bool followed() const {
        return tracking && world.selected>=0 && world.selected<int(world.bodies.size());
    }
    double zoomCapFor(double width,double height) const {
        if (!followed() || width<=0 || height<=0) return units::kZoomMax;
        const double radius=world.bodies[world.selected].radius();
        return closestBodyZoom(width,height,radius,units::kSimLength);
    }
    struct Mark { int index; Q q; double r; bool physical; LabelBox label{}; };
    std::vector<Mark> marks;
    Vec3 position(double x,double y) const {
        // Intersect the pinhole ray at Z=d, where its scale is exactly cam.px.
        const double X=cam.lx+(x-cam.ppx)/cam.px, Y=cam.ly+(cam.ppy-y)/cam.px;
        return cam.bc+cam.right()*X+cam.up()*Y+cam.normal()*cam.cd;
    }
    void press(double x,double y) {
        if (tool==sandbox::Select) return;
        start=position(x,y);
        velocity={};
        aiming=true;
    }
    void aim(double x,double y) {
        velocity=automatic?world.circular(start,cam.normal()):(position(x,y)-start)*(1/units::kSimTime);
    }
    void launch(double x,double y) {
        aim(x,y);
        aiming=false;
        world.add(tool,start,velocity);
        world.contacts();
        tracking=false;
        inspect=true;
    }
    void select(double x,double y) {
        double best=1e100;
        world.selected=-1;
        for (auto& m:marks) {
            const auto& b=m.label;
            if (b.x1>b.x0 && x>=b.x0 && x<=b.x1 && y>=b.y0 && y<=b.y1) {
                world.selected=m.index;
                break;
            }
            double d=std::hypot(m.q.first-x,m.q.second-y);
            if ((d<=12 || d<=m.r) && d<=best) { best=d; world.selected=m.index; }
        }
        tracking=false;
        inspect=world.selected>=0;
    }
};
}
