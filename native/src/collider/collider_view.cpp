// 0.104.0: see collider_view.h.
#include "collider/collider_view.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "collider/pdg.h"

namespace collider {

namespace {

using render::Color;

Color rgb(const app::Rgb& v, float a = 1.0f) { return {v.r, v.g, v.b, a}; }
Color hex(unsigned v, float a = 1.0f) { return {static_cast<float>((v >> 16) & 255) / 255.0f, static_cast<float>((v >> 8) & 255) / 255.0f, static_cast<float>(v & 255) / 255.0f, a}; }

struct Pen {
    render::Renderer2D& r;
    const Projection& P;
    double w, h;
    ViewStats& st;
    bool visible(double x0, double y0, double x1, double y1) const {
        const double m = 20;
        return !((x0 < -m && x1 < -m) || (y0 < -m && y1 < -m) || (x0 > w + m && x1 > w + m) || (y0 > h + m && y1 > h + m));
    }
    void seg(double x0, double y0, double x1, double y1, double width, Color c) {
        if (!visible(x0, y0, x1, y1)) return;
        r.line(x0, y0, x1, y1, width, c);
        st.segments++;
    }
    // a polyline of world points; dash and gap in pixels (0: solid)
    void path(const std::vector<V3>& pts, double width, Color c, double dash = 0, double gap = 0) {
        if (pts.size() < 2) return;
        double ax = 0, ay = 0, d = 0;
        P.toScreen(pts[0], ax, ay, d);
        double phase = 0;
        for (std::size_t i = 1; i < pts.size(); i++) {
            double bx = 0, by = 0;
            P.toScreen(pts[i], bx, by, d);
            if (dash <= 0) seg(ax, ay, bx, by, width, c);
            else {
                const double len = std::hypot(bx - ax, by - ay);
                double t = 0;
                while (t < len) {
                    const double period = dash + gap;
                    const double inPeriod = std::fmod(phase, period);
                    const bool on = inPeriod < dash;
                    const double step = std::min(len - t, on ? dash - inPeriod : period - inPeriod);
                    if (on && len > 0) seg(ax + (bx - ax) * t / len, ay + (by - ay) * t / len, ax + (bx - ax) * (t + step) / len, ay + (by - ay) * (t + step) / len, width, c);
                    t += step; phase += step;
                    if (step <= 1e-9) break;
                }
            }
            ax = bx; ay = by;
        }
    }
    void circle(double rad, double z, double width, Color c, int n = 96) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; i++) { const double a = 2 * kPi * i / n; pts.push_back({rad * std::cos(a), rad * std::sin(a), z}); }
        path(pts, width, c);
    }
    void dot(const V3& v, double rad, Color c) {
        double x = 0, y = 0, d = 0;
        P.toScreen(v, x, y, d);
        if (x < -rad || y < -rad || x > w + rad || y > h + rad) return;
        r.disc(x, y, rad, c);
    }
};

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

// the back half of a barrel surface (3D view): the cut-away's far wall
void backWall(render::Renderer2D& r, const Projection& P, double rad, double hz, Color c) {
    const V3 v = P.viewDir();
    const int n = 72;
    for (int i = 0; i < n; i++) {
        const double t0 = 2 * kPi * i / n, t1 = 2 * kPi * (i + 1) / n, tm = 0.5 * (t0 + t1);
        if (std::cos(tm) * v.x + std::sin(tm) * v.y <= 0) continue;          // its outward normal faces the camera: the near half, left open
        double x0, y0, x1, y1, x2, y2, x3, y3, d;
        P.toScreen({rad * std::cos(t0), rad * std::sin(t0), -hz}, x0, y0, d);
        P.toScreen({rad * std::cos(t0), rad * std::sin(t0), hz}, x1, y1, d);
        P.toScreen({rad * std::cos(t1), rad * std::sin(t1), hz}, x2, y2, d);
        P.toScreen({rad * std::cos(t1), rad * std::sin(t1), -hz}, x3, y3, d);
        r.triangle(x0, y0, c, x1, y1, c, x2, y2, c);
        r.triangle(x0, y0, c, x2, y2, c, x3, y3, c);
    }
}

