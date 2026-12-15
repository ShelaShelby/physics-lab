#include "sandbox.h"
#include "nbody.h"
#include "solar_data.h"
#include <algorithm>
#include <cmath>

namespace orbit::sandbox {
using namespace units;
void World::note(const std::string& s) {
    log.push_front(s);
    if (log.size()>4) log.pop_back();
}
void World::add(Kind k, Vec3 x, Vec3 v) {
    if (bodies.size()>=capacity) { note("64 bodies • delete one to add another"); return; }
    Object b;
    b.kind=k;
    b.x=x;
    b.v=v;
    switch (k) {
    case Asteroid: b.name="Asteroid"; b.gm=kRealGMCeres; b.size=kDwarfs[0].diameterKm*kKm/2; break;
    case Earth: b.name="Earth"; b.gm=kRealGMEarthAlone; b.size=kPlanets[2].radiusKm*kKm; break;
    case Jupiter: b.name="Jupiter"; b.gm=kRealGM[5]; b.size=kPlanets[4].radiusKm*kKm; break;
    case Star: b.name="Star"; b.gm=kGMSun; b.size=kSunRadius; break;
    case Hole: b.name="Black Hole"; b.gm=3*kGMSun; break;
    default: return;
    }
    b.visual=k==Hole?"Hole":b.name;
    selected=int(bodies.size());
    bodies.push_back(b);
}
void World::incoming(Kind k) {
    // Aim along the line to the most massive body. The speed and offset are scenario choices.
    auto it=std::max_element(bodies.begin(),bodies.end(),[](auto& a,auto& b){return a.gm<b.gm;});
    Vec3 x{},v{};
    if (it!=bodies.end()) { x=it->x; v=it->v; }
    add(k,x+Vec3{2*kAU,0,0},v-Vec3{std::sqrt(2*kGMSun/kAU),0,0});
}
void World::reset(Preset p) {
    *this=World{};
    preset=p;
    const double speed=std::sqrt(kGMSun/kAU);
    if (p==Solar || p==Rogue) {
        const auto s=nbodyStartState();
        for (int i=0;i<kNBodies;i++) {
            Object b;
            b.kind=i==0?Star:i==3?Earth:i==5?Jupiter:Planet;
            b.name=i?kPlanets[i-1].name:"Sun";
            b.visual=b.name;
            b.size=i?kPlanets[i-1].radiusKm*kKm:kSunRadius;
            b.gm=kRealGM[i]; // Earth includes the Moon, as in the real integrator.
            b.x=s.x[i];
            b.v=s.v[i];
            bodies.push_back(b);
        }
        if (p==Rogue) incoming(Hole);
    } else if (p==Binary) {
        for (int sign : {-1,1}) add(Star,{sign*kAU/2,0,0},{0,sign*speed/std::sqrt(2.),0});
        add(Earth,{4*kAU,0,0},{0,speed/std::sqrt(2.),0});
    } else if (p==Dance) {
        // Simó, Fig. 1 of Chenciner & Montgomery (2000), data/sandbox/figure8.extract.txt.
        const Vec3 x=Vec3{.97000436,-.24308753,0}*kAU;
        const Vec3 v=Vec3{-.93240737,-.86473146,0}*speed;
        add(Star,x,v*(-.5));
        add(Star,x*(-1),v*(-.5));
        add(Star,{},v);
    }
    if (p==Binary || p==Dance) {
        int n=0;
        for (auto& b:bodies) if (b.kind==Star) b.name+=" "+std::to_string(++n);
    }
    selected=-1;
}
void World::erase(int i) {
    if (selected==i) selected=-1;
    if (selected>i) --selected;
    bodies.erase(bodies.begin()+i);
}
Vec3 World::lightDirection(Vec3 x) const {
    // All stars use the Sun's surface brightness. Rank their apparent areas by R² / d².
    double best=0;
    Vec3 direction{};
    for (const auto& star:bodies) if (star.kind==Star) {
        const Vec3 delta=star.x-x;
        const double d=length(delta);
        if (d>0 && star.radius()/d>best) {
            best=star.radius()/d;
            direction=delta*(1/d);
        }
    }
    return direction;
}
Vec3 World::circular(Vec3 x, Vec3 normal) const {
    double strongest=0;
    Vec3 result{};
    for (auto& b:bodies) {
        Vec3 d=x-b.x;
        double r=length(d);
        if (!r) return b.v;
        if (b.gm/(r*r)<=strongest) continue;
        strongest=b.gm/(r*r);
        Vec3 tangent=cross(normal,d);
        if (length(tangent)<1e-12*r) tangent=cross(std::abs(d.x)<.9*r?Vec3{1,0,0}:Vec3{0,1,0},d);
        result=b.v+tangent*(std::sqrt(b.gm/r)/length(tangent));
    }
    return result;
}
static Vec3 pull(Vec3 x,const std::vector<Object>& bodies) {
    Vec3 a{};
    for (auto& b:bodies) {
        Vec3 d=b.x-x;
        double r=std::max(length(d),b.radius());
        a=a+d*(b.gm/(r*r*r));
    }
    return a;
}
std::vector<Vec3> World::predict(Vec3 x,Vec3 v) const {
    // Velocity Verlet test particle in the instantaneous field.
    std::vector<Vec3> path;
    Vec3 a=pull(x,bodies);
    for (int i=0;i<320;i++) {
        double h=2*kDay;
        for (auto& b:bodies) {
            double r=length(x-b.x);
            if (r<=b.radius()) return path;
            h=std::min(h,.025*r/std::max(length(v),std::sqrt(b.gm/r)));
        }
        v=v+a*(h/2);
        x=x+v*h;
        a=pull(x,bodies);
        v=v+a*(h/2);
        path.push_back(x);
    }
    return path;
}
void World::contacts() {
    for (int i=0;i<int(bodies.size());i++) for (int j=i+1;j<int(bodies.size());j++) {
        Object& a=bodies[i];
        Object& b=bodies[j];
        if (length(a.x-b.x)>a.radius()+b.radius()) continue;
        if (b.kind==Hole || (a.kind!=Hole && b.gm>a.gm)) std::swap(a,b);
        Impact event;
        event.wave=a.kind==Hole;
        note(a.name+(event.wave?" swallowed ":" merged with ")+b.name);
        Vec3 impact=b.v-a.v;
        double sum=a.gm+b.gm;
        a.x=(a.x*a.gm+b.x*b.gm)*(1/sum);
        a.v=(a.v*a.gm+b.v*b.gm)*(1/sum);
        a.size=std::cbrt(a.size*a.size*a.size+b.size*b.size*b.size);
        a.gm=sum;
        event.x=a.x;
        if (!event.wave) {
            for (int k=0;k<32;k++) {
                double angle=2*kPi*k/32;
                Vec3 spray{std::cos(angle),std::sin(angle),std::sin(3*angle)};
                event.debris.push_back({a.x+spray*a.size,a.v+impact*.4+spray*(.6*length(impact)+std::sqrt(2*sum/a.size))});
            }
        }
        effects.push_back(event);
        if (effects.size()>12) effects.pop_front();
        if (selected==j) selected=i;
        erase(j);
        i=-1; // The new volume can touch an earlier neighbour.
        break;
    }
}
void World::animate(double dt) {
    for (auto& e:effects) e.age+=dt;
    while (!effects.empty() && effects.front().age>=1.5) effects.pop_front();
}
void World::record(double seconds) {
    elapsed+=seconds;
    for (auto& event:effects) for (auto& p:event.debris) {
        // Tracers are visual only. Limit their drift near the remnant.
        double left=seconds;
        for (int step=0;step<32 && left>0;step++) {
            double h=left;
            for (const auto& b:bodies) {
                double r=std::max(length(p.x-b.x),b.radius());
                h=std::min(h,.1*r/std::max(length(p.v-b.v),std::sqrt(b.gm/r)));
            }
            p.v=p.v+pull(p.x,bodies)*h;
            p.x=p.x+p.v*h;
            left-=h;
        }
    }
    for (auto& b:bodies) {
        b.trail.push_back(b.x);
        if (b.trail.size()>180) b.trail.pop_front();
    }
}
double World::advance(double seconds) {
    contacts();
    if (bodies.size()<2) {
        for (auto& b:bodies) b.x=b.x+b.v*seconds;
        record(seconds);
        return seconds;
    }
    double done=0;
    for (int step=0;step<budget && done<seconds;step++) {
        double h=seconds-done;
        for (auto& a:bodies) for (auto& b:bodies) {
            if (&a==&b) break;
            double r=length(a.x-b.x);
            h=std::min(h,safety*r/std::max(length(a.v-b.v),std::sqrt((a.gm+b.gm)/r)));
        }
        minStep=std::min(minStep,h);
        // Yoshida's symmetric fourth-order composition of three drift-kick-drift steps.
        for (double c:{outer,1-2*outer,outer}) {
            double dt=c*h;
            for (auto& a:bodies) a.x=a.x+a.v*(dt/2);
            for (auto& a:bodies) for (auto& b:bodies) {
                if (&a==&b) break;
                Vec3 d=b.x-a.x;
                double r=length(d);
                Vec3 kick=d*(dt/(r*r*r));
                a.v=a.v+kick*b.gm;
                b.v=b.v-kick*a.gm;
            }
            for (auto& a:bodies) a.x=a.x+a.v*(dt/2);
        }
        done=h==seconds-done?seconds:done+h;
        contacts();
    }
    record(done);
    return done;
}
} // namespace orbit::sandbox
