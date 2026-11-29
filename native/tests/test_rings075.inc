// 0.75.1: Saturn's rings, each part at its own viewing slant, WRITTEN BEFORE the code. The references are written here, not taken from the app:
//  1) the geometry by hand: a camera at one height h over the ring plane sees a ring point at distance D along the plane (from the camera's foot) at
//     mu = h / sqrt(h^2 + D^2); and in the camera's own vectors mu = |n . (P - C)| / |P - C| (n the plane's normal, C the camera, P the point), with the points
//     put in space from the screen the way a pinhole does (depth away from the camera), not through the app's ring formulas;
//  2) a pixel's ring point and slant: the pixel's ray from the camera meets the ring plane where the vectors say;
//  3) a band's opacity at a pixel is the area mean of 1 - exp(-tau / mu) over the measurements of the saved Cassini profile (the data the app reads) at THAT
//     pixel's mu, and its light the mean of albedo x the single-scattering formulas (0.98.0; 0.75.1: albedo / 0.5 x) (Chandrasekhar 1960) written out here; limit: the area weights of the
//     profile's 10 km steps (9.96 to 10.04 km) against the equal weights the card uses, at most 0.4 % of a term's range: 0.004 (blocked, range 1) and 0.012 (light);
//  4) the far-camera limit: from 400 radii away (mu nearly the same everywhere) each pixel's colour is 0.75.0's (one mu for the whole system) within 8 levels
//     in at least 99 % of the ring pixels (the card check's limit).
// 0.75.0 used one slant for every point (|pz|, the line to the middle): the first test shows how far that is from the formula close up.
#include "orbit/ring_bands.h"

namespace rings075 {
struct Cam { RingFrame f; double S[3]; double nd[3]; double F; };   // the frame, the middle in camera space (right, up, depth), the normal in the same, the focal length

// a ring system seen by a pinhole at the origin looking along +depth: the middle at S (radii; R = 1), the pole's screen-frame components (px, py, pz: right, up, towards the viewer)
Cam makeCam(double Sx, double Sy, double Sz, double px, double py, double pz, double F) {
    Cam c;
    const double ppx = 640, ppy = 400, n = std::sqrt(px * px + py * py + pz * pz);
    px /= n; py /= n; pz /= n;
    const double x = ppx + F * Sx / Sz, y = ppy - F * Sy / Sz, r = F * 1.0 / Sz;       // the middle on the screen, a radius on the screen
    c.f = ringFrame(x, y, r, px, py, pz, nullptr, 1.0, 0.5, 0.45, 0.74);
    c.f.ppx = ppx; c.f.ppy = ppy; c.f.zr = 1.0 / Sz; c.f.wn = 0.01 / Sz;
    c.S[0] = Sx; c.S[1] = Sy; c.S[2] = Sz;
    c.nd[0] = px; c.nd[1] = py; c.nd[2] = -pz;                                         // (the depth runs away from the camera: the screen frame's z is towards it)
    c.F = F;
    return c;
}
// the point of the ring plane a ring-plane vector q (screen frame) names, in camera space: the middle plus (qx, qy, -qz)
void spacePoint(const Cam& c, const double q[3], double P[3]) { P[0] = c.S[0] + q[0]; P[1] = c.S[1] + q[1]; P[2] = c.S[2] - q[2]; }
double muByVectors(const Cam& c, const double q[3]) {
    double P[3]; spacePoint(c, q, P);
    const double nP = c.nd[0] * P[0] + c.nd[1] * P[1] + c.nd[2] * P[2], L = std::sqrt(P[0] * P[0] + P[1] * P[1] + P[2] * P[2]);
    return std::max(std::fabs(nP) / L, kRingMuMin);
}
}  // namespace rings075

