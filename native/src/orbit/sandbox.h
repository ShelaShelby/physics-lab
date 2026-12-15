#pragma once
#include "vec3.h"
#include "units.h"
#include <deque>
#include <string>
#include <vector>

namespace orbit::sandbox {
enum Kind { Select, Asteroid, Earth, Jupiter, Star, Hole, Planet };
enum Preset { Solar, Empty, Binary, Dance, Rogue };
constexpr int capacity = 64, budget = 256;
constexpr double safety = .004;
inline const double outer = 1/(2-std::cbrt(2.0));
struct Object {
    Kind kind = Planet;
    std::string name, visual;
    double gm = 0, size = 0;
    Vec3 x, v;
    std::deque<Vec3> trail;
    double radius() const { return kind==Hole ? 2*gm/(units::kLightSpeed*units::kLightSpeed) : size; }
};
struct Particle { Vec3 x,v; };
struct Impact {
    Vec3 x;
    double age = 0;
    bool wave = false;
    std::vector<Particle> debris;
};
struct World {
    Preset preset = Empty;
    std::vector<Object> bodies;
    std::deque<Impact> effects;
    std::deque<std::string> log;
    int selected = -1;
    double elapsed = 0, minStep = 1e100;
    void reset(Preset p);
    void add(Kind k, Vec3 x, Vec3 v);
    void incoming(Kind k);
    void erase(int i);
    void note(const std::string& s);
    Vec3 lightDirection(Vec3 x) const;
    Vec3 circular(Vec3 x, Vec3 normal) const;
    std::vector<Vec3> predict(Vec3 x, Vec3 v) const;
    void contacts();
    double advance(double seconds);
    void animate(double wallSeconds);
    void record(double seconds);
};
} // namespace orbit::sandbox
