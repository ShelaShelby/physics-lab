// 0.101.2: Option A fountain-pen ink font (Kalam Regular, OFL; DECISIONS.md 1 Dec 2026) with Inter Regular fallback styled with matching slant and ink weight
// ONLY for math/Greek symbols not present in Kalam, plus strict physical placement of disc vs horizon equations. Built into the app and eqpaper_tests only:
// the glyphs are the bundled fonts (assets/fonts, OFL; built into the .exe by cmake/embed_fonts.cmake), drawn by Dear ImGui's imstb_truetype, so the atlas
// needs no file at run time. Vector strokes only for fraction bars, radical signs, integral signs and the fine orbital lines.
//
// The equations are the ones the lab uses, each with its source (the same as the code that uses it):
//   Kerr metric in the form of O. James, E. von Tunzelmann, P. Franklin, K. S. Thorne, CQG 32, 065001 (2015) ("J15") (A.1), (A.2) (kerr.h)
//   horizon r+- (2.6), static limit (2.7), circular-orbit Omega (2.16), photon orbit (2.18), marginally bound (2.19), ISCO with Z1, Z2 (2.21): J. M. Bardeen,
//     W. H. Press, S. A. Teukolsky, ApJ 178, 347 (1972) ("BPT") (kerr.h)
//   the horizon's Omega_H = a / (2 r+): J15's omega at r+ (equations_paper.h)
//   the gas's speed V (A7c) and shift g (A9): C. T. Cunningham, ApJ 202, 788 (1975) ("C75") (spin.h)
//   the flux F = Mdot f / (4 pi r) and sigma T^4 = F: D. N. Page, K. S. Thorne, ApJ 191, 499 (1974) (11b), (15d) (disc.h)
//   R(r), Theta(theta) and Mino time: S. E. Gralla, A. Lupsasca, PRD 101, 044031 (2020) (kerr_closed.h)
//   Synge's shadow sin(alpha_sh): V. Perlick, O. Yu. Tsupko, Phys. Rep. 947, 1 (2022) (7) (lab.h); b_c = 3 3^(1/2) M (schwarzschild.h)
//   the colour correction f_col: C. Done et al., MNRAS 420, 1848 (2012) (1) (disc.h); the camera curve L_d: E. Reinhard et al., SIGGRAPH 2002 (4) (tone.h)
//   I_obs = g^4 I_em: I_nu / nu^3 is the same along a ray (C75; the lab's disc light, disc.h)
#include "blackhole/equations_paper.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace ui {
struct EmbeddedFont { const char* name; const unsigned char* data; std::size_t size; };
extern const EmbeddedFont kEmbeddedFonts[];   // (the build's embedded_fonts.cpp)
}  // namespace ui

namespace blackhole {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ---- the fonts ----
struct Face {
    stbtt_fontinfo info{};
    bool ok = false;
    float unitsToEm = 0;   // 1 / units per em
};
struct Fonts {
    Face hand, math, fallback;
    std::vector<std::uint32_t> missing;
    std::mutex mx;
};
Fonts& fonts() {
    static Fonts F;
    static std::once_flag once;
    std::call_once(once, [] {
        const auto load = [](Face& f, const char* name) {
            for (const ui::EmbeddedFont* e = ui::kEmbeddedFonts; e->name; e++)
                if (std::strcmp(e->name, name) == 0) {
                    const int off = stbtt_GetFontOffsetForIndex(e->data, 0);
                    f.ok = off >= 0 && stbtt_InitFont(&f.info, e->data, off) != 0;
                    if (f.ok) {
                        const float s = stbtt_ScaleForMappingEmToPixels(&f.info, 1.0f);
                        f.unitsToEm = s;
                    }
                    return;
                }
        };
        load(F.hand, "Kalam-Regular");
        load(F.math, "Inter-Regular");
        load(F.fallback, "AtkinsonHyperlegible-Regular-latin");
    });
    return F;
}
// 0.101.2: Kalam Regular for every glyph it provides (handwritten Latin, digits, brackets, basic operators); Inter Regular fallback ONLY for math/Greek
// symbols not present in Kalam, styled with matching slant and ink weight in Canvas::glyph.
const Face* faceFor(std::uint32_t cp, bool /*italic*/, bool* isMathFallback = nullptr) {
    Fonts& F = fonts();
    if (F.hand.ok && stbtt_FindGlyphIndex(&F.hand.info, static_cast<int>(cp))) {
        if (isMathFallback) *isMathFallback = false;
        return &F.hand;
    }
    if (F.math.ok && stbtt_FindGlyphIndex(&F.math.info, static_cast<int>(cp))) {
        if (isMathFallback) *isMathFallback = true;
        return &F.math;
    }
    if (F.fallback.ok && stbtt_FindGlyphIndex(&F.fallback.info, static_cast<int>(cp))) {
        if (isMathFallback) *isMathFallback = true;
        return &F.fallback;
    }
    if (isMathFallback) *isMathFallback = false;
    {
        std::lock_guard<std::mutex> lk(F.mx);
        if (std::find(F.missing.begin(), F.missing.end(), cp) == F.missing.end()) F.missing.push_back(cp);
    }
    return nullptr;
}
float advanceEm(std::uint32_t cp, bool italic) {
    if (cp == 0x2213) cp = 0x00B1;                     // (minus-plus: drawn from minus and plus, the width of plus-minus)
    bool mathFb = false;
    const Face* f = faceFor(cp, italic, &mathFb);
    if (!f) return 0.5f;
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&f->info, static_cast<int>(cp), &adv, &lsb);
    return static_cast<float>(adv) * f->unitsToEm * (mathFb ? 0.96f : 1.0f);
}

