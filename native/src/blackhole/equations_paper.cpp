// 0.101.1: the Equations paper skin's numbers and the CPU twins of its shader functions (equations_paper.h; render/shaders.h kDiscLightPart).
#include "blackhole/equations_paper.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace blackhole {

namespace {
constexpr double kPi = 3.14159265358979323846;
double decS(double e) { return e <= 0.04045 ? e / 12.92 : std::pow((e + 0.055) / 1.055, 2.4); }   // IEC 61966-2-1
double encS(double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; }
float wrap2pi(double x) { double y = std::fmod(x, 2 * kPi); if (y < 0) y += 2 * kPi; return static_cast<float>(y); }
}  // namespace

void paperLinear(double out[3]) { out[0] = decS(245 / 255.0); out[1] = decS(240 / 255.0); out[2] = decS(230 / 255.0); }

void paperAt(int grain, double out[3]) {
    // the shaders' kPapLin (6 digits of paperLinear) and grain factor, in single precision as they do it
    const float k[3] = {0.913099f, 0.871367f, 0.791298f};
    const float f = 0.985f + 0.03f * (static_cast<float>(grain) / 255.0f);
    for (int c = 0; c < 3; c++) out[c] = static_cast<double>(k[c] * f);
}

double keplerOmega(double r, double a) { return 1 / (r * std::sqrt(r) + a); }
double paperRingOmega(double r, double aDisc) { return (aDisc < 0 ? -1.0 : 1.0) / (r * std::sqrt(r) + aDisc); }
double horizonRadius(double a) { return 1 + std::sqrt(std::max(1 - a * a, 0.0)); }
double horizonOmega(double a) { return a / (2 * horizonRadius(a)); }
int paperRingOf(double r) { return std::clamp(static_cast<int>(std::floor(std::log(r) / kPaperRingLn)), 0, kPaperRings - 1); }
double paperRingRadius(int i) { return std::exp((i + 0.5) * kPaperRingLn); }

PaperFrame paperFrame(double a, double aDisc, double T, double cx, double cy, double rad, const double rows[9]) {
    PaperFrame f;
    f.A[0] = wrap2pi(horizonOmega(a) * T);
    f.A[1] = static_cast<float>(a);
    f.A[2] = static_cast<float>(rad);
    f.A[3] = static_cast<float>(aDisc);
    f.C[0] = static_cast<float>(cx); f.C[1] = static_cast<float>(cy);
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) f.M[3 * i + k] = static_cast<float>(rows[3 * k + i]);   // hole_i = sum_k rows[k]_i view_k
    for (int i = 0; i < kPaperRingSlots; i++) f.R[i] = i < kPaperRings ? wrap2pi(paperRingOmega(paperRingRadius(i), aDisc) * T) : 0.0f;
    return f;
}

void PaperMips::build(const EqPaperImage& img) {
    lv.clear();
    lv.push_back(img);
    while (lv.back().w > 1 || lv.back().h > 1) {
        const EqPaperImage& s = lv.back();
        EqPaperImage d;
        d.w = std::max(1, s.w / 2); d.h = std::max(1, s.h / 2);
        d.rgba.resize(static_cast<std::size_t>(d.w) * d.h * 4);
        for (int y = 0; y < d.h; y++)
            for (int x = 0; x < d.w; x++) {
                const int x0 = std::min(2 * x, s.w - 1), x1 = std::min(2 * x + 1, s.w - 1), y0 = std::min(2 * y, s.h - 1), y1 = std::min(2 * y + 1, s.h - 1);
                for (int c = 0; c < 4; c++) {
                    const auto at = [&](int xx, int yy) { return static_cast<int>(s.rgba[(static_cast<std::size_t>(yy) * s.w + xx) * 4 + c]); };
                    d.rgba[(static_cast<std::size_t>(y) * d.w + x) * 4 + c] = static_cast<std::uint8_t>((at(x0, y0) + at(x1, y0) + at(x0, y1) + at(x1, y1) + 2) / 4);
                }
            }
        lv.push_back(std::move(d));
    }
}

double PaperMips::sample(int ch, double u, double v, double dudx, double dvdx, double dudy, double dvdy) const {
    if (lv.empty()) return 0;
    const double W = lv[0].w, H = lv[0].h;
    const double rho = std::max(std::hypot(dudx * W, dvdx * H), std::hypot(dudy * W, dvdy * H));   // (Vulkan's scale factor; no anisotropy)
    const double lod = std::clamp(rho > 0 ? std::log2(rho) : 0.0, 0.0, static_cast<double>(lv.size() - 1));
    const auto bil = [&](int l) {
        const EqPaperImage& im = lv[static_cast<std::size_t>(l)];
        double uu = u - std::floor(u);
        const double fx = uu * im.w - 0.5, fy = std::clamp(v, 0.0, 1.0) * im.h - 0.5;
        const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
        const double tx = fx - x0, ty = fy - y0;
        const auto wx = [&](int x) { int r = x % im.w; return r < 0 ? r + im.w : r; };
        const int ax = wx(x0), bx = wx(x0 + 1), ay = std::clamp(y0, 0, im.h - 1), by = std::clamp(y0 + 1, 0, im.h - 1);
        const auto p = [&](int x, int y) { return im.rgba[(static_cast<std::size_t>(y) * im.w + x) * 4 + ch] / 255.0; };
        return (p(ax, ay) * (1 - tx) + p(bx, ay) * tx) * (1 - ty) + (p(ax, by) * (1 - tx) + p(bx, by) * tx) * ty;
    };
    const int l0 = static_cast<int>(std::floor(lod)), l1 = std::min(l0 + 1, static_cast<int>(lv.size()) - 1);
    const double f = lod - l0;
    return bil(l0) * (1 - f) + (f > 0 ? bil(l1) * f : 0.0);
}