static void testRings075() {
    using namespace rings075;
    namespace rg = orbit::rings;
    // ---- 1) the geometry by hand ----
    {   // looking straight down on the plane from a height h = 4 radii: the pole points at the camera, the middle on the axis; a point D radii away along the plane: h / sqrt(h^2 + D^2)
        const Cam c = makeCam(0, 0, 4, 0, 0, 1, 900);
        for (double D : {0.3, 1.0, 2.2}) {
            for (double ang : {0.0, 1.1, 3.0}) {
                const double q[3] = {D * std::cos(ang), D * std::sin(ang), 0};
                near(ringMu(c.f, q), 4 / std::sqrt(16 + D * D), 1, 1e-9, "rings: straight down from 4 radii, a point " + std::to_string(D) + " away: mu = h / sqrt(h^2 + D^2)");
            }
        }
    }
    // a general view: the middle off the axis, the pole tilted, a near point and a far point; the reference is the vectors from the camera to the point
    const double ppoles[3][3] = {{0.12, 0.99, 0.07}, {-0.3, 0.6, -0.5}, {0.5, -0.2, 0.8}};
    for (const auto& pp : ppoles) {
        const Cam c = makeCam(0.9, -0.3, 4.2, pp[0], pp[1], pp[2], 900);
        double mus[2] = {0, 0};
        for (int k = 0; k < 2; k++) {
            const double A = k ? -2.0 : 0.25, B = k ? 1.5 : -0.2;
            double q[3];
            for (int i = 0; i < 3; i++) q[i] = A * c.f.e1[i] + B * c.f.e2[i];
            mus[k] = ringMu(c.f, q);
            near(mus[k], muByVectors(c, q), 1, 1e-9, std::string("rings: the app's mu at a ") + (k ? "far" : "near") + " ring point, against |n . (P - C)| / |P - C| from the camera's vectors");
            // the camera's height over the plane is one number: mu = h / sqrt(h^2 + D^2) with D along the plane from the camera's foot
            const double h = std::fabs(c.nd[0] * c.S[0] + c.nd[1] * c.S[1] + c.nd[2] * c.S[2]);
            double P[3]; spacePoint(c, q, P);
            const double D2 = P[0] * P[0] + P[1] * P[1] + P[2] * P[2] - h * h;
            near(mus[k], std::max(h / std::sqrt(h * h + D2), kRingMuMin), 1, 1e-9, "rings: ... and h / sqrt(h^2 + D^2)");
        }
        // 0.75.0 gave every point |pz| (the slant along the line to the middle); the parts differ a lot (printed for the report)
        std::printf("   rings, pole (%.2f, %.2f, %.2f): near point mu %.4f, far point mu %.4f; 0.75.0 used |pz| = %.4f for both\n", pp[0], pp[1], pp[2], mus[0], mus[1], c.f.pole[2] < 0 ? -c.f.pole[2] : c.f.pole[2]);
        check(std::max(mus[0], mus[1]) > 1.2 * std::min(mus[0], mus[1]), "rings: near and far parts are at slants over 20 % apart close up (0.75.0 had one for both)");
    }
    // ---- 2) a pixel's ring point: the inverse of the screen projection, and the ray's meeting with the plane ----
    {
        const Cam c = makeCam(0.5, 0.2, 3.0, 0.2, 0.9, 0.35, 900);
        for (double sx : {120.0, 400.0, 700.0, 1100.0}) for (double sy : {90.0, 300.0, 520.0, 760.0}) {
            double q[3];
            if (!ringPointAtPixel(c.f, sx, sy, q)) continue;
            double P[3]; spacePoint(c, q, P);
            // the pixel's ray through the pinhole: depth d, (x, y) = (pp + F (X / d, -Y / d)); the point is on it
            near(640 + c.F * P[0] / P[2], sx, 1000, 1e-9, "rings: the pixel's ring point is on the pixel's ray (x)");
            near(400 - c.F * P[1] / P[2], sy, 1000, 1e-9, "rings: the pixel's ring point is on the pixel's ray (y)");
            const double nq = c.f.pole[0] * q[0] + c.f.pole[1] * q[1] + c.f.pole[2] * q[2];
            near(nq, 0, 1, 1e-9, "rings: the pixel's ring point is in the ring plane");
        }
    }
    // ---- 3) a band's opacity and light at a pixel: the area mean at that pixel's own mu ----
    {
        const auto albedo = [&](double km) { return rg::saturnAlbedoAt(km); };
        const auto edgeLo = [&](int i) { return i > 0 ? 0.5 * (rg::saturnProfileKm(i - 1) + rg::saturnProfileKm(i)) : rg::saturnProfileKm(0) - 0.5 * (rg::saturnProfileKm(1) - rg::saturnProfileKm(0)); };
        const auto edgeHi = [&](int i) { const int n = rg::saturnProfileCount(); return i + 1 < n ? edgeLo(i + 1) : rg::saturnProfileKm(i) + 0.5 * (rg::saturnProfileKm(i) - rg::saturnProfileKm(i - 1)); };
        const std::vector<RingBand>& bands = saturnDrawnBands(rg::kSaturnEqRadiusKm, 400.0);   // (a planet of 400 points: bands of 150 km, 15 measurements)
        check(bands.size() > 400 && bands.size() <= 768, "rings: the drawn bands fit the card's 768 (" + std::to_string(bands.size()) + ")");
        long compared = 0;
        double worstB = 0, worstS = 0;
        const double poles[2][3] = {{0.12, 0.99, 0.07}, {0.5, -0.2, 0.8}};
        for (int vi = 0; vi < 2; vi++) {
            Cam c = makeCam(0.9, -0.3, 4.2, poles[vi][0], poles[vi][1], poles[vi][2], 900);
            for (int sun = 0; sun < 2; sun++) {
                const double mu0 = sun ? 0.35 : 0.08, sunElev = sun ? 0.35 : -0.08;   // the Sun above, then below the plane (the pole's side)
                c.f.mu0 = mu0; c.f.sunlit = ringCameraOnPoleSide(c.f) == (sunElev >= 0);
                for (double sx = 20; sx < 1260; sx += 17) for (double sy = 10; sy < 790; sy += 13) {
                    double q[3];
                    if (!ringPointAtPixel(c.f, sx, sy, q)) continue;
                    const double rad = std::hypot(q[0], q[1], q[2]), km = rad * rg::kSaturnEqRadiusKm;
                    const RingBand* band = nullptr;
                    for (const RingBand& b : bands) if (rad >= b.a0 && rad < b.a1) { band = &b; break; }
                    if (!band) continue;
                    // the mean over the band's measurements at this pixel's mu, by the formulas as the textbook has them, weighted by each measurement's own width
                    const double mu = muByVectors(c, q);
                    double sb = 0, ss = 0, ws = 0;
                    for (int j = band->i0; j < band->i0 + band->n; j++) {
                        const double tau = rg::saturnProfileTau(j), w = edgeHi(j) - edgeLo(j);
                        sb += w * (1 - std::exp(-tau / mu));
                        const double sh = c.f.sunlit ? mu0 / (mu0 + mu) * (1 - std::exp(-tau * (1 / mu + 1 / mu0))) / 0.5
                                                     : (std::fabs(mu0 - mu) < 1e-9 ? tau / mu * std::exp(-tau / mu) / 0.5 : mu0 / (mu0 - mu) * (std::exp(-tau / mu0) - std::exp(-tau / mu)) / 0.5);
                        ss += w * albedo(rg::saturnProfileKm(j)) * sh;   // 0.98.0: albedo x shine (an opaque ring lit and seen face-on sends back its albedo); 0.75.1 had albedo / 0.5
                        ws += w;
                    }
                    sb /= ws; ss /= ws;
                    const RingValue v = ringBandValue(c.f, *band, ringMu(c.f, q));
                    const double aWant = sb * band->cover, sWant = ss * band->cover, aGot = v.alpha, sGot = v.light;
                    // 0.98.0: the light itself, never capped (0.75.1 capped light / opacity at 1 and compared only where it was not)
                    worstB = std::max(worstB, std::fabs(aGot - aWant));
                    worstS = std::max(worstS, std::fabs(sGot - sWant));
                    compared++;
                    (void)km;
                }
            }
        }
        std::printf("   rings: %ld pixels compared; the largest difference from the area mean: opacity %.5f, light %.5f\n", compared, worstB, worstS);
        check(compared > 500, "rings: enough pixels fell on the bands (" + std::to_string(compared) + ")");
        check(worstB <= 0.004, "rings: a band's opacity at a pixel is the area mean of 1 - exp(-tau / mu) at that pixel's mu (limit 0.004, got " + std::to_string(worstB) + ")");
        check(worstS <= 0.012, "rings: a band's light at a pixel is the mean of albedo x shine at that pixel's mu (limit 0.012, got " + std::to_string(worstS) + ")");
    }
    // ---- 4) the far-camera limit: from 400 radii, 0.75.0's one slant gives the same colours within the card check's limit ----
    {
        const double Zc = 400;
        const double mu0 = 0.4, sunElev = 0.4;
        Cam c = makeCam(0, 0, Zc, 0.25, 0.85, 0.46, 400.0 * 260);                  // (the middle on the axis: the slant along the line to it is |pz|)
        const double mu1 = std::max(std::fabs(c.f.pole[2]), kRingMuMin);
        // a focal length 400 times larger puts the rings across the picture (a telephoto lens: the slant geometry is the same)
        c.f.mu0 = mu0; c.f.sunlit = ringCameraOnPoleSide(c.f) == (sunElev >= 0);
        const std::vector<RingBand>& bands = saturnDrawnBands(rg::kSaturnEqRadiusKm, c.f.r);
        const std::vector<RingBand>& flat = saturnDrawnBandsFlat(rg::kSaturnEqRadiusKm, c.f.r, mu1, mu0, c.f.sunlit);
        long ring = 0, over = 0;
        int worst = 0;
        for (double sx = 0; sx < 1280; sx += 4) for (double sy = 0; sy < 800; sy += 4) {
            double q[3];
            if (!ringPointAtPixel(c.f, sx, sy, q)) continue;
            const double rad = std::hypot(q[0], q[1], q[2]);
            const RingBand* nb = nullptr; const RingBand* ob = nullptr;
            for (const RingBand& b : bands) if (rad >= b.a0 && rad < b.a1) { nb = &b; break; }
            for (const RingBand& b : flat) if (rad >= b.a0 && rad < b.a1) { ob = &b; break; }
            if (!nb && !ob) continue;
            const RingValue nv = nb ? ringBandValue(c.f, *nb, ringMu(c.f, q)) : RingValue{0, 0, true};
            const double ol = ob ? ob->light : 0;
            // 0.98.0: over black the drawn value is the encoded light (the tint, its luminance 1, times the light), in linear light
            const auto level = [](double light, int ch) { return int(std::lround(render::srgbEncode(ringTintLinear(ch) * light) * 255)); };
            int d = 0; bool any = false;
            for (int ch = 0; ch < 3; ch++) { const int a = level(nv.light, ch), b = level(ol, ch); d = std::max(d, std::abs(a - b)); any = any || a || b; }
            if (!any) continue;
            ring++; over += d > 8; worst = std::max(worst, d);
        }
        std::printf("   rings, far camera (400 radii): %ld ring pixels, %ld over 8 levels from 0.75.0's one slant, the largest %d\n", ring, over, worst);
        check(ring > 5000 && over * 100 <= ring, "rings: from 400 radii away the picture is 0.75.0's within the card check's limit (at most 1 % over 8 levels)");
    }
    // ---- 5) 0.98.0 (28 Nov review), WRITTEN BEFORE the code: the rings' light in linear light ----
    // A ring layer sends its own light E and lets through (1 - alpha) of what is behind it (radiative transfer through a slab: the background's light is
    // dimmed by exp(-tau / mu), the layer adds what it scatters), so the picture's LINEAR value is I_out = E + (1 - alpha) I_bg, and only then encoded.
    // 0.97's pipeline mixed the sRGB-encoded values instead (the window's 8-bit picture, blend src alpha): a thin ring over a dark background lost light.
    {
        const auto dec = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
        // the tint carries the hue only: its luminance (ITU-R BT.709 weights, the sRGB primaries) is 1, so the light alone sets the brightness
        const double Y = 0.2126 * ringTintLinear(0) + 0.7152 * ringTintLinear(1) + 0.0722 * ringTintLinear(2);
        near(Y, 1.0, 1.0, 1e-12, "rings: the tint's luminance is 1 (the light sets the brightness)");
        for (int c = 0; c < 3; c++) near(ringTintLinear(c) / ringTintLinear(1), dec(kRingTint[c]) / dec(kRingTint[1]), 1.0, 1e-12, "rings: the tint's hue is the drawn tint's, in linear light");
        // an opaque ring lit and seen face-on sends back its albedo (the light's unit: a white Lambert surface lit straight on, the planets' unit, render/shading.h)
        RingFrame f = ringFrame(640, 400, 200, 0, 0, 1, nullptr, 1.0, 0, 0, 1);
        f.mu0 = 1; f.sunlit = true;
        RingBand opaque; opaque.a0 = 1.5; opaque.a1 = 2.0; opaque.tauBand = true; opaque.tau = 60; opaque.albedo = 0.5; opaque.cover = 1;
        near(ringBandValue(f, opaque, 1.0).light, 0.5, 1.0, 1e-9, "rings: an opaque ring of albedo 0.5, lit and seen face-on, sends back 0.5 (not 1: 0.97 scaled the albedo by 1 / 0.5 again)");
        near(ringBandValue(f, opaque, 1.0).alpha, 1.0, 1.0, 1e-9, "rings: an opaque ring blocks everything behind it");
        // a thin ring (the C ring's tau 0.08, albedo 0.21, seen at mu 0.4, lit at mu0 0.3): its light uncapped, mu0 / (mu0 + mu) (1 - exp(-tau (1/mu + 1/mu0))) / 0.5 x albedo
        RingBand thin = opaque; thin.tau = 0.08; thin.albedo = 0.21;
        f.mu0 = 0.3;
        const RingValue tv = ringBandValue(f, thin, 0.4);
        const double want = 0.21 * 0.3 / 0.7 * (1 - std::exp(-0.08 * (1 / 0.4 + 1 / 0.3))) / 0.5;
        near(tv.light, want, 1.0, 1e-6, "rings: a thin ring's light is the single-scattering formula times its albedo, uncapped");
        near(tv.alpha, 1 - std::exp(-0.08 / 0.4), 1.0, 1e-6, "rings: a thin ring blocks 1 - exp(-tau / mu)");
        // over a known background (sRGB 0.35, 0.45, 0.60) the picture is encode(E + (1 - alpha) decode(bg)) in every channel
        const double bg[3] = {0.35, 0.45, 0.60};
        const RingLight L = ringLightOf(tv.alpha, tv.light, true, 1.0);
        double out[3] = {dec(bg[0]), dec(bg[1]), dec(bg[2])};
        ringOver(out, L);
        double lumOut = 0, lumBg = 0;
        for (int c = 0; c < 3; c++) {
            const double I = ringTintLinear(c) * want + (1 - tv.alpha) * dec(bg[c]);
            near(out[c], I, 1.0, 1e-6, "rings over a background: I_out = I_ring + (1 - alpha) I_bg in linear light (channel " + std::to_string(c) + ")");
            const double w = c == 0 ? 0.2126 : c == 1 ? 0.7152 : 0.0722;
            lumOut += w * out[c]; lumBg += w * dec(bg[c]);
        }
        near(lumOut - (1 - tv.alpha) * lumBg, want, 1.0, 1e-6, "rings: the luminance the ring adds is its light (nothing lost to sRGB blending)");
        {   // 0.97's way (the encoded colour blended by alpha in encoded values) loses light here: the test above tells them apart
            double old = 0;
            for (int c = 0; c < 3; c++) {
                const double k = std::min(1.0, want / tv.alpha), col = render::srgbEncode(dec(kRingTint[c]) * k);
                const double w = c == 0 ? 0.2126 : c == 1 ? 0.7152 : 0.0722;
                old += w * dec(col * tv.alpha + bg[c] * (1 - tv.alpha));
            }
            check(std::fabs(old - lumOut) > 0.005, "rings: blending encoded values gives a different light (" + std::to_string(old) + " against " + std::to_string(lumOut) + ")");
        }
        // the shadowed part: no light of its own, still blocks
        const RingLight Ls = ringLightOf(tv.alpha, tv.light, false, 1.0);
        double sh[3] = {dec(bg[0]), dec(bg[1]), dec(bg[2])};
        ringOver(sh, Ls);
        for (int c = 0; c < 3; c++) near(sh[c], (1 - double(tv.alpha)) * dec(bg[c]), 1.0, 1e-9, "rings: in the planet's shadow a ring only dims what is behind it");
        // the 4 samples of a pixel (the card's own anti-aliasing, kRingsMainFSPart): their mean light and mean opacity, so the pixel is the mean of the 4
        // samples' pictures in linear light (the multisampled picture's average)
        const RingLight s4[4] = {ringLightOf(0.9, 0.45, true, 1.0), ringLightOf(0.05, 0.03, true, 1.0), ringLightOf(0, 0, true, 1.0), ringLightOf(0.6, 0.2, false, 1.0)};
        const RingLight m = ringAverage4(s4);
        double px[3] = {dec(bg[0]), dec(bg[1]), dec(bg[2])};
        ringOver(px, m);
        for (int c = 0; c < 3; c++) {
            double mean = 0;
            for (const RingLight& q : s4) { double o[3] = {dec(bg[0]), dec(bg[1]), dec(bg[2])}; ringOver(o, q); mean += o[c] / 4; }
            near(px[c], mean, 1.0, 1e-12, "rings: the 4 samples' average is the mean of their linear pictures (channel " + std::to_string(c) + ")");
        }
    }
}