std::uint32_t nextUtf8(const std::string& s, std::size_t& i) {
    const std::uint8_t c = static_cast<std::uint8_t>(s[i++]);
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) return ((c & 0x1Fu) << 6) | (static_cast<std::uint8_t>(s[i++]) & 0x3Fu);
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        const std::uint32_t cp = ((c & 0x0Fu) << 12) | ((static_cast<std::uint8_t>(s[i]) & 0x3Fu) << 6) | (static_cast<std::uint8_t>(s[i + 1]) & 0x3Fu);
        i += 2;
        return cp;
    }
    return '?';
}

// ---- the ink canvas: coverage 0..255, periodic in x, clamped in y ----
struct Canvas {
    int w = 0, h = 0;
    std::vector<std::uint8_t> ink;
    int glyphs = 0;
    Canvas(int W, int H) : w(W), h(H), ink(static_cast<std::size_t>(W) * H, 0) {}
    void put(int x, int y, float c) {
        if (y < 0 || y >= h || !(c > 0)) return;
        int ix = x % w;
        if (ix < 0) ix += w;
        const std::uint8_t v = static_cast<std::uint8_t>(std::lround(std::min(c, 1.0f) * 255.0f));
        std::uint8_t& d = ink[static_cast<std::size_t>(y) * w + ix];
        if (v > d) d = v;
    }
    // an anti-aliased stroke of half width hw (px), x stretched by sx about the stroke (the atlas's anisotropy)
    void seg(float x0, float y0, float x1, float y1, float hw, float sx) {
        const float isx = 1.0f / std::max(sx, 1e-3f);
        const float ax = x0 * isx, bx = x1 * isx, dx = bx - ax, dy = y1 - y0, l2 = dx * dx + dy * dy;
        const float pad = hw + 1.5f;
        const int yA = static_cast<int>(std::floor(std::min(y0, y1) - pad)), yB = static_cast<int>(std::ceil(std::max(y0, y1) + pad));
        const int xA = static_cast<int>(std::floor(std::min(x0, x1) - pad * sx)), xB = static_cast<int>(std::ceil(std::max(x0, x1) + pad * sx));
        for (int py = yA; py <= yB; py++)
            for (int px = xA; px <= xB; px++) {
                const float fx = (px + 0.5f) * isx - ax, fy = py + 0.5f - y0;
                const float t = l2 > 1e-8f ? std::clamp((fx * dx + fy * dy) / l2, 0.0f, 1.0f) : 0.0f;
                const float ex = fx - t * dx, ey = fy - t * dy, d = std::sqrt(ex * ex + ey * ey);
                put(px, py, std::clamp(hw + 0.5f - d, 0.0f, 1.0f));
            }
    }
    void quad(float x0, float y0, float cx, float cy, float x1, float y1, float hw, float sx, int n = 10) {
        float px = x0, py = y0;
        for (int i = 1; i <= n; i++) {
            const float t = static_cast<float>(i) / n, u = 1 - t;
            const float nx = u * u * x0 + 2 * u * t * cx + t * t * x1, ny = u * u * y0 + 2 * u * t * cy + t * t * y1;
            seg(px, py, nx, ny, hw, sx);
            px = nx; py = ny;
        }
    }
    // one font glyph, its baseline's left end at (bx, by) px, em px high, x stretched by sx; ys: extra vertical scale (tall delimiters)
    void glyph(std::uint32_t cp, bool italic, float bx, float by, float em, float sx, float ys = 1.0f) {
        bool mathFb = false;
        const Face* f = faceFor(cp, italic, &mathFb);
        if (!f || cp == ' ') return;
        const float fbScale = mathFb ? 0.96f : 1.0f;
        const float scy = em * fbScale * f->unitsToEm * ys, scx = em * fbScale * f->unitsToEm * sx;
        const float fxp = bx - std::floor(bx), fyp = by - std::floor(by);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBoxSubpixel(&f->info, static_cast<int>(cp), scx, scy, fxp, fyp, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw <= 0 || gh <= 0) return;
        std::vector<unsigned char> bm(static_cast<std::size_t>(gw) * gh);
        stbtt_MakeCodepointBitmapSubpixel(&f->info, bm.data(), gw, gh, gw, scx, scy, fxp, fyp, static_cast<int>(cp));
        const int ox = static_cast<int>(std::floor(bx)) + x0, oy = static_cast<int>(std::floor(by)) + y0;
        if (mathFb) {
            // 0.101.2: match Kalam's subtle slant (~8 deg) and fountain-pen ink weight on fallback math/Greek symbols
            constexpr float kShear = 0.14f;
            std::vector<float> row(static_cast<std::size_t>(gw) + 2, 0.0f);
            for (int j = 0; j < gh; j++) {
                const float shift = -kShear * static_cast<float>(y0 + j) * sx;
                const int si = static_cast<int>(std::floor(shift));
                const float sf = shift - static_cast<float>(si);
                std::fill(row.begin(), row.end(), 0.0f);
                for (int i = 0; i < gw; i++) {
                    const unsigned char b = bm[static_cast<std::size_t>(j) * gw + i];
                    if (!b) continue;
                    const float c = b / 255.0f;
                    row[static_cast<std::size_t>(i)] += c * (1.0f - sf);
                    row[static_cast<std::size_t>(i) + 1] += c * sf;
                }
                for (int i = 0; i < gw + 1; i++) {
                    const float v = std::min(row[static_cast<std::size_t>(i)], 1.0f);
                    if (v > 0.0f) put(ox + si + i, oy + j, std::pow(v, 0.82f));
                }
            }
        } else {
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++) {
                    const unsigned char b = bm[static_cast<std::size_t>(j) * gw + i];
                    if (b) put(ox + i, oy + j, b / 255.0f);
                }
        }
        glyphs++;
    }
};