// a cylinder's outline (3D view): both end circles and the two side lines where the surface turns away
void outline(Pen& pen, double rad, double hz, double width, Color c) {
    pen.circle(rad, -hz, width, c);
    pen.circle(rad, hz, width, c);
    const V3 v = pen.P.viewDir();
    const double a = std::atan2(-v.x, v.y);
    for (double t : {a, a + kPi}) pen.path({{rad * std::cos(t), rad * std::sin(t), -hz}, {rad * std::cos(t), rad * std::sin(t), hz}}, width, c);
}

double layerThickness(Layer l) {
    switch (l) {
    case Layer::Ecal: return kEcalOut.r - kEcalIn.r;
    case Layer::Hcal: return kHcalOut.r - kHcalIn.r;
    default: return 0.2;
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
    Pen pen{r, P, w, h, stats_};
    const Color line = rgb(c.line, 0.9f), muted = rgb(c.muted, 0.55f);
    const Color ecalC = c.light ? hex(0x2E8B57) : hex(0x5FD39A), hcalC = c.light ? hex(0xB86E2A) : hex(0xE7A35E), muonC = c.light ? hex(0x4A63B0) : hex(0x8EA6F0);
    const double sc = std::max(1.0, std::min(w, h) / 800.0);              // line widths grow a little with the picture
    // the detector
    if (s.endOn) {
        if (s.muon) { annulus(r, P, kMuonIn.r, kMuonOut.r, muonC.withAlpha(0.10f)); for (const Cyl& m : kMuonStation) pen.circle(m.r, 0, 1.6 * sc, muonC.withAlpha(0.75f)); }
        if (s.hcal) annulus(r, P, kHcalIn.r, kHcalOut.r, hcalC.withAlpha(0.16f));
        if (s.ecal) annulus(r, P, kEcalIn.r, kEcalOut.r, ecalC.withAlpha(0.20f));
        if (s.tracker) { for (double rl : kSiliconR) pen.circle(rl, 0, 1.0 * sc, muted); pen.circle(kTracker.r, 0, 1.2 * sc, line); }
        pen.circle(kPipeR, 0, 1.2 * sc, line);
    } else {
        if (s.muon) { backWall(r, P, kMuonOut.r, kMuonOut.h, muonC.withAlpha(0.06f)); for (const Cyl& m : kMuonStation) outline(pen, m.r, m.h, 1.2 * sc, muonC.withAlpha(0.55f)); }
        if (s.hcal) { backWall(r, P, kHcalOut.r, kHcalOut.h, hcalC.withAlpha(0.12f)); outline(pen, kHcalIn.r, kHcalIn.h, 1.0 * sc, hcalC.withAlpha(0.6f)); outline(pen, kHcalOut.r, kHcalOut.h, 1.0 * sc, hcalC.withAlpha(0.6f)); }
        if (s.ecal) { backWall(r, P, kEcalOut.r, kEcalOut.h, ecalC.withAlpha(0.14f)); outline(pen, kEcalIn.r, kEcalIn.h, 1.0 * sc, ecalC.withAlpha(0.65f)); outline(pen, kEcalOut.r, kEcalOut.h, 1.0 * sc, ecalC.withAlpha(0.65f)); }
        if (s.tracker) { for (double rl : kSiliconR) { pen.circle(rl, -kTracker.h, 0.8 * sc, muted); pen.circle(rl, kTracker.h, 0.8 * sc, muted); } outline(pen, kTracker.r, kTracker.h, 1.2 * sc, line); }
        pen.path({{0, 0, -kMuonOut.h}, {0, 0, kMuonOut.h}}, 1.0 * sc, muted, 6 * sc, 5 * sc);   // the beam line
        outline(pen, kPipeR, kMuonOut.h, 1.0 * sc, line);
    }
    if (!st.event.ok) return;
    const Reco& reco = st.reco;
    const double top = std::max(1.0, st.event.sqrtS);
    // the selection's halo below the tracks
    if (st.selTrack >= 0 && st.selTrack < static_cast<int>(reco.tracks.size())) {
        const Track& stTr = reco.tracks[static_cast<std::size_t>(st.selTrack)];
        if (s.showNeutrinos || kind(stTr.id) != Kind::Neutrino) pen.path(stTr.pts, 9 * sc, rgb(c.fg, 0.28f));
    }
    for (const Track& t : reco.tracks) {
        const Kind k = kind(t.id);
        if (k == Kind::Neutrino && !s.showNeutrinos) continue;
        const Color col = particleColor(t.id, c);
        const double wd = (1.4 + 0.7 * std::log10(1 + t.p0.E / 0.1)) * sc;
        if (k == Kind::Neutrino) pen.path(t.pts, wd, col, 2 * sc, 5 * sc);
        else if (t.charge == 0) pen.path(t.pts, wd, col, 8 * sc, 5 * sc);
        else pen.path(t.pts, wd, col);
        stats_.tracks++;
        if (t.end_ == End::Decay) { double x, y, d; P.toScreen(t.end, x, y, d); if (x > -8 && y > -8 && x < w + 8 && y < h + 8) r.ring(x, y, 4.0 * sc, 1.4 * sc, rgb(c.fg, 0.85f)); }
    }
    if (s.tracker) for (const Hit& hit : reco.hits) if (!hit.muon) { pen.dot(hit.pos, 2.2 * sc, rgb(c.fg, 0.85f)); stats_.hits++; }
    if (s.muon) for (const Hit& hit : reco.hits) if (hit.muon) { pen.dot(hit.pos, 3.4 * sc, muonC); stats_.hits++; }
    // energy deposits: a bar on the struck layer, longer for more energy (log scale up to half the collision energy)
    for (int i = 0; i < static_cast<int>(reco.deposits.size()); i++) {
        const Deposit& dp = reco.deposits[static_cast<std::size_t>(i)];
        if ((dp.layer == Layer::Ecal && !s.ecal) || (dp.layer == Layer::Hcal && !s.hcal)) continue;
        const Cyl& in = dp.layer == Layer::Ecal ? kEcalIn : kHcalIn;
        const double rho = std::hypot(dp.pos.x, dp.pos.y);
        const V3 dir = std::fabs(dp.pos.z) < in.h - 1e-6 && rho > 0 ? V3{dp.pos.x / rho, dp.pos.y / rho, 0} : V3{0, 0, dp.pos.z > 0 ? 1.0 : -1.0};
        const double f = std::max(0.12, std::min(1.0, 0.12 + 0.88 * std::log10(1 + dp.E / 0.05) / std::log10(1 + top / 2 / 0.05)));
        const V3 tip = dp.pos + dir * (f * layerThickness(dp.layer));
        const Color col = dp.layer == Layer::Ecal ? ecalC : hcalC;
        if (i == st.selDeposit) pen.path({dp.pos, tip}, 14 * sc, rgb(c.fg, 0.3f));
        pen.path({dp.pos, tip}, 7 * sc, col);
        stats_.deposits++;
    }
    pen.dot({0, 0, 0}, 3.0 * sc, rgb(c.fg));                             // the collision point
    // the missing transverse momentum, across the beam at z = 0 (its length: the share of half the collision energy, to the muon chambers' edge)
    if (s.showMet && reco.met > 1e-9) {
        const double L = std::max(0.25, std::min(1.0, reco.met / (top / 2))) * kMuonOut.r;
        const V3 tip{reco.metX / reco.met * L, reco.metY / reco.met * L, 0};
        const Color mc = c.light ? hex(0xC2185B) : hex(0xFF6FB0);
        pen.path({{0, 0, 0}, tip}, 2.6 * sc, mc, 10 * sc, 6 * sc);
        double tx, ty, ox, oy, d;
        P.toScreen(tip, tx, ty, d);
        P.toScreen({0, 0, 0}, ox, oy, d);
        const double len = std::hypot(tx - ox, ty - oy);
        if (len > 1) {
            const double ux = (tx - ox) / len, uy = (ty - oy) / len, a = 12 * sc;
            r.triangle(tx, ty, mc, tx - a * ux - 0.5 * a * uy, ty - a * uy + 0.5 * a * ux, mc, tx - a * ux + 0.5 * a * uy, ty - a * uy - 0.5 * a * ux, mc);
        }
    }
}

}  // namespace collider
