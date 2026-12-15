#pragma once
#include "sandbox.h"
#include <cmath>
#include <vector>

namespace orbit {
struct SandboxView {
    sandbox::World world;
    sandbox::Kind tool=sandbox::Select;
    bool automatic=false, aiming=false, tracking=false, gpu=false, inspect=false;
    Vec3 start, velocity, centre, right{1,0,0}, up{0,1,0};
    double px=1, originX=0, originY=0;
    struct Mark { int index; double x,y,r,depth; };
    std::vector<Mark> marks;
    Vec3 position(double x,double y) const {
        return centre+(right*(x-originX)+up*(originY-y))*(1/px);
    }
    void press(double x,double y) {
        if (tool==sandbox::Select) return;
        start=position(x,y);
        velocity={};
        aiming=true;
    }
    void aim(double x,double y) {
        velocity=automatic?world.circular(start,cross(right,up)):(position(x,y)-start)*(1/units::kSimTime);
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
            double d=std::hypot(m.x-x,m.y-y);
            if ((d<=12 || d<=m.r) && d<=best) { best=d; world.selected=m.index; }
        }
        tracking=false;
        inspect=world.selected>=0;
    }
};
}