// ---- the layout: boxes in em units (asc above the baseline, desc below), drawn at a baseline in px ----
struct Box {
    enum class Kind { Text, Row, Frac, Sqrt, Script, Int, Delim, Space, DotOver };
    Kind kind = Kind::Space;
    std::string text;
    bool italic = true;
    float spaceEm = 0;
    char open = '(';
    std::vector<std::shared_ptr<Box>> ch;
    float w = 0, asc = 0, desc = 0;

    void measure() {
        switch (kind) {
            case Kind::Space: w = spaceEm; asc = desc = 0; break;
            case Kind::Text:
                w = 0; asc = 0.74f; desc = 0.2f;
                for (std::size_t i = 0; i < text.size();) w += advanceEm(nextUtf8(text, i), italic);
                break;
            case Kind::Row:
                w = asc = desc = 0;
                for (auto& c : ch) { c->measure(); w += c->w; asc = std::max(asc, c->asc); desc = std::max(desc, c->desc); }
                break;
            case Kind::Frac: {
                ch[0]->measure(); ch[1]->measure();
                const float s = 0.78f;
                w = std::max(ch[0]->w, ch[1]->w) * s + 0.3f;
                asc = 0.3f + 0.12f + (ch[0]->asc + ch[0]->desc) * s;
                desc = std::max(0.0f, (ch[1]->asc + ch[1]->desc) * s + 0.12f - 0.3f);
                break;
            }
            case Kind::Sqrt: ch[0]->measure(); w = ch[0]->w + 0.55f; asc = ch[0]->asc + 0.18f; desc = ch[0]->desc + 0.04f; break;
            case Kind::Script: {
                ch[0]->measure();
                const float s = 0.64f;
                float sw = 0;
                asc = ch[0]->asc; desc = ch[0]->desc;
                if (ch[1]) { ch[1]->measure(); sw = std::max(sw, ch[1]->w * s); desc = std::max(desc, 0.22f + ch[1]->desc * s); }
                if (ch[2]) { ch[2]->measure(); sw = std::max(sw, ch[2]->w * s); asc = std::max(asc, 0.42f + ch[2]->asc * s); }
                w = ch[0]->w + sw + 0.04f;
                break;
            }
            case Kind::Int: {
                const float s = 0.58f;
                float sw = 0;
                asc = 1.2f; desc = 0.45f;
                if (ch[0]) { ch[0]->measure(); sw = std::max(sw, ch[0]->w * s); desc = std::max(desc, 0.5f + ch[0]->desc * s); }
                if (ch[1]) { ch[1]->measure(); sw = std::max(sw, ch[1]->w * s); asc = std::max(asc, 1.15f + ch[1]->asc * s); }
                w = 0.55f + sw + 0.08f;
                break;
            }
            case Kind::Delim: {
                ch[0]->measure();
                const float adv = advanceEm(open == '[' ? '[' : '(', false);
                w = ch[0]->w + 2 * adv + 0.04f;
                asc = std::max(0.78f, ch[0]->asc + 0.06f);
                desc = std::max(0.22f, ch[0]->desc + 0.06f);
                break;
            }
            case Kind::DotOver: ch[0]->measure(); w = ch[0]->w; asc = ch[0]->asc + 0.22f; desc = ch[0]->desc; break;
        }
    }

