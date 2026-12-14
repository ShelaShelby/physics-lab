// 0.104.0: see collider_view.h.
// 0.108.0: the 3D view is a pinhole camera (lab.h Projection). Everything of the 3D picture (the shaded back walls and cut faces of the layers,
// the tracker's staves and rings, the tracks, the towers, the hits) is put in one list, sorted far to near and then drawn, so nearer things cover
// farther ones. Walls and towers are lit by one fixed light (Lambert: ambient plus the cosine of the light's angle to the face). The tracks fade
// a little with depth. The flight (lab.h shownTime) draws each track up to where it is at that lab time, and the hits, vertices and towers from
// the moment their particle reaches them.
#include "collider/collider_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include "collider/pdg.h"

namespace collider {

namespace {

using render::Color;

Color rgb(const app::Rgb& v, float a = 1.0f) { return {v.r, v.g, v.b, a}; }
Color hex(unsigned v, float a = 1.0f) { return {static_cast<float>((v >> 16) & 255) / 255.0f, static_cast<float>((v >> 8) & 255) / 255.0f, static_cast<float>(v & 255) / 255.0f, a}; }
Color mix(const Color& a, const Color& b, double t) {                     // a to b (t = 1: b); alpha from b
    const float k = static_cast<float>(std::max(0.0, std::min(1.0, t)));
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, b.a};
}

// world direction to the camera's frame (x right, y up, z towards the eye): the rotation of Projection::toScreen
V3 toView(const Projection& P, const V3& n) {
    const double x1 = P.ca * n.x + P.sa * n.z, z1 = -P.sa * n.x + P.ca * n.z;
    return {x1, P.cp * n.y - P.sp * z1, P.sp * n.y + P.cp * z1};
}
// the light, fixed to the camera: from the upper left, in front (unit)
const V3 kLight{-0.4472135955, 0.5962847940, 0.6666666667};
// Lambert: ambient 0.42 plus 0.58 x cos(angle to the light), of a face whose outward normal is n (world)
double lambert(const Projection& P, const V3& n) { return 0.42 + 0.58 * std::max(0.0, toView(P, n).dot(kLight)); }

struct Prim {
    enum Kind { Seg, Quad, Dot, Ring } kind = Seg;
    double a[8] = {};
    Color c;
};

// the picture's parts, sorted far to near (3D) before they are drawn
struct Scene {
    std::vector<Prim> prims;
    std::vector<std::pair<double, int>> keys;   // depth, index (the index keeps equal depths in the order they were put)
    void clear() { prims.clear(); keys.clear(); }
    void put(double depth, const Prim& p) {
        keys.emplace_back(std::isfinite(depth) ? depth : 0.0, static_cast<int>(prims.size()));
        prims.push_back(p);
    }
};

struct Pen {
    render::Renderer2D& r;
    const Projection& P;
    double w, h;
    ViewStats& st;
    Scene* scene = nullptr;                    // set: the parts go to the list (3D), else straight to the renderer
    bool visible(double x0, double y0, double x1, double y1) const {
        const double m = 20;
        return !((x0 < -m && x1 < -m) || (y0 < -m && y1 < -m) || (x0 > w + m && x1 > w + m) || (y0 > h + m && y1 > h + m));
    }
    void seg(double x0, double y0, double x1, double y1, double width, Color c, double depth) {
        if (!visible(x0, y0, x1, y1)) return;
        if (scene) { Prim p; p.kind = Prim::Seg; p.a[0] = x0; p.a[1] = y0; p.a[2] = x1; p.a[3] = y1; p.a[4] = width; p.c = c; scene->put(depth, p); }
        else r.line(x0, y0, x1, y1, width, c);
        st.segments++;
    }
    // a polyline of world points; dash and gap in pixels (0: solid). cue: the 3D depth cue (fainter farther away)
    void path(const std::vector<V3>& pts, double width, Color c, double dash = 0, double gap = 0, bool cue = false) {
        if (pts.size() < 2) return;
        double ax = 0, ay = 0, ad = 0;
        P.toScreen(pts[0], ax, ay, ad);
        double phase = 0;
        for (std::size_t i = 1; i < pts.size(); i++) {
            double bx = 0, by = 0, bd = 0;
            P.toScreen(pts[i], bx, by, bd);
            const double dm = 0.5 * (ad + bd);
            const Color cc = cue ? c.withAlpha(c.a * static_cast<float>(depthCue(dm))) : c;
            if (dash <= 0) seg(ax, ay, bx, by, width, cc, dm);
            else {
                const double len = std::hypot(bx - ax, by - ay);
                double t = 0;
                while (t < len) {
                    const double period = dash + gap;
                    const double inPeriod = std::fmod(phase, period);
                    const bool on = inPeriod < dash;
                    const double step = std::min(len - t, on ? dash - inPeriod : period - inPeriod);
                    if (on && len > 0) seg(ax + (bx - ax) * t / len, ay + (by - ay) * t / len, ax + (bx - ax) * (t + step) / len, ay + (by - ay) * (t + step) / len, width, cc,
                                           ad + (bd - ad) * (t + 0.5 * step) / len);
                    t += step; phase += step;
                    if (step <= 1e-9) break;
                }
            }
            ax = bx; ay = by; ad = bd;
        }
    }
    void circle(double rad, double z, double width, Color c, int n = 96) {
        static thread_local std::vector<V3> pts;                        // (0.123.0: its memory kept between calls)
        pts.clear();
        for (int i = 0; i <= n; i++) { const double a = 2 * kPi * i / n; pts.push_back({rad * std::cos(a), rad * std::sin(a), z}); }
        path(pts, width, c);
    }
    void dot(const V3& v, double rad, Color c) {
        double x = 0, y = 0, d = 0;
        P.toScreen(v, x, y, d);
        if (x < -rad || y < -rad || x > w + rad || y > h + rad) return;
        if (scene) { Prim p; p.kind = Prim::Dot; p.a[0] = x; p.a[1] = y; p.a[2] = rad; p.c = c; scene->put(d, p); }
        else r.disc(x, y, rad, c);
    }
    void ringAt(const V3& v, double rad, double width, Color c) {
        double x = 0, y = 0, d = 0;
        P.toScreen(v, x, y, d);
        if (x < -rad - 8 || y < -rad - 8 || x > w + rad + 8 || y > h + rad + 8) return;
        if (scene) { Prim p; p.kind = Prim::Ring; p.a[0] = x; p.a[1] = y; p.a[2] = rad; p.a[3] = width; p.c = c; scene->put(d + 1e-6, p); }
        else r.ring(x, y, rad, width, c);
    }
    // a flat four-cornered face of world points (a, b, c, d in turn), one colour
    void quad(const V3& qa, const V3& qb, const V3& qc, const V3& qd, Color c, double depthBias = 0) {
        double x[4], y[4], d[4];
        const V3* q[4] = {&qa, &qb, &qc, &qd};
        for (int i = 0; i < 4; i++) P.toScreen(*q[i], x[i], y[i], d[i]);
        const double m = 4;
        if ((x[0] < -m && x[1] < -m && x[2] < -m && x[3] < -m) || (x[0] > w + m && x[1] > w + m && x[2] > w + m && x[3] > w + m) ||
            (y[0] < -m && y[1] < -m && y[2] < -m && y[3] < -m) || (y[0] > h + m && y[1] > h + m && y[2] > h + m && y[3] > h + m)) return;
        for (int i = 0; i < 4; i++) if (!std::isfinite(x[i]) || !std::isfinite(y[i])) return;
        const double dm = 0.25 * (d[0] + d[1] + d[2] + d[3]) + depthBias;
        if (scene) { Prim p; p.kind = Prim::Quad; for (int i = 0; i < 4; i++) { p.a[2 * i] = x[i]; p.a[2 * i + 1] = y[i]; } p.c = c; scene->put(dm, p); }
        else { r.triangle(x[0], y[0], c, x[1], y[1], c, x[2], y[2], c); r.triangle(x[0], y[0], c, x[2], y[2], c, x[3], y[3], c); }
    }
    // 0.123.0: quad() for corners already on the screen (x, y, depth of each), the same tests and the same part
    void quadScreen(const double* x, const double* y, const double* d, Color c, double depthBias = 0) {
        const double m = 4;
        if ((x[0] < -m && x[1] < -m && x[2] < -m && x[3] < -m) || (x[0] > w + m && x[1] > w + m && x[2] > w + m && x[3] > w + m) ||
            (y[0] < -m && y[1] < -m && y[2] < -m && y[3] < -m) || (y[0] > h + m && y[1] > h + m && y[2] > h + m && y[3] > h + m)) return;
        for (int i = 0; i < 4; i++) if (!std::isfinite(x[i]) || !std::isfinite(y[i])) return;
        const double dm = 0.25 * (d[0] + d[1] + d[2] + d[3]) + depthBias;
        if (scene) { Prim p; p.kind = Prim::Quad; for (int i = 0; i < 4; i++) { p.a[2 * i] = x[i]; p.a[2 * i + 1] = y[i]; } p.c = c; scene->put(dm, p); }
        else { r.triangle(x[0], y[0], c, x[1], y[1], c, x[2], y[2], c); r.triangle(x[0], y[0], c, x[2], y[2], c, x[3], y[3], c); }
    }
    double depthCue(double depth) const {                   // 0.108.0: 1 at 3 m nearer than the collision point, 0.45 at 3 m farther (3D only)
        if (!(P.camDist > 0)) return 1.0;
        return 0.45 + 0.55 * std::max(0.0, std::min(1.0, (depth + 3.0) / 6.0));
    }
};

// 0.123.0: the scene's order, far (small depth) first and in the order put for equal depths: the order std::sort gave the (depth, index) pairs until 0.122.0,
// made by a stable radix sort on the depth's bits (each -0 made +0 first, as the comparison treats them equal), about 20,000 parts a frame in collider.material
void sortScene(Scene& sc, std::vector<int>& order) {
    struct KI { std::uint64_t k; int i; };
    static thread_local std::vector<KI> a, b;
    const std::size_t n = sc.keys.size();
    a.resize(n); b.resize(n);
    for (std::size_t j = 0; j < n; j++) {
        const double d = sc.keys[j].first + 0.0;                       // (-0 + 0 = +0)
        std::uint64_t u = 0;
        std::memcpy(&u, &d, sizeof u);
        u = (u >> 63) ? ~u : (u | (std::uint64_t(1) << 63));            // ascending as unsigned = ascending as double
        a[j] = {u, sc.keys[j].second};
    }
    for (int shift = 0; shift < 64; shift += 8) {
        std::size_t count[257] = {};
        for (std::size_t j = 0; j < n; j++) count[((a[j].k >> shift) & 255u) + 1]++;
        if (count[((a[0].k >> shift) & 255u) + 1] == n) continue;       // (every part has this byte alike: the pass changes nothing)
        for (int q = 0; q < 256; q++) count[q + 1] += count[q];
        for (std::size_t j = 0; j < n; j++) b[count[(a[j].k >> shift) & 255u]++] = a[j];
        a.swap(b);
    }
    order.resize(n);
    for (std::size_t j = 0; j < n; j++) order[j] = a[j].i;
}

void drawScene(render::Renderer2D& r, Scene& sc) {
    static thread_local std::vector<int> order;
    if (sc.keys.empty()) return;
    sortScene(sc, order);
    for (const int idx : order) {
        const Prim& p = sc.prims[static_cast<std::size_t>(idx)];
        switch (p.kind) {
        case Prim::Seg: r.line(p.a[0], p.a[1], p.a[2], p.a[3], p.a[4], p.c); break;
        case Prim::Quad:
            r.triangle(p.a[0], p.a[1], p.c, p.a[2], p.a[3], p.c, p.a[4], p.a[5], p.c);
            r.triangle(p.a[0], p.a[1], p.c, p.a[4], p.a[5], p.c, p.a[6], p.a[7], p.c);
            break;
        case Prim::Dot: r.disc(p.a[0], p.a[1], p.a[2], p.c); break;
        case Prim::Ring: r.ring(p.a[0], p.a[1], p.a[2], p.a[3], p.c); break;
        }
    }
}

// a filled ring across the beam (end-on view) between radii a and b
void annulus(render::Renderer2D& r, const Projection& P, double a, double b, Color c) {
    const int n = 128;
    for (int i = 0; i < n; i++) {
        const double t0 = 2 * kPi * i / n, t1 = 2 * kPi * (i + 1) / n;
        double x0, y0, x1, y1, x2, y2, x3, y3, d;
        P.toScreen({a * std::cos(t0), a * std::sin(t0), 0}, x0, y0, d);
        P.toScreen({b * std::cos(t0), b * std::sin(t0), 0}, x1, y1, d);
        P.toScreen({b * std::cos(t1), b * std::sin(t1), 0}, x2, y2, d);
        P.toScreen({a * std::cos(t1), a * std::sin(t1), 0}, x3, y3, d);
        r.triangle(x0, y0, c, x1, y1, c, x2, y2, c);
        r.triangle(x0, y0, c, x2, y2, c, x3, y3, c);
    }
}

// the colour a lit face takes: the layer's colour towards the theme's dark tone where the light is weak
Color litColor(const Color& base, const Color& dark, double k, float alpha) { return mix(dark, base, 0.35 + 0.65 * k).withAlpha(alpha); }

// 0.108.0: the back half of a barrel surface (3D view), the cut-away's far wall: its inside faces the camera, shaded by the light
void backWall(Pen& pen, double rad, double hz, Color c, Color dark, float alpha) {
    const V3 v = pen.P.viewDir();
    const int n = 96, nz = 6;
    for (int i = 0; i < n; i++) {
        const double t0 = 2 * kPi * i / n, t1 = 2 * kPi * (i + 1) / n, tm = 0.5 * (t0 + t1);
        if (std::cos(tm) * v.x + std::sin(tm) * v.y <= 0) continue;          // its outward normal faces the camera: the near half, left open
        const Color lc = litColor(c, dark, lambert(pen.P, {-std::cos(tm), -std::sin(tm), 0}), alpha);   // (the inside: its normal points to the axis)
        for (int j = 0; j < nz; j++) {
            const double z0 = -hz + 2 * hz * j / nz, z1 = -hz + 2 * hz * (j + 1) / nz;
            pen.quad({rad * std::cos(t0), rad * std::sin(t0), z0}, {rad * std::cos(t0), rad * std::sin(t0), z1}, {rad * std::cos(t1), rad * std::sin(t1), z1},
                     {rad * std::cos(t1), rad * std::sin(t1), z0}, lc, -1e-3);
        }
    }
}

// the angle of the cut (the plane through the beam across the view): where the side lines are
double cutAngle(const Projection& P) { const V3 v = P.viewDir(); return std::atan2(-v.x, v.y); }

// 0.108.0: the two cut faces of a layer's slab between its inner and outer cylinder (3D view): the cut-away's section, lit like a solid
void cutFaces(Pen& pen, const Cyl& in, const Cyl& out, Color c, Color dark, float alpha) {
    const double a0 = cutAngle(pen.P);
    const int nz = 6;
    for (double a : {a0, a0 + kPi}) {
        const double ca = std::cos(a), sa = std::sin(a);
        V3 n{-sa, ca, 0};                                                     // the face's normal: across the cut plane, towards the eye
        if (n.dot(pen.P.toEye({0.5 * (in.r + out.r) * ca, 0.5 * (in.r + out.r) * sa, 0})) < 0) n = n * -1.0;
        const Color lc = litColor(c, dark, lambert(pen.P, n), alpha);
        for (int j = 0; j < nz; j++) {
            const double f0 = -1 + 2.0 * j / nz, f1 = -1 + 2.0 * (j + 1) / nz;
            pen.quad({in.r * ca, in.r * sa, in.h * f0}, {in.r * ca, in.r * sa, in.h * f1}, {out.r * ca, out.r * sa, out.h * f1}, {out.r * ca, out.r * sa, out.h * f0}, lc);
        }
    }
}

// a cylinder's outline (3D view): both end circles and the two side lines where the cut is
void outline(Pen& pen, double rad, double hz, double width, Color c) {
    pen.circle(rad, -hz, width, c);
    pen.circle(rad, hz, width, c);
    const double a = cutAngle(pen.P);
    for (double t : {a, a + kPi}) pen.path({{rad * std::cos(t), rad * std::sin(t), -hz}, {rad * std::cos(t), rad * std::sin(t), -hz / 3}, {rad * std::cos(t), rad * std::sin(t), hz / 3},
                                            {rad * std::cos(t), rad * std::sin(t), hz}}, width, c);
}

// 0.108.0: a silicon layer's staves on the back half (lines along the beam) and its two end rings (3D view)
void siliconLayer(Pen& pen, double rad, double width, Color c) {
    const V3 v = pen.P.viewDir();
    const int n = std::max(8, static_cast<int>(std::lround(8 + 16 * rad)));
    for (int i = 0; i < n; i++) {
        const double t = 2 * kPi * (i + 0.5) / n;
        if (std::cos(t) * v.x + std::sin(t) * v.y <= 0) continue;
        const double x = rad * std::cos(t), y = rad * std::sin(t), hz = kTracker.h;
        pen.path({{x, y, -hz}, {x, y, -hz / 2}, {x, y, 0}, {x, y, hz / 2}, {x, y, hz}}, width, c);
    }
    pen.circle(rad, -kTracker.h, width, c, 64);
    pen.circle(rad, kTracker.h, width, c, 64);
}

// 0.108.0: a deposit's tower (lab.h depositTower): its faces that look at the camera, lit, with their edges
void tower(Pen& pen, const Tower& t, Color c, Color dark, Color edge, bool selected, Color halo, double sc) {
    const V3 axis = t.tip - t.base;
    const double len = std::sqrt(axis.dot(axis));
    if (!(len > 0)) return;
    const V3 dir = axis * (1.0 / len);
    const V3 U = t.u * t.half, Vv = t.v * t.half;
    V3 corner[8];
    for (int k = 0; k < 8; k++) {
        const V3 base = (k & 4) ? t.tip : t.base;
        corner[k] = base + U * ((k & 1) ? 1.0 : -1.0) + Vv * ((k & 2) ? 1.0 : -1.0);
    }
    struct Face { int a, b, c, d; V3 n; };
    const Face faces[6] = {{0, 1, 3, 2, dir * -1.0}, {4, 5, 7, 6, dir}, {0, 1, 5, 4, t.v * -1.0}, {2, 3, 7, 6, t.v}, {0, 2, 6, 4, t.u * -1.0}, {1, 3, 7, 5, t.u}};
    double cxs = 0, cys = 0, cd = 0;
    pen.P.toScreen(t.base + axis * 0.5, cxs, cys, cd);
    double sx[8], sy[8], sd[8];                                           // (0.123.0: each corner on the screen once; the faces and edges use these numbers)
    for (int k = 0; k < 8; k++) pen.P.toScreen(corner[k], sx[k], sy[k], sd[k]);
    // the tower's parts share one depth (its middle) and keep their order: a box's faces that look at the camera never overlap each other
    Scene* sc0 = pen.scene;
    static thread_local Scene local;                                       // (0.123.0: its memory kept between towers)
    local.clear();
    pen.scene = &local;
    for (const Face& f : faces) {
        const V3 mid = (corner[f.a] + corner[f.b] + corner[f.c] + corner[f.d]) * 0.25;
        if (f.n.dot(pen.P.toEye(mid)) <= 0) continue;                     // it looks away
        const int idx[5] = {f.a, f.b, f.c, f.d, f.a};
        double qx[4], qy[4], qd[4];
        for (int e = 0; e < 4; e++) { qx[e] = sx[idx[e]]; qy[e] = sy[idx[e]]; qd[e] = sd[idx[e]]; }
        pen.quadScreen(qx, qy, qd, litColor(c, dark, lambert(pen.P, f.n), 0.96f));
        for (int e = 0; e < 4; e++)
            pen.seg(sx[idx[e]], sy[idx[e]], sx[idx[e + 1]], sy[idx[e + 1]], (selected ? 2.0 : 0.9) * sc, selected ? halo : edge, 0.5 * (sd[idx[e]] + sd[idx[e + 1]]));
    }
    pen.scene = sc0;
    for (const Prim& p : local.prims) {
        if (sc0) sc0->put(cd, p);
        else if (p.kind == Prim::Quad) { pen.r.triangle(p.a[0], p.a[1], p.c, p.a[2], p.a[3], p.c, p.a[4], p.a[5], p.c); pen.r.triangle(p.a[0], p.a[1], p.c, p.a[4], p.a[5], p.c, p.a[6], p.a[7], p.c); }
        else if (p.kind == Prim::Seg) pen.r.line(p.a[0], p.a[1], p.a[2], p.a[3], p.a[4], p.c);
    }
}

}  // namespace

