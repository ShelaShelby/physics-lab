#include "orbit/sandbox.h"
#include "orbit/sandbox_view.h"
#include <algorithm>
#include "orbit/nbody.h"
#include "orbit/units.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
using namespace orbit;
using namespace units;
using namespace orbit::sandbox;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d failed %s\n", __LINE__, #x); ++failures; } } while (false)

struct Totals {
    double energy = 0, scale = 0;
    Vec3 momentum, angular;
    explicit Totals(const World& w) {
        for (auto& b : w.bodies) {
            momentum = momentum + b.v*b.gm;
            scale += length(b.v)*b.gm;
            angular = angular + cross(b.x,b.v)*b.gm;
            energy += .5*b.gm*dot(b.v,b.v);
            for (auto& a : w.bodies) {
                if (&a == &b) break;
                energy -= a.gm*b.gm/length(a.x-b.x);
            }
        }
    }
};
static void run(World& w, double t) {
    for (int i=0; i<10000 && t>0; ++i) {
        double advanced = w.advance(t);
        CHECK(advanced>0 && advanced<=t);
        if (advanced<=0) break;
        t -= advanced;
    }
    CHECK(t==0);
}
static void conserve(World& w, double duration) {
    Totals a(w);
    run(w,duration);
    Totals b(w);
    CHECK(std::abs(b.energy/a.energy-1)<1e-8);
    CHECK(length(b.momentum-a.momentum)<1e-12*a.scale);
    CHECK(length(b.angular-a.angular)<1e-12*length(a.angular));
}
static void visuals() {
    World w;
    w.reset(Solar);
    const char* names[]={"Sun","Mercury","Venus","Earth","Mars","Jupiter","Saturn","Uranus","Neptune"};
    for (int i=0;i<kNBodies;i++) CHECK(w.bodies[i].visual==names[i]);
    const Vec3 earth=w.bodies[3].x, sun=w.bodies[0].x-earth;
    CHECK(length(w.lightDirection(earth)-sun*(1/length(sun)))<1e-12);
    w.add(Star,earth+Vec3{kAU/4,0,0},{});
    CHECK(w.lightDirection(earth).x>.999999);
    w.erase(w.selected);
    w.erase(0);
    CHECK(length(w.lightDirection(earth))==0);
    w.reset(Empty);
    w.add(Earth,{},{});
    w.add(Jupiter,{},{});
    w.contacts();
    CHECK(w.bodies.size()==1 && w.bodies.front().visual=="Jupiter");
    w.add(Hole,{},{});
    w.bodies.back().gm=kRealGMEarthAlone;
    w.contacts();
    CHECK(w.bodies.size()==1 && w.bodies.front().visual=="Hole" && w.bodies.front().kind==Hole);

    SandboxView box;
    auto& c=box.cam;
    c.W=1280; c.H=800; c.fx=-80; c.ox=45; c.oy=31;
    c.ppx=530; c.ppy=380; c.px=400/kAU; c.cd=.3*kAU;
    c.bc={kAU,-kAU,.5*kAU};
    for (bool tilted:{false,true}) {
        c.d3=tilted;
        if (tilted) { c.ca=std::cos(.7); c.sa=std::sin(.7); c.cb=std::cos(-1.1); c.sb=std::sin(-1.1); }
        c.finish();
        for (double x:{21.,520.,1137.}) {
            Vec3 p=box.position(x,237);
            Q q=c.proj(p.x,p.y,p.z);
            CHECK(std::hypot(q.first-x,q.second-237)<1e-6);
            CHECK(std::abs(q.dep-c.cd)<1e-4);
        }
    }
    for (Kind k:{Earth,Star,Hole}) {
        box.world.add(k,{},{});
        box.tracking=true;
        const double radius=box.world.bodies.back().radius();
        for (double width:{1280.,300.}) {
            const double cap=box.zoomCapFor(width,800);
            const double px=std::min(width,800.)*std::pow(10.,cap)/(34*kSimLength);
            CHECK(std::abs(focalFor(800)/px/radius-1.5)<1e-12);
            // Earth exceeds the old ceiling in portrait. In landscape 5.5 would enter Earth.
            if (k==Hole || (k==Earth && width==300)) CHECK(cap>kZoomMax);
        }
    }
}