    // baseline at (bx, by) px; em: px per em (vertical); sx: horizontal px per vertical px; hw: the vector strokes' half width (px)
    void draw(Canvas& cv, float bx, float by, float em, float sx, float hw) const {
        const float ex = em * sx;   // px per em, horizontally
        switch (kind) {
            case Kind::Space: break;
            case Kind::Text: {
                float cx = 0;
                for (std::size_t i = 0; i < text.size();) {
                    const std::uint32_t cp = nextUtf8(text, i);
                    if (cp == 0x2213) {                   // minus-plus: a minus above a smaller plus
                        const float a = advanceEm(0x00B1, false), am = advanceEm(0x2212, false), ap = advanceEm('+', false) * 0.78f;
                        cv.glyph(0x2212, false, bx + (cx + 0.5f * (a - am)) * ex, by - 0.3f * em, em, sx);
                        cv.glyph('+', false, bx + (cx + 0.5f * (a - ap)) * ex, by + 0.04f * em, em * 0.78f, sx);
                    } else cv.glyph(cp, italic, bx + cx * ex, by, em, sx);
                    cx += advanceEm(cp, italic);
                }
                break;
            }
            case Kind::Row: {
                float cx = 0;
                for (const auto& c : ch) { c->draw(cv, bx + cx * ex, by, em, sx, hw); cx += c->w; }
                break;
            }
            case Kind::Frac: {
                const float s = 0.78f, barY = by - 0.3f * em;
                cv.seg(bx + 0.06f * ex, barY, bx + (w - 0.06f) * ex, barY, hw, sx);
                const float nw = ch[0]->w * s, dw = ch[1]->w * s;
                ch[0]->draw(cv, bx + (w - nw) * 0.5f * ex, barY - (0.12f + ch[0]->desc * s) * em, em * s, sx, hw * 0.9f);
                ch[1]->draw(cv, bx + (w - dw) * 0.5f * ex, barY + (0.12f + ch[1]->asc * s) * em, em * s, sx, hw * 0.9f);
                break;
            }
            case Kind::Sqrt: {
                const float top = by - (ch[0]->asc + 0.14f) * em, bot = by + (ch[0]->desc + 0.02f) * em, mid = by - 0.28f * em;
                cv.seg(bx + 0.03f * ex, mid + 0.02f * em, bx + 0.12f * ex, mid - 0.03f * em, hw * 0.8f, sx);
                cv.seg(bx + 0.12f * ex, mid - 0.03f * em, bx + 0.25f * ex, bot, hw * 1.25f, sx);
                cv.seg(bx + 0.25f * ex, bot, bx + 0.44f * ex, top, hw * 0.8f, sx);
                cv.seg(bx + 0.44f * ex, top, bx + (w - 0.03f) * ex, top, hw * 0.8f, sx);
                ch[0]->draw(cv, bx + 0.5f * ex, by, em, sx, hw);
                break;
            }
            case Kind::Script: {
                ch[0]->draw(cv, bx, by, em, sx, hw);
                const float s = 0.64f, ox = bx + (ch[0]->w + 0.03f) * ex;
                if (ch[1]) ch[1]->draw(cv, ox, by + 0.22f * em, em * s, sx, hw * 0.8f);
                if (ch[2]) ch[2]->draw(cv, ox, by - 0.42f * em, em * s, sx, hw * 0.8f);
                break;
            }
            case Kind::Int: {
                const float top = by - 1.1f * em, bot = by + 0.38f * em, mx = bx + 0.28f * ex;
                cv.quad(mx + 0.2f * ex, top + 0.05f * em, mx + 0.1f * ex, top - 0.07f * em, mx + 0.04f * ex, top + 0.22f * em, hw * 1.05f, sx);
                cv.seg(mx + 0.04f * ex, top + 0.22f * em, mx - 0.04f * ex, bot - 0.22f * em, hw * 1.3f, sx);
                cv.quad(mx - 0.04f * ex, bot - 0.22f * em, mx - 0.1f * ex, bot + 0.07f * em, mx - 0.2f * ex, bot - 0.05f * em, hw * 1.05f, sx);
                const float s = 0.58f;
                if (ch[0]) ch[0]->draw(cv, bx + 0.42f * ex, bot + 0.12f * em, em * s, sx, hw * 0.8f);
                if (ch[1]) ch[1]->draw(cv, bx + 0.5f * ex, top + 0.16f * em, em * s, sx, hw * 0.8f);
                break;
            }
            case Kind::Delim: {
                // the font's own bracket glyphs, scaled to the contents' height
                const std::uint32_t o = open == '[' ? '[' : '(', c = open == '[' ? ']' : ')';
                const float adv = advanceEm(o, false);
                const float ys = std::max(1.0f, (asc + desc) / 1.02f);
                const float base = by + (desc - 0.22f * ys) * em;   // the glyph's bottom (about 0.22 em below its baseline) at the box's bottom
                cv.glyph(o, false, bx, base, em, sx, ys);
                ch[0]->draw(cv, bx + (adv + 0.02f) * ex, by, em, sx, hw);
                cv.glyph(c, false, bx + (adv + 0.02f + ch[0]->w) * ex, base, em, sx, ys);
                break;
            }
            case Kind::DotOver: {
                ch[0]->draw(cv, bx, by, em, sx, hw);
                cv.glyph(0x02D9, false, bx + (ch[0]->w * 0.5f - 0.1f) * ex, by - (ch[0]->asc - 0.55f) * em, em, sx);
                break;
            }
        }
    }
};