render::Color particleColor(int id, const app::ThemeColors& c) {
    const bool L = c.light;
    switch (kind(id)) {                                                   // Okabe & Ito's colour-blind-safe set, a darker or lighter shade per theme
    case Kind::Electron: return L ? hex(0x0072B2) : hex(0x56B4E9);
    case Kind::Muon: return L ? hex(0xC0392B) : hex(0xFF8A65);
    case Kind::Tau: return L ? hex(0x7B4FA0) : hex(0xC3A3E8);
    case Kind::Photon: return L ? hex(0xA07800) : hex(0xF0E442);
    case Kind::ChargedHadron: return L ? hex(0x00805E) : hex(0x3CCF9E);
    case Kind::NeutralHadron: return L ? hex(0xB0508A) : hex(0xE4A0C8);
    case Kind::Neutrino: return rgb(c.muted, 0.9f);
    default: return rgb(c.fg);
    }
}

void ColliderView::draw(render::Renderer2D& r, const Settings& s, const State& st, double w, double h, double cx, double cy, const app::ThemeColors& c) {
    stats_ = ViewStats{};
    proj_ = projection(s, w, h, cx, cy);
    const Projection& P = proj_;
    static Scene scene;                                                   // (kept between frames: its memory is reused)
    scene.clear();
    Pen pen{r, P, w, h, stats_};
    const bool threeD = !s.endOn;
    if (threeD) pen.scene = &scene;
    const Color line = rgb(c.line, 0.9f), muted = rgb(c.muted, 0.55f);
    const Color ecalC = c.light ? hex(0x2E8B57) : hex(0x5FD39A), hcalC = c.light ? hex(0xB86E2A) : hex(0xE7A35E), muonC = c.light ? hex(0x4A63B0) : hex(0x8EA6F0);
    const Color dark = c.light ? rgb(c.fg) : rgb(c.bg);                    // the shade's dark tone (light theme: the text's; dark theme: the page's)
    const double sc = std::max(1.0, std::min(w, h) / 800.0);              // line widths grow a little with the picture
    // the detector
    if (s.endOn) {
        if (s.muon) { annulus(r, P, kMuonIn.r, kMuonOut.r, muonC.withAlpha(0.10f)); for (const Cyl& m : kMuonStation) pen.circle(m.r, 0, 1.6 * sc, muonC.withAlpha(0.75f)); }
        if (s.hcal) annulus(r, P, kHcalIn.r, kHcalOut.r, hcalC.withAlpha(0.16f));
        if (s.ecal) annulus(r, P, kEcalIn.r, kEcalOut.r, ecalC.withAlpha(0.20f));
        if (s.tracker) { for (double rl : kSiliconR) pen.circle(rl, 0, 1.0 * sc, muted); pen.circle(kTracker.r, 0, 1.2 * sc, line); }
        pen.circle(kPipeR, 0, 1.2 * sc, line);
    } else {
        if (s.muon) {
            backWall(pen, kMuonOut.r, kMuonOut.h, muonC, dark, 0.13f);
            cutFaces(pen, kMuonIn, kMuonOut, muonC, dark, 0.10f);
            for (const Cyl& m : kMuonStation) outline(pen, m.r, m.h, 1.2 * sc, muonC.withAlpha(0.55f));
        }
        if (s.hcal) {
            backWall(pen, kHcalOut.r, kHcalOut.h, hcalC, dark, 0.22f);
            cutFaces(pen, kHcalIn, kHcalOut, hcalC, dark, 0.30f);
            outline(pen, kHcalIn.r, kHcalIn.h, 1.0 * sc, hcalC.withAlpha(0.7f)); outline(pen, kHcalOut.r, kHcalOut.h, 1.0 * sc, hcalC.withAlpha(0.7f));
        }
        if (s.ecal) {
            backWall(pen, kEcalOut.r, kEcalOut.h, ecalC, dark, 0.24f);
            cutFaces(pen, kEcalIn, kEcalOut, ecalC, dark, 0.34f);
            outline(pen, kEcalIn.r, kEcalIn.h, 1.0 * sc, ecalC.withAlpha(0.75f)); outline(pen, kEcalOut.r, kEcalOut.h, 1.0 * sc, ecalC.withAlpha(0.75f));
        }
        if (s.tracker) {
            for (double rl : kSiliconR) siliconLayer(pen, rl, 0.7 * sc, muted.withAlpha(rl < 0.2 ? 0.30f : 0.20f));
            backWall(pen, kTracker.r, kTracker.h, rgb(c.muted), dark, 0.07f);
            outline(pen, kTracker.r, kTracker.h, 1.2 * sc, line);
        }
        pen.path({{0, 0, -kMuonOut.h}, {0, 0, kMuonOut.h}}, 1.0 * sc, muted, 6 * sc, 5 * sc);   // the beam line
        outline(pen, kPipeR, kMuonOut.h, 1.0 * sc, line);
    }
    // the event, at the lab time shown (the whole event: +infinity)
    const bool haveEvent = st.event.ok;
    const Reco& reco = st.reco;
    const double T = haveEvent ? shownTime(st, s.showNeutrinos) : std::numeric_limits<double>::infinity();
    const bool whole = std::isinf(T);
    pen.scene = &scene;                                                    // (end-on: the event's parts are sorted too, over the flat detector)
    if (haveEvent) {
        std::vector<V3> part;
        V3 tip;
        // the selection's halo below the tracks
        if (st.selTrack >= 0 && st.selTrack < static_cast<int>(reco.tracks.size())) {
            const Track& stTr = reco.tracks[static_cast<std::size_t>(st.selTrack)];
            if ((s.showNeutrinos || kind(stTr.id) != Kind::Neutrino) && flightPath(stTr, reco.B, T, part, tip)) {
                Scene* keep = pen.scene;
                Scene halo;
                pen.scene = &halo;
                pen.path(part, 9 * sc, rgb(c.fg, 0.28f));
                pen.scene = keep;
                for (std::size_t i = 0; i < halo.prims.size(); i++) pen.scene->put(halo.keys[i].first - 1e-4, halo.prims[i]);   // (just behind its own track)
            }
        }
        for (const Track& t : reco.tracks) {
            const Kind k = kind(t.id);
            if (k == Kind::Neutrino && !s.showNeutrinos) continue;
            if (!flightPath(t, reco.B, T, part, tip)) continue;
            const Color col = particleColor(t.id, c);
            const double wd = (1.4 + 0.7 * std::log10(1 + t.p0.E / 0.1)) * sc;
            if (k == Kind::Neutrino) pen.path(part, wd, col, 2 * sc, 5 * sc, threeD);
            else if (t.charge == 0) pen.path(part, wd, col, 8 * sc, 5 * sc, threeD);
            else pen.path(part, wd, col, 0, 0, threeD);
            stats_.tracks++;
            if (!whole && T < t.t1 && t.length > 0) pen.dot(tip, 2.6 * sc, col);                 // the particle itself, on its way
            if (t.end_ == End::Decay && T >= t.t1) pen.ringAt(t.end, 4.0 * sc, 1.4 * sc, rgb(c.fg, 0.85f));   // the decay vertex, once it has decayed
        }
        if (s.tracker) for (const Hit& hit : reco.hits) if (!hit.muon && T >= hit.t) { pen.dot(hit.pos, 2.2 * sc, rgb(c.fg, 0.85f)); stats_.hits++; }
        if (s.muon) for (const Hit& hit : reco.hits) if (hit.muon && T >= hit.t) { pen.ringAt(hit.pos, 3.6 * sc, 1.2 * sc, rgb(c.fg, 0.8f)); pen.dot(hit.pos, 3.0 * sc, muonC); stats_.hits++; }
        // energy deposits: a 3D tower on the struck layer, taller for more energy (lab.h depositTower)
        for (int i = 0; i < static_cast<int>(reco.deposits.size()); i++) {
            const Deposit& dp = reco.deposits[static_cast<std::size_t>(i)];
            if ((dp.layer == Layer::Ecal && !s.ecal) || (dp.layer == Layer::Hcal && !s.hcal)) continue;
            if (T < dp.t) continue;
            const Color col = dp.layer == Layer::Ecal ? ecalC : hcalC;
            tower(pen, depositTower(reco, i), col, dark, mix(col, dark, 0.55).withAlpha(0.9f), i == st.selDeposit, rgb(c.fg, 0.95f), sc);
            stats_.deposits++;
        }
    }
    drawScene(r, scene);
    pen.scene = nullptr;
    // the overlays: the bunches coming in, the collision's flash, the collision point and the missing pT
    if (haveEvent && st.flying) {
        if (T < 0) {                                                       // the bunches at about c, z = -/+ c |t| (their shape is a sketch)
            const double z = std::min(kMuonOut.h, kC * -T), len = 0.35;
            const Color ec = particleColor(kElectron, c);
            pen.path({{0, 0, -z - len}, {0, 0, -z}}, 5 * sc, ec);
            pen.path({{0, 0, z}, {0, 0, z + len}}, 5 * sc, ec);
            pen.dot({0, 0, -z}, 3.2 * sc, ec);
            pen.dot({0, 0, z}, 3.2 * sc, ec);
        }
        const double f = (st.flightWall - kFlightInWall) / 0.3;              // the flash: 0.3 s from t = 0
        if (f >= 0 && f < 1) {
            double ox = 0, oy = 0, od = 0;
            P.toScreen({0, 0, 0}, ox, oy, od);
            r.disc(ox, oy, (5 + 20 * f) * sc, rgb(c.accent, static_cast<float>(0.45 * (1 - f))));
            r.ring(ox, oy, (6 + 30 * f) * sc, 1.6 * sc, rgb(c.accent, static_cast<float>(0.8 * (1 - f))));
        }
    }
    pen.dot({0, 0, 0}, 3.0 * sc, rgb(c.fg));                             // the collision point
    if (!haveEvent) return;
    // the missing transverse momentum, across the beam at z = 0 (its length: the share of half the collision energy, to the muon chambers' edge)
    const double top = std::max(1.0, st.event.sqrtS);
    if (s.showMet && reco.met > 1e-9 && T >= reco.tEnd) {
        const double L = std::max(0.25, std::min(1.0, reco.met / (top / 2))) * kMuonOut.r;
        const V3 tipM{reco.metX / reco.met * L, reco.metY / reco.met * L, 0};
        const Color mc = c.light ? hex(0xC2185B) : hex(0xFF6FB0);
        pen.path({{0, 0, 0}, tipM}, 2.6 * sc, mc, 10 * sc, 6 * sc);
        double tx, ty, ox, oy, d;
        P.toScreen(tipM, tx, ty, d);
        P.toScreen({0, 0, 0}, ox, oy, d);
        const double len = std::hypot(tx - ox, ty - oy);
        if (len > 1) {
            const double ux = (tx - ox) / len, uy = (ty - oy) / len, a = 12 * sc;
            r.triangle(tx, ty, mc, tx - a * ux - 0.5 * a * uy, ty - a * uy + 0.5 * a * ux, mc, tx - a * ux + 0.5 * a * uy, ty - a * uy - 0.5 * a * ux, mc);
        }
    }
}

}  // namespace collider