int main() {
    visuals();
    World w;
    const double speed=std::sqrt(kGMSun/kAU), time=kAU/speed;
    for (double e : {0.,.6}) {
        w.reset(Empty);
        w.add(Star,{},{});
        w.add(Earth,{kAU*(1-e),0,0},{});
        const double mu=kGMSun+w.bodies[1].gm;
        w.bodies[1].v.y=std::sqrt(mu/kAU*(1+e)/(1-e));
        for (int i=1;i<=8;i++) {
            run(w,kPi*std::sqrt(kAU*kAU*kAU/mu));
            double r=length(w.bodies[1].x-w.bodies[0].x);
            Vec3 v=w.bodies[1].v-w.bodies[0].v;
            CHECK(std::abs(r/kAU-(1+(i%2?e:-e)))<1e-8);
            CHECK(std::abs((dot(v,v)-2*mu/r)*kAU/mu+1)<1e-8);
            CHECK(std::abs(v.x)<speed*1e-6);
        }
    }
    w.reset(Solar);
    auto state=nbodyStartState();
    CHECK(w.bodies.size()==kNBodies);
    for(int i=0;i<kNBodies;i++) {
        CHECK(length(w.bodies[i].x-state.x[i])==0 && length(w.bodies[i].v-state.v[i])==0);
        CHECK(w.bodies[i].gm==kRealGM[i]);
    }
    w.bodies.resize(5);
    conserve(w,kYear);
    w.reset(Empty);
    w.add(Star,{},{});
    w.add(Earth,{-kAU,kAU*.1,0},{2*speed,0,0});
    CHECK(Totals(w).energy>0);
    conserve(w,time);
    CHECK(w.minStep < time/10000 && w.bodies.size()==2);
    w.reset(Empty);
    Vec3 drift{0,0,speed};
    w.add(Star,{},drift);
    Vec3 r{kAU,0,0}, v=w.circular(r,{0,0,1});
    CHECK(length(cross(v-drift,cross(r,v-drift))*(1/kGMSun)-r*(1/kAU))<1e-10);
    w.add(Asteroid,r,v);
    for(int i=0;i<20;i++) {
        run(w,time*.4);
        CHECK(std::abs(length(w.bodies[1].x-w.bodies[0].x)/kAU-1)<2e-9);
    }
    for (Kind k : {Earth,Star,Hole}) {
        w.reset(Empty);
        w.add(k,{},drift);
        w.add(k==Hole?Hole:Earth,{1,0,0},{speed,0,0});
        Totals a(w);
        double m=w.bodies[0].gm+w.bodies[1].gm;
        double volume=std::pow(w.bodies[0].radius(),3)+std::pow(w.bodies[1].radius(),3);
        w.advance(1);
        CHECK(w.bodies.size()==1 && w.effects.size()==1);
        CHECK(w.bodies[0].gm==m && length(Totals(w).momentum-a.momentum)<1e-15*a.scale);
        CHECK(std::abs(w.bodies[0].radius()/(k==Hole?2*m/(kLightSpeed*kLightSpeed):std::cbrt(volume))-1)<1e-14);
        w.animate(10);
        CHECK(w.effects.empty());
    }
    w.reset(Rogue);
    run(w,kYear/2);
    CHECK(w.bodies.size()<10);
    bool swallowed=false;
    for (auto& e:w.effects) swallowed=swallowed || e.wave;
    CHECK(swallowed);
    w.reset(Empty);
    w.add(Star,{},{});
    auto prediction=w.predict(r,{0,speed,0});
    CHECK(prediction.size()==320);
    for (auto x:prediction) CHECK(std::abs(length(x)/kAU-1)<.001);
    w.add(Earth,r,{0,speed,0});
    double advanced=w.advance(100*kYear);
    CHECK(advanced>0 && advanced<kYear);
    w.reset(Binary);
    run(w,5*kYear);
    CHECK(w.bodies.size()==3 && length(w.bodies[1].x-w.bodies[0].x)<2*kAU && length(w.bodies[2].x)<8*kAU);
    w.reset(Dance);
    std::ifstream in(PL_DATA_DIR "/sandbox/figure8.extract.txt");
    std::string source((std::istreambuf_iterator<char>(in)),{});
    CHECK(source.find("6.32591398")!=std::string::npos);
    for (auto digits : {"0.97000436","0.24308753","0.93240737","0.86473146"})
        CHECK(source.find(digits)!=std::string::npos);
    auto initial=w.bodies;
    run(w,6.32591398*time);
    for(int i=0;i<3;i++) {
        CHECK(length(w.bodies[i].x-initial[i].x)<2e-6*kAU);
        CHECK(length(w.bodies[i].v-initial[i].v)<2e-6*speed);
    }
    w.reset(Solar);
    w.erase(0);
    // Keep Earth alone. With the other seven planets present it still accelerates.
    auto earth=w.bodies[2];
    w.bodies={earth};
    run(w,kDay);
    CHECK(length(w.bodies[0].x-(earth.x+earth.v*kDay))==0);
    std::printf("sandbox failures %d\n",failures);
    return failures?1:0;
}