using B = std::shared_ptr<Box>;
B T(const std::string& s, bool italic = true) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Text; b->text = s; b->italic = italic; return b; }
B U(const std::string& s) { return T(s, false); }
B Sp(float em = 0.25f) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Space; b->spaceEm = em; return b; }
B Row(std::initializer_list<B> items) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Row; b->ch.assign(items); return b; }
B Frac(B n, B d) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Frac; b->ch = {std::move(n), std::move(d)}; return b; }
B Sqrt(B x) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Sqrt; b->ch = {std::move(x)}; return b; }
B Sub(B x, B s) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(x), std::move(s), nullptr}; return b; }
B Sup(B x, B s) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(x), nullptr, std::move(s)}; return b; }
B SubSup(B x, B s, B p) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Script; b->ch = {std::move(x), std::move(s), std::move(p)}; return b; }
B Int(B lo = nullptr, B hi = nullptr) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Int; b->ch = {std::move(lo), std::move(hi)}; return b; }
B Par(B x) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Delim; b->open = '('; b->ch = {std::move(x)}; return b; }
B Brk(B x) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::Delim; b->open = '['; b->ch = {std::move(x)}; return b; }
B Dot(B x) { auto b = std::make_shared<Box>(); b->kind = Box::Kind::DotOver; b->ch = {std::move(x)}; return b; }
B sq(const char* v) { return Sup(T(v), U("2")); }

// the Kerr metric, J15 (A.1)
B kerrMetric() {
    return Row({Sup(T("ds"), U("2")), U(" = −"), Sup(T("α"), U("2")), Sup(T("dt"), U("2")), U(" + "), Frac(Sup(T("ρ"), U("2")), U("Δ")), Sup(T("dr"), U("2")),
                U(" + "), Sup(T("ρ"), U("2")), Sup(T("dθ"), U("2")), U(" + "), Sup(T("ϖ"), U("2")), Sup(Par(Row({T("dφ"), U(" − "), T("ω"), T(" dt")})), U("2"))});
}
B horizonEq() { return Row({Sub(T("r"), U("±")), U(" = "), T("M"), U(" ± "), Sqrt(Row({sq("M"), U(" − "), sq("a")}))}); }
B omegaH() { return Row({Sub(U("Ω"), U("H")), U(" = "), Frac(T("a"), Row({U("2"), T("M"), Sub(T("r"), U("+"))}))}); }
B dragging() { return Row({T("ω"), U(" = "), Frac(Row({U("2"), T("Mar")}), Sup(U("Σ"), U("2"))), Sp(0.7f), Sup(U("Σ"), U("2")), U(" = "), Sup(Par(Row({sq("r"), U(" + "), sq("a")})), U("2")), U(" − "), sq("a"), U("Δ "), Sup(U("sin"), U("2")), T("θ")}); }
B photonOrbit() { return Row({Sub(T("r"), U("ph")), U(" = 2"), T("M"), Brk(Row({U("1 + cos"), Par(Row({Frac(U("2"), U("3")), U(" arccos"), Par(Row({U("∓"), Frac(T("a"), T("M"))}))}))}))}); }
B staticLimit() { return Row({Sub(T("r"), U("0")), Par(T("θ")), U(" = "), T("M"), U(" + "), Sqrt(Row({sq("M"), U(" − "), sq("a"), Sup(U("cos"), U("2")), T("θ")}))}); }

