// The GLSL sources of the 2D renderer ("#version 330 core" text; cmake/extract_glsl.cmake turns them into Vulkan SPIR-V). They live in their own header so the tests can compile every one of them with glslang
// (tests/check_shaders.py) without a graphics card, and the renderer uses exactly the same text.
#pragma once

namespace render {

// mode: 0 flat colour, 1 round dot, 2 lit ball, 3 Sun disc, 4 (unused since 0.49.4), 5 soft fading dot
static const char* const kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aParam;
uniform vec2 uSize;
out vec2 vUV;
out vec4 vColor;
out vec4 vParam;
void main() {
    vUV = aUV; vColor = aColor; vParam = aParam;
    gl_Position = vec4(aPos.x / uSize.x * 2.0 - 1.0, 1.0 - aPos.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

static const char* const kFragmentShader = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec4 vParam;
uniform vec3 uSpace;         // 0.50: the colour of empty space (sRGB); a lit ball's zero light (render/shading.h)
uniform sampler2D uMask;     // 0.56.0 (mode 6)
uniform int uMaskOn;
uniform ivec2 uMaskOrigin;
uniform int uLinOut;         // 0.99.3: 1 = drawn through the picture's sRGB view, premultiplied (Renderer2D::sphere and sunDisc): modes 2 and 3 give linear light
uniform vec3 uStarLd[15];    // 0.120.0: mode 3, per star (vParam.y: 0 A, 1 B, 2 Proxima) Claret 2000's a1..a4 and the scale s (r, g, b): orbit/alphacen_limb.h starLdUniform
out vec4 fragColor;
// 0.50: IEC 61966-2-1 (sRGB) transfer functions; C++ twin render/shading.h (srgbDecode, srgbEncode)
vec3 srgbDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 srgbEncode(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
// 0.102.0 (Bug #16): desaturate out-of-gamut linear star emission toward D65 white at fixed CIE luminance Y
vec3 starGamut(vec3 e) {
    float mx = max(e.r, max(e.g, e.b));
    if (mx <= 1.0) return e;
    float y = dot(e, vec3(0.2126, 0.7152, 0.0722));
    if (y >= 1.0) return vec3(1.0);
    float t = (1.0 - y) / (mx - y);
    return vec3(y) + t * (e - vec3(y));
}
void main() {
    int mode = int(vParam.x + 0.5);
    if (mode == 0) { fragColor = vColor; return; }
    if (mode == 9) {                                         // 0.90.0: a dashed line (the Orbit Lab's lines on the card): vUV.x the place along the run (points), dashes of vParam.y every vParam.z
        if (mod(vUV.x, vParam.z) >= vParam.y) discard;
        fragColor = vColor;
        return;
    }
    float d = length(vUV);                                   // 0 in the middle, 1 at the edge
    float aa = max(fwidth(d), 1e-4);
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);   // smooth edge, about one pixel wide
    if (mode == 1) { fragColor = uLinOut == 1 ? vec4(starGamut(vColor.rgb * (vColor.a * edge)), 0.0) : vec4(vColor.rgb, vColor.a * edge); return; }
    if (mode == 2) {                                         // lit ball: Lambert shading, light from the real direction of the Sun (right, down, towards you; 0.46.7)
        vec3 n = vec3(vUV.x, -vUV.y, sqrt(max(0.0, 1.0 - d * d)));
        vec3 Lr = vec3(vParam.y, -vParam.z, vParam.w);       // 0.85.0: its length is the sunlight factor (R1: true dimming times the exposure; 1 = even lighting)
        float kL = length(Lr);
        vec3 L = Lr / max(kL, 1e-30);
        float lit = max(dot(n, L), 0.0) * kL;
        vec3 cl = srgbDecode(uSpace) + srgbDecode(vColor.rgb) * lit;   // 0.50: in linear light, no ambient floor, no highlight (render/shading.h)
        float a = vColor.a * edge;
        fragColor = uLinOut == 1 ? vec4(clamp(cl, 0.0, 1.0) * a, a) : vec4(srgbEncode(cl), a);   // 0.99.3: the edge blended in linear light
        return;
    }
    if (mode == 3) {                                         // a star's disc (0.85.0: Alpha Centauri's stars only; the Sun is kPlanetFS uMode 4, Neckel & Labs 1994).
        // 0.120.0: per channel, Claret 2000's 4-coefficient law I(mu) / I(1) = 1 - sum a_k (1 - mu^(k/2)) (B, V, R for blue, green, red) times s_c, so the disc's
        // mean colour is the star's measured one (C++ twin orbit/alphacen_limb.h starLimb; until 0.119.0 the grey Eddington 0.4 + 0.6 mu)
        float mu = sqrt(max(1.0 - d * d, 0.0));
        int st = clamp(int(vParam.y + 0.5), 0, 2) * 5;
        float rm = sqrt(mu);
        vec3 prof = vec3(1.0) - uStarLd[st] * (1.0 - rm) - uStarLd[st + 1] * (1.0 - mu) - uStarLd[st + 2] * (1.0 - mu * rm) - uStarLd[st + 3] * (1.0 - mu * mu);
        vec3 cl = srgbDecode(vColor.rgb) * (uStarLd[st + 4] * prof);
        float a = vColor.a * edge;
        fragColor = uLinOut == 1 ? vec4(clamp(cl, 0.0, 1.0) * a, a) : vec4(srgbEncode(cl), a);   // 0.99.3: the edge blended in linear light
        return;
    }
    if (mode == 5) { fragColor = vec4(vColor.rgb, vColor.a * clamp(1.0 - d, 0.0, 1.0)); return; }   // soft dot fading to nothing at the edge
    if (mode == 6) {                                         // 0.56.0: a round dot through the spinning hole's open-sky share (Renderer2D::maskedDisc)
        float m = 1.0;
        if (uMaskOn == 1) { ivec2 q = clamp(ivec2(gl_FragCoord.xy) - uMaskOrigin, ivec2(0), textureSize(uMask, 0) - 1); m = texelFetch(uMask, q, 0).r; }
        fragColor = uLinOut == 1 ? vec4(starGamut(vColor.rgb * (vColor.a * edge * m)), 0.0) : vec4(vColor.rgb, vColor.a * edge * m);
        return;
    }
    fragColor = vColor;   // (mode 4, the Sun's glow, removed in 0.49.4: the corona is far too faint to show next to the disc)
}
)";

// Squares for instanced drawing: a unit square's corners (per vertex) moved to each centre (per instance)
static const char* const kSquareVS = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec2 aCentre;
uniform vec2 uSize;
uniform float uSide;
void main() {
    vec2 p = aCentre + aCorner * uSide;
    gl_Position = vec4(p.x / uSize.x * 2.0 - 1.0, 1.0 - p.y / uSize.y * 2.0, 0.0, 1.0);
}
)";
static const char* const kSquareFS = R"(#version 330 core
uniform vec4 uColor;
out vec4 fragColor;
void main() { fragColor = uColor; }
)";

// Blobs: one instanced quad per blob. The fragment shader fills it like a canvas radial gradient
// (two circles: the focal circle and the blob's edge), or with the fuzzy-nucleon profile, or flat.
static const char* const kBlobVS = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 aPosKind;      // x, y, r, kind
layout(location = 2) in vec4 aFocal;        // fx, fy, f0, s1 (kind 5 and 6: fx is the colour group of the dot)
layout(location = 3) in vec4 aC0;
layout(location = 4) in vec4 aC1;
layout(location = 5) in vec4 aC2;
uniform vec2 uSize;
uniform int uPalWheel;                      // kind 5 / 6 dots (Renderer2D::blobsPalette): 1 = the group is a bin of the phase wheel, 0 = the group is Sign (0 = +, else -)
uniform int uPalLight;                      // the wheel's light-page colours
uniform vec4 uPalPlus;
uniform vec4 uPalMinus;
out vec2 vLocal;
flat out vec4 vPosKind;
flat out vec4 vFocal;
flat out vec4 vC0;
flat out vec4 vC1;
flat out vec4 vC2;

// Phase colours on the GPU (0.13 stage 1). phaseRgb() is a direct port of atom::phaseRgb() in src/atom/phase_wheel.h: the C++ function is the reference, this has the
// same steps and the same constants (CIELAB circle of constant lightness -> CIE XYZ, D65 -> linear sRGB -> sRGB gamma, clipped), in 32-bit floats instead of doubles.
// The phase of bin g is atom::phaseOfBin(g) = 2 pi g / kPhaseBins, with kPhaseBins = 24.
float finv(float t) { return t > 6.0 / 29.0 ? t * t * t : 3.0 * (6.0 / 29.0) * (6.0 / 29.0) * (t - 4.0 / 29.0); }
vec3 phaseRgb(float arg, bool lightPage) {
    float L = lightPage ? 52.0 : 72.0, C = lightPage ? 30.0 : 39.0;
    float a = C * cos(arg), b = C * sin(arg);
    float fy = (L + 16.0) / 116.0, fx = fy + a / 500.0, fz = fy - b / 200.0;
    float X = 0.95047 * finv(fx), Y = finv(fy), Z = 1.08883 * finv(fz);          // D65 white point
    vec3 lin = vec3(3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z);
    vec3 c;
    for (int i = 0; i < 3; i++) {
        float v = clamp(lin[i], 0.0, 1.0);
        c[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
    }
    return c;
}
// 0.114.0: port of atom::neutralRgb() (phase_wheel.h): the wheel's lightness with chroma 0, the grey of colour group 24 (the Rabi mode's mixed part)
vec3 neutralRgb(bool lightPage) {
    float L = lightPage ? 52.0 : 72.0;
    float fy = (L + 16.0) / 116.0;
    float X = 0.95047 * finv(fy), Y = finv(fy), Z = 1.08883 * finv(fy);
    vec3 lin = vec3(3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z);
    vec3 c;
    for (int i = 0; i < 3; i++) {
        float v = clamp(lin[i], 0.0, 1.0);
        c[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
    }
    return c;
}

void main() {
    float kind = aPosKind.w;
    vec4 c0 = aC0;
    if (kind > 4.5 && kind < 6.5) {                           // kind 5 / 6: a square / a soft dot whose colour is picked here from its group; the rest of the shaders see kind 2 / 4
        int g = int(aFocal.x + 0.5);
        vec3 rgb = uPalWheel != 0 ? (g >= 24 ? neutralRgb(uPalLight != 0) : phaseRgb(2.0 * 3.14159265358979323846 * float(g) / 24.0, uPalLight != 0)) : (g == 0 ? uPalPlus.rgb : uPalMinus.rgb);
        c0 = vec4(rgb, aC0.a);
        kind = kind > 5.5 ? 4.0 : 2.0;
    }
    float r = aPosKind.z;
    float ext = kind > 1.5 && kind < 2.5 ? r : r + 1.0;   // squares are exact; round things get a pixel for the smooth edge
    if (kind > 9.5 && kind < 10.5) ext = r * clamp(aFocal.y, 0.0, 1.0) + 1.0;   // 0.66.0, kind 10: the quad reaches only where its light is (fy, units of r)
    if (kind > 11.5 && kind < 12.5) ext = r;              // 0.123.0, kind 12: a tile of glowField, exact (the tiles meet edge to edge)
    vec2 p = aPosKind.xy + aCorner * 2.0 * ext;
    vLocal = aCorner * 2.0 * ext / max(r, 1e-6);
    vPosKind = vec4(aPosKind.xyz, kind); vFocal = aFocal; vC0 = c0; vC1 = aC1; vC2 = aC2;
    gl_Position = vec4(p.x / uSize.x * 2.0 - 1.0, 1.0 - p.y / uSize.y * 2.0, 0.0, 1.0);
}
)";
static const char* const kBlobFS = R"(#version 330 core
in vec2 vLocal;
flat in vec4 vPosKind;
flat in vec4 vFocal;
flat in vec4 vC0;
flat in vec4 vC1;
flat in vec4 vC2;
uniform float uFuzz[65];                    // 0.117.0: 65 samples (was 17)
uniform vec4 uSph[64];                      // 0.40, kind 9: every sphere of the draw (Renderer2D::spheres): x, y (points), z (points, towards the viewer), r (points)
uniform int uSphN;
uniform int uLinOut;                        // 0.99.3, kind 9: 1 = drawn through sRGB view; 0.102.0 (Bug #19): inside HDR cloud layer, decode sRGB dot colours to linear light
uniform vec4 uStk[128];                     // 0.123.0, kind 12: the tile's glow stacks, two each: (x, y, the stack's quad half size, profile strength), (colour, Gaussians' strength)
uniform int uStkN;
out vec4 fragColor;
// 0.98.0: IEC 61966-2-1 (sRGB) transfer functions for kind 9; C++ twin render/shading.h (srgbDecode, srgbEncode)
vec3 sphDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 sphEncode(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
vec3 blobRgb(vec3 c) { return uLinOut == 1 ? sphDecode(c) : c; }
void main() {
    int kind = int(vPosKind.w + 0.5);
    if (kind == 9) {                                         // 0.40: a sphere with a true depth at every pixel (the Molecule Lab's Space-filling). The pixel is dropped where
        float r = vPosKind.z;                                // another sphere of the draw is nearer, so two balls meet along their real intersection curve whatever the
        float d2 = dot(vLocal, vLocal), d = sqrt(d2);        // drawing order (painting whole discs back to front made a ball jump in front of its neighbour at once)
        float aa = max(fwidth(d), 1e-4);
        float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);
        if (edge <= 0.0) discard;
        float nz = sqrt(max(1.0 - d2, 0.0));
        float zi = vFocal.y + r * nz;
        vec2 p = vPosKind.xy + vLocal * r;
        vec2 gi = -vLocal / max(nz, 1e-3);                   // the gradient of this sphere's depth on the screen (dz per point)
        int me = int(vFocal.x + 0.5);
        float seam = 1e9;                                    // points to the nearest curve where a sphere behind meets this one
        for (int j = 0; j < uSphN; j++) {
            if (j == me) continue;
            vec4 S = uSph[j];
            vec2 q = p - S.xy;
            float qq = dot(q, q), rr = S.w * S.w;
            if (qq >= rr) continue;
            float hj = sqrt(rr - qq), m = zi - (S.z + hj);
            if (m < 0.0 || (m == 0.0 && j > me)) discard;   // the other sphere is nearer here
            if (m < 4.0) seam = min(seam, m / max(length(gi + q / max(hj, 1e-3)), 1e-3));   // (only where the two surfaces nearly meet: far behind, the other's steep edge is no seam)
        }
        // 0.98.0 (28 Nov review): Lambert's law in linear light, the light from the viewer (as the Density surface's, molecule/surface_draw.h: mirror-image atoms
        // are lit the same): the element's colour (vC1, sRGB) decoded, times cos of the angle between the normal (vLocal, nz) and the line of sight, which is nz,
        // then encoded (C++ twin render/shading.h shadeEncoded). Never brighter than the colour itself, no floor. Until 0.97 a gradient between two sRGB colours
        // and two Phong highlights (a drawing choice, no source).
        vec3 c = sphEncode(sphDecode(vC1.rgb) * nz);
        float line = min((1.0 - d) * r, seam), w = vFocal.z;  // the outline (vC0, w points wide): along the edge and along the meeting curves
        float o = 1.0 - smoothstep(w - 0.5, w + 0.5, line);
        if (uLinOut == 1) { fragColor = vec4(mix(sphDecode(vC1.rgb) * nz, sphDecode(vC0.rgb), o * vC0.a), edge); return; }   // 0.99.3: and the outline mixed in linear light
        fragColor = vec4(mix(c, vC0.rgb, o * vC0.a), edge);
        return;
    }
    if (kind == 2) { fragColor = vec4(blobRgb(vC0.rgb), vC0.a); return; }
    if (kind == 10) {                                        // 0.66.0: a glow stack, one quad for several glows round one centre (a nucleon's), added up as their own blobs
        float d = length(vLocal), fw = fwidth(d), a = 0.0;   // uSph[i] = (radius / r, relative strength, 1: kind 1's profile (strength vFocal.x) or 0: kind 4's
        for (int i = 0; i < uSphN; i++) {                    // Gaussian (strength vC0.a), -)
            vec4 S = uSph[i];
            float di = d / S.x;
            if (S.z > 0.5) {
                float aa = max(fw / S.x, 1e-4);
                float x = clamp(di, 0.0, 1.0) * 64.0;
                int j = int(min(floor(x), 63.0));
                a += vFocal.x * S.y * mix(uFuzz[j], uFuzz[j + 1], x - float(j)) * (1.0 - smoothstep(1.0 - aa, 1.0 + aa, di));
            } else a += vC0.a * S.y * (exp(-9.0 * di * di) - 1.2340980e-4) * 1.00012342 * step(di, 1.0);   // 0.117.0: cut at 3 sigma (atom/quark_tomo.h pkGlowKernel; was exp(-4 d^2))
        }
        fragColor = vec4(blobRgb(vC0.rgb), a);
        return;
    }
    if (kind == 12) {                                        // 0.123.0: a tile of glowField: every glow stack (kind 10) whose quad covers this pixel, summed here, written once
        float R = vFocal.x;                                  // the stacks' radius (points): their table is in units of it
        vec2 px = vPosKind.xy + vLocal * vPosKind.z;         // this pixel's centre (points)
        float ppx = abs(dFdx(px.x)), ppy = abs(dFdy(px.y));  // points per pixel (fwidth of kind 10's distance, worked out per stack below)
        vec3 sumC = vec3(0.0);
        float sumA = 0.0;
        for (int k = 0; k < uStkN; k++) {
            vec4 P = uStk[2 * k], C = uStk[2 * k + 1];
            vec2 q = px - P.xy;
            if (max(abs(q.x), abs(q.y)) >= P.z) continue;   // outside the stack's own quad (kind 10 draws no pixel there)
            float lq = length(q), d = lq / R, fw = (abs(q.x) * ppx + abs(q.y) * ppy) / (max(lq, 1e-6) * R), a = 0.0;
            for (int i = 0; i < uSphN; i++) {                // (as kind 10)
                vec4 S = uSph[i];
                float di = d / S.x;
                if (S.z > 0.5) {
                    if (P.w == 0.0) continue;                // (no rest profile on this stack: kind 10 adds 0 times it)
                    float aa = max(fw / S.x, 1e-4);
                    float x = clamp(di, 0.0, 1.0) * 64.0;
                    int j = int(min(floor(x), 63.0));
                    a += P.w * S.y * mix(uFuzz[j], uFuzz[j + 1], x - float(j)) * (1.0 - smoothstep(1.0 - aa, 1.0 + aa, di));
                } else if (C.w != 0.0) a += C.w * S.y * (exp(-9.0 * di * di) - 1.2340980e-4) * 1.00012342 * step(di, 1.0);
            }
            sumC += blobRgb(C.rgb) * a;
            sumA += a;
        }
        if (sumA <= 0.0) discard;
        fragColor = vec4(sumC / sumA, sumA);                 // (the additive blend multiplies the colour by sumA again)
        return;
    }
    if (kind == 7) {                                         // a ring (0.16 stage 5): a band of half width vFocal.z round the circle of radius vFocal.x (units of r)
        float e = abs(length(vLocal) - vFocal.x) - vFocal.z;   // 0.117.0: its edges smoothed over one pixel (was a hard discard: jagged at the antiquarks' few-point rings)
        float aa = max(fwidth(length(vLocal)), 1e-4);
        float cov = 1.0 - smoothstep(-0.5 * aa, 0.5 * aa, e);
        if (cov <= 0.0) discard;
        fragColor = vec4(vC0.rgb, vC0.a * cov); return;
    }
    if (kind == 8) {                                         // a line (0.16 stage 5): from -vFocal.xy to +vFocal.xy, half width vFocal.z, hard-edged and without caps, as Renderer2D::line
        vec2 a = vFocal.xy;
        float L2 = max(dot(a, a), 1e-12);
        if (abs(dot(vLocal, a)) > L2 || abs(vLocal.x * a.y - vLocal.y * a.x) > vFocal.z * sqrt(L2)) discard;
        fragColor = vC0; return;
    }
    float d = length(vLocal);
    float aa = max(fwidth(d), 1e-4);
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);
    if (kind == 3) { fragColor = vec4(blobRgb(vC0.rgb), vC0.a * edge); return; }
    if (kind == 11) {                                        // 0.117.0: a nucleon's quark-density Gaussian on its own (PL_NUC_OLDGLOW's reference), cut at 3 sigma as in kind 10
        float g = (exp(-9.0 * d * d) - 1.2340980e-4) * 1.00012342;   // exp(-9) = 1.2340980e-4 (atom/quark_tomo.h pkGlowKernel)
        fragColor = vec4(blobRgb(vC0.rgb), vC0.a * g * step(d, 1.0));
        return;
    }
    if (kind == 4) {                                         // soft round dot: a Gaussian falloff that reaches exactly 0 at the edge (the electron cloud's glow)
        float g = (exp(-4.0 * d * d) - 0.0183156) * 1.018657;    // exp(-4) = 0.0183156
        fragColor = vec4(blobRgb(vC0.rgb), vC0.a * g * step(d, 1.0));
        return;
    }
    if (kind == 1) {                                         // fuzzy nucleon: the tabulated column-density profile
        float x = clamp(d, 0.0, 1.0) * 64.0;
        int i = int(min(floor(x), 63.0));
        float a = mix(uFuzz[i], uFuzz[i + 1], x - float(i));
        fragColor = vec4(blobRgb(vC0.rgb), vC0.a * a * edge);
        return;
    }
    // two-circle radial gradient (as the canvas createRadialGradient): find the largest t with
    // |p - c(t)| = r(t), c(t) = F (1 - t), r(t) = f0 + t (1 - f0)
    vec2 F = vFocal.xy, q = vLocal - F;
    float f0 = vFocal.z, dr = 1.0 - f0;
    float A = dot(F, F) - dr * dr, B = dot(q, F) - f0 * dr, C = dot(q, q) - f0 * f0;
    float t;
    if (abs(A) < 1e-6) t = -C / (2.0 * B);
    else {
        float disc = max(B * B - A * C, 0.0), sq = sqrt(disc);
        float t1 = (-B + sq) / A, t2 = (-B - sq) / A;
        t = max(t1, t2);
        if (f0 + t * dr < 0.0) t = min(t1, t2);
    }
    t = clamp(t, 0.0, 1.0);
    float s1 = clamp(vFocal.w, 1e-4, 0.9999);
    vec4 c = t < s1 ? mix(vC0, vC1, t / s1) : mix(vC1, vC2, (t - s1) / (1.0 - s1));
    fragColor = vec4(c.rgb, c.a * edge);
}
)";
// 0.46 (C4): the Cloud 3D Glow dots straight from a GPU buffer of the dots' places (metres), kept between frames. This shader does per dot what atom_view and cloud_dots.cpp did on the CPU
// every frame (projectCloud, the GlowDot depth size and weight, softDot): the same formulas in the same order, in 32-bit floats; it hands the blob fragment shader (kBlobFS) a kind-4 soft dot.
// Hidden dots (group 255) and dots off the picture are sent outside the clip volume (nothing drawn), as the CPU skipped them.
static const char* const kCloudVS = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec3 aPos;
layout(location = 2) in float aGroup;
uniform vec2 uSize;
uniform vec4 uCam0;                         // cx, cy (points), pxm (points per metre), ext (the cloud's radius, m)
uniform vec4 uCam1;                         // cos yaw, sin yaw, cos pitch, sin pitch
uniform vec2 uView;                         // the picture's width and height (points): dots outside are not drawn
uniform float uLight;                       // base x exposure x 12,000 / dots: the light of a dot of depth weight 1 (cloud_light.h cloudDotLight before its depth weight)
uniform int uPalWheel;
uniform int uPalLight;
uniform vec4 uPalPlus;
uniform vec4 uPalMinus;
out vec2 vLocal;
flat out vec4 vPosKind;
flat out vec4 vFocal;
flat out vec4 vC0;
flat out vec4 vC1;
flat out vec4 vC2;
float finv(float t) { return t > 6.0 / 29.0 ? t * t * t : 3.0 * (6.0 / 29.0) * (6.0 / 29.0) * (t - 4.0 / 29.0); }
vec3 phaseRgb(float arg, bool lightPage) {
    float L = lightPage ? 52.0 : 72.0, C = lightPage ? 30.0 : 39.0;
    float a = C * cos(arg), b = C * sin(arg);
    float fy = (L + 16.0) / 116.0, fx = fy + a / 500.0, fz = fy - b / 200.0;
    float X = 0.95047 * finv(fx), Y = finv(fy), Z = 1.08883 * finv(fz);          // D65 white point
    vec3 lin = vec3(3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z);
    vec3 c;
    for (int i = 0; i < 3; i++) {
        float v = clamp(lin[i], 0.0, 1.0);
        c[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
    }
    return c;
}
// 0.114.0: port of atom::neutralRgb() (phase_wheel.h): the wheel's lightness with chroma 0, the grey of colour group 24 (the Rabi mode's mixed part)
vec3 neutralRgb(bool lightPage) {
    float L = lightPage ? 52.0 : 72.0;
    float fy = (L + 16.0) / 116.0;
    float X = 0.95047 * finv(fy), Y = finv(fy), Z = 1.08883 * finv(fy);
    vec3 lin = vec3(3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z);
    vec3 c;
    for (int i = 0; i < 3; i++) {
        float v = clamp(lin[i], 0.0, 1.0);
        c[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
    }
    return c;
}

void main() {
    vFocal = vec4(0.0); vC1 = vec4(0.0); vC2 = vec4(0.0);
    float x1 = aPos.x * uCam1.x - aPos.y * uCam1.y, y1 = aPos.x * uCam1.y + aPos.y * uCam1.x;
    float dep = y1 * uCam1.z - aPos.z * uCam1.w, up = y1 * uCam1.w + aPos.z * uCam1.z;
    float f = 1.0 / (1.0 + dep / (4.0 * uCam0.w));
    float X = uCam0.x + x1 * uCam0.z * f, Y = uCam0.y - up * uCam0.z * f;
    int g = int(aGroup + 0.5);
    if (g == 255 || X < 0.0 || X > uView.x || Y < 0.0 || Y > uView.y) { vLocal = vec2(0.0); vPosKind = vec4(0.0); vC0 = vec4(0.0); gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    float r = 4.6, wt = 0.75;               // 0.99.4: one size and weight at every depth (atom/cloud_dots.h kGlow3DRadius, kGlow3DWeight)
    float a = clamp(min(1.0, uLight * wt), 0.0, 1.0);
    vec3 rgb = uPalWheel != 0 ? (g >= 24 ? neutralRgb(uPalLight != 0) : phaseRgb(2.0 * 3.14159265358979323846 * float(g) / 24.0, uPalLight != 0)) : (g == 0 ? uPalPlus.rgb : uPalMinus.rgb);
    float ext = r + 1.0;
    vec2 p = vec2(X, Y) + aCorner * 2.0 * ext;
    vLocal = aCorner * 2.0 * ext / max(r, 1e-6);
    vPosKind = vec4(X, Y, r, 4.0); vC0 = vec4(rgb, a);
    gl_Position = vec4(p.x / uSize.x * 2.0 - 1.0, 1.0 - p.y / uSize.y * 2.0, 0.0, 1.0);
}
)";
// 0.46 (C4): the exposure's grid on the GPU: each shown dot is one point in the cell of 8 x 8 points it falls in, adding its footprint (depth weight x r^2 x 0.785), into a small float picture
// of the grid's size (additive blending): the grid glowBlobs built on the CPU, summed in another order. The CPU then reads the few thousand cells back and picks the exposure as before.
static const char* const kCloudGridVS = R"(#version 330 core
layout(location = 1) in vec3 aPos;
layout(location = 2) in float aGroup;
uniform vec4 uCam0;
uniform vec4 uCam1;
uniform vec2 uView;
uniform vec2 uGrid;                         // the grid's cells across and down (int(w / 8) + 2, int(h / 8) + 2)
out float vVal;
void main() {
    float x1 = aPos.x * uCam1.x - aPos.y * uCam1.y, y1 = aPos.x * uCam1.y + aPos.y * uCam1.x;
    float dep = y1 * uCam1.z - aPos.z * uCam1.w, up = y1 * uCam1.w + aPos.z * uCam1.z;
    float f = 1.0 / (1.0 + dep / (4.0 * uCam0.w));
    float X = uCam0.x + x1 * uCam0.z * f, Y = uCam0.y - up * uCam0.z * f;
    int g = int(aGroup + 0.5);
    vVal = 0.0;
    if (g == 255 || X < 0.0 || X > uView.x || Y < 0.0 || Y > uView.y) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    float r = 4.6, wt = 0.75;               // 0.99.4: one size and weight at every depth (atom/cloud_dots.h kGlow3DRadius, kGlow3DWeight)
    vVal = wt * r * r * 0.785;
    int cx = max(0, min(int(uGrid.x) - 1, int(X / 8.0))), cy = max(0, min(int(uGrid.y) - 1, int(Y / 8.0)));
    gl_Position = vec4((float(cx) + 0.5) / uGrid.x * 2.0 - 1.0, (float(cy) + 0.5) / uGrid.y * 2.0 - 1.0, 0.0, 1.0);
    gl_PointSize = 1.0;
}
)";
static const char* const kCloudGridFS = R"(#version 330 core
in float vVal;
out vec4 fragColor;
void main() { fragColor = vec4(vVal, 0.0, 0.0, 0.0); }
)";
// The soft layer: its texture (premultiplied colours) stretched over the picture
static const char* const kCompositeVS = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
out vec2 vUV;
void main() { vUV = aCorner + 0.5; gl_Position = vec4(aCorner * 2.0, 0.0, 1.0); }
)";
static const char* const kCompositeFS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
out vec4 fragColor;
void main() { fragColor = texture(uTex, vUV); }
)";

// 0.129.0: the 2D renderer's layer composite (VkDraw2D kComposite). kCompositeFS above stays the plain copy the Black Hole Lab's passes use.
// uTone 1 (an electron or molecule cloud's float layer on a dark page, Renderer2D::endCloudLayer's shoulder): the glow's shoulder. The brightest channel m
// goes to T(m) = L / (L + c), L = ln(1 + a m), and all three channels are scaled by T(m) / m, so the colour's ratios (its hue) are kept exactly.
// T rises from 0, never reaches 1 (no channel clips), and lifts faint light (slope a / c at 0) so an outer shell 1e-4 of the core is seen. A display choice,
// not physics. The C++ twin: render/shading.h glowShoulder (the constants kGlowShoulderA, kGlowShoulderC come from there as uniforms).
static const char* const kCloudCompositeFS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform int uTone;
uniform float uToneA;
uniform float uToneC;
out vec4 fragColor;
void main() {
    vec4 c = texture(uTex, vUV);
    if (uTone == 1) {
        float m = max(c.r, max(c.g, c.b));
        if (m > 0.0) {
            float L = log(1.0 + uToneA * m);
            c.rgb *= (L / (L + uToneC)) / m;
        }
    }
    fragColor = c;
}
)";

// The grey pass: the picture's colours turned into their brightness. 0.98.3 (28 Nov review): the picture holds sRGB-encoded values (read through its UNORM
// view), so they are decoded, weighed by IEC 61966-2-1's luminance row in linear light, and encoded again (C++ twin render/shading.h greyOf).
static const char* const kGrayFS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
out vec4 fragColor;
vec3 srgbDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 srgbEncode(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
void main() {
    vec4 c = texture(uTex, vUV);
    float y = dot(srgbDecode(c.rgb), vec3(0.2126, 0.7152, 0.0722));
    fragColor = vec4(srgbEncode(vec3(y)), c.a);
}
)";

// A turning planet: each pixel of the disc -> a point on the ball -> latitude and longitude on the
// planet (through the matrix uK) -> its picture map (uMode 1, the map's middle at longitude uLon0), or its
// plain colour (uMode 0; 0.26: no grid, a planet without a map is drawn in its measured colour). Then lit from the Sun.
// uMode 2 (0.26): the sky photo. vUV is the offset from the middle of the picture in radians (right, down):
// the angle from straight ahead is its length (the night sky's map, orbit/sky.cpp skyScreen), so the direction
// is (sin th along vUV, -cos th in depth); uK turns it into galactic coordinates, and the Gaia map has
// galactic longitude growing to the left (render/planet_maps.cpp skyUV, the C++ twin). It fades out over the
// last 0.2 rad before 100 degrees, where the night sky's map ends.
static const char* const kPlanetFS = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec4 vParam;
uniform mat3 uK;
uniform int uMode;
uniform float uLod;
uniform float uLon0;
uniform sampler2D uTex;
uniform int uRingN;          // 0.26: ring bands that shadow the ball: (inner, outer radius in planet radii, optical depth); 0.51.2: up to 32 (Saturn: Cassini's profile)
uniform vec3 uRingB[32];
uniform int uRingProfOn;     // 0.102.0: 1 = use Saturn's 1024-sample Cassini UVIS profile uRingProf[256]
uniform vec4 uRingRange;     // (rLo, invStep, count, 0) in planet radii
uniform vec4 uRingProf[256]; // 1024 optical depths packed 4 per vec4 (4 KB)
uniform int uOccN;           // 0.51.2: round bodies that can eclipse the Sun here: (centre in the screen frame, right, up, towards you; radius), in units of this body's radius
uniform vec4 uOcc[4];
uniform float uSunAng;       // 0.51.2: the Sun's angular radius at this body, radians
uniform int uAir;            // 0.51.2: 1 = Earth's air (Rayleigh single scattering, render/shading.h earthAirLight), from the table uAirT
uniform vec3 uAirT[64];      // airTransmit at 64 path lengths, evenly spaced in ln(1 + m) from 0 to uAirK.z (render/shading.h airTableM; 0.120.0: was 48 rows in ln m)
uniform vec3 uAirK;          // (k = R / H, 0, ln(1 + m) of the last row)
uniform vec2 uShape;         // 0.27: the radii along the 90° E axis and the pole over the equatorial radius (1, 1: a ball)
uniform vec3 uSpace;         // 0.50: the colour of empty space (sRGB); a lit ball's zero light (render/shading.h)
uniform int uClouds;         // 0.77.0: 1 = the map's alpha is Earth's cloud cover (render/shading.h cloudsOver)
uniform int uLunar;          // 0.50: 1 = the Moon: McEwen's lunar photometric function instead of Lambert (render/shading.h mcewenLunar)
uniform vec2 uSurge;         // 0.120.0: a moon's opposition surge, (Ip / Ib, 1 / 2w in 1/rad): Lambert times 1 + x exp(-alpha y) (render/planet_maps.h moonSurge); (0, 1): none
uniform int uGiant;          // 0.96.0: 1 = Jupiter (lit times uGiantP per channel), 2 = Saturn (the Barkstrom law, uGiantP = A, B, scale); render/giant_photometry.h
                             // 0.112.0: 3 = Uranus or Neptune, Minnaert's law per channel, uGiantP = (k_r, k_g, k_b) (the Hubble OPAL READMEs)
uniform vec3 uGiantP;
uniform float uLightK;       // 0.85.0 (R1): the sunlight factor (1 au / d)^2 times the exposure (orbit/true_light.h); 1 = even lighting
uniform vec3 uLimb[6];       // 0.85.0 (R2): the Sun's edge, Neckel & Labs 1994: coefficient n of mu^n for r, g, b, each channel summing to 1 (render/sun_limb.h)
uniform vec3 uSunC;          // 0.85.0 (uMode 4): the Sun's disc centre, linear sRGB, brightest channel 1
uniform int uSpotN;          // 0.85.0 (R3, uMode 4): the sunspot groups: centre on the Sun's ball (its own frame, unit vector) and angular radius (radians)
uniform vec4 uSpot[64];
uniform vec4 uSpotB[64];     // 0.94.0: the umbra's angular radius, the penumbra's factor (render/sun_surface.h spotDraw)
uniform vec3 uUmbra;         // 0.94.0: the umbra's factor per channel (Maltby et al. 1986; render/sun_surface.h umbraRgb)
uniform vec3 uGranC[19];     // 0.94.0: the granulation's rms contrast per channel (Mathew, Zakharov & Solanki 2009); 0.119.0: at the 19 mu nodes 0.075 ... 0.975
                             // (Wedemeyer-Bohm & Rouppe van der Voort 2009 Table 2; render/sun_surface.h granContrastRgbNodes)
uniform vec4 uGran;          // 0.94.0: (grid spacings per radian of the Sun's ball, the time's fraction f, 1.2 Mm cells per radian, 1 = granulation on)
uniform int uGranK;          // 0.94.0: the pattern number k (render/sun_surface.h granTime)
uniform int uPhoto;          // 0.94.0: 1 = NASA SDO/HMI's photo in uTex (orbit/sun_photo.h)
uniform vec3 uPhotoO;        // the photo's observer direction, west and north, in the Sun's frame
uniform vec3 uPhotoW;
uniform vec3 uPhotoN;
uniform vec3 uPhotoGeo;      // the disc's centre x, y and radius, in the photo's pixels (pixel centres at whole numbers, y down)
uniform float uPhotoFit[6];  // the photo's own limb fit, grey / 255 against mu
uniform vec4 uPersp;         // 0.99.3: the 3D pinhole (a, b, k, g: render/ellipsoid.h, orbit/camera.h ballPerspective); (0, 0, 0, 1) orthographic (2D)
uniform int uLinOut;         // 0.99.3: 1 = drawn through the picture's sRGB view (render/vk_draw2d.h beginLinear): the colour is given in linear light and the
                             // edge is blended in linear light; 0 = encoded here and blended in sRGB values (a layer)
out vec4 fragColor;
const float PI = 3.14159265358979;
// 0.50: IEC 61966-2-1 (sRGB) transfer functions; C++ twin render/shading.h (srgbDecode, srgbEncode)
vec3 srgbDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 srgbEncode(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
vec4 outColour(vec3 lin, float a) { return uLinOut == 1 ? vec4(clamp(lin, 0.0, 1.0), a) : vec4(srgbEncode(lin), a); }
// 0.85.0 (R2): the eclipses with the Sun's measured edge, per channel. C++ twins render/sun_limb.h sunCoveredLimb and sunlightPastLimb (16-point
// Gauss-Legendre over the cut circles, t from 0 to pi with r = r0 + (r1 - r0)(1 - cos t) / 2; the whole circles exactly).
const float GLX[8] = float[8](0.0950125098, 0.2816035508, 0.4580167777, 0.6178762444, 0.7554044084, 0.8656312024, 0.9445750231, 0.9894009350);
const float GLW[8] = float[8](0.1894506105, 0.1826034150, 0.1691565194, 0.1495959888, 0.1246289713, 0.0951585117, 0.0622535239, 0.0271524594);
// 0.94.0: the granulation pattern; C++ twin render/sun_surface.h pcgHash, granCell (0.98.3: the cells' value smoothstep(0, 0.25, F2 - F1), not minus F1)
uint pcgHash(uint v) { uint s = v * 747796405u + 2891336453u; uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; return (w >> 22u) ^ w; }
float granCell(vec3 qIn, uint k) {
    uint hk = pcgHash(k);
    vec3 q = qIn + vec3(float(pcgHash(hk + 1u)), float(pcgHash(hk + 2u)), float(pcgHash(hk + 3u))) * (1.0 / 4294967296.0);   // the pattern's own grid offset
    vec3 fq = floor(q);
    ivec3 iq = ivec3(fq);
    // 0.128.0: the squared distances are compared (sqrt is monotonic, so the order is the same) and only F1 and F2 take a sqrt.
    // The z and y hashes are made once per row (the same chain pcgHash(x + pcgHash(y + pcgHash(z + hk))), bit for bit).
    float f1 = 81.0;
    float f2 = 81.0;
    for (int dz = -1; dz <= 1; dz++) {
        uint hz = pcgHash(uint(iq.z + dz) + hk);
        for (int dy = -1; dy <= 1; dy++) {
            uint hy = pcgHash(uint(iq.y + dy) + hz);
            for (int dx = -1; dx <= 1; dx++) {
                vec3 c = fq + vec3(float(dx), float(dy), float(dz));
                uint h = pcgHash(uint(iq.x + dx) + hy);
                uint h2 = pcgHash(h);
                uint h3 = pcgHash(h2);
                vec3 p = c + vec3(float(h), float(h2), float(h3)) * (1.0 / 4294967296.0);
                vec3 e = q - p;
                float d2 = dot(e, e);
                f2 = min(f2, max(f1, d2));
                f1 = min(f1, d2);
            }
        }
    }
    f1 = sqrt(f1);
    f2 = sqrt(f2);
    return smoothstep(0.0, 0.25, f2 - f1);
}
vec3 limbP(float mu) { vec3 p = vec3(0.0); float m = 1.0; for (int n = 0; n < 6; n++) { p += uLimb[n] * m; m *= mu; } return p; }
vec3 limbFlux() { vec3 f = vec3(0.0); for (int n = 0; n < 6; n++) f += 2.0 * uLimb[n] / float(n + 2); return f; }
vec3 sunCoveredLimb(float a, float b, float th) {
    if (a <= 0.0 || b <= 0.0 || th >= a + b) return vec3(0.0);   // 0.106.2: as render/sun_limb.h (a = 0: B and T divided by 0)
    float B = b / a, T = th / a;
    vec3 full = vec3(0.0);
    float rin = min(1.0, max(0.0, B - T));
    if (rin > 0.0) { float q = 1.0 - rin * rin; for (int n = 0; n < 6; n++) full += uLimb[n] * (2.0 / float(n + 2)) * (1.0 - pow(q, float(n + 2) / 2.0)); }
    float r0 = max(rin, abs(T - B)), r1 = min(1.0, T + B);
    vec3 cut = vec3(0.0);
    if (r1 > r0 && T > 0.0) {
        for (int k = 0; k < 16; k++) {
            float x = k < 8 ? -GLX[7 - k] : GLX[k - 8], w = k < 8 ? GLW[7 - k] : GLW[k - 8];
            float t = PI / 2.0 * (x + 1.0);
            float r = r0 + (r1 - r0) * (1.0 - cos(t)) / 2.0, dr = (r1 - r0) * sin(t) / 2.0 * PI / 2.0 * w;
            float ca = clamp((r * r + T * T - B * B) / (2.0 * r * T), -1.0, 1.0);
            cut += limbP(sqrt(max(0.0, 1.0 - r * r))) * (2.0 * acos(ca) * r * dr);
        }
        cut /= PI;
    }
    return clamp((full + cut) / limbFlux(), vec3(0.0), vec3(1.0));
}
vec3 sunlightPast(vec3 s, vec4 o, vec3 L) {
    vec3 d = o.xyz - s;
    float dist = length(d);
    if (dist <= o.w) return vec3(0.0);
    float along = dot(d, L);
    if (along <= 0.0) return vec3(1.0);
    return vec3(1.0) - sunCoveredLimb(uSunAng, asin(o.w / dist), atan(length(cross(d, L)), along));
}
// C++ twins render/shading.h airMass and airTableLookup
float airMass(float mu) { mu = clamp(mu, 0.0, 1.0); float k = uAirK.x; return sqrt(k * k * mu * mu + 2.0 * k + 1.0) - k * mu; }
vec3 airT(float m) {
    float u = clamp(log(1.0 + max(m, 0.0)) / uAirK.z * 63.0, 0.0, 63.0);
    int i = min(int(u), 46);
    return max(mix(uAirT[i], uAirT[i + 1], u - float(i)), vec3(0.0));
}
void main() {
    if (uMode == 2) {
        float th = length(vUV);
        if (th > 1.75) discard;
        vec2 d = th > 1e-6 ? vUV / th : vec2(0.0);
        vec3 v = vec3(sin(th) * d.x, -sin(th) * d.y, -cos(th));   // view frame: right, up, depth (the viewer looks towards -depth)
        vec3 g = uK * v;
        float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
        vec3 c = textureLod(uTex, vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI), uLod).rgb;   // 0.102.0 (Bug #18): Map::Sky is sRGB, returns linear light
        float fade = 1.0 - smoothstep(1.55, 1.75, th);
        fragColor = outColour(c, vColor.a * fade);
        return;
    }
    if (uMode == 3) {                                // 0.75.0: the sky photo through the Orbit Lab's 3D pinhole camera: vUV = (x - ppx, y - ppy) / focal
        vec3 v = normalize(vec3(vUV.x, -vUV.y, -1.0));   // view frame: right, up, depth (the viewer looks towards -depth)
        vec3 g = uK * v;
        float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
        vec3 c = textureLod(uTex, vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI), uLod).rgb;   // 0.102.0 (Bug #18): Map::Sky is sRGB, returns linear light
        fragColor = outColour(c, vColor.a);
        return;
    }
    // 0.27: the body is an ellipsoid with radii 1, uShape.x, uShape.y along its meridian, east and pole axes (a ball: 1, 1).
    // The pixel's line of sight, P0 + t D in the body frame, meets it where Q(t) = A t^2 + 2 B t + C = 0; the nearest point to you is the
    // larger root. d = sqrt(1 + min Q) is 1 on the outline and, for a ball, the distance from the middle. C++ twin: render/ellipsoid.h.
    // 0.99.3: in 3D the line of sight is the pinhole's (uPersp): from P1 on the plane through the middle across the camera's axis, along Ds towards the
    // camera, so the outline, cos e = n . vh and the visible cap are the camera's own (until 0.99.2 every pixel looked along -z, orthographic).
    vec3 S = vec3(1.0, 1.0 / (uShape.x * uShape.x), 1.0 / (uShape.y * uShape.y));
    vec3 P1 = uPersp.w * vec3(vUV.x, -vUV.y, 0.0), Ds = vec3(-(uPersp.x + uPersp.z * vUV.x), -(uPersp.y - uPersp.z * vUV.y), 1.0);
    vec3 vh = normalize(Ds);                                      // from the point to the viewer, screen frame
    vec3 P0 = uK * P1, D = uK * Ds;
    float qa = dot(D * S, D), qb = dot(P0 * S, D), qc = dot(P0 * S, P0) - 1.0;
    float d = sqrt(max(0.0, 1.0 + qc - qb * qb / qa));
    float aa = max(fwidth(d), 1e-4);
    float t = (-qb + sqrt(max(0.0, qb * qb - qa * qc))) / qa;
    vec3 b = P0 + t * D;                                          // the point on the body, in its own frame: meridian, east, pole
    float lat = atan(b.z, length(b.xy));                          // planetocentric latitude (the maps' own: assets/maps/README.md)
    float lon = atan(b.y, b.x);
    // 0.50.3 (outside review): the mip level from this pixel's own footprint on the map, not one level for the whole disc (that was right only at the middle of the equator:
    // too sharp towards the poles, where a map row is 1/cos(lat) longer than its circle, and towards the limb). The derivatives are taken here, before any discard
    // (they need the 2x2 block), and the longitude's jump of a whole turn at the map's seam is taken out. uLod stays the floor (no sharper than before).
    // 0.102.0: cap lodHere at latLod + 1.0 so the diverging dFdx(lon) right at the pole does not pull in mip 10 (hemisphere bleed).
    vec2 uv = vec2((lon - uLon0) / (2.0 * PI) + 0.5, 0.5 - lat / PI);
    float pw = max(length(dFdx(b)), length(dFdy(b)));             // 0.85.0: the pixel's size on the unit ball (radians), for the spots' outlines
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    ux.x -= floor(ux.x + 0.5); uy.x -= floor(uy.x + 0.5);
    vec2 tsz = vec2(textureSize(uTex, 0));
    float latLod = max(uLod, log2(max(pw / PI * tsz.y, 1e-6)));
    float lodHere = min(max(uLod, log2(max(max(length(ux * tsz), length(uy * tsz)), 1e-6))), latLod + 1.0);
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);
    if (edge <= 0.0) discard;
    vec3 n = normalize(transpose(uK) * (b * S));                  // its surface normal on the screen: right, up, towards you
    if (uMode == 4) {   // 0.85.0 (R2, R3): the Sun. Its edge by Neckel & Labs 1994 per channel (render/sun_limb.h), mu = cos of the angle from the line of sight
        // 0.94.0: the surface (render/sun_surface.h, orbit/sun_photo.h): the record's spots filled (umbra, penumbra), the granulation, NASA's photo
        float muS = clamp(dot(n, vh), 0.0, 1.0);
        vec3 c = uSunC * max(limbP(muS), vec3(0.0));
        vec3 f = vec3(1.0);
        float cover = 0.0;
        for (int i = 0; i < 64; i++) {
            if (i >= uSpotN) break;
            float ang = acos(clamp(dot(b, uSpot[i].xyz), -1.0, 1.0));
            float inW = 1.0 - smoothstep(uSpot[i].w - 0.5 * pw, uSpot[i].w + 0.5 * pw, ang);
            float inU = 1.0 - smoothstep(uSpotB[i].x - 0.5 * pw, uSpotB[i].x + 0.5 * pw, ang);
            f *= vec3(1.0) - vec3(inW * (1.0 - uSpotB[i].y)) - inU * (vec3(uSpotB[i].y) - uUmbra);
            cover = max(cover, inW);
        }
        float wP = 0.0, rel = 1.0;
        vec2 ppx = vec2(uPhotoGeo.x + dot(b, uPhotoW) * uPhotoGeo.z, uPhotoGeo.y - dot(b, uPhotoN) * uPhotoGeo.z);
        vec2 pts = vec2(textureSize(uTex, 0));
        float pg = texture(uTex, (ppx + vec2(0.5)) / pts).r;   // (sampled by every pixel: its derivatives choose the mip level)
        if (uPhoto == 1) {
            float muO = dot(b, uPhotoO);
            if (muO > 0.2) {
                wP = smoothstep(0.2, 0.3, muO);   // (orbit/sun_photo.h kPhotoMuNone, kPhotoMuFull)
                float fit = 0.0, m = 1.0;
                for (int q = 0; q < 6; q++) { fit += uPhotoFit[q] * m; m *= muO; }
                rel = pg / max(fit, 1.0 / 255.0);
            }
        }
        float g = 0.0, A = 0.0;
        if (uGran.w > 0.5) {
            A = smoothstep(1.5, 3.0, 1.0 / max(pw * uGran.z, 1e-6));   // 1 at 3 pixels a cell and more, 0 at 1.5 and less
            if (A > 0.0 && wP < 1.0 && cover < 1.0) {
                vec3 q = b * uGran.x;
                uint k = uint(uGranK);
                float a = 1.5707963 * uGran.y;
                float ca = cos(a), sa = sin(a);   // 0.128.0: a pattern whose weight is exactly 0 is not computed (at f = 0 the second one)
                g = (ca != 0.0 ? ca * (granCell(q, k) - 0.59977) / 0.39023 : 0.0) + (sa != 0.0 ? sa * (granCell(q, k + 1u) - 0.59977) / 0.39023 : 0.0);
            }
        }
        // 0.119.0: the contrast at this mu, linear between the 19 nodes and held outside (render/sun_surface.h granContrastRgbAt)
        float xg = clamp((muS - 0.075) / 0.05, 0.0, 18.0);
        int ig = min(int(xg), 17);
        vec3 gC = xg >= 18.0 ? uGranC[18] : mix(uGranC[ig], uGranC[ig + 1], xg - float(ig));
        vec3 drawn = (vec3(1.0) + A * g * (1.0 - cover) * gC) * f;
        c *= mix(drawn, vec3(rel), wP);
        fragColor = outColour(c, vColor.a * edge);
        return;
    }
    vec3 c;
    if (uMode == 1) {   // 0.50: the planet maps are GL_SRGB8_ALPHA8 textures: the GPU returns linear light
        vec4 m = textureLod(uTex, uv, lodHere);
        c = m.rgb;   // 0.77.0: scaled to the body's measured geometric albedo, a pixel above 1 keeping its hue (render/shading.h albedoScaled). 0.99.3: done to the map's
                     // texels before its mip levels are made (render/planet_maps.h albedoPrescale), so a coarse level is the mean of the clipped texels
        if (uClouds == 1) c = c * (1.0 - m.a) + vec3(m.a);   // 0.77.0: Earth's clouds, white over the ground in linear light (render/shading.h cloudsOver)
    } else {
        c = srgbDecode(vColor.rgb);
    }
    vec3 L = normalize(vec3(vParam.y, -vParam.z, vParam.w));   // 0.46.7: the real 3D direction of the Sun (was the screen direction plus a fixed 0.35 towards you)
    float lit = max(dot(n, L), 0.0);
    if (uLunar == 1) {   // 0.50: McEwen's lunar function (arXiv:2504.08252 Eq. 23); cos e = n . vh and the phase angle is the angle between L and vh (0.99.3: per pixel)
        // 0.106.1: cos e taken as 0 on the anti-aliased edge past the outline (the limb's own value; until 0.106.0 the light dropped to 0 there: a dark hairline)
        float ci = dot(n, L), ce = max(dot(n, vh), 0.0), phi = degrees(acos(clamp(dot(L, vh), -1.0, 1.0)));
        float g = exp(-phi / 60.0);
        lit = ci > 0.0 ? (1.0 - g) * ci + g * 2.0 * ci / (ci + ce) : 0.0;
    }
    if (uSurge.x > 0.0) lit *= 1.0 + uSurge.x * exp(-2.0 * atan(length(L - vh), length(L + vh)) * uSurge.y);   // 0.120.0: the pixel's phase angle (Deau et al. 2009)
    if (uGiant == 1) c *= uGiantP;   // 0.96.0: Jupiter, I/F = mu0 P_c(alpha) (Dyudina et al. 2016 Eq. 1; P_c from Mayorga et al. 2016): render/giant_photometry.h giantLit
    if (uGiant == 2) {               // 0.96.0: Saturn, the Barkstrom law (Dyudina et al. 2016 Eq. 4, Table 3 red), times (2/3) / Ag(0): giantLit
        float mu0 = dot(n, L), mu = dot(n, vh);
        lit = (mu0 > 0.0 && mu > 0.0) ? uGiantP.z * uGiantP.x * pow(mu0, uGiantP.y) * pow(mu, uGiantP.y - 1.0) / pow(mu + mu0, uGiantP.y) : 0.0;
    }
    if (uGiant == 3) {               // 0.112.0: Uranus and Neptune, mu0^k mu^(k-1) per channel with mu no smaller than a pixel's width inside the outline: giantLit, minnaertMuFloor
        float mu0 = dot(n, L), mu = max(dot(n, vh), sqrt(clamp(aa, 0.0, 1.0) * (2.0 - clamp(aa, 0.0, 1.0))));
        c *= mu0 > 0.0 ? pow(vec3(mu0), uGiantP) * pow(vec3(mu), uGiantP - vec3(1.0)) : vec3(0.0);
        lit = mu0 > 0.0 ? 1.0 : 0.0;
    }
    if (uRingN > 0 && lit > 0.0) {   // the rings' shadow: the ray to the Sun crosses the ring plane (the equator, b.z = 0) through a band of optical depth tau
        vec3 Lp = uK * L;
        if (abs(Lp.z) > 1e-4) {
            float t = -b.z / Lp.z;
            if (t > 0.0) {
                float rho = length(b.xy + t * Lp.xy), tau = 0.0;
                if (uRingProfOn == 1) {
                    float u = (rho - uRingRange.x) * uRingRange.y;
                    if (u >= 0.0 && u < uRingRange.z) {
                        int idx = min(int(u), 1023);
                        tau = uRingProf[idx >> 2][idx & 3];
                    }
                } else {
                    for (int i = 0; i < 32; i++) if (i < uRingN && rho >= uRingB[i].x && rho < uRingB[i].y) tau += uRingB[i].z;
                }
                lit *= exp(-tau / abs(Lp.z));       // the slanted path through the ring: tau / mu0
            }
        }
    }
    vec3 sunF = vec3(1.0);   // 0.51.2: the share of the Sun's light seen from this point (eclipses; 0.85.0: per channel, the measured edge); the air above the point is taken to be in the same shadow
    if (uOccN > 0 && dot(n, L) > 0.0) {
        vec3 sp = P1 + t * Ds;                                  // the point in the screen frame (uK * sp = b), units of the body's radius
        for (int i = 0; i < 4; i++) if (i < uOccN) sunF *= sunlightPast(sp, uOcc[i], L);
    }
    if (uAir == 1) {   // 0.51.2: Earth's air, render/shading.h earthAirLightT (the ring shadow's factor and the eclipse's dim both the surface's light and the air's)
        float mu0 = dot(n, L), mu = max(dot(n, vh), 0.0);   // (0.106.1: mu taken as 0 past the outline, as the Moon's cos e)
        float k = uAirK.x, X = airMass(mu), cs = -dot(L, vh);
        vec3 airL = mu0 > 0.0 ? c * mu0 * airT(airMass(mu0) + X) : vec3(0.0);
        // 0.120.0: the column's lit part (above the Earth's shadow, xs; render/shading.h airShadowHeight) in 24 steps (x = 1 - (1 - xs) v^3, v even), the Sun's chord through the shell to each height
        // (airSunChord) plus the view's X (1 - x); on each step int tau exp(-tau m) dx = (T(m1) - T(m0)) dx / (m0 - m1): light continues past the terminator (twilight)
        float xs = mu0 >= 0.0 ? 0.0 : k * (inversesqrt(max(1.0 - mu0 * mu0, 1e-30)) - 1.0);
        if (xs < 1.0) {
            vec3 s = vec3(0.0);
            float x0 = xs, rho = k + xs;
            float m0 = sqrt(max(0.0, rho * rho * mu0 * mu0 + (1.0 - xs) * (2.0 * k + 1.0 + xs))) - rho * mu0 + X * (1.0 - xs);
            vec3 T0 = airT(m0);
            for (int i = 1; i <= 24; i++) {
                float v = 1.0 - float(i) / 24.0, w = (1.0 - xs) * v * v * v, x1 = 1.0 - w;   // (w = 1 - x1, kept apart: no cancellation near the top)
                rho = k + x1;
                float m1 = sqrt(max(0.0, rho * rho * mu0 * mu0 + w * (2.0 * k + 1.0 + x1))) - rho * mu0 + X * w;
                vec3 T1 = airT(m1);
                s += m0 - m1 > 1e-6 ? (T1 - T0) * ((x1 - x0) / (m0 - m1)) : (x1 - x0) * (airT(m1 - 1e-3) - airT(m1 + 1e-3)) / 2e-3;
                x0 = x1; m0 = m1; T0 = T1;
            }
            airL += 0.75 * (1.0 + cs * cs) / 4.0 * X * s;
        }
        float ringF = mu0 > 0.0 ? lit / mu0 : 1.0;   // (0.120.0: past the terminator the ring factor is 1: Earth has no rings)
        fragColor = outColour(srgbDecode(uSpace) + airL * ringF * sunF * uLightK, vColor.a * edge);
        return;
    }
    fragColor = outColour(srgbDecode(uSpace) + c * lit * sunF * uLightK, vColor.a * edge);   // 0.85.0: times the sunlight factor; 0.50: Lambert in linear light, then encoded; no ambient floor, no highlight (render/shading.h)
}
)";

// 0.87.0 (blackhole/disc.h, THE DISC'S REAL LIGHT; native/PLAN_REVIEW.md R9-R11): the disc's light rules shared by kLensFS, kKerrFS and kKerrSkyFS (placed in
// each by the build's part lists: CMakeLists.txt, tests/check_shaders.py ASSEMBLED, render/kerr_sky.cpp). uDL: x the colour correction's lowest temperature
// (R9, disc.h colourCorrection: Done et al. 2012 (1), (2) at the gas's own effective temperature): 3e4 K, or 1e30 for off; y unused; z the gas's own
// temperature over uDT.x F^(1/4) (kLensFS: 1 / the camera's own shift that lab.cpp folds into uDT.x; else 1). uLimb: R10 (below; off: every node 1).
// Written for size: "off" is data, not a branch (kKerrSkyFS had a size cap until 0.99.7, tests/check_shaders.py).
// The returning light (R11) is in the flux the shaders already read (kKerrFS, kKerrSkyFS: uDF; kLensFS: uRet).
static const char* const kDiscLightPart = R"(
uniform vec4 uDL;
uniform sampler2D uDC;                                // 0.99.0: the black bodies' table (disc.h cardColourTable: (R, G, B) / Y, ln Y per node), read at node c by bbAt
vec3 bbAt(float c) { int k = int(c); vec4 a = texelFetch(uDC, ivec2(k, 0), 0), b = texelFetch(uDC, ivec2(k + 1, 0), 0); float f = c - float(k); return mix(a.rgb, b.rgb, f) * exp(mix(a.a, b.a, f)); }
float fcolOf(float T) {                                // disc.h colourCorrection: 1 up to 3e4 K, Equation (2) to 1e5 K, Equation (1) above (k_B in keV/K)
    if (!(T > uDL.x)) return 1.0;                        // (uDL.x: 3e4 K, or 1e30 for off)
    bool lo = T < 1.0e5;                                 // (one pow: Equation (2) or (1); 72 keV / k_B = 72 / 8.617333262e-8 K)
    return pow(lo ? T / 3.0e4 : (72.0 / 8.617333262e-8) / T, lo ? 0.82 : 1.0 / 9.0);
}
// disc.h limbDarkening (Chandrasekhar 1946 Table 2 through the 4-point cubic, over N) at mu = k / 40, k = 0 .. 40, made by the CPU (disc.h limbFine; node k at
// uLimb[k / 4][k % 4]), linear between them (within 7.3e-5 of the cubic, measured: tests/test_blackhole.cpp testLimb087). A uniform, not the table and its cubic here: kKerrSkyFS's size limit.
uniform vec4 uLimb[11];
float limbOf(float mu) {                              // (off: every node 1)
    float q = clamp(mu, 0.0, 1.0) * 40.0;
    int i = min(int(q), 39), j = i + 1;
    return mix(uLimb[i >> 2][i & 3], uLimb[j >> 2][j & 3], q - float(i));
}
// 0.101.1, the Equations paper skin (uSky 2; blackhole/equations_paper.h, Option B: DECISIONS.md 1 Dec 2026), shared by the three shaders, read only when uSky
// is 2. Its atlas tx (kEqPaperSlot): r the disc's ink at (phi / 2 pi, ln r / 6), g the horizon's white ink at (phi_H / 2 pi, theta_H / pi), b the paper's grain
// per screen pixel. uPapA: (Omega_H T mod 2 pi, a, the shadow sphere's radius (px), the disc's signed spin aDisc (0.110.0)); uPapB: (its centre from uCentre (px), 0, 0); uPapM: the view's
// (right, up, towards the camera) on the hole's frame; uPapR: ring i's Omega_i T mod 2 pi. The CPU twins: equations_paper.cpp (paperAt, paperHorizonUV,
// paperDiscUV, paperFinal).
uniform vec4 uPapA;
uniform vec4 uPapB;
uniform mat3 uPapM;
uniform vec4 uPapR[4];
vec3 papPaper(sampler2D tx) {                         // #F5F0E6 decoded, times the grain's 0.985 .. 1.015
    ivec2 n = textureSize(tx, 0), p = ivec2(gl_FragCoord.xy);
    return vec3(0.913099, 0.871367, 0.791298) * (0.985 + 0.03 * texelFetch(tx, ivec2(p.x % n.x, p.y % n.y), 0).b);
}
float papHorizon(sampler2D tx, vec2 o) {              // (every pixel of the 2 x 2 block: its derivatives)
    vec2 q = (o - uPapB.xy) / max(uPapA.z, 1.0);
    float q2 = dot(q, q);
    vec3 n = q2 < 1.0 ? vec3(q, sqrt(1.0 - q2)) : vec3(q * inversesqrt(max(q2, 1e-30)), 0.0);
    vec3 w = uPapM * n;
    vec2 uv = vec2((uPapA.x - atan(w.y, w.x)) * 0.15915494, acos(clamp(-w.z, -1.0, 1.0)) * 0.31830989);   // (seen from outside: u against phi; v from the bottom)
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    dx.x -= floor(dx.x + 0.5); dy.x -= floor(dy.x + 0.5);
    return textureGrad(tx, uv, dx, dy).g * (q2 < 1.0 ? clamp(3.0 * n.z - 0.3, 0.0, 1.0) : 0.0);   // (equations_paper.cpp paperHorizonFade)
}
float papDisc(sampler2D tx, float r, float ph, float t, vec2 gph, vec2 glr) {   // gph, glr: ph's (wrapped) and ln r's pixel steps
    float lr = log(r);
    int i = clamp(int(floor(lr / 0.4)), 0, 14);
    float ri = exp((float(i) + 0.5) * 0.4);
    // 0.101.2: u against phi and v = 1 - ln r / 6 so front-of-disc equations read left-to-right & right-side-up (un-mirrored everywhere) while orbiting prograde
    // 0.110.0: the ring's Omega is the gas's signed one (equations_paper.cpp paperRingOmega): against the spin when the gas goes against it
    vec2 uv = vec2((uPapR[i >> 2][i & 3] - ph - max(t, 0.0) * (uPapA.w < 0.0 ? -1.0 : 1.0) / (ri * sqrt(ri) + uPapA.w)) * 0.15915494, 1.0 - lr / 6.0);
    glr = clamp(glr, vec2(-0.5), vec2(0.5));
    vec2 gx = vec2(-gph.x * 0.15915494, -glr.x / 6.0), gy = vec2(-gph.y * 0.15915494, -glr.y / 6.0);
    float rho = max(length(gx * vec2(4096.0, 2048.0)), length(gy * vec2(4096.0, 2048.0)));   // (equations_paper.cpp paperInkFade: too small to read fades out)
    float fade = rho > 0.0 ? clamp(0.5 * (5.0 - log2(rho)), 0.0, 1.0) : 1.0;
    return textureGrad(tx, uv, gx, gy).r * fade;
}
vec3 papFinal(vec3 paper, float xpx, float hInk, float a, float dInk, vec3 acc) {   // a: the disc's cover; dInk: its ink; acc: its light on the screen
    float sc = 1.0 - clamp(xpx - 1.0, 0.0, 1.0), wc = clamp(-xpx - 2.0, 0.0, 1.0);
    vec3 behind = mix(paper, vec3(0.80, 0.78, 0.74) * (hInk * wc), sc);
    float y = clamp(dot(acc, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
    float sy = y <= 0.0031308 ? 12.92 * y : 1.055 * pow(y, 1.0 / 2.4) - 0.055;
    float s1 = 1.0 - sy, s2 = s1 * s1;
    float strength = 1.0 - 0.72 * s2 * s2;               // 0.101.2: solid deep black fountain-pen ink on bright/mid disc, fading smoothly only on dim outer gas
    float k = clamp(dInk * (0.85 + 0.55 * sy), 0.0, 1.0) * strength;
    return mix(behind, mix(paper * (1.0 - 0.08 * sy), vec3(0.004, 0.0038, 0.0035), k), clamp(a, 0.0, 1.0));
}
)";

// 0.55.0, the Black Hole Lab: our sky seen past a non-spinning black hole at the middle (uCentre, window pixels, y up) of the picture, uKpx pixels per radian, by the
// night sky's projection (the angle from the middle is the distance from it). Each pixel's ray: the angle from the shadow's edge, x = th - alpha_sh, is formed
// without cancelling, x_px = (r^2 - e^2) / (r + e) with r^2 exact (half-integer offsets from an integer centre) and e^2 given as two floats (uEdge = e, e^2 hi, lo);
// the bending dphi(x) from the CPU's double-precision table at s = ln x (uTable, uN values; t = (ln x_px - uT.x) / uT.y): the same 4-point cubic as its C++ twin
// blackhole/schwarzschild.cpp LensTable::lookupX. The far-sky direction cos(dphi) e_r + sin(dphi) t (bentDirection) through uK into galactic coordinates and the
// Gaia map (render/planet_maps.cpp skyUV), filtered by the map's stretch between neighbouring pixels (textureGrad). The shadow's edge is anti-aliased by the
// pixel's covered part (x_px + 1/2). uBend 0: the plain sky by kPlanetFS mode 2's own rule (its fixed mip level uLod), for comparison.
// uDebug 1 (tests): the far direction (view frame) and x_px as floats instead of a colour.
// 0.55.1: the gas disc (uDisc 1; blackhole/disc.h). For each pixel and each of the first four crossings of the disc's plane (phi_k = phi_0 + k pi, phi_0 from the
// disc's axis uDA on the view frame: cos(phi) A + sin(phi) B = 0), u = 1/r from the CPU's table uDU by the same 4-point cubic in s = ln|x| + |x|/xc and in
// the column phi / Phi (DiscTable::lookup), Phi from uDP; the ray must not have ended (phi <= Phi). The shift g = (1 - 3/r)^(1/2) / (1 - r^(-3/2) b Lz/b)
// (Luminet 1979 (16), (19)), the temperature T = uDT.x F(r)^(1/4) with F Page & Thorne's a = 0 flux in Luminet's (15) form with 3^(1/2)/2 (disc.h), the colour of
// a black body at g T from uDC (0.99.0: its channels over Y and ln Y, even in log10 T; kDiscLightPart bbAt), over the screen's white (uDT.y = 1/white), scaled down whole if a
// channel is over 1, laid over the sky in linear light and encoded (IEC 61966-2-1) at the end. Opaque: the crossings are laid front to back, each covering the part of the pixel whose radius range (r +- fwidth/2) overlaps the disc's
// [rIn, rOut] (the anti-aliasing of the edges and of the thin rings); what is left shows the sky or the shadow behind. uSky 0: black behind.
// uDebug 2 (tests): the first crossing whose pixel centre lies on the disc: (order, r, g, x_px); order -1 for none.
// 0.99.7 (blackhole/disc.h THE SURFACE'S ROOT; disc.cpp SurfModel::u, surfaceF, surfaceRoot): shared by kLensFS, kKerrFS and kKerrSkyFS (placed after
// their head part; hgtAt is each one's own). The model of u = 1/r on delta in [p0, pE]: mA = (p0, u0, d0, pE), mB = (uE, dE, e1, p1); the cubic through
// u and du/ddelta at both ends (herm), or the line r = 1/u0 - (d0/u0^2) delta; plus the correction e1 through an exact point p1. f = |z| - H(R), H = h on
// [ro.x, ro.y] and 0 off it. sfRoot: the first root from the far end hi within [lo, hi] in n even steps (at most 8: kSurfMarch) with the two probes just
// inside the rim's wall (kSurfWall 0.98), 6 halvings (kSurfBisect) and a secant step.
static const char* const kSurfRootPart = R"(
float hgtAt(float r);
float hgtSlope(float r);
// 0.110.0 (disc.h THE EMISSION ANGLE ON THE TILTED SURFACE, surfaceEmissionCos): mu on the surface |z| = h(R) for the gas's shift g, the hole's spin a, the
// ray's lambda and eta, the hit's r and m = |cos theta|, the signs sR, sM of dr and d|cos theta| towards the camera and hp = dh/dR there
float surfCos(float g, float a, float lam, float eta, float r, float m, float sR, float sM, float hp) {
    float c2 = max(1.0 - m * m, 0.0), sn = sqrt(c2), Fm = r + (sn > 0.0 ? hp * r * m / sn : 0.0);
    float k = Fm > 0.0 ? (m - hp * sn) / Fm : 0.0;
    float D = r * r - 2.0 * r + a * a, S = r * r + a * a * m * m, P = r * r + a * a - a * lam;
    float Rr = max(P * P - D * (eta + (lam - a) * (lam - a)), 0.0), M = max(eta * c2 + a * a * m * m * c2 - lam * lam * m * m, 0.0);
    float mu = g * (k * sR * sqrt(Rr) + sM * sqrt(M)) / (sqrt(S) * sqrt(max(D * k * k + c2, 1e-30)));
    return (isnan(mu) || isinf(mu)) ? 0.0 : clamp(mu, 0.0, 1.0);
}
uniform float uHgtC;                                  // 0.99.7: the bound on |cos theta| inside the slab (disc.h HeightTable::cosMax)
// 0.99.7: the pixel's width in r for the disc's coverage (r +- w/2 on [rIn, rOut]): |dr/dx| + |dr/dy| over the 2 x 2 block, a neighbour more than a quarter
// of r away (a miss at 1e9, a fold, the thick disc's silhouette) left out. fwidth took it in: one neighbour's miss made w huge and the coverage of a pixel
// well inside the disc about 0 (0.99.6's black slits across the edge-on band). Called by every pixel (uniform control flow)
vec4 covW(vec4 r) {
    vec4 dx = abs(dFdx(r)), dy = abs(dFdy(r)), j = 0.25 * abs(r);
    return mix(vec4(0.0), dx, lessThanEqual(dx, j)) + mix(vec4(0.0), dy, lessThanEqual(dy, j));
}
float sfU(vec4 mA, vec4 mB, bool herm, float dl) {
    float v = 0.0;
    if (herm) {
        float L = mA.w - mA.x, t = L > 0.0 ? (dl - mA.x) / L : 0.0, t2 = t * t, t3 = t2 * t;
        v = (2.0 * t3 - 3.0 * t2 + 1.0) * mA.y + (t3 - 2.0 * t2 + t) * L * mA.z + (3.0 * t2 - 2.0 * t3) * mB.x + (t3 - t2) * L * mB.y;
        float q = (mB.w - mA.x) * (mA.w - mB.w);
        if (mB.z != 0.0 && q > 0.0) v += mB.z * (dl - mA.x) * (mA.w - dl) / q;
    } else {
        float r = 1.0 / mA.y - mA.z / (mA.y * mA.y) * dl;
        v = r > 0.0 ? 1.0 / r : 0.0;
        if (mB.z != 0.0 && mB.w > 0.0) v += mB.z * dl / mB.w;
    }
    return v;
}
float sfF(vec4 mA, vec4 mB, bool herm, float dl, float C, vec2 ro) {
    float u = sfU(mA, mB, herm, dl);
    if (!(u > 0.0)) return 1e30;
    float s = C * sin(dl), r = 1.0 / u, R = r * sqrt(max(1.0 - s * s, 0.0));
    return r * s - ((R >= ro.x && R <= ro.y) ? hgtAt(R) : 0.0);
}
bool sfPiece(vec4 mA, vec4 mB, bool herm, float lo, float hi, int n, vec2 pw, float C, vec2 ro, out float dl) {
    dl = lo;
    float a = hi, fa = sfF(mA, mB, herm, a, C, ro);
    for (int j = 1; j <= 8; j++) {
        if (j > n) break;
        float b = hi - (hi - lo) * float(j) / float(n), fb = 1.0;
        for (int q = 0; q < 2; q++)
            if (fb >= 0.0 && pw[q] > b && pw[q] < a) { float fp = sfF(mA, mB, herm, pw[q], C, ro); if (fp < 0.0) { b = pw[q]; fb = fp; } else { a = pw[q]; fa = fp; } }
        if (fb >= 0.0) fb = sfF(mA, mB, herm, b, C, ro);
        if (fb < 0.0) {
            float x = b, fx = fb;
            for (int it = 0; it < 6; it++) { float m = 0.5 * (x + a), fm = sfF(mA, mB, herm, m, C, ro); if (fm < 0.0) { x = m; fx = fm; } else { a = m; fa = fm; } }
            float ua = sfU(mA, mB, herm, a), sa = C * sin(a), Ra = ua > 0.0 ? sqrt(max(1.0 - sa * sa, 0.0)) / ua : 0.0;
            dl = (fa < 1e29 && fa - fx > 0.0 && Ra >= ro.x && Ra <= ro.y) ? x + (a - x) * min((-fx) / (fa - fx), 1.0) : x;   // (0.106.2: inside [x, a], disc.cpp rootPiece)
            return true;
        }
        a = b; fa = fb;
    }
    return false;
}
// the first root from the far end hi within [lo, hi]: only the parts the slab can be reached from (C sin(delta) <= uHgtC: delta <= a or >= pi - a), the far one first
bool sfRoot(vec4 mA, vec4 mB, bool herm, float lo, float hi, int n, float C, vec2 ro, out float dl) {
    dl = lo;
    vec2 pw = vec2(-1.0);
    float uw = 1.0 / (0.98 * ro.y);
    if (herm && mB.x < uw && mB.y < 0.0) pw.x = mA.w - (uw - mB.x) / -mB.y;
    if (mA.y < uw && mA.z > 0.0) pw.y = mA.x + (uw - mA.y) / mA.z;
    float a = C > uHgtC ? asin(uHgtC / C) : 3.14159265;
    if (a >= 1.5707963) return sfPiece(mA, mB, herm, lo, hi, n, pw, C, ro, dl);
    float fl = max(lo, 3.14159265 - a), nh = min(hi, a), Lf = max(hi - fl, 0.0), Ln = max(nh - lo, 0.0);   // (the steps shared by length, at least 2 each)
    bool both = Lf > 0.0 && Ln > 0.0;
    int nf = both ? max(2, int(floor(float(n) * Lf / (Lf + Ln) + 0.5))) : n, nn = both ? max(2, n - nf) : n;
    if (Lf > 0.0 && sfPiece(mA, mB, herm, fl, hi, nf, pw, C, ro, dl)) return true;
    return Ln > 0.0 && sfPiece(mA, mB, herm, lo, nh, nn, pw, C, ro, dl);
}
)";

// 0.72.0: kLensFS = kLensHeadPart + kGasPart + kLensMainPart (render/vk_blackhole.cpp; tests/check_shaders.py ASSEMBLED). The moving gas (uGas 1): each
// crossing's swept angle psi_k gives its place n = (sin psi dn, cos psi) on the view frame (towards the camera = z), its phi = atan(n.uGasE2, n.uGasE1)
// (uGasE1, uGasE2: the sky frame's x and y on the view frame: phi as the spinning hole's), and its light's travel time t from the processor's table uDTt
// (the same rows and columns as uDU, the same cubic; blackhole/disc.h DiscTable::tValues). uDebug 3 (tests): (phi, t, gasLight with no footprint) at the
// first crossing on the disc (t = -1: none).
static const char* const kLensHeadPart = R"(#version 400 core
in vec2 vUV;
uniform sampler2D uTex;
uniform sampler2D uTable;
uniform mat3 uK;
uniform vec2 uCentre;
uniform float uKpx;
uniform vec3 uEdge;
uniform vec2 uT;
uniform int uN;
uniform int uBend;
uniform int uDebug;
uniform float uBright;
uniform float uLod;
uniform int uSky;
uniform int uDisc;
uniform sampler2D uDU;
uniform sampler2D uDP;
uniform ivec3 uDN;
uniform vec4 uDS;
uniform vec3 uDA;
uniform vec4 uDR;
uniform vec4 uDT;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 discOut;                    // 0.55.4: the disc's own light (linear; uRaw 1: before its colour is scaled into the screen) and the sky
layout(location = 2) out vec4 skyOut;                     // behind it (linear, its covered part), for the eye's glare (unused otherwise)
uniform int uRaw;
uniform int uOut1;                                    // 0.110.3: 1 the float outputs (the exposure, the tests) go to discOut: main()
uniform int uExp;                                     // 0.56.0: the exposure's sample at (uSamp.x + i uSamp.y, uSamp.z - j uSamp.w): (the first disc image's
uniform vec4 uSamp;                                   // brightest channel, its Y) before the white; uWhiteMode 1: the white from uWhite (the card's own)
uniform sampler2D uWhite;
uniform int uWhiteMode;
float gInv = 1.0;
uniform int uTone;                                    // 0.70.0 (blackhole/tone.h): 1 the Real look's camera curve (Reinhard et al. 2002 eq. (4)) on luminance,
uniform float uEV;                                    // its chromaticity kept; 0 the screen's white (the start-up check's probes). uEV: stops from automatic; uKey: a of eq. (2); uLw: the
uniform float uKey;                                   // burn-out white in L (the processor's, or the last good: used where the card's exposure has no light)
uniform float uLw;
// the card's exposure texel e = (brightest channel, brightest Y, sum of ln(delta Ymax + Y), samples) into the light's scale inv (L = inv Y) and Lw
// 0.107.2 (3rd PhD audit C2): inv is the card's scale alone and gEvF the manual exposure's 2^stops, applied after it ((raw inv) gEvF, as tone.cpp's k
// is formed in double). a0 2^50 overflowed single precision on a faint disc (a0 = 0.18 / Lbar, Lbar below about 1e-23 at +50 stops): inf times the light
// gave NaN in toneRGB, a black disc.
float gEvF = 1.0;
void cardExposure(vec4 e, inout float inv, inout float lw) {
    if (uTone == 1) { if (e.a > 0.5 && e.g > 0.0) { float a0 = uKey / exp(e.b / e.a); inv = a0; gEvF = exp2(uEV); lw = a0 * e.g; } }   // (0.106.1: L_white at automatic, tone.h)
    else if (e.r > 0.0) { inv = 1.0 / e.r; gEvF = exp2(uEV); }
}
vec3 toneRGB(vec3 c, float lw) {                      // eq. (4) on Y, each channel scaled alike; past the gamut towards D65 white at that Y (0.99.0, tone.h toneScaled)
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (!(y > 0.0)) return vec3(0.0);
    if (isinf(y) || (lw > 0.0 && y >= lw)) return vec3(1.0);   // 0.107.2: at or past L_white the white, as tone.cpp (inf: was NaN, a black pixel)
    float d = lw > 0.0 ? y * (1.0 + y / (lw * lw)) / (1.0 + y) : y / (1.0 + y);
    vec3 o = c * (d / y);
    float m = max(o.r, max(o.g, o.b));
    return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;
}

const float PI = 3.14159265358979;
)";
static const char* const kLensMainPart = R"(
uniform int uGas;
uniform float uGasTau;
uniform vec3 uGasE1;
uniform vec3 uGasE2;
uniform sampler2D uDTt;
uniform int uGasFoot;                                 // 0.79.0: 0 (the tests' picture): the streaks read with no footprint
uniform sampler2D uHgt;                               // 0.79.0: the disc's thickness (blackhole/disc.h HeightTable): h (M) at ln r = uHgtR.x + i uHgtR.y, uHgtR.z values;
uniform vec4 uHgtR;                                   // uHgtR.w 1: the surface at |z| = h drawn (disc.h discRayTable's steps), 0: the plane
float tab(int i) { return texelFetch(uTable, ivec2(clamp(i, 0, uN - 1), 0), 0).r; }
float bendAt(float xpx) {
    float t = (log(xpx) - uT.x) / uT.y;
    if (t <= 0.0) { float v0 = tab(0); return v0 + t * (tab(1) - v0); }
    int i = clamp(int(t), 1, uN - 3);
    float u = t - float(i);
    return tab(i - 1) * (-u * (u - 1.0) * (u - 2.0) / 6.0) + tab(i) * ((u + 1.0) * (u - 1.0) * (u - 2.0) / 2.0)
         + tab(i + 1) * (-(u + 1.0) * u * (u - 2.0) / 2.0) + tab(i + 2) * ((u + 1.0) * u * (u - 1.0) / 6.0);
}
vec2 mapUV(vec3 v) {
    vec3 g = uK * v;
    float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
    return vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI);
}
vec4 cubicW(float u) { return vec4(-u * (u - 1.0) * (u - 2.0) / 6.0, (u + 1.0) * (u - 1.0) * (u - 2.0) / 2.0, -(u + 1.0) * u * (u - 2.0) / 2.0, (u + 1.0) * u * (u - 1.0) / 6.0); }
int stencil(float q, int n, out vec4 w) { q = clamp(q, 0.0, float(n - 1)); int i = clamp(int(q), 1, n - 3); w = cubicW(q - float(i)); return i - 1; }
vec4 cubicD(float u) { return vec4(-(3.0 * u * u - 6.0 * u + 2.0) / 6.0, (3.0 * u * u - 4.0 * u - 1.0) / 2.0, -(3.0 * u * u - 2.0 * u - 2.0) / 2.0, (3.0 * u * u - 1.0) / 6.0); }
float dU(int row, int j) { return texelFetch(uDU, ivec2(j, row), 0).r; }
vec4 dT4(int row, int j) { return vec4(texelFetch(uDTt, ivec2(j, row), 0).r, texelFetch(uDTt, ivec2(j + 1, row), 0).r, texelFetch(uDTt, ivec2(j + 2, row), 0).r, texelFetch(uDTt, ivec2(j + 3, row), 0).r); }
float dP(int k) { return texelFetch(uDP, ivec2(k, 0), 0).r; }
vec3 encS(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }   // IEC 61966-2-1
vec3 decS(vec3 e) { return mix(e / 12.92, pow((e + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), e)); }
// 0.79.0: u at swept angle phi on the pixel's four rows (row0, weights wr) whose ray ends at P (DiscTable::lookup); its slope du/dphi (lookupD); the travel time
float uLook(int row0, vec4 wr, float phi, float P) {
    vec4 wc;
    int j0 = stencil(phi / P * float(uDN.y - 1), uDN.y, wc);
    float u = 0.0;
    for (int a = 0; a < 4; a++) u += wr[a] * dot(wc, vec4(dU(row0 + a, j0), dU(row0 + a, j0 + 1), dU(row0 + a, j0 + 2), dU(row0 + a, j0 + 3)));
    return u;
}
float uLookD(int row0, vec4 wr, float phi, float P, out float du) {
    float q = clamp(phi / P * float(uDN.y - 1), 0.0, float(uDN.y - 1));
    vec4 wc;
    int j0 = stencil(q, uDN.y, wc);
    vec4 dc = cubicD(q - float(j0 + 1));
    float u = 0.0, d = 0.0;
    for (int a = 0; a < 4; a++) {
        vec4 v = vec4(dU(row0 + a, j0), dU(row0 + a, j0 + 1), dU(row0 + a, j0 + 2), dU(row0 + a, j0 + 3));
        u += wr[a] * dot(wc, v); d += wr[a] * dot(dc, v);
    }
    du = d * float(uDN.y - 1) / P;
    return u;
}
float tLook(int row0, vec4 wr, float phi, float P) {
    vec4 wc;
    int j0 = stencil(phi / P * float(uDN.y - 1), uDN.y, wc);
    float t = 0.0;
    for (int a = 0; a < 4; a++) t += wr[a] * dot(wc, dT4(row0 + a, j0));
    return t;
}
float hgtAt(float r) {                                // disc.h HeightTable::at
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    if (q <= 0.0) return 0.0;
    int n = int(uHgtR.z);
    if (q >= float(n - 1)) return texelFetch(uHgt, ivec2(n - 1, 0), 0).r;
    int i = int(q);
    float a = texelFetch(uHgt, ivec2(i, 0), 0).r, b = texelFetch(uHgt, ivec2(i + 1, 0), 0).r;
    return a + (q - float(i)) * (b - a);
}
float hgtSlope(float r) {                             // 0.110.0: disc.h HeightTable::slope, dh/dR of hgtAt (0 off the table)
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    int n = int(uHgtR.z);
    if (q <= 0.0 || q >= float(n - 1)) return 0.0;
    int i = int(q);
    return (texelFetch(uHgt, ivec2(i + 1, 0), 0).r - texelFetch(uHgt, ivec2(i, 0), 0).r) / (uHgtR.y * r);
}
// 0.99.7 (disc.cpp discRayTable's surf, disc.h THE SURFACE'S ROOT): the surface's first root for the crossing at swept angle pk (delta = pk - psi), between
// the near end pN (0: the crossing, u and du/ddelta there; or the ray's end: THE LAST STRETCH) and the far end (k 0: the camera; else the crossing
// before): u of the hit's R and its psi (unchanged where there is none)
bool lensSurf(int row0, vec4 wr, float P, int k, float pk, float pN, float uN, float dN, float Cn, inout float u, inout float psi, inout vec3 sm) {
    float dE = 0.0, pE = k == 0 ? pk : PI, d1 = 0.0, d2 = 0.0;
    if (!(pE > pN)) return false;
    float uE = uLookD(row0, wr, pk - pE, P, dE);
    if (!(uE > 0.0)) return false;
    vec4 mA = vec4(pN, uN, dN, pE), mB = vec4(uE, -dE, 0.0, 0.0);
    if (!sfRoot(mA, mB, true, pN, pE, 8, Cn, uDR.zw, d1)) return false;
    float u1 = uLook(row0, wr, pk - d1, P);
    if (!(u1 > 0.0)) return false;
    mB.zw = vec2(u1 - sfU(mA, mB, true, d1), d1);   // (the model through the exact point, the root within a step of it)
    float w = (pE - pN) / 8.0;
    if (!sfRoot(mA, mB, true, max(d1 - w, pN), min(d1 + w, pE), 2, Cn, uDR.zw, d2) || abs(d2 - d1) <= 2e-4) d2 = d1;   // (kSurfKeep)
    float u2 = d2 == d1 ? u1 : uLook(row0, wr, pk - d2, P);
    if (!(u2 > 0.0)) return false;
    float sl = Cn * sin(d2);
    float R = sqrt(max(1.0 - sl * sl, 1e-30)) / u2;           // 0.106.1: kept only on the slab, as kerr_closed.cpp's surface hits (disc.cpp discRayTable)
    if (!(R >= uDR.z * 0.999 && R <= uDR.w * 1.001 && abs(sl / u2) <= hgtAt(clamp(R, uDR.z, uDR.w)) * 1.005)) return false;
    u = 1.0 / R; psi = pk - d2;
    float dh = 0.0;                                      // 0.110.0 (disc.cpp discRayTable): m = |cos theta| and the signs of dr and d|cos theta| towards the camera
    uLookD(row0, wr, psi, P, dh);
    sm = vec3(sl, dh < 0.0 ? -1.0 : 1.0, cos(d2) < 0.0 ? -1.0 : 1.0);
    return true;
}
uniform float uAll;                                   // 0.58.0: 0 the eye's light; > 0 All light, 1 / T_sun (blackhole/disc.h allLightLinear)
vec3 allLight(vec3 c, float s, float T) {             // the eye's colour c (times s) of a black body at T scaled so its luminance is (T / T_sun)^4 (times s);
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722)), q = T * uAll;   // called only when uAll > 0 (the eye's picture keeps 0.57's operations)
    q *= q;
    return y > 0.0 ? c * (q * q * s / y) : vec3(0.0);
}
// 0.87.0 R11: the returning flux F_o (blackhole/returning.h) against ln r (uRetR: ln r of the first value, the step, the count, 1 if there is a table)
uniform sampler2D uRet;
uniform vec4 uRetR;
float retAt(float r) {
    if (uRetR.w < 0.5) return 0.0;
    float q = clamp((log(r) - uRetR.x) / uRetR.y, 0.0, uRetR.z - 1.001);
    int i = int(q);
    return mix(texelFetch(uRet, ivec2(i, 0), 0).r, texelFetch(uRet, ivec2(i + 1, 0), 0).r, q - float(i));
}
vec3 discColourRaw(float r, float g, float gf, float mu) {   // 0.87.0: mu, the cosine of the emission angle in the gas's frame (kDiscLightPart)
    float sr = sqrt(r), s3 = 1.7320508, s6 = 2.4494897;
    float F = (3.0 / (8.0 * PI) / ((r - 3.0) * r * r * sr) * (sr - s6 + 0.8660254 * log((sr + s3) * (s6 - s3) / ((sr - s3) * (s6 + s3)))) + retAt(r)) * gf;
    float T0 = uDT.x * pow(max(F, 0.0), 0.25), fc = fcolOf(T0 * uDL.z);   // 0.87.0 R9: the colour temperature g f T, the light f^-4 (disc.h)
    float T = T0 * g * fc;
    if (!(T > 0.0)) return vec3(0.0);
    float q = (log(T) * 0.43429448 - uDT.z) / uDT.w;
    if (q < 0.0) return vec3(0.0);
    float qc = min(q, float(uDN.z - 1) - 0.001);         // 0.106.2: past the table's top the Rayleigh-Jeans limit, light times T / T(node) (disc.cpp lightAt)
    vec3 c = bbAt(qc) * (gInv * exp2((q - qc) * uDT.w * 3.3219281));
    if (uAll > 0.0) c = allLight(c, gInv, T);
    return (c * (limbOf(mu) / (fc * fc * fc * fc))) * gEvF;   // (0.107.2: the stops last, cardExposure)
}
// 0.87.0 R10 (disc.h emissionCos): spin 0, the ray's Carter constant on the equator q = b^2 - Lz^2 = b^2 (1 - (Lz/b)^2), mu = g q^(1/2) / r
float emitCos0(float g, float b, float LzB, float r) { return clamp(g * abs(b) * sqrt(max(1.0 - LzB * LzB, 0.0)) / r, 0.0, 1.0); }
// 0.110.0 (disc.cpp discHitEmissionCos): on the surface the tilted surface's mu (spin 0: lambda = Lz = b LzB, eta = b^2 (1 - LzB^2); r = R / (1 - m^2)^(1/2))
float lensMu(bool on, vec3 sm, float g, float b, float LzB, float r) {
    if (!on) return emitCos0(g, b, LzB, r);
    return surfCos(g, 0.0, b * LzB, b * b * max(1.0 - LzB * LzB, 0.0), r / sqrt(max(1.0 - sm.x * sm.x, 1e-30)), sm.x, sm.y, sm.z, hgtSlope(r));
}
vec3 scaledColour(vec3 c) { float m = max(c.r, max(c.g, c.b)); return m > 1.0 ? c / m : c; }   // (a colour brighter than the screen: scaled down, its hue kept)
void pixel() {
    discOut = vec4(0.0); skyOut = vec4(0.0);
    float gLw = uLw;                                     // 0.70.0: a card's exposure with no light keeps the processor's (uDT.y, uLw), never 1
    gInv = uDT.y;
    if (uExp == 1) gInv = 1.0;
    else if (uWhiteMode == 1) cardExposure(texelFetch(uWhite, ivec2(0, 0), 0), gInv, gLw);
    vec2 o = (uExp == 1 ? vec2(uSamp.x + floor(gl_FragCoord.x) * uSamp.y, uSamp.z - floor(gl_FragCoord.y) * uSamp.w) : gl_FragCoord.xy) - uCentre;   // right, up, pixels
    float d2 = dot(o, o), r = sqrt(d2), th = r / uKpx;
    vec2 dn = r > 0.0 ? o / r : vec2(0.0);
    if (uBend == 0) {
        vec3 v = vec3(sin(th) * dn.x, sin(th) * dn.y, -cos(th));
        if (uDebug == 1) { fragColor = vec4(v, 1e6); return; }
        if (uSky == 2) { fragColor = vec4(encS(papPaper(uTex)), 1.0); return; }   // 0.101.1: Bending off: the paper alone
        if (th > PI || uSky == 0) { fragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
        skyOut = vec4(textureLod(uTex, mapUV(v), uLod).rgb * uBright, 1.0);   // 0.102.0 (Bug #18): Map::Sky is sRGB, hardware returns linear light
        fragColor = vec4(encS(skyOut.rgb), 1.0);
        return;
    }
    // 0.111.0: precise: the order of the two subtractions is the point of the split e^2 = hi + lo. Without it a driver may form hi + lo first, which rounds lo
    // away: on the owner's Radeon the bent sky at 27 GM/c^2 was 2.8e-5 rad off 0.1 pixel from the edge (limit 1e-5; pc_0.85.1 to pc_0.110.3)
    precise float dHi = d2 - uEdge.y;
    precise float dLo = dHi - uEdge.z;
    float xpx = dLo / (r + uEdge.x);
    float D = bendAt(max(xpx, 1e-3));
    vec3 v = vec3(sin(D) * dn.x, sin(D) * dn.y, cos(D));
    if (uDebug == 1) { fragColor = xpx > 0.0 ? vec4(v, xpx) : vec4(0.0, 0.0, 0.0, xpx); return; }
    vec2 uv = mapUV(v);
    vec2 ux = dFdx(uv), uy = dFdy(uv);                   // (taken by every pixel, before any choice: the derivatives need the 2 x 2 block)
    ux.x -= floor(ux.x + 0.5); uy.x -= floor(uy.x + 0.5);   // the map's seam at a whole turn of longitude
    ux = clamp(ux, vec2(-0.25), vec2(0.25)); uy = clamp(uy, vec2(-0.25), vec2(0.25));
    vec3 c = textureGrad(uTex, uv, ux, uy).rgb;
    float cover = clamp(xpx + 0.5, 0.0, 1.0);
    vec3 back = (th > PI || uSky == 0) ? vec3(0.0) : c * uBright * cover;   // 0.102.0 (Bug #18): Map::Sky is sRGB, hardware returns linear light
    float hInk = 0.0;                                    // 0.101.1: the Equations paper's horizon ink (uniform control flow: derivatives)
    if (uSky == 2) hInk = papHorizon(uTex, o);
    if (uDisc == 0) { fragColor = vec4(encS(uSky == 2 ? papFinal(papPaper(uTex), xpx, hInk, 0.0, 0.0, vec3(0.0)) : back), 1.0); skyOut = vec4(back, 1.0); return; }
    // the disc: the radius at each of the four crossings (every pixel, before any choice: fwidth needs the 2 x 2 block)
    float x = xpx / uKpx, ax = max(abs(x), 1e-30);
    int side = x > 0.0 ? 0 : 1;
    float q = (log(ax) + ax / uDS.w - uDS.x) / (side == 0 ? uDS.y : uDS.z);
    vec4 wr;
    int i0 = stencil(q, uDN.x, wr), row0 = side * uDN.x + i0;
    float P = dot(wr, vec4(dP(row0), dP(row0 + 1), dP(row0 + 2), dP(row0 + 3)));
    float A = uDA.z, B = dot(dn, uDA.xy), LzB = dn.y * uDA.x - dn.x * uDA.y;
    float phi0 = atan(-A, B);
    if (phi0 <= 0.0) phi0 += PI;
    float rk[4];
    vec4 tk = vec4(-1.0), pk = vec4(0.0);
    float Cn = length(vec2(A, B));                       // 0.79.0: |z| = r Cn sin(delta) a swept angle delta before a crossing (disc.h)
    bool onB = false;
    bvec2 sHit = bvec2(false);
    vec3 sm[2] = vec3[2](vec3(0.0), vec3(0.0));          // 0.110.0: the surface hits' m and signs (lensSurf)
    for (int k = 0; k < 4; k++) {
        float phi = phi0 + float(k) * PI, rr = 1e9, psi = phi;
        vec3 smk = vec3(0.0);
        bool cross = phi <= P && th <= PI;
        // 0.99.7, THE LAST STRETCH (disc.cpp discRayTable): the first order past the ray's end, below 2, with no crossing on the disc before it
        bool last = !cross && th <= PI && uHgtR.w > 0.5 && k < 2 && !onB && Cn > 0.0 && (k == 0 || phi - PI <= P);
        if (cross || last) {
            float du = 0.0, u = 0.0;
            bool sh = false;
            if (cross) {
                u = uLookD(row0, wr, phi, P, du);
                bool whole = k == 1 && (sHit[0] || (rk[0] * 0.75 >= uDR.z && rk[0] * 1.25 <= uDR.w));   // (as kKerrSkyFS: order 0 covers the pixel whole)
                if (uHgtR.w > 0.5 && k < 2 && u > 0.0 && Cn > 0.0 && !whole) sh = lensSurf(row0, wr, P, k, phi, 0.0, u, -du, Cn, u, psi, smk);   // the surface (orders 0 and 1)
            } else {
                float uN = uLookD(row0, wr, P, P, du);
                sh = lensSurf(row0, wr, P, k, phi, phi - P, max(uN, 0.0), -du, Cn, u, psi, smk);
                if (!sh) u = 0.0;
            }
            if (u > 0.0) {
                rr = 1.0 / u;
                if (sh && rr >= uDR.z * 0.999 && rr <= uDR.w * 1.001) { rr = clamp(rr, uDR.z, uDR.w); if (k < 2) { sHit[k] = true; sm[k] = smk; } }
            }
            vec3 nk = vec3(sin(psi) * dn, cos(psi));
            pk[k] = atan(dot(nk, uGasE2), dot(nk, uGasE1));
            tk[k] = (uGas == 1 || uSky == 2) ? tLook(row0, wr, psi, P) : -1.0;   // 0.101.1: the paper's ink is read at the light's emission time
        }
        rk[k] = rr;
        onB = onB || (rr >= uDR.z && rr <= uDR.w);
    }
    vec4 cw = covW(vec4(rk[0], rk[1], rk[2], rk[3]));   // 0.99.7 (kSurfRootPart covW)
    float fw[4] = float[4](cw.x, cw.y, cw.z, cw.w);
    vec4 pdx = dFdx(pk), pdy = dFdy(pk);                 // 0.72.0: the footprint in phi (a whole turn between neighbours taken off)
    pdx -= 2.0 * PI * floor(pdx / (2.0 * PI) + 0.5); pdy -= 2.0 * PI * floor(pdy / (2.0 * PI) + 0.5);
    vec4 fph = 0.3 * (abs(pdx) + abs(pdy));
    vec4 lrx = vec4(0.0), lry = vec4(0.0);               // 0.101.1: ln r's pixel steps for the paper's ink (uniform control flow)
    if (uSky == 2) { vec4 lr = log(clamp(vec4(rk[0], rk[1], rk[2], rk[3]), vec4(1.0), vec4(1e6))); lrx = dFdx(lr); lry = dFdy(lr); }
    float b = uDR.y * sin(th);
    if (uExp == 1) {
        for (int k = 0; k < 4; k++)
            if (rk[k] >= uDR.z && rk[k] <= uDR.w) {
                float rSh = (k < 2 && sHit[k]) ? rk[k] / sqrt(max(1.0 - sm[k].x * sm[k].x, 1e-30)) : rk[k];
                float ge = sqrt(1.0 - 3.0 / rSh) / (1.0 - pow(rSh, -1.5) * b * LzB);
                vec3 c = discColourRaw(rk[k], ge, 1.0, lensMu(k < 2 && sHit[k], k < 2 ? sm[k] : vec3(0.0), ge, b, LzB, rk[k]));
                float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
                fragColor = vec4(max(c.r, max(c.g, c.b)), y, y, 1.0);   // (0.70.0: Y again for the log-average, kExpSumFS)
                return;
            }
        fragColor = vec4(0.0);
        return;
    }
    if (uDebug == 2) {
        for (int k = 0; k < 4; k++)
            if (rk[k] >= uDR.z && rk[k] <= uDR.w) {
                float rSh = (k < 2 && sHit[k]) ? rk[k] / sqrt(max(1.0 - sm[k].x * sm[k].x, 1e-30)) : rk[k];
                float g = sqrt(1.0 - 3.0 / rSh) / (1.0 - pow(rSh, -1.5) * b * LzB);
                fragColor = vec4(float(k), rk[k], g, xpx);
                return;
            }
        fragColor = vec4(-1.0, 0.0, 0.0, xpx);
        return;
    }
    int first = -1;
    for (int k = 0; k < 4; k++) if (first < 0 && rk[k] >= uDR.z && rk[k] <= uDR.w) first = k;
    if (uDebug == 3 && first < 0) { fragColor = vec4(0.0, -1.0, 0.0, 0.0); return; }
    vec3 acc = vec3(0.0), accRaw = vec3(0.0);
    float tr = 1.0, dInk = 0.0;
    for (int k = 0; k < 4; k++) {
        float w = max(fw[k], 1e-7);
        float cov = (k < 2 && sHit[k]) ? 1.0 : (w > 1e-5 * rk[k] ? clamp((min(rk[k] + 0.5 * w, uDR.w) - max(rk[k] - 0.5 * w, uDR.z)) / w, 0.0, 1.0) : ((rk[k] >= uDR.z && rk[k] <= uDR.w) ? 1.0 : 0.0));   // 0.82.1, 0.99.8: opaque thick-disc surface (including outer rim wall) has cov = 1
        if (uDebug == 3 ? k != first : cov <= 0.0) continue;
        float rc = clamp(rk[k], uDR.z, uDR.w);           // (a pixel that only partly covers the disc: its colour at the nearest radius on it)
        float rSh = (k < 2 && sHit[k]) ? rc / sqrt(max(1.0 - sm[k].x * sm[k].x, 1e-30)) : rc;
        float g = sqrt(1.0 - 3.0 / rSh) / (1.0 - pow(rSh, -1.5) * b * LzB), gf = 1.0;
        if (uGas == 1 && (uSky != 2 || uDebug == 3) && tk[k] >= 0.0) {   // 0.101.2: Equations paper keeps gf = 1 so letters are never washed out by streak noise
            bool fz = uDebug == 3 || uGasFoot == 0;       // (the tests' probe and picture: no footprint, as gas.cpp's factor)
            float dth = (k < 2 && sHit[k]) ? asin(min(abs(sm[k].x), 1.0)) : 0.0;
            vec2 gl = gasLight(rc, pk[k], uGasTau - tk[k], fz ? 0.0 : 0.3 * fw[k] / rk[k], fz ? 0.0 : fph[k], dth);
            if (uDebug == 3) { fragColor = vec4(pk[k], tk[k], gl.x, gl.y); return; }
            gf = gl.x * (1.0 + uGasT.w * gl.y);
            if (isnan(gf) || isinf(gf)) gf = 1.0;
        }
        if (uDebug == 3) { fragColor = vec4(0.0, -1.0, 0.0, 0.0); return; }
        vec3 cr = discColourRaw(rc, g, gf, lensMu(k < 2 && sHit[k], k < 2 ? sm[k] : vec3(0.0), g, b, LzB, rc));   // (0.110.0: the tilted surface's angle on it)
        acc += tr * cov * scaledColour(cr);
        accRaw += tr * cov * cr;
        if (uSky == 2) dInk += tr * cov * papDisc(uTex, rc, pk[k], tk[k], vec2(pdx[k], pdy[k]), vec2(lrx[k], lry[k]));
        tr *= 1.0 - cov;
    }
    if (uTone == 1) acc = toneRGB(accRaw, gLw);         // 0.70.0: Real: the pixel's light through the curve (the crossings laid over each other first)
    vec3 finalLin = acc + tr * back;
    if (uSky == 2) finalLin = papFinal(papPaper(uTex), xpx, hInk, 1.0 - tr, dInk / max(1.0 - tr, 1e-6), acc);   // 0.101.1: Option B
    fragColor = vec4(encS(finalLin), 1.0);              // (laid over each other in linear light; the map's colours are sRGB-encoded)
    discOut = vec4(uRaw == 1 ? accRaw : acc, 1.0);
    skyOut = vec4(tr * back, 1.0);
}
// 0.110.3: one pipeline for the picture and the float outputs: discOut is RGBA32F in the picture's targets, so an output of its own goes there. The float outputs
// had a pipeline of their own (one RGBA32F target), and the driver compiled the whole shader twice (render/vk_blackhole.cpp beginFloat)
void main() {
    pixel();
    if (uOut1 == 1) discOut = fragColor;
}
)";

// 0.55.2, the Black Hole Lab round a SPINNING hole (blackhole/spin_sky.h; the non-spinning hole keeps kLensFS). Each pixel's ray: th = its distance from the middle
// over uKpx (the angle from the hole's direction), chi its azimuth on the camera's sky (chi = atan2(dn . uKO.zw, dn . uKO.xy): the screen directions of e_theta
// and e_phi); the shadow's edge psi_e(chi) from the processor's closed test (uKE: nEdge samples, the periodic 4-point cubic of SpinTable::edge), x = th - psi_e,
// the shadow where x < 0 (anti-aliased by the pixel's covered part x_px + 1/2); then the table (uKA: far direction, b; uKB: u = 1/r at the first four crossings
// of the equator) by the same 4 x 4 point cubic as SpinTable::lookup: the column from s = ln|x| + |x| / xc between sLo and the side's own end, the row from
// tau(chi) (uKT, straight lines between nEdge + 1 samples), periodic. The sky: the far direction (normalised) through uKs (the chart's axes for the camera at
// phi = 0, turned by the camera's phi, onto the view and into galactic coordinates) and the Gaia map as kLensFS. The disc: the first crossing with
// rIn <= r <= rOut, g = C75 (A9) from r and b (spin.h discShiftKerr: alpha, omega, varpi of J15 (A.2) on the equator, Omega = 1 / (r^(3/2) + a)), T = uDT.x
// F(r)^(1/4) with F^(1/4) from uDF (Page and Thorne's flux at this spin, against ln r), the colour as kLensFS. uDebug 1: (far direction on the chart's axes,
// x_px), uDebug 2: (order, r, g, x_px).
static const char* const kKerrHeadPart = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform sampler2D uKA;
uniform sampler2D uKB;
uniform sampler2D uKC;                                // 0.95.0: the slopes dr/dPsi of the first two crossings and u+^(1/2) (blackhole/spin_sky.h texC)
uniform sampler2D uHgt;                               // 0.95.0: the disc's thickness (disc.h HeightTable), uHgtR as kLensFS's
uniform vec4 uHgtR;
uniform sampler2D uKE;
uniform sampler2D uKT;
uniform sampler2D uDF;
uniform mat3 uKs;
uniform vec2 uCentre;
uniform float uKpx;
uniform ivec3 uKN;
uniform vec4 uKS;
uniform vec4 uKO;
uniform int uDebug;
uniform float uBright;
uniform int uSky;
uniform int uDisc;
uniform vec4 uDR;
uniform vec4 uDT;
uniform ivec3 uDN;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 discOut;                    // 0.55.4: the disc's own light (linear; uRaw 1: before its colour is scaled into the screen) and the sky
layout(location = 2) out vec4 skyOut;                     // behind it (linear, its covered part), for the eye's glare (unused otherwise)
uniform int uRaw;
const float PI = 3.14159265358979;
vec4 cubicW(float u) { return vec4(-u * (u - 1.0) * (u - 2.0) / 6.0, (u + 1.0) * (u - 1.0) * (u - 2.0) / 2.0, -(u + 1.0) * u * (u - 2.0) / 2.0, (u + 1.0) * u * (u - 1.0) / 6.0); }
int stencil(float q, int n, out vec4 w) { q = clamp(q, 0.0, float(n - 1)); int i = clamp(int(q), 1, n - 3); w = cubicW(q - float(i)); return i - 1; }
vec4 cubicD(float u) { return vec4(-(3.0 * u * u - 6.0 * u + 2.0) / 6.0, (3.0 * u * u - 4.0 * u - 1.0) / 2.0, -(3.0 * u * u - 2.0 * u - 2.0) / 2.0, (3.0 * u * u - 1.0) / 6.0); }
float edgeAt(float chi) {
    int n = uKN.z;
    float q = chi / (2.0 * PI) * float(n);
    q -= floor(q / float(n)) * float(n);
    int i = int(q);
    vec4 w = cubicW(q - float(i));
    float e = 0.0;
    for (int k = 0; k < 4; k++) e += w[k] * texelFetch(uKE, ivec2((i - 1 + k + n) % n, 0), 0).r   /* (GLSL: % of a negative number is undefined) */;
    return e;
}
float tauAt(float chi) {
    int n = uKN.z;
    float q = chi / (2.0 * PI) * float(n);
    float turns = floor(q / float(n));
    q -= turns * float(n);
    int i = min(int(q), n - 1);
    float t0 = texelFetch(uKT, ivec2(i, 0), 0).r, t1 = texelFetch(uKT, ivec2(i + 1, 0), 0).r;
    return turns + t0 + (q - float(i)) * (t1 - t0);
}
float sOf(float ax) { return log(ax) + ax / uKS.y; }
// the table's 4 x 4 cubic on one side at (|x|, chi): A (dir, b) and B (u0..u3)
void tableAt(int side, float ax, float pe, float chi, out vec4 A, out vec4 B, out vec4 Cs) {
    float sHi = sOf(side == 0 ? PI - pe : pe);
    float t = (sOf(max(ax, uKS.z)) - uKS.x) / (sHi - uKS.x) * float(uKN.y - 1);
    vec4 wc;
    int j0 = stencil(t, uKN.y, wc);
    float q = tauAt(chi) * float(uKN.x);
    q -= floor(q / float(uKN.x)) * float(uKN.x);
    int i = min(int(q), uKN.x - 1);
    vec4 wr = cubicW(q - float(i));
    A = vec4(0.0); B = vec4(0.0); Cs = vec4(0.0);
    for (int r = 0; r < 4; r++) {
        int row = side * uKN.x + (i - 1 + r + uKN.x) % uKN.x;
        for (int c = 0; c < 4; c++) {
            float w = wr[r] * wc[c];
            A += w * texelFetch(uKA, ivec2(j0 + c, row), 0);
            B += w * texelFetch(uKB, ivec2(j0 + c, row), 0);
            vec4 cn = texelFetch(uKC, ivec2(j0 + c, row), 0);
            Cs += w * vec4(atan(cn.x), atan(cn.y), cn.z, cn.w);   // 0.100.2: the slopes through their angles (spin_sky.cpp lookup)
        }
    }
    Cs.xy = tan(Cs.xy);
}
float hgtAt(float r) {                                // disc.h HeightTable::at
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    if (q <= 0.0) return 0.0;
    int n = int(uHgtR.z);
    if (q >= float(n - 1)) return texelFetch(uHgt, ivec2(n - 1, 0), 0).r;
    int i = int(q);
    float a = texelFetch(uHgt, ivec2(i, 0), 0).r, b = texelFetch(uHgt, ivec2(i + 1, 0), 0).r;
    return a + (q - float(i)) * (b - a);
}
float hgtSlope(float r) {                             // 0.110.0: disc.h HeightTable::slope, dh/dR of hgtAt (0 off the table)
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    int n = int(uHgtR.z);
    if (q <= 0.0 || q >= float(n - 1)) return 0.0;
    int i = int(q);
    return (texelFetch(uHgt, ivec2(i + 1, 0), 0).r - texelFetch(uHgt, ivec2(i, 0), 0).r) / (uHgtR.y * r);
}
vec2 mapUV(vec3 v) {
    vec3 g = uKs * v;
    float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
    return vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI);
}
vec3 encS(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }   // IEC 61966-2-1
vec3 decS(vec3 e) { return mix(e / 12.92, pow((e + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), e)); }
uniform float uDiscSgn;                               // 0.109.0: +1 the gas orbits with the spin, -1 against it (BPT (2.16); spin.h discShiftGas)
float shiftKerr(float r, float b) {                       // C75 (A9) on the equator
    float a = uKS.w, D = r * r - 2.0 * r + a * a, S2 = (r * r + a * a) * (r * r + a * a) - a * a * D;
    float al = sqrt(r * r * D / S2), om = 2.0 * a * r / S2, vp = sqrt(S2) / r;
    float Om = uDiscSgn / (r * sqrt(r) + uDiscSgn * a), V = (Om - om) * vp / al;
    return al * sqrt(max(1.0 - V * V, 0.0)) / (1.0 - Om * b);
}
)";
static const char* const kKerrMainPart = R"(
uniform float uAll;                                   // 0.58.0: 0 the eye's light; > 0 All light, 1 / T_sun (blackhole/disc.h allLightLinear)
vec3 allLight(vec3 c, float s, float T) {             // the eye's colour c (times s) of a black body at T scaled so its luminance is (T / T_sun)^4 (times s);
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722)), q = T * uAll;   // called only when uAll > 0 (the eye's picture keeps 0.57's operations)
    q *= q;
    return y > 0.0 ? c * (q * q * s / y) : vec3(0.0);
}
// 0.84.0: the held camera's own shift (blackhole/lab.h heldCameraShift): f_c/f' = uFido.x - b uFido.y = (1 - b omega) / alpha at the camera (J15 (A.16),
// beta = 0), uFido = (1 / alpha, omega / alpha); (1, 0): none (the card's own checks). The disc's colour temperature is g f T.
uniform vec2 uFido;
vec3 discColourRaw(float r, float g, float mu) {      // 0.87.0: mu, the cosine of the emission angle in the gas's frame (kDiscLightPart)
    float q = (log(r) - uDR.z) / uDR.w;
    if (q < 0.0) return vec3(0.0);
    q = min(q, float(uDN.x - 1) - 0.001);
    int i = int(q);
    float f4 = mix(texelFetch(uDF, ivec2(i, 0), 0).r, texelFetch(uDF, ivec2(i + 1, 0), 0).r, q - float(i));
    float fc = fcolOf(uDT.x * f4 * uDL.z);               // 0.87.0 R9: the colour temperature g f T, the light f^-4 (disc.h)
    float T = uDT.x * f4 * g * fc;
    if (!(T > 0.0)) return vec3(0.0);
    float c = (log(T) * 0.43429448 - uDT.z) / uDT.w;
    if (c < 0.0) return vec3(0.0);
    float cc = min(c, float(uDN.y - 1) - 0.001);         // 0.106.2: past the top, Rayleigh-Jeans (disc.cpp lightAt)
    vec3 col = bbAt(cc) * (uDT.y * exp2((c - cc) * uDT.w * 3.3219281));
    if (uAll > 0.0) col = allLight(col, uDT.y, T);
    return col * (limbOf(mu) / (fc * fc * fc * fc));
}
// 0.87.0 R10 (disc.h emissionCos): the ray's Carter constant from its direction at the camera (kKerrSkyTracePart's launch, the same numbers uCam, uMet), the
// table's b as lambda; on the equator mu = g q^(1/2) / r
uniform vec4 uCam;
uniform vec4 uMet;
float etaK(float th, float chi, float lam) {
    float a = uCam.x, cth = uCam.z, sth = max(uCam.w, 1e-6);
    float nth = -sin(th) * cos(chi), nph = -sin(th) * sin(chi);
    float EF = 1.0 / (uMet.x + uMet.y * uMet.z * nph), pth = EF * uMet.w * nth;
    return pth * pth + cth * cth * (lam * lam / (sth * sth) - a * a);
}
float emitCosK(float th, float chi, float lam, float g, float r) { return clamp(g * sqrt(max(etaK(th, chi, lam), 0.0)) / r, 0.0, 1.0); }
// 0.110.0 (lab.cpp spinEmissionCos with spin_sky.cpp's SpinDisc): on the surface the tilted surface's mu (sm: m, the signs; r = R / (1 - m^2)^(1/2))
float kerrMu(bool on, vec3 sm, float th, float chi, float lam, float g, float r) {
    if (!on) return emitCosK(th, chi, lam, g, r);
    return surfCos(g, uCam.x, lam, etaK(th, chi, lam), r / sqrt(max(1.0 - sm.x * sm.x, 1e-30)), sm.x, sm.y, sm.z, hgtSlope(r));
}
uniform int uTone;                                    // 0.70.0 (blackhole/tone.h): 1 the Real look's camera curve (Reinhard et al. 2002 eq. (4)) on luminance,
uniform float uEV;                                    // its chromaticity kept; 0 the screen's white (the start-up check's probes). uEV: stops from automatic; uKey: a of eq. (2); uLw: the
uniform float uKey;                                   // burn-out white in L (the processor's, or the last good: used where the card's exposure has no light)
uniform float uLw;
// the card's exposure texel e = (brightest channel, brightest Y, sum of ln(delta Ymax + Y), samples) into the light's scale inv (L = inv Y) and Lw
// 0.107.2 (3rd PhD audit C2): inv is the card's scale alone and gEvF the manual exposure's 2^stops, applied after it ((raw inv) gEvF, as tone.cpp's k
// is formed in double). a0 2^50 overflowed single precision on a faint disc (a0 = 0.18 / Lbar, Lbar below about 1e-23 at +50 stops): inf times the light
// gave NaN in toneRGB, a black disc.
float gEvF = 1.0;
void cardExposure(vec4 e, inout float inv, inout float lw) {
    if (uTone == 1) { if (e.a > 0.5 && e.g > 0.0) { float a0 = uKey / exp(e.b / e.a); inv = a0; gEvF = exp2(uEV); lw = a0 * e.g; } }   // (0.106.1: L_white at automatic, tone.h)
    else if (e.r > 0.0) { inv = 1.0 / e.r; gEvF = exp2(uEV); }
}
vec3 toneRGB(vec3 c, float lw) {                      // eq. (4) on Y, each channel scaled alike; past the gamut towards D65 white at that Y (0.99.0, tone.h toneScaled)
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (!(y > 0.0)) return vec3(0.0);
    if (isinf(y) || (lw > 0.0 && y >= lw)) return vec3(1.0);   // 0.107.2: at or past L_white the white, as tone.cpp (inf: was NaN, a black pixel)
    float d = lw > 0.0 ? y * (1.0 + y / (lw * lw)) / (1.0 + y) : y / (1.0 + y);
    vec3 o = c * (d / y);
    float m = max(o.r, max(o.g, o.b));
    return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;
}
vec3 scaledColour(vec3 c) { float m = max(c.r, max(c.g, c.b)); return m > 1.0 ? c / m : c; }   // (a colour brighter than the screen: scaled down, its hue kept)
void main() {
    discOut = vec4(0.0); skyOut = vec4(0.0);
    vec2 o = gl_FragCoord.xy - uCentre;                  // right, up, pixels
    float r = length(o), th = r / uKpx;
    vec2 dn = r > 0.0 ? o / r : vec2(0.0, 1.0);
    float chi = atan(dot(dn, uKO.zw), dot(dn, uKO.xy));
    if (chi < 0.0) chi += 2.0 * PI;
    float pe = edgeAt(chi);
    float xpx = r - pe * uKpx, x = th - pe;
    vec4 A0, B0, C0;
    tableAt(0, max(x, 0.0), pe, chi, A0, B0, C0);             // the sky (outside; a pixel just inside takes the edge's ray for its covered part)
    vec3 v = A0.xyz / max(length(A0.xyz), 1e-30);
    if (uDebug == 1) { fragColor = x > 0.0 ? vec4(v, xpx) : vec4(0.0, 0.0, 0.0, xpx); return; }
    vec2 uv = mapUV(v);
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    ux.x -= floor(ux.x + 0.5); uy.x -= floor(uy.x + 0.5);
    ux = clamp(ux, vec2(-0.25), vec2(0.25)); uy = clamp(uy, vec2(-0.25), vec2(0.25));
    vec3 c = textureGrad(uTex, uv, ux, uy).rgb;
    float cover = clamp(xpx + 0.5, 0.0, 1.0);
    vec3 back = (th > PI || uSky == 0) ? vec3(0.0) : c * uBright * cover;   // 0.102.0 (Bug #18): Map::Sky is sRGB, hardware returns linear light
    float hInk = 0.0;                                    // 0.101.1: the Equations paper's horizon ink (uniform control flow: derivatives)
    if (uSky == 2) hInk = papHorizon(uTex, o);
    if (uDisc == 0 && uDebug != 2) { fragColor = vec4(encS(uSky == 2 ? papFinal(papPaper(uTex), xpx, hInk, 0.0, 0.0, vec3(0.0)) : back), 1.0); skyOut = vec4(back, 1.0); return; }
    vec4 A = A0, B = B0, Cs = C0;
    if (x <= 0.0) tableAt(1, -x, pe, chi, A, B, Cs);
    float rk[4];
    for (int k = 0; k < 4; k++) rk[k] = (B[k] > 0.0 && th <= PI) ? 1.0 / B[k] : 1e9;
    // 0.95.0: the disc's surface on the line through each of the first two crossings (blackhole/spin_sky.cpp spinDisc): R at |z| = h(R). 0.99.7: the
    // first root on the line (disc.h THE SURFACE'S ROOT, range kSurfLineEnd 1.2), not 0.95.0's fixed-point steps
    bvec2 sHit = bvec2(false);
    vec3 sm[2] = vec3[2](vec3(0.0), vec3(0.0));          // 0.110.0: m and the signs of dr (the line's: -Cs[k]) and d|cos theta| towards the camera
    for (int k = 0; k < 2; k++) {
        if (!(uHgtR.w > 0.5 && Cs.z > 0.0 && rk[k] < 1e8)) continue;
        vec4 mA = vec4(0.0, 1.0 / rk[k], Cs[k] / (rk[k] * rk[k]), 1.2), mB = vec4(0.0);
        float d = 0.0;
        if (sfRoot(mA, mB, false, 0.0, 1.2, 8, Cs.z, uDR.xy, d)) {
            float ul = sfU(mA, mB, false, d), sl = Cs.z * sin(d);
            // 0.100.2 (disc.h kSurfLineSpan 2): the hit within a factor 2 of the crossing's radius, or the plane crossing
            if (ul > 0.0 && ul * rk[k] <= 2.0 && ul * rk[k] * 2.0 >= 1.0) {
                rk[k] = clamp(sqrt(max(1.0 - sl * sl, 0.0)) / ul, uDR.x, uDR.y); sHit[k] = true;
                sm[k] = vec3(sl, Cs[k] > 0.0 ? -1.0 : 1.0, cos(d) < 0.0 ? -1.0 : 1.0);
            }
        }
    }
    vec4 cw = covW(vec4(rk[0], rk[1], rk[2], rk[3]));   // 0.99.7 (kSurfRootPart covW)
    float fw[4] = float[4](cw.x, cw.y, cw.z, cw.w);
    float b = A.w;
    if (uDebug == 2) {
        for (int k = 0; k < 4; k++)
            if (rk[k] >= uDR.x && rk[k] <= uDR.y) { fragColor = vec4(float(k), rk[k], shiftKerr(rk[k], b), xpx); return; }
        fragColor = vec4(-1.0, 0.0, 0.0, xpx);
        return;
    }
    vec3 acc = vec3(0.0), accRaw = vec3(0.0);
    float tr = 1.0;
    for (int k = 0; k < 4; k++) {
        // the part of the pixel's radius range on the disc; a range below float's own step at r (the camera close above the disc: every neighbour meets it at
        // the same r) counts as a point
        float w = fw[k];
        float cov = (k < 2 && sHit[k]) ? 1.0 : (w > 1e-5 * rk[k] ? clamp((min(rk[k] + 0.5 * w, uDR.y) - max(rk[k] - 0.5 * w, uDR.x)) / w, 0.0, 1.0) : ((rk[k] >= uDR.x && rk[k] <= uDR.y) ? 1.0 : 0.0));
        if (cov <= 0.0) continue;
        float rc = clamp(rk[k], uDR.x, uDR.y);
        float ge = shiftKerr(rc, b);
        vec3 cr = discColourRaw(rc, ge * (uFido.x - b * uFido.y), kerrMu(k < 2 && sHit[k], k < 2 ? sm[k] : vec3(0.0), min(th, PI), chi, b, ge, rc));   // 0.84.0: times the held camera's own f_c/f' for this ray's b; 0.110.0: the tilted surface's angle
        acc += tr * cov * scaledColour(cr);
        accRaw += tr * cov * cr;
        tr *= 1.0 - cov;
    }
    if (uTone == 1) acc = toneRGB(accRaw, uLw);          // 0.70.0: Real: the curve (uDT.y is k here: L = k Y)
    vec3 finalLin = acc + tr * back;
    if (uSky == 2) finalLin = papFinal(papPaper(uTex), xpx, hInk, 1.0 - tr, 0.0, acc);   // 0.101.1: the table has no azimuth: the disc is paper without ink
    fragColor = vec4(encS(finalLin), 1.0);
    discOut = vec4(uRaw == 1 ? accRaw : acc, 1.0);
    skyOut = vec4(tr * back, 1.0);
}
)";


// 0.55.4: the eye's glare in the Real look (blackhole/light.h: the CIE general disability glare equation). Down: each uB x uB block of the disc's own light
// (the lens pass's second output, before its colour is scaled into the screen) -> its mean (pixels outside the picture not counted); read back, the veil is
// made on the processor (light.cpp glareVeil). Add: the disc's light x uKeep (the share each source keeps; scaled down when brighter than the screen, its hue
// kept, as the lens pass does), the sky behind it (the lens pass's third output), and the veil, bilinear between the blocks' centres (indices clamped).
static const char* const kGlareDownFS = R"(#version 330 core
uniform sampler2D uTex;
uniform ivec2 uSize;
uniform int uB;
uniform int uPairs;                                   // 0.111.0: 1: four pixels in one filtered read at their shared corner (an even block, a filterable format)
out vec4 fragColor;
void main() {
    ivec2 b = ivec2(gl_FragCoord.xy);
    vec3 acc = vec3(0.0);
    if (uPairs == 1 && (b.x + 1) * uB <= uSize.x && (b.y + 1) * uB <= uSize.y) {
        vec2 px = 1.0 / vec2(textureSize(uTex, 0));
        int h = uB / 2;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < h; i++) acc += textureLod(uTex, vec2(b * uB + 2 * ivec2(i, j) + 1) * px, 0.0).rgb;
        fragColor = vec4(acc / float(h * h), 1.0);
        return;
    }
    int n = 0;
    for (int j = 0; j < uB; j++)
        for (int i = 0; i < uB; i++) {
            ivec2 p = b * uB + ivec2(i, j);
            if (p.x < uSize.x && p.y < uSize.y) { acc += texelFetch(uTex, p, 0).rgb; n++; }
        }
    fragColor = vec4(acc / float(max(n, 1)), 1.0);
}
)";
static const char* const kGlareAddFS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uDisc;
uniform sampler2D uSky;
uniform sampler2D uVeil;
uniform ivec2 uN;
uniform int uB;
uniform float uKeep;
uniform sampler2D uWhite;                                 // 0.70.0: the card's exposure (uWhiteMode 1), as the picture's pass read it
uniform int uWhiteMode;
out vec4 fragColor;
uniform int uTone;                                    // 0.70.0 (blackhole/tone.h): 1 the Real look's camera curve (Reinhard et al. 2002 eq. (4)) on luminance,
uniform float uEV;                                    // its chromaticity kept; 0 the screen's white (the start-up check's probes). uEV: stops from automatic; uKey: a of eq. (2); uLw: the
uniform float uKey;                                   // burn-out white in L (the processor's, or the last good: used where the card's exposure has no light)
uniform float uLw;
// the card's exposure texel e = (brightest channel, brightest Y, sum of ln(delta Ymax + Y), samples) into the light's scale inv (L = inv Y) and Lw
// 0.107.2 (3rd PhD audit C2): inv is the card's scale alone and gEvF the manual exposure's 2^stops, applied after it ((raw inv) gEvF, as tone.cpp's k
// is formed in double). a0 2^50 overflowed single precision on a faint disc (a0 = 0.18 / Lbar, Lbar below about 1e-23 at +50 stops): inf times the light
// gave NaN in toneRGB, a black disc.
float gEvF = 1.0;
void cardExposure(vec4 e, inout float inv, inout float lw) {
    if (uTone == 1) { if (e.a > 0.5 && e.g > 0.0) { float a0 = uKey / exp(e.b / e.a); inv = a0; gEvF = exp2(uEV); lw = a0 * e.g; } }   // (0.106.1: L_white at automatic, tone.h)
    else if (e.r > 0.0) { inv = 1.0 / e.r; gEvF = exp2(uEV); }
}
vec3 toneRGB(vec3 c, float lw) {                      // eq. (4) on Y, each channel scaled alike; past the gamut towards D65 white at that Y (0.99.0, tone.h toneScaled)
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (!(y > 0.0)) return vec3(0.0);
    if (isinf(y) || (lw > 0.0 && y >= lw)) return vec3(1.0);   // 0.107.2: at or past L_white the white, as tone.cpp (inf: was NaN, a black pixel)
    float d = lw > 0.0 ? y * (1.0 + y / (lw * lw)) / (1.0 + y) : y / (1.0 + y);
    vec3 o = c * (d / y);
    float m = max(o.r, max(o.g, o.b));
    return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;
}

vec3 encS(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }   // IEC 61966-2-1
vec3 V(int x, int y) { return texelFetch(uVeil, ivec2(x, y), 0).rgb; }
void main() {
    ivec2 sz = textureSize(uDisc, 0);
    ivec2 px = clamp(ivec2(vUV * vec2(sz)), ivec2(0), sz - 1);
    vec3 d = uKeep * texelFetch(uDisc, px, 0).rgb;
    float m = max(d.r, max(d.g, d.b));
    if (uTone == 0 && m > 1.0) d /= m;
    vec2 q = (vec2(px) + 0.5) / float(uB) - 0.5;
    ivec2 i0 = ivec2(floor(q));
    vec2 f = clamp(q - vec2(i0), 0.0, 1.0);
    ivec2 a = clamp(i0, ivec2(0), uN - 1), b = clamp(i0 + 1, ivec2(0), uN - 1);
    vec3 g = mix(mix(V(a.x, a.y), V(b.x, a.y), f.x), mix(V(a.x, b.y), V(b.x, b.y), f.x), f.y);
    if (uTone == 1) {                                     // 0.70.0, Real: the disc's light and the veil (both in L) through the curve, then the sky behind
        float inv = 1.0, lw = uLw;
        if (uWhiteMode == 1) cardExposure(texelFetch(uWhite, ivec2(0, 0), 0), inv, lw);
        fragColor = vec4(encS(toneRGB(d + g, lw) + texelFetch(uSky, px, 0).rgb), 1.0);
        return;
    }
    fragColor = vec4(encS(d + texelFetch(uSky, px, 0).rgb + g), 1.0);
}
)";

// 0.85.5: the eye's glare veil on the card (light.cpp glareVeil, step for step, in single precision; the processor's stays the reference and the fallback).
// The finest level's blocks are glareSrc_'s texels. Each level above is 4 x 4 blocks of the one below, up to a grid of at most 6 x 6. kGlareLevelFS (kGlareHeadPart + kGlareLevelPart) makes
// a level's four textures in one pass (0.100.2): E (each block's light x solid angle; .a 1 if it has light), its light's direction, and the spread
// of its light about that direction (M: xx yy zz xy, then xz yz). kGlareSumFS lays the veil, top level first: at each sample point (one per block at the
// finest level, 3 x 3 above) the coarser levels' veil (Lagrange's quadratic between the parent's 3 x 3 points) plus this level's pairs.
static const char* const kGlareHeadPart = R"(#version 330 core
const float PI = 3.14159265358979;
const float kDegG = 0.0174532925199433;
uniform ivec2 uSize;                                  // the picture, pixels
uniform vec2 uC;                                      // its middle (cx, cy), pixels
uniform float uK;                                     // pixels per radian
uniform int uB;                                       // the finest block, pixels
uniform vec2 uEye;                                    // the eye's age (years) and pigmentation p
uniform ivec2 uN;                                     // this level's blocks
uniform int uF;                                       // finest blocks per block of this level
float psf(float th) {                                 // light.cpp glarePsf (degrees)
    if (!(th >= 0.1 && th <= 100.0)) return 0.0;
    float a = uEye.x / 62.5, a4 = a * a * a * a, u = 1.0 / th;   // (0.100.3: one reciprocal for the three powers)
    return ((10.0 * u + 5.0 * (1.0 + a4)) * u + 0.1 * uEye.y * (1.0 + a4)) * u + 2.5e-3 * uEye.y;
}
vec3 dirAt(float X, float Y) {                        // light.cpp dirAt
    float dx = (X - uC.x) / uK, dy = (Y - uC.y) / uK, th = min(length(vec2(dx, dy)), PI), s = th > 1e-12 ? sin(th) / th : 1.0;
    return vec3(s * dx, s * dy, -cos(th));
}
// 0.100.3: asin of the half chord by its series below 0.2 (to c^7: the next term is under 1e-7 of the sum, below float's own rounding). The glare's
// pairs near each other (all at the finest level) take it; it costs a third of asin on the owner's RX 9060 XT
float angleDeg(vec3 a, vec3 b) {
    float c = length(a - b) * 0.5, s = 0.0;
    if (c < 0.2) { float c2 = c * c; s = c * (1.0 + c2 * (1.0 / 6.0 + c2 * (3.0 / 40.0 + c2 * (5.0 / 112.0)))); }
    else s = asin(min(1.0, c));
    return 2.0 * s / kDegG;
}
ivec2 spanOf(int k, int f, int n) { return ivec2(k * f * uB, min((k + 1) * f * uB, n)); }   // light.cpp span
float solidAngle(int i, int j) {                      // light.cpp glareBlockSolidAngle (the finest level)
    ivec2 sx = spanOf(i, 1, uSize.x), sy = spanOf(j, 1, uSize.y);
    if (sx.y <= sx.x || sy.y <= sy.x) return 0.0;
    float X = 0.5 * float(sx.x + sx.y), Y = 0.5 * float(sy.x + sy.y), th = length(vec2(X - uC.x, Y - uC.y)) / uK;
    return float((sx.y - sx.x) * (sy.y - sy.x)) * (th > 1e-9 ? sin(th) / th : 1.0) / (uK * uK);
}
)";
// 0.111.0: what the finest level needs beside its light depends on the picture's geometry alone (its size and middle, pixels per radian, the block): each
// block's direction (xyz) and solid angle (w), and its place in light.cpp's near-weight table (nearWeight's u and v). Made once per geometry
// (vk_blackhole.cpp glareOnCard), not with every picture. Its spreads follow from these two in closed form (kGlareLevelPart), so they are not stored.
static const char* const kGlareGeoPart = R"(
layout(location = 0) out vec4 oD;
layout(location = 1) out vec2 oUV;
const int kNfL = 9, kNpL = 16;                        // (kGlareSumPart's kNf, kNp, kFmin: light.cpp's near table)
const float kFminL = 0.05;
void main() {
    ivec2 q = ivec2(gl_FragCoord.xy);
    ivec2 sx = spanOf(q.x, 1, uSize.x), sy = spanOf(q.y, 1, uSize.y);
    float X = 0.5 * float(sx.x + sx.y), Y = 0.5 * float(sy.x + sy.y);
    oD = vec4(dirAt(X, Y), solidAngle(q.x, q.y));
    float th = length(vec2(X - uC.x, Y - uC.y)) / uK, phi = atan(Y - uC.y, X - uC.x), f = th > 1e-9 ? sin(th) / th : 1.0;
    float nu = clamp((f - kFminL) / (1.0 - kFminL) * float(kNfL - 1), 0.0, float(kNfL - 1)), nv = phi / PI * float(kNpL);
    nv -= float(kNpL) * floor(nv / float(kNpL));
    oUV = vec2(nu, nv);
}
)";
static const char* const kGlareLevelPart = R"(
// 0.111.0: the levels above the finest only. The first of them (uF 4) reads the blocks' mean light (uSrc) and the finest level's geometry (uCD: xyz the
// direction, w the solid angle): its light is mean x solid angle, its spread that of a square of that solid angle, om / 12 along each of its two sides.
// 0.100.2: one pass per level writes all four textures (until 0.100.1 four passes, uWhat 0..3, each reading the level below again). The same sums in the
// same order: the light and the directions in one loop over the parts, then the spreads about this level's direction in a second.
layout(location = 0) out vec4 oE;
layout(location = 1) out vec4 oD;
layout(location = 2) out vec4 oM1;
layout(location = 3) out vec2 oM2;
uniform sampler2D uSrc;                               // uF 4: the blocks' mean light; above: the level below's E
uniform sampler2D uCD;                                // the level below's directions
uniform sampler2D uCM1;                               // the level below's spreads
uniform sampler2D uCM2;
uniform ivec2 uNc;                                    // the level below's blocks
void main() {
    ivec2 q = ivec2(gl_FragCoord.xy);
    ivec2 sx = spanOf(q.x, uF, uSize.x), sy = spanOf(q.y, uF, uSize.y);
    float X = 0.5 * float(sx.x + sx.y), Y = 0.5 * float(sy.x + sy.y);
    bool first = uF == 4;
    ivec2 lo = 4 * q, hi = min(4 * q + 4, uNc);
    vec3 e = vec3(0.0), s = vec3(0.0);
    for (int jj = lo.y; jj < hi.y; jj++) for (int ii = lo.x; ii < hi.x; ii++) {
        vec3 ec = texelFetch(uSrc, ivec2(ii, jj), 0).rgb;
        if (!(ec.r > 0.0 || ec.g > 0.0 || ec.b > 0.0)) continue;   // (dark: adds nothing)
        vec4 dc = texelFetch(uCD, ivec2(ii, jj), 0);
        if (first) ec *= dc.w;
        e += ec;
        s += (ec.r + ec.g + ec.b) * dc.xyz;   // the light-weighted mean of its parts' directions (none: its middle's)
    }
    oE = vec4(e, (e.r > 0.0 || e.g > 0.0 || e.b > 0.0) ? 1.0 : 0.0);
    float m = length(s);
    vec3 c0 = m > 0.0 ? s / m : dirAt(X, Y);
    oD = vec4(c0, 0.0);
    if (!(oE.a > 0.5)) { oM1 = vec4(0.0); oM2 = vec2(0.0); return; }
    float W = 0.0;                                    // the parts' spreads and their places about the centre, light-weighted
    vec4 a = vec4(0.0);
    vec2 b = vec2(0.0);
    for (int jj = lo.y; jj < hi.y; jj++) for (int ii = lo.x; ii < hi.x; ii++) {
        ivec2 r = ivec2(ii, jj);
        vec3 e3 = texelFetch(uSrc, r, 0).rgb;
        float w = e3.r + e3.g + e3.b;
        if (!(w > 0.0)) continue;
        vec4 dc = texelFetch(uCD, r, 0);
        vec4 m1 = vec4(0.0);
        vec2 m2 = vec2(0.0);
        if (first) {                                  // a square of solid angle om: om / 12 along each of its two sides
            w *= dc.w;
            float s2 = dc.w / 12.0;
            m1 = vec4(s2 * (1.0 - dc.x * dc.x), s2 * (1.0 - dc.y * dc.y), s2 * (1.0 - dc.z * dc.z), -s2 * dc.x * dc.y);
            m2 = vec2(-s2 * dc.x * dc.z, -s2 * dc.y * dc.z);
        } else { m1 = texelFetch(uCM1, r, 0); m2 = texelFetch(uCM2, r, 0).xy; }
        vec3 ex = dc.xyz - c0;
        a += w * (m1 + vec4(ex.x * ex.x, ex.y * ex.y, ex.z * ex.z, ex.x * ex.y));
        b += w * (m2 + vec2(ex.x * ex.z, ex.y * ex.z));
        W += w;
    }
    oM1 = W > 0.0 ? a / W : vec4(0.0);
    oM2 = W > 0.0 ? b / W : vec2(0.0);
}
)";
// 0.111.0: the sum is two programs: the finest level's (near table, flat ratios) and the coarser levels' (second-order spread). Each holds its own code only, and
// declares its own textures only: glslang gives a texture that is never read binding 0, another one's place
static const char* const kGlareFinePart = R"(
#define GLARE_FINE 1
)";
static const char* const kGlareCoarsePart = R"(
#define GLARE_FINE 0
)";
static const char* const kGlareSumPart = R"(
const bool fine = GLARE_FINE == 1;
out vec4 fragColor;
uniform sampler2D uE;                                 // this level: light x solid angle (.a: has light), directions, spreads (0.111.0: the finest: the mean light, uD.w the solid angle, uM2 the near table's place)
uniform sampler2D uD;
uniform sampler2D uM2;
uniform sampler2D uPS;                                // the level above's veil at its 3 x 3 points per block
uniform sampler2D uPE;                                // 0.100.3: the level above's light (.a: a child has light)
uniform int uTop;                                     // 1: the top level (every block a source; no level above)
const int kNear = 2, kCorrR = 11, kNf = 9, kNp = 16;
const float kFmin = 0.05;
#if GLARE_FINE == 1
uniform sampler2D uNear;                              // light.cpp's near weights (kNf x kNp x 5 x 5, one row)
uniform sampler2D uCorr;                              // light.cpp's flat ratios (23 x 23, from -11)
float nearWeight(float u, float v, int di, int dj) {    // light.cpp nearWeight (0.100.3: u, v made once a block: kGlareGeoPart)
    int i0 = min(int(u), kNf - 2), j0 = int(v) % kNp, j1 = (j0 + 1) % kNp;
    float fu = u - float(i0), fv = v - floor(v);
    int o = (dj + kNear) * 5 + (di + kNear);
    float w00 = texelFetch(uNear, ivec2((i0 * kNp + j0) * 25 + o, 0), 0).r, w01 = texelFetch(uNear, ivec2((i0 * kNp + j1) * 25 + o, 0), 0).r;
    float w10 = texelFetch(uNear, ivec2(((i0 + 1) * kNp + j0) * 25 + o, 0), 0).r, w11 = texelFetch(uNear, ivec2(((i0 + 1) * kNp + j1) * 25 + o, 0), 0).r;
    return (1.0 - fu) * ((1.0 - fv) * w00 + fv * w01) + fu * ((1.0 - fv) * w10 + fv * w11);
}
#else
uniform sampler2D uM1;
float psiSpread(vec3 t, vec3 c, vec4 m1, vec2 m2) {   // light.cpp psiSpread: Psi at the light's centre plus the second-order term of its spread
    float th = angleDeg(t, c), w = psf(th);
    if (!(w > 0.0) || !(m1.x + m1.y + m1.z > 0.0)) return w;
    vec3 r = t - dot(t, c) * c;
    float rn = length(r);
    if (!(rn > 0.0)) return w;
    r /= rn;
    float d2r = 1.0 / (kDegG * kDegG);
    float mrr = (m1.x * r.x * r.x + m1.y * r.y * r.y + m1.z * r.z * r.z + 2.0 * (m1.w * r.x * r.y + m2.x * r.x * r.z + m2.y * r.y * r.z)) * d2r;
    float mtt = (m1.x + m1.y + m1.z) * d2r - mrr;
    float a = uEye.x / 62.5, a4 = 1.0 + a * a * a * a, u = 1.0 / th, u2 = u * u;   // light.cpp psiDerivs (0.100.3: by one reciprocal)
    float d1 = u2 * (-30.0 * u2 + (-10.0 * u - 0.1 * uEye.y) * a4);
    float d2 = u2 * u * (120.0 * u2 + (30.0 * u + 0.2 * uEye.y) * a4);
    return max(0.0, w + 0.5 * (d2 * mrr + d1 * u * mtt));
}
#endif
void main() {
    ivec2 t = ivec2(gl_FragCoord.xy);
#if GLARE_FINE == 1
    ivec2 q = t;
#else
    ivec2 q = t / 3, k = t - 3 * q;
#endif
    vec3 S = vec3(0.0);
    if (uTop == 0) {                                  // 0.129.1 (A1-B): exact equispaced Lagrange quadratic weights on parent's 3 x 3 nodes
        ivec2 pq = q / 4;
        ivec2 c = q - 4 * pq;
        int fullP = 4 * uF * uB;
        float zx = 0.0, zy = 0.0;
        if ((pq.x + 1) * fullP <= uSize.x) {
#if GLARE_FINE == 1
            zx = (float(c.x) - 1.5) * (2.0 / 3.0);
#else
            zx = float(8 * c.x + 3 * k.x - 15) * (1.0 / 12.0);
#endif
        } else {
            ivec2 psx = spanOf(pq.x, 4 * uF, uSize.x);
            ivec2 sx = spanOf(q.x, uF, uSize.x);
            float lx = float(psx.y - psx.x);
#if GLARE_FINE == 1
            float px = 0.5 * float(sx.x + sx.y);
#else
            float fr[3] = float[3](0.125, 0.5, 0.875);
            float px = float(sx.x) + float(sx.y - sx.x) * fr[k.x];
#endif
            zx = (px - (float(psx.x) + 0.5 * lx)) / (0.375 * lx);
        }
        if ((pq.y + 1) * fullP <= uSize.y) {
#if GLARE_FINE == 1
            zy = (float(c.y) - 1.5) * (2.0 / 3.0);
#else
            zy = float(8 * c.y + 3 * k.y - 15) * (1.0 / 12.0);
#endif
        } else {
            ivec2 psy = spanOf(pq.y, 4 * uF, uSize.y);
            ivec2 sy = spanOf(q.y, uF, uSize.y);
            float ly = float(psy.y - psy.x);
#if GLARE_FINE == 1
            float py = 0.5 * float(sy.x + sy.y);
#else
            float fr[3] = float[3](0.125, 0.5, 0.875);
            float py = float(sy.x) + float(sy.y - sy.x) * fr[k.y];
#endif
            zy = (py - (float(psy.x) + 0.5 * ly)) / (0.375 * ly);
        }
        vec3 wx = vec3(0.5 * zx * (zx - 1.0), 1.0 - zx * zx, 0.5 * zx * (zx + 1.0));
        vec3 wy = vec3(0.5 * zy * (zy - 1.0), 1.0 - zy * zy, 0.5 * zy * (zy + 1.0));
        ivec2 pb = 3 * pq;
        for (int my = 0; my < 3; my++) {
            vec3 row = wx.x * texelFetch(uPS, pb + ivec2(0, my), 0).rgb
                     + wx.y * texelFetch(uPS, pb + ivec2(1, my), 0).rgb
                     + wx.z * texelFetch(uPS, pb + ivec2(2, my), 0).rgb;
            S += wy[my] * row;
        }
        S = max(S, vec3(0.0));
    }
    ivec2 a0 = ivec2(0), a1 = uN - 1;                 // the sources: all at the top; else the parent's neighbours' children
    if (uTop == 0) { a0 = max(ivec2(0), (q / 4 - kNear) * 4); a1 = min(uN - 1, (q / 4 + kNear) * 4 + 3); }
    // 0.100.3: below the top, the sources are the children of at most 5 x 5 parents. A parent without light (the level above's E.a, kGlareLevelPart: any
    // child lit) has 16 dark children, which add nothing: they are skipped as a block. The sum keeps its order (rows, then columns), so the veil is the
    // same to the last bit. At the widest view the finest block is one pixel and most of the 400 sources are dark sky (pc_0.100.3.md)
    int pLit[5] = int[5](0, 0, 0, 0, 0);              // bit (pi - p0.x) of row pj - p0.y: that parent has light
    int anyLit = uTop;
    ivec2 p0 = a0 / 4;
    if (uTop == 0) {
        ivec2 p1 = a1 / 4;
        for (int pj = p0.y; pj <= p1.y; pj++) {
            int row = 0;
            for (int pi = p0.x; pi <= p1.x; pi++)
                if (texelFetch(uPE, ivec2(pi, pj), 0).a > 0.5) row |= 1 << (pi - p0.x);
            pLit[pj - p0.y] = row;
            anyLit |= row;
        }
    }
    if (anyLit == 0) { fragColor = vec4(S, 1.0); return; }
#if GLARE_FINE == 1
    ivec2 sx = spanOf(q.x, 1, uSize.x), sy = spanOf(q.y, 1, uSize.y);
    vec3 d = dirAt(0.5 * float(sx.x + sx.y), 0.5 * float(sy.x + sy.y));
#else
    ivec2 sx = spanOf(q.x, uF, uSize.x), sy = spanOf(q.y, uF, uSize.y);
    float fr[3] = float[3](0.125, 0.5, 0.875);
    float px = float(sx.x) + float(sx.y - sx.x) * fr[k.x];
    float py = float(sy.x) + float(sy.y - sy.x) * fr[k.y];
    vec3 d = dirAt(px, py);
#endif
    vec3 acc = vec3(0.0);
    for (int jj = a0.y; jj <= a1.y; jj++) {
        int rowLit = uTop == 0 ? pLit[jj / 4 - p0.y] : 1;
        if (rowLit == 0) { jj = min(a1.y, (jj / 4) * 4 + 3); continue; }
        for (int ii = a0.x; ii <= a1.x; ii++) {
            if (uTop == 0 && (rowLit & (1 << (ii / 4 - p0.x))) == 0) { ii = min(a1.x, (ii / 4) * 4 + 3); continue; }
            int di = q.x - ii, dj = q.y - jj, cd = max(abs(di), abs(dj));
            if (cd <= kNear) continue;                // near pairs belong to a finer level (the finest has them below, the block itself too)
            ivec2 r = ivec2(ii, jj);
            vec4 e = texelFetch(uE, r, 0);
            if (!(e.r > 0.0 || e.g > 0.0 || e.b > 0.0)) continue;
            vec4 dr = texelFetch(uD, r, 0);
            if (fine) e.rgb *= dr.w;
#if GLARE_FINE == 1
            float w = psf(angleDeg(d, dr.xyz)) * (cd <= kCorrR ? texelFetch(uCorr, ivec2(di + kCorrR, dj + kCorrR), 0).r : 1.0);
#else
            float w = psiSpread(d, dr.xyz, texelFetch(uM1, r, 0), texelFetch(uM2, r, 0).xy);
#endif
            if (w <= 0.0) continue;
            acc += w * e.rgb;
        }
    }
    // 0.111.0: the finest level's near sources in a loop of their own, each by its own local map. In the loop above neighbouring pixels reached them at
    // different steps, and the card ran the near table's four reads for all of them at each
#if GLARE_FINE == 1
    {
        ivec2 n0 = max(ivec2(0), q - kNear), n1 = min(uN - 1, q + kNear);
        for (int jj = n0.y; jj <= n1.y; jj++)
            for (int ii = n0.x; ii <= n1.x; ii++) {
                ivec2 r = ivec2(ii, jj);
                vec3 e = texelFetch(uE, r, 0).rgb;
                if (!(e.r > 0.0 || e.g > 0.0 || e.b > 0.0)) continue;
                vec2 uv = texelFetch(uM2, r, 0).xy;
                acc += nearWeight(uv.x, uv.y, q.x - ii, q.y - jj) * texelFetch(uD, r, 0).w * e;
            }
    }
#endif
    fragColor = vec4(S + acc, 1.0);
}
)";

// ---- compute shaders (GLSL 430 core text, built for Vulkan) ----
// The colour group of every dot of a superposition or of a cloud jump, worked out on the GPU from the amplitudes stored with each dot when it was made. One kernel, two modes (uMode).
// Each function is a direct port of its C++ twin, named in its comment; the C++ functions stay the reference (tests/vk_compare.cpp counts every dot that differs, and each must be within
// float rounding of a threshold). The result is 8 bits per dot (255 = not shown, else the phase bin 0..23, or 0 / 1 for Sign), four dots to a 32-bit word, read back by the CPU.
static const char* const kGroupsCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer AmpsA { vec4 ampA[]; };     // superposition: (A.re, A.im, B.re, B.im) of each dot (AtomState::sa); jump: the old dots (jA)
layout(std430, binding = 1) readonly buffer AmpsB { vec4 ampB[]; };     // jump: the new dots (jB)
layout(std430, binding = 2) writeonly buffer Groups { uint groups[]; };
uniform int uMode;      // 0: a superposition, 1: a cloud jump, 2 (0.114.0): the Rabi mode's density matrix (the superposition's amplitudes)
uniform int uCount;     // dots to do (a jump: both populations, 2 jn)
uniform int uJn;        // a jump: dots in each population
uniform vec4 uP0;       // superposition: a, b, exp(-i theta) re, im.  jump: the two shares.  Rabi: the pure part's a, b, exp(-i phi) re, im
uniform vec4 uP1;       // Rabi: the pure part's weight r, the mixed part's odds inc, 0, 0
uniform int uFlags;     // bit 0: the two states overlap (a superposition that does not beat); bit 1: Wheel colours (else Sign)

vec2 cmul(vec2 p, vec2 q) { return vec2(p.x * q.x - p.y * q.y, p.x * q.y + p.y * q.x); }

// port of atom::phaseBin() in src/atom/phase_wheel.h (kPhaseBins = 24, bin 0 centred on phase 0): t = fmod(arg / 2 pi + 0.5 / 24, 1), negative t + 1, min(23, int(t * 24))
int phaseBin(float arg) {
    float t = arg / 6.28318530717958647692 + 0.5 / 24.0;
    t = t - trunc(t);
    if (t < 0.0) t += 1.0;
    return min(23, int(t * 24.0));
}

// 64-bit arithmetic on (low, high) pairs of 32-bit words, for the lab's splitmix64
uvec2 mul64(uvec2 a, uvec2 b) { uint hi, lo; umulExtended(a.x, b.x, hi, lo); return uvec2(lo, hi + a.x * b.y + a.y * b.x); }
uvec2 add64(uvec2 a, uvec2 b) { uint c; uint lo = uaddCarry(a.x, b.x, c); return uvec2(lo, a.y + b.y + c); }
uvec2 xorShift(uvec2 z, int n) {        // z ^ (z >> n), 0 < n < 64
    uvec2 s = n >= 32 ? uvec2(z.y >> (n - 32), 0u) : uvec2((z.x >> n) | (z.y << (32 - n)), z.y >> n);
    return z ^ s;
}
// port of the fixed random number of a dot: splitmix64 of seed * 0x9E3779B97F4A7C15 + 0x632BE59BD9B4E019 (atom_sim.cpp: superShown and jumpUniform, which finish
// double(z >> 11) / 2^53). Here the top 24 bits of z (z >> 40), plus half a step, over 2^24: within 3e-8 of the 53-bit number.
float uniform01(uvec2 seed) {
    uvec2 z = add64(mul64(seed, uvec2(0x7F4A7C15u, 0x9E3779B9u)), uvec2(0xD9B4E019u, 0x632BE59Bu));
    z = mul64(xorShift(z, 30), uvec2(0x1CE4E5B9u, 0xBF58476Du));
    z = mul64(xorShift(z, 27), uvec2(0x133111EBu, 0x94D049BBu));
    z = xorShift(z, 31);
    return (float(z.y >> 8) + 0.5) / 16777216.0;
}

// port of AtomLab::superGroup(i, theta) = superShown + phaseBin(superPhase) in src/atom/atom_sim.cpp
uint superGroup(uint i) {
    vec2 A = ampA[i].xy, B = ampA[i].zw;
    vec2 c = uP0.x * A + uP0.y * cmul(B, uP0.zw);                        // a A + b B e^(-i theta)
    if ((uFlags & 1) != 0) {                                             // overlapping states: static, every dot with a nonzero wave is shown
        vec2 s = uP0.x * A + uP0.y * B;
        if (!(dot(s, s) > 0.0)) return 255u;
    } else {                                                             // orthogonal: shown with the odds |c|^2 / q, q = (|A|^2 + |B|^2) / 2, against the dot's fixed random number (exact thinning)
        float q = 0.5 * (dot(A, A) + dot(B, B));
        if (!(q > 0.0)) return 255u;
        float w = dot(c, c) / q;
        if (!(uniform01(uvec2(i, 0u)) < w * 0.5)) return 255u;
    }
    float ph = (c.x == 0.0 && c.y == 0.0) ? 0.0 : atan(c.y, c.x);
    return uint(phaseBin(ph));
}

// port of AtomLab::jumpGroups() (0.49.3): an old dot is shown with odds uP0.x, a new one with uP0.y, against the dot's fixed random number (jumpUniform: seed = i + (pop << 40));
// its colour is the phase of its own level's wave (the old level's A at an old dot, the new level's B at a new dot)
uint jumpGroup(uint k) {
    uint pop = k >= uint(uJn) ? 1u : 0u;
    uint i = k - pop * uint(uJn);
    vec4 v = pop == 1u ? ampB[i] : ampA[i];
    vec2 own = pop == 1u ? v.zw : v.xy;
    float f = pop == 1u ? uP0.y : uP0.x;
    if (!(uniform01(uvec2(i, pop << 8)) < f)) return 255u;
    if ((uFlags & 2) != 0) return uint(phaseBin((own.x == 0.0 && own.y == 0.0) ? 0.0 : atan(own.y, own.x)));
    return own.x >= 0.0 ? 0u : 1u;                                                    // Sign: cos(arg) >= 0 is Re >= 0
}

// 0.114.0: port of atom::rabiGroupOf() in src/atom/rabi.cpp: the density matrix rho = r |psi_r><psi_r| + (1 - r) I / 2 at a dot sampled from (|A|^2 + |B|^2) / 2.
// The dot's fixed random number below inc: the mixed part (grey, group 24); below inc + r |c|^2 / (|A|^2 + |B|^2): the pure part, coloured by the phase of c; else not shown.
uint rabiGroup(uint i) {
    vec2 A = ampA[i].xy, B = ampA[i].zw;
    float q = 0.5 * (dot(A, A) + dot(B, B));
    if (!(q > 0.0)) return 255u;
    vec2 c = uP0.x * A + uP0.y * cmul(B, uP0.zw);                        // a A + b B e^(-i phi)
    float w = dot(c, c) / q;
    float u = uniform01(uvec2(i, 0u));
    if (u < uP1.y) return 24u;
    if (!(u < uP1.y + uP1.x * (w * 0.5))) return 255u;
    float ph = (c.x == 0.0 && c.y == 0.0) ? 0.0 : atan(c.y, c.x);
    return uint(phaseBin(ph));
}

void main() {
    uint t = gl_GlobalInvocationID.x;
    if (t >= (uint(uCount) + 3u) / 4u) return;
    uint word = 0u;
    for (uint j = 0u; j < 4u; j++) {
        uint g = 4u * t + j, v = 255u;
        if (g < uint(uCount)) v = uMode == 0 ? superGroup(g) : uMode == 1 ? jumpGroup(g) : rabiGroup(g);
        word |= v << (8u * j);
    }
    groups[t] = word;
}
)";

// ---- 0.13 stage 3: the 90 % outline on the GPU (compute, GLSL 430) ----
// kOutlineDensityCS: |psi|^2 of one state at Z = 1 on a 3D grid (mode 0, the 64^3 outline pass) or on a plane (mode 1, the Slice's contour), a direct port of atom::density and its parts
// (src/atom/atom_core.cpp: radial, angular), in 32-bit floats. The state arrives as a description (render/outline_compute.h, OutlineDensity), made by outlineDensityOf in src/atom/outline.cpp.
static const char* const kOutlineDensityCS = R"(#version 430 core
layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;
layout(std430, binding = 0) writeonly buffer Values { float values[]; };
uniform int uMode;          // 0: the grid (uN^3 cells, index (k uN + j) uN + i for x = i, y = j, z = k), 1: a plane (uN x uN cells, index b uN + a)
uniform int uN;
uniform float uHalf;        // the grid covers [-uHalf, uHalf]; the cell centres are at -uHalf + (i + 1/2) h, h = 2 uHalf / uN
uniform int uHorizontal;    // plane: 1: z = uOffset (a = x, b = y), 0: y = uOffset (a = x, b = z)
uniform float uOffset;
uniform vec4 uLag;          // Laguerre polynomial coefficients lag[0] .. lag[3]
uniform vec2 uLagHi;        // 0.99.4: lag[4], lag[5] (5s, 5p, 6s, 6p, 6d need them; until 0.99.3 the Slice's plane dropped them)
uniform float uNq;          // the principal quantum number n
uniform int uAngRe, uAngIm; // the real angular polynomials of the state (a complex state: Re and Im; a real one: uAngIm unused)
uniform vec2 uCw;           // (c of the Im part, weight): |A|^2 = weight (Re^2 + c^2 Im^2); real orbital: (0, 1), complex state: (c, 1/2)

// port of atom::angular(a, x, y, z) in src/atom/atom_core.cpp (the real cubic harmonics; they hold the r^l factor)
float angularPoly(int a, vec3 p) {
    float x = p.x, y = p.y, z = p.z, r2 = x * x + y * y + z * z;
    switch (a) {
        case 0: return 1.0;
        case 1: return x;
        case 2: return y;
        case 3: return z;
        case 4: return 3.0 * z * z - r2;
        case 5: return x * z;
        case 6: return y * z;
        case 7: return x * y;
        case 8: return x * x - y * y;
        case 9: return z * (5.0 * z * z - 3.0 * r2);
        case 10: return x * (5.0 * z * z - r2);
        case 11: return y * (5.0 * z * z - r2);
        case 12: return x * y * z;
        case 13: return z * (x * x - y * y);
        case 14: return x * (x * x - 3.0 * y * y);
        default: return y * (3.0 * x * x - y * y);
    }
}

// port of atom::density(orb, 1, x, y, z) = |psi|^2 at Z = 1: atom::radial (Horner on the Laguerre coefficients, times e^(-r/n); the sign is squared away) times the angular part.
// A real orbital: (R A)^2. A complex state (Re + i c Im) / sqrt(2): R^2 (Re^2 + c^2 Im^2) / 2, which is |atom::psiComplex|^2.
float density(vec3 p) {
    float r = length(p);
    float q = 2.0 * r / uNq;
    float L = ((((uLagHi.y * q + uLagHi.x) * q + uLag.w) * q + uLag.z) * q + uLag.y) * q + uLag.x;
    float R = L * exp(-r / uNq);
    float A = angularPoly(uAngRe, p), B = uCw.x != 0.0 ? angularPoly(uAngIm, p) : 0.0;
    return R * R * uCw.y * (A * A + uCw.x * uCw.x * B * B);
}

void main() {
    ivec3 g = ivec3(gl_GlobalInvocationID);
    float h = 2.0 * uHalf / float(uN);
    if (uMode == 0) {
        if (g.x >= uN || g.y >= uN || g.z >= uN) return;
        vec3 p = vec3(-uHalf + (float(g.x) + 0.5) * h, -uHalf + (float(g.y) + 0.5) * h, -uHalf + (float(g.z) + 0.5) * h);
        values[(g.z * uN + g.y) * uN + g.x] = density(p);
    } else {
        if (g.x >= uN || g.y >= uN || g.z != 0) return;
        float u = -uHalf + (float(g.x) + 0.5) * h, v = -uHalf + (float(g.y) + 0.5) * h;
        values[g.y * uN + g.x] = density(uHorizontal != 0 ? vec3(u, v, uOffset) : vec3(u, uOffset, v));
    }
}
)";

// kOutlineLevelCS: the 90 % level, with no sort. ONE work group of 1024 threads bisects over the bit patterns of the (non-negative) float cell values: for each candidate level t it adds up value * scale over
// the cells with value >= t (every thread a stride of the grid, then a tree sum in shared memory), and keeps the largest t whose sum is still >= target. 31 halvings of the 31-bit range find it exactly:
// it is the value of a cell, the same cell the CPU's sort-and-add (atom::outlineLevelCpu) stops at (up to the float sum). 31 passes over 262,144 cells in one work group: a few tenths of a millisecond,
// against the 17 ms of the CPU's sort. Result: [0] the level (float bits), [1] the probability enclosed at that level (float bits).
static const char* const kOutlineLevelCS = R"(#version 430 core
layout(local_size_x = 1024) in;
layout(std430, binding = 0) readonly buffer Grid { float grid[]; };
layout(std430, binding = 1) writeonly buffer Level { uint result[2]; };
uniform int uCount;         // cells in the grid
uniform float uScale;       // dV / norm: a cell's share of the probability is value * uScale
uniform float uTarget;      // 0.9
shared float part[1024];
shared uint sLo, sHi;

// the probability enclosed by the cells whose value, as float bits, is >= key (all threads get the same answer)
float massAbove(uint key) {
    uint tid = gl_LocalInvocationIndex;
    float s = 0.0;
    for (uint i = tid; i < uint(uCount); i += 1024u) { float v = grid[i]; if (floatBitsToUint(v) >= key) s += v * uScale; }
    part[tid] = s;
    memoryBarrierShared(); barrier();
    for (uint stride = 512u; stride > 0u; stride >>= 1) {
        if (tid < stride) part[tid] += part[tid + stride];
        memoryBarrierShared(); barrier();
    }
    float total = part[0];
    memoryBarrierShared(); barrier();
    return total;
}

void main() {
    uint tid = gl_LocalInvocationIndex;
    if (tid == 0u) { sLo = 0u; sHi = 0x7F800000u; }                         // lo: encloses >= target (everything), hi: +infinity, encloses nothing
    memoryBarrierShared(); barrier();
    for (int it = 0; it < 32; it++) {
        uint lo = sLo, hi = sHi;
        if (hi - lo <= 1u) break;
        uint mid = lo + (hi - lo) / 2u;
        float m = massAbove(mid);
        if (tid == 0u) { if (m >= uTarget) sLo = mid; else sHi = mid; }
        memoryBarrierShared(); barrier();
    }
    uint key = sLo;
    float enclosed = massAbove(key);
    if (tid == 0u) { result[0] = key; result[1] = floatBitsToUint(enclosed); }
}
)";

// ---- the chart of nuclides' retained mesh (0.13 stage 4 part B) ----
// Draws a mesh made once (render/mesh.h) in the chart's world coordinates: the same projection as atom::ChartProjection::map (chart_view.cpp), from uniforms. Triangle vertices are projected;
// a line vertex is two end points, projected, pushed half a point out along the line's screen normal (as Renderer2D::line does: nx = -dy / len * w / 2, with w = 1). The side faces of a block
// are dropped when the chart is flat or the block is too low to show them (ChartScene::build: sides = !flat && H sin(pitch) > 0.05). The fragment shader is kFragmentShader's flat colour (mode 0).
static const char* const kChartVS = R"(#version 330 core
layout(location = 0) in vec3 aP0;
layout(location = 1) in vec3 aP1;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aMisc;          // corner, height
uniform vec2 uSize;
uniform vec4 uRot;                           // cos(yaw), sin(yaw), cos(pitch), sin(pitch)
uniform vec4 uCen;                           // cx, cy, K, fx   (the grid's centre, the scale, the fitted centre x)
uniform vec4 uFit;                           // fy, identity, flat, 0
out vec2 vUV;
out vec4 vColor;
out vec4 vParam;
// twin: atom::ChartProjection::map (chart_view.cpp)
vec2 projectPt(vec3 w) {
    if (uFit.y > 0.5) return w.xy;
    vec2 r;
    if (uFit.z > 0.5) r = w.xy;
    else {
        float u = w.x - uCen.x, v = w.y - uCen.y;
        float x = u * uRot.x - v * uRot.y, y = u * uRot.y + v * uRot.x;
        r = vec2(uCen.x + x, uCen.y + (y * uRot.z - w.z * uRot.w));
    }
    return vec2(uCen.w + uCen.z * (r.x - uCen.x), uFit.x + uCen.z * (r.y - uCen.y));
}
void main() {
    vUV = vec2(0.0); vColor = aColor; vParam = vec4(0.0);
    bool cull = aMisc.y >= 0.0 && (uFit.z > 0.5 || aMisc.y * uRot.w <= 0.05);
    vec2 s;
    if (aMisc.x < 0.0) s = projectPt(aP0);
    else {
        vec2 s0 = projectPt(aP0), s1 = projectPt(aP1);
        vec2 d = s1 - s0;
        float len = length(d);
        float side = aMisc.x >= 1.5 ? -1.0 : 1.0;
        vec2 n = len > 1e-9 ? vec2(-d.y, d.x) / len * 0.5 : vec2(0.0);
        s = (mod(aMisc.x, 2.0) > 0.5 ? s1 : s0) + side * n;
        if (len < 1e-9) cull = true;
    }
    gl_Position = cull ? vec4(2.0, 2.0, 0.0, 1.0) : vec4(s.x / uSize.x * 2.0 - 1.0, 1.0 - s.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

// ---- the Orbit Lab's belt rocks (0.13 stage 4 part A) ----
// One thread a rock: its place on its Kepler ellipse and on the picture. Each part is a direct port of its C++ twin (orbit/belts.cpp, orbit/belts.h), named in its comment; the C++ functions stay
// the reference (tests/vk_compare.cpp compares every rock of scenes 1 and 6 with them). Times and angles that grow without limit are DOUBLE (GLSL 4.00 double precision): M = M0 + n t is formed and
// brought into -pi..pi in double. 0.111.0: the Kepler equation starts in float and is finished in double, and so is the position (until 0.110.3 float, with the driver's sine and cosine).
static const char* const kRocksCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Elements { float el[]; };          // 12 floats a rock: M0, a (AU), e, libC, libS, P (3), Q (3), 0; a still rock: x, y, z (m) in the P slots
layout(std430, binding = 1) readonly buffer MeanMotion { double nn[]; };       // rad/s, one a rock (orbit::beltMeanMotion, made on the CPU in double)
layout(std430, binding = 2) writeonly buffer Positions { float pos[]; };       // x, y on the picture, points, two floats a rock
uniform int uCount;
uniform int uStatic;                                                           // 1: the Oort cloud, positions that never move
uniform int uD3;                                                               // 1: the 3D view (mild perspective)
uniform vec2 uT;                                                               // the simulated time t = double(uT.x) + double(uT.y) seconds (hi + lo: exact)
uniform dvec2 uLib;                                                            // 0.121.0: sin and cos of nu t (orbit::trojanLibPhase), made on the CPU in double
// 0.49.2: the camera in DOUBLE, and the projection below in double: in float, D - depth cancelled for dots far off the picture (the Oort cloud: depth up to 1.5e16 m),
// which put them up to 4e-3 of their coordinate from the CPU's place. Now only the rock's own float position and the final float store round.
// 0.75.0: the pinhole camera (orbit/camera.h ViewCam::proj): 2D (sx, sy) the barycentre's place; 3D (sx, sy) the principal point
uniform dvec4 uBc;                                                             // the barycentre, m; w: the near plane (m)
uniform dvec4 uCam;                                                            // ca, sa, cb, sb
uniform dvec4 uView;                                                           // px (points per metre), sx, sy (points), d (m)
uniform dvec4 uOff;                                                            // cd (m), lx, ly (m: the camera's axis), F (points: the focal length)
const float PI = 3.14159265358979;

// twin: orbit::solveKepler (belts.cpp). M is already in -pi..pi. At least 3 steps, stopped when a step moves E by less than 5e-7 (one float step: E is below 3.2, its spacing 2.4e-7),
// at most 20 (a float cannot go below its own rounding for e near 1, so the limit keeps the loop finite). The C++ twin's bisection safety net is not ported: from +-pi, Newton's method
// does not run away for any e < 1 (it is the start the C++ uses for e > 0.8).
float solveKepler(float e, float M) {
    float E = e > 0.8 ? (M < 0.0 ? -PI : PI) : M + e * sin(M);
    for (int k = 1; k <= 20; k++) {
        float dE = (M - (E - e * sin(E))) / (1.0 - e * cos(E));
        E += dE;
        if (k >= 3 && abs(dE) < 5e-7) break;
    }
    return E;
}

// 0.111.0: sine and cosine in double, |x| up to a few turns (as kKerrTableCS dsincos: reduced by pi/2 in two parts, then Taylor's series to x^17 and x^18).
// GLSL has no double ones, and leaves the float ones' precision to the driver: the Radeon's put 2012 DR30 (e = 0.985) 0.0058 points off, llvmpipe's 0.0036.
void dsincos(double x, out double s, out double c) {
    double k = floor(x * 0.6366197723675814LF + 0.5LF);
    double r = (x - k * 1.5707963267948966LF) - k * 6.123233995736766e-17LF, z = r * r;
    double ps = r + r * z * (-0.16666666666666666LF + z * (0.008333333333333333LF + z * (-0.0001984126984126984LF + z * (2.7557319223985893e-06LF
                + z * (-2.505210838544172e-08LF + z * (1.6059043836821613e-10LF + z * (-7.647163731819816e-13LF + z * 2.8114572543455206e-15LF)))))));
    double pc = 1.0LF + z * (-0.5LF + z * (0.041666666666666664LF + z * (-0.001388888888888889LF + z * (2.48015873015873e-05LF + z * (-2.755731922398589e-07LF
                + z * (2.08767569878681e-09LF + z * (-1.1470745597729725e-11LF + z * (4.779477332387385e-14LF + z * -1.5619206968586225e-16LF))))))));
    int n = int(k - 4.0LF * floor(k * 0.25LF));
    if (n == 0) { s = ps; c = pc; } else if (n == 1) { s = pc; c = -ps; } else if (n == 2) { s = -ps; c = -pc; } else { s = -pc; c = ps; }
}

// twin: orbit::beltPoint (belts.cpp): a point on the ellipse, in the ecliptic (m, Sun at the origin). 0.111.0: the float Newton only starts the double one,
// whose steps double the digits (orbit::solveKepler stops at 1e-9 too); the place is then the CPU's but for its last rounding.
dvec3 rockPoint(uint i) {
    uint b = i * 12u;
    if (uStatic != 0) return dvec3(el[b + 5u], el[b + 6u], el[b + 7u]);
    double t = double(uT.x) + double(uT.y);
    double M = double(el[b]) + nn[i] * t;                                      // M = M0 + n t (double: t reaches 1e11 s and more)
    if (el[b + 3u] != 0.0 || el[b + 4u] != 0.0) M += double(el[b + 3u]) * uLib.x + double(el[b + 4u]) * uLib.y;   // the Trojans' libration about L4 or L5 (belts.h, 0.121.0)
    const double TWO_PI = 6.283185307179586LF;
    M -= TWO_PI * floor(M / TWO_PI + 0.5LF);                                   // -pi .. pi, in double
    float e = el[b + 2u];
    double ed = double(e), E = double(solveKepler(e, float(M))), sE = 0.0LF, cE = 1.0LF;
    for (int k = 0; k < 12; k++) {
        dsincos(E, sE, cE);
        double dE = (M - (E - ed * sE)) / (1.0LF - ed * cE);
        E += dE;
        if (abs(dE) < 1.0e-9LF) break;
    }
    dsincos(E, sE, cE);
    double a = double(el[b + 1u]) * 1.495978707e11LF;                          // units::kAU, the IAU astronomical unit, m
    double xp = a * (cE - ed), yp = a * sqrt(1.0LF - ed * ed) * sE;
    vec3 P = vec3(el[b + 5u], el[b + 6u], el[b + 7u]), Q = vec3(el[b + 8u], el[b + 9u], el[b + 10u]);
    return xp * dvec3(P) + yp * dvec3(Q);
}

// twin: orbit::beltScreen (belts.cpp), the camera of OrbitView::draw (orbit/camera.h ViewCam::proj); behind the camera: -1e9, -1e9 (off the picture)
vec2 screenOf(dvec3 pf) {
    dvec3 p = pf - uBc.xyz;
    double ca = uCam.x, sa = uCam.y, cb = uCam.z, sb = uCam.w;
    double x1 = p.x * ca - p.y * sa, y1 = p.x * sa + p.y * ca, y2 = y1 * cb - p.z * sb, dep = y1 * sb + p.z * cb;
    if (uD3 != 0) {
        double Z = uOff.x + uView.w - dep;
        if (!(Z >= uBc.w)) return vec2(-1.0e9, -1.0e9);
        return vec2(float(uView.y + uOff.w * (x1 - uOff.y) / Z), float(uView.z - uOff.w * (y2 - uOff.z) / Z));
    }
    return vec2(float(uView.y + x1 * uView.x), float(uView.z - y2 * uView.x));
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= uint(uCount)) return;
    vec2 s = screenOf(rockPoint(i));
    pos[2u * i] = s.x; pos[2u * i + 1u] = s.y;
}
)";

// ---- 0.78.0: the comets' dust grains (orbit/comet_tail.h) ----
// One thread a grain: a grain left the nucleus at its release time t0 with the nucleus' velocity and moves on a Kepler orbit around a Sun of GM (1 - beta) GM
// (Finson & Probstein 1968). Each part is a port of its C++ twin, named in its comment (orbit/comet_tail.cpp: stumpff, propagate). The age t - t0 is formed in
// DOUBLE (t reaches 1e4 days and more), in AU and days (the numbers stay near 1). 0.111.0: the orbit too, started in float. The camera part is
// kRocksCS's screenOf. A grain's place is then good to about 1e-6 of its distance from the Sun (tests/vk_compare.cpp measures it against the CPU's double).
static const char* const kGrainsCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Elements { float el[]; };          // 8 floats a grain: r0 (AU), v0 (AU/day), mu (AU^3/day^2; below 0: no grain), alpha (1/AU, CPU double)
layout(std430, binding = 1) readonly buffer Release { double t0[]; };          // the release time, days since J2000 (TDB)
layout(std430, binding = 2) writeonly buffer Positions { float pos[]; };       // x, y on the picture, points, two floats a grain
uniform int uCount;
uniform int uD3;                                                               // 1: the 3D view (the pinhole camera)
uniform vec2 uT;                                                               // the time now = double(uT.x) + double(uT.y) days since J2000 (hi + lo: exact)
uniform dvec4 uBc;                                                             // as kRocksCS: the barycentre, m; w: the near plane (m)
uniform dvec4 uCam;                                                            // ca, sa, cb, sb
uniform dvec4 uView;                                                           // px (points per metre), sx, sy (points), d (m)
uniform dvec4 uOff;                                                            // cd (m), lx, ly (m), F (points)
const double AU = 1.495978707e11LF;                                            // units::kAU, the IAU astronomical unit, m
uniform dvec2 uGrainK;                                                         // 0.121.0: GM of the Sun (AU^3/day^2, tail::gmSunAuDay) and c (AU/day, tail::cAuDay), from the CPU
#define GMS uGrainK.x
#define CAU uGrainK.y

// twin: stumpff (comet_tail.cpp). Near 0 the series (float: up to |z| = 1, where the closed forms lose digits in 1 - cos), else the closed forms.
void stumpff(float z, out float C, out float S) {
    if (abs(z) < 1.0) {
        float c = 0.5, s = 1.0 / 6.0, tc = 0.5, ts = 1.0 / 6.0;
        for (int k = 1; k <= 6; k++) {
            float fk = float(k);
            tc *= -z / ((2.0 * fk + 1.0) * (2.0 * fk + 2.0));
            ts *= -z / ((2.0 * fk + 2.0) * (2.0 * fk + 3.0));
            c += tc; s += ts;
        }
        C = c; S = s;
    } else if (z > 0.0) {
        float q = sqrt(z);
        C = (1.0 - cos(q)) / z; S = (q - sin(q)) / (q * q * q);
    } else {
        float q = sqrt(-z);
        C = (cosh(q) - 1.0) / -z; S = (sinh(q) - q) / (q * q * q);
    }
}

// the universal anomaly chi of a grain of age dt >= 0 in float, the start of grainPoint's double solution. At most 40 Newton steps kept inside the bracket [0, B] (0.98.2, as
// propagate; a hyperbola cut at sqrt(-z) = 40, where cosh and sinh stay finite in float; 0.101.5: alpha precomputed in double in el[b+7] and hi capped at 1e6
// for near-parabolic orbits so bisection cannot overflow x^3 in float32), stopped when a step moves chi by less than 1e-6 of it.
float grainChi(vec3 r0, vec3 v0, float mu, float al, float dt) {                // 0.121.0: the state as arguments (two drifts a grain: the drag's kicks)
    float R0 = length(r0), vr0 = dot(r0, v0) / R0, sm = sqrt(mu);
    float x = sm * dt / R0, C = 0.5, S = 1.0 / 6.0, lo = 0.0;
    float hi = al > 0.0 ? min(sm * dt * al + 2.5 / sqrt(al), sm * dt * al + 1.0e6) : min(40.0 / sqrt(max(-al, 1.0e-30)), 1.0e6);
    if (al < -1.0e-12) {                                       // (the hyperbola's start, as propagate; guarded against tiny |al|)
        float q = -2.0 * mu * al * dt / (dot(r0, v0) + sqrt(-mu / al) * (1.0 - R0 * al));
        if (q > 1.0 && q < 2.0e17) x = sqrt(-1.0 / al) * log(q);   // (log only of a number above 1: below e^40)
    }
    x = clamp(x, lo, hi);
    for (int it = 0; it < 40; it++) {
        float z = al * x * x;
        stumpff(z, C, S);
        float F = R0 * vr0 / sm * x * x * C + (1.0 - al * R0) * x * x * x * S + R0 * x - sm * dt;
        float Fp = R0 * vr0 / sm * x * (1.0 - z * S) + (1.0 - al * R0) * x * x * C + R0;
        if (F < 0.0) lo = x; else hi = x;
        float xn = x - F / Fp;
        if (!(xn > lo && xn < hi)) xn = 0.5 * (lo + hi);       // (outside the bracket: halved)
        float d = xn - x;
        x = xn;
        if (abs(d) <= 1e-6 * max(1.0, abs(x))) break;
    }
    return x;
}

// 0.111.0: Stumpff's functions in double without sine, cosine or their hyperbolic forms, which GLSL has in float only and to the driver's precision: the series at
// z / 4^n (|z| <= 0.1 there, as comet_tail.cpp's), then n doublings of the angle: C(4z) = c1^2 / 2, S(4z) = (C + c0 S) / 4 with c0 = 1 - z C, c1 = 1 - z S
// (from sin 2q = 2 sin q cos q and cos 2q = 1 - 2 sin^2 q).
void dstumpff(double z, out double C, out double S) {
    int n = 0;
    for (; n < 16 && abs(z) > 0.1LF; n++) z *= 0.25LF;
    double c = 0.5LF, s = 1.0LF / 6.0LF, tc = c, ts = s;
    for (int k = 1; k <= 8; k++) {
        double dk = double(k);
        tc *= -z / ((2.0LF * dk + 1.0LF) * (2.0LF * dk + 2.0LF));
        ts *= -z / ((2.0LF * dk + 2.0LF) * (2.0LF * dk + 3.0LF));
        c += tc; s += ts;
    }
    for (int k = 0; k < n; k++) {
        double c0 = 1.0LF - z * c, c1 = 1.0LF - z * s;
        s = (c + c0 * s) * 0.25LF;
        c = 0.5LF * c1 * c1;
        z *= 4.0LF;
    }
    C = c; S = s;
}

// twin: orbit::tail::propagate (comet_tail.cpp), the place only. 0.111.0: the float solution (grainChi) only starts this one: Newton in double inside the same
// bracket. On the owner's Radeon the float one alone put grains of Encke 0.61 and of Hale-Bopp 0.036 points off (its sine and cosine near z = 1 to 40, divided
// by q^3), on llvmpipe 0.001.
void grainDrift(inout dvec3 r0, inout dvec3 v0, double mu, double al, double dt) {   // twin: propagate, place and velocity (0.121.0)
    double R0 = sqrt(dot(r0, r0)), sm = sqrt(mu), sg = dot(r0, v0) / sm;   // sg = R0 vr0 / sqrt(mu)
    double lo = 0.0LF, hi = 1.0e6LF;
    if (al > 0.0LF) hi = min(sm * dt * al + 2.5LF / sqrt(al), sm * dt * al + 1.0e6LF);
    else if (al < 0.0LF) hi = min(40.0LF / sqrt(-al), 1.0e6LF);
    double x = clamp(double(grainChi(vec3(r0), vec3(v0), float(mu), float(al), float(dt))), lo, hi), C = 0.5LF, S = 1.0LF / 6.0LF;
    for (int it = 0; it < 60; it++) {
        double z = al * x * x;
        dstumpff(z, C, S);
        double F = sg * x * x * C + (1.0LF - al * R0) * x * x * x * S + R0 * x - sm * dt;
        double Fp = sg * x * (1.0LF - z * S) + (1.0LF - al * R0) * x * x * C + R0;
        if (F < 0.0LF) lo = x; else hi = x;
        double xn = x - F / Fp;
        if (!(xn > lo && xn < hi)) xn = 0.5LF * (lo + hi);
        double d = xn - x;
        x = xn;
        if (abs(d) <= 1.0e-12LF * max(1.0LF, abs(x))) break;
    }
    dstumpff(al * x * x, C, S);
    dvec3 r = (1.0LF - x * x / R0 * C) * r0 + (dt - x * x * x * S / sm) * v0;
    double Rn = sqrt(dot(r, r));
    v0 = (sm / (Rn * R0) * (al * x * x * x * S - x)) * r0 + (1.0LF - x * x / Rn * C) * v0;
    r0 = r;
}
// twin: orbit::tail::prAccel (comet_tail.cpp): -(beta GM / (c r^2)) ((rdot / r) r + v), AU and days
dvec3 prAccel(dvec3 r, dvec3 v, double beta) {
    double R = sqrt(dot(r, r)), rdot = dot(r, v) / R;
    return (-beta * GMS / (CAU * R * R)) * ((rdot / R) * r + v);
}
// twin: orbit::tail::grainPropagate (comet_tail.cpp), the place only: 0.121.0 the Poynting-Robertson drag's kicks round two exact drifts of half the age
dvec3 grainPoint(uint i, double dt) {
    uint b = i * 8u;
    dvec3 r = dvec3(el[b], el[b + 1u], el[b + 2u]), v = dvec3(el[b + 3u], el[b + 4u], el[b + 5u]);
    double mu = double(el[b + 6u]);
    if (!(mu > 0.0LF)) return r + v * dt;
    double beta = 1.0LF - mu / GMS, h = 0.5LF * dt;
    v += prAccel(r, v, beta) * (0.5LF * h);
    grainDrift(r, v, mu, 2.0LF / sqrt(dot(r, r)) - dot(v, v) / mu, h);
    v += prAccel(r, v, beta) * h;
    grainDrift(r, v, mu, 2.0LF / sqrt(dot(r, r)) - dot(v, v) / mu, h);
    return r;
}

// twin: kRocksCS screenOf (orbit/belts.cpp beltScreen, orbit/camera.h ViewCam::proj); behind the camera: -1e9, -1e9 (off the picture)
vec2 screenOf(dvec3 pm) {
    dvec3 p = pm - uBc.xyz;
    double ca = uCam.x, sa = uCam.y, cb = uCam.z, sb = uCam.w;
    double x1 = p.x * ca - p.y * sa, y1 = p.x * sa + p.y * ca, y2 = y1 * cb - p.z * sb, dep = y1 * sb + p.z * cb;
    if (uD3 != 0) {
        double Z = uOff.x + uView.w - dep;
        if (!(Z >= uBc.w)) return vec2(-1.0e9, -1.0e9);
        return vec2(float(uView.y + uOff.w * (x1 - uOff.y) / Z), float(uView.z - uOff.w * (y2 - uOff.z) / Z));
    }
    return vec2(float(uView.y + x1 * uView.x), float(uView.z - y2 * uView.x));
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= uint(uCount)) return;
    vec2 s = vec2(-1.0e9, -1.0e9);
    if (el[i * 8u + 6u] >= 0.0) {
        double dt = (double(uT.x) + double(uT.y)) - t0[i];                    // the grain's age, days
        s = screenOf(grainPoint(i, dt) * AU);
    }
    pos[2u * i] = s.x; pos[2u * i + 1u] = s.y;
}
)";

static const char* const kKerrTableCS = R"(#version 430 core
// 0.55.6: the spinning hole's light paths on the graphics card (blackhole/spin_card.h): the rays, the step and the stored values of the processor's table
// (geodesic.cpp KerrBL::launch, rhs, ended, farDirection and trace; spin_sky.cpp spinRay and the node's psi; spin.cpp shadowEdge), all in double precision.
// GLSL has no double sine, cosine, arctangent, exponential or logarithm: they are written here (Taylor series after range reduction, the arctangent by Newton
// from the float one) and tested against the processor's. The camera's constants come from the processor (Pa[]), so they are its numbers to the bit.
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer ParB { double Pa[]; };
layout(std430, binding = 1) readonly buffer InB { double In[]; };
layout(std430, binding = 2) buffer EdgeB { double Ed[]; };
layout(std430, binding = 3) writeonly buffer OutB { double Ou[]; };
uniform int uMode;    // 0: edges at azimuths In[i] into Ed[i]; 1: rays at (psi, chi) In[2i], In[2i+1] with the end state; 2: probes (edge Ed[i], azimuth In[i]); 3: nodes; 4: tests
uniform int uN;
uniform int uFirst;
uniform int uNChi;
uniform int uNS;
#define SPA Pa[0]
#define RC Pa[1]
#define THC Pa[2]
#define RTOL Pa[3]
#define ATOL Pa[4]
#define RFAR Pa[5]
#define HZ Pa[6]
#define ALPHA Pa[7]
#define OMEGA Pa[8]
#define VARPI Pa[9]
#define RHO Pa[10]
#define SQD Pa[11]
#define COST Pa[12]
#define SINT Pa[13]
#define TLO Pa[14]
#define THI Pa[15]
#define B1 Pa[16]
#define B2 Pa[17]
#define SLO Pa[18]
#define XC Pa[19]
#define PIO2A Pa[20]
#define PIO2B Pa[21]
#define PIO2C Pa[22]
#define LN2A Pa[23]
#define LN2B Pa[24]
#define PI Pa[25]
#define TWOOPI Pa[26]
#define INVLN2 Pa[27]
#define SQH Pa[28]
#define LN2C Pa[29]
#define MAXSTEPS 200000
#define Z5 double[5](0.0LF, 0.0LF, 0.0LF, 0.0LF, 0.0LF)

void dsincos(double x, out double s, out double c) {
    double k = floor(x * TWOOPI + 0.5LF);
    double r = ((x - k * PIO2A) - k * PIO2B) - k * PIO2C, z = r * r;
    double ps = r + r * z * (-0.16666666666666666LF + z * (0.008333333333333333LF + z * (-0.0001984126984126984LF + z * (2.7557319223985893e-06LF
                + z * (-2.505210838544172e-08LF + z * (1.6059043836821613e-10LF + z * (-7.647163731819816e-13LF + z * 2.8114572543455206e-15LF)))))));
    double pc = 1.0LF + z * (-0.5LF + z * (0.041666666666666664LF + z * (-0.001388888888888889LF + z * (2.48015873015873e-05LF + z * (-2.755731922398589e-07LF
                + z * (2.08767569878681e-09LF + z * (-1.1470745597729725e-11LF + z * (4.779477332387385e-14LF + z * -1.5619206968586225e-16LF))))))));
    int n = int(k - 4.0LF * floor(k * 0.25LF));
    if (n == 0) { s = ps; c = pc; } else if (n == 1) { s = pc; c = -ps; } else if (n == 2) { s = -ps; c = -pc; } else { s = -pc; c = ps; }
}
double dexp(double x) {
    if (x < -745.0LF) return 0.0LF;
    double k = floor(min(x, 709.0LF) * INVLN2 + 0.5LF);
    double r = ((min(x, 709.0LF) - k * LN2A) - k * LN2B) - k * LN2C;
    double p = 1.0LF + r * (1.0LF + r * (0.5LF + r * (0.16666666666666666LF + r * (0.041666666666666664LF + r * (0.008333333333333333LF + r * (0.001388888888888889LF
               + r * (0.0001984126984126984LF + r * (2.48015873015873e-05LF + r * (2.7557319223985893e-06LF + r * (2.755731922398589e-07LF + r * (2.505210838544172e-08LF
               + r * (2.08767569878681e-09LF + r * 1.6059043836821613e-10LF))))))))))));
    return ldexp(p, int(k));
}
double dlog(double x) {
    int e = 0;
    double m = frexp(x, e);
    if (m < SQH) { m = 2.0LF * m; e = e - 1; }
    double f = (m - 1.0LF) / (m + 1.0LF), z = f * f;
    double p = 1.0LF + z * (0.3333333333333333LF + z * (0.2LF + z * (0.14285714285714285LF + z * (0.1111111111111111LF + z * (0.09090909090909091LF + z * (0.07692307692307693LF
               + z * (0.06666666666666667LF + z * (0.058823529411764705LF + z * (0.05263157894736842LF + z * 0.047619047619047616LF)))))))));
    return double(e) * LN2A + (double(e) * LN2B + (double(e) * LN2C + 2.0LF * f * p));
}
double datan2(double y, double x) {
    double m = max(abs(x), abs(y));
    if (m == 0.0LF) return 0.0LF;
    double xs = x / m, ys = y / m, t = double(atan(float(ys), float(xs))), s = 0.0LF, c = 0.0LF;
    for (int it = 0; it < 2; it++) { dsincos(t, s, c); t = t - (xs * s - ys * c) / (xs * c + ys * s); }
    return t;
}
double dacos(double x) { double v = clamp(x, -1.0LF, 1.0LF); return datan2(sqrt((1.0LF - v) * (1.0LF + v)), v); }
double dcbrt(double v) {
    if (v == 0.0LF) return 0.0LF;
    int e = 0;
    double m = frexp(abs(v), e);
    int q = e >= 0 ? e / 3 : -((2 - e) / 3);
    m = ldexp(m, e - 3 * q);
    double y = double(pow(float(m), 0.33333334));
    for (int it = 0; it < 2; it++) y = y - (y * y * y - m) / (3.0LF * y * y);
    y = ldexp(y, q);
    return v < 0.0LF ? -y : y;
}
double dpowm02(double x) { return dexp(-0.2LF * dlog(x)); }   // x^-0.2
double dmax(double a, double b) { return a < b ? b : a; }        // std::max's rule (NaN in b: a)

// KerrBL::launch for a hovering camera looking at (psi, chi) (spin.h lookAt): y = (r, theta, phi, p_r, p_theta) and the constants b, q (J15 (A.11), (A.12))
void launch(double psi, double chi, out double y[5], out double b, out double q) {
    double sp = 0.0LF, cp = 0.0LF, sc = 0.0LF, cc = 0.0LF;
    dsincos(psi, sp, cp); dsincos(chi, sc, cc);
    double nr = cp, nth = -(sp * cc), nph = -(sp * sc);
    double EF = 1.0LF / (ALPHA + OMEGA * VARPI * nph);
    y[0] = RC; y[1] = THC; y[2] = 0.0LF; y[3] = EF * RHO / SQD * nr; y[4] = EF * RHO * nth;
    b = EF * VARPI * nph;
    q = y[4] * y[4] + COST * COST * (b * b / (SINT * SINT) - SPA * SPA);
}
// the ray equations J15 (A.15) (KerrBL::rhs)
void rhs(double b, double q, double y[5], out double dy[5]) {
    double s = 0.0LF, c = 0.0LF;
    dsincos(y[1], s, c);
    double r = y[0], pr = y[3], pt = y[4], a = SPA;
    double rho2 = r * r + a * a * c * c, D = r * r - 2.0LF * r + a * a, dD = 2.0LF * r - 2.0LF;
    double P = r * r + a * a - a * b, Kc = (b - a) * (b - a) + q, R = P * P - D * Kc, dR = 4.0LF * r * P - dD * Kc;
    double Th = q - c * c * (b * b / (s * s) - a * a), dTh = 2.0LF * c * (b * b / (s * s * s) - a * a * s);
    double N = -D * pr * pr - pt * pt + R / D + Th;
    double dNr = -dD * pr * pr + (dR * D - R * dD) / (D * D), drho2t = -2.0LF * a * a * c * s;
    dy[0] = D * pr / rho2;
    dy[1] = pt / rho2;
    dy[2] = (a * P / D + (b - a) + b * c * c / (s * s)) / rho2;
    dy[3] = dNr / (2.0LF * rho2) - N * 2.0LF * r / (2.0LF * rho2 * rho2);
    dy[4] = dTh / (2.0LF * rho2) - N * drho2t / (2.0LF * rho2 * rho2);
}
// one Dormand-Prince 5(4) trial step (geodesic.cpp dpStep)
double dpStep(double b, double q, double y[5], double k1[5], double h, out double yn[5], out double k7[5]) {
    double k2[5] = Z5, k3[5] = Z5, k4[5] = Z5, k5[5] = Z5, k6[5] = Z5, t[5] = Z5;
    for (int i = 0; i < 5; i++) t[i] = y[i] + h * (1.0LF / 5.0LF) * k1[i];
    rhs(b, q, t, k2);
    for (int i = 0; i < 5; i++) t[i] = y[i] + h * ((3.0LF / 40.0LF) * k1[i] + (9.0LF / 40.0LF) * k2[i]);
    rhs(b, q, t, k3);
    for (int i = 0; i < 5; i++) t[i] = y[i] + h * ((44.0LF / 45.0LF) * k1[i] + (-56.0LF / 15.0LF) * k2[i] + (32.0LF / 9.0LF) * k3[i]);
    rhs(b, q, t, k4);
    for (int i = 0; i < 5; i++) t[i] = y[i] + h * ((19372.0LF / 6561.0LF) * k1[i] + (-25360.0LF / 2187.0LF) * k2[i] + (64448.0LF / 6561.0LF) * k3[i] + (-212.0LF / 729.0LF) * k4[i]);
    rhs(b, q, t, k5);
    for (int i = 0; i < 5; i++) t[i] = y[i] + h * ((9017.0LF / 3168.0LF) * k1[i] + (-355.0LF / 33.0LF) * k2[i] + (46732.0LF / 5247.0LF) * k3[i] + (49.0LF / 176.0LF) * k4[i]
                                                   + (-5103.0LF / 18656.0LF) * k5[i]);
    rhs(b, q, t, k6);
    for (int i = 0; i < 5; i++) yn[i] = y[i] + h * ((35.0LF / 384.0LF) * k1[i] + (500.0LF / 1113.0LF) * k3[i] + (125.0LF / 192.0LF) * k4[i] + (-2187.0LF / 6784.0LF) * k5[i]
                                                    + (11.0LF / 84.0LF) * k6[i]);
    rhs(b, q, yn, k7);
    double err = 0.0LF;
    for (int i = 0; i < 5; i++) {
        double e = h * ((71.0LF / 57600.0LF) * k1[i] + (-71.0LF / 16695.0LF) * k3[i] + (71.0LF / 1920.0LF) * k4[i] + (-17253.0LF / 339200.0LF) * k5[i]
                        + (22.0LF / 525.0LF) * k6[i] + (-1.0LF / 40.0LF) * k7[i]);
        double sc = ATOL + RTOL * max(abs(y[i]), abs(yn[i]));
        err = dmax(err, abs(e) / sc);
    }
    // 0.85.3: the same test as isnan(err) || isinf(err), written without them. AMD's Windows shader compiler (RX 9060 XT, driver 8389024) crashed
    // making this shader with isnan and isinf on a double here; this form compiles. !(|x| <= largest double) is true exactly for NaN and +-inf.
    return !(abs(err) <= 1.7976931348623157e308LF) ? 1e30LF : err;
}
double planeOf(double th) { double s = 0.0LF, c = 0.0LF; dsincos(th, s, c); return c; }
// the ray at (psi, chi) followed into its past (geodesic.cpp trace with the equator's crossings) and stored as spinRay stores it: Ou[o] = dir (3), b,
// u (4), the end (1 sky, 2 horizon, 0 lost), steps; with ext the end state y (5) and q follow; 0.95.0, with sl (the table's nodes): the slopes dr/dPsi of
// the first two crossings and u+^(1/2) (spin_sky.cpp crossingSlope: -Delta p_r / (-u- a^2)^(1/2) at the crossing)
void ray(double psi, double chi, int o, bool ext, bool sl) {
    double y[5] = Z5, k1[5] = Z5, yn[5] = Z5, k7[5] = Z5, b = 0.0LF, q = 0.0LF, u[4] = double[4](0.0LF, 0.0LF, 0.0LF, 0.0LF), prc[2] = double[2](0.0LF, 0.0LF);
    launch(psi, chi, y, b, q);
    rhs(b, q, y, k1);
    double h = -0.01LF * RC, dir[3] = double[3](0.0LF, 0.0LF, 0.0LF);
    int found = 0, kind = 0, steps = 0;
    for (int st = 0; st < MAXSTEPS && kind == 0; st++) {
        double err = dpStep(b, q, y, k1, h, yn, k7);
        if (err > 1.0LF) { h = h * dmax(0.2LF, 0.9LF * dpowm02(err)); continue; }
        double p0 = planeOf(y[1]), p1 = planeOf(yn[1]);
        if (found < 4 && (p0 > 0.0LF) != (p1 > 0.0LF)) {
            // (0.55.7: Newton's steps on the crossing and the last trial step at the found hc share one call of dpStep, the same steps in the same order as
            // before: a driver that inlines every call now copies the step's seven ray equations twice instead of three times)
            double hc = h * p0 / (p0 - p1), yc[5] = Z5, kc[5] = Z5;
            bool last = false;
            for (int it = 0; it < 9; it++) {
                dpStep(b, q, y, k1, hc, yc, kc);
                if (last || it == 8) break;
                double s = 0.0LF, c = 0.0LF;
                dsincos(yc[1], s, c);
                double rate = -s * kc[1];
                if (!(rate != 0.0LF)) { last = true; continue; }
                double dh = -c / rate;
                hc = hc + dh;
                if (abs(dh) <= 1e-14LF * abs(h)) last = true;
            }
            u[found] = 1.0LF / yc[0];
            if (found < 2) prc[found] = yc[3];
            found++;
        }
        for (int i = 0; i < 5; i++) { y[i] = yn[i]; k1[i] = k7[i]; }
        steps++;
        double drdz = -k1[0];
        if (y[0] >= RFAR && drdz > 0.0LF) kind = 1;
        else if (y[0] < HZ && drdz < 0.0LF) kind = 2;
        else h = h * (err <= 0.0LF ? 5.0LF : clamp(0.9LF * dpowm02(err), 0.2LF, 5.0LF));
    }
    double re = y[0], th = y[1];
    if (kind == 1) {   // KerrBL::farDirection
        double st = 0.0LF, ct = 0.0LF, sp = 0.0LF, cp = 0.0LF;
        dsincos(th, st, ct); dsincos(y[2], sp, cp);
        double vx = st * cp * k1[0] + ct * cp * (re * k1[1]) + -sp * (re * st * k1[2]);
        double vy = st * sp * k1[0] + ct * sp * (re * k1[1]) + cp * (re * st * k1[2]);
        double vz = ct * k1[0] + -st * (re * k1[1]) + 0.0LF * (re * st * k1[2]);
        double f = -1.0LF / sqrt(vx * vx + vy * vy + vz * vz);
        dir[0] = vx * f; dir[1] = vy * f; dir[2] = vz * f;
    }
    if (found < 4) {   // the first crossing not made, continued smoothly (spinRay)
        double uv = 0.0LF, rest = 0.0LF;
        if (kind == 1) {
            double st = 0.0LF, ct = 0.0LF, sp = 0.0LF, cp = 0.0LF;
            dsincos(th, st, ct); dsincos(y[2], sp, cp);
            double Px = re * st * cp, Py = re * st * sp, Pz = re * ct;
            double muEnd = Px * dir[0] + Py * dir[1] + Pz * dir[2];
            double pz = Pz - dir[2] * muEnd;
            double mu = dir[2] != 0.0LF ? -pz / dir[2] : -1e300LF;
            uv = mu > muEnd ? 1.0LF / mu : -1.0LF / sqrt(mu * mu + 100.0LF);
        } else if (kind == 2) {
            double dthdr = k1[1] / k1[0], delta = dthdr != 0.0LF ? (PI / 2.0LF - th) / dthdr : -1e300LF;
            double z = dmax(delta, -1e3LF) / re, t = dexp(2.0LF * min(z, 0.0LF)), tz = (t - 1.0LF) / (t + 1.0LF);
            uv = delta < 0.0LF ? (1.0LF - tz) / re : 2.0LF / re;
            rest = 2.0LF / re;
        }
        u[found] = uv;
        for (int k = found + 1; k < 4; k++) u[k] = rest;
    }
    Ou[o] = dir[0]; Ou[o + 1] = dir[1]; Ou[o + 2] = dir[2]; Ou[o + 3] = b;
    for (int k = 0; k < 4; k++) Ou[o + 4 + k] = u[k];
    Ou[o + 8] = double(kind); Ou[o + 9] = double(steps);
    if (ext) { for (int i = 0; i < 5; i++) Ou[o + 10 + i] = y[i]; Ou[o + 15] = q; }
    if (sl) {
        double a = SPA, A = a * a - q - b * b, root = sqrt(A * A + 4.0LF * a * a * q);
        double ma2 = A < 0.0LF ? (root - A) * 0.5LF : (A + root > 0.0LF ? 2.0LF * a * a * q / (A + root) : 0.0LF);
        bool typeA = q > 0.0LF && ma2 > 0.0LF;
        double sq = typeA ? sqrt(ma2) : 1.0LF;
        for (int k = 0; k < 2; k++) {
            double r = k < found ? 1.0LF / u[k] : 0.0LF, D = r * r - 2.0LF * r + a * a;
            Ou[o + 10 + k] = typeA && k < found ? -D * prc[k] / sq : 0.0LF;
        }
        Ou[o + 12] = typeA ? sqrt(q / ma2) : 0.0LF;
    }
}
// the closed shadow test (spin.cpp fromHorizonPos, J15 (v)) and the edge by bisection (shadowEdge)
double radialR(double b, double q, double r) { double a = SPA, D = r * r - 2.0LF * r + a * a, P = r * r + a * a - a * b; return P * P - D * ((b - a) * (b - a) + q); }
bool fromHorizon(double psi, double chi) {
    double y[5] = Z5, b = 0.0LF, q = 0.0LF, a = SPA;
    launch(psi, chi, y, b, q);
    if (a == 0.0LF) {
        if (b * b + q < 27.0LF) return y[3] > 0.0LF;
    } else if (B1 < b && b < B2) {
        double lo = TLO, hi = THI, flo = lo * lo * (lo - 3.0LF) + a * a * (lo + 1.0LF) + a * b * (lo - 1.0LF);
        for (int it = 0; it < 200 && hi - lo > 1e-15LF * hi; it++) {
            double mid = 0.5LF * (lo + hi), fm = mid * mid * (mid - 3.0LF) + a * a * (mid + 1.0LF) + a * b * (mid - 1.0LF);
            if ((fm > 0.0LF) == (flo > 0.0LF)) lo = mid; else hi = mid;
        }
        double r = 0.5LF * (lo + hi), d = r - 3.0LF;
        if (q < -r * r * r * (r * d * d - 4.0LF * a * a) / (a * a * (r - 1.0LF) * (r - 1.0LF))) return y[3] > 0.0LF;
    }
    double p = (a * a - b * b - q) / 2.0LF, c = ((b - a) * (b - a) + q) / 2.0LF, t[3] = double[3](0.0LF, 0.0LF, 0.0LF);
    int n = 3;
    if (p == 0.0LF) { t[0] = dcbrt(-c); n = 1; }
    else {
        double disc = c * c / 4.0LF + p * p * p / 27.0LF;
        if (disc > 0.0LF) { double s = sqrt(disc); t[0] = dcbrt(-c / 2.0LF + s) + dcbrt(-c / 2.0LF - s); n = 1; }
        else {
            double m = 2.0LF * sqrt(-p / 3.0LF), th = dacos(clamp(3.0LF * c / (p * m), -1.0LF, 1.0LF)) / 3.0LF;
            for (int k = 0; k < 3; k++) { double s = 0.0LF, cs = 0.0LF; dsincos(th - 2.0LF * PI * double(k) / 3.0LF, s, cs); t[k] = m * cs; }
        }
    }
    for (int i = 0; i < n; i++) if (t[i] > RC && radialR(b, q, t[i]) < 0.0LF) return true;
    return false;
}
double shadowEdge(double chi) {
    double lo = 0.0LF, hi = PI;
    for (int it = 0; it < 80 && hi - lo > 1e-14LF; it++) { double mid = 0.5LF * (lo + hi); if (fromHorizon(mid, chi)) lo = mid; else hi = mid; }
    return 0.5LF * (lo + hi);
}
double sOf(double ax) { return dlog(ax) + ax / XC; }
double absXOf(double s) {   // SpinTable::absXOf
    double x = min(dexp(s), XC * max(s, 1.0LF));
    for (int it = 0; it < 100; it++) {
        double f = dlog(x) + x / XC - s, d = 1.0LF / x + 1.0LF / XC, nx = x - f / d;
        x = nx > 0.0LF ? nx : x / 2.0LF;
        if (abs(f) < 1e-15LF * max(1.0LF, abs(s))) break;
    }
    return x;
}
void main() {
    int k = int(gl_GlobalInvocationID.x);
    if (uMode == 3) {
        int q = uFirst + k;
        if (k >= uN) return;
        int side = q / (uNChi * uNS), i = (q / uNS) % uNChi, j = q % uNS;
        double pe = Ed[i], s = SLO + (sOf(side == 0 ? PI - pe : pe) - SLO) * double(j) / double(uNS - 1), ax = absXOf(s);
        ray(side == 0 ? pe + ax : pe - ax, In[i], 13 * q, false, true);
        return;
    }
    if (k >= uN) return;
    if (uMode == 0) Ed[k] = shadowEdge(In[k]);
    else if (uMode == 1) ray(In[2 * k], In[2 * k + 1], 16 * k, true, false);
    else if (uMode == 2) { double pe = Ed[k]; ray(pe + 1e-4LF * pe, In[k], 10 * k, false, false); }
    else {   // 4: the functions above at x (tests)
        double x = In[k], s = 0.0LF, c = 0.0LF, ax = abs(x) + 1e-300LF;
        dsincos(x, s, c);
        Ou[8 * k] = s; Ou[8 * k + 1] = c; Ou[8 * k + 2] = dexp(x); Ou[8 * k + 3] = dlog(ax);
        Ou[8 * k + 4] = datan2(x, 1.0LF - x); Ou[8 * k + 5] = dacos(x / (1.0LF + abs(x))); Ou[8 * k + 6] = dcbrt(x); Ou[8 * k + 7] = dpowm02(ax);
    }
}
)";

// ---------------------------------------------------------------------------------------------------------------------------------------------------------
// 0.56.0: the spinning hole's sky and disc drawn per pixel by the graphics card from the closed forms (blackhole/kerr_closed.h, elliptic.h) in single
// precision: for each pixel its ray's constants (J15 (A.8)-(A.12), KerrBL::launch), GLa's roots and case (the closed shadow test: J15 (v) decided by the
// roots, as traceClosed decides where a ray goes), the far direction or the horizon, the first four crossings of the disc's plane, then kKerrFS's colour
// rules. No table. Three shaders are made from the pieces below (render/kerr_sky.h; tests/check_shaders.py assembles them the same way, its ASSEMBLED list):
//   kKerrSkyTinyFS (a few lines: the first link), head + kEllipticPart + kKerrSkyMathPart (the elliptic functions alone: the second link and the tests' hook),
//   head + kEllipticPart + kKerrSkyTracePart + kKerrSkyMainPart (the whole).
// SIZE (decision of 0.56.0: the 0.55.6 compute shader was hundreds of kilobytes once a driver had inlined it): every function is called from ONE place, so
// that a driver that inlines everything still holds one copy of each: carlsonRCf in carlsonFJ (R_F and R_J by one duplication: their x, y, z steps are the
// same), carlsonFJ in a loop of two in ellFP (the amplitude, and the complete integral for a reflection), ellFP in the ray's one loop over its sets of
// integrals (kKerrSkyTracePart; 0.95.0: one set per amplitude, up to four R_J in one duplication), amAGM once in each of that loop's iterations (the end's
// and the crossings' amplitudes; 0.95.0: the disc surface's radii). Every loop has a constant bound; no double.
static const char* const kKerrSkyTinyFS = R"(#version 330 core
out vec4 fragColor;
uniform vec4 uValue;
void main() { fragColor = uValue + vec4(gl_FragCoord.xy, 0.0, 0.0); }
)";

static const char* const kKerrSkyHeadPart = R"(#version 330 core
)";

// elliptic.h in single precision. R_C in closed form (elliptic.cpp carlsonRC; its series below |e| < 0.01 here (0.56.2, smaller), to the e^3 term: the next is below 3e-10).
// R_F and R_J by Carlson's duplication together (elliptic.cpp carlsonRF, carlsonRJ; each ends when its arguments are within 4e-3 of their mean: the
// fifth-order series then leaves about 4e-15). ellFP: (F, Pi) or (F, E) for any amplitude in (-pi, pi] given by its sine and cosine (ellFang, ellPiang with
// n > 1 past the pole by G, kerr_closed.cpp's nearR2 for E); nc = 1 - n given (no rounding near n = 1); dv (0.56.2): for n < 1 (Pi - F) / n in place of Pi
// (its R_J term alone: no cancellation for small n). amAGM: the Jacobi amplitude by the AGM (elliptic.cpp
// amAGM; ends when c_N <= 1e-5 a_N since 0.110.3; 0.56.2: am(u + kf K(m)), K from the AGM's own a_N); amAny: also for m < 0 by the transformation of elliptic.h
// (am(K(mu) - u sqrt(kc2) | mu), K(mu) from the same AGM).
static const char* const kEllipticPart = R"(
const float PI = 3.14159265358979;
// 0.95.0: Carlson's stop (was 4e-3). The series ends at degree 5 (R_F: 1 - E2/10 + E3/14 + E2^2/24 - 3 E2 E3/44; R_J: Carlson's C1..C8 form). Its next
// term, of degree 6, is the error to leading order: R_F -5 E2^3/208 + 3 E3^2/104, R_J -E2^3/16 + 3 E3^2/40 + 3 E2 E4/20 (E_k: the elementary symmetric
// functions of the deviations (A - x_i) / A, p counted twice for R_J). With every deviation within eps and their sum 0 (Newton's identities): |E2| <= n eps^2 / 2,
// |E3| <= n eps^3 / 3, |E4| <= (2 E2^2 + n eps^4) / 4 (n = 3 for R_F, 5 for R_J), so |error| <= 0.11 eps^6 (R_F) and 2.8 eps^6 (R_J) of the series' value,
// and the degree-7 rest is a further factor of order eps (measured against mpmath at 50 digits: the error over the degree-6 term 0.98 to 1.02 at eps =
// 0.03). At eps = 0.03: 8e-11 and 2.1e-9, below single precision's rounding (6e-8). Tested: tests/test_blackhole.cpp testCarlsonStop095 (the same steps in
// double against elliptic.cpp) and check_blackhole.py sky (PLBHSKYMATH, this shader within 1e-5).
const float kCarlsonStop = 0.03;
// atan, asin and acos to single precision (the built-in ones have no precision the GLSL specification promises; Mesa's asin is off by 1e-4): atan by
// atan(z) = pi/6 + atan((z sqrt3 - 1) / (z + sqrt3)) down to |z| <= tan(pi/12) and its series to z^11 (the next term below 3e-9); asin from it
float atan1(float t) {
    float z = abs(t);
    bool inv = z > 1.0;
    if (inv) z = 1.0 / z;
    bool red = z > 0.26794919;
    float w = red ? (z * 1.7320508 - 1.0) / (z + 1.7320508) : z, w2 = w * w;
    float r = w * (1.0 - w2 * (1.0 / 3.0 - w2 * (0.2 - w2 * (1.0 / 7.0 - w2 * (1.0 / 9.0 - w2 / 11.0)))));
    if (red) r += 0.52359878;
    if (inv) r = 1.5707963 - r;
    return t < 0.0 ? -r : r;
}
float atanS(float y, float x) {                       // (0.95.0: atan1 once, the same values: the size limit, tests/check_shaders.py)
    float t = x != 0.0 ? atan1(y / x) : 0.0;
    if (x > 0.0) return t;
    if (x < 0.0) return y >= 0.0 ? t + PI : t - PI;
    return y > 0.0 ? 0.5 * PI : (y < 0.0 ? -0.5 * PI : 0.0);
}
float atanS(float t) { return atan1(t); }
float asinS(float x) { float c = sqrt(max((1.0 - x) * (1.0 + x), 0.0)); return 2.0 * atan1(x / (1.0 + c)); }
float cbrtS(float x) { return x < 0.0 ? -pow(-x, 1.0 / 3.0) : pow(x, 1.0 / 3.0); }
float carlsonRCf(float x, float y) {
    float e = (y - x) / y;
    if (abs(e) < 0.01) return (1.0 + e * (1.0 / 6.0 + e * (3.0 / 40.0 + e * (5.0 / 112.0)))) / sqrt(y);
    if (x < y) return x > 0.0 ? atanS(sqrt((y - x) / x)) / sqrt(y - x) : 1.5707963 / sqrt(y);
    float z = sqrt((x - y) / x);
    return 0.5 * log((1.0 + z) * (1.0 + z) * x / y) / sqrt(x - y);
}
// 0.95.0: R_F(x, y, z) and R_J(x, y, z, p_i) for the nJ values p_i (up to four) by ONE duplication: x, y, z take the same steps for every R_J of the same
// amplitude (Carlson 1995, the algorithms of R_F and R_J; the steps of each p_i and its sum of R_C as before). Each stops on its own at kCarlsonStop
// (kEllipticPart's comment above: the bound).
// 0.110.3: nS (a constant at every call): the slots the call can use at all, nJ <= nS. The loops stop there, so a copy of these functions keeps no
// registers for slots its sets never ask for (each slot is its p, its sum, its result and its flag, alive through the whole duplication)
float carlsonFJ(float x0, float y0, float z0, vec4 p0, int nJ, const int nS, out vec4 rj) {
    float x = x0, y = y0, z = z0, fac = 1.0, rf = 0.0;
    vec4 p = p0, sum = vec4(0.0);
    rj = vec4(0.0);
    bool hasF = false;
    bvec4 has = bvec4(nJ <= 0, nJ <= 1, nJ <= 2, nJ <= 3);
    for (int it = 0; it < 32; it++) {
        if (!hasF) {
            float A = (x + y + z) / 3.0, dx = (A - x) / A, dy = (A - y) / A, dz = (A - z) / A;
            if (max(abs(dx), max(abs(dy), abs(dz))) < kCarlsonStop) {
                float e2 = dx * dy - dz * dz, e3 = dx * dy * dz;
                rf = (1.0 + (e2 / 24.0 - 0.1 - 3.0 / 44.0 * e3) * e2 + e3 / 14.0) / sqrt(A);
                hasF = true;
            }
        }
        for (int i = 0; i < nS; i++) {
            if (has[i]) continue;
            float A = (x + y + z + p[i] + p[i]) / 5.0, dx = (A - x) / A, dy = (A - y) / A, dz = (A - z) / A, dp = (A - p[i]) / A;
            if (max(max(abs(dx), abs(dy)), max(abs(dz), abs(dp))) < kCarlsonStop) {
                float C1 = 3.0 / 14.0, C2 = 1.0 / 3.0, C3 = 3.0 / 22.0, C4 = 3.0 / 26.0, C5 = 0.75 * C3, C6 = 1.5 * C4, C7 = 0.5 * C2, C8 = C3 + C3;
                float ea = dx * (dy + dz) + dy * dz, eb = dx * dy * dz, ec = dp * dp, ed = ea - 3.0 * ec, ee = eb + 2.0 * dp * (ea - ec);
                rj[i] = 3.0 * sum[i] + fac * (1.0 + ed * (-C1 + C5 * ed - C6 * ee) + eb * (C7 + dp * (-C8 + dp * C4)) + dp * ea * (C2 - dp * C3) - C2 * dp * ec) / (A * sqrt(A));
                has[i] = true;
            }
        }
        if (hasF && all(has)) break;
        float sx = sqrt(x), sy = sqrt(y), sz = sqrt(z), l = sx * sy + sy * sz + sz * sx;
        for (int i = 0; i < nS; i++) {
            if (has[i]) continue;
            float al = p[i] * (sx + sy + sz) + sx * sy * sz, be = p[i] * (p[i] + l) * (p[i] + l);
            sum[i] += fac * carlsonRCf(al * al, be);
            p[i] = (p[i] + l) * 0.25;
        }
        fac *= 0.25;
        x = (x + l) * 0.25; y = (y + l) * 0.25; z = (z + l) * 0.25;
    }
    return rf;
}
// 0.95.0: F and the nJ integrals of slots i of ONE amplitude given by its sine and cosine (one duplication for all, carlsonFJ): slot i Pi(n_i; phi | m)
// (nc_i = 1 - n_i), E(phi | m) where eM_i, (Pi - F) / n where dv_i (as 0.56.2's ellFP slot by slot). Returns F; P the slots.
float ellFP(vec4 n, vec4 nc, float s, float c, float kc2, bvec4 eM, bvec4 dv, int nJ, const int nS, out vec4 P) {
    float as = abs(s), ac = abs(c), m = 1.0 - kc2, F = 0.0;
    vec4 nE = vec4(not(eM));                          // (0.95.0: the slots as vectors, selects in place of a loop: the size limit, tests/check_shaders.py)
    // (0.99.9: n > 1 read from nc = 1 - n < 0, and n - 1 taken as -nc: case (3)'s n = alpha^2 / (alpha^2 - 1) of r+- at |alpha| over about 4000 rounds to
    // exactly 1 in single precision, which made Pi NaN past pi/2 (the complete Pi(1 | m)): the dotted loop of moving-gas pixels without a time, 0.99.8)
    bvec4 beyond = bvec4(nE * vec4(lessThan(nc, vec4(0.0))) * (c < 0.0 ? vec4(1.0) : vec4(lessThanEqual(nc + n * ac * ac, vec4(0.0)))));
    vec4 nn = mix(n, m / n, beyond), nnc = mix(nc, (kc2 - nc) / n, beyond);   // (1 - m / n = (n - 1 + kc2) / n)
    bvec4 dn = bvec4(nE * vec4(dv) * vec4(lessThan(n, vec4(1.0))));
    vec4 cj = mix(mix(nn / 3.0, vec4(1.0 / 3.0), dn), vec4(-m / 3.0), eM);
    P = vec4(0.0);
    for (int k = 0; k < 2; k++) {
        if (k == 1 && c >= 0.0) break;
        float ss = k == 0 ? as : 1.0, cc = k == 0 ? ac : 0.0, w = k == 1 ? 2.0 : (c >= 0.0 ? 1.0 : -1.0);   // (past pi/2: 2 K - F(pi - phi))
        vec4 rj = vec4(0.0), p = mix(nnc + nn * cc * cc, vec4(1.0), eM);
        float rf = carlsonFJ(cc * cc, cc * cc + kc2 * ss * ss, 1.0, p, nJ, nS, rj);
        F += w * ss * rf;
        P += w * (mix(vec4(ss * rf), vec4(0.0), dn) + cj * ss * ss * ss * rj);
    }
    for (int i = 0; i < nS; i++) {
        if (i >= nJ) break;
        if (beyond[i]) {
            float Pp = sqrt(-nc[i] * nnc[i]), d = sqrt(c * c + kc2 * s * s);
            float pole = (nc[i] + n[i] * ac * ac) * (nnc[i] + nn[i] * ac * ac);
            float plus = d * c + Pp * as, minus = d * c - Pp * as;
            float y = Pp * as / (d * c), y2 = y * y;      // (0.99.9: L = log((d c + P s) / (d c - P s)) = 2 atanh(y), by its series where |y| < 1/8: n near 1)
            float L = abs(y) < 0.125 ? 2.0 * y * (1.0 + y2 * (1.0 / 3.0 + y2 * (0.2 + y2 * (1.0 / 7.0 + y2 / 9.0))))
                                     : log(abs(plus) >= abs(minus) ? abs(plus * plus / pole) : abs(pole / (minus * minus)));
            P[i] = F - P[i] + L / (2.0 * Pp);
        }
    }
    bvec4 dq = bvec4(vec4(lessThan(vec4(0.0, 1.0, 2.0, 3.0), vec4(float(nJ)))) * vec4(dv) * (1.0 - vec4(dn)));   // (the slots i < nJ)
    P = mix(P, (P - F) / n, dq);
    if (s < 0.0) { F = -F; P = -P; }
    return F;
}
// 0.110.3: stops at c <= 1e-5 a (kAgmStop), was 3e-8. c / a of one step is (c / a)^2 / 4 of the next (1 - b^2 / a^2), so the next c is below 3e-11 a, far below
// single precision's rounding (6e-8). 3e-8 was below that rounding: (a - b) / 2 stuck at one unit in the last place, and a quarter of the amplitudes ran all 15
// steps (and so nearly every group of pixels the card runs together). At most 8 steps for every positive single-precision kc2 (tests/test_blackhole.cpp
// testAgmStop1103: the steps, and the amplitude against elliptic.cpp). Only c / a is kept per step: 9 values in place of 32
const float kAgmStop = 1e-5;
float amAGM(float u, float kc2, float kf) {
    if (kc2 >= 1.0) return u + kf * 0.5 * PI;
    float q[9];
    for (int i = 0; i < 9; i++) q[i] = 0.0;
    float a = 1.0, b = sqrt(kc2), c = sqrt(1.0 - kc2);
    int N = 0;
    for (int i = 0; i < 9; i++) {
        if (abs(c) <= kAgmStop * a) break;
        float a1 = (a + b) * 0.5;
        c = (a - b) * 0.5; b = sqrt(a * b); a = a1;
        q[i] = c / a; N = i + 1;
    }
    float phi = exp2(float(N)) * (a * u + kf * 0.5 * PI);   // (am(u + kf K): a_N K = pi/2)
    for (int j = N - 1; j >= 0; j--) phi = (phi + asinS(clamp(q[j] * sin(phi), -1.0, 1.0))) * 0.5;
    return phi;
}
float amAny(float u, float kc2) {
    bool neg = kc2 > 1.0;
    float ph = amAGM(neg ? -u * sqrt(kc2) : u, neg ? 1.0 / kc2 : kc2, neg ? 1.0 : 0.0);
    return neg ? 1.5707963267949 - ph : ph;
}
)";

// The tests' hook (and the second link): per argument set i (texel 2i: x, y, z, p; texel 2i + 1: n, nc, s, c; texel 2i + 2... see kerr_sky.cpp math) the
// row y = 0: (R_F, R_J, R_C(x, y), am(u | m)), y = 1: (F, Pi(n; phi | m), E(phi | m), K(m))
static const char* const kKerrSkyMathPart = R"(
uniform sampler2D uArgs;
out vec4 fragColor;
void main() {
    int i = int(gl_FragCoord.x);
    vec4 A = texelFetch(uArgs, ivec2(3 * i, 0), 0), B = texelFetch(uArgs, ivec2(3 * i + 1, 0), 0), C = texelFetch(uArgs, ivec2(3 * i + 2, 0), 0);
    float kc2 = C.x, u = C.y;
    if (int(gl_FragCoord.y) == 0) {
        vec4 rj;
        float rf = carlsonFJ(A.x, A.y, A.z, vec4(A.w), 1, 1, rj);
        fragColor = vec4(rf, rj.x, carlsonRCf(A.x, A.y), amAny(u, kc2));
    } else {
        vec4 P, Pk;                                       // (0.95.0: Pi and E of the same amplitude in one call, as the sky shader takes them)
        float F = ellFP(vec4(B.x, 0.0, 0.0, 0.0), vec4(B.y, 1.0, 1.0, 1.0), B.z, B.w, kc2, bvec4(false, true, false, false), bvec4(false), 2, 2, P);
        fragColor = vec4(F, P.x, P.y, ellFP(vec4(0.0), vec4(1.0), 1.0, 0.0, kc2, bvec4(false), bvec4(false), 0, 1, Pk));
    }
}
)";

// One ray (kerr_closed.cpp traceClosed in single precision; the same names). The camera: uCam (a, r_c, cos theta_c, sin theta_c), uMet (alpha, omega,
// varpi, rho of J15 (A.1), (A.2) at the camera), uMet2 (Delta^(1/2), r+, r-, the end r+ + 1e-3), all made in double on the processor. Its eight elliptic
// integrals are evaluated by the one call of ellFP in the loop at the end of the set-up (jobs 0..6 need only the ray's constants: the polar start, the polar
// complete integrals, the radial K, the radial antiderivatives at the camera and at the end for r+ and r- (0.56.2: K(mu) of the polar amplitude for m < 0
// comes from that amplitude's own AGM); job 7,
// the polar Pi at the end, needs the amplitudes, made by the loop's one stage of amAny: the polar end and the radii of the four crossings).
// kind: 1 sky, 2 horizon, 0 lost. f: a quantity that changes sign at the shadow's edge and is linear across it (the radial discriminant -A/2 - z^2 - B/(4z):
// r3 = r4 = z on the edge's spherical orbits; GLa (95)), signed + on the sky's side, used only where its sign agrees with the ray's end (else +-1e30).
static const char* const kKerrSkyTracePart = R"(
struct SkyRay { int kind; vec3 dir; float b; float q; vec4 u; float f; int sub; vec4 ph; vec4 tt; bvec2 sHit; vec3 sm0; vec3 sm1; };   // (0.110.0: sm, the surface hits' m and signs)
uniform vec4 uCam;
uniform vec4 uMet;
uniform vec4 uMet2;
uniform vec2 uTimeR;                                  // 0.72.0: the crossings at radii in [uTimeR.x, uTimeR.y] get their phi and t (the moving gas); (0, 0): none
uniform vec4 uDR;                                     // (the disc's rIn, rOut, ln r of its flux table's first value and step; 0.95.0: declared here, the surface uses them)
uniform sampler2D uHgt;                               // 0.95.0: the disc's thickness (blackhole/disc.h HeightTable, as kLensFS): h (M) at ln r = uHgtR.x + i uHgtR.y,
uniform vec4 uHgtR;                                   // uHgtR.z values; uHgtR.w 1: the surface at |z| = h drawn (kerr_closed.h "THE DISC'S SURFACE"), 0: the plane
float hgtAt(float r) {                                // disc.h HeightTable::at
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    if (q <= 0.0) return 0.0;
    int n = int(uHgtR.z);
    if (q >= float(n - 1)) return texelFetch(uHgt, ivec2(n - 1, 0), 0).r;
    int i = int(q);
    float a = texelFetch(uHgt, ivec2(i, 0), 0).r, b = texelFetch(uHgt, ivec2(i + 1, 0), 0).r;
    return a + (q - float(i)) * (b - a);
}
float hgtSlope(float r) {                             // 0.110.0: disc.h HeightTable::slope, dh/dR of hgtAt (0 off the table)
    if (!(r > 0.0)) return 0.0;
    float q = (log(r) - uHgtR.x) / uHgtR.y;
    int n = int(uHgtR.z);
    if (q <= 0.0 || q >= float(n - 1)) return 0.0;
    int i = int(q);
    return (texelFetch(uHgt, ivec2(i + 1, 0), 0).r - texelFetch(uHgt, ivec2(i, 0), 0).r) / (uHgtR.y * r);
}
SkyRay traceRay(vec3 look) {
    SkyRay o;
    o.kind = 0; o.dir = vec3(0.0); o.b = 0.0; o.q = 0.0; o.u = vec4(0.0); o.f = 1e30; o.sub = 0; o.ph = vec4(0.0); o.tt = vec4(-1.0); o.sHit = bvec2(false); o.sm0 = vec3(0.0); o.sm1 = vec3(0.0);
    float a = uCam.x, rc = uCam.y, cth = uCam.z, sth = uCam.w;
    float rp = uMet2.y, rm = uMet2.z, rEnd = uMet2.w;
    // the launch (KerrBL::launch: n_F = -N for the hovering camera; J15 (A.11), (A.12))
    float nr = -look.x, nth = -look.y, nph = -look.z;
    float EF = 1.0 / (uMet.x + uMet.y * uMet.z * nph);
    float pr = EF * uMet.w / uMet2.x * nr, pth = EF * uMet.w * nth;
    float lam = EF * uMet.z * nph, eta = pth * pth + cth * cth * (lam * lam / (sth * sth) - a * a);
    o.b = lam; o.q = eta;
    float nuR = pr > 0.0 ? -1.0 : 1.0, nu = pth > 0.0 ? -1.0 : 1.0;
    float A = a * a - eta - lam * lam, root = sqrt(A * A + 4.0 * a * a * eta);
#if defined(SKY_STOP) && SKY_STOP == 1
    o.kind = 1; o.dir = normalize(vec3(A, root, pr + 1e-3)); return o;
#endif
    // ---- the polar motion (Polar::init)
    bool eq0 = false, vort = false, sep = false, noG = false;
    float h = 1.0, up = 0.0, um = 0.0, sq = 1.0, pk = 1.0, pn = 0.0, pnc = 1.0, gscale = 1.0, ps0 = 0.0, pc0 = 1.0;
    if (eta > 0.0) {
        float ma2 = A < 0.0 ? (root - A) * 0.5 : 2.0 * a * a * eta / (A + root);
        up = eta / ma2; sq = sqrt(ma2); pk = 1.0 + up * a * a / ma2; pn = up; pnc = lam * lam / (a * a + ma2);
        float s0 = clamp(cth / sqrt(up), -1.0, 1.0);
        float c02 = sth * sth * pth * pth / ((a * a * cth * cth + ma2) * up);
        ps0 = -nu * s0; pc0 = sqrt(clamp(c02, 0.0, 1.0));
        noG = !(pnc > 0.0);
        gscale = 1.0 / sq;
    } else if (eta < 0.0 && root > 0.0) {             // 0.99.1: root 0 or NaN (B = 0, the principal null rays: A^2 + 4 a^2 eta = 2 a^2 B, Polar::init):
        vort = true;                                  //   theta stays, as at eta = 0 (0.99.0: 0 / 0 made the ray lost, a black pixel)
        h = cth >= 0.0 ? 1.0 : -1.0;
        float u2 = -2.0 * a * a * eta / (A + root);
        um = u2 / (a * a); up = -eta / u2; sq = sqrt(u2); pk = up / um; pn = (up - um) / (1.0 - um); pnc = lam * lam / (a * a * (1.0 - um) * (1.0 - um));
        float s2 = clamp((cth * cth - um) / (up - um), 0.0, 1.0);
        ps0 = -h * nu * sqrt(s2); pc0 = sqrt(1.0 - s2);
        noG = !(pnc > 0.0);
        gscale = 1.0 / ((1.0 - um) * sq);
    } else if (eta == 0.0 && cth != 0.0 && A > 0.0) { // 0.101.4: off-equatorial eta = 0 separatrix (GLa Sec. III.C, sech motion; no elliptic integrals)
        sep = true; h = cth >= 0.0 ? 1.0 : -1.0; sq = sqrt(A); noG = !(abs(lam) > 1e-18); eq0 = true;
    } else eq0 = true;
    float ph0 = atanS(ps0, pc0);                       // 0.106.2: Psi_0 from its sine and cosine, as pE below (asin(ps0) loses 5e-4 rad in single precision near a turning point)
    // ---- the radial roots (rootsOf) and the case (Radial::init)
    float B = 2.0 * (eta + (lam - a) * (lam - a)), C = -a * a * eta;
    float P = -A * A / 12.0 - C, Q = -A / 3.0 * ((A / 6.0) * (A / 6.0) - C) - B * B / 8.0;
    float D = (P / 3.0) * (P / 3.0) * (P / 3.0) + (Q / 2.0) * (Q / 2.0);
    float t = 0.0;
    if (D >= 0.0) { float sd = sqrt(D); t = cbrtS(-Q / 2.0 + sd) + cbrtS(-Q / 2.0 - sd); }
    else t = 2.0 * sqrt(-P / 3.0) * cos(acos(clamp(3.0 * Q / (2.0 * P) * sqrt(-3.0 / P), -1.0, 1.0)) / 3.0);
    float xi = t - A / 3.0;
    for (int it = 0; it < 3; it++) {
        float fx = ((xi + A) * xi + (A * A / 4.0 - C)) * xi - B * B / 8.0, df = (3.0 * xi + 2.0 * A) * xi + (A * A / 4.0 - C);
        if (df != 0.0) xi -= fx / df;
    }
    float z = sqrt(max(xi, 0.0) * 0.5);
    float w = z > 0.0 ? B / (4.0 * z) : 0.0, d12 = -A / 2.0 - z * z + w, d34 = -A / 2.0 - z * z - w;   // (0.98.2: z = 0 where B = 0, rootsOf)
    float d34e = 1e-7 * (z * z + 1.0);
    if (d12 >= 0.0 && abs(d34) < d34e) d34 = d34 >= 0.0 ? d34e : -d34e;   // 0.99.8: avoid rk = 0 double-root singularity along the vertical prograde shadow edge
    int sub = 0;
    float r1 = 0.0, r2 = 0.0, r3 = 0.0, r4 = 0.0, r21 = 0.0, r31 = 0.0, r41 = 0.0, r32 = 0.0, r42 = 0.0, r43 = 0.0;
    float rk = 1.0, pref = 1.0;
    // 0.110.3: what only the cases (3) and (4) use (A, B, b1, a2, g0, the alphas of r+ and r-) lies in the variables only the cases (1), (2) and (5) use
    // (four real roots). A ray is in one case, so no value changes. Apart, they held 7 registers more through the whole ray: 199 in place of 191 on the
    // owner's RX 9060 XT, where 192 is the most that lets 4 groups of pixels run at once in place of 3 (native/docs/hardware/pc_0.110.3.md)
#define AA r31
#define BB r42
#define b1 r3
#define a2 r4
#define g0 r43
#define al0 r32
#define al1 r41
    if (d12 < 0.0) {
        sub = 4;
        b1 = z; a2 = sqrt(-d12);
        float a1 = d34 < 0.0 ? sqrt(-d34) : 0.0, bb = 2.0 * z;
        float CC = sqrt((a1 - a2) * (a1 - a2) + bb * bb), DD = sqrt((a1 + a2) * (a1 + a2) + bb * bb);
        pref = 2.0 / (CC + DD);
        rk = (DD - CC) * (DD - CC) / ((CC + DD) * (CC + DD));
        // (0.98.2: 0 / 0 there, Radial::init. 0.99.1: a negative ratio by rounding gave NaN, and a numerator over 1e-30 up to 1e15: held to [0, 1e18])
        g0 = min(sqrt(max((4.0 * a2 * a2 - (CC - DD) * (CC - DD)) / max((CC + DD) * (CC + DD) - 4.0 * a2 * a2, 1e-30), 0.0)), 1e18);
    } else {
        float s12 = sqrt(d12);
        r1 = -z - s12; r2 = -z + s12; r21 = 2.0 * s12;
        if (d34 < 0.0) {
            sub = 3;
            float a1 = sqrt(-d34);
            b1 = z;
            AA = sqrt((b1 - r2) * (b1 - r2) + a1 * a1); BB = sqrt((b1 - r1) * (b1 - r1) + a1 * a1);
            pref = 1.0 / sqrt(AA * BB);
            float pd = (b1 - r1) * (b1 - r2) + a1 * a1, dAB = abs(AA - BB);
            rk = pd >= 0.0 ? (a1 * a1 * r21 * r21) / (2.0 * AA * BB * (AA * BB + pd)) : (r21 - dAB) * (r21 + dAB) / (4.0 * AA * BB);   // 0.99.8: cancellation-free near d34 = 0
        } else {
            float s34 = sqrt(d34);
            r3 = z - s34; r4 = z + s34; r43 = 2.0 * s34;
            r31 = 2.0 * z - s34 + s12; r42 = 2.0 * z + s34 - s12; r41 = 2.0 * z + s34 + s12; r32 = 2.0 * z - s34 - s12;
            pref = 2.0 / sqrt(r31 * r42);
            rk = r21 * r43 / (r31 * r42);
            sub = r4 > rp ? (rc <= r3 ? 1 : 2) : 5;
            // 0.100.2: a ray from the camera has R(r_c) >= 0, so r4 <= r_c (kerr_closed.cpp returns false only for r_c < r4 in double). A ray leaving
            // the camera sideways turns at the camera's own radius, and the float root r4 can land above r_c, past the old 1e-4 limit: the ray was dropped
            // (the owner's dotted arc of black pixels, case spin99under). The camera sits at the ray's turning point there. Nearer r4: r4 is held at r_c
            // (the ray turns outward). Nearer r3: the camera is at the top of the inner region r2..r3 (sub 1, r3 held at r_c, the ray falls in),
            // or the shadow gets a dotted arc of disc light
            if (sub == 2 && rc < r4) {
                if (rc - r3 < r4 - rc) { sub = 1; r3 = rc; r31 = r3 - r1; r32 = r3 - r2; }
                else { r4 = rc; r42 = r4 - r2; r41 = r4 - r1; }
                r43 = r4 - r3;
                pref = 2.0 / sqrt(r31 * r42);
                rk = r21 * r43 / (r31 * r42);
            }
        }
    }
    o.sub = sub;
#if defined(SKY_STOP) && SKY_STOP == 2
    o.kind = 1; o.dir = normalize(vec3(rk, pref + ph0, pk + gscale + pnc)); return o;
#endif
    if (!(rk > 0.0) || isinf(pref) || isnan(pref)) return o;
    bool two = sub == 2 || sub == 5;
    // where the ray goes (traceClosed)
    bool sky = sub != 1 && (nuR > 0.0 || sub == 2);
    float sg = nuR > 0.0 ? -1.0 : 1.0;
    // the shadow's edge: f where its sign agrees with the end (see above)
    {
        float fe = rc > z ? d34 : -d34;
        bool relevant = z > rp && ((nuR < 0.0) == (rc > z));
        if (relevant && ((fe > 0.0) == sky)) o.f = fe;
        else o.f = sky ? 1e30 : -1e30;
    }
    // the amplitudes (Radial::amp) at the camera (k = 0) and the end (k = 1)
    float as_[2]; float ac_[2];
    for (int k = 0; k < 2; k++) {
        bool inf = k == 1 && sky;
        float r = k == 0 ? rc : rEnd, s = 0.0, c = 1.0;
        if (sub == 1) {
            s = sqrt(clamp((r - r2) * r31 / ((r - r1) * r32), 0.0, 1.0)); c = sqrt(clamp(r21 * (r3 - r) / ((r - r1) * r32), 0.0, 1.0));
        } else if (two) {
            s = sqrt(max(inf ? r31 / r41 : (r - r4) * r31 / ((r - r3) * r41), 0.0)); c = sqrt(max(inf ? r43 / r41 : r43 * (r - r1) / ((r - r3) * r41), 0.0));
        } else if (sub == 3) {
            if (inf) { c = (AA - BB) / (AA + BB); s = 2.0 * sqrt(AA * BB) / (AA + BB); }
            else { float pp = AA * (r - r1), qq = BB * (r - r2), den = pp + qq; c = (pp - qq) / den; s = 2.0 * sqrt(pp * qq) / den; }
        } else {
            float n0 = sqrt(1.0 + g0 * g0), s2 = g0 / n0, c2 = 1.0 / n0;
            if (inf) { s = c2; c = -s2; }
            else { float x = (r + b1) / a2, n1 = sqrt(1.0 + x * x), s1 = x / n1, c1 = 1.0 / n1; s = s1 * c2 + c1 * s2; c = c1 * c2 - s1 * s2; }
        }
        as_[k] = s; ac_[k] = c;
    }
    // the third kind's n of r+ and r- (u = 0, 1; their alpha in case (3), (4); case (3) near r2: E in place of Pi; case (1): the time integrals' (B19))
    float rN[2]; float rNc[2]; bool rE[2];
    for (int u = 0; u < 2; u++) {
        float rr = u == 0 ? rp : rm, n = 0.0, nc = 1.0;
        bool e = false;
        float au = 0.0;                                    // (alpha in case (3), (4))
        if (two) {
            float r3_ = rr - r3, r4_ = rr - r4;
            e = abs(r4_) < 1e-3 * max(r43, 1e-3);              // 0.101.0: r4 near r- (or r+) in sub 5/2: avoid 1/r4_^2 and huge n blow-up (spin99under)
            n = e ? 0.0 : r3_ * r41 / (r4_ * r31); nc = e ? 1.0 : -(rr - r1) * r43 / (r4_ * r31);
        } else if (sub == 3) {
            float q1 = rr - r1, q2 = rr - r2;
            au = (BB * q2 + AA * q1) / (BB * q2 - AA * q1);
            e = abs(au * au - 1.0) < 1e-3;
            n = au * au / (au * au - 1.0); nc = -1.0 / (au * au - 1.0);
        } else if (sub == 4) {
            float x = (rr + b1) / a2;
            au = (g0 * x - 1.0) / (g0 + x);
            n = 1.0 + au * au; nc = -au * au;
        } else if (sub == 1) {
            if (abs(rr - r2) < 1e-3 * r31) rr = r2 + (rr >= r2 ? 1e-3 : -1e-3) * r31;   // 0.106.2: r-+ = r2 (lambda = 2 r-+ / a): q2 = 0, n infinite (kerr_closed.cpp Ipm); taken 1e-3 r31 off
            float q1 = rr - r1, q2 = rr - r2;
            n = q1 * r32 / (q2 * r31); nc = (rr - r3) * r21 / (q2 * r31);
        }
        if (sub == 3 || sub == 4) { if (u == 0) al0 = au; else al1 = au; }
        rN[u] = n; rNc[u] = nc; rE[u] = e;
    }
    // the substitution's own n (the time integrals' I1: (B17), (B37), (B68) with R1 of alpha0, (B98) with S1 of g0)
    float oN = 0.0, oNc = 1.0;
    if (sub == 1) { oN = r32 / r31; oNc = r21 / r31; }
    else if (two) { oN = r41 / r31; oNc = -r43 / r31; }
    else if (sub == 3) { float l = (BB + AA) / (BB - AA), l2 = l * l; oN = l2 / (l2 - 1.0); oNc = -1.0 / (l2 - 1.0); }
    else { oN = 1.0 + g0 * g0; oNc = -g0 * g0; }
    float tau = 0.0, Kp = 1.0, PiFull = 0.0, F0 = 0.0, G0 = 0.0, Kr = 1.0, ps = 0.0, Fc = 0.0, Fe = 0.0, Gend = 0.0;
    vec2 Pc = vec2(0.0), Pe = vec2(0.0);              // the third kind of r+ and r- at the camera's and at the end's radial amplitude
    vec2 ipC = vec2(0.0), imC = vec2(0.0);            // 0.95.0: I+ and I- there (Radial's Ipm, sets 3 and 4; GLa (B2), (B3))
    float taus[4];
    float rx[4];
    float amc[4];                                     // 0.72.0: the radial amplitudes at the crossings, the polar half turns there, which get phi and t
    int jh[4];
    bool tOn[4];
    for (int k = 0; k < 4; k++) { taus[k] = 0.0; rx[k] = 0.0; amc[k] = 0.0; jh[k] = 0; tOn[k] = false; }
    bool tUse = false;
    float Dh = 0.0, D0 = 0.0, ca1 = 0.0, ca2 = 0.0, cap = 0.0, cam = 0.0;
    int nx = 0;
    bool bad = false;
    // 0.95.0, the disc's surface (kerr_closed.cpp surfaceHitMino): per crossing c < 2 its phi, whether it is still followed, its Mino time back (dtS) and R.
    // 0.99.1: rS per crossing (4): the crossing's r, then the surface hit's R where there is one (kerr_closed.h gasTimedRadius): its u, and its moving gas
    // 0.99.7 (disc.h THE SURFACE'S ROOT): per search c its model (sA, sB: kSurfRootPart), its Mino time base (sT: the crossing's, or tau_v of THE LAST
    // STRETCH: sLast), the exact r at its root (rq1); sl0 crossing 0's du/dphi; sMv: the second stage moved the root (else no second exact value)
    // amS, tS: the radial amplitude and the Mino time at the exact point taken (the moving gas's radial part, below)
    // 0.106.3: sDp, sPi: the polar D and Pi(u+) at the surface's phi (the hit's polar amplitude is j pi - phi): the moving gas's G_t and G_phi at the hit (traceClosed)
    vec3 smS[2]; smS[0] = vec3(0.0); smS[1] = vec3(0.0);
    float phiS[2]; bool sOn[2]; float rS[4]; vec4 sA[2]; vec4 sB[2]; float sT[2]; float rq1[2]; bool sLast[2]; float amS[2]; float tS[2]; float sDp[2]; float sPi[2];
    float dtS = 0.0, sl0 = 0.0;
    bool sMv = false;
    for (int c = 0; c < 2; c++) { phiS[c] = 0.0; sOn[c] = false; rS[c] = 0.0; rS[c + 2] = 0.0; sA[c] = vec4(0.0); sB[c] = vec4(0.0); sT[c] = 0.0; rq1[c] = 0.0; sLast[c] = false; amS[c] = 0.0; tS[c] = 0.0; sDp[c] = 0.0; sPi[c] = 0.0; }
    bool surfOn = uHgtR.w > 0.5 && !eq0 && !vort && up > 0.0;
    float Cs = sqrt(max(up, 0.0));                    // (u+^(1/2))
    // 0.95.0, THE INTEGRALS BY AMPLITUDE (Part A of 0.95.0): each iteration takes one SET, the integrals of one amplitude, by ONE call of ellFP (one Carlson
    // duplication for its F and up to four R_J: 0.94's one job per integral repeated x, y, z's steps for each), then at most one Jacobi amplitude (amAny).
    //   it 0: the polar start Psi_0 (F, and for a ray to the sky Pi(u+)); 1: the polar complete integrals (K, Pi); 2: the radial K (case (1) only); 3, 4: the
    //   radial amplitude at the camera and at the end (F, and for a ray to the sky Pi of r+ and r-); after 4: the Mino time to the end and the crossings'
    //   times, then the polar end's amplitude; 5: the polar end (Pi, a ray to the sky) and the first crossing's radial amplitude; 6, 7, 8: the other crossings'.
    //   The disc's surface (0.95.0; 0.99.7: disc.h THE SURFACE'S ROOT): 9..12, two for each of the first two crossings (or THE LAST STRETCH, kerr_closed.h):
    //   F(phi | u+/u-) of the surface's phi (the Mino time back from the crossing, dtau = F / sq), then the radial amplitude at tau_k - dtau (r there); the
    //   first of the two takes phi from the search on the cubic model (kSurfRootPart sfRoot), the second from the search on the model moved through that
    //   exact point (kerr_closed.cpp surfaceHitMino; none where the root moved by 2e-4 rad or less).
    //   The moving gas (0.72.0, kerr_closed.cpp phiTimeAt, Radial::timeInts, Polar::Gt), only where a crossing is timed: 13, 14 the polar D(Psi_0), D(pi/2)
    //   (D = (F - E) / m as (Pi - F) / n at n = 0) and, for a ray that ends at the horizon, G_phi's Pi(Psi_0) and the complete Pi; 15 the camera's radial
    //   amplitude and 16..19 each timed crossing's: Pi of the substitution's own n (I1), E (I2), and the two of r+ and r- (I+-; case (3) near r2: E).
    //   (0.56.2: not made where not used: the radial K but for case (1), and for a ray that ends at the horizon its far direction's integrals.)
    // 0.100.0: the Vulkan build runs this loop as five loops over the sets 0..4, 5..8, 9..10, 11..12 and 13..19, each a copy of this one body
    // (cmake/extract_glsl.cmake, up to SKY_SETS_END). The same sets in the same order: a loop after the ray's bad set 4 does not run, and the moving gas's
    // loop runs only where a crossing is timed (the break at set 12). One loop over all 20 kept every set's values live at once: 256 registers and spills on
    // the owner's RX 9060 XT; the five loops need 183 (191 in 0.110.3), and the pass takes a third less time (native/docs/hardware/pc_0.100.0.md)
    // 0.110.3: each part of the body that only some sets use stands under SKY_SETS(a, b) (the loop has a set of a..b), so a copy holds its own sets' code
    // alone. The drivers do not drop it by the loop's bounds: each of the five copies held the surface's search and the moving gas's integrals
#ifndef SKY_LO
#define SKY_LO 0
#define SKY_HI 20
#endif
#define SKY_SETS(a, b) (SKY_LO <= (b) && SKY_HI > (a))
    for (int it = 0; it < 20; it++) {
        bool run = true;
        int nJ = 0;
        float es = 1.0, ec = 0.0, ek = rk;
        vec4 en = vec4(0.0), enc = vec4(1.0);
        bvec4 eE = bvec4(false), eD = bvec4(false);
#if SKY_LO >= 9 && SKY_HI - SKY_LO == 2
        const int sc = (SKY_LO - 9) / 2;                  // (0.110.3: a copy for one crossing knows it: no indexed arrays there)
#else
        int sc = (it - 9) / 2;
#endif
        int ia = it - 15, sst = (it - 9) - 2 * sc;
        float amp = 0.0;
#if SKY_SETS(0, 4)
        if (it <= 1) {
            run = !eq0; ek = pk; es = it == 0 ? ps0 : 1.0; ec = it == 0 ? pc0 : 0.0;
            if (sky) { nJ = 1; en.x = pn; enc.x = pnc; }
        } else if (it == 2) run = sub == 1;
        else if (it <= 4) {
            es = as_[it - 3]; ec = ac_[it - 3];
            if (sky && sub != 1) { nJ = 2; en.xy = vec2(rN[0], rN[1]); enc.xy = vec2(rNc[0], rNc[1]); eE.xy = bvec2(rE[0], rE[1]); eD.xy = bvec2(two && !rE[0], two && !rE[1]); }
        }
#endif
#if SKY_SETS(5, 8)
        if (it == 5) {
            run = sky && !eq0 && !noG;
            float jj = floor(ps / PI + 0.5), pp = ps - jj * PI;
            es = sin(pp); ec = cos(pp); ek = pk; nJ = 1; en.x = pn; enc.x = pnc;
        } else if (it >= 6 && it <= 8) run = false;
#endif
#if SKY_SETS(9, 12)
        if (it >= 9 && it <= 12) {                        // 0.99.7: the surface of crossing sc (or THE LAST STRETCH), stage sst (see above)
            if (sst == 0) {
                bool onB = false;
                for (int i = 0; i < 2; i++) if (i < sc) onB = onB || (rS[i] >= uDR.x && rS[i] <= uDR.y);
                float jv = floor((sq * tau + F0) / (2.0 * Kp)) + 1.0, tv = (2.0 * jv * Kp - F0) / sq;   // (the crossing the ray would make after its end)
                sLast[sc] = surfOn && sc == nx && !onB && tv > tau;
                // (the second image's search is skipped where the first covers the pixel whole: R in [rIn / 0.75, 0.8 rOut], where covW's width, at most half of R,
                // keeps its coverage at 1)
                bool whole = sc == 1 && sOn[0];
                sOn[sc] = surfOn && !whole && ((sc < nx && rx[sc] > 0.0) || sLast[sc]);
                if (sOn[sc]) {                            // the ends: u and du/dphi = (dr/dtau) / (r^2 sq dn(phi)), (dr/dtau)^2 = R(r) (GLa (7))
                    float pN = 0.0, uN = 0.0, dN = 0.0, pE = PI, uE = 0.0, dE = 0.0;
                    if (sLast[sc]) {                      // near end: the ray's end (Psi = ps there), phi from tau_v
                        pN = jv * PI - ps;
                        float sn = sin(pN), dn = sqrt(max(1.0 - (1.0 - pk) * sn * sn, 1e-30));
                        if (sky) dN = 1.0 / (sq * dn);   // (u = 0, du/dtau = -1 at infinity)
                        else { uN = 1.0 / rEnd; dN = -sqrt(max(((rEnd * rEnd + A) * rEnd + B) * rEnd + C, 0.0)) / (rEnd * rEnd * sq * dn); }
                        sT[sc] = tv; jh[sc] = int(jv);   // (its polar half turn: the moving gas's polar part, below)
                    } else {                              // near end: the crossing, with the ray's sign of dr/dtau there (kerr_closed.cpp Radial::sign)
                        float tq = taus[sc], r0 = rx[sc];
                        float sgr = (sub == 2 && nuR < 0.0) ? (tq < pref * Fc ? -1.0 : 1.0) : ((sub == 1 && nuR > 0.0) ? (tq < pref * (Kr - Fc) ? 1.0 : -1.0) : nuR);
                        uN = 1.0 / r0; dN = sgr * sqrt(max(((r0 * r0 + A) * r0 + B) * r0 + C, 0.0)) / (sq * r0 * r0);
                        if (sc == 0) sl0 = dN;
                        sT[sc] = tq;
                    }
                    if (sc == 0) {                        // far end: the camera (phi = j pi - Psi_0), or the crossing before (phi = pi)
                        pE = (sLast[sc] ? jv : float(jh[0])) * PI - atan(ps0, pc0);   // (Psi_0 from its sine and cosine: asin(ps0) loses 5e-4 rad in single precision near a turning point)
                        float sn = sin(pE), dn = sqrt(max(1.0 - (1.0 - pk) * sn * sn, 1e-30));
                        uE = 1.0 / rc; dE = nuR * sqrt(max(((rc * rc + A) * rc + B) * rc + C, 0.0)) / (rc * rc * sq * dn);
                    } else { uE = 1.0 / rx[0]; dE = sl0; }
                    sA[sc] = vec4(pN, uN, dN, pE); sB[sc] = vec4(uE, dE, 0.0, 0.0);
                    float d1 = 0.0;
                    sOn[sc] = pE > pN && sfRoot(sA[sc], sB[sc], true, pN, pE, 8, Cs, uDR.xy, d1);
                    phiS[sc] = d1;
                }
            } else if (sOn[sc]) {                         // the model through the exact point, the root within a step of it
                float w = (sA[sc].w - sA[sc].x) / 8.0, d2 = phiS[sc];
                if (!sfRoot(sA[sc], sB[sc], true, max(phiS[sc] - w, sA[sc].x), min(phiS[sc] + w, sA[sc].w), 2, Cs, uDR.xy, d2)) d2 = phiS[sc];
                sMv = abs(d2 - phiS[sc]) > 2e-4;            // (kSurfKeep: closer, the first exact point stands)
                if (sMv) phiS[sc] = d2;
            }
            run = sOn[sc] && (sst == 0 || sMv); ek = pk; es = sin(phiS[sc]); ec = cos(phiS[sc]);
            if (uTimeR.y > uTimeR.x) { nJ = noG ? 1 : 2; eD.x = true; en.y = pn; enc.y = pnc; }   // 0.106.3: D and Pi(u+) at phi (the moving gas's polar part at the hit)
        }
#endif
#if SKY_SETS(13, 19)
        if (it == 13 || it == 14) {
            run = tUse; ek = pk; es = it == 13 ? ps0 : 1.0; ec = it == 13 ? pc0 : 0.0;
            nJ = 1; eD.x = true;
            if (!sky && !noG) { nJ = 2; en.y = pn; enc.y = pnc; }
        } else if (it >= 15) {
            run = tUse && (ia == 0 || tOn[ia - 1]);
            amp = ia == 0 ? nuR : amc[ia - 1];              // (the camera's amplitude nuR phi_c: only its sign is used, kerr_closed.cpp camInts)
            float pa = sub == 4 ? amp : abs(amp);
            es = ia == 0 ? as_[0] : sin(pa); ec = ia == 0 ? ac_[0] : cos(pa);
            nJ = 4;
            en = vec4(oN, 0.0, rN[0], rN[1]); enc = vec4(oNc, 1.0, rNc[0], rNc[1]);
            eE = bvec4(false, true, (sub == 3 || two) && rE[0], (sub == 3 || two) && rE[1]); eD = bvec4(false, false, two && !rE[0], two && !rE[1]);
        }
#endif
        float F = 0.0;
        vec4 P = vec4(0.0);
#undef SKY_SLOTS
#if SKY_SETS(15, 19)
#define SKY_SLOTS 4
#elif SKY_SETS(0, 4) || SKY_SETS(9, 14)
#define SKY_SLOTS 2
#else
#define SKY_SLOTS 1
#endif
        if (run) F = ellFP(en, enc, es, ec, ek, eE, eD, nJ, SKY_SLOTS, P);
        if (it == 0) { F0 = F; G0 = noG ? 0.0 : P.x; }
        else if (it == 1) { Kp = F; PiFull = P.x; }
        else if (it == 2) Kr = F;
        else if (it == 3) { Fc = F; Pc = P.xy; }
        else if (it == 4) Fe = F;
        else if (it == 5) Gend = P.x;
        else if (it <= 12 && it >= 9 && run) { dtS = F / sq; sDp[sc] = P.x; sPi[sc] = noG ? 0.0 : P.y; }   // (0.99.7: the root lies between the ends: never behind the camera, no fall back to the plane)
        else if (it == 13) { D0 = P.x; if (!sky && !noG) G0 = P.y; }
        else if (it == 14) { Dh = P.x; if (!sky && !noG) PiFull = P.y; }
#if SKY_SETS(4, 4)
        if (it == 4) {
            Pe = P.xy;
            // the set-up's results; the Mino time to the end (traceClosed) and the crossings' times
            float Ic = pref * Fc, Ie = pref * Fe;
            if (sub == 1) tau = nuR < 0.0 ? Ic - Ie : 2.0 * pref * Kr - Ic - Ie;
            else if (sky) tau = Ie + (nuR > 0.0 ? -1.0 : 1.0) * Ic;
            else tau = Ic - Ie;
            if (!(tau > 0.0) || isinf(tau)) { bad = true; break; }
            if (!eq0 && !vort) {
                for (int j = 0; j < 8; j++) {
                    float tj = (2.0 * float(j) * Kp - F0) / sq;
                    if (tj >= tau || nx >= 4) break;
                    if (tj > 0.0) { taus[nx] = tj; jh[nx] = j; nx++; }
                }
            }
        }
#endif
        // the amplitude (one a set): after set 4 the polar end's, after sets 5..8 the crossings', after the surface's sets the radius at tau_k - dtau
#if SKY_SETS(4, 12)
        bool srf = it >= 9 && it <= 12 && run;
        if ((it >= 4 && it <= 8 && (it == 4 || it - 5 < nx)) || srf) {
            bool pol = it == 4;
            float tq = srf ? clamp(sT[sc] - dtS, 0.0, tau) : (pol ? 0.0 : taus[it - 5]);
            float uu = pol ? sq * tau + F0 : (sub == 4 ? nuR * tq / pref + Fc : tq / pref + nuR * Fc);
            float am = amAny(uu, pol ? pk : rk);
            if (pol) ps = eq0 ? 0.0 : am;
            else {
                float rr = 0.0;
                if (sub == 4) { float sa = sin(am), ca = cos(am); rr = a2 * (sa - g0 * ca) / (ca + g0 * sa) - b1; }   // (tan(am - atan g0), as a quotient: no atan)
                else if (sub == 3) { float cn = cos(am); rr = ((BB * r2 - AA * r1) + (BB * r2 + AA * r1) * cn) / ((BB - AA) + (BB + AA) * cn); }
                else { float s2 = sin(am) * sin(am); rr = sub == 1 ? (r2 * r31 - r1 * r32 * s2) / (r31 - r32 * s2) : (r4 * r31 - r3 * r41 * s2) / (r31 - r41 * s2); }
                if (!srf) { amc[it - 5] = am; rx[it - 5] = rr; rS[it - 5] = rr; }
                else if (!(rr > 0.0)) sOn[sc] = false;
                else {                                    // (kerr_closed.cpp surfaceHitMino: the exact r at the root; stage 0 moves the model through it)
                    if (sst == 0) sB[sc].zw = vec2(1.0 / rr - sfU(sA[sc], sB[sc], true, phiS[sc]), phiS[sc]);
                    rq1[sc] = rr; amS[sc] = am; tS[sc] = tq;
                }
            }
        }
#endif
#if SKY_SETS(9, 12)
        if ((it == 10 || it == 12) && sOn[sc]) {
            float sz = Cs * sin(phiS[sc]), R = rq1[sc] * sqrt(max(1.0 - sz * sz, 0.0));
            if (R >= uDR.x * 0.999 && R <= uDR.y * 1.001 && abs(rq1[sc] * sz) <= hgtAt(clamp(R, uDR.x, uDR.y)) * 1.005) {
                rS[sc] = clamp(R, uDR.x, uDR.y);
                // 0.110.0 (kerr_closed.cpp traceClosed's mS, sgR, sgM): m = |cos theta|, dr towards the camera against the ray's sign of dr/dtau at the hit's
                // Mino time (Radial::sign), d|cos theta| = Cs cos(phi) (phi grows towards the camera)
                float tq = tS[sc];
                float sgr = (sub == 2 && nuR < 0.0) ? (tq < pref * Fc ? -1.0 : 1.0) : ((sub == 1 && nuR > 0.0) ? (tq < pref * (Kr - Fc) ? 1.0 : -1.0) : nuR);
                smS[sc] = vec3(sz, sgr > 0.0 ? -1.0 : 1.0, cos(phiS[sc]) < 0.0 ? -1.0 : 1.0);
            }
            else sOn[sc] = false;
        }   // (0.99.8: the hit's R; reject false Hermite hits outside the slab)
        // 0.99.1: timed by rS after the surface's sets (0.99.0: at it 8 by the plane crossing's r: a grazing ray whose surface hit is on the disc but whose
        // crossing is outside uTimeR kept the still disc's light, a flat strip near the disc's edges)
        // 0.99.7: a surface hit is timed with the radial part at the hit (its amplitude and Mino time) and the polar part at its crossing (Psi = j pi; THE
        // LAST STRETCH's: the crossing the ray would make after its end). 0.99.1 to 0.99.6 took both at the crossing. A ray whose crossing is far beyond
        // its hit (r 6e7 M at a hit 1306 M out, PLBHSKYGRAZE) is a last stretch in single precision, and was left untimed
        if (it == 12) for (int i = 0; i < 2; i++) if (sOn[i]) { amc[i] = amS[i]; taus[i] = tS[i]; }
        if (it == 12) { for (int i = 0; i < 4; i++) { tOn[i] = ((i < nx && rx[i] > 0.0) || (i < 2 && sLast[i] && sOn[i])) && rS[i] >= uTimeR.x && rS[i] <= uTimeR.y; tUse = tUse || tOn[i]; }
                        if (!tUse) break; }
#endif
#if SKY_SETS(3, 4) || SKY_SETS(15, 19)
        bool ipSet = (it == 3 || it == 4) && sky && sub != 1;   // 0.95.0: also the camera's and the end's I+- of a ray to the sky (sets 3, 4: P = (Pi of r+, of r-))
        if (!ipSet && (it < 15 || !run)) continue;               // (one copy of the formulas: the size limit, tests/check_shaders.py)
        // the amplitude's antiderivatives (Radial::timeInts): I1, I2, I+, I- at (s, c) = (es, ec); P = (Pi of the own n, E, Pi of r+, of r-)
        vec2 Pr = ipSet ? P.xy : P.zw;
        float s = es, c = ec, Fu = F, Fr = pref * Fu, E = P.y, d = sqrt(c * c + rk * s * s), jm = 1.0 - rk;
        float i1 = 0.0, i2 = 0.0, ipm[2];
        ipm[0] = 0.0; ipm[1] = 0.0;
        if (!ipSet && (sub == 1 || two)) {
            float rA = sub == 1 ? r1 : r3, rB = sub == 1 ? r21 : r43, n = sub == 1 ? r32 / r31 : r41 / r31;
            float den2 = 1.0 - n * s * s;
            if (abs(den2) < 1e-30) den2 = den2 >= 0.0 ? 1e-30 : -1e-30;
            i1 = rA * Fr + rB * pref * P.x;
            i2 = 2.0 * n * s * c * d / (pref * den2) - (r1 * r4 + r2 * r3) * 0.5 * Fr - sqrt(r31 * r42) * E;
        }
        // R1 (case (3)) or S1 (case (4)) of the substitution's own alpha (u = 0: I1, I2) and of r+-'s (u = 1, 2: I+-), one stage
        float sab = sqrt(AA * BB), W = 2.0 * r21 * sab / (BB * BB - AA * AA);
        for (int u = 0; u < 3; u++) {
            if (sub != 3 && sub != 4) break;
            if (ipSet && u == 0) continue;
            float rr = u == 1 ? rp : rm, l = u == 0 ? (sub == 3 ? (BB + AA) / (BB - AA) : g0) : (u == 1 ? al0 : al1), l2 = l * l, Pv = u == 0 ? P.x : (u == 1 ? Pr.x : Pr.y);
            float q1 = rr - r1, q2 = rr - r2, x = (rr + b1) / a2, R = 0.0;
            if (sub == 3) {
                if (u > 0 && abs(l2 - 1.0) < 1e-3) {           // near r2 (kerr_closed.cpp nearR2): E in place of Pi
                    float R1m = -d * (1.0 + c) / s + Fu - Pv;
                    ipm[u - 1] = pref / (r21 * AA) * (-(BB + AA) * Fu + 2.0 * BB * R1m);
                    continue;
                }
                float w = jm + (1.0 - jm) * l2, p1 = sqrt((l2 - 1.0) / w), pl = p1 * d + s;
                R = (Pv - l * p1 * 0.5 * log(max(abs(pl * pl * w) / max(abs(l2 * c * c - 1.0), 1e-30), 1e-30))) / (1.0 - l2);
                if (u > 0) { ipm[u - 1] = -1.0 / (BB * q2 + AA * q1) * ((BB + AA) * Fr + 2.0 * r21 * sab / (BB * q2 - AA * q1) * R); continue; }
                float qq = (BB * r2 + AA * r1) / (BB + AA), P1 = W * R;
                float R2 = (Fu - l2 / w * (E - l * s * d / (1.0 + l * c))) / (l2 - 1.0) + (2.0 * jm - l2 / (l2 - 1.0)) / w * R;
                i1 = qq * Fr + P1;
                i2 = qq * qq * Fr + 2.0 * qq * P1 + sab * W * W * R2;
            } else {
                float p2 = sqrt((1.0 + l2) / (rk + l2));
                R = (Fu + l2 * Pv - l * p2 * 0.5 * log(max(abs((1.0 + p2 * d) * (1.0 + p2 * d)) / max((1.0 + p2) * (1.0 + p2) * abs((1.0 + l2) * s * s - 1.0), 1e-30), 1e-30))) / (1.0 + l2);
                if (u > 0) { ipm[u - 1] = g0 / (a2 * (1.0 - g0 * x)) * Fr - pref * (1.0 + g0 * g0) / (a2 * (1.0 - g0 * x) * (g0 + x)) * R; continue; }
                if (g0 == 0.0) {                            // 0.106.3: g0 rounded to 0 (Radial::timeInts): r = a2 tan(phi) - b1, dtau = pref dphi / d; the antiderivatives
                    float rq = sqrt(rk), cc = max(abs(c), 1e-30), L = log((rq + d) / cc), pa = pref * a2;   //   pa / rq ln((rq + d) / c) and pa a2 (tan(phi) d - E) / rk
                    i1 = pa / rq * L - b1 * Fr;
                    i2 = pa * a2 * (s * d / (abs(c) > 1e-30 ? c : 1e-30) - E) / rk - 2.0 * b1 * pa / rq * L + b1 * b1 * Fr;
                    continue;
                }
                float Qq = a2 / g0 - b1, Pq = a2 * (1.0 + g0 * g0) / g0, P1 = pref * Pq * R;
                float S2 = -((1.0 - jm) * Fu + l2 * E + l2 * d * (l * c - s) / (c + l * s) - l2 * l) / ((1.0 + l2) * (1.0 - jm + l2)) + (1.0 / (1.0 + l2) + (1.0 - jm) / (1.0 - jm + l2)) * R;
                i1 = Qq * Fr - P1;
                i2 = Qq * Qq * Fr - 2.0 * Qq * P1 + pref * Pq * Pq * S2;
            }
        }
        if (sub == 1 || two) for (int u = 0; u < 2; u++) {
            float rr = u == 0 ? rp : rm, Pv = u == 0 ? Pr.x : Pr.y;
            if (two) {
                float r4_ = rr - r4;
                if (rE[u]) ipm[u] = pref * (r31 / (r43 * r41) * (-c * d / max(s, 1e-30) + Fu - Pv) - Fu / r43);
                else ipm[u] = -pref / r4_ * (Fu + r43 * r41 / (r4_ * r31) * Pv);
            }
            else {
                if (abs(rr - r2) < 1e-3 * r31) rr = r2 + (rr >= r2 ? 1e-3 : -1e-3) * r31;   // (0.106.2: as its n above)
                float q1 = rr - r1, q2 = rr - r2; ipm[u] = -Fr / q1 - pref * r21 / (q1 * q2) * Pv;
            }
        }
#if SKY_SETS(3, 4)
        if (ipSet) { ipC[it - 3] = ipm[0]; imC[it - 3] = ipm[1]; continue; }
#endif
#if SKY_SETS(15, 19)
        float sgn = sub != 4 && amp < 0.0 ? -1.0 : 1.0;
        i1 *= sgn; i2 *= sgn; ipm[0] *= sgn; ipm[1] *= sgn;
        if (ia == 0) { ca1 = i1; ca2 = i2; cap = ipm[0]; cam = ipm[1]; continue; }
        // the crossing (kerr_closed.cpp phiTimeAt): GLa (11), (12), (B2), (B3); the polar parts at the crossing's half turn j: Psi = j pi.
        // 0.106.3: a surface hit's at its own polar amplitude Psi = j pi - phi (D and Pi odd in Psi: 2 j D(pi/2) - D(phi)), as traceClosed (0.99.7 to 0.106.2: at j pi)
        float sg4 = sub == 4 ? nuR : 1.0, I1 = sg4 * (i1 - ca1), I2 = sg4 * (i2 - ca2), Ip = sg4 * (ipm[0] - cap), Im = sg4 * (ipm[1] - cam);
        float wp = rp - a * lam * 0.5, wm = rm - a * lam * 0.5, tc = taus[ia - 1], fj = float(jh[ia - 1]);
        bool hitP = ia <= 2 && sOn[ia - 1];
        float hPi = hitP ? sPi[ia - 1] : 0.0, hD = hitP ? sDp[ia - 1] : 0.0;
        float Iphi = 2.0 * a / (rp - rm) * (wp * Ip - wm * Im);
        float It = 4.0 / (rp - rm) * (rp * wp * Ip - rm * wm * Im) + 4.0 * tc + 2.0 * I1 + I2;
        float Gc = noG ? 0.0 : (2.0 * fj * PiFull - hPi - G0) * gscale;
        // 0.107.2 (3rd PhD audit M11): the passages over the pole up to a surface hit counted at the hit's own amplitude j pi - phi (kerr_closed.cpp
        // Polar::poles at the hit's Mino time); until 0.107.1 at j pi, one passage too many where phi > pi / 2
        float psiHit = fj - (hitP ? phiS[ia - 1] / PI : 0.0);
        float npc = noG ? floor(psiHit - 0.5) - floor((ph0 - 0.5 * PI) / PI) : 0.0;
        o.ph[ia - 1] = -Iphi - lam * Gc + PI * npc;
        o.tt[ia - 1] = It + a * a * up / sq * (2.0 * fj * Dh - hD - D0);
        if (isnan(o.ph[ia - 1] + o.tt[ia - 1]) || isinf(o.ph[ia - 1] + o.tt[ia - 1])) o.tt[ia - 1] = -1.0;   // (none: the still disc's light there)
#endif
#endif
    }   // SKY_SETS_END
    if (bad) return o;
#if defined(SKY_STOP) && SKY_STOP == 3
    o.kind = 1; o.dir = normalize(vec3(F0 + PiFull + Kr, Pc.x + Pc.y + Pe.x + Pe.y + Gend, ps + rx[0] + rx[1] + rx[2] + rx[3] + 1.0)); return o;
#endif
    // the crossings' u (and the first one not made, continued as spinRayClosed does), the end
    float dmu = 0.0, mu = cth, G = 0.0, x0 = 0.0, x1 = 0.0;
    if (sep) {
        float aa = abs(a), alam = abs(lam);
        x0 = asinh(-h * sth * pth / (aa * cth * cth));
        x1 = x0 + sq * tau;
        float e1 = exp(-abs(x1)), s1 = 2.0 * e1 / (1.0 + e1 * e1);
        float t0 = tanh(clamp(x0, -20.0, 20.0)), t1 = tanh(clamp(x1, -20.0, 20.0));
        mu = h * (sq / aa) * s1;
        dmu = -mu * sq * t1;
        G = noG ? 0.0 : tau + (atan(sq * t1, alam) - atan(sq * t0, alam)) / alam;
    } else if (eq0) { G = tau / (sth * sth); }
    else {
        float s = sin(ps), c = cos(ps), dn = sqrt(max(1.0 - (1.0 - pk) * s * s, 0.0));
        if (!vort) { mu = -nu * sqrt(up) * s; dmu = -nu * sqrt(up) * c * sq * dn; }
        else { float w = sqrt(um + (up - um) * s * s); mu = h * w; dmu = h * (up - um) * s * c * sq * dn / w; }
        float jj = floor(ps / PI + 0.5);
        G = noG ? 0.0 : (Gend + 2.0 * jj * PiFull - G0) * gscale;
    }
    mu = clamp(mu, -1.0, 1.0);
    vec4 u = vec4(0.0);
    int nCross = 0;
    for (int i = 0; i < 4; i++) if (((i < nx && rx[i] > 0.0) || (i < 2 && sLast[i] && sOn[i] && rS[i] > 0.0)) && nCross == i) { u[i] = 1.0 / rS[i]; nCross++; }   // (0.95.0: R at the surface; 0.99.7: THE LAST STRETCH's hit after the crossings)
    o.sHit = bvec2(sOn[0] && nCross > 0, sOn[1] && nCross > 1);
    o.sm0 = smS[0]; o.sm1 = smS[1];
    if (sky) {
        float Ip = ipC[1] + sg * ipC[0], Im = imC[1] + sg * imC[0];   // (the camera's and the end's, sets 3 and 4)
        float Iphi = 2.0 * a / (rp - rm) * ((rp - a * lam * 0.5) * Ip - (rm - a * lam * 0.5) * Im);
        float npol = 0.0;
        if (sep && noG) npol = (x0 < 0.0 && x1 > 0.0) ? 1.0 : 0.0;
        else if (noG && !eq0) { float off = PI * 0.5; npol = floor((ps - off) / PI) - floor((ph0 - off) / PI); }
        float phi = -Iphi - lam * G + PI * npol;
        float sn = sqrt(1.0 - mu * mu);
        o.dir = vec3(sn * cos(phi), sn * sin(phi), mu);
        o.kind = 1;
        if (nCross < 4) { float ms = o.dir.z != 0.0 ? dmu / o.dir.z : -1e18; u[nCross] = -1.0 / sqrt(ms * ms + 100.0); }
    } else {
        float Pq = rEnd * rEnd + a * a - a * lam, Dq = rEnd * rEnd - 2.0 * rEnd + a * a;
        float drds = -sqrt(max(Pq * Pq - Dq * (eta + (lam - a) * (lam - a)), 0.0)), sn = sqrt(max(1.0 - mu * mu, 1e-30));
        float dthdr = drds != 0.0 ? (-dmu / sn) / drds : 0.0, thEnd = acos(mu);
        o.kind = 2;
        if (nCross < 4) {
            float delta = dthdr != 0.0 ? (PI * 0.5 - thEnd) / dthdr : -1e30;
            u[nCross] = delta < 0.0 ? (1.0 - tanh(max(delta, -1e3) / rEnd)) / rEnd : 2.0 / rEnd;
            for (int i = 0; i < 4; i++) if (i > nCross) u[i] = 2.0 / rEnd;
        }
    }
    o.u = u;
    if (isnan(o.dir.x + o.dir.y + o.dir.z) || isinf(o.dir.x + o.dir.y + o.dir.z)) o.kind = 0;
    return o;
}
#undef AA
#undef BB
#undef b1
#undef a2
#undef g0
#undef al0
#undef al1
)";

static const char* const kGasPart = R"(
// 0.79.0, the moving gas (blackhole/gas.h; the same steps as gas.cpp StreakField::field, factor and Clump::density, in single precision): gasLight(r, phi, te,
// fe, fp) = (the streaks' factor S, the clump's n) at a point of the disc at radius r and azimuth phi (Boyer-Lindquist) whose light left at te (far time since
// the epoch E, M; the processor keeps E in double), fe, fp the pixel's footprint (sigma) in ln r and phi. The streaks: the field's atlas uStreak (level 0 at
// (0, 0), 512 x 1024; level L at (512, 1024 - 2048 >> L)), read by hand (texelFetch: the processor's bilinear, not the sampler's few bits); the clock bins'
// E / T_life = K + f in uStrkB (f, K div 65536, K mod 65536); the variance of the bilinear mix from the texel covariances (uStrkV: c00, cx, cy, cd per level;
// uStrkW: the covariance with the next level). The hash is gas.cpp's gasHash (32-bit unsigned products wrap the same in GLSL and C++).
uniform vec4 uGasT;                                   // (unused, c, 1: the streaks on, the clump's A (0: no clump))
uniform vec4 uGasC;                                   // the clump: (r_c, phi0 + Omega_c E mod 2 pi, Omega_c, 1 / (2 R_S^2))
uniform vec4 uGasG;                                   // (g_rr, g_phph + u_phi^2 at r_c, the disc's signed spin a, its sign; 0.109.0: -1 against the spin)
uniform vec4 uStrkV[8];
uniform vec4 uStrkW[2];
uniform vec4 uStrkB[17];
uniform sampler2D uStreak;
uint gasHash(uint a, uint b, uint c) {
    uint h = (a * 0x9E3779B1u) ^ ((b + 0x7F4A7C15u) * 0x85EBCA77u) ^ ((c + 0x165667B1u) * 0xC2B2AE3Du);
    h ^= h >> 15u; h *= 0x2C1B3C6Du; h ^= h >> 12u; h *= 0x297A2D39u; h ^= h >> 15u;
    return h;
}
float strkTexel(int L, int i, int j) {
    int w = 512 >> L, h = 1024 >> L;
    i -= w * int(floor(float(i) / float(w)));
    j -= h * int(floor(float(j) / float(h)));
    ivec2 o = L == 0 ? ivec2(0, 0) : ivec2(512, 1024 - (2048 >> L));
    return texelFetch(uStreak, o + ivec2(i, j), 0).r;
}
float strkSample(int L, float X, float Y, out float v) {
    float x = fract(X) * float(512 >> L) - 0.5, y = fract(Y) * float(1024 >> L) - 0.5;
    float fx = floor(x), fy = floor(y), ax = x - fx, ay = y - fy;
    int i = int(fx), j = int(fy);
    vec4 c = uStrkV[L];
    float Ax = (1.0 - ax) * (1.0 - ax) + ax * ax, Bx = 2.0 * ax * (1.0 - ax), Ay = (1.0 - ay) * (1.0 - ay) + ay * ay, By = 2.0 * ay * (1.0 - ay);
    v = Ax * Ay * c.x + Bx * Ay * c.y + Ax * By * c.z + 0.5 * Bx * By * c.w;
    return (1.0 - ay) * ((1.0 - ax) * strkTexel(L, i, j) + ax * strkTexel(L, i + 1, j)) + ay * ((1.0 - ax) * strkTexel(L, i, j + 1) + ax * strkTexel(L, i + 1, j + 1));
}
float strkCov(int L) { vec4 q = uStrkW[L / 4]; int m = L - 4 * (L / 4); return m == 0 ? q.x : (m == 1 ? q.y : (m == 2 ? q.z : q.w)); }
float strkField(float R, float phi, float te, float fe, float fp, out float s2) {
    float lod = min(log2(max(max(fe * 64.0, fp * 162.97466), 1.0)), 7.0);   // (512 / 8 texels per unit of ln R, 1024 / 2 pi per radian)
    int L = min(int(lod), 6);
    float w = min(lod - float(L), 1.0), a = uGasG.z, om = uGasG.w / (R * sqrt(R) + a), X0 = log(R) / 8.0, cv = strkCov(L);
    float q = clamp(log(R) / 0.5 - 0.5, 0.0, 16.0);
    int k0 = min(int(q), 15);
    float th = 0.5 * PI * (q - float(k0)), f = 0.0, sv = 0.0;
    for (int b = 0; b < 2; b++) {
        int k = k0 + b;
        float wb = b == 0 ? cos(th) : sin(th), Rk = exp((float(k) + 0.5) * 0.5), life = 0.3 * 2.0 * PI * (Rk * sqrt(Rk) + a);
        vec4 B = uStrkB[k];
        uint K = uint(B.y) * 65536u + uint(B.z);
        for (int j = 0; j < 2; j++) {
            float v = B.x + te / life + 0.5 * float(j), nn = floor(v), u = v - nn, wt = wb * sin(PI * u);
            uint h = gasHash(K + uint(int(nn)), uint(2 * k + j + 7), 0x51u);
            float X = X0 + float(h & 0xFFFFFFu) / 16777216.0, Y = (phi - om * u * life) / (2.0 * PI) + float((h * 747796405u + 1u) & 0xFFFFFFu) / 16777216.0;
            float vl[2]; float el[2];
            vl[0] = 0.0; vl[1] = 0.0; el[0] = 0.0; el[1] = 0.0;
            for (int l = 0; l < 2; l++) {             // (level L, and L + 1 where w > 0; 0.95.0: one strkSample, the size limit, tests/check_shaders.py)
                if (l == 1 && !(w > 0.0)) break;
                vl[l] = strkSample(L + l, X, Y, el[l]);
            }
            float v0 = vl[0], v1 = vl[1], e0 = el[0], e1 = el[1];
            f += wt * ((1.0 - w) * v0 + w * v1);
            sv += wt * wt * ((1.0 - w) * (1.0 - w) * e0 + w * w * e1 + 2.0 * w * (1.0 - w) * cv);
        }
    }
    s2 = sv;
    return f;
}
vec2 gasLight(float r, float phi, float te, float fe, float fp, float dth) {
    float n = 0.0;
    if (uGasT.w > 0.0) {
        float dr = r - uGasC.x, dq = phi - uGasC.y - uGasC.z * te;
        dq -= 2.0 * PI * floor(dq / (2.0 * PI) + 0.5);
        n = exp(-(uGasG.x * dr * dr + uGasC.x * uGasC.x * dth * dth + uGasG.y * dq * dq) * uGasC.w);
    }
    float S = 1.0;
    if (uGasT.z > 0.5) {
        float s2 = 1.0, cg = uGasT.y;
        float f = strkField(r, phi, te, fe, fp, s2);
        S = exp(cg * f - 0.5 * cg * cg * s2);
    }
    return vec2(S, n);
}
)";

// The pixel (kKerrFS's rules with the table replaced by traceRay): the ray at the pixel's angle th = |o| / uKpx from the middle and azimuth chi
// (uKO: the screen directions of e_theta and e_phi), the shadow by its end, anti-aliased by f's distance in pixels (f / |grad f|) on the sky's side only
// (a pixel just inside the shadow has no sky ray: its covered part is left black, at most half a pixel), the sky through uKs and the Gaia map, the disc's
// four crossings with kKerrFS's coverage, light and colour. The screen's white: uWhiteMode 0 from uDT.y (1 / white, as kKerrFS), 1 from the card's own
// reduction (uWhite, its .r the brightest channel; 0.56.0) or a set exposure (uWhiteSet). (0.100.2: uDFix, the Film look's one colour, gone.)
// The fourth output (0.56.0): the share of the pixel where the far sky shows (the stars' dots are laid over the picture through it: a star image the
// processor found for an older view never shows through the disc or the shadow). uMode: 0 the picture; 1 (dir, xpx); 2 (order, r, g, xpx); 3 (kind, b, q,
// sub); 4 (u0..u3); 5 (0.72.0: the moving gas at the first disc image: phi, t, gasLight with no footprint; t = -1: none); 10 the exposure's sample at (uSamp.x + i uSamp.y, uSamp.z - j uSamp.w): (the first disc image's brightest channel, its Y, 0, 1) in
// the disc's own light before the white (lab.h discLook's rule, its sample points).
static const char* const kKerrSkyMainPart = R"(
uniform sampler2D uTex;
uniform sampler2D uDF;
uniform sampler2D uWhite;
uniform mat3 uKs;
uniform vec2 uCentre;
uniform float uKpx;
uniform vec4 uKO;
uniform int uMode;
uniform float uBright;
uniform int uSky;
uniform int uDisc;
uniform vec4 uDT;
uniform ivec3 uDN;
uniform int uWhiteMode;
uniform float uWhiteSet;
uniform vec4 uSamp;
uniform int uRaw;
uniform int uOut1;                                    // 0.110.3: 1 the float outputs (the exposure, the probe, the tests) go to discOut: main()
uniform int uTone;                                    // 0.70.0 (blackhole/tone.h): 1 the Real look's camera curve (Reinhard et al. 2002 eq. (4)) on luminance,
uniform float uEV;                                    // its chromaticity kept; 0 the screen's white (the start-up check's probes). uEV: stops from automatic; uKey: a of eq. (2); uLw: the
uniform float uKey;                                   // burn-out white in L (the processor's, or the last good: used where the card's exposure has no light)
uniform float uLw;
// the card's exposure texel e = (brightest channel, brightest Y, sum of ln(delta Ymax + Y), samples) into the light's scale inv (L = inv Y) and Lw
// 0.107.2 (3rd PhD audit C2): inv is the card's scale alone and gEvF the manual exposure's 2^stops, applied after it ((raw inv) gEvF, as tone.cpp's k
// is formed in double). a0 2^50 overflowed single precision on a faint disc (a0 = 0.18 / Lbar, Lbar below about 1e-23 at +50 stops): inf times the light
// gave NaN in toneRGB, a black disc.
float gEvF = 1.0;
void cardExposure(vec4 e, inout float inv, inout float lw) {
    if (uTone == 1) { if (e.a > 0.5 && e.g > 0.0) { float a0 = uKey / exp(e.b / e.a); inv = a0; gEvF = exp2(uEV); lw = a0 * e.g; } }   // (0.106.1: L_white at automatic, tone.h)
    else if (e.r > 0.0) { inv = 1.0 / e.r; gEvF = exp2(uEV); }
}
vec3 toneRGB(vec3 c, float lw) {                      // eq. (4) on Y, each channel scaled alike; past the gamut towards D65 white at that Y (0.99.0, tone.h toneScaled)
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (!(y > 0.0)) return vec3(0.0);
    if (isinf(y) || (lw > 0.0 && y >= lw)) return vec3(1.0);   // 0.107.2: at or past L_white the white, as tone.cpp (inf: was NaN, a black pixel)
    float d = lw > 0.0 ? y * (1.0 + y / (lw * lw)) / (1.0 + y) : y / (1.0 + y);
    vec3 o = c * (d / y);
    float m = max(o.r, max(o.g, o.b));
    return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;
}
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 discOut;
layout(location = 2) out vec4 skyOut;
layout(location = 3) out vec4 maskOut;
vec2 mapUV(vec3 v) {
    vec3 g = uKs * v;
    float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
    return vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI);
}
vec3 encS(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
uniform float uDiscSgn;                               // 0.109.0: +1 with the spin, -1 against it (as kKerrFS's uDiscSgn)
float shiftKerr(float r, float b) {
    float a = uCam.x, D = r * r - 2.0 * r + a * a, S2 = (r * r + a * a) * (r * r + a * a) - a * a * D;
    float al = sqrt(r * r * D / S2), om = 2.0 * a * r / S2, vp = sqrt(S2) / r;
    float Om = uDiscSgn / (r * sqrt(r) + uDiscSgn * a), V = (Om - om) * vp / al;
    return al * sqrt(max(1.0 - V * V, 0.0)) / (1.0 - Om * b);
}
uniform float uAll;                                   // 0.58.0: 0 the eye's light; > 0 All light, 1 / T_sun (blackhole/disc.h allLightLinear)
vec3 allLight(vec3 c, float s, float T) {             // the eye's colour c (times s) of a black body at T scaled so its luminance is (T / T_sun)^4 (times s);
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722)), q = T * uAll;   // called only when uAll > 0 (the eye's picture keeps 0.57's operations)
    q *= q;
    return y > 0.0 ? c * (q * q * s / y) : vec3(0.0);
}
vec3 lightOfT(float T) {                              // 0.58.0: the light of a black body seen at T (the eye's or All light), before the white
    float c = (log(T) * 0.43429448 - uDT.z) / uDT.w;
    if (c < 0.0) return vec3(0.0);
    float cc = min(c, float(uDN.y - 1) - 0.001);         // 0.106.2: past the top, Rayleigh-Jeans (disc.cpp lightAt)
    vec3 col = bbAt(cc) * exp2((c - cc) * uDT.w * 3.3219281);
    if (uAll > 0.0) col = allLight(col, 1.0, T);
    return col;
}
uniform vec4 uLP;                                     // 0.58.0, uMode 11 (the start-up check's light): the pass's corner (x, y), its width, its pixel count
uniform int uGas;                                     // 0.72.0: 1 the moving gas: each crossing's flux times gasLight's factor (1 + A n) (Real: T times its fourth
uniform float uGasTau;                                // root, so the colour follows; 0.100.2: no Film any more); uGasTau: the far time now since the epoch (M);
uniform float uGasCam;                                // uGasCam: the camera's phi (the crossings' phi are from it)
uniform vec2 uFido;                                   // 0.84.0: the held camera's own shift f_c/f' = uFido.x - b uFido.y (as kKerrFS; (1, 0): none)
vec3 discLightRaw(float r, float g, float gf, float mu) {   // 0.87.0: mu, the cosine of the emission angle in the gas's frame (kDiscLightPart)
    float q = (log(r) - uDR.z) / uDR.w;
    if (q < 0.0) return vec3(0.0);
    q = min(q, float(uDN.x - 1) - 0.001);
    int i = int(q);
    float f4 = mix(texelFetch(uDF, ivec2(i, 0), 0).r, texelFetch(uDF, ivec2(i + 1, 0), 0).r, q - float(i));
    float T0 = uDT.x * f4 * sqrt(sqrt(gf)), fc = fcolOf(T0 * uDL.z);   // 0.87.0 R9: the colour temperature g f T, the light f^-4 (disc.h)
    float T = T0 * g * fc;
    if (!(T > 0.0)) return vec3(0.0);
    return lightOfT(T) * (limbOf(mu) / (fc * fc * fc * fc));
}
vec3 scaledColour(vec3 c) { float m = max(c.r, max(c.g, c.b)); return m > 1.0 ? c / m : c; }
uniform int uGasFoot;                                 // 0.81.0 (tests): 0 the streaks read with no footprint (as kLensFS's uGasFoot)
void pixel() {
    discOut = vec4(0.0); skyOut = vec4(0.0); maskOut = vec4(0.0);
    vec3 acc = vec3(0.0), accRaw = vec3(0.0), back = vec3(0.0);
    float tr = 1.0, lw = uLw, cover = 0.0, x12 = 0.0;
    float xe = 1e3, hInk = 0.0, dInk = 0.0;              // 0.101.1: the Equations paper's edge distance (px), horizon ink and disc ink
    if (uMode == 12) {                                // 0.70.0: the camera curve on one colour from 10^-3 to 10^4 of it, even in log over the pass's pixels, at uLw
        float kk = (floor(gl_FragCoord.y) - uLP.y) * uLP.z + floor(gl_FragCoord.x) - uLP.x;
        x12 = pow(10.0, -3.0 + 7.0 * (kk + 0.5) / uLP.w);
        accRaw = vec3(0.6, 0.9, 1.3) * x12;           // (0.99.0: through the picture's own toneRGB call at the end: one copy of it, kKerrSkyFS's size limit)
    } else {                                          // (the picture and the other modes; not indented)
    if (uMode == 11) {                                // 0.58.0: the light of black bodies at 10^3 to 10^7 K, even in log T over the pass's pixels: (light, T)
        float kk = (floor(gl_FragCoord.y) - uLP.y) * uLP.z + floor(gl_FragCoord.x) - uLP.x;
        float T = pow(10.0, 3.0 + 4.0 * (kk + 0.5) / uLP.w);
        fragColor = vec4(lightOfT(T), T);
        return;
    }
    vec2 pos = gl_FragCoord.xy;
#if defined(SKY_STOP) && SKY_STOP == 5
    fragColor = vec4(pos, 0.0, 1.0); return;                  // (0.95.0: nothing but the pass itself: the split's fixed cost)
#endif
    if (uMode == 10) pos = vec2(uSamp.x + floor(gl_FragCoord.x) * uSamp.y, uSamp.z - floor(gl_FragCoord.y) * uSamp.w);
    vec2 o = pos - uCentre;
    float rr = length(o), th = rr / uKpx;
    vec2 dn = rr > 0.0 ? o / rr : vec2(0.0, 1.0);
    float chi = atanS(dot(dn, uKO.zw), dot(dn, uKO.xy));
    if (chi < 0.0) chi += 2.0 * PI;
    float thc = min(th, PI);
    SkyRay R = traceRay(vec3(-cos(thc), sin(thc) * cos(chi), sin(thc) * sin(chi)));
#if defined(SKY_STOP) && SKY_STOP == 4
    fragColor = vec4(R.dir, R.u.x + R.u.y + R.ph.x + R.tt.x + R.f); return;   // (0.95.0: the whole ray, no disc light and no sky map: the split's last part)
#endif
    bool skyEnd = R.kind == 1;
    // the edge's distance in pixels (derivatives taken by every pixel: uniform control flow)
    float gx = dFdx(R.f), gy = dFdy(R.f), gl = length(vec2(gx, gy));
    float xpx = (abs(R.f) < 1e29 && gl > 0.0 && gl < 1e20) ? R.f / gl : (skyEnd ? 1e3 : -1e3);
    if (!skyEnd && xpx > 0.0) xpx = -xpx;
    if (skyEnd && xpx < 0.0) xpx = -xpx;
    vec4 rk = vec4(1e9);
    for (int k = 0; k < 4; k++) rk[k] = (R.u[k] > 0.0 && th <= PI && R.kind != 0) ? 1.0 / R.u[k] : 1e9;
    vec4 fw = covW(rk);                                  // 0.99.7 (kSurfRootPart covW: not fwidth)
    vec4 pdx = dFdx(R.ph), pdy = dFdy(R.ph);              // 0.72.0: the footprint in phi (a whole turn between neighbours taken off)
    pdx -= 2.0 * PI * floor(pdx / (2.0 * PI) + 0.5); pdy -= 2.0 * PI * floor(pdy / (2.0 * PI) + 0.5);
    vec4 fph = 0.3 * (abs(pdx) + abs(pdy));
    vec4 lrx = vec4(0.0), lry = vec4(0.0);               // 0.101.1: the Equations paper's ln r steps and horizon ink (uniform control flow: derivatives)
    xe = xpx;
    if (uSky == 2) { vec4 lr = log(clamp(rk, vec4(1.0), vec4(1e6))); lrx = dFdx(lr); lry = dFdy(lr); hInk = papHorizon(uTex, o); }
    if (uMode == 1) { fragColor = skyEnd ? vec4(R.dir, xpx) : vec4(0.0, 0.0, 0.0, xpx); return; }
    if (uMode == 3) { fragColor = vec4(float(R.kind), R.b, R.q, float(R.sub)); return; }
    if (uMode == 4) { fragColor = R.u; return; }
    int first = -1;
    for (int k = 0; k < 4; k++) if (first < 0 && rk[k] >= uDR.x && rk[k] <= uDR.y) first = k;
    bool probe = uMode == 2 || uMode == 10 || uMode == 5;
    if (probe && first < 0) { fragColor = uMode == 2 ? vec4(-1.0, 0.0, 0.0, xpx) : (uMode == 5 ? vec4(0.0, -1.0, 0.0, 0.0) : vec4(0.0)); return; }
    vec2 uv = mapUV(skyEnd ? R.dir : vec3(1.0, 0.0, 0.0));
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    ux.x -= floor(ux.x + 0.5); uy.x -= floor(uy.x + 0.5);
    ux = clamp(ux, vec2(-0.25), vec2(0.25)); uy = clamp(uy, vec2(-0.25), vec2(0.25));
    vec3 c = textureGrad(uTex, uv, ux, uy).rgb;
    cover = skyEnd && th <= PI ? clamp(xpx + 0.5, 0.0, 1.0) : 0.0;
    back = uSky == 0 ? vec3(0.0) : c * uBright * cover;   // 0.102.0 (Bug #18): Map::Sky is sRGB, hardware returns linear light
    if (uDisc == 0 && !probe) { fragColor = vec4(encS(uSky == 2 ? papFinal(papPaper(uTex), xpx, hInk, 0.0, 0.0, vec3(0.0)) : back), 1.0); skyOut = vec4(back, 1.0); maskOut = vec4(cover); return; }
    float inv = uDT.y;                                   // 0.70.0: a card's exposure with no light keeps the processor's (or the last good), never 1
    if (uWhiteMode == 1) cardExposure(texelFetch(uWhite, ivec2(0, 0), 0), inv, lw);
    for (int k = 0; k < 4; k++) {
        float w = fw[k];
        float cov = (k < 2 && R.sHit[k]) ? 1.0 : (w > 1e-5 * rk[k] ? clamp((min(rk[k] + 0.5 * w, uDR.y) - max(rk[k] - 0.5 * w, uDR.x)) / w, 0.0, 1.0) : ((rk[k] >= uDR.x && rk[k] <= uDR.y) ? 1.0 : 0.0));
        if (probe ? k != first : cov <= 0.0) continue;
        float rc = clamp(rk[k], uDR.x, uDR.y), g = shiftKerr(rc, R.b), gf = 1.0, fc = uFido.x - R.b * uFido.y;   // 0.84.0: fc, the held camera's own shift for this ray
        vec3 smk = k == 0 ? R.sm0 : R.sm1;
        if (uGas == 1 && (uSky != 2 || uMode == 5) && R.tt[k] >= 0.0 && (uMode == 0 || uMode == 5)) {   // 0.101.2: Equations paper keeps gf = 1 (uMode 5 probe unchanged)
            bool fz = uMode == 5 || uGasFoot == 0;        // (the probe: no footprint, as gas.cpp's factor)
            float dth = (k < 2 && R.sHit[k]) ? asin(min(abs(smk.x), 1.0)) : 0.0;
            vec2 gl = gasLight(rc, R.ph[k] + uGasCam, uGasTau - R.tt[k], fz ? 0.0 : 0.3 * fw[k] / rk[k], fz ? 0.0 : fph[k], dth);
            if (uMode == 5) { fragColor = vec4(R.ph[k] + uGasCam, R.tt[k], gl.x, gl.y); return; }
            gf = gl.x * (1.0 + uGasT.w * gl.y);
            if (isnan(gf) || isinf(gf)) gf = 1.0;
        }
        if (uMode == 5) { fragColor = vec4(0.0, -1.0, 0.0, 0.0); return; }
        float muE = (k < 2 && R.sHit[k]) ? surfCos(g, uCam.x, R.b, R.q, rc / sqrt(max(1.0 - smk.x * smk.x, 1e-30)), smk.x, smk.y, smk.z, hgtSlope(rc)) : g * sqrt(max(R.q, 0.0)) / rc;
        vec3 raw = discLightRaw(rc, g * fc, gf, muE);   // 0.87.0 R10: mu = g q^(1/2) / r (disc.h emissionCos; limbOf holds it to [0, 1]); 0.110.0: the tilted surface's on it
        if (uMode == 2) { fragColor = vec4(float(k), rk[k], g, xpx); return; }
        if (uMode == 10) { float y = dot(raw, vec3(0.2126, 0.7152, 0.0722)); fragColor = vec4(max(raw.r, max(raw.g, raw.b)), y, y, 1.0); return; }   // (0.70.0: Y again, kExpSumFS)
        vec3 cr = (raw * inv) * gEvF;                    // (0.107.2: the stops last, cardExposure)
        acc += tr * cov * scaledColour(cr);
        accRaw += tr * cov * cr;
        if (uSky == 2) dInk += tr * cov * papDisc(uTex, rc, R.ph[k] + uGasCam, R.tt[k], vec2(pdx[k], pdy[k]), vec2(lrx[k], lry[k]));
        tr *= 1.0 - cov;
    }
    }
    if (uTone == 1 || uMode == 12) acc = toneRGB(accRaw, lw);   // 0.70.0: Real: the pixel's light through the curve
    if (uMode == 12) { fragColor = vec4(acc, x12); return; }
    vec3 finalLin = acc + tr * back;
    if (uSky == 2) finalLin = papFinal(papPaper(uTex), xe, hInk, 1.0 - tr, dInk / max(1.0 - tr, 1e-6), acc);   // 0.101.1: Option B
    fragColor = vec4(encS(finalLin), 1.0);
    discOut = vec4(uRaw == 1 ? accRaw : acc, 1.0);
    skyOut = vec4(tr * back, 1.0);
    maskOut = vec4(tr * cover);
}
// 0.110.3: one pipeline for the picture and the float outputs: discOut is RGBA32F in the picture's targets, so an output of its own goes there. The float outputs
// had a pipeline of their own (one RGBA32F target), and the driver compiled the whole shader twice (render/vk_blackhole.cpp beginFloat)
void main() {
    pixel();
    if (uOut1 == 1) discOut = fragColor;
}
)";


// 0.127.0: the sky pass's cache (render/vk_blackhole.cpp skyPicture; owner's decision of 14 Dec 2026: about 448 MB of video memory while the Black Hole Lab
// is open). kKerrSkyFS is not changed. Two shaders of their own, GLSL 420 core (packHalf2x16):
//   kKerrSkyCachePopFS = kKerrSkyCacheHeadPart + kSurfRootPart + kEllipticPart + kKerrSkyTracePart + kKerrSkyCachePopPart: kKerrSkyFS's
//   ray (the same traceRay, the same pixel rules) and each crossing's numbers that do not depend on the camera's yaw or the gas's clock, into 8 targets.
//   kKerrSkyCacheShadeFS = kKerrSkyCacheShadeHeadPart + kGasPart + kDiscLightPart + kKerrSkyCacheShadePart: kKerrSkyFS's picture (its four outputs) from
//   the 8 targets, the yaw (uKs, uGasCam), the gas's clock (uGasTau) and the look (exposure, curve, brightness) of this frame.
// Why the cache holds: the hole is axisymmetric. A turn of the camera about the spin axis changes only uKs (the chart's axes to the sky map) and uGasCam
// (the camera's phi). The ray, its end direction R.dir in the chart, its crossings' r, phi from the camera and t, and the coverage are the same.
// The 8 targets, 128 bytes a pixel:
//   0 RGBA32F  (dir.x, dir.y, dir.z, bits): dir = R.dir at a sky end, else (1, 0, 0) as kKerrSkyFS's mapUV argument. bits: 0x3F800000 | flags << 16 | cover16:
//              a normal float in [1, 2) (exponent bits 0x7F: no flush to zero, no NaN). flags bit k: crossing k is drawn (kKerrSkyFS: !(cov <= 0)).
//              cover16 = round(cover 65535) (the open sky's share; a step of 1.5e-5, far below one level of 255).
//   1, 3, 5, 6 RGBA32F  (rc, phi, t, cov) of crossings 0, 1, 2, 3. cov, not tr cov: the shade pass forms tr in kKerrSkyFS's order (bit for bit).
//   2, 4 RGBA32UI  crossings 0 and 1: (g_eff, limb, half2(fe, fph), dth) as float bits. g_eff = shiftKerr(rc, b) (fido.x - b fido.y), limb = limbOf(muE),
//              fe = 0.3 fw / rk and fph (the footprint, clamped to [0, 4]: strkField's lod is at its top 7 from fe 2 and fph 0.79), dth (the surface's tilt).
//   7 RGBA32UI  crossings 2 and 3: half2(g_eff, limb), half2(fe, fph) each (their dth is always 0). Half precision: 4.9e-4 relative at most.
static const char* const kKerrSkyCacheHeadPart = R"(#version 420 core
)";
static const char* const kKerrSkyCacheShadeHeadPart = R"(#version 420 core
const float PI = 3.14159265358979;
)";

static const char* const kKerrSkyCachePopPart = R"(
uniform vec2 uCentre;
uniform float uKpx;
uniform vec4 uKO;
uniform float uDiscSgn;
uniform vec2 uFido;
layout(location = 0) out vec4 cSky;
layout(location = 1) out vec4 c0a;
layout(location = 2) out uvec4 c0b;
layout(location = 3) out vec4 c1a;
layout(location = 4) out uvec4 c1b;
layout(location = 5) out vec4 c2a;
layout(location = 6) out vec4 c3a;
layout(location = 7) out uvec4 c23b;
uniform vec4 uLimb[11];                               // (kDiscLightPart's limbOf, the same text: that part's other textures would be bound and never read here)
float limbOf(float mu) {
    float q = clamp(mu, 0.0, 1.0) * 40.0;
    int i = min(int(q), 39), j = i + 1;
    return mix(uLimb[i >> 2][i & 3], uLimb[j >> 2][j & 3], q - float(i));
}
float shiftKerr(float r, float b) {                   // (kKerrSkyMainPart's, the same text)
    float a = uCam.x, D = r * r - 2.0 * r + a * a, S2 = (r * r + a * a) * (r * r + a * a) - a * a * D;
    float al = sqrt(r * r * D / S2), om = 2.0 * a * r / S2, vp = sqrt(S2) / r;
    float Om = uDiscSgn / (r * sqrt(r) + uDiscSgn * a), V = (Om - om) * vp / al;
    return al * sqrt(max(1.0 - V * V, 0.0)) / (1.0 - Om * b);
}
void main() {                                         // (kKerrSkyMainPart pixel() at uMode 0, uSky 0 or 1, up to each crossing's light)
    vec2 pos = gl_FragCoord.xy;
    vec2 o = pos - uCentre;
    float rr = length(o), th = rr / uKpx;
    vec2 dn = rr > 0.0 ? o / rr : vec2(0.0, 1.0);
    float chi = atanS(dot(dn, uKO.zw), dot(dn, uKO.xy));
    if (chi < 0.0) chi += 2.0 * PI;
    float thc = min(th, PI);
    SkyRay R = traceRay(vec3(-cos(thc), sin(thc) * cos(chi), sin(thc) * sin(chi)));
    bool skyEnd = R.kind == 1;
    float gx = dFdx(R.f), gy = dFdy(R.f), gl = length(vec2(gx, gy));
    float xpx = (abs(R.f) < 1e29 && gl > 0.0 && gl < 1e20) ? R.f / gl : (skyEnd ? 1e3 : -1e3);
    if (!skyEnd && xpx > 0.0) xpx = -xpx;
    if (skyEnd && xpx < 0.0) xpx = -xpx;
    vec4 rk = vec4(1e9);
    for (int k = 0; k < 4; k++) rk[k] = (R.u[k] > 0.0 && th <= PI && R.kind != 0) ? 1.0 / R.u[k] : 1e9;
    vec4 fw = covW(rk);
    vec4 pdx = dFdx(R.ph), pdy = dFdy(R.ph);
    pdx -= 2.0 * PI * floor(pdx / (2.0 * PI) + 0.5); pdy -= 2.0 * PI * floor(pdy / (2.0 * PI) + 0.5);
    vec4 fph = 0.3 * (abs(pdx) + abs(pdy));
    float cover = skyEnd && th <= PI ? clamp(xpx + 0.5, 0.0, 1.0) : 0.0;
    vec4 A[4], B[4];
    float dt0 = 0.0, dt1 = 0.0;
    uint flags = 0u;
    for (int k = 0; k < 4; k++) {
        A[k] = vec4(0.0); B[k] = vec4(0.0);
        float w = fw[k];
        float cov = (k < 2 && R.sHit[k]) ? 1.0 : (w > 1e-5 * rk[k] ? clamp((min(rk[k] + 0.5 * w, uDR.y) - max(rk[k] - 0.5 * w, uDR.x)) / w, 0.0, 1.0) : ((rk[k] >= uDR.x && rk[k] <= uDR.y) ? 1.0 : 0.0));
        if (cov <= 0.0) continue;
        flags |= 1u << uint(k);
        float rc = clamp(rk[k], uDR.x, uDR.y), g = shiftKerr(rc, R.b), fc = uFido.x - R.b * uFido.y;
        vec3 smk = k == 0 ? R.sm0 : R.sm1;
        float dth = (k < 2 && R.sHit[k]) ? asin(min(abs(smk.x), 1.0)) : 0.0;
        float muE = (k < 2 && R.sHit[k]) ? surfCos(g, uCam.x, R.b, R.q, rc / sqrt(max(1.0 - smk.x * smk.x, 1e-30)), smk.x, smk.y, smk.z, hgtSlope(rc)) : g * sqrt(max(R.q, 0.0)) / rc;
        A[k] = vec4(rc, R.ph[k], R.tt[k], cov);
        B[k] = vec4(g * fc, limbOf(muE), 0.3 * fw[k] / rk[k], fph[k]);
        if (k == 0) dt0 = dth;
        if (k == 1) dt1 = dth;
    }
    cSky = vec4(skyEnd ? R.dir : vec3(1.0, 0.0, 0.0), uintBitsToFloat(0x3F800000u | (flags << 16u) | uint(round(clamp(cover, 0.0, 1.0) * 65535.0))));
    c0a = A[0];
    c0b = uvec4(floatBitsToUint(B[0].x), floatBitsToUint(B[0].y), packHalf2x16(clamp(B[0].zw, vec2(0.0), vec2(4.0))), floatBitsToUint(dt0));
    c1a = A[1];
    c1b = uvec4(floatBitsToUint(B[1].x), floatBitsToUint(B[1].y), packHalf2x16(clamp(B[1].zw, vec2(0.0), vec2(4.0))), floatBitsToUint(dt1));
    c2a = A[2];
    c3a = A[3];
    c23b = uvec4(packHalf2x16(B[2].xy), packHalf2x16(clamp(B[2].zw, vec2(0.0), vec2(4.0))), packHalf2x16(B[3].xy), packHalf2x16(clamp(B[3].zw, vec2(0.0), vec2(4.0))));
}
)";

static const char* const kKerrSkyCacheShadePart = R"(
uniform sampler2D uTex;
uniform sampler2D uDF;
uniform sampler2D uWhite;
uniform sampler2D uCSky;
uniform sampler2D uC0a;
uniform usampler2D uC0b;
uniform sampler2D uC1a;
uniform usampler2D uC1b;
uniform sampler2D uC2a;
uniform sampler2D uC3a;
uniform usampler2D uC23b;
uniform mat3 uKs;
uniform float uBright;
uniform int uSky;
uniform int uDisc;
uniform vec4 uDR;
uniform vec4 uDT;
uniform ivec3 uDN;
uniform int uWhiteMode;
uniform int uRaw;
uniform int uTone;
uniform float uEV;
uniform float uKey;
uniform float uLw;
uniform float uAll;
uniform int uGas;
uniform float uGasTau;
uniform float uGasCam;
uniform int uGasFoot;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 discOut;
layout(location = 2) out vec4 skyOut;
layout(location = 3) out vec4 maskOut;
// (kKerrSkyMainPart's functions, the same text)
float gEvF = 1.0;
void cardExposure(vec4 e, inout float inv, inout float lw) {
    if (uTone == 1) { if (e.a > 0.5 && e.g > 0.0) { float a0 = uKey / exp(e.b / e.a); inv = a0; gEvF = exp2(uEV); lw = a0 * e.g; } }
    else if (e.r > 0.0) { inv = 1.0 / e.r; gEvF = exp2(uEV); }
}
vec3 toneRGB(vec3 c, float lw) {
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (!(y > 0.0)) return vec3(0.0);
    if (isinf(y) || (lw > 0.0 && y >= lw)) return vec3(1.0);
    float d = lw > 0.0 ? y * (1.0 + y / (lw * lw)) / (1.0 + y) : y / (1.0 + y);
    vec3 o = c * (d / y);
    float m = max(o.r, max(o.g, o.b));
    return m > 1.0 ? (d < 1.0 ? mix(vec3(d), o, (1.0 - d) / (m - d)) : vec3(1.0)) : o;
}
vec2 mapUV(vec3 v) {
    vec3 g = uKs * v;
    float l = atan(g.y, g.x), b = asin(clamp(g.z, -1.0, 1.0));
    return vec2(0.5 - l / (2.0 * PI), 0.5 - b / PI);
}
vec3 encS(vec3 l) { l = clamp(l, 0.0, 1.0); return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
vec3 allLight(vec3 c, float s, float T) {
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722)), q = T * uAll;
    q *= q;
    return y > 0.0 ? c * (q * q * s / y) : vec3(0.0);
}
vec3 lightOfT(float T) {
    float c = (log(T) * 0.43429448 - uDT.z) / uDT.w;
    if (c < 0.0) return vec3(0.0);
    float cc = min(c, float(uDN.y - 1) - 0.001);
    vec3 col = bbAt(cc) * exp2((c - cc) * uDT.w * 3.3219281);
    if (uAll > 0.0) col = allLight(col, 1.0, T);
    return col;
}
vec3 discLightLimb(float r, float g, float gf, float limb) {   // kKerrSkyMainPart's discLightRaw with limbOf(mu) given (the pop pass's)
    float q = (log(r) - uDR.z) / uDR.w;
    if (q < 0.0) return vec3(0.0);
    q = min(q, float(uDN.x - 1) - 0.001);
    int i = int(q);
    float f4 = mix(texelFetch(uDF, ivec2(i, 0), 0).r, texelFetch(uDF, ivec2(i + 1, 0), 0).r, q - float(i));
    float T0 = uDT.x * f4 * sqrt(sqrt(gf)), fc = fcolOf(T0 * uDL.z);
    float T = T0 * g * fc;
    if (!(T > 0.0)) return vec3(0.0);
    return lightOfT(T) * (limb / (fc * fc * fc * fc));
}
vec3 scaledColour(vec3 c) { float m = max(c.r, max(c.g, c.b)); return m > 1.0 ? c / m : c; }
// one crossing (kKerrSkyMainPart pixel()'s loop body at uMode 0): A = (rc, phi, t, cov); its light into acc, accRaw; tr times 1 - cov
void crossing(vec4 A, float ge, float limb, vec2 f, float dth, float inv, inout vec3 acc, inout vec3 accRaw, inout float tr) {
    float rc = A.x, cov = A.w, gf = 1.0;
    if (uGas == 1 && A.z >= 0.0) {
        bool fz = uGasFoot == 0;
        vec2 gl = gasLight(rc, A.y + uGasCam, uGasTau - A.z, fz ? 0.0 : f.x, fz ? 0.0 : f.y, dth);
        gf = gl.x * (1.0 + uGasT.w * gl.y);
        if (isnan(gf) || isinf(gf)) gf = 1.0;
    }
    vec3 raw = discLightLimb(rc, ge, gf, limb);
    vec3 cr = (raw * inv) * gEvF;
    acc += tr * cov * scaledColour(cr);
    accRaw += tr * cov * cr;
    tr *= 1.0 - cov;
}
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 s = texelFetch(uCSky, p, 0);
    uint bits = floatBitsToUint(s.w);
    float cover = float(bits & 0xFFFFu) / 65535.0;
    uint flags = (bits >> 16u) & 0xFu;
    vec2 uv = mapUV(s.xyz);                           // (every pixel, before any branch: the derivatives)
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    ux.x -= floor(ux.x + 0.5); uy.x -= floor(uy.x + 0.5);
    ux = clamp(ux, vec2(-0.25), vec2(0.25)); uy = clamp(uy, vec2(-0.25), vec2(0.25));
    vec3 c = textureGrad(uTex, uv, ux, uy).rgb;
    vec3 back = uSky == 0 ? vec3(0.0) : c * uBright * cover;
    discOut = vec4(0.0);
    if (uDisc == 0) { fragColor = vec4(encS(back), 1.0); skyOut = vec4(back, 1.0); maskOut = vec4(cover); return; }
    vec3 acc = vec3(0.0), accRaw = vec3(0.0);
    float tr = 1.0, lw = uLw, inv = uDT.y;
    if (uWhiteMode == 1) cardExposure(texelFetch(uWhite, ivec2(0, 0), 0), inv, lw);
    if ((flags & 1u) != 0u) {
        uvec4 b = texelFetch(uC0b, p, 0);
        crossing(texelFetch(uC0a, p, 0), uintBitsToFloat(b.x), uintBitsToFloat(b.y), unpackHalf2x16(b.z), uintBitsToFloat(b.w), inv, acc, accRaw, tr);
    }
    if ((flags & 2u) != 0u) {
        uvec4 b = texelFetch(uC1b, p, 0);
        crossing(texelFetch(uC1a, p, 0), uintBitsToFloat(b.x), uintBitsToFloat(b.y), unpackHalf2x16(b.z), uintBitsToFloat(b.w), inv, acc, accRaw, tr);
    }
    if ((flags & 0xCu) != 0u) {
        uvec4 b = texelFetch(uC23b, p, 0);
        if ((flags & 4u) != 0u) { vec2 gL = unpackHalf2x16(b.x); crossing(texelFetch(uC2a, p, 0), gL.x, gL.y, unpackHalf2x16(b.y), 0.0, inv, acc, accRaw, tr); }
        if ((flags & 8u) != 0u) { vec2 gL = unpackHalf2x16(b.z); crossing(texelFetch(uC3a, p, 0), gL.x, gL.y, unpackHalf2x16(b.w), 0.0, inv, acc, accRaw, tr); }
    }
    if (uTone == 1) acc = toneRGB(accRaw, lw);
    vec3 finalLin = acc + tr * back;
    fragColor = vec4(encS(finalLin), 1.0);
    discOut = vec4(uRaw == 1 ? accRaw : acc, 1.0);
    skyOut = vec4(tr * back, 1.0);
    maskOut = vec4(tr * cover);
}
)";

// 0.56.0: the card's exposure: each texel the largest of a 4 x 4 block of the texture below (texels past uN left out); repeated down to one texel
static const char* const kMaxDownFS = R"(#version 330 core
uniform sampler2D uTex;
uniform ivec2 uN;
out vec4 fragColor;
void main() {
    ivec2 b = ivec2(gl_FragCoord.xy) * 4;
    vec4 m = vec4(0.0);
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            ivec2 q = b + ivec2(i, j);
            if (q.x < uN.x && q.y < uN.y) m = max(m, texelFetch(uTex, q, 0));
        }
    fragColor = m;
}
)";

// 0.70.0: the Real look's log-average (blackhole/tone.h, Reinhard et al. 2002 eq. (1)) on the card: each texel sums a 4 x 4 block of the texture below
// (texels past uN left out). uFirst 1: the block is the exposure's samples (brightest channel, Y, Y, 1 on the disc): it adds ln(uDelta Ymax + Y) and counts
// them, Ymax from uMax (the max chain's last texel); 0: it adds the sums and counts below. Every texel carries uMax's brightest channel and Y in .rg, so
// the last one is the whole exposure: (brightest channel, brightest Y, sum of the logarithms, samples)
static const char* const kExpSumFS = R"(#version 330 core
uniform sampler2D uTex;
uniform sampler2D uMax;
uniform ivec2 uN;
uniform int uFirst;
uniform float uDelta;
out vec4 fragColor;
void main() {
    ivec2 b = ivec2(gl_FragCoord.xy) * 4;
    vec4 mx = texelFetch(uMax, ivec2(0, 0), 0);
    float sum = 0.0, n = 0.0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            ivec2 q = b + ivec2(i, j);
            if (q.x >= uN.x || q.y >= uN.y) continue;
            vec4 v = texelFetch(uTex, q, 0);
            if (uFirst == 1) { if (v.a > 0.5 && mx.g > 0.0) { sum += log(uDelta * mx.g + v.b); n += 1.0; } }
            else { sum += v.b; n += v.a; }
        }
    fragColor = vec4(mx.r, mx.g, sum, n);
}
)";

// ---- 0.57.0: the Atom Lab's two heavy loops on the graphics card (compute, GLSL 430; single precision only: no double anywhere) ----
// The Slice view's new dots (atom/cloud_sample.cpp PlaneSampler::tryPoint is the reference, in double): one invocation per ATTEMPT t of a batch. The lab's
// generator (orbit::Mulberry32) is a counter: its n-th number after the state S is a hash of S + (n + 1) 0x6D2B79F5, so attempt t, which takes numbers
// 3t, 3t + 1, 3t + 2, is made here without the attempts before it. The radius x = 2 Z s / n inverts the tail G(x) = e^(-x) H(x) above the plane
// (G(x) = u G(x0)), in logarithms (no underflow far out): ln H(x) - x = ln u + ln G(x0), by Newton's method (d/dx = -f / H) kept in a bracket.
// The direction's sine and cosine come from a polynomial of their own (no driver's sin / cos, whose precision GLSL does not fix).
// Output per attempt: x, y, z (Bohr radii) and w = 1 kept, 0 rejected, -1 the radius came out 0 (the reference then takes 2 numbers, not 3).
static const char* const kSliceDotsCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) writeonly buffer Out { vec4 res[]; };
uniform uint uSeed;
uniform int uTries;
uniform int uAxis;
uniform float uOff;
uniform float uX0;
uniform float uLnG0;
uniform float uScale;
uniform float uBound;
uniform int uAng;
uniform int uAngIm;
uniform float uCIm;
uniform int uNh;
uniform float uH[16];
uniform float uC[16];
uniform int uStride;
uniform int uFirst;

uint mulberry(uint n) {
    uint s = uSeed + (n + 1u) * 0x6D2B79F5u;
    uint t = (s ^ (s >> 15u)) * (1u | s);
    t = (t + ((t ^ (t >> 7u)) * (61u | t))) ^ t;
    return t ^ (t >> 14u);
}
float poly(int which, float x) {
    float v = 0.0;
    for (int i = 15; i >= 0; i--) {
        if (i >= uNh) continue;
        v = v * x + (which == 0 ? uH[i] : uC[i]);
    }
    return v;
}
float angular(int a, vec3 p) {
    float x = p.x, y = p.y, z = p.z, r2 = x * x + y * y + z * z;
    if (a == 0) return 1.0;
    if (a == 1) return x;
    if (a == 2) return y;
    if (a == 3) return z;
    if (a == 4) return 3.0 * z * z - r2;
    if (a == 5) return x * z;
    if (a == 6) return y * z;
    if (a == 7) return x * y;
    if (a == 8) return x * x - y * y;
    if (a == 9) return z * (5.0 * z * z - 3.0 * r2);
    if (a == 10) return x * (5.0 * z * z - r2);
    if (a == 11) return y * (5.0 * z * z - r2);
    if (a == 12) return x * y * z;
    if (a == 13) return z * (x * x - y * y);
    if (a == 14) return x * (x * x - 3.0 * y * y);
    return y * (3.0 * x * x - y * y);
}
// cos and sin of 2 pi t, t in [0, 1): a quarter turn taken out, then Taylor series on [-pi/4, pi/4] (error below 4e-9 before rounding)
vec2 cosSinTurn(float t) {
    float q = floor(4.0 * t + 0.5);
    float a = 6.28318530717958648 * (t - 0.25 * q);
    float a2 = a * a;
    float c = 1.0 + a2 * (-0.5 + a2 * (1.0 / 24.0 + a2 * (-1.0 / 720.0 + a2 * (1.0 / 40320.0))));
    float s = a * (1.0 + a2 * (-1.0 / 6.0 + a2 * (1.0 / 120.0 + a2 * (-1.0 / 5040.0 + a2 * (1.0 / 362880.0)))));
    int k = int(q) & 3;
    if (k == 0) return vec2(c, s);
    if (k == 1) return vec2(-s, c);
    if (k == 2) return vec2(-c, -s);
    return vec2(s, -c);
}
float lnTail(float x) { return log(max(poly(0, x), 1e-37)) - x; }

void main() {
    int t = int(gl_GlobalInvocationID.x);
    if (t >= uTries) return;
    uint n0 = uint(uStride) * uint(t) + uint(uFirst);
    uint k1 = mulberry(n0), k2 = mulberry(n0 + 1u), k3 = mulberry(n0 + 2u);
    // 1 - k1 / 2^32, in (0, 1]
    float u = (float(~k1) + 1.0) * 2.3283064365386963e-10;
    float target = log(u) + uLnG0;
    float lo = uX0, hi = uX0 + 4.0;
    for (int i = 0; i < 40; i++) {
        if (!(lnTail(hi) > target) || hi >= 1e4) break;
        lo = hi; hi = uX0 + 2.0 * (hi - uX0);
    }
    float x = 0.5 * (lo + hi);
    for (int i = 0; i < 60; i++) {
        float h = poly(0, x);
        float g = log(max(h, 1e-37)) - x - target;
        if (g > 0.0) lo = x; else hi = x;
        float f = poly(1, x);
        float nx = f > 0.0 ? x + g * h / f : 0.5 * (lo + hi);
        if (!(nx > lo && nx < hi)) nx = 0.5 * (lo + hi);
        float tol = 9.5367431640625e-7 * (1.0 + x);
        if (abs(nx - x) <= tol || hi - lo <= tol) { x = nx; break; }
        x = nx;
    }
    float s = x * uScale;
    float rho = sqrt(max(0.0, s * s - uOff * uOff));
    vec2 cs = cosSinTurn(float(k2) * 2.3283064365386963e-10);
    float a = rho * cs.x, b = rho * cs.y;
    vec3 q = uAxis == 2 ? vec3(a, b, uOff) : vec3(a, uOff, b);
    if (!(s > 0.0)) { res[t] = vec4(q, -1.0); return; }
    vec3 un = q / s;
    float re = angular(uAng, un);
    float a2 = re * re;
    if (uAngIm >= 0) { float im = angular(uAngIm, un); a2 = 0.5 * (re * re + uCIm * uCIm * im * im); }
    bool kept = !(float(k3) * 2.3283064365386963e-10 * uBound > a2);
    res[t] = vec4(q, kept ? 1.0 : 0.0);
}
)";

// 0.91.0: the Slice of a Dirac state (atom/dirac_cloud.cpp tryDiracOnPlane, the processor's exact reference): attempt t takes the numbers uStride t (+ 1, + 2).
// The radius r >= |off| has the plane's density D(r) / r: the processor solves pc(r) = c0 + u (1 - c0) on its table (cubic Hermite); here the same equation
// in the tail, 1 - pc(r) = (1 - c0)(1 - u), on the table's tail (tab: r, 1 - pc, -pd), so single precision keeps the tail's relative digits far out.
static const char* const kDiracSliceCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) writeonly buffer Out { vec4 res[]; };
layout(std430, binding = 1) readonly buffer Tab { vec4 tab[]; };
uniform uint uSeed;
uniform int uTries;
uniform int uAxis;
uniform float uOff;
uniform float uA;
uniform float uTail0;
uniform int uL;
uniform int uKeep;
uniform int uStride;
uniform int uN;

uint mulberry(uint n) {
    uint s = uSeed + (n + 1u) * 0x6D2B79F5u;
    uint t = (s ^ (s >> 15u)) * (1u | s);
    t = (t + ((t ^ (t >> 7u)) * (61u | t))) ^ t;
    return t ^ (t >> 14u);
}
// cos and sin of 2 pi t, t in [0, 1) (as kSliceDotsCS)
vec2 cosSinTurn(float t) {
    float q = floor(4.0 * t + 0.5);
    float a = 6.28318530717958648 * (t - 0.25 * q);
    float a2 = a * a;
    float c = 1.0 + a2 * (-0.5 + a2 * (1.0 / 24.0 + a2 * (-1.0 / 720.0 + a2 * (1.0 / 40320.0))));
    float s = a * (1.0 + a2 * (-1.0 / 6.0 + a2 * (1.0 / 120.0 + a2 * (-1.0 / 5040.0 + a2 * (1.0 / 362880.0)))));
    int k = int(q) & 3;
    if (k == 0) return vec2(c, s);
    if (k == 1) return vec2(-s, c);
    if (k == 2) return vec2(-c, -s);
    return vec2(s, -c);
}

void main() {
    int t = int(gl_GlobalInvocationID.x);
    if (t >= uTries) return;
    uint n0 = uint(uStride) * uint(t);
    uint k1 = mulberry(n0), k2 = mulberry(n0 + 1u), k3 = mulberry(n0 + 2u);
    // 1 - u = (2^32 - k1) / 2^32, rounded once (k1 = 0: 1)
    float om = k1 == 0u ? 1.0 : float(0u - k1) * 2.3283064365386963e-10;
    float T = uTail0 * om;
    float r = 0.0;
    if (T >= tab[0].y) r = tab[0].x;
    else if (!(T > 0.0)) r = tab[uN - 1].x;
    else {
        int lo = 0, hi = uN - 1;                 // the tail falls from 1 (node 0) to 0: hi = the first node whose tail is below T
        for (int i = 0; i < 16 && hi - lo > 1; i++) {
            int mid = (lo + hi) / 2;
            if (tab[mid].y < T) hi = mid; else lo = mid;
        }
        vec4 A = tab[lo], B = tab[hi];
        float a = A.x, b = B.x, h = B.x - A.x;
        for (int it = 0; it < 40; it++) {
            float m = 0.5 * (a + b);
            if (m == a || m == b) break;
            float s = (m - A.x) / h, s2 = s * s, s3 = s2 * s;
            float c = (2.0 * s3 - 3.0 * s2 + 1.0) * A.y + (s3 - 2.0 * s2 + s) * A.z * h + (-2.0 * s3 + 3.0 * s2) * B.y + (s3 - s2) * B.z * h;
            if (c > T) a = m; else b = m;
        }
        r = 0.5 * (a + b);
    }
    float rk = max(uA, r);
    float sp = sqrt(max(0.0, rk * rk - uA * uA));
    vec2 cs = cosSinTurn(float(k2) * 2.3283064365386963e-10);
    float u = sp * cs.x, v = sp * cs.y;
    vec3 q = uAxis == 2 ? vec3(u, v, uOff) : vec3(u, uOff, v);
    if (uKeep == 0) { res[t] = vec4(q, 1.0); return; }
    if (!(rk > 0.0)) { res[t] = vec4(q, -1.0); return; }
    float cz = q.z / rk;
    float w0 = max(0.0, 1.0 - cz * cz), w = 1.0;
    for (int i = 0; i < 8; i++) if (i < uL) w *= w0;
    bool kept = float(k3) * 2.3283064365386963e-10 < w;
    res[t] = vec4(q, kept ? 1.0 : 0.0);
}
)";

// 0.93.0: a parabolic state's cloud of hydrogen in an electric field (atom/stark.h samplePar, the exact reference): point t takes the generator's numbers
// 4t .. 4t + 3. The part (x f1 f2 or f1 y f2) from the first, exact: k0 < uShareK = ceil(share 2^32). x and y by bisection on the tail's logarithm,
// ln(Q(x) / Q(0)) - x = ln(1 - u) (Q: the tail's polynomial, its coefficients divided by Q(0)); phi from the fourth. Every point is kept (w = 1).
static const char* const kStarkCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) writeonly buffer Out { vec4 res[]; };
uniform uint uSeed;
uniform int uTries;
uniform uint uShareK;
uniform float uN;
uniform ivec4 uNq;
uniform vec4 uXmax;
uniform float uQ[64];

uint mulberry(uint n) {
    uint s = uSeed + (n + 1u) * 0x6D2B79F5u;
    uint t = (s ^ (s >> 15u)) * (1u | s);
    t = (t + ((t ^ (t >> 7u)) * (61u | t))) ^ t;
    return t ^ (t >> 14u);
}
// cos and sin of 2 pi t, t in [0, 1) (as kSliceDotsCS)
vec2 cosSinTurn(float t) {
    float q = floor(4.0 * t + 0.5);
    float a = 6.28318530717958648 * (t - 0.25 * q);
    float a2 = a * a;
    float c = 1.0 + a2 * (-0.5 + a2 * (1.0 / 24.0 + a2 * (-1.0 / 720.0 + a2 * (1.0 / 40320.0))));
    float s = a * (1.0 + a2 * (-1.0 / 6.0 + a2 * (1.0 / 120.0 + a2 * (-1.0 / 5040.0 + a2 * (1.0 / 362880.0)))));
    int k = int(q) & 3;
    if (k == 0) return vec2(c, s);
    if (k == 1) return vec2(-s, c);
    if (k == 2) return vec2(-c, -s);
    return vec2(s, -c);
}
// ln(e^-x Q(x) / Q(0)) for tail w (Horner, highest coefficient first)
float tailLn(int w, int nq, float x) {
    float s = uQ[w * 16 + nq - 1];
    for (int i = 14; i >= 0; i--) if (i < nq - 1) s = s * x + uQ[w * 16 + i];
    return log(max(s, 1.0e-30)) - x;
}
float invertTail(int w, int nq, float xmax, uint k) {
    if (k == 0u) return 0.0;                               // 1 - u = 1: x = 0 (as the processor)
    float lnT = log(float(0u - k) * 2.3283064365386963e-10);
    float a = 0.0, b = xmax;
    for (int it = 0; it < 64; it++) {
        float m = 0.5 * (a + b);
        if (m == a || m == b) break;
        if (tailLn(w, nq, m) > lnT) a = m; else b = m;
    }
    return 0.5 * (a + b);
}

void main() {
    int t = int(gl_GlobalInvocationID.x);
    if (t >= uTries) return;
    uint n0 = 4u * uint(t);
    uint k0 = mulberry(n0), k1 = mulberry(n0 + 1u), k2 = mulberry(n0 + 2u), k3 = mulberry(n0 + 3u);
    bool one = k0 < uShareK;
    int wx = one ? 0 : 2, wy = one ? 1 : 3;
    float X = invertTail(wx, uNq[wx], uXmax[wx], k1);
    float Y = invertTail(wy, uNq[wy], uXmax[wy], k2);
    float xi = uN * X, eta = uN * Y;
    float rho = sqrt(xi * eta);
    vec2 cs = cosSinTurn(float(k3) * 2.3283064365386963e-10);
    res[t] = vec4(rho * cs.x, rho * cs.y, 0.5 * (xi - eta), one ? 1.0 : 2.0);
}
)";

// 0.64.0: Saturn's rings per pixel on the graphics card (Vulkan), the processor's triangles (orbit/ring_draw.h ringTriangles) as the reference: the same
// 128 angular steps with straight chords (a pixel's radius is measured along its step's middle direction and divided by cos(half a step), so the chords'
// edges are the processor's), the same half (the step's middle towards you or away), the same drawn bands (inner and outer edge in planet radii, opacity,
// light: uBands, sorted) and the planet's shadow (F < 0, as ringShadowF, at the pixel's own point of the ring plane). 0.98.0: ringAt gives the ring's own
// light in linear light and its blocked share (orbit/ring_light.h), no light in the shadow; kRingsFS draws it premultiplied through the picture's sRGB view
// (render/vk_draw2d.h beginLinear), kRingsProbeCS gives the same function at listed points (the start-up check and the tests: orbit/ring_check.h).
// 0.99.3: each pixel's radius is exact (circles, not the 128 chords) and its half is set by the split plane (orbit/ring_draw.h ringSplitPlane: in 3D the
// ball's polar plane from the camera), which the processor's triangles are cut at exactly.
static const char* const kRingsHeadFSPart = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec4 vParam;
out vec4 fragColor;
)";
static const char* const kRingsHeadCSPart = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Pts { vec2 pts[]; };
layout(std430, binding = 1) writeonly buffer Res { vec4 res[]; };
uniform int uCount;
)";
static const char* const kRingsPart = R"(
uniform vec2 uCen;          // the planet's middle (points)
uniform float uR;           // its equatorial radius (points)
uniform vec3 uE1;           // the ring plane's axes (screen frame: right, up, towards you)
uniform vec3 uE2;
uniform vec3 uK0;           // the screen frame to the planet's frame (rows), the pole axis then divided by uSz
uniform vec3 uK1;
uniform vec3 uK2;
uniform float uSz;
uniform vec3 uLb;           // the Sun in that frame
uniform int uBack;          // 1: the half away from you
uniform int uNb;
uniform vec3 uTint;         // the drawn tint (sRGB)
uniform float uLightK;      // 0.85.0 (R1): the sunlight factor, true dimming times the exposure (1: even lighting)
uniform vec4 uBands[768];   // 0.75.1: a0, a1 (planet radii), i0 * 1024 + n (the band's measurements in the profile), cover
uniform vec3 uPole;         // 0.75.1: the pole (screen frame); each pixel works out its own viewing slant mu (orbit/ring_draw.h ringMu)
uniform float uMu0;         // the Sun's slant
uniform int uSunlit;        // 1: the face you see is the lit one
uniform vec4 uTau[1971];    // the profile's optical depths (render/ring_card.h kRingCardTauVec4), four to a vec4
uniform ivec4 uAlbIdx;      // the measurement indices where the albedo's region changes (B, Division, A, beyond), and the albedos (C and D, B, Division, A; beyond)
uniform vec4 uAlbVal;
uniform float uAlbF;
uniform vec2 uPP;           // 0.75.0: the pinhole camera (orbit/ring_draw.h RingFrame): the principal point (points), zr (the radius over the middle's distance
uniform float uZr;          // in front of the camera; 0: the flat map) and the near plane over that distance
uniform float uWn;
uniform vec3 uSun;          // 0.120.0: the unit direction to the Sun (screen frame): each pixel's phase angle (orbit/ring_phase.h ringPhaseAngle)
uniform vec4 uSurgeA;       // 0.120.0: the opposition surge of regions C, B, Division, A (Deau et al. 2009 Table 3): Ip / Ib, and 1 / 2w in 1/rad
uniform vec4 uSurgeK;
uniform vec4 uSplit;        // 0.99.3: the halves' plane (orbit/ring_draw.h ringSplitPlane): front where dot(uSplit.xyz, q) > uSplit.w; in 3D the ball's polar plane from the camera
vec3 ringDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
float ringShadow(vec3 q) {
    vec3 qb = vec3(dot(uK0, q), dot(uK1, q), dot(uK2, q) / uSz);
    float LL = dot(uLb, uLb);
    float t = -dot(qb, uLb) / LL;
    vec3 d = qb + t * uLb;
    float f = dot(d, d) - 1.0;
    return t <= 0.0 ? max(f, 1e-3) : f;
}
vec4 ringAt(vec2 p) {
    // 0.75.0: the pixel's line of sight meets the ring plane at A e1 + B e2 (planet radii): the pinhole's u (1 - zr qz) = cu + qx, v (1 - zr qz) = cv + qy
    // solved for A and B (zr = 0: the flat map's inverse, as before); nearer than the near plane, or behind the camera: nothing
    float u = (p.x - uPP.x) / uR, v = -(p.y - uPP.y) / uR, cu = (uCen.x - uPP.x) / uR, cv = -(uCen.y - uPP.y) / uR;
    float m00 = uE1.x + u * uZr * uE1.z, m01 = uE2.x + u * uZr * uE2.z, m10 = uE1.y + v * uZr * uE1.z, m11 = uE2.y + v * uZr * uE2.z;
    float det = m00 * m11 - m01 * m10;
    if (abs(det) < 1e-6 || uNb <= 0) return vec4(0.0);
    float A = ((u - cu) * m11 - m01 * (v - cv)) / det;
    float B = (m00 * (v - cv) - (u - cu) * m10) / det;
    if (uZr != 0.0 && !(1.0 - uZr * (A * uE1.z + B * uE2.z) >= uWn)) return vec4(0.0);
    // 0.99.3: the pixel's own radius, a true circle (until 0.99.2 measured along its 1/128 step's middle and divided by cos(half a step): the processor's
    // straight chords, which the processor's triangles keep), and its half by the split plane through the point itself (until 0.99.2 the step's middle's z)
    vec3 q = A * uE1 + B * uE2;
    if ((dot(uSplit.xyz, q) > uSplit.w) == (uBack != 0)) return vec4(0.0);
    float re = length(vec2(A, B));
    if (re < uBands[0].x) return vec4(0.0);
    int lo = 0;
    int hi = uNb - 1;
    for (int k = 0; k < 12; k++) {
        if (lo >= hi) break;
        int m = (lo + hi + 1) / 2;
        if (uBands[m].x <= re) lo = m; else hi = m - 1;
    }
    vec4 b = uBands[lo];
    if (re >= b.y) return vec4(0.0);
    float F = ringShadow(q);
    // 0.75.1: this pixel's own slant: the camera is at one height over the plane, so mu = h / (the distance to the point) (orbit/ring_draw.h ringMu), in the middle's
    // distance as the unit; the flat map: |pole.z|
    float mu;
    if (uZr == 0.0) mu = abs(uPole.z);
    else {
        float Fl = uR / uZr, ux = (uCen.x - uPP.x) / Fl, uy = -(uCen.y - uPP.y) / Fl;
        vec3 vv = vec3(ux + uZr * q.x, uy + uZr * q.y, 1.0 - uZr * q.z);
        mu = abs(uPole.x * ux + uPole.y * uy - uPole.z) / length(vv);
    }
    mu = max(mu, 0.004);
    // 0.120.0: the phase angle at the point (orbit/ring_phase.h ringPhaseAngle): the Sun's direction against the camera's, 2 atan2(|s - v|, |s + v|), and each region's
    // opposition surge 1 + (Ip / Ib) exp(-alpha / 2w) times its albedo (the F ring and the Cassini Division: none)
    vec3 vw = vec3(0.0, 0.0, 1.0);
    if (uZr != 0.0) {
        float Fl = uR / uZr, ux = (uCen.x - uPP.x) / Fl, uy = -(uCen.y - uPP.y) / Fl;
        vw = normalize(vec3(-(ux + uZr * q.x), -(uy + uZr * q.y), 1.0 - uZr * q.z));
    }
    float ph = 2.0 * atan(length(uSun - vw), length(uSun + vw));
    vec4 albV = uAlbVal * (vec4(1.0) + uSurgeA * exp(-ph * uSurgeK));
    // the means over the band's measurements: the blocked share 1 - exp(-tau / mu) and the light (albedo / 0.5 x shine(tau, mu, mu0, face): orbit/saturn_rings.h),
    // every measurement alike; the dark face's (exp(-tau/mu0) - exp(-tau/mu)) mu0 / (mu0 - mu) as tau / mu exp(-tau m) phi(-u), m and u below
    // (the same function without the difference of two nearly equal numbers, which single precision cannot hold when mu is near mu0)
    int ni = int(b.z + 0.5);
    int i0 = ni / 1024, n = ni - i0 * 1024;
    float imu = 1.0 / mu, imu0 = 1.0 / max(uMu0, 1e-3), sb = 0.0, ss = 0.0;
    for (int j = i0; j < i0 + n; j++) {
        float tau = uTau[j >> 2][j & 3];
        sb += 1.0 - exp(-tau * imu);
        float alb = j < uAlbIdx.x ? albV.x : j < uAlbIdx.y ? albV.y : j < uAlbIdx.z ? albV.z : j < uAlbIdx.w ? albV.w : uAlbF;
        float sh;
        if (uSunlit != 0) sh = (1.0 / (1.0 + mu * imu0)) * (1.0 - exp(-tau * (imu + imu0)));
        else {
            // 0.99.2: m = min(1/mu, 1/mu0), u = tau |1/mu - 1/mu0| >= 0, phi(-u) = (1 - exp(-u)) / u, so every exp has an argument <= 0
            // (orbit/ring_light.h ringDarkShineF). Until 0.99.1 exp(tau (1/mu - 1/mu0)) overflowed to Inf at low slant and 0 x Inf gave NaN.
            float m = min(imu, imu0), u = tau * abs(imu - imu0);
            float phi = u < 1e-3 ? 1.0 - 0.5 * u + u * u * (1.0 / 6.0) : (1.0 - exp(-u)) / u;
            sh = tau * imu * exp(-tau * m) * phi;
        }
        ss += alb * 2.0 * sh;                       // (0.98.0: albedo x the formula / 0.5, orbit/ring_light.h; until 0.97 albedo / 0.5 x it)
    }
    float alpha = sb / float(n) * b.w, shine = ss / float(n) * b.w;
    // 0.98.0 (28 Nov review): the ring's own light in LINEAR light, never capped (orbit/ring_light.h ringLightOf): the tint (sRGB) decoded and divided by its
    // luminance, times the light and the sunlight factor (R1); 0 in the planet's shadow. The draw blends it premultiplied into the picture's sRGB view:
    // E + (1 - alpha) I_bg in linear light. Until 0.97: the encoded tint x min(1, light / alpha), blended by alpha in sRGB values.
    vec3 tl = ringDecode(uTint);
    tl /= dot(tl, vec3(0.2126, 0.7152, 0.0722));
    vec3 e = F >= 0.0 ? tl * (shine * uLightK) : vec3(0.0);
    return vec4(e, alpha);
}
)";
static const char* const kRingsMainFSPart = R"(
uniform int uAA;            // 1: the picture with 4 samples: the function at the 4 sample places, averaged in linear light (the triangles' multisampling)
uniform float uPx;          // points per pixel
void main() {
    if (uAA != 0) {
        vec4 s1 = ringAt(vUV + vec2(-0.125, -0.375) * uPx), s2 = ringAt(vUV + vec2(0.375, -0.125) * uPx);
        vec4 s3 = ringAt(vUV + vec2(-0.375, 0.125) * uPx), s4 = ringAt(vUV + vec2(0.125, 0.375) * uPx);
        float a = 0.25 * (s1.a + s2.a + s3.a + s4.a);
        if (a <= 0.0) discard;
        fragColor = vec4(0.25 * (s1.rgb + s2.rgb + s3.rgb + s4.rgb), a);   // 0.98.0: the mean light and the mean blocked share (orbit/ring_light.h ringAverage4); 0.102.1: 4 evals instead of 5
        return;
    }
    vec4 c = ringAt(vUV);
    if (c.a <= 0.0) discard;
    fragColor = c;
}
)";
static const char* const kRingsMainCSPart = R"(
void main() {
    int n = int(gl_GlobalInvocationID.x);
    if (n >= uCount) return;
    res[n] = ringAt(pts[n]);
}
)";

// 0.64.0: the Classic Cloud 3D dots from the card's cloud buffer (atom/cloud_dots.cpp projectCloud + buildClassic3D are the reference): each dot put on the
// picture (the same mild perspective), its depth band (far, middle, near: > 0.35, -0.35 .. 0.35, < -0.35 of the cloud's radius) and its colour group; then
// the dots' squares (Renderer2D::Blob, kind 5: the shader picks the group's colour) written band by band, inside a band group by group: the processor's
// order of the groups (inside one band and group every square has the same colour, opacity and size, so their order does not change the blend). Three
// steps: 0 each dot's key (band x groups + group, or none) counted; 1 the keys' starts; 2 each dot's square at its key's next place (the places after
// the last square: none). uCounts: the counts, then the starts (used up as cursors), then the total.
// 0.65.0: the side view with every electron too (uSide = 1; atom/cloud_dots.cpp sideDots + sideBlobs, or the Glow's glowBlobs: the reference): x across and
// z up, no perspective, one band; the dots group by group; Classic squares (kind 5) or Glow's soft dots (kind 6), whose dots are also counted per 8 x 8-point
// cell for the exposure (read back, then steps 1 and 2 with the dots' light in uWeight).
// The Slice (uSide = 2; atom_view.cpp's Slice loop: the reference): each dot's square or soft dot written at its own index (the processor draws them in dot
// order, unsorted), a dot not shown (off the plane's slab, its group 255, or off the picture) as an empty one (size and opacity 0); step 0 counts the
// Glow's cells, step 2 writes the dots.
static const char* const kClassicCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Pos { float pos[]; };
layout(std430, binding = 1) readonly buffer Grp { uint grp[]; };
layout(std430, binding = 2) buffer Keys { uint keys[]; };
layout(std430, binding = 3) buffer Counts { uint counts[]; };
layout(std430, binding = 4) writeonly buffer Out { vec4 outb[]; };
layout(std430, binding = 5) buffer Cells { uint cells[]; };   // 0.65.0: the side view's Glow: its dots counted per 8 x 8-point cell (the exposure's grid)
uniform int uStep;
uniform int uCnt;
uniform int uNg;
uniform vec4 uCam0;                         // cx, cy (points), pxm (points per metre), ext (the cloud's radius, m)
uniform vec4 uCam1;                         // cos yaw, sin yaw, cos pitch, sin pitch
uniform vec2 uView;                         // the picture (points)
uniform float uWeight;                      // cloudDotWeight
uniform vec4 uBand[3];                      // a band's opacity and size (cloud_dots.h kDepthBand)
uniform vec4 uGroupA[25];                   // .x: a group colour's own opacity (0.114.0: 25, the Rabi mode's grey group 24 too)
uniform int uSide;                          // 0.65.0: 1 = the side view (cloud_dots.cpp sideDots: x and z, no perspective, one band; uBand[0] its opacity and size)
uniform float uKind;                        // the blob's kind: 5 a square (Classic), 6 a soft dot (Glow)
uniform ivec2 uCells;                       // the side view's Glow: the grid's width and height in cells (0 0: no cells counted)
uniform vec4 uSlice;                        // the Slice (uSide 2): the cut's offset and the slab's half thickness (m), 1 for a horizontal cut, the dot's offset (points)

void main() {
    int i = int(gl_GlobalInvocationID.x);
    int nk = 3 * uNg;
    if (uStep == 1) {
        if (i != 0) return;
        uint s = 0u;
        for (int k = 0; k < nk; k++) { counts[nk + k] = s; s += counts[k]; }
        counts[2 * nk] = s;
        return;
    }
    if (i >= uCnt) return;
    if (uSide == 2) {                           // the Slice: as atom_view.cpp, x across and z (a horizontal cut: y) up
        bool hz = uSlice.z > 0.5;
        float px = pos[3 * i], pu = hz ? pos[3 * i + 1] : pos[3 * i + 2], pd = hz ? pos[3 * i + 2] : pos[3 * i + 1];
        float X = uCam0.x + px * uCam0.z, Y = uCam0.y - pu * uCam0.z;
        uint g = (grp[i >> 2] >> (8u * uint(i & 3))) & 255u;
        bool shown = !(abs(pd - uSlice.x) > uSlice.y) && g != 255u && int(g) < uNg && !(X < -2.0 || X > uView.x || Y < -2.0 || Y > uView.y);
        if (uStep == 0) {
            if (shown && uCells.x > 0) {            // (glowBlobs: the cell of int(x / 8), int(y / 8), clamped into the grid)
                int cx = clamp(int(X / 8.0), 0, uCells.x - 1), cy = clamp(int(Y / 8.0), 0, uCells.y - 1);
                atomicAdd(cells[cy * uCells.x + cx], 1u);
            }
            return;
        }
        float a = shown ? clamp(uBand[0].x * uWeight, 0.0, 1.0) * uGroupA[int(min(g, 24u))].x : 0.0;
        outb[5 * i] = vec4(X + uSlice.w, Y + uSlice.w, shown ? 0.5 * uBand[0].y : 0.0, uKind);
        outb[5 * i + 1] = vec4(shown ? float(g) : 0.0, 0.0, 0.0, 0.0);
        outb[5 * i + 2] = vec4(0.0, 0.0, 0.0, a);
        outb[5 * i + 3] = vec4(0.0);
        outb[5 * i + 4] = vec4(0.0);
        return;
    }
    if (uStep == 0 && uSide == 1) {             // the side view: as sideDots, x across and z up, in view while X - 1 and Y - 1 are within (-2, w) and (-2, h)
        float sx = uCam0.x + pos[3 * i] * uCam0.z - 1.0, sy = uCam0.y - pos[3 * i + 2] * uCam0.z - 1.0;
        uint sg = (grp[i >> 2] >> (8u * uint(i & 3))) & 255u;
        uint skey = 0xFFFFFFFFu;
        if (sx > -2.0 && sx < uView.x && sy > -2.0 && sy < uView.y && int(sg) < uNg) {
            skey = sg;
            atomicAdd(counts[skey], 1u);
            if (uCells.x > 0) {                     // (glowBlobs: the cell of int(x / 8), int(y / 8), clamped into the grid)
                int cx = clamp(int((sx + 1.0) / 8.0), 0, uCells.x - 1), cy = clamp(int((sy + 1.0) / 8.0), 0, uCells.y - 1);
                atomicAdd(cells[cy * uCells.x + cx], 1u);
            }
        }
        keys[3 * i] = skey; keys[3 * i + 1] = floatBitsToUint(sx + 1.0); keys[3 * i + 2] = floatBitsToUint(sy + 1.0);
        return;
    }
    if (uStep == 0) {
        float x = pos[3 * i], y = pos[3 * i + 1], z = pos[3 * i + 2];
        float x1 = x * uCam1.x - y * uCam1.y, y1 = x * uCam1.y + y * uCam1.x;
        float dep = y1 * uCam1.z - z * uCam1.w, up = y1 * uCam1.w + z * uCam1.z;
        float f = 1.0 / (1.0 + dep / (4.0 * uCam0.w));
        float X = uCam0.x + x1 * uCam0.z * f, Y = uCam0.y - up * uCam0.z * f, D = dep / uCam0.w;
        uint g = (grp[i >> 2] >> (8u * uint(i & 3))) & 255u;
        uint key = 0xFFFFFFFFu;
        if (!(X < 0.0 || X > uView.x || Y < 0.0 || Y > uView.y) && int(g) < uNg) {
            int band = D > 0.35 ? 0 : D >= -0.35 ? 1 : 2;
            key = uint(band * uNg) + g;
            atomicAdd(counts[key], 1u);
        }
        keys[3 * i] = key; keys[3 * i + 1] = floatBitsToUint(X); keys[3 * i + 2] = floatBitsToUint(Y);
        return;
    }
    uint total = counts[2 * nk];
    if (uint(i) >= total) { for (int k = 0; k < 5; k++) outb[5 * i + k] = vec4(0.0, 0.0, 0.0, k == 0 ? 5.0 : 0.0); }
    uint key = keys[3 * i];
    if (key == 0xFFFFFFFFu) return;
    uint p = atomicAdd(counts[nk + int(key)], 1u);
    int band = int(key) / uNg, g = int(key) - band * uNg;
    float a = clamp(uBand[band].x * uWeight, 0.0, 1.0) * uGroupA[g].x;
    outb[5 * p] = vec4(uintBitsToFloat(keys[3 * i + 1]), uintBitsToFloat(keys[3 * i + 2]), 0.5 * uBand[band].y, uKind);
    outb[5 * p + 1] = vec4(float(g), 0.0, 0.0, 0.0);
    outb[5 * p + 2] = vec4(0.0, 0.0, 0.0, a);
    outb[5 * p + 3] = vec4(0.0);
    outb[5 * p + 4] = vec4(0.0);
}
)";

// 0.57.0: a jump with every electron drawn from the card's cloud buffer: each dot's group for this frame (atom_sim.cpp AtomLab::jumpGroups is the reference):
// its fixed group (its shell's colour, uploaded once per jump, 4 a word), shown when its fixed random number, the lab's splitmix64 of i + (pop << 40) as
// z >> 11, is below the share times 2^53, an integer compare (uT0 for the old dots, uT1 for the new, each the 53-bit integer ceil(share 2^53) as (low, high)
// words): the same decision as the processor's double, bit for bit. Written 4 groups a word, read by the cloud's programs as their group attribute.
// ---- 0.92.0: Lambert's problem for a whole grid of departure and arrival dates (the Orbit Lab's porkchop plot), one cell an invocation ----
// The same algorithm as orbit/lambert.cpp (D. Izzo, Celestial Mechanics and Dynamical Astronomy 121 (2015) 1: Householder iterations on T(x), Eq. (18) with the derivatives of
// Eq. (22); the start of Eq. (30) as improved after it; Battin's series, Eq. (20), near x = 1; Algorithm 1 for the velocities), zero revolutions, in single precision with
// the units of porkchop_input (length AU, mu = 1). The processor's double-precision solver is the reference (tests/vk_compare.cpp). A cell with no transfer gets (-1, -1).
// dep, arr: two vec4 a date, its position (AU, w unused) then its velocity (canonical units). res: vec2 a cell, i * uNArr + j: C3 (km^2/s^2) and the arrival speed relative to the planet (km/s).
static const char* const kPorkchopCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) writeonly buffer Out { vec2 res[]; };
layout(std430, binding = 1) readonly buffer Dep { vec4 dep[]; };
layout(std430, binding = 2) readonly buffer Arr { vec4 arr[]; };
uniform int uNDep;
uniform int uNArr;
uniform float uOff;
uniform float uDepStep;
uniform float uArrStep;
uniform float uTU;
uniform float uVK;

// T(x) for lambda lam: Eq. (18); within 0.2 of x = 1 (where 1 - x^2 and psi both go to 0 and single precision would cancel) Battin's series, Eq. (20)
float tofT(float lam, float x) {
    float lam2 = lam * lam;
    float om = 1.0 - x * x;
    float y = sqrt(max(1.0 - lam2 * om, 0.0));
    float T = 0.0;
    if (abs(x - 1.0) < 0.2) {
        float eta = y - lam * x;
        float S1 = 0.5 * (1.0 - lam - x * eta);
        float term = 1.0;
        float sum = 1.0;
        for (int k = 0; k < 60; k++) {
            term = term * (3.0 + float(k)) / (2.5 + float(k)) * S1;
            sum = sum + term;
            if (abs(term) < 1.0e-8 * abs(sum)) break;
        }
        T = 0.5 * (eta * eta * eta * (4.0 / 3.0) * sum + 4.0 * lam * eta);
    } else {
        float psi = 0.0;
        if (x < 1.0) psi = acos(clamp(x * y + lam * om, -1.0, 1.0));
        else psi = acosh(max(1.0, x * y - lam * (x * x - 1.0)));
        T = (psi / sqrt(abs(om)) - x + lam * y) / om;
    }
    return T;
}

// T(x) and its first three derivatives. Away from x = 1 the derivatives are Eq. (22). Eq. (22) divides by 1 - x^2 once for each derivative, which in single precision turns the rounding of T
// into garbage within 0.2 of x = 1 (the processor's double precision has room for it): there the derivatives are central differences of the series, steps 0.02, 0.03 and 0.05.
vec4 tofCurve(float lam, float x) {
    float T = tofT(lam, x);
    if (abs(x - 1.0) < 0.2) {
        float h1 = 0.02;
        float h2 = 0.03;
        float h3 = 0.05;
        float d1 = (tofT(lam, x + h1) - tofT(lam, x - h1)) / (2.0 * h1);
        float d2 = (tofT(lam, x + h2) - 2.0 * T + tofT(lam, x - h2)) / (h2 * h2);
        float d3 = (tofT(lam, x + 2.0 * h3) - 2.0 * tofT(lam, x + h3) + 2.0 * tofT(lam, x - h3) - tofT(lam, x - 2.0 * h3)) / (2.0 * h3 * h3 * h3);
        return vec4(T, d1, d2, d3);
    }
    float lam2 = lam * lam;
    float lam3 = lam2 * lam;
    float om = 1.0 - x * x;
    float y = sqrt(max(1.0 - lam2 * om, 0.0));
    float d1 = (3.0 * T * x - 2.0 + 2.0 * lam3 * x / y) / om;
    float d2 = (3.0 * T + 5.0 * x * d1 + 2.0 * (1.0 - lam2) * lam3 / (y * y * y)) / om;
    float d3 = (7.0 * x * d2 + 8.0 * d1 - 6.0 * (1.0 - lam2) * lam2 * lam3 * x / (y * y * y * y * y)) / om;
    return vec4(T, d1, d2, d3);
}

void main() {
    int id = int(gl_GlobalInvocationID.x);
    if (id >= uNDep * uNArr) return;
    int i = id / uNArr;
    int j = id - i * uNArr;
    res[id] = vec2(-1.0, -1.0);
    float tofD = uOff + uArrStep * float(j) - uDepStep * float(i);
    if (!(tofD > 0.0)) return;
    vec3 r1 = dep[2 * i].xyz;
    vec3 vp1 = dep[2 * i + 1].xyz;
    vec3 r2 = arr[2 * j].xyz;
    vec3 vp2 = arr[2 * j + 1].xyz;
    float n1 = length(r1);
    float n2 = length(r2);
    float c = length(r2 - r1);
    float s = 0.5 * (n1 + n2 + c);
    vec3 i1 = r1 / n1;
    vec3 i2 = r2 / n2;
    vec3 ih = cross(i1, i2);
    float nh = length(ih);
    if (!(nh > 1.0e-6)) return;
    ih = ih / nh;
    float lam = sqrt(max(0.0, 1.0 - c / s));
    vec3 it1 = vec3(0.0);
    vec3 it2 = vec3(0.0);
    if (r1.x * r2.y - r1.y * r2.x < 0.0) { lam = -lam; it1 = cross(i1, ih); it2 = cross(i2, ih); }
    else { it1 = cross(ih, i1); it2 = cross(ih, i2); }
    float T = sqrt(2.0 / (s * s * s)) * (tofD / uTU);
    float T00 = acos(clamp(lam, -1.0, 1.0)) + lam * sqrt(max(0.0, 1.0 - lam * lam));
    float T1 = 2.0 / 3.0 * (1.0 - lam * lam * lam);
    float x = 0.0;
    if (T >= T00) x = pow(T00 / T, 2.0 / 3.0) - 1.0;
    else if (T < T1) x = 2.5 * T1 * (T1 - T) / (T * (1.0 - pow(abs(lam), 5.0) * sign(lam))) + 1.0;
    else x = pow(T / T00, log(2.0) / log(T1 / T00)) - 1.0;   // Izzo Eq. (30): 0 at T00, 1 at T1 (0.97.3: the exponent was inverted, as in lambert.cpp)
    for (int it = 0; it < 24; it++) {
        vec4 f = tofCurve(lam, x);
        float d = f.x - T;
        float num = f.y * f.y - d * f.z * 0.5;
        float den = f.y * (f.y * f.y - d * f.z) + f.w * d * d / 6.0;
        float dx = d * num / den;
        if (!(abs(dx) < 1.0e30)) return;
        float xn = x - dx;
        if (xn <= -1.0) xn = 0.5 * (x - 1.0);
        float step = abs(xn - x);
        x = xn;
        if (step < 2.0e-6 * (1.0 + abs(x))) break;
    }
    // 0.106.3: a cell only where the steps met the time of flight, as orbit/lambert.cpp (0.97.3: |T(x) - T| <= 1e-10 T in double). In single precision the
    // converged cells of ten check grids (tests/vk_compare.cpp, llvmpipe) end within 4.7e-4 T (median 7e-8 T: Eq. (18) and the series near x = 1 in floats),
    // so the limit is 1e-3 T. Until 0.106.2 any finite end of the 24 steps was kept.
    if (!(abs(tofT(lam, x) - T) <= 1.0e-3 * T)) return;
    float y = sqrt(max(0.0, 1.0 - lam * lam * (1.0 - x * x)));
    float gam = sqrt(s * 0.5);
    float rho = (n1 - n2) / c;
    float sig = sqrt(max(0.0, 1.0 - rho * rho));
    float Vr1 = gam * ((lam * y - x) - rho * (lam * y + x)) / n1;
    float Vr2 = -gam * ((lam * y - x) + rho * (lam * y + x)) / n2;
    float Vt1 = gam * sig * (y + lam * x) / n1;
    float Vt2 = gam * sig * (y + lam * x) / n2;
    vec3 v1 = i1 * Vr1 + it1 * Vt1;
    vec3 v2 = i2 * Vr2 + it2 * Vt2;
    vec3 d1 = v1 - vp1;
    vec3 d2 = v2 - vp2;
    float c3 = dot(d1, d1) * uVK * uVK;
    float vi = length(d2) * uVK;
    if (isnan(c3) || isnan(vi) || isinf(c3) || isinf(vi)) return;
    res[id] = vec2(c3, vi);
}
)";

// 0.105.0: Collider Lab Discovery Mode (burst invariant-mass histogram & resonance energy scan).
// Uses shifted-energy parameterization delta = double(sqrtS - M_res) so single-precision Breit-Wigner
// matches double-precision CPU sigma() to < 5e-7 even on the narrowest PDG 2025 resonances (J/psi, Upsilon(1S)).
static const char* const kColliderCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer OutU32 { uint uOut[]; };
layout(std430, binding = 1) buffer OutF32 { float fOut[]; };
layout(std430, binding = 2) readonly buffer InF32 { float fIn[]; };

uniform int uMode;
uniform int uCount;
uniform int uProcess;
uniform int uResMode;
uniform int uNBins;
uniform int uScanRes;
uniform uint uSeedLo;
uniform uint uSeedHi;
uniform float uSqrtS;
uniform float uDeltaPhi;
uniform float uDeltaJpsi;
uniform float uDeltaUps;
uniform float uDeltaZ;
uniform float uMassMin;
uniform float uMassMax;
uniform float uTrackA;
uniform float uTrackB;
uniform float uCalStoch;
uniform float uCalConst;
uniform float uLumiNbInv;
uniform int uIsr;                  // 0.106.0: 1 = energy scan with initial-state radiation (collider/discovery.h isrConvolve)
uniform float uB;                  // 0.118.0: the field, T (the tracker's resolution scales as uBRef / uB)
uniform float uBRef;
uniform float uHadStoch;           // 0.118.0: HCAL terms (neutral hadrons)
uniform float uHadConst;
uniform float uSigTheta;           // 0.118.0: the measured direction's errors, rad
uniform float uSigPhi;
uniform float uSpread;             // 0.118.0: mode 3: the beams' spread of sqrt(s), GeV
uniform float uWinM;               // 0.118.0: mode 3: the window's resonance (its mass and width): the nodes' map (discovery.h spreadNode)
uniform float uWinG;
uniform float uRhoMax;             // 0.118.0: ee_sim.h rhoShapeMax
uniform float uBhabhaMax;          // 0.129.0: collider/ee_sim.h bhabhaBound at uSqrtS (made on the CPU once per burst)
uniform int uWWOff;                // 0.129.0: where the W-pair table (collider/ww.h wwTable) starts in fIn; < 0: none (the burst: no W pairs)

const float kPi = 3.14159265359;
const float kAlpha = 7.2973525643e-3;
const float kGF = 1.1663785e-5;
const float kSin2Eff = 0.23154;
const float kGeV2nb = 389379.3721;
const float kGammaCosMax = 0.95;
const float kIsrXMax = 0.75;          // 0.106.0: collider/discovery.h kIsrXMax
const int kIsrNodes = 2048;           // 0.106.0: collider/discovery.h kIsrNodes

const float kMe = 0.00051099895;
const float kMmu = 0.1056583755;
const float kMtau = 1.77693;
const float kMpi0 = 0.1349768;
const float kMpip = 0.13957039;
const float kMkp = 0.493677;
const float kMk0 = 0.497611;

const float kMphi = 1.019460;
const float kGphi = 4.249e-3;
const float kBphiEE = 2.964e-4;
const float kMjpsi = 3.096900;
const float kGjpsi = 9.26e-5;
const float kBjpsiEE = 0.05971;
const float kMups = 9.46040;
const float kGups = 5.40e-5;
const float kBupsEE = 0.0239;
const float kMZ = 91.1880;
const float kGZ = 2.4955;
const float kMW = 80.369;             // 0.129.0: collider/pdg.cpp mc.24
const float kWWMin = 140.0;           // 0.129.0: collider/ww.h kWWMinSqrtS, kWWStep, kWWTableN
const float kWWStep = 0.25;
const int kWWN = 441;
// 0.118.0 (collider/ee_sim.h, pdg.cpp)
const float kBmumuJpsi = 0.05961;
const float kBmumuUps = 0.0248;
const float kAlphaS = 0.1180;
const float kMbMSbar = 4.183;        // 0.129.0: collider/ee_sim.h kMbMSbar
const float kDahadMZ = 0.02760;
const float kMD0 = 1.86484;
const float kMBp = 5.27941;
const float kMrho = 0.77511;
const float kGrho = 0.1491;
const float kQQMin = 2.0;
const float kBhabhaCosMax = 0.95;
const float kGlX[10] = float[10](0.076526521133497338, 0.22778585114164507, 0.37370608871541955, 0.51086700195082713, 0.63605368072651502,
                                 0.7463319064601508, 0.83911697182221878, 0.91223442825132595, 0.96397192727791381, 0.993128599185095);
const float kGlW[10] = float[10](0.15275338713072628, 0.14917298647260424, 0.1420961093183824, 0.13168863844917689, 0.11819453196151861,
                                 0.10193011981724071, 0.083276741576704713, 0.06267204833410879, 0.040601429800386446, 0.017614007139150893);
const int kSpreadNodes = 64;
const float kSpreadSigmas = 6.0;
const int kFragMax = 40;
const int kFragTries = 64;
const float kFragA = 1.0;
const float kFragPt = 0.35;
const float kFragStop = 1.0;
const float kFragStrange = 0.3;

uint pcgNext(inout uint state) {
    state = state * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float randU(inout uint state) {
    return float(pcgNext(state) >> 8u) * (1.0 / 16777216.0);
}

float randOpen(inout uint state) {
    return max(1.0e-7, 1.0 - randU(state));
}

float randGauss(inout uint state) {
    float u1 = randOpen(state);
    float u2 = randU(state);
    return sqrt(-2.0 * log(u1)) * cos(2.0 * kPi * u2);
}

uint samplePoisson(float mu, inout uint state) {
    if (!(mu > 0.0)) return 0u;
    if (mu < 30.0) {
        float L = exp(-mu);
        float p = 1.0;
        uint k = 0u;
        for (uint it = 0u; it < 200u; it++) {
            k = k + 1u;
            p = p * randOpen(state);
            if (p <= L) break;
        }
        return k > 0u ? (k - 1u) : 0u;
    }
    float x = mu + sqrt(mu) * randGauss(state);
    return x > 0.0 ? uint(floor(x + 0.5)) : 0u;
}

float bwShifted(float delta, float M, float G) {
    float d = delta * (2.0 * M + delta);
    float r = d / (M * G);
    return 1.0 / (1.0 + r * r);
}

float betaOf(float sqrtS, float m) {
    float q = 1.0 - 4.0 * m * m / (sqrtS * sqrtS);
    return q > 0.0 ? sqrt(q) : 0.0;
}

// 0.118.0: the running of alpha (ee_sim.cpp loopF, deltaAlphaHad, alphaQED)
float loopF(float q2, float m) {
    if (m <= 0.0) return q2 != 0.0 ? log(abs(q2)) : 0.0;
    float m2 = m * m;
    if (abs(q2) < 1.0e-4 * m2) return -q2 / (5.0 * m2);
    float r = 4.0 * m2 / q2;
    // (1 - b = r / (1 + b): |(1 + b) / (1 - b)| = (1 + b)^2 / |r|, exact, without 1 - b's loss of every digit in single precision)
    if (r < 1.0) { float b = sqrt(1.0 - r); return -8.0 / 3.0 + (1.0 - r) + 0.5 * b * (2.0 + r) * log((1.0 + b) * (1.0 + b) / abs(r)); }
    float b = sqrt(r - 1.0);
    return -8.0 / 3.0 - b * b + b * (3.0 + b * b) * atan(1.0 / b);
}
float quarkQ(int q) { return (q == 2 || q == 4) ? 2.0 / 3.0 : -1.0 / 3.0; }
float quarkM(int q) { return q == 4 ? kMD0 : (q == 5 ? kMBp : 0.0); }
float hadPert(float q2) {
    float sum = 0.0;
    for (int q = 1; q <= 5; q++) sum += 3.0 * quarkQ(q) * quarkQ(q) * (1.0 + kAlphaS / kPi) * (loopF(q2, quarkM(q)) - loopF(kMZ * kMZ, quarkM(q)));
    return kAlpha / (3.0 * kPi) * sum;
}
float alphaQED(float q2) {
    float lep = kAlpha / (3.0 * kPi) * (loopF(q2, kMe) + loopF(q2, kMmu) + loopF(q2, kMtau));
    float q0 = kQQMin * kQQMin;
    float had = abs(q2) >= q0 ? kDahadMZ + hadPert(q2) : (kDahadMZ + hadPert(q2 < 0.0 ? -q0 : q0)) * abs(q2) / q0;
    return kAlpha / (1.0 - lep - had);
}
vec2 cmul(vec2 a, vec2 b) { return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
vec2 cdiv(vec2 a, vec2 b) { float d = dot(b, b); return vec2(a.x * b.x + a.y * b.y, a.y * b.x - a.x * b.y) / d; }
// a narrow vector meson in the photon's amplitude (ee_sim.cpp vmdTerm), s - M^2 from the shift delta
vec2 vmdTerm(float s, float delta, float M, float G, float bee, float bmm) {
    return cdiv(vec2(3.0 * s / (kAlpha * M) * sqrt(bee * G * bmm * G), 0.0), vec2(delta * (2.0 * M + delta), M * G));
}
// e+e- -> f fbar with the mass in every term (ee_sim.cpp bornVAc): dsigma/dcos
float bornVA(float sqrtS, float dZ, float c, float mf, float Qf, float T3f, float Nc, bool photon, bool zOn, bool vmd, float dJpsi, float dUps) {
    float s = sqrtS * sqrtS;
    float b = betaOf(sqrtS, mf);
    if (!(b > 0.0)) return 0.0;
    vec2 D = vec2(dZ * (2.0 * kMZ + dZ), sqrtS * kGZ);
    float k2 = zOn ? 8.0 * kGF * kMZ * kMZ / 1.41421356237 : 0.0;
    vec2 qed = photon ? vec2(-4.0 * kPi * alphaQED(s) * Qf / s, 0.0) : vec2(0.0);
    if (photon && vmd) qed = cmul(qed, vec2(1.0, 0.0) + vmdTerm(s, dJpsi, kMjpsi, kGjpsi, kBjpsiEE, kBmumuJpsi) + vmdTerm(s, dUps, kMups, kGups, kBupsEE, kBmumuUps));
    float gL = T3f - kSin2Eff * Qf, gR = -kSin2Eff * Qf;
    float vf = 0.5 * (gL + gR), af = 0.5 * (gL - gR);
    vec2 invD = cdiv(vec2(1.0, 0.0), D);
    float sum = 0.0;
    for (int i = 0; i < 2; i++) {
        float ge = i == 0 ? (-0.5 + kSin2Eff) : kSin2Eff;
        vec2 V = qed + invD * (k2 * ge * vf);
        vec2 A = invD * (k2 * ge * af);
        float re = V.x * A.x + V.y * A.y;
        sum += 2.0 * dot(V, V) * (2.0 - b * b + b * b * c * c) + 2.0 * dot(A, A) * b * b * (1.0 + c * c) + (i == 0 ? 8.0 : -8.0) * b * c * re;
    }
    return Nc * 2.0 * kPi * s * b / (256.0 * kPi * kPi) * sum;
}
float sigmaVA(float sqrtS, float dZ, float mf, float Qf, float T3f, float Nc, bool photon, bool zOn, bool vmd, float dJpsi, float dUps) {
    if (sqrtS <= 2.0 * mf) return 0.0;
    float fm = bornVA(sqrtS, dZ, -1.0, mf, Qf, T3f, Nc, photon, zOn, vmd, dJpsi, dUps);
    float f0 = bornVA(sqrtS, dZ, 0.0, mf, Qf, T3f, Nc, photon, zOn, vmd, dJpsi, dUps);
    float fp = bornVA(sqrtS, dZ, 1.0, mf, Qf, T3f, Nc, photon, zOn, vmd, dJpsi, dUps);
    return (fm + 4.0 * f0 + fp) / 3.0;
}
// 0.129.0: alpha_s(q2) (collider/ee_sim.cpp alphaS): Eq. (9.3) to three loops, RK4 in ln mu^2 from M_Z (n_f = 5), n_f = 4 below m_b matched by Eq. (9.4)
float betaQcd(float a, float nf) {
    float b0 = (33.0 - 2.0 * nf) / (12.0 * kPi), b1 = (153.0 - 19.0 * nf) / (24.0 * kPi * kPi);
    float b2 = (2857.0 - 5033.0 / 9.0 * nf + 325.0 / 27.0 * nf * nf) / (128.0 * kPi * kPi * kPi);
    return -(b0 * a * a + b1 * a * a * a + b2 * a * a * a * a);
}
float runQcd(float a, float l0, float l1, float nf) {
    int n = max(1, int(ceil(abs(l1 - l0) / 0.02)));
    float h = (l1 - l0) / float(n);
    for (int i = 0; i < n; i++) {
        float k1 = betaQcd(a, nf), k2 = betaQcd(a + 0.5 * h * k1, nf), k3 = betaQcd(a + 0.5 * h * k2, nf), k4 = betaQcd(a + h * k3, nf);
        a += h * (k1 + 2.0 * k2 + 2.0 * k3 + k4) / 6.0;
    }
    return a;
}
float alphaS(float q2) {
    q2 = max(1.0, q2);
    float mb2 = kMbMSbar * kMbMSbar;
    if (q2 >= mb2) return runQcd(kAlphaS, log(kMZ * kMZ), log(q2), 5.0);
    float a5 = runQcd(kAlphaS, log(kMZ * kMZ), log(mb2), 5.0), c20 = -11.0 / (72.0 * kPi * kPi);
    float a4 = a5;
    for (int it = 0; it < 50; it++) a4 = a5 / (1.0 + c20 * a4 * a4);
    return runQcd(a4, log(mb2), log(q2), 4.0);
}
float qcdFactor(float sqrtS) {
    float q2 = sqrtS * sqrtS, a = alphaS(q2) / kPi, c2 = 1.9857 - 0.1152 * (q2 >= kMbMSbar * kMbMSbar ? 5.0 : 4.0);
    return 1.0 + a + c2 * a * a;
}
float sigmaQuark(int q, float sqrtS, float dZ) {
    if (sqrtS < kQQMin) return 0.0;
    return sigmaVA(sqrtS, dZ, quarkM(q), quarkQ(q), (q == 2 || q == 4) ? 0.5 : -0.5, 3.0 * qcdFactor(sqrtS), true, true, false, 0.0, 0.0);
}
float dsdcQuark(int q, float sqrtS, float dZ, float c) {
    return bornVA(sqrtS, dZ, c, quarkM(q), quarkQ(q), (q == 2 || q == 4) ? 0.5 : -0.5, 1.0, true, true, false, 0.0, 0.0);
}
// Bhabha (ee_sim.cpp bhabhaDsdc): Actis (61) with alpha(s), alpha(t), plus the Z's s-channel terms
// 0.129.0: the photon and the Z in the s and t channels (ee_sim.cpp bhabhaFullDsdc), D_Z(s) from the shift dZ
float bhabhaDsdc(float sqrtS, float dZ, float c) {
    if (abs(c) > kBhabhaCosMax || sqrtS <= 2.0 * kMe) return 0.0;
    float s = sqrtS * sqrtS, t = -0.5 * s * (1.0 - c), u = -0.5 * s * (1.0 + c);
    float k2 = 8.0 * kGF * kMZ * kMZ / 1.41421356237;
    float es = 4.0 * kPi * alphaQED(s) / s, et = 4.0 * kPi * alphaQED(t) / t;
    vec2 invDs = cdiv(vec2(1.0, 0.0), vec2(dZ * (2.0 * kMZ + dZ), sqrtS * kGZ));
    float invDt = 1.0 / (t - kMZ * kMZ);
    float g0 = -0.5 + kSin2Eff, g1 = kSin2Eff;
    vec2 sLL = vec2(es, 0.0) + invDs * (k2 * g0 * g0), sRR = vec2(es, 0.0) + invDs * (k2 * g1 * g1), sLR = vec2(es, 0.0) + invDs * (k2 * g0 * g1);
    float tLL = et + k2 * g0 * g0 * invDt, tRR = et + k2 * g1 * g1 * invDt, tLR = et + k2 * g0 * g1 * invDt;
    vec2 aLL = sLL + vec2(tLL, 0.0), aRR = sRR + vec2(tRR, 0.0);
    float m2 = u * u * (dot(aLL, aLL) + dot(aRR, aRR)) + t * t * 2.0 * dot(sLR, sLR) + s * s * 2.0 * tLR * tLR;
    return 2.0 * kPi * m2 / (64.0 * kPi * kPi * s);
}
float sigmaBhabha(float sqrtS, float dZ) {
    float u0 = 1.0 / (1.0 + kBhabhaCosMax), u1 = 1.0 / (1.0 - kBhabhaCosMax), m = 0.5 * (u0 + u1), h = 0.5 * (u1 - u0);
    float sum = 0.0;
    for (int k = 0; k < 10; k++) {
        for (int sg = -1; sg <= 1; sg += 2) {
            float u = m + float(sg) * h * kGlX[k];
            sum += kGlW[k] * bhabhaDsdc(sqrtS, dZ, 1.0 - 1.0 / u) / (u * u);
        }
    }
    return sum * h;
}
// the phi's kaon widths at s (ee_sim.cpp phiWidthKK): P wave, (p / p0)^3
float phiKK(float s, bool charged) {
    float mk = charged ? kMkp : kMk0;
    if (s <= 4.0 * mk * mk) return 0.0;
    float p = sqrt(s * 0.25 - mk * mk), p0 = sqrt(kMphi * kMphi * 0.25 - mk * mk);
    float r = p / p0;
    return kGphi * (charged ? 0.499 : 0.336) * r * r * r;
}
float sigmaPhi(float sqrtS, float dPhi, float k2, bool charged) {
    float s = sqrtS * sqrtS;
    float d = dPhi * (2.0 * kMphi + dPhi);
    float Gs = kGphi * (1.0 - 0.499 - 0.336) + phiKK(s, true) + phiKK(s, false);
    return (3.0 * kPi / k2) * kMphi * kMphi * kBphiEE * kGphi * phiKK(s, charged) / (d * d + kMphi * kMphi * Gs * Gs);
}

float sigmaCh(int ch, float sqrtS, float dPhi, float dJpsi, float dUps, float dZ) {
    float s = sqrtS * sqrtS;
    float k2 = s * 0.25 - kMe * kMe;
    if (k2 <= 0.0) return 0.0;
    if (ch == 0) return sigmaVA(sqrtS, dZ, kMmu, -1.0, -0.5, 1.0, true, true, true, dJpsi, dUps);
    if (ch == 1) return sigmaVA(sqrtS, dZ, kMtau, -1.0, -0.5, 1.0, true, true, false, 0.0, 0.0);
    if (ch == 2) return kPi * kAlpha * kAlpha / s * (2.0 * log((1.0 + kGammaCosMax) / (1.0 - kGammaCosMax)) - 2.0 * kGammaCosMax);
    if (ch == 3) return sqrtS > 2.0 * kMe ? (3.0 * kPi / k2) * kBjpsiEE * 0.05971 * bwShifted(dJpsi, kMjpsi, kGjpsi) : 0.0;
    if (ch == 4) return sqrtS > 2.0 * kMmu ? (3.0 * kPi / k2) * kBjpsiEE * 0.05961 * bwShifted(dJpsi, kMjpsi, kGjpsi) : 0.0;
    if (ch == 5) return sqrtS > 2.0 * kMe ? (3.0 * kPi / k2) * kBupsEE * 0.0239 * bwShifted(dUps, kMups, kGups) : 0.0;
    if (ch == 6) return sqrtS > 2.0 * kMmu ? (3.0 * kPi / k2) * kBupsEE * 0.0248 * bwShifted(dUps, kMups, kGups) : 0.0;
    if (ch == 7) return sqrtS > 2.0 * kMtau ? (3.0 * kPi / k2) * kBupsEE * 0.0260 * bwShifted(dUps, kMups, kGups) : 0.0;
    if (ch == 8) return sqrtS > 2.0 * kMkp ? sigmaPhi(sqrtS, dPhi, k2, true) : 0.0;
    if (ch == 9) return sqrtS > 2.0 * kMk0 ? sigmaPhi(sqrtS, dPhi, k2, false) : 0.0;
    if (ch == 10) return sigmaBhabha(sqrtS, dZ);
    if (ch == 11) { float v = 0.0; for (int q = 1; q <= 5; q++) v += sigmaQuark(q, sqrtS, dZ); return v; }
    if (ch == 12) return 3.0 * sigmaVA(sqrtS, dZ, 0.0, 0.0, 0.5, 1.0, false, true, false, 0.0, 0.0);
    return 0.0;
}
bool chAllowed(int c) {                                                // ee_sim.cpp pickChannel / inNaturalMix (0.129.0: 13 W+W-, process 7)
    return (uProcess == 0 && c != 4 && c != 6) || (uProcess == 1 && c == 0) || (uProcess == 2 && c == 1) || (uProcess == 3 && c == 2) ||
           (uProcess == 4 && (c == 8 || c == 9)) || (uProcess == 5 && c == 11) || (uProcess == 6 && c == 10) || (uProcess == 7 && c == 13);
}
// 0.129.0: e+e- -> W+W- (collider/ww.h wwTableRead): the CC03 table, linear between its nodes; none without the table
float sigmaWW(float sqrtS) {
    if (uWWOff < 0 || !(sqrtS >= kWWMin)) return 0.0;
    float x = (sqrtS - kWWMin) / kWWStep;
    int i = min(kWWN - 2, int(x));
    float f = x - float(i);
    float a = fIn[uWWOff + i], b = fIn[uWWOff + i + 1];
    return max(0.0, a + f * (b - a));
}

// the chosen process's cross section (GeV^-2) at sqrtS with each resonance's shift
float sigmaProc(float sqrtS, float dPhi, float dJpsi, float dUps, float dZ) {
    float sum = 0.0;
    for (int c = 0; c < 13; c++) if (chAllowed(c)) sum += sigmaCh(c, sqrtS, dPhi, dJpsi, dUps, dZ);
    if (chAllowed(13)) sum += sigmaWW(sqrtS);
    return sum;
}

vec4 boostFromRest(vec4 v, vec4 P, float M) {
    float pp = dot(P.xyz, v.xyz);
    float k = pp / (M * (P.w + M)) + v.w / M;
    return vec4(v.xyz + P.xyz * k, (P.w * v.w + pp) / M);
}

vec3 randDir(inout uint rng) {
    float c = 2.0 * randU(rng) - 1.0;
    float s = sqrt(max(0.0, 1.0 - c * c));
    float ph = 2.0 * kPi * randU(rng);
    return vec3(s * cos(ph), s * sin(ph), c);
}

// 0.118.0: discovery.cpp smearParticle: the tracker's terms times uBRef / uB, photons with the ECAL's terms, neutral hadrons with the HCAL's, then the
// direction turned by Gaussian errors in theta (kept in [0, pi]) and phi
vec4 smearVec4(vec4 p, float m, bool charged, bool photon, inout uint rng) {
    if (uResMode == 0) return p;
    vec4 o;
    if (charged) {
        float k = uBRef / max(0.01, abs(uB));
        float pt = length(p.xy);
        float relSig = sqrt((uTrackA * pt) * (uTrackA * pt) + uTrackB * uTrackB) * k;
        float f = max(0.05, 1.0 + randGauss(rng) * relSig);
        vec3 q = p.xyz * f;
        o = vec4(q, sqrt(dot(q, q) + m * m));
    } else {
        float st = photon ? uCalStoch : uHadStoch, co = photon ? uCalConst : uHadConst;
        float E0 = max(1.0e-6, p.w);
        float relSig = sqrt((st * st) / max(0.01, E0) + co * co);
        float E = max(m, E0 * max(0.05, 1.0 + randGauss(rng) * relSig));
        float pm0 = length(p.xyz);
        float pm = sqrt(max(0.0, E * E - m * m));
        float f = pm0 > 0.0 ? (pm / pm0) : 0.0;
        o = vec4(p.xyz * f, E);
    }
    float pm = length(o.xyz);
    if (!(pm > 0.0)) return o;
    float th = acos(clamp(o.z / pm, -1.0, 1.0)) + uSigTheta * randGauss(rng);
    th = abs(th);
    if (th > kPi) th = 2.0 * kPi - th;
    float ph = atan(o.y, o.x) + uSigPhi * randGauss(rng);
    float sn = sin(th);
    return vec4(pm * sn * cos(ph), pm * sn * sin(ph), pm * cos(th), o.w);
}

// 0.106.1: the events as the CPU reference makes them (collider/ee_sim.cpp generate and decayAll, kinematics.cpp, discovery.cpp pairMassEvent): every
// unstable particle by its pdg.cpp modes and fractions (two bodies; three on a flat Dalitz plot; the leptons' V-A matrix element (P.p_nubar)(p_l.p_nu)
// by accept-reject on it), its proper flight c tau (-ln u), decayed where that flight ends before the surface of the closed cylinder that stops it
// (detector.h: kEcalIn for e and photons, kHcalIn for hadrons, kMuonOut otherwise; barrel or end cap). The pair mass of the two most energetic
// visible particles. Until 0.106.0 a made-up tau and kaon shortcut stood here. Every loop has a fixed bound.
const float kCm = 299792458.0;        // m/s (pdg.h kC)
const int S_E = 0;                    // the lab's particles (charge signs do not change any number here)
const int S_NU = 1;
const int S_MU = 2;
const int S_TAU = 3;
const int S_G = 4;
const int S_PI0 = 5;
const int S_PI = 6;
const int S_KL = 7;
const int S_KS = 8;
const int S_K = 9;
const int S_PHI = 10;                 // 0.118.0: phi(1020) (the s sbar meson of the fragmentation)
const int kMaxStack = 24;             // 0.118.0: the particles waiting to be decayed or kept (depth first: a few levels of at most 3 daughters)

float spMass(int s) {
    if (s == S_E) return kMe;
    if (s == S_MU) return kMmu;
    if (s == S_TAU) return kMtau;
    if (s == S_PI0) return kMpi0;
    if (s == S_PI) return kMpip;
    if (s == S_KL || s == S_KS) return kMk0;
    if (s == S_K) return kMkp;
    if (s == S_PHI) return kMphi;
    return 0.0;
}
float spCtau(int s) {                 // c x the mean life (pdg.cpp: mu.life, tau.life, pi0.life, pi.life, KL.life, KS.life, K.life), m
    if (s == S_MU) return kCm * 2.1969811e-6;
    if (s == S_TAU) return kCm * 290.3e-15;
    if (s == S_PI0) return kCm * 8.43e-17;
    if (s == S_PI) return kCm * 2.6033e-8;
    if (s == S_KL) return kCm * 5.116e-8;
    if (s == S_KS) return kCm * 0.8954e-10;
    if (s == S_K) return kCm * 1.2380e-8;
    if (s == S_PHI) return kCm * 6.582119569e-25 / kGphi;              // hbar / Gamma (pdg.cpp meanLife)
    return 0.0;
}
bool spCharged(int s) { return s == S_E || s == S_MU || s == S_TAU || s == S_PI || s == S_K; }
vec2 spStop(int s) {                  // detector.h's cylinder (r, half length), m
    if (s == S_E || s == S_G) return vec2(1.25, 3.00);
    if (s == S_PI0 || s == S_PI || s == S_KL || s == S_KS || s == S_K) return vec2(1.60, 3.40);
    return vec2(5.50, 7.00);
}
// the straight path from x0 along the unit d to the closed cylinder's surface (0 when x0 is not inside): discovery.cpp pathToSurface
float pathToSurface(vec3 x0, vec3 d, vec2 cyl) {
    float r2 = dot(x0.xy, x0.xy);
    if (r2 >= cyl.x * cyl.x || abs(x0.z) >= cyl.y) return 0.0;
    float t = 1.0e30;
    float a = dot(d.xy, d.xy);
    if (a > 0.0) {
        float bh = dot(x0.xy, d.xy);
        t = (-bh + sqrt(max(0.0, bh * bh + a * (cyl.x * cyl.x - r2)))) / a;
    }
    if (d.z > 0.0) t = min(t, (cyl.y - x0.z) / d.z);
    else if (d.z < 0.0) t = min(t, (-cyl.y - x0.z) / d.z);
    return t;
}
float twoBodyP(float M, float m1, float m2) {
    if (M < m1 + m2) return 0.0;
    float a = M * M, b = m1 * m1, c = m2 * m2;
    float l = a * a + b * b + c * c - 2.0 * a * b - 2.0 * a * c - 2.0 * b * c;
    return l > 0.0 ? sqrt(l) / (2.0 * M) : 0.0;
}
// 0.118.0: the rho(770)+'s shape in m^2(pi pi0) (ee_sim.cpp rhoShape): M^4 / ((s - M^2)^2 + M^2 Gamma(s)^2), Gamma(s) = Gamma (p(s) / p(M))^3
float rhoShape(float s) {
    if (s <= (kMpip + kMpi0) * (kMpip + kMpi0)) return 0.0;
    float r = twoBodyP(sqrt(s), kMpip, kMpi0) / twoBodyP(kMrho, kMpip, kMpi0);
    float Gs = kGrho * r * r * r;
    float d = s - kMrho * kMrho;
    return kMrho * kMrho * kMrho * kMrho / (d * d + kMrho * kMrho * Gs * Gs);
}
void twoBody(float M, float m1, float m2, vec3 dir, out vec4 q1, out vec4 q2) {
    float p = twoBodyP(M, m1, m2);
    float E1 = (M * M + m1 * m1 - m2 * m2) / (2.0 * M);
    q1 = vec4(dir * p, E1);
    q2 = vec4(-dir * p, M - E1);
}
// a uniform random orientation of the three (kinematics.cpp rotateRandom: a random axis, then a random turn about it)
void rotateRandom(inout vec4 q0, inout vec4 q1, inout vec4 q2, inout uint rng) {
    vec3 a = randDir(rng);
    vec3 t = abs(a.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    vec3 b = normalize(cross(a, t));
    vec3 c = cross(a, b);
    float ph = 2.0 * kPi * randU(rng);
    float cp = cos(ph), sp = sin(ph);
    vec3 b2 = b * cp + c * sp;
    vec3 c2 = c * cp - b * sp;
    q0.xyz = b2 * q0.x + c2 * q0.y + a * q0.z;
    q1.xyz = b2 * q1.x + c2 * q1.y + a * q1.z;
    q2.xyz = b2 * q2.x + c2 * q2.y + a * q2.z;
}
// one point of the flat Dalitz plot in the parent's rest frame (kinematics.cpp dalitzPoint): particle 2 along +z, 0 in the x-z plane
bool dalitzPoint(float M, float m0, float m1, float m2, inout uint rng, out vec4 q0, out vec4 q1, out vec4 q2) {
    q0 = vec4(0.0); q1 = vec4(0.0); q2 = vec4(0.0);
    float M2 = M * M;
    float a12 = (m0 + m1) * (m0 + m1), b12 = (M - m2) * (M - m2);
    float a23 = (m1 + m2) * (m1 + m2), b23 = (M - m0) * (M - m0);
    for (int it = 0; it < 256; it++) {
        float s12 = a12 + (b12 - a12) * randU(rng);
        float s23 = a23 + (b23 - a23) * randU(rng);
        float E0 = (M2 + m0 * m0 - s23) / (2.0 * M);
        float E2 = (M2 + m2 * m2 - s12) / (2.0 * M);
        float E1 = M - E0 - E2;
        if (E0 < m0 || E1 < m1 || E2 < m2) continue;
        float p0 = sqrt(E0 * E0 - m0 * m0), p1 = sqrt(E1 * E1 - m1 * m1), p2 = sqrt(E2 * E2 - m2 * m2);
        if (p0 <= 0.0 || p2 <= 0.0) continue;
        float c02 = (p1 * p1 - p0 * p0 - p2 * p2) / (2.0 * p0 * p2);
        if (c02 < -1.0 || c02 > 1.0) continue;
        float s02 = sqrt(1.0 - c02 * c02);
        q2 = vec4(0.0, 0.0, p2, E2);
        q0 = vec4(p0 * s02, 0.0, p0 * c02, E0);
        q1 = vec4(-q0.x, 0.0, -(q0.z + q2.z), E1);
        return true;
    }
    return false;
}
bool threeBody(float M, float m0, float m1, float m2, inout uint rng, out vec4 q0, out vec4 q1, out vec4 q2) {
    if (!dalitzPoint(M, m0, m1, m2, rng, q0, q1, q2)) return false;
    rotateRandom(q0, q1, q2, rng);
    return true;
}
// l -> l' nubar nu, unpolarised V-A (kinematics.cpp vaDecayAtRest): q0 the charged lepton, q1 its antineutrino, q2 the parent's neutrino;
// |M|^2 ~ (P.q1)(q0.q2) <= (M^2 - m^2)^2 / 16
bool vaDecay(float M, float m0, inout uint rng, out vec4 q0, out vec4 q1, out vec4 q2) {
    q0 = vec4(0.0); q1 = vec4(0.0); q2 = vec4(0.0);
    float wMax = (M * M - m0 * m0) * (M * M - m0 * m0) / 16.0;
    for (int it = 0; it < 256; it++) {
        if (!dalitzPoint(M, m0, 0.0, 0.0, rng, q0, q1, q2)) return false;
        float w = (M * q1.w) * (q0.w * q2.w - dot(q0.xyz, q2.xyz));
        if (w >= wMax * randU(rng)) { rotateRandom(q0, q1, q2, rng); return true; }
    }
    return false;
}
// a decay at rest of particle s: its mode by the pdg.cpp fractions (over the modes the lab makes); the daughters (n of them) or 0 when none is made
int decayAtRest(int s, inout uint rng, out ivec3 d, out vec4 q0, out vec4 q1, out vec4 q2) {
    d = ivec3(S_NU);
    q0 = vec4(0.0); q1 = vec4(0.0); q2 = vec4(0.0);
    float M = spMass(s);
    if (s == S_MU) {                                                     // mu.br.enunu (1.0)
        d = ivec3(S_E, S_NU, S_NU);
        return vaDecay(M, kMe, rng, q0, q1, q2) ? 3 : 0;
    }
    if (s == S_TAU) {                                                    // tau.br.mununu, enunu, pinu, pipi0nu (sum 0.7153)
        float u = randU(rng) * (0.1737 + 0.1785 + 0.1082 + 0.2549);
        if (u < 0.1737) { d = ivec3(S_MU, S_NU, S_NU); return vaDecay(M, kMmu, rng, q0, q1, q2) ? 3 : 0; }
        u -= 0.1737;
        if (u < 0.1785) { d = ivec3(S_E, S_NU, S_NU); return vaDecay(M, kMe, rng, q0, q1, q2) ? 3 : 0; }
        u -= 0.1785;
        if (u < 0.1082) { d = ivec3(S_PI, S_NU, S_NU); twoBody(M, kMpip, 0.0, randDir(rng), q0, q1); return 2; }
        d = ivec3(S_PI, S_PI0, S_NU);                                    // 0.118.0: the flat Dalitz plot weighted by the rho's shape (ee_sim.cpp rhoShape)
        for (int it = 0; it < 256; it++) {
            if (!threeBody(M, kMpip, kMpi0, 0.0, rng, q0, q1, q2)) return 0;
            float m2 = kMpip * kMpip + kMpi0 * kMpi0 + 2.0 * (q0.w * q1.w - dot(q0.xyz, q1.xyz));
            if (rhoShape(m2) >= uRhoMax * randU(rng)) return 3;
        }
        return 0;
    }
    if (s == S_PI0) { d = ivec3(S_G, S_G, S_NU); twoBody(M, 0.0, 0.0, randDir(rng), q0, q1); return 2; }   // pi0.br.gg
    if (s == S_PI) { d = ivec3(S_MU, S_NU, S_NU); twoBody(M, kMmu, 0.0, randDir(rng), q0, q1); return 2; }   // pi.br.munu
    if (s == S_KL) {                                                     // KL.br.pienu, pimunu, 3pi0, pipipi0 (sum 0.9965)
        float u = randU(rng) * (0.4055 + 0.2704 + 0.1952 + 0.1254);
        if (u < 0.4055) { d = ivec3(S_PI, S_E, S_NU); return threeBody(M, kMpip, kMe, 0.0, rng, q0, q1, q2) ? 3 : 0; }
        u -= 0.4055;
        if (u < 0.2704) { d = ivec3(S_PI, S_MU, S_NU); return threeBody(M, kMpip, kMmu, 0.0, rng, q0, q1, q2) ? 3 : 0; }
        u -= 0.2704;
        if (u < 0.1952) { d = ivec3(S_PI0, S_PI0, S_PI0); return threeBody(M, kMpi0, kMpi0, kMpi0, rng, q0, q1, q2) ? 3 : 0; }
        d = ivec3(S_PI, S_PI, S_PI0);
        return threeBody(M, kMpip, kMpip, kMpi0, rng, q0, q1, q2) ? 3 : 0;
    }
    if (s == S_KS) {                                                     // KS.br.pipi, KS.br.pi0pi0
        float u = randU(rng) * (0.6920 + 0.3069);
        if (u < 0.6920) { d = ivec3(S_PI, S_PI, S_NU); twoBody(M, kMpip, kMpip, randDir(rng), q0, q1); return 2; }
        d = ivec3(S_PI0, S_PI0, S_NU); twoBody(M, kMpi0, kMpi0, randDir(rng), q0, q1); return 2;
    }
    if (s == S_PHI) {                                                    // phi.br.KK, phi.br.KLKS
        float u = randU(rng) * (0.499 + 0.336);
        if (u < 0.499) { d = ivec3(S_K, S_K, S_NU); twoBody(M, kMkp, kMkp, randDir(rng), q0, q1); return 2; }
        d = ivec3(S_KS, S_KL, S_NU); twoBody(M, kMk0, kMk0, randDir(rng), q0, q1); return 2;
    }
    if (s == S_K) {                                                      // K.br.munu, K.br.pipi0
        float u = randU(rng) * (0.6356 + 0.2067);
        if (u < 0.6356) { d = ivec3(S_MU, S_NU, S_NU); twoBody(M, kMmu, 0.0, randDir(rng), q0, q1); return 2; }
        d = ivec3(S_PI, S_PI0, S_NU); twoBody(M, kMpip, kMpi0, randDir(rng), q0, q1); return 2;
    }
    return 0;
}
// the invariant mass of two on-shell particles from their momenta and masses, without the cancellation of E^2 - p^2 in single precision:
// m^2 = ma^2 + mb^2 + 2 (Ea Eb - pa pb cos), Ea Eb - pa pb = (ma^2 Eb^2 + mb^2 Ea^2 - ma^2 mb^2) / (Ea Eb + pa pb), 1 - cos = |ua - ub|^2 / 2
float pairMass(vec3 a, float ma, vec3 b, float mb) {
    float pa = length(a), pb = length(b);
    float Ea = sqrt(pa * pa + ma * ma), Eb = sqrt(pb * pb + mb * mb);
    vec3 ua = pa > 0.0 ? a / pa : vec3(0.0);
    vec3 ub = pb > 0.0 ? b / pb : vec3(0.0);
    vec3 du = ua - ub;
    float den = Ea * Eb + pa * pb;
    float t = (den > 0.0 ? (ma * ma * Eb * Eb + mb * mb * Ea * Ea - ma * ma * mb * mb) / den : 0.0) + pa * pb * 0.5 * dot(du, du);
    return sqrt(max(0.0, ma * ma + mb * mb + 2.0 * t));
}
// dsigma/dcos theta of channel ch up to a constant (ee_sim.cpp dsigmaDcos): the continuum mu, tau pairs by bornMassive (photon and Z, the threshold term);
// gamma gamma by (51.8) within kGammaCosMax; the resonances' lepton pairs by (51.2)'s vector shape; the kaon pairs by sin^2
float chMass(int ch) {
    if (ch == 0 || ch == 4 || ch == 6) return kMmu;
    if (ch == 1 || ch == 7) return kMtau;
    if (ch == 3 || ch == 5 || ch == 10) return kMe;
    if (ch == 8) return kMkp;
    if (ch == 9) return kMk0;
    return 0.0;
}
// dsigma/dcos theta up to a constant (ee_sim.cpp dsigmaDcos) for the channels that are a quadratic in c, and gamma gamma
float dsdc(int ch, float c) {
    if (ch == 0) return bornVA(uSqrtS, uDeltaZ, c, kMmu, -1.0, -0.5, 1.0, true, true, true, uDeltaJpsi, uDeltaUps);
    if (ch == 1) return bornVA(uSqrtS, uDeltaZ, c, kMtau, -1.0, -0.5, 1.0, true, true, false, 0.0, 0.0);
    if (ch == 12) return bornVA(uSqrtS, uDeltaZ, c, 0.0, 0.0, 0.5, 1.0, false, true, false, 0.0, 0.0);
    if (ch == 2) return abs(c) > kGammaCosMax ? 0.0 : (1.0 + c * c) / (1.0 - c * c);
    if (ch == 8 || ch == 9) return 1.0 - c * c;
    float b = betaOf(uSqrtS, chMass(ch));
    return 1.0 + c * c + (1.0 - b * b) * (1.0 - c * c);
}
float quadMax(float fm, float f0, float fp) {
    float B = 0.5 * (fp - fm), C = 0.5 * (fp + fm) - f0;
    float fmax = max(fm, fp);
    if (C < 0.0) { float cv = -B / (2.0 * C); if (cv > -1.0 && cv < 1.0) fmax = max(fmax, f0 + B * cv + C * cv * cv); }
    return fmax;
}
float sampleCos(int ch, inout uint rng) {
    float lim = ch == 2 ? kGammaCosMax : 1.0;
    float fmax = ch == 2 ? dsdc(ch, lim) : quadMax(dsdc(ch, -1.0), dsdc(ch, 0.0), dsdc(ch, 1.0));
    float c = 0.0;
    for (int it = 0; it < 512; it++) {
        c = lim * (2.0 * randU(rng) - 1.0);
        if (dsdc(ch, c) >= fmax * randU(rng)) break;
    }
    return c;
}
// 0.118.0: Bhabha's angle (ee_sim.cpp generate, bhabhaBound): u = 1/(1 - c) uniform, kept with g(u) = dsigma/dcos (1 - c)^2 under the sum of the terms' bounds
float sampleBhabha(inout uint rng) {
    float gmax = uBhabhaMax;                                             // 0.129.0: ee_sim.cpp bhabhaBound (with the t-channel Z's terms)
    float u0 = 1.0 / (1.0 + kBhabhaCosMax), u1 = 1.0 / (1.0 - kBhabhaCosMax);
    float c = 0.0;
    for (int it = 0; it < 4096; it++) {
        float u = u0 + (u1 - u0) * randU(rng);
        c = 1.0 - 1.0 / u;
        if (bhabhaDsdc(uSqrtS, uDeltaZ, c) / (u * u) >= gmax * randU(rng)) break;
    }
    return c;
}
// 0.118.0: the lab's fragmentation (ee_sim.cpp fragment, mesonOf, popFlavour): quark flavours 1 d, 2 u, 3 s
int mesonOf(int a, int b, inout uint rng) {
    if (a == b) return a == 3 ? S_PHI : S_PI0;
    if ((a == 2 && b == 1) || (a == 1 && b == 2)) return S_PI;
    if ((a == 2 && b == 3) || (a == 3 && b == 2)) return S_K;
    return randU(rng) < 0.5 ? S_KS : S_KL;
}
int popFlavour(inout uint rng) {
    float u = randU(rng) * (2.0 + kFragStrange);
    return u < 1.0 ? 1 : (u < 2.0 ? 2 : 3);
}
int fragment(int q, vec3 axis, inout uint rng, inout int fid[kFragMax], inout vec4 fp[kFragMax]) {
    int ql = q == 4 ? 2 : (q == 5 ? 1 : q);
    vec3 e1 = abs(axis.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    e1 = normalize(e1 - axis * dot(e1, axis));
    vec3 e2 = cross(axis, e1);
    for (int tries = 0; tries < kFragTries; tries++) {
        int n = 0;
        int endA = ql, endB = ql;
        float leftA = 0.5 * uSqrtS, leftB = 0.5 * uSqrtS;
        bool openA = true, openB = true;
        for (int it = 0; it < kFragMax; it++) {
            if (!(openA || openB) || n >= kFragMax - 1) break;
            for (int side = 0; side < 2; side++) {
                bool op = side == 0 ? openA : openB;
                if (!op || n >= kFragMax - 1) continue;
                int f = popFlavour(rng);
                int sp = side == 0 ? mesonOf(endA, f, rng) : mesonOf(f, endB, rng);
                if (side == 0) endA = f; else endB = f;
                float m = spMass(sp);
                float z = 1.0 - pow(randOpen(rng), 1.0 / (1.0 + kFragA));
                float left = side == 0 ? leftA : leftB;
                float E = max(m, z * left);
                left -= E;
                float g1 = sqrt(-2.0 * log(randOpen(rng)));
                float ph = 2.0 * kPi * randU(rng);
                float px = kFragPt * g1 * cos(ph), py = kFragPt * g1 * sin(ph);
                float pl = sqrt(max(0.0, E * E - m * m - px * px - py * py));
                vec3 p3 = e1 * px + e2 * py + axis * (side == 0 ? pl : -pl);
                fid[n] = sp;
                fp[n] = vec4(p3, sqrt(dot(p3, p3) + m * m));
                n++;
                if (side == 0) { leftA = left; if (left < kFragStop) openA = false; }
                else { leftB = left; if (left < kFragStop) openB = false; }
            }
        }
        int last = mesonOf(endA, endB, rng);
        fid[n] = last;
        fp[n] = vec4(0.0, 0.0, 0.0, spMass(last));
        n++;
        float mSum = 0.0;
        vec4 tot = vec4(0.0);
        for (int i = 0; i < kFragMax; i++) { if (i >= n) break; mSum += spMass(fid[i]); tot += fp[i]; }
        if (mSum >= uSqrtS * (1.0 - 1.0e-6)) continue;
        float M = sqrt(max(0.0, tot.w * tot.w - dot(tot.xyz, tot.xyz)));
        vec4 back = vec4(-tot.xyz, tot.w);
        for (int i = 0; i < kFragMax; i++) { if (i >= n) break; fp[i] = boostFromRest(fp[i], back, M); }
        float lo = 0.0, hi = 1.0;
        for (int it = 0; it < 40; it++) {
            float e = 0.0;
            for (int i = 0; i < kFragMax; i++) { if (i >= n) break; float mi = spMass(fid[i]); e += sqrt(hi * hi * dot(fp[i].xyz, fp[i].xyz) + mi * mi); }
            if (e >= uSqrtS) break;
            hi *= 2.0;
        }
        for (int it = 0; it < 60; it++) {
            float c = 0.5 * (lo + hi);
            float e = 0.0;
            for (int i = 0; i < kFragMax; i++) { if (i >= n) break; float mi = spMass(fid[i]); e += sqrt(c * c * dot(fp[i].xyz, fp[i].xyz) + mi * mi); }
            if (e < uSqrtS) lo = c; else hi = c;
        }
        float k = 0.5 * (lo + hi);
        for (int i = 0; i < kFragMax; i++) { if (i >= n) break; float mi = spMass(fid[i]); vec3 p3 = fp[i].xyz * k; fp[i] = vec4(p3, sqrt(dot(p3, p3) + mi * mi)); }
        return n;
    }
    return 0;
}

// the cross section at one energy E (GeV^-2): Born or with initial-state radiation; delta = E - the window's mass, kept exact for the narrow resonances
float scanSigma(float delta) {
    float refM = uScanRes == 0 ? kMphi : (uScanRes == 1 ? kMjpsi : (uScanRes == 2 ? kMups : (uScanRes == 3 ? kMZ : 2.0 * kMW)));
    float E = refM + delta;
    float dPhi = uScanRes == 0 ? delta : (E - kMphi);
    float dJpsi = uScanRes == 1 ? delta : (E - kMjpsi);
    float dUps = uScanRes == 2 ? delta : (E - kMups);
    float dZ = uScanRes == 3 ? delta : (E - kMZ);
    if (uIsr != 1) return sigmaProc(E, dPhi, dJpsi, dUps, dZ);
    // 0.106.0: sigma(s) = integral W(s,x) sigma_0(s (1 - x)) dx, W = Delta beta x^(beta-1) - (beta/2)(2 - x) (Benayoun et al. 1999,
    // Eq. (8), first order), x <= kIsrXMax. u = x^beta: midpoint rule in u, integrand sigma_0 [Delta - (1/2)(2 - x) x / u].
    // Every resonance's energy stays a shift from its mass: delta' = delta - E x / (1 + sqrt(1 - x)). Compensated (Kahan) sum.
    float L = 2.0 * log(E / kMe);
    float b = 2.0 * kAlpha / kPi * (L - 1.0);
    float d = 1.0 + kAlpha / kPi * (1.5 * L + kPi * kPi / 3.0 - 2.0);
    float h = pow(kIsrXMax, b) / float(kIsrNodes);
    float invB = 1.0 / b;
    precise float acc = 0.0;
    precise float comp = 0.0;
    for (int k = 0; k < kIsrNodes; k++) {
        float u = (float(k) + 0.5) * h;
        float x = pow(u, invB);
        float w = d - 0.5 * (2.0 - x) * (x / u);
        float dE = -E * x / (1.0 + sqrt(1.0 - x));
        precise float term = w * sigmaProc(E + dE, dPhi + dE, dJpsi + dE, dUps + dE, dZ + dE) - comp;
        precise float next = acc + term;
        comp = (next - acc) - term;
        acc = next;
    }
    return acc * h;
}

shared float sPart[64];

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (uMode == 3) {
        // 0.118.0: the beams' energy spread (discovery.h spreadNode): one workgroup per energy, one node per thread; every thread reaches the barrier
        uint pt = gl_WorkGroupID.x;
        uint k = gl_LocalInvocationID.x;
        float val = 0.0;
        if (int(pt) < uCount / kSpreadNodes) {
            float delta = fIn[pt];
            float refM = uScanRes == 0 ? kMphi : (uScanRes == 1 ? kMjpsi : (uScanRes == 2 ? kMups : (uScanRes == 3 ? kMZ : 2.0 * kMW)));
            float hw = 0.5 * uWinG;
            float dm = delta + (refM - uWinM);                           // E - M, kept as a shift (the narrow resonances)
            float v0 = asinh((dm - kSpreadSigmas * uSpread) / hw), v1 = asinh((dm + kSpreadSigmas * uSpread) / hw);
            float dv = (v1 - v0) / float(kSpreadNodes);
            float v = v0 + (float(k) + 0.5) * dv;
            float off = hw * sinh(v);                                    // E_k - M
            float z = (off - dm) / uSpread;
            float wk = exp(-0.5 * z * z) / (uSpread * 2.50662827463) * hw * cosh(v) * dv;
            float dk = off + (uWinM - refM);                             // E_k - refM
            if (uScanRes == 4) {                                         // 0.129.0: the W pair threshold: evenly spaced nodes (discovery.cpp spreadNode, uniform)
                float dz = 2.0 * kSpreadSigmas / float(kSpreadNodes);
                z = -kSpreadSigmas + (float(k) + 0.5) * dz;
                wk = exp(-0.5 * z * z) / 2.50662827463 * dz;
                dk = delta + uSpread * z;
            }
            if (refM + dk > 0.0) val = wk * scanSigma(dk);
        }
        sPart[k] = val;
        barrier();
        for (uint stride = 32u; stride > 0u; stride >>= 1u) {
            if (k < stride) sPart[k] += sPart[k + stride];
            barrier();
        }
        if (k == 0u && int(pt) < uCount / kSpreadNodes) {
            uint rngS = (uSeedLo ^ (pt * 2654435761u)) ^ (uSeedHi * 2246822519u) ^ 0x9E3779B9u;
            pcgNext(rngS);
            float sigNb = sPart[0] * kGeV2nb;
            fOut[pt] = sigNb;
            uOut[pt] = samplePoisson(sigNb * uLumiNbInv, rngS);
        }
        return;
    }
    if (idx >= uint(uCount)) return;
    uint rng = (uSeedLo ^ (idx * 2654435761u)) ^ (uSeedHi * 2246822519u) ^ 0x9E3779B9u;
    pcgNext(rng);

    if (uMode == 1) {
        float sigNb = scanSigma(fIn[idx]) * kGeV2nb;
        fOut[idx] = sigNb;
        uOut[idx] = samplePoisson(sigNb * uLumiNbInv, rng);
        return;
    }

    float w[13];
    float tot = 0.0;
    for (int c = 0; c < 13; c++) {
        float sc = chAllowed(c) ? sigmaCh(c, uSqrtS, uDeltaPhi, uDeltaJpsi, uDeltaUps, uDeltaZ) : 0.0;
        w[c] = sc;
        tot += sc;
    }
    if (!(tot > 0.0)) {
        fOut[idx] = -1.0;
        return;
    }
    float uPick = randU(rng) * tot;
    int ch = 0;
    for (int c = 0; c < 13; c++) {
        if (uPick < w[c]) { ch = c; break; }
        uPick -= w[c];
        ch = c;
    }

    int quark = 0;
    float cosT = 0.0;
    if (ch == 11) {                                                      // q qbar: the flavour by its cross section, the axis by its dsigma/dcos
        float wq[6];
        float tq = 0.0;
        wq[0] = 0.0;
        for (int q = 1; q <= 5; q++) { wq[q] = sigmaQuark(q, uSqrtS, uDeltaZ); tq += wq[q]; }
        float uq = randU(rng) * tq;
        quark = 5;
        for (int q = 1; q <= 5; q++) { if (uq < wq[q]) { quark = q; break; } uq -= wq[q]; }
        float fmax = quadMax(dsdcQuark(quark, uSqrtS, uDeltaZ, -1.0), dsdcQuark(quark, uSqrtS, uDeltaZ, 0.0), dsdcQuark(quark, uSqrtS, uDeltaZ, 1.0));
        for (int it = 0; it < 512; it++) {
            cosT = 2.0 * randU(rng) - 1.0;
            if (dsdcQuark(quark, uSqrtS, uDeltaZ, cosT) >= fmax * randU(rng)) break;
        }
    } else if (ch == 10) {
        cosT = sampleBhabha(rng);
    } else {
        cosT = sampleCos(ch, rng);
    }
    if (uMode == 2) {                                                    // 0.106.1 (tests: vk_compare gpuCollider): the first fermion's cos theta alone
        fOut[idx] = cosT;
        return;
    }
    // the collision's own particles
    int fid[kFragMax];
    vec4 fp[kFragMax];
    for (int i = 0; i < kFragMax; i++) { fid[i] = S_NU; fp[i] = vec4(0.0); }
    int npri = 0;
    float sT = sqrt(max(0.0, 1.0 - cosT * cosT));
    float ph = 2.0 * kPi * randU(rng);
    vec3 axis = vec3(sT * cos(ph), sT * sin(ph), cosT);
    if (ch == 11) {
        npri = fragment(quark, axis, rng, fid, fp);
        if (npri == 0) { fOut[idx] = -1.0; return; }
    } else {
        int sa = (ch == 0 || ch == 4 || ch == 6) ? S_MU : ((ch == 1 || ch == 7) ? S_TAU : ((ch == 3 || ch == 5 || ch == 10) ? S_E : (ch == 8 ? S_K : (ch == 9 ? S_KS : (ch == 12 ? S_NU : S_G)))));
        int sb = ch == 9 ? S_KL : sa;
        vec4 q1 = vec4(0.0), q2 = vec4(0.0);
        twoBody(uSqrtS, spMass(sa), spMass(sb), axis, q1, q2);
        if (ch == 12) randU(rng);                                        // (the CPU picks the neutrino's kind here)
        fid[0] = sa; fp[0] = q1;
        fid[1] = sb; fp[1] = q2;
        npri = 2;
    }
    // each primary and its decays, depth first (the order of the random numbers differs from the CPU's; the laws are the same)
    int ssp[kMaxStack];
    vec4 smom[kMaxStack];
    vec3 svtx[kMaxStack];
    for (int i = 0; i < kMaxStack; i++) { ssp[i] = S_NU; smom[i] = vec4(0.0); svtx[i] = vec3(0.0); }
    float eA = -1.0, eB = -1.0, mAv = 0.0, mBv = 0.0;
    vec3 pA = vec3(0.0), pB = vec3(0.0);
    for (int pi = 0; pi < kFragMax; pi++) {
        if (pi >= npri) break;
        int top = 0;
        ssp[0] = fid[pi]; smom[0] = fp[pi]; svtx[0] = vec3(0.0); top = 1;
        for (int guard = 0; guard < 256; guard++) {
            if (top <= 0) break;
            top--;
            int s = ssp[top];
            vec4 p = smom[top];
            vec3 at0 = svtx[top];
            float m = spMass(s);
            float pm = length(p.xyz);
            float ct = spCtau(s);
            bool done = false;
            if (ct > 0.0 && pm > 0.0 && m > 0.0 && top + 3 <= kMaxStack) {
                float flight = pm / m * ct * (-log(randOpen(rng)));
                vec3 dir = p.xyz / pm;
                if (flight < pathToSurface(at0, dir, spStop(s))) {
                    ivec3 dd = ivec3(S_NU);
                    vec4 q0 = vec4(0.0), q1 = vec4(0.0), q2 = vec4(0.0);
                    int n = decayAtRest(s, rng, dd, q0, q1, q2);
                    if (n > 0) {
                        vec4 P = vec4(p.xyz, sqrt(pm * pm + m * m));
                        vec3 at = at0 + dir * flight;
                        for (int k = 0; k < 3; k++) {
                            if (k >= n) break;
                            vec4 q = k == 0 ? q0 : (k == 1 ? q1 : q2);
                            int dk = k == 0 ? dd.x : (k == 1 ? dd.y : dd.z);
                            vec4 L = boostFromRest(q, P, m);
                            float mk = spMass(dk);
                            ssp[top] = dk; smom[top] = vec4(L.xyz, sqrt(dot(L.xyz, L.xyz) + mk * mk)); svtx[top] = at;
                            top++;
                        }
                        done = true;
                    }
                }
            }
            if (done || s == S_NU) continue;
            vec4 v = smearVec4(vec4(p.xyz, sqrt(pm * pm + m * m)), m, spCharged(s), s == S_G, rng);
            if (v.w > eA) { eB = eA; pB = pA; mBv = mAv; eA = v.w; pA = v.xyz; mAv = m; }
            else if (v.w > eB) { eB = v.w; pB = v.xyz; mBv = m; }
        }
    }
    float mPair = eB >= 0.0 ? pairMass(pA, mAv, pB, mBv) : 0.0;

    fOut[idx] = mPair;
    uint nb = uint(uNBins);
    atomicAdd(uOut[nb + 2u], 1u);
    atomicAdd(uOut[nb + 3u + uint(ch)], 1u);
    if (mPair < uMassMin) {
        atomicAdd(uOut[nb], 1u);
    } else if (mPair >= uMassMax) {
        atomicAdd(uOut[nb + 1u], 1u);
    } else {
        int bi = clamp(int((mPair - uMassMin) / (uMassMax - uMassMin) * float(uNBins)), 0, uNBins - 1);
        atomicAdd(uOut[uint(bi)], 1u);
    }
}
)";

static const char* const kJumpShowCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Fixed { uint fixedG[]; };
layout(std430, binding = 1) writeonly buffer Shown { uint shownG[]; };
uniform int uJn;
uniform uvec2 uT0;
uniform uvec2 uT1;

uvec2 mul64(uvec2 a, uvec2 b) { uint hi, lo; umulExtended(a.x, b.x, hi, lo); return uvec2(lo, hi + a.x * b.y + a.y * b.x); }
uvec2 add64(uvec2 a, uvec2 b) { uint c; uint lo = uaddCarry(a.x, b.x, c); return uvec2(lo, a.y + b.y + c); }
uvec2 xorShift(uvec2 z, int n) {
    uvec2 s = n >= 32 ? uvec2(z.y >> uint(n - 32), 0u) : uvec2((z.x >> uint(n)) | (z.y << uint(32 - n)), z.y >> uint(n));
    return z ^ s;
}
bool shown(uint i, uint pop) {
    uvec2 z = add64(mul64(uvec2(i, pop << 8), uvec2(0x7F4A7C15u, 0x9E3779B9u)), uvec2(0xD9B4E019u, 0x632BE59Bu));
    z = mul64(xorShift(z, 30), uvec2(0x1CE4E5B9u, 0xBF58476Du));
    z = mul64(xorShift(z, 27), uvec2(0x133111EBu, 0x94D049BBu));
    z = xorShift(z, 31);
    uvec2 m = uvec2((z.x >> 11u) | (z.y << 21u), z.y >> 11u);
    uvec2 T = pop == 1u ? uT1 : uT0;
    return m.y < T.y || (m.y == T.y && m.x < T.x);
}
void main() {
    uint w = gl_GlobalInvocationID.x;
    uint total = 2u * uint(uJn);
    if (w >= (total + 3u) / 4u) return;
    uint fixedWord = fixedG[w], word = 0u;
    for (uint j = 0u; j < 4u; j++) {
        uint k = 4u * w + j, v = 255u;
        if (k < total) {
            uint pop = k >= uint(uJn) ? 1u : 0u;
            uint g = (fixedWord >> (8u * j)) & 255u;
            if (g != 255u && shown(k - pop * uint(uJn), pop)) v = g;
        }
        word |= v << (8u * j);
    }
    shownG[w] = word;
}
)";

// ---- 0.57.1: the Molecule Lab's Density cloud on the graphics card (single precision only: no double anywhere) ----
// Each dot's place on the picture, size and depth weight, per frame (molecule/mol_cloud.h molGlowDot is the reference, in double, the formulas of the
// processor's path in the same order): the view R p + pan (R the camera's rotation, its first two rows uR0, uR1; 0.98.1: the depth row is no longer used), X = cx + vx s, Y = cy - vy s; off the picture: r = 0
// (not drawn); else r = 4.6 and wt = 0.75 for every dot (0.98.1: before, r and wt grew toward the front, a 4x bias). One invocation a dot.
static const char* const kMolDotsCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Pts { float pts[]; };
layout(std430, binding = 1) writeonly buffer Dots { vec4 dots[]; };
uniform vec4 uR0;                           // R[0] R[1] R[2] panX
uniform vec4 uR1;                           // R[3] R[4] R[5] panY
uniform vec4 uScr;                          // cx, cy (points), s (points per angstrom), unused
uniform vec2 uView;                         // the picture's width and height (points)
uniform int uN;
uniform int uNPos;                          // 0.129.0: the first uNPos dots are of the first colour, the rest of the second (Deformation: + then -): their wt is made negative
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= uint(uN)) return;
    float x = pts[3u * i], y = pts[3u * i + 1u], z = pts[3u * i + 2u];
    float sgn = int(i) < uNPos ? 1.0 : -1.0;
    float vx = uR0.x * x + uR0.y * y + uR0.z * z + uR0.w;
    float vy = uR1.x * x + uR1.y * y + uR1.z * z + uR1.w;
    float X = uScr.x + vx * uScr.z, Y = uScr.y - vy * uScr.z;
    if (X < 0.0 || X > uView.x || Y < 0.0 || Y > uView.y) { dots[i] = vec4(X, Y, 0.0, 0.0); return; }
    dots[i] = vec4(X, Y, 4.6, 0.75 * sgn); // 0.98.1: one radius and one weight for every dot (kCloudDotR, kCloudDotWt): no depth bias in the orthographic view
}
)";
// 0.57.1: the cloud's soft dots from the dots the compute shader above wrote (one instance a dot, its vec4 as an attribute): what softDot and the blob
// shader (kBlobVS, kind 6 with one colour group) hand the blob fragment shader (kBlobFS), a kind-4 soft dot of light min(1, uLight wt); r = 0: not drawn.
static const char* const kMolDotVS = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 aDot;          // X, Y (points), r (points; 0 = not drawn), wt (the depth weight)
uniform vec2 uSize;
uniform float uLight;                       // the exposure x 12,000 / dots: the light of a dot of depth weight 1 (cloud_light.h cloudDotLight before its depth weight)
uniform vec4 uColour;
uniform vec4 uColour2;                      // 0.129.0: the colour of a dot whose wt is negative (kMolDotsCS uNPos)
out vec2 vLocal;
flat out vec4 vPosKind;
flat out vec4 vFocal;
flat out vec4 vC0;
flat out vec4 vC1;
flat out vec4 vC2;
void main() {
    vFocal = vec4(0.0); vC1 = vec4(0.0); vC2 = vec4(0.0);
    if (!(aDot.z > 0.0)) { vLocal = vec2(0.0); vPosKind = vec4(0.0); vC0 = vec4(0.0); gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    float r = aDot.z;
    vec4 col = aDot.w < 0.0 ? uColour2 : uColour;
    float a = clamp(min(1.0, uLight * abs(aDot.w)), 0.0, 1.0);
    float ext = r + 1.0;
    vec2 p = aDot.xy + aCorner * 2.0 * ext;
    vLocal = aCorner * 2.0 * ext / max(r, 1e-6);
    vPosKind = vec4(aDot.xy, r, 4.0); vC0 = vec4(col.rgb, a * col.a);
    gl_Position = vec4(p.x / uSize.x * 2.0 - 1.0, 1.0 - p.y / uSize.y * 2.0, 0.0, 1.0);
}
)";
// 0.57.1: the exposure's grid from the same dots: each drawn dot one point in its 8 x 8-point cell adding its footprint wt r^2 0.785 (glowBlobs' grid, summed
// in another order), drawn into the small float picture with kCloudGridFS
static const char* const kMolGridVS = R"(#version 330 core
layout(location = 1) in vec4 aDot;
uniform vec2 uGrid;                         // the grid's cells across and down (int(w / 8) + 2, int(h / 8) + 2)
out float vVal;
void main() {
    vVal = 0.0;
    gl_PointSize = 1.0;
    if (!(aDot.z > 0.0)) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    vVal = abs(aDot.w) * aDot.z * aDot.z * 0.785;   // (0.129.0: abs, a dot of the second colour has a negative wt)
    int cx = max(0, min(int(uGrid.x) - 1, int(aDot.x / 8.0))), cy = max(0, min(int(uGrid.y) - 1, int(aDot.y / 8.0)));
    gl_Position = vec4((float(cx) + 0.5) / uGrid.x * 2.0 - 1.0, (float(cy) + 0.5) / uGrid.y * 2.0 - 1.0, 0.0, 1.0);
}
)";

// 0.67.0: the nucleus' Density look on the card (Vulkan; render/nucdens_card.h, atom/nucdens_check.h): atom_core.cpp projectChargeDensity in single precision,
// then the cells' squares for the blob program (kind 2, as atom_view.cpp makes them on the processor). uStep 0: the deformed shapes' rays on the quarter grid
// (trapezoids of one surface thickness through the table over (across^2, |along|)); 1: each cell's column density (the rays read by interpolation, or the
// round shapes' radial tables); 2: the brightest cell (one group); 3: each cell's square (r = 0, nothing drawn, under 1 % of the brightest), in the
// processor's colour and opacity 0.95 v / peak.
static const char* const kNucDensCS = R"(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Tab { float tab[]; };   // deformed: the table T (nT x nT, row |z|); round: I0, K0, K2, I2 (nR each)
layout(std430, binding = 1) buffer Rays { float rays[]; };          // the quarter grid's ray sums, qn x qn (row: across the axis)
layout(std430, binding = 2) buffer Grid { float grid[]; };          // the cells' values, G x G (row 0 at the top), then the brightest at G * G
layout(std430, binding = 3) writeonly buffer Out { vec4 outb[]; };  // the squares, 5 vec4 a cell (Renderer2D::Blob)
uniform int uStep;
uniform int uRadial;                        // 1: round (or the deuteron): the radial tables
uniform ivec4 uN;                           // nT (round: nR), qn, G, the deuteron's P2 part (kk != 0)
uniform vec4 uRay;                          // rE2 (fm^2), 1 / hT, 1 / hU, dl (fm)
uniform vec4 uAxis;                         // n1, n2, n3 (the axis in the picture's frame), nperp
uniform vec4 uCell;                         // half (fm), cell (fm), hq (fm), hR (fm)
uniform vec2 uDir;                          // sx, sy: the projected axis
uniform vec4 uScreen;                       // the grid's top left (points), a cell (points)
uniform vec4 uColour;
shared float sMax[64];

float rho(float rp2, float z) {
    int nT = uN.x;
    float ip = rp2 * uRay.z, iz = abs(z) * uRay.y;
    if (ip >= float(nT - 1) || iz >= float(nT - 1)) return 0.0;
    int a = int(ip), b = int(iz);
    float fa = ip - float(a), fb = iz - float(b);
    int r0 = b * nT + a;
    return (1.0 - fb) * ((1.0 - fa) * tab[r0] + fa * tab[r0 + 1]) + fb * ((1.0 - fa) * tab[r0 + nT] + fa * tab[r0 + nT + 1]);
}
float lerpT(int which, float i) {
    int nR = uN.x, k = int(i);
    if (k >= nR - 1) return 0.0;
    int o = which * nR + k;
    return tab[o] + (tab[o + 1] - tab[o]) * (i - float(k));
}

void main() {
    int i = int(gl_GlobalInvocationID.x);
    int qn = uN.y, G = uN.z;
    if (uStep == 0) {
        if (i >= qn * qn) return;
        int it = i / qn, is = i - it * qn;
        float s = float(is) * uCell.z, t = float(it) * uCell.z, q2 = s * s + t * t;
        float sum = 0.0, h = 0.0;
        if (q2 < uRay.x) {
            float L = sqrt(uRay.x - q2), z0 = s * uAxis.w;
            int K = max(2, int(ceil(2.0 * L / uRay.w)));
            h = 2.0 * L / float(K);
            for (int k = 1; k < K; k++) {
                float l = -L + float(k) * h, z = z0 + l * uAxis.z, r2 = q2 + l * l;
                sum += rho(max(0.0, r2 - z * z), z);
            }
        }
        rays[i] = sum * h;
        return;
    }
    if (uStep == 1) {
        if (i >= G * G) return;
        int row = i / G, col = i - row * G;
        float x = -uCell.x + (float(col) + 0.5) * uCell.y, y = uCell.x - (float(row) + 0.5) * uCell.y;
        float v = 0.0;
        if (uRadial == 1) {
            float R = sqrt(x * x + y * y), ri = R / uCell.w;
            v = lerpT(0, ri);
            if (uN.w != 0) { float nx = x * uAxis.x + y * uAxis.y; v += 1.5 * nx * nx * lerpT(1, ri) + 1.5 * uAxis.z * uAxis.z * lerpT(2, ri) - 0.5 * lerpT(3, ri); }
            v = max(0.0, v);
        } else {
            float fs = abs(x * uDir.x + y * uDir.y) / uCell.z, ft = abs(-x * uDir.y + y * uDir.x) / uCell.z;
            if (fs < float(qn - 1) && ft < float(qn - 1)) {
                int a = int(fs), b = int(ft);
                float fa = fs - float(a), fb = ft - float(b);
                int r0 = b * qn + a;
                v = (1.0 - fb) * ((1.0 - fa) * rays[r0] + fa * rays[r0 + 1]) + fb * ((1.0 - fa) * rays[r0 + qn] + fa * rays[r0 + qn + 1]);
            }
        }
        grid[i] = v;
        return;
    }
    if (uStep == 2) {
        int l = int(gl_LocalInvocationID.x);
        float m = 0.0;
        for (int k = l; k < G * G; k += 64) m = max(m, grid[k]);
        sMax[l] = m;
        memoryBarrierShared();
        barrier();
        if (l == 0) {
            float top = 0.0;
            for (int k = 0; k < 64; k++) top = max(top, sMax[k]);
            grid[G * G] = top;
        }
        return;
    }
    if (i >= G * G) return;
    int row = i / G, col = i - row * G;
    float peak = grid[G * G];
    float v = peak > 0.0 ? grid[i] / peak : 0.0;
    bool shown = peak > 0.0 && !(v < 0.01);
    outb[5 * i] = vec4(uScreen.x + (float(col) + 0.5) * uScreen.z, uScreen.y + (float(row) + 0.5) * uScreen.z, shown ? uScreen.z / 2.0 : 0.0, 2.0);
    outb[5 * i + 1] = vec4(0.0);
    outb[5 * i + 2] = vec4(uColour.rgb, shown ? 0.95 * v : 0.0);
    outb[5 * i + 3] = vec4(0.0);
    outb[5 * i + 4] = vec4(0.0);
}
)";

// 0.68.0: the Orbit Lab's trails, orbits and distance rings on the card (Vulkan; render/lines_card.h, orbit/orbit_lines.h). The processor's LinePen
// (orbit/orbit_lines.cpp) is the reference: each polyline's points (a trail's points, an orbit's 257 corners, a ring's 97) are kept on the card as two
// floats each (a high and a low part of the double, so a point minus the view's reference point C is exact to single precision of that difference); a
// piece from point i - 1 to point i is projected as orbit_view's proj() (the same turn, mild perspective and offsets, worked out about C), and a piece
// that is long on the picture and near it is drawn as the processor does: a trail as a Catmull-Rom curve through its neighbours, an orbit from its
// ellipse, each in min(4096, ceil(L / 4)) steps. kLinesCS: step 0 each piece's ends on the picture and its number of steps; step 1 the offsets (one
// workgroup's prefix sum) and the draw's vertex count; step 2 (the start-up check only) every step's point. kLinesVS: six corners a step, the step
// clipped to the picture with a 20-point margin and widened as Renderer2D::line, drawn with kFragmentShader (mode 0).
static const char* const kLinesHeadCSPart = R"(#version 430 core
layout(local_size_x = 256) in;
struct Run { uvec4 a; ivec4 b; ivec4 c; vec4 colour; vec4 style; vec4 tailHi; vec4 tailLo; vec4 pa; vec4 qb; };
layout(std430, binding = 0) readonly buffer Pts { vec4 pts[]; };
layout(std430, binding = 1) readonly buffer Runs { Run runs[]; };
layout(std430, binding = 2) buffer Off { uint off[]; };
layout(std430, binding = 3) buffer Scr { vec4 scr[]; };
layout(std430, binding = 4) buffer Ind { uint ind[]; };
layout(std430, binding = 5) buffer Chk { vec4 chk[]; };
uniform int uStep;
)";
// run.a: the first slot of its points, the ring's size, the ring's start, the points (n); run.b: its first and last piece, its kind (0 straight, 1 a
// trail: point n is the body itself, tail; 2 an orbit), its first piece among all; run.c.x: the slot of the unit circle's 257 corners (orbits);
// style.x: the width; pa, qb: an orbit's P a and Q b (m) and (qb.w) the step of E between corners
static const char* const kLinesPart = R"(
uniform vec3 uCHi;
uniform vec3 uCLo;
uniform vec4 uRot;
uniform vec4 uProj;
uniform vec4 uScr;
uniform vec4 uView;
uniform ivec4 uN;
int runOf(int g) {
    int lo = 0, hi = uN.x - 1;
    while (lo < hi) { int mid = (lo + hi + 1) / 2; if (runs[mid].b.w <= g) lo = mid; else hi = mid - 1; }
    return lo;
}
void pointHL(int r, int i, out vec3 hi, out vec3 lo) {
    uvec4 a = runs[r].a;
    int n = int(a.w);
    if (runs[r].b.z == 1 && i >= n) { hi = runs[r].tailHi.xyz; lo = runs[r].tailLo.xyz; return; }
    int k = clamp(i, 0, n - 1);
    uint s = a.x + (a.z + uint(k)) % a.y;
    hi = pts[2u * s].xyz; lo = pts[2u * s + 1u].xyz;
}
vec3 pointOf(int r, int i) {
    vec3 h = vec3(0.0), l = vec3(0.0);
    pointHL(r, i, h, l);
    precise vec3 d = (h - uCHi) + (l - uCLo);
    return d;
}
// 0.75.0: a point about C in the camera's space (orbit/camera.h ViewCam::proj): 3D x right, y up, z the distance in front (m); 2D x1, y2 and 1
vec3 camOf(vec3 v) {
    float x1 = v.x * uRot.x - v.y * uRot.y;
    float y1 = v.x * uRot.y + v.y * uRot.x;
    float y2 = y1 * uRot.z - v.z * uRot.w;
    float dep = y1 * uRot.w + v.z * uRot.z;
    if (uProj.y > 0.0) return vec3(x1 + uScr.z, y2 + uScr.w, uProj.y - (uProj.z + dep));
    return vec3(x1, y2, 1.0);
}
// a camera-space point in front of the near plane on the picture
vec2 onPic(vec3 c) {
    if (uProj.y > 0.0) return vec2(uScr.x + uView.w * c.x / c.z, uScr.y - uView.w * c.y / c.z);
    return vec2(uScr.x + uProj.x * c.x, uScr.y - uProj.x * c.y);
}
// the part of a-b in front of the near plane (orbit/camera.h clipNear): false when none of it is
bool cutNear(vec3 a, vec3 b, out vec3 a2, out vec3 b2) {
    a2 = a; b2 = b;
    if (!(uProj.y > 0.0)) return true;
    float zn = uProj.w;
    bool ia = a.z >= zn, ib = b.z >= zn;
    if (ia && ib) return true;
    if (!ia && !ib) return false;
    float t = (zn - a.z) / (b.z - a.z);
    vec3 m = vec3(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), zn);
    if (ia) b2 = m; else a2 = m;
    return true;
}
int steps(int r, int i, vec2 qa, vec2 qc) {
    float L = length(qc - qa);
    float mg = 20.0 + L / 4.0;
    bool near = max(qa.x, qc.x) > -mg && min(qa.x, qc.x) < uView.x + mg && max(qa.y, qc.y) > -mg && min(qa.y, qc.y) < uView.y + mg;
    if (!near || !(L > 6.0)) return 1;
    int k = int(min(4096.0, ceil(L / 4.0)));
    int kind = runs[r].b.z;
    if (kind == 1 && i >= 2 && i <= int(runs[r].a.w)) return k;
    if (kind == 2 && k >= 3) return k;
    return 1;
}
// step j's point of piece i (k steps) in the camera's space: its ends (j 0 and k) or the curve between them
vec3 stepPoint(int r, int i, int k, int j) {
    if (j <= 0) return camOf(pointOf(r, i - 1));
    if (j >= k) return camOf(pointOf(r, i));
    float t = float(j) / float(k);
    if (runs[r].b.z == 1) {                      // the processor's Catmull-Rom curve, written from point a with the neighbours as steps from it (exact differences)
        vec3 ah = vec3(0.0), al = vec3(0.0), ch = vec3(0.0), cl = vec3(0.0), h0 = vec3(0.0), l0 = vec3(0.0), h3 = vec3(0.0), l3 = vec3(0.0);
        pointHL(r, i - 1, ah, al);
        pointHL(r, i, ch, cl);
        pointHL(r, i - 2, h0, l0);
        precise vec3 A = (ah - uCHi) + (al - uCLo);
        precise vec3 d1 = (ch - ah) + (cl - al);
        precise vec3 d0 = (h0 - ah) + (l0 - al);
        vec3 d3 = d1 * 2.0;                         // (p3 = c * 2 - a past the trail's end)
        if (i + 1 <= int(runs[r].a.w)) { pointHL(r, i + 1, h3, l3); precise vec3 e3 = (h3 - ah) + (l3 - al); d3 = e3; }
        float t2 = t * t;
        float t3 = t2 * t;
        vec3 v = A + ((d1 - d0) * t + (d0 * 2.0 + d1 * 4.0 - d3) * t2 + (d3 - d0 - d1 * 3.0) * t3) * 0.5;
        return camOf(v);
    }
    uint cs = uint(runs[r].c.x) + uint(i - 1);
    float cE = pts[2u * cs].x + pts[2u * cs + 1u].x;
    float sE = pts[2u * cs].y + pts[2u * cs + 1u].y;
    float h = runs[r].qb.w * float(j) / (2.0 * float(k));
    float s = sin(h);
    float ch = cos(h);
    float sinM = sE * ch + cE * s;
    float cosM = cE * ch - sE * s;
    vec3 v = pointOf(r, i - 1) + runs[r].pa.xyz * (-2.0 * sinM * s) + runs[r].qb.xyz * (2.0 * cosM * s);
    return camOf(v);
}
// the part of a-b on the picture with its margin (orbit/orbit_lines.h clipSeg, Liang-Barsky); 0.90.0: here, for the dashes' lengths too
bool clipSeg(vec2 a, vec2 b, out vec2 o0, out vec2 o1) {
    float xa = -uView.z, ya = -uView.z, xb = uView.x + uView.z, yb = uView.y + uView.z;
    vec2 d = b - a;
    o0 = a; o1 = b;
    if (a.x >= xa && a.x <= xb && b.x >= xa && b.x <= xb && a.y >= ya && a.y <= yb && b.y >= ya && b.y <= yb) return true;
    float t0 = 0.0, t1 = 1.0;
    for (int k = 0; k < 4; k++) {
        float p = k == 0 ? -d.x : k == 1 ? d.x : k == 2 ? -d.y : d.y;
        float q = k == 0 ? a.x - xa : k == 1 ? xb - a.x : k == 2 ? a.y - ya : yb - a.y;
        if (p == 0.0) { if (q < 0.0) return false; }
        else {
            float r = q / p;
            if (p < 0.0) { if (r > t1) return false; if (r > t0) t0 = r; }
            else { if (r < t0) return false; if (r < t1) t1 = r; }
        }
    }
    o0 = a + t0 * d; o1 = a + t1 * d;
    return true;
}
// step j's segment (step j - 1 to step j) cut at the near plane, on the picture; false: none of it is in front
bool stepSeg(int r, int i, int k, int j, out vec2 P0, out vec2 P1) {
    vec3 a = vec3(0.0), b = vec3(0.0);
    P0 = vec2(-1.0e9); P1 = vec2(-1.0e9);
    if (!cutNear(stepPoint(r, i, k, j - 1), stepPoint(r, i, k, j), a, b)) return false;
    P0 = onPic(a); P1 = onPic(b);
    return true;
}
)";
static const char* const kLinesMainCSPart = R"(
shared uint part[256];
void main() {
    int N = uN.y;
    if (uStep == 1) {
        uint t = gl_LocalInvocationID.x;
        uint n = uint(N);
        uint per = (n + 255u) / 256u;
        uint b0 = min(n, t * per);
        uint b1 = min(n, b0 + per);
        uint sum = 0u;
        for (uint i = b0; i < b1; i++) sum += off[i];
        part[t] = sum;
        memoryBarrierShared();
        barrier();
        for (uint d = 1u; d < 256u; d <<= 1u) {
            uint v = t >= d ? part[t - d] : 0u;
            memoryBarrierShared();
            barrier();
            part[t] += v;
            memoryBarrierShared();
            barrier();
        }
        uint run = part[t] - sum;
        for (uint i = b0; i < b1; i++) { uint c = off[i]; off[i] = run; run += c; }
        if (t == 255u) { off[n] = part[255]; ind[0] = 6u * part[255]; ind[1] = 1u; ind[2] = 0u; ind[3] = 0u; }
        // 0.90.0: each dashed run's pieces: where its dashes stand at each piece's start (the processor's LinePen carries it on over the drawn parts)
        for (int r = int(t); r < uN.x; r += 256) {
            if (!(runs[r].style.y > 0.0)) continue;
            float at = 0.0;
            for (int p = runs[r].b.w; p <= runs[r].b.w + runs[r].b.y - runs[r].b.x; p++) { scr[N + p].y = at; at += scr[N + p].x; }
        }
        return;
    }
    int g = int(gl_GlobalInvocationID.x);
    if (g >= N) return;
    int r = runOf(g);
    int i = runs[r].b.x + (g - runs[r].b.w);
    if (uStep == 0) {                            // 0.75.0: the piece's chord cut at the near plane decides its steps (orbit/orbit_lines.h chordNear)
        vec3 a = vec3(0.0), c = vec3(0.0);
        vec2 qa = vec2(-1.0e9), qc = vec2(-1.0e9);
        int k = 1;
        bool front = cutNear(camOf(pointOf(r, i - 1)), camOf(pointOf(r, i)), a, c);
        if (front) { qa = onPic(a); qc = onPic(c); k = steps(r, i, qa, qc); }
        off[g] = uint(k);
        scr[g] = vec4(qa, qc);
        // 0.90.0: a dashed run's piece (straight, one step): its length on the picture as drawn (cut to the picture with the margin), for the dashes' place
        vec2 c0 = vec2(0.0), c1 = vec2(0.0);
        float drawn = front && clipSeg(qa, qc, c0, c1) ? length(c1 - c0) : 0.0;
        scr[N + g] = vec4(drawn, 0.0, 0.0, 0.0);
        return;
    }
    int k = int(off[g + 1] - off[g]);
    for (int j = 1; j <= k; j++) {
        uint at = off[g] + uint(j - 1);
        vec2 P0 = vec2(0.0), P1 = vec2(0.0);
        if (at < uint(uN.z)) chk[at] = stepSeg(r, i, k, j, P0, P1) ? vec4(P0, P1) : vec4(-1.0e38);   // (none of it in front: -1e38, beyond any place on the picture)
    }
}
)";
static const char* const kLinesHeadVSPart = R"(#version 450
struct Run { uvec4 a; ivec4 b; ivec4 c; vec4 colour; vec4 style; vec4 tailHi; vec4 tailLo; vec4 pa; vec4 qb; };
layout(std430, set = 1, binding = 0) readonly buffer Pts { vec4 pts[]; };
layout(std430, set = 1, binding = 1) readonly buffer Runs { Run runs[]; };
layout(std430, set = 1, binding = 2) readonly buffer Off { uint off[]; };
layout(std430, set = 1, binding = 3) readonly buffer Scr { vec4 scr[]; };
uniform vec2 uSize;
out vec2 vUV;
out vec4 vColor;
out vec4 vParam;
)";
static const char* const kLinesMainVSPart = R"(
void main() {
    int v = gl_VertexIndex;
    int s = v / 6;
    int corner = v - s * 6;
    int lo = 0, hi = uN.y;
    while (hi - lo > 1) { int mid = (lo + hi) / 2; if (int(off[mid]) <= s) lo = mid; else hi = mid; }
    int g = lo;
    int k = int(off[g + 1] - off[g]);
    int j = s - int(off[g]);
    int r = runOf(g);
    int i = runs[r].b.x + (g - runs[r].b.w);
    vec2 A = vec2(0.0), B = vec2(0.0);
    vec2 P0 = A, P1 = B;
    bool keep = stepSeg(r, i, k, j + 1, A, B) && clipSeg(A, B, P0, P1);   // 0.75.0: cut at the near plane first (3D), then to the picture
    vec4 col = runs[r].colour;
    float w = runs[r].style.x;
    vec2 d = P1 - P0;
    float len = length(d);
    vec2 pos = vec2(-1.0e4, -1.0e4);
    if (keep && len >= 1e-9) {
        if (w < 1.0) { col.a *= w; w = 1.0; }
        vec2 nrm = vec2(-d.y, d.x) / len * (w / 2.0);
        bool end1 = corner == 1 || corner == 2 || corner == 4;
        bool plus = corner == 0 || corner == 1 || corner == 3;
        pos = (end1 ? P1 : P0) + (plus ? nrm : -nrm);
    }
    vUV = vec2(0.0); vColor = col; vParam = vec4(0.0);
    if (runs[r].style.y > 0.0) {                 // 0.90.0: dashed (a straight run: one step a piece): its place along the run at each end (kFragmentShader mode 9)
        bool end1 = corner == 1 || corner == 2 || corner == 4;
        float s0 = scr[uN.y + g].y;
        vUV = vec2(end1 ? s0 + len : s0, 0.0);
        vParam = vec4(9.0, runs[r].style.y, runs[r].style.y + runs[r].style.z, 0.0);
    }
    gl_Position = vec4(pos.x / uSize.x * 2.0 - 1.0, 1.0 - pos.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

// 0.68.0: the Molecule Lab's Density surface on the card (Vulkan; render/surface_card.h, molecule/surface_draw.h). The surface's vertices (place, normal,
// potential) and triangles stay on the card while the density stays (a vibration's new phase: sent once); kSurfaceCS turns and colours the vertices as
// molecule_view.cpp did on the processor (step 0), keys each triangle by its depth as molecule/depth_order.h does (step 1: the float's bits made monotonic,
// with the triangle's number) and sorts the keys far to near (steps 2 to 4: a bitonic sort by key, then number, so equal depths keep the processor's order
// by number); kSurfaceVS draws the triangles in that order, each lit front or back by its winding on the picture, with kFragmentShader (mode 0).
static const char* const kSurfaceCS = R"(#version 430 core
layout(local_size_x = 256) in;
layout(std430, binding = 0) readonly buffer Mesh { vec4 mesh[]; };
layout(std430, binding = 1) readonly buffer Tri { uint tri[]; };
layout(std430, binding = 2) buffer Vert { vec4 vert[]; };
layout(std430, binding = 3) buffer Keys { uvec2 keys[]; };
layout(std430, binding = 4) readonly buffer Ind { uint ind[]; };
uniform int uStep;
uniform ivec4 uN;
uniform ivec2 uKJ;
uniform vec4 uR0;
uniform vec4 uR1;
uniform vec4 uR2;
uniform vec4 uCam;
uniform vec4 uS;
uniform vec4 uPlain;
shared uvec2 sk[512];
bool after(uvec2 a, uvec2 b) { return a.x > b.x || (a.x == b.x && a.y > b.y); }
// 0.98.0 / 0.102.0 (Bug #20): IEC 61966-2-1 sRGB decode; luminance-symmetric linear ESP colormap (C++ twin molecule/surface_draw.h surfacePotLinear)
vec3 surfDecode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 potColour(float t) {
    if (isnan(t) || isinf(t)) return vec3(0.214041, 0.214041, 0.214041);   // 0.102.0: linear of mid-grey 0.5 (kSurfacePotNoneLin)
    float c = clamp(t, -1.0, 1.0);
    vec3 e = c < 0.0 ? vec3(0.680212, 0.020000, 0.015000) : vec3(0.020000, 0.134989, 0.820000);
    vec3 w = vec3(0.900000, 0.900000, 0.900000);
    return w + (e - w) * abs(c);
}
void localSort(int kFrom, int kTo, int jTop) {
    uint t = gl_LocalInvocationID.x;
    uint base = gl_WorkGroupID.x * 512u;
    sk[t] = keys[base + t];
    sk[t + 256u] = keys[base + t + 256u];
    memoryBarrierShared();
    barrier();
    for (int k = kFrom; k <= kTo; k *= 2) {
        for (int j = (jTop > 0 ? jTop : k / 2); j > 0; j /= 2) {
            uint uj = uint(j);
            uint i = (t / uj) * 2u * uj + (t % uj);
            uint l = i + uj;
            bool up = ((base + i) & uint(k)) == 0u;
            uvec2 a = sk[i], b = sk[l];
            if (up ? after(a, b) : after(b, a)) { sk[i] = b; sk[l] = a; }
            memoryBarrierShared();
            barrier();
        }
    }
    keys[base + t] = sk[t];
    keys[base + t + 256u] = sk[t + 256u];
}
// 0.90.0 (uN.w 1: the surface made on the card, kSurfaceMakeCS): its counts from ind[4] and ind[5], and the sort over the first power of two from 512 that
// holds its triangles (uN.z is then the room's: the passes beyond that size, and the blocks past it, end at once; the part sorted holds every triangle
// and is left as a sort of it alone would leave it, since the rest are all padding keys)
int vertsN() { return uN.w != 0 ? int(ind[4]) : uN.x; }
int trisN() { return uN.w != 0 ? int(ind[5]) : uN.y; }
uint sortN() {
    if (uN.w == 0) return uint(uN.z);
    uint p = 512u;
    while (p < uint(trisN()) && p < uint(uN.z)) p *= 2u;
    return p;
}
void main() {
    uint P = sortN();
    if (uStep == 2) { if (gl_WorkGroupID.x * 512u >= P) return; localSort(2, min(int(P), 512), 0); return; }
    if (uStep == 4) { if (gl_WorkGroupID.x * 512u >= P || uint(uKJ.x) > P) return; localSort(uKJ.x, uKJ.x, 256); return; }
    uint g = gl_GlobalInvocationID.x;
    if (uStep == 0) {
        if (g >= uint(vertsN())) return;
        vec4 p = mesh[2u * g], n = mesh[2u * g + 1u];
        float sx = uCam.z + (uR0.x * p.x + uR0.y * p.y + uR0.z * p.z + uCam.x) * uS.x;
        float sy = uCam.w - (uR1.x * p.x + uR1.y * p.y + uR1.z * p.z + uCam.y) * uS.x;
        float sz = uR2.x * p.x + uR2.y * p.y + uR2.z * p.z;
        float vz = uR2.x * n.x + uR2.y * n.y + uR2.z * n.z;
        float d = min(abs(vz), 1.0);
        vec3 base = uS.z > 0.5 ? potColour(p.w / uS.y) : surfDecode(uPlain.rgb);
        vert[2u * g] = vec4(sx, sy, sz, 0.0);
        vert[2u * g + 1u] = vec4(base * d, 1.0);   // 0.102.0 (Bug #20): linear Lambert light directly (molecule/surface_draw.h surfaceColours)
        return;
    }
    if (uStep == 1) {
        if (g >= P) return;
        if (g < uint(trisN())) {
            float tz = vert[2u * tri[3u * g]].z + vert[2u * tri[3u * g + 1u]].z;
            tz = tz + vert[2u * tri[3u * g + 2u]].z;
            uint u = floatBitsToUint(tz);
            keys[g] = uvec2((u & 0x80000000u) != 0u ? ~u : (u | 0x80000000u), g);
        } else keys[g] = uvec2(0xFFFFFFFFu, g);
        return;
    }
    if (g >= P || uint(uKJ.x) > P) return;
    uint l = g ^ uint(uKJ.y);
    if (l <= g) return;
    bool up = (g & uint(uKJ.x)) == 0u;
    uvec2 a = keys[g], b = keys[l];
    if (up ? after(a, b) : after(b, a)) { keys[g] = b; keys[l] = a; }
}
)";
static const char* const kSurfaceVSHeadPart = R"(#version 450
layout(std430, set = 1, binding = 0) readonly buffer Vert { vec4 vert[]; };
layout(std430, set = 1, binding = 1) readonly buffer Tri { uint tri[]; };
layout(std430, set = 1, binding = 2) readonly buffer Keys { uvec2 keys[]; };
uniform vec2 uSize;
uniform vec2 uAlpha;
uniform vec4 uPane;
uniform vec4 uRotation;
layout(std430, set = 1, binding = 3) readonly buffer EventMesh { vec4 world[]; };
out vec2 vUV;
out vec4 vColor;
out vec4 vParam;
)";
static const char* const kSurfaceVSMainPart = R"(
// Event triples contain a segment (positive width), a point (negative
// radius), or a triangle (zero). The second w selects the projections.
vec2 projectEvent(vec3 p,int view) {
    vec2 xy=p.xy;
    if (view==2) xy=vec2(p.z,floatBitsToInt(p.y)<0 ? -length(p.xy) : length(p.xy));
    if (view==4) {
        float z=dot(vec2(-uRotation.y,uRotation.x),p.xz);
        xy=vec2(dot(uRotation.xy,p.xz),uRotation.z*p.y-uRotation.w*z);
        xy*=uAlpha.x/max(uAlpha.x-uRotation.w*p.y-uRotation.z*z,uAlpha.y);
    }
    return uPane.xy+vec2(xy.x,-xy.y)*uPane.z;
}
void main() {
    int v = gl_VertexIndex;
    int view=int(uPane.w);
    if (view!=0) {
        uint i=uint(v/6);
        uint base=6u*(view==4 ? keys[i].y : i);
        int j=v%6;
        vec4 a=world[base], b=world[base+2u];
        vUV=vec2(0.0); vParam=vec4(0.0); vColor=world[base+1u];
        gl_Position=vec4(-2.0,-2.0,0.0,1.0);
        if ((int(b.w)&view)==0) return;
        vec2 A=projectEvent(a.xyz,view), B=projectEvent(b.xyz,view);
        vec2 pos=A;
        bool right=j==1 || j==2 || j==4;
        bool bottom=j==2 || j>=4;
        if (a.w<0.0) {
            vec2 dir=vec2(right?1.0:-1.0,bottom?1.0:-1.0);
            pos=A+dir*(1.5-a.w);
            vUV=dir*((1.5-a.w)/(-a.w)); vParam.x=1.0;
        } else if (a.w>0.0) {
            vec2 d=B-A;
            if (length(d)<1e-7) return;
            pos=(right?B:A)+vec2(-d.y,d.x)*((bottom?-0.5:0.5)*max(1.0,a.w)/length(d));
            vColor.a*=min(1.0,a.w);
        } else {
            if (j>=3) return;
            pos=j==0?A:j==1?B:projectEvent(world[base+4u].xyz,view);
        }
        gl_Position=vec4(pos.x/uSize.x*2.0-1.0,1.0-pos.y/uSize.y*2.0,0.0,1.0);
        return;
    }
    int k = v / 3;
    int corner = v - 3 * k;
    uint t = keys[k].y;
    uint ia = tri[3u * t], ib = tri[3u * t + 1u], ic = tri[3u * t + 2u];
    vec2 A = vert[2u * ia].xy, B = vert[2u * ib].xy, C = vert[2u * ic].xy;
    float ex = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
    uint me = corner == 0 ? ia : corner == 1 ? ib : ic;
    vec4 col = vert[2u * me + 1u];
    col.a = ex < 0.0 ? uAlpha.x : uAlpha.y;
    vec2 pos = vert[2u * me].xy;
    if (col.a <= 0.0) pos = vec2(-8.0);   // 0.98.3: a side drawn with alpha 0 is left out (its three corners on one point outside the picture: no pixels)
    vUV = vec2(0.0); vColor = col; vParam = vec4(0.0);
    gl_Position = vec4(pos.x / uSize.x * 2.0 - 1.0, 1.0 - pos.y / uSize.y * 2.0, 0.0, 1.0);
}
)";

// 0.90.0: the Glow core's dots on the card (atom/cloud_dots.h glowDotsNear's quick pass, the same single-precision numbers: GlowNearPass): every dot of
// the cloud buffer projected as the processor's quick pass does, the ones within its reach of the core point kept (out[0] counts them, then four words
// each: its number and its place's three floats, bit for bit, at most uN.y; their order is the card's, the processor sorts them). The processor's full pass in double precision then runs over these few
// (glowDotsNearOf), so the dots it finds are the same as over all of them.
static const char* const kGlowNearCS = R"(#version 430 core
layout(local_size_x = 256) in;
layout(std430, binding = 0) readonly buffer Pts { float pts[]; };
layout(std430, binding = 1) buffer Out { uint outv[]; };
uniform vec4 uTurn;
uniform vec4 uPass;
uniform float uLim;
uniform ivec2 uN;
void main() {
    int i = int(gl_GlobalInvocationID.x);
    if (i >= uN.x) return;
    float x = pts[3 * i];
    float y = pts[3 * i + 1];
    float z = pts[3 * i + 2];
    float x1 = x * uTurn.x - y * uTurn.y;
    float y1 = x * uTurn.y + y * uTurn.x;
    float dep = y1 * uTurn.z - z * uTurn.w;
    float up = y1 * uTurn.w + z * uTurn.z;
    float f = uPass.y / (1.0 + dep * uPass.x);
    float ex = uPass.z + x1 * f;
    float ey = uPass.w - up * f;
    float d2 = ex * ex + ey * ey;
    if (isnan(d2) || !(d2 >= uLim)) {
        uint at = atomicAdd(outv[0], 1u);
        if (at < uint(uN.y)) {
            outv[1u + 4u * at] = uint(i);
            outv[2u + 4u * at] = floatBitsToUint(x);
            outv[3u + 4u * at] = floatBitsToUint(y);
            outv[4u + 4u * at] = floatBitsToUint(z);
        }
    }
}
)";

// 0.90.0: the vibrating Density surface made on the card (Vulkan; render/surface_card.h SurfaceMake), the processor's dens::blendVib and
// dens::densitySurface step by step: the density blended at the phase (f0 + a (f+ - f-) + b (f+ + f- - 2 f0), never below 0), ln rho on every stride-th
// grid point (step 0), each grid edge of the Kuhn split crossed or not (step 1: 8 slots a point, slot = the step to the edge's other end, x 1, y 2,
// z 4, as dens::marchTets keys), their offsets (step 2: one workgroup's prefix sum; the vertices numbered by edge), each crossed edge's vertex at the
// crossing, its normal from the gradient of ln rho (central differences, trilinear on the full grid) and its potential (step 3), each cube's triangles
// counted (step 4), their offsets (step 5) and the triangles (step 6, the processor's order: cube by cube, tetrahedron by tetrahedron, each turned so its
// normal points outward). ind: the draw's (3 nt, 1, 0, 0), then nv and nt (read by kSurfaceCS with uN.w 1). Single precision; the start-up check's
// limits are molecule/surface_check.h's. A gradient of zero leaves the normal (0, 0, 0) (the processor keeps the faces' normal there; never on the
// app's surfaces, where ln rho falls outward).
static const char* const kSurfaceMakeCS = R"(#version 430 core
layout(local_size_x = 256) in;
layout(std430, binding = 0) readonly buffer Src { float src[]; };
layout(std430, binding = 1) buffer Fld { float fld[]; };
layout(std430, binding = 2) buffer Cnt { uint cnt[]; };
layout(std430, binding = 3) buffer Mesh { vec4 mesh[]; };
layout(std430, binding = 4) buffer Tri { uint tri[]; };
layout(std430, binding = 5) buffer Ind { uint ind[]; };
uniform int uStep;
uniform ivec4 uG;
uniform ivec4 uF;
uniform vec4 uO;
uniform ivec4 uP;
uniform vec4 uPO;
uniform vec4 uB;
uniform ivec4 uCap;
uniform ivec4 uAtomN;
uniform vec4 uAtom[16];
shared uint part[256];
const int kTet[24] = int[24](0, 1, 3, 7, 0, 1, 5, 7, 0, 2, 3, 7, 0, 2, 6, 7, 0, 4, 5, 7, 0, 4, 6, 7);
// 0.122.0: spherical promolecule rho_pro(p; s) matching dens::blendVib (H analytic exp(-2 r)/pi; heavier Z radial tables after 3*(nf + np))
float promolAt(vec3 p) {
    float s = 0.0;
    for (int k = 0; k < uAtomN.x; k++) {
        vec4 a = uAtom[k];
        float r = length(p - a.xyz);
        if (a.w < -0.5) {
            s += exp(-2.0 * r) * 0.3183098861837907;
        } else if (r < 16.0) {
            int off = uAtomN.y + int(a.w + 0.5) * uAtomN.z;
            float q = sqrt(r) * (float(uAtomN.z - 1) / 4.0);
            int i = min(uAtomN.z - 2, int(q));
            s += mix(src[off + i], src[off + i + 1], q - float(i));
        }
    }
    return s;
}
// src: the density's three (still, + end, - end; uF.w values each; deformation densities when uAtomN.x > 0), then the potential's three (uP.w each), then atomic tables
float rhoAt(int i) {
    float f0 = src[i];
    float fp = src[uF.w + i];
    float fm = src[2 * uF.w + i];
    float v = f0 + uB.x * (fp - fm) + uB.y * (fp + fm - 2.0 * f0);
    if (uAtomN.x > 0) {
        int ix = i % uF.x;
        int t = i / uF.x;
        int iy = t % uF.y;
        int iz = t / uF.y;
        v += promolAt(uO.xyz + uO.w * vec3(float(ix), float(iy), float(iz)));
    }
    return max(0.0, v);
}
// 0.98.1: as dens::blendVib's potential: an end that is NaN (not computed) is not multiplied in (0 x NaN is NaN, which lost valid values even at s = 0)
float potAt(int i) {
    int o = 3 * uF.w;
    float f0 = src[o + i];
    float fp = src[o + uP.w + i];
    float fm = src[o + 2 * uP.w + i];
    if (isnan(f0) || uB.x == 0.0) return f0;
    bool hp = !isnan(fp), hm = !isnan(fm);
    float s = 2.0 * uB.x;
    if (hp && hm) return f0 + uB.x * (fp - fm) + uB.y * (fp + fm - 2.0 * f0);
    if (hp) return f0 + s * (fp - f0);
    if (hm) return f0 - s * (fm - f0);
    return f0;
}
// dens::Grid::sample: trilinear, 0 outside
float sampleRho(vec3 x) {
    vec3 f = (x - uO.xyz) / uO.w;
    if (!(f.x >= 0.0 && f.y >= 0.0 && f.z >= 0.0 && f.x <= float(uF.x - 1) && f.y <= float(uF.y - 1) && f.z <= float(uF.z - 1))) return 0.0;
    int i = min(uF.x - 2, int(f.x));
    int j = min(uF.y - 2, int(f.y));
    int k = min(uF.z - 2, int(f.z));
    vec3 t = f - vec3(float(i), float(j), float(k));
    float s = 0.0;
    for (int c = 0; c < 8; c++) {
        int a = c & 1;
        int b = (c >> 1) & 1;
        int e = c >> 2;
        int idx = ((k + e) * uF.y + (j + b)) * uF.x + (i + a);
        s += rhoAt(idx) * (a == 1 ? t.x : 1.0 - t.x) * (b == 1 ? t.y : 1.0 - t.y) * (e == 1 ? t.z : 1.0 - t.z);
    }
    return s;
}
float samplePot(vec3 x) {
    vec3 f = (x - uPO.xyz) / uPO.w;
    if (!(f.x >= 0.0 && f.y >= 0.0 && f.z >= 0.0 && f.x <= float(uP.x - 1) && f.y <= float(uP.y - 1) && f.z <= float(uP.z - 1))) return 0.0;
    int i = min(uP.x - 2, int(f.x));
    int j = min(uP.y - 2, int(f.y));
    int k = min(uP.z - 2, int(f.z));
    vec3 t = f - vec3(float(i), float(j), float(k));
    float s = 0.0;
    float wv = 0.0;
    float gap = 0.0;                                  // 0.106.2 (dens::Grid::sample): a NaN corner is left out, the others renormalised
    for (int c = 0; c < 8; c++) {
        int a = c & 1;
        int b = (c >> 1) & 1;
        int e = c >> 2;
        int idx = ((k + e) * uP.y + (j + b)) * uP.x + (i + a);
        float v = potAt(idx);
        float w = (a == 1 ? t.x : 1.0 - t.x) * (b == 1 ? t.y : 1.0 - t.y) * (e == 1 ? t.z : 1.0 - t.z);
        if (isnan(v)) { gap = v; continue; }
        s += v * w;
        wv += w;
    }
    if (!isnan(gap)) return s;
    return wv > 0.0 ? s / wv : gap;
}
float lnRho(vec3 x) { return log(max(1.0e-30, sampleRho(x))); }
ivec3 pointOf(int p) { return ivec3(p % uG.x, (p / uG.x) % uG.y, p / (uG.x * uG.y)); }
int indexOf(ivec3 c) { return (c.z * uG.y + c.y) * uG.x + c.x; }
ivec3 stepOf(int d) { return ivec3(d & 1, (d >> 1) & 1, d >> 2); }
// the crossing on edge key (bohr), as dens::marchTets' vertexOn: t along the edge, kept off its ends
vec3 edgePos(int key) {
    int p = key / 8;
    ivec3 lo = pointOf(p);
    ivec3 hi = lo + stepOf(key - 8 * p);
    float cl = fld[p];
    float ch = fld[indexOf(hi)];
    float t = clamp((uB.z - cl) / (ch - cl), 1.0e-4, 1.0 - 1.0e-4);
    float H = uO.w * float(uG.w);
    return uO.xyz + H * (vec3(lo) + t * vec3(hi - lo));
}
uint scanRange(uint s0, uint n) {
    uint t = gl_LocalInvocationID.x;
    uint per = (n + 255u) / 256u;
    uint b0 = min(n, t * per);
    uint b1 = min(n, b0 + per);
    uint sum = 0u;
    for (uint i = b0; i < b1; i++) sum += cnt[s0 + i];
    part[t] = sum;
    memoryBarrierShared();
    barrier();
    for (uint d = 1u; d < 256u; d <<= 1u) {
        uint v = t >= d ? part[t - d] : 0u;
        memoryBarrierShared();
        barrier();
        part[t] += v;
        memoryBarrierShared();
        barrier();
    }
    uint run = part[t] - sum;
    for (uint i = b0; i < b1; i++) { uint c = cnt[s0 + i]; cnt[s0 + i] = run; run += c; }
    if (t == 255u) cnt[s0 + n] = part[255];
    return part[255];
}
void main() {
    int NC = uG.x * uG.y * uG.z;
    int NE = 8 * NC;
    int nCube = (uG.x - 1) * (uG.y - 1) * (uG.z - 1);
    int cubeAt = NE + 1;
    if (uStep == 2) {
        uint nv = scanRange(0u, uint(NE));
        if (gl_LocalInvocationID.x == 0u) ind[4] = nv;
        return;
    }
    if (uStep == 5) {
        uint nt = scanRange(uint(cubeAt), uint(nCube));
        if (gl_LocalInvocationID.x == 0u) {
            bool fits = nt <= uint(uCap.y) && ind[4] <= uint(uCap.x);
            if (!fits) { ind[4] = 0u; nt = 0u; }
            ind[0] = 3u * nt; ind[1] = 1u; ind[2] = 0u; ind[3] = 0u;
            ind[5] = nt;
            // kSurfaceCS's workgroups, read by its indirect dispatches (vk_surface.cpp): from ind[8], three uints each: its vertices, the sort's 256- and
            // 512-blocks of the first power of two from 512 that holds the triangles (P), then for each pass of the room's sort (k = 1024, 2048 .. uCap.z)
            // its 256- and 512-blocks, or none where k > P (those passes leave the sorted part as it is)
            uint P = 512u;
            while (P < nt && P < uint(uCap.z)) P *= 2u;
            uint w[3] = uint[3]((ind[4] + 255u) / 256u, P / 256u, P / 512u);
            for (int e = 0; e < 3; e++) { ind[8 + 3 * e] = w[e]; ind[9 + 3 * e] = 1u; ind[10 + 3 * e] = 1u; }
            int L = 0;
            for (uint k = 1024u; k <= uint(uCap.z); k *= 2u) {
                ind[17 + 6 * L] = k <= P ? P / 256u : 0u; ind[18 + 6 * L] = 1u; ind[19 + 6 * L] = 1u;
                ind[20 + 6 * L] = k <= P ? P / 512u : 0u; ind[21 + 6 * L] = 1u; ind[22 + 6 * L] = 1u;
                L++;
            }
        }
        return;
    }
    int g = int(gl_GlobalInvocationID.x);
    if (uStep == 0) {
        if (g >= NC) return;
        ivec3 c = pointOf(g) * uG.w;
        fld[g] = log(max(rhoAt((c.z * uF.y + c.y) * uF.x + c.x), 1.0e-30));
        return;
    }
    if (uStep == 1) {
        if (g >= NE) return;
        int p = g / 8;
        int d = g - 8 * p;
        ivec3 hi = pointOf(p) + stepOf(d);
        bool on = d != 0 && hi.x < uG.x && hi.y < uG.y && hi.z < uG.z;
        cnt[g] = on && ((fld[p] > uB.z) != (fld[indexOf(hi)] > uB.z)) ? 1u : 0u;
        return;
    }
    if (uStep == 3) {
        if (g >= NE) return;
        uint v = cnt[g];
        if (cnt[g + 1] == v || v >= uint(uCap.x)) return;
        vec3 x = edgePos(g);
        float e = uO.w;
        vec3 gr = vec3(lnRho(x + vec3(e, 0.0, 0.0)) - lnRho(x - vec3(e, 0.0, 0.0)), lnRho(x + vec3(0.0, e, 0.0)) - lnRho(x - vec3(0.0, e, 0.0)),
                       lnRho(x + vec3(0.0, 0.0, e)) - lnRho(x - vec3(0.0, 0.0, e)));
        float gl = length(gr);
        vec3 n = gl > 0.0 ? -gr / gl : vec3(0.0);
        mesh[2u * v] = vec4(x * uB.w, samplePot(x));
        mesh[2u * v + 1u] = vec4(n, 0.0);
        return;
    }
    if (g >= nCube) return;
    int cx = uG.x - 1;
    int cy = uG.y - 1;
    ivec3 base = ivec3(g % cx, (g / cx) % cy, g / (cx * cy));
    int cidx[8];
    bool inside[8];
    for (int c = 0; c < 8; c++) { cidx[c] = indexOf(base + stepOf(c)); inside[c] = fld[cidx[c]] > uB.z; }
    if (uStep == 4) {
        uint n = 0u;
        for (int T = 0; T < 6; T++) {
            int ni = 0;
            for (int q = 0; q < 4; q++) ni += inside[kTet[4 * T + q]] ? 1 : 0;
            n += ni == 0 || ni == 4 ? 0u : ni == 2 ? 2u : 1u;
        }
        cnt[cubeAt + g] = n;
        return;
    }
    uint at = cnt[cubeAt + g];
    if (cnt[cubeAt + g + 1] == at) return;
    for (int T = 0; T < 6; T++) {
        int vin[4] = int[4](0, 0, 0, 0);
        int vou[4] = int[4](0, 0, 0, 0);
        int ni = 0;
        int no = 0;
        for (int q = 0; q < 4; q++) {
            int c = kTet[4 * T + q];
            if (inside[c]) { vin[ni] = c; ni++; } else { vou[no] = c; no++; }
        }
        if (ni == 0 || no == 0) continue;
        vec3 dir = vec3(0.0);
        for (int q = 0; q < no; q++) dir += vec3(stepOf(vou[q])) / float(no);
        for (int q = 0; q < ni; q++) dir -= vec3(stepOf(vin[q])) / float(ni);
        int m = ni == 2 ? 2 : 1;
        for (int h = 0; h < m; h++) {
            int ea0 = 0, eb0 = 0, ea1 = 0, eb1 = 0, ea2 = 0, eb2 = 0;   // the three edges (corner pairs), as marchTets emits them
            if (ni == 1) { ea0 = vin[0]; eb0 = vou[0]; ea1 = vin[0]; eb1 = vou[1]; ea2 = vin[0]; eb2 = vou[2]; }
            else if (ni == 3) { ea0 = vou[0]; eb0 = vin[0]; ea1 = vou[0]; eb1 = vin[1]; ea2 = vou[0]; eb2 = vin[2]; }
            else if (h == 0) { ea0 = vin[0]; eb0 = vou[0]; ea1 = vin[0]; eb1 = vou[1]; ea2 = vin[1]; eb2 = vou[1]; }
            else { ea0 = vin[0]; eb0 = vou[0]; ea1 = vin[1]; eb1 = vou[1]; ea2 = vin[1]; eb2 = vou[0]; }
            int lo0 = (ea0 & eb0) == ea0 ? ea0 : eb0;
            int lo1 = (ea1 & eb1) == ea1 ? ea1 : eb1;
            int lo2 = (ea2 & eb2) == ea2 ? ea2 : eb2;
            uint v0 = cnt[8 * cidx[lo0] + (ea0 ^ eb0)];
            uint v1 = cnt[8 * cidx[lo1] + (ea1 ^ eb1)];
            uint v2 = cnt[8 * cidx[lo2] + (ea2 ^ eb2)];
            vec3 A = mesh[2u * v0].xyz;
            vec3 B = mesh[2u * v1].xyz;
            vec3 C = mesh[2u * v2].xyz;
            if (dot(cross(B - A, C - A), dir) < 0.0) { uint s = v1; v1 = v2; v2 = s; }
            if (at < uint(uCap.y)) { tri[3u * at] = v0; tri[3u * at + 1u] = v1; tri[3u * at + 2u] = v2; }
            at++;
        }
    }
}
)";

}  // namespace render