double paperInkFade(double dudx, double dvdx, double dudy, double dvdy) {
    const double rho = std::max(std::hypot(dudx * kPaperW, dvdx * kPaperH), std::hypot(dudy * kPaperW, dvdy * kPaperH));
    return rho > 0 ? std::clamp(0.5 * (5.0 - std::log2(rho)), 0.0, 1.0) : 1.0;
}

int PaperMips::grain(int x, int y) const {
    if (lv.empty()) return 128;
    const EqPaperImage& im = lv[0];
    return im.rgba[(static_cast<std::size_t>(y % im.h) * im.w + x % im.w) * 4 + 2];
}

void paperHorizonUV(const PaperFrame& f, double ox, double oy, double scx, double scy, double sr, double& u, double& v) {
    const double qx = (ox - scx) / std::max(sr, 1.0), qy = (oy - scy) / std::max(sr, 1.0), q2 = qx * qx + qy * qy;
    double n[3];
    if (q2 < 1) { n[0] = qx; n[1] = qy; n[2] = std::sqrt(1 - q2); }
    else { const double s = 1 / std::sqrt(std::max(q2, 1e-30)); n[0] = qx * s; n[1] = qy * s; n[2] = 0; }
    double w[3];
    for (int i = 0; i < 3; i++) w[i] = f.M[3 * i] * n[0] + f.M[3 * i + 1] * n[1] + f.M[3 * i + 2] * n[2];
    u = (f.A[0] - std::atan2(w[1], w[0])) / (2 * kPi);   // (seen from outside: phi grows to the left, so u runs against it, else the writing is mirrored)
    v = std::acos(std::clamp(-w[2], -1.0, 1.0)) / kPi;     // (the atlas's top row at the screen's bottom of the sphere: else the letters stand upside down)
}

double paperHorizonFade(double ox, double oy, double scx, double scy, double sr) {
    const double qx = (ox - scx) / std::max(sr, 1.0), qy = (oy - scy) / std::max(sr, 1.0), q2 = qx * qx + qy * qy;
    return q2 < 1 ? std::clamp(3 * std::sqrt(1 - q2) - 0.3, 0.0, 1.0) : 0.0;
}

void paperDiscUV(const PaperFrame& f, double r, double phi, double t, double& u, double& v) {
    const double lr = std::log(r);
    const int i = std::clamp(static_cast<int>(std::floor(lr / kPaperRingLn)), 0, kPaperRings - 1);
    u = (f.R[i] - phi - paperRingOmega(paperRingRadius(i), f.A[3]) * std::max(t, 0.0)) / (2 * kPi);   // 0.101.2: u against phi & v = 1 - ln r / 6 (un-mirrored)
    v = 1.0 - lr / kPaperLnSpan;
}

void paperFinal(const double paper[3], double xpx, double hInk, double a, double dInk, double discY, double out[3]) {
    const double sc = 1 - std::clamp(xpx - 1.0, 0.0, 1.0), wc = std::clamp(-xpx - 2.0, 0.0, 1.0);   // the shadow with a one-pixel ink rim; the white ink kept 2 px inside
    const double white[3] = {0.80, 0.78, 0.74}, ink[3] = {0.004, 0.0038, 0.0035};
    const double sy = encS(std::clamp(discY, 0.0, 1.0));
    const double s1 = 1.0 - sy, s2 = s1 * s1, strength = 1.0 - 0.72 * s2 * s2;   // 0.101.2: solid deep black ink on bright/mid disc, fading smoothly only on dim outer gas
    const double k = std::clamp(dInk * (0.85 + 0.55 * sy), 0.0, 1.0) * strength;
    const double aa = std::clamp(a, 0.0, 1.0);
    for (int c = 0; c < 3; c++) {
        const double behind = paper[c] * (1 - sc) + white[c] * hInk * wc * sc;
        const double discP = paper[c] * (1 - 0.08 * sy);
        const double disc = discP * (1 - k) + ink[c] * k;
        out[c] = behind * (1 - aa) + disc * aa;
    }
}

}  // namespace blackhole