B syngeShadow() {
    return Row({U("sin "), Sub(T("α"), U("sh")), U(" = "), Frac(Row({U("3"), Sqrt(U("3")), T("M")}), Sub(T("r"), T("O"))),
                Sqrt(Row({U("1 − "), Frac(Row({U("2"), T("M")}), Sub(T("r"), T("O")))})), Sp(0.8f), Sub(T("b"), T("c")), U(" = 3"), Sqrt(U("3")), T(" M")});
}

struct EqItem { const char* tag; B box; };

// 0.101.2: strict physical placement — gas disc rings hold ONLY orbital, accretion-disc, and light-path equations
std::vector<EqItem> discEqItems() {
    std::vector<EqItem> e;
    e.push_back({"omega_orbit", Row({U("Ω = "), Frac(Sup(T("M"), U("1/2")), Row({Sup(T("r"), U("3/2")), U(" + "), T("a"), Sup(T("M"), U("1/2"))}))})});
    e.push_back({"isco_rms", Row({Sub(T("r"), U("ms")), U(" = "), T("M"), Brk(Row({U("3 + "), Sub(T("Z"), U("2")), U(" ∓ "), Sqrt(Row({Par(Row({U("3 − "), Sub(T("Z"), U("1"))})), Par(Row({U("3 + "), Sub(T("Z"), U("1")), U(" + 2"), Sub(T("Z"), U("2"))}))}))}))})});
    e.push_back({"doppler_g_V", Row({T("g"), U(" = "), Frac(Row({Sup(T("e"), T("ν")), Sqrt(Row({U("1 − "), sq("V")}))}), Row({U("1 − Ω"), T("λ")})), Sp(0.8f), T("V"), U(" = "), Par(Row({U("Ω − "), T("ω")})), Sup(T("e"), Row({T("ψ"), U(" − "), T("ν")}))})});
    e.push_back({"flux_Iobs_Teff", Row({Sub(T("I"), U("obs")), U(" = "), Sup(T("g"), U("4")), Sub(T("I"), U("em")), Sp(0.8f), T("F"), U(" = "), Frac(Row({Dot(T("M")), T("f")}), Row({U("4π"), T("r")})), Sp(0.8f), T("σ"), SubSup(T("T"), U("eff"), U("4")), U(" = "), T("F")})});
    e.push_back({"isco_Z1_Z2", Row({Sub(T("Z"), U("1")), U(" = 1 + "), Sup(Par(Row({U("1 − "), Frac(sq("a"), sq("M"))})), U("1/3")), Brk(Row({Sup(Par(Row({U("1 + "), Frac(T("a"), T("M"))})), U("1/3")), U(" + "), Sup(Par(Row({U("1 − "), Frac(T("a"), T("M"))})), U("1/3"))})), Sp(0.8f), Sub(T("Z"), U("2")), U(" = "), Sqrt(Row({U("3"), Frac(sq("a"), sq("M")), U(" + "), SubSup(T("Z"), U("1"), U("2"))}))})});
    e.push_back({"radial_R_Delta", Row({T("R"), Par(T("r")), U(" = "), Sup(Par(Row({sq("r"), U(" + "), sq("a"), U(" − "), T("aλ")})), U("2")), U(" − Δ"), Brk(Row({T("η"), U(" + "), Sup(Par(Row({T("λ"), U(" − "), T("a")})), U("2"))})), Sp(0.8f), U("Δ = "), sq("r"), U(" − 2"), T("Mr"), U(" + "), sq("a")})});
    e.push_back({"polar_Theta_Mino", Row({U("Θ"), Par(T("θ")), U(" = "), T("η"), U(" + "), sq("a"), Sup(U("cos"), U("2")), T("θ"), U(" − "), Sup(T("λ"), U("2")), Sup(U("cot"), U("2")), T("θ"), Sp(0.8f), T("τ"), U(" = "), Int(), Frac(T("dr"), Row({U("±"), Sqrt(Row({T("R"), Par(T("r"))}))}))})});
    e.push_back({"marginally_bound_rmb", Row({Sub(T("r"), U("mb")), U(" = 2"), T("M"), U(" ∓ "), T("a"), U(" + 2"), Sqrt(T("M")), Sqrt(Row({T("M"), U(" ∓ "), T("a")}))})});
    e.push_back({"fcol_reinhard_Ld", Row({Sub(T("f"), U("col")), U(" = "), Sup(Par(Frac(U("72 keV"), Row({Sub(T("k"), U("B")), Sub(T("T"), U("eff"))}))), U("1/9")), Sp(0.8f), Sub(T("L"), U("d")), U(" = "), Frac(Row({T("L"), Par(Row({U("1 + "), Frac(T("L"), SubSup(T("L"), U("w"), U("2")))}))}), Row({U("1 + "), T("L")}))})});
    return e;
}
// 0.101.2: strict physical placement — black shadow sphere holds ONLY horizon, spacetime, and shadow equations
std::vector<EqItem> horizonEqItems() {
    return {
        {"horizon_rpm", horizonEq()},
        {"horizon_omegaH", omegaH()},
        {"kerr_metric", kerrMetric()},
        {"frame_dragging", dragging()},
        {"static_limit", staticLimit()},
        {"photon_orbit", photonOrbit()},
        {"synge_shadow", syngeShadow()},
    };
}
std::vector<B> discEquations() {
    std::vector<B> e;
    for (auto& it : discEqItems()) { it.box->measure(); e.push_back(std::move(it.box)); }
    return e;
}
std::vector<B> horizonEquations() {
    std::vector<B> e;
    for (auto& it : horizonEqItems()) { it.box->measure(); e.push_back(std::move(it.box)); }
    return e;
}

// lays equations round one band (the whole width, seamless): from equation `first` on, as many as fit with at least gapEm between them, the rest of the
// width shared out evenly. em: px per em vertically; sx: horizontal px per vertical px; yc: the band's centre row
int fillBand(Canvas& cv, const std::vector<B>& eqs, int first, float yc, float em, float sx, float maxH, float hw, float x0, int& next) {
    const float circEm = static_cast<float>(cv.w) / (em * sx), gap = 1.7f;
    std::vector<int> pick;
    float used = 0;
    const int n = static_cast<int>(eqs.size());
    for (int k = 0; k < n; k++) {
        const int i = (first + k) % n;
        const float sc = std::min(1.0f, maxH / ((eqs[static_cast<std::size_t>(i)]->asc + eqs[static_cast<std::size_t>(i)]->desc) * em));
        const float wEm = eqs[static_cast<std::size_t>(i)]->w * sc + gap;
        if (used + wEm > circEm) continue;
        pick.push_back(i); used += wEm;
    }
    next = (first + static_cast<int>(pick.size())) % n;
    if (pick.empty()) return 0;
    const float extra = (circEm - used) / static_cast<float>(pick.size());
    float xEm = x0 / (em * sx);
    for (int i : pick) {
        const Box& b = *eqs[static_cast<std::size_t>(i)];
        const float sc = std::min(1.0f, maxH / ((b.asc + b.desc) * em)), e = em * sc;
        b.draw(cv, xEm * em * sx, yc + 0.5f * (b.asc - b.desc) * e, e, sx, hw * std::max(sc, 0.75f));
        xEm += b.w * sc + gap + extra;
    }
    return static_cast<int>(pick.size());
}

float valueNoise(float x, float y, int period, std::uint32_t seed) {
    const auto h = [seed](int a, int b) {
        std::uint32_t v = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u + seed * 1442695041u;
        v = (v ^ (v >> 13)) * 1274126177u;
        return static_cast<float>((v ^ (v >> 16)) & 0xFFFFu) / 65535.0f;
    };
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - x0, fy = y - y0, ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    const auto w = [period](int v) { int r = v % period; return r < 0 ? r + period : r; };
    return (h(w(x0), w(y0)) * (1 - ux) + h(w(x0 + 1), w(y0)) * ux) * (1 - uy) + (h(w(x0), w(y0 + 1)) * (1 - ux) + h(w(x0 + 1), w(y0 + 1)) * ux) * uy;
}

}  // namespace

EqPaperImage generateEquationsPaper(int w, int h, EqAtlasInfo* info) {
    const auto t0 = std::chrono::steady_clock::now();
    EqPaperImage out;
    out.w = w; out.h = h;
    out.rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
    const float pxRad = static_cast<float>(w / (2 * kPi));   // horizontal px per radian (both maps)
    int rings = 0, lines = 0, glyphs = 0, discGlyphs = 0;

    // the disc: ring i between rows i H / 15 and (i + 1) H / 15; v px per unit of ln r = H / 6; conformal: x stretched by pxRad / (H / 6)
    std::thread discJob([&] {
        Canvas cv(w, h);
        const std::vector<B> eqs = discEquations();
        const float pxLn = static_cast<float>(h / kPaperLnSpan), sx = pxRad / pxLn, band = static_cast<float>(h) / kPaperRings;
        const float em = band * 0.37f, hw = std::max(0.75f, band * 0.012f);
        int next = 0;
        for (int i = 0; i < kPaperRings; i++) {
            const float y0 = (kPaperRings - 1 - i) * band, yc = y0 + 0.5f * band;   // 0.101.2: v = 1 - ln r / 6 maps ring i to band (kPaperRings - 1 - i)
            // the orbital lines: a pair of hairlines on each ring's edges and a dotted line inside each
            for (float off : {0.035f, 0.075f}) {
                cv.seg(0, y0 + off * band, static_cast<float>(w), y0 + off * band, off < 0.05f ? hw * 0.85f : hw * 0.55f, 1.0f);
            }
            for (int k = 0; k < 160; k++) {
                const float x = (k + 0.5f) * w / 160.0f;
                cv.seg(x, y0 + 0.93f * band, x, y0 + 0.93f * band, hw * 0.75f, sx);
            }
            // the text: a ring spans 0.4 in ln r, so on the screen its width grows as r. Outer rings hold more rows of smaller writing (rows about
            // (r_i / 8)^(1/2), r_i the ring's centre), so the writing grows only about as r^(1/2) out to the disc's edge
            const float ri = static_cast<float>(paperRingRadius(i));
            const int rows = std::clamp(static_cast<int>(std::lround(std::sqrt(ri / 8.0f))), 1, 4);
            int got = 0;
            for (int k = 0; k < rows; k++) {
                const float yk = rows == 1 ? yc : y0 + band * (0.12f + 0.78f * (k + 0.5f) / rows);
                got += fillBand(cv, eqs, next, yk, em / rows, sx, band * 0.72f / rows, hw, static_cast<float>((i * 977 + k * 613) % w), next);
            }
            if (got > 0) rings++;
        }
        discGlyphs = cv.glyphs;
        for (std::size_t p = 0; p < cv.ink.size(); p++) out.rgba[p * 4 + 0] = cv.ink[p];
    });
    // the horizon: lines at theta = 90 deg + {-44, -22, 0, 22, 44} deg, each stretched by 1 / sin(theta) (equirectangular)
    {
        Canvas cv(w, h);
        const std::vector<B> eqs = horizonEquations();
        const float pxRadV = static_cast<float>(h / kPi), em = 0.092f * pxRadV, hw = std::max(0.75f, em * 0.036f);
        int next = 0;
        int li = 0;
        for (double dth : {-44.0, -22.0, 0.0, 22.0, 44.0}) {
            const double th = (90.0 + dth) * kPi / 180.0;
            const float sx = static_cast<float>((pxRad / pxRadV) / std::sin(th));
            const float yc = static_cast<float>(th * pxRadV);
            if (fillBand(cv, eqs, next, yc, em, sx, 2.3f * em, hw, static_cast<float>((li * 1531) % w), next) > 0) lines++;
            li++;
        }
        glyphs += cv.glyphs;
        for (std::size_t p = 0; p < cv.ink.size(); p++) out.rgba[p * 4 + 1] = cv.ink[p];
    }
    discJob.join();
    glyphs += discGlyphs;
    // the grain: two octaves of periodic value noise round 128
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float g = 0.65f * (valueNoise(x / 9.0f, y / 9.0f, w / 9 > 0 ? (w + 8) / 9 : 1, 101u) - 0.5f) + 0.35f * (valueNoise(x / 2.5f, y / 2.5f, 1 << 30, 307u) - 0.5f);
            std::uint8_t* d = &out.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            d[2] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(128 + 255 * g)), 0, 255));
            d[3] = 255;
        }
    if (info) {
        info->ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        info->glyphs = glyphs; info->discRings = rings; info->horizonLines = lines;
        std::lock_guard<std::mutex> lk(fonts().mx);
        info->missing = fonts().missing;
    }
    return out;
}

namespace {
std::once_flag g_once;
std::atomic<bool> g_ready{false};
EqPaperImage g_paper;
}  // namespace

const EqPaperImage& equationsPaper() {
    std::call_once(g_once, [] {
        g_paper = generateEquationsPaper(kPaperW, kPaperH);
        g_ready.store(true, std::memory_order_release);
    });
    return g_paper;
}

bool equationsPaperReady() { return g_ready.load(std::memory_order_acquire); }

std::vector<const char*> discEquationTags() {
    std::vector<const char*> out;
    for (const auto& it : discEqItems()) out.push_back(it.tag);
    return out;
}
std::vector<const char*> horizonEquationTags() {
    std::vector<const char*> out;
    for (const auto& it : horizonEqItems()) out.push_back(it.tag);
    return out;
}

}  // namespace blackhole
