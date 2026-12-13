// 0.120.0: Alpha Centauri's limb darkening per channel (Claret 2000), the rings' phase laws (Deau et al. 2009, Hedman & Stark 2015), Earth's twilight and its
// albedo against Robinson 2025, the moons' opposition surge (Deau et al. 2009). Written before the code: on 0.119.0 orbit/alphacen_limb.h, orbit/ring_phase.h,
// render/planet_maps.h moonSurge and the shell's sunlight chord do not exist (the file does not build), and the old laws fail (b), (c), (d), (e) below:
//  (a) the code's numbers are the extracts' (every row used);
//  (b) each star's red / blue ratio rises from the centre to the limb (the grey Eddington law keeps it 1); each channel's disc mean is the same share of its colour;
//  (c) Saturn's A, B, C rings and Uranus's rings brighten towards phase 0 by their surge, the Cassini Division does not; Jupiter's dusty ring brightens towards
//      forward scattering; Neptune's rings do not change; the card's shader takes the same law;
//  (d) Earth's air light is positive at the terminator and continuous across mu0 = 0, ends where the Earth's shadow passes the shell's top, and the 24-step
//      rule is the fine integral; the fully lit Earth (clouds and air) has Robinson 2025's V-band geometric albedo;
//  (e) Europa, Rhea and Triton reach their measured geometric albedos (reached), with the surge at phase 0.
#include "orbit/alphacen_limb.h"
#include "orbit/ring_phase.h"

static double fullPhaseAlbedo(render::Map m, double k, bool lunar, bool earth, int nDir, int N);

namespace t0120 {
// the B, V, R columns (12-14) of an extract's ASU row "recno VT a<k> logg Teff [M/H] u v b y U B V R ..."
bool claretRow(const std::string& extract, const std::string& name, int k, double out[3]) {
    for (const auto& l : t085::block(extract, name)) {
        std::istringstream s(l);
        std::vector<std::string> f;
        std::string w;
        while (std::getline(s, w, '\t')) f.push_back(w);
        if (f.size() < 14) continue;
        if (f[2].find("a" + std::to_string(k)) == std::string::npos) continue;
        for (int b = 0; b < 3; b++) out[b] = std::stod(f[11 + std::size_t(b)]);
        return true;
    }
    return false;
}
// the numbers after the name on a Deau et al. 2009 Table 3 row: a0, a1, Ip, Ib, w, Is, ... (the linear-exponential fit is items 2, 3, 4)
std::vector<double> deauRow(const std::string& name) {
    std::vector<double> v;
    for (const auto& l : t085::block("planets/photometry/0902.0345_deau2009.extract.txt", name)) {
        std::istringstream s(l.substr(l.find(name) + name.size()));
        std::string w;
        while (s >> w) { try { v.push_back(std::stod(w)); } catch (...) { break; } }
    }
    return v;
}
double fineAir(int c, double mu0, double mu, double cs, int n) {   // the air's integral with n steps (the reference for the 24 steps)
    const double k = render::kEarthAirK, X = render::airMass(mu, k), xs = render::airShadowHeight(mu0, k);
    double s = 0;
    for (int i = 0; i < n; i++) {   // midpoint rule on tau exp(-tau m) = -dT/dm, the derivative by central differences
        const double x = xs + (1 - xs) * (i + 0.5) / n, m = render::airSunChord(x, mu0, k) + X * (1 - x);
        s += (1 - xs) / n * (render::airTransmit(c, m - 1e-4) - render::airTransmit(c, m + 1e-4)) / 2e-4;
    }
    return xs >= 1 ? 0.0 : 0.75 * (1 + cs * cs) / 4 * X * s;
}
}  // namespace t0120

static void testOrbit0120() {
    const auto say = [](bool ok, const std::string& w) { check(ok, w); std::printf("   %s\n", w.c_str()); };
    namespace ac = orbit::acen;
    namespace rg = orbit::rings;
    // ---- (a) the sources' numbers ----
    {
        int same = 0, rows = 0;
        const auto cmp = [&](const char* ex, const std::string& blk, const ac::ClaretRows& r) {
            for (int k = 1; k <= 4; k++) {
                double v[3];
                if (!t0120::claretRow(ex, blk, k, v)) continue;
                rows++;
                if (std::fabs(v[0] - r.a[k - 1][0]) < 1e-12 && std::fabs(v[1] - r.a[k - 1][1]) < 1e-12 && std::fabs(v[2] - r.a[k - 1][2]) < 1e-12) same++;
            }
        };
        for (const auto& r : ac::kClaretAtlas) {
            char b[64]; std::snprintf(b, sizeof b, "Teff %d log g %.2f", int(r.teff), r.logg);
            cmp("stars/claret2000_atlas_alphacen.extract.txt", b, r);
        }
        for (const auto& r : ac::kClaretPhoenix) {
            char b[64]; std::snprintf(b, sizeof b, "Teff %d log g %.2f", int(r.teff), r.logg);
            cmp("stars/claret2000_phoenix_proxima.extract.txt", b, r);
        }
        say(rows == 40 && same == 40, "0.120.0 (a): Claret 2000's a1..a4 in B, V, R of the 10 grid rows are the code's (" + std::to_string(rows) + " read, " + std::to_string(same) + " equal)");
        bool law = false;
        for (const auto& l : t085::block("stars/claret2000_law.extract.txt", "law (6)")) if (l.find("1 - a1*(1-&#181;**.5) - a2*(1-&#181;)") != std::string::npos) law = true;
        check(law, "0.120.0 (a): the law is the catalogue's note G1 law (6)");
        const struct { const char* name; const rg::SurgeFit* s; } dr[] = {{"C ring", &rg::kSurgeCRing}, {"B ring", &rg::kSurgeBRing}, {"A ring", &rg::kSurgeARing}, {"Rings", &rg::kSurgeUranus}};
        for (const auto& d : dr) {
            const auto v = t0120::deauRow(d.name);
            check(v.size() >= 5 && v[2] == d.s->ip && v[3] == d.s->ib && v[4] == d.s->wDeg, std::string("0.120.0 (a): Deau et al. 2009 Table 3, ") + d.name + ": Ip, Ib, w are the code's");
        }
        const struct { const char* name; render::Map m; } mr[] = {{"Io", render::Map::Io}, {"Europa", render::Map::Europa}, {"Ganymede", render::Map::Ganymede},
                                                               {"Callisto", render::Map::Callisto}, {"Rhea", render::Map::Rhea}, {"Triton", render::Map::Triton}};
        for (const auto& d : mr) {
            const auto v = t0120::deauRow(d.name);
            const render::MoonSurge* s = render::moonSurge(d.m);
            check(s && v.size() >= 5 && v[2] == s->ip && v[3] == s->ib && v[4] == s->wDeg, std::string("0.120.0 (a): Deau et al. 2009 Table 3, ") + d.name + ": the moon's surge is the code's");
        }
        // Hedman & Stark 2015 Table 7, the G ring's 3-component row (each value then its error on the next line): 0.995 0.643 0.665 0.176 0.035 0.181
        const auto t7 = t085::block("planets/rings_hedman_stark_2015.extract.txt", "Table 7");
        std::string all;
        for (std::string l : t7) { if (!l.empty() && l.back() == '\r') l.pop_back(); all += l + "\n"; }   // (0.120.0: Windows checks the extract out with CRLF)
        const bool g3 = all.find("G 0.71 0.84 0.995+0.005\n−0.015 0.643+0.076\n−0.306 0.665+0.085\n−0.185 0.176+0.266\n−0.106 0.035+0.225\n−0.035 0.181+0.291") != std::string::npos;
        check(g3 && rg::kGRingG[0] == 0.995 && rg::kGRingW[0] == 0.643 && rg::kGRingG[1] == 0.665 && rg::kGRingW[1] == 0.176 && rg::kGRingG[2] == 0.035 && rg::kGRingW[2] == 0.181,
              "0.120.0 (a): Hedman & Stark 2015 Table 7, the G ring's three Henyey-Greenstein components are the code's");
        bool rob = false;
        for (const auto& l : t085::block("planets/earth_robinson_2025.extract.txt", "bands")) if (l.find("0.226") != std::string::npos) rob = true;
        const render::MapAlbedo* ea = render::mapAlbedo(render::Map::Earth);
        check(rob && ea && ea->p == 0.226, "0.120.0 (a): Earth's geometric albedo is Robinson 2025's V band, 0.226");
    }
    // ---- (b) Alpha Centauri's limb darkening per channel ----
    {
        for (int s = 0; s < 3; s++) {
            const char* nm = s == 0 ? "A" : s == 1 ? "B" : "Proxima";
            bool rising = true;
            double prev = ac::starLimb(s, 0, 1.0) / ac::starLimb(s, 2, 1.0);
            for (double mu = 0.95; mu >= 0.049; mu -= 0.05) {
                const double r = ac::starLimb(s, 0, mu) / ac::starLimb(s, 2, mu);
                rising = rising && r > prev;
                prev = r;
            }
            const double edge = (ac::starLimb(s, 0, 0.1) / ac::starLimb(s, 2, 0.1)) / (ac::starLimb(s, 0, 1.0) / ac::starLimb(s, 2, 1.0));
            say(rising && edge > 1.1, std::string("0.120.0 (b): Alpha Centauri ") + nm + ": red / blue rises from the centre to the limb (" + std::to_string(edge) + " times the centre's at mu = 0.1; grey Eddington: 1)");
            double m[3] = {0, 0, 0};
            const int n = 20000;
            for (int i = 0; i < n; i++) { const double mu = (i + 0.5) / n; for (int c = 0; c < 3; c++) m[c] += 2 * mu * ac::starLimb(s, c, mu) / n; }
            check(std::fabs(m[0] - m[1]) < 1e-6 && std::fabs(m[1] - m[2]) < 1e-6, std::string("0.120.0 (b): ") + nm + ": every channel's disc mean is the same share of the star's colour (" + std::to_string(m[0]) + ", " + std::to_string(m[1]) + ", " + std::to_string(m[2]) + ")");
            const auto u = ac::starLdUniform();
            const ac::LdCoeffs a = ac::starLdCoeffs(s);
            for (int c = 0; c < 3; c++) {
                const double mu = 0.3, r = std::sqrt(mu);
                const double gpu = u[std::size_t(15 * s + 12 + c)] * (1 - u[std::size_t(15 * s + c)] * (1 - r) - u[std::size_t(15 * s + 3 + c)] * (1 - mu) - u[std::size_t(15 * s + 6 + c)] * (1 - mu * r) - u[std::size_t(15 * s + 9 + c)] * (1 - mu * mu));
                near(gpu, ac::starLimb(s, c, mu), 1.0, 1e-6, std::string("0.120.0 (b): ") + nm + ": the shader's uniform gives the CPU's light (channel " + std::to_string(c) + ")");
                (void)a;
            }
        }
        near(ac::starLogG(0), 4.300, 1.0, 0.001, "0.120.0 (b): A's log g from the card's mass and radius");
        const std::string fs = render::kFragmentShader;
        const std::size_t a = fs.find("if (mode == 3)"), b = fs.find("if (mode == 5)");
        const std::string m3 = a != std::string::npos && b != std::string::npos ? fs.substr(a, b - a) : "";
        check(m3.find("uStarLd") != std::string::npos && m3.find("0.4 + 0.6 * mu") == std::string::npos && m3.find("srgbDecode") != std::string::npos,
              "0.120.0 (b): the star disc shader takes Claret's law per channel (uStarLd), not the grey Eddington law");
    }
    // ---- (c) the rings' phase laws ----
    {
        const double deg = rg::kPi / 180;
        int bnd[4]; double alb[5];
        rg::saturnAlbedoRegions(bnd, alb);
        const struct { const char* name; int i0, n; double want; } reg[] = {{"C ring", 300, 40, 1 + 0.033 / 0.059}, {"B ring", bnd[0] + 200, 40, 1 + 0.142 / 0.502},
                                                                          {"Cassini Division", bnd[1] + 100, 40, 1.0}, {"A ring", bnd[2] + 300, 40, 1 + 0.182 / 0.409}};
        for (const auto& r : reg) {
            const double l0 = rg::saturnGroupMeans(r.i0, r.n, 0.4, 0.3, true, 0.0).shine, l10 = rg::saturnGroupMeans(r.i0, r.n, 0.4, 0.3, true, 10 * deg).shine;
            say(std::fabs(l0 / l10 - r.want) < 1e-9, std::string("0.120.0 (c): Saturn's ") + r.name + " at phase 0 is " + std::to_string(l0 / l10) + " times its light at 10 degrees (Deau et al. 2009: " + std::to_string(r.want) + ")");
            const double h = rg::saturnGroupMeans(r.i0, r.n, 0.4, 0.3, true, 2 * rg::kSurgeARing.wDeg * deg).shine;
            if (r.want > 1) check(h > l10 && h < l0, std::string("0.120.0 (c): ") + r.name + ": the surge falls between phase 0 and 10 degrees");
        }
        orbit::RingFrame f;
        f.mu0 = 0.3; f.sunlit = true;
        const auto bandOf = [&](const char* planet) {
            const rg::GiantRings g = rg::giantRings(planet);
            orbit::RingBand b; b.tauBand = true; b.tau = 0.3; b.albedo = 0.015; b.cover = 1; b.phaseLaw = g.phaseLaw;
            return b;
        };
        const orbit::RingBand ur = bandOf("Uranus"), ju = bandOf("Jupiter"), ne = bandOf("Neptune");
        near(orbit::ringBandValue(f, ur, 0.4, 0.0).light / orbit::ringBandValue(f, ur, 0.4, 10 * deg).light, 1 + 0.003 / 0.044, 1.0, 1e-6, "0.120.0 (c): Uranus's rings: the surge of Deau et al.'s Uranian rings at phase 0");
        near(orbit::ringBandValue(f, ne, 0.4, 0.0).light, orbit::ringBandValue(f, ne, 0.4, 150 * deg).light, 1.0, 1e-12, "0.120.0 (c): Neptune's rings: no phase law saved, the same light at every phase");
        bool up = true;
        double prev = 0;
        for (double a = 30; a <= 179; a += 1) { const double v = orbit::ringBandValue(f, ju, 0.4, a * deg).light; up = up && v > prev; prev = v; }
        const double fwd = orbit::ringBandValue(f, ju, 0.4, 175 * deg).light / orbit::ringBandValue(f, ju, 0.4, 5 * deg).light;
        double want = 0;   // Hedman & Stark 2015 Eq. (3), Table 7 written out here: sum_i w_i (1 - g_i^2) / (1 + g_i^2 - 2 g_i cos theta)^1.5 at theta 5 and 175 degrees
        {
            const double gg[3] = {0.995, 0.665, 0.035}, ww[3] = {0.643, 0.176, 0.181};
            double p5 = 0, p175 = 0;
            for (int i = 0; i < 3; i++) {
                p5 += ww[i] * (1 - gg[i] * gg[i]) / std::pow(1 + gg[i] * gg[i] - 2 * gg[i] * std::cos(5 * deg), 1.5);
                p175 += ww[i] * (1 - gg[i] * gg[i]) / std::pow(1 + gg[i] * gg[i] - 2 * gg[i] * std::cos(175 * deg), 1.5);
            }
            want = p5 / p175;
        }
        say(up && std::fabs(fwd / want - 1) < 1e-6,   // (the band's light is single precision)
            "0.120.0 (c): Jupiter's dusty ring brightens towards forward scattering: " + std::to_string(fwd) + " times brighter at phase 175 than at 5 degrees (Hedman & Stark 2015's G ring: " + std::to_string(want) + ")");
        near(rg::dustyRingFactor(0.0), 1.0, 1.0, 1e-12, "0.120.0 (c): the dusty ring's factor is 1 at phase 0 (the fact sheet's albedo)");
        near(rg::henyeyGreenstein(0.5, 1.0) * 4 * rg::kPi, (1 - 0.25) / std::pow(0.5, 3), 1.0, 1e-12, "0.120.0 (c): Henyey-Greenstein at theta = 0: (1 - g^2) / (1 - g)^3 / (4 pi)");
        {   // its normalisation: int p dOmega = 1 (the definition, Eq. 1)
            double s = 0; const int n = 200000;
            for (int i = 0; i < n; i++) { const double c = -1 + (i + 0.5) * 2.0 / n; s += 2 * rg::kPi * rg::henyeyGreenstein(0.665, c) * 2.0 / n; }
            near(s, 1.0, 1.0, 1e-6, "0.120.0 (c): a Henyey-Greenstein function integrates to 1 over the sphere");
        }
        // the phase angle: the flat map's camera is towards you
        orbit::RingFrame g;
        const double q[3] = {0.5, 0.2, 0.0};
        g.sun[0] = 0; g.sun[1] = 0; g.sun[2] = 1;
        near(orbit::ringPhaseAngle(g, q), 0.0, 1.0, 1e-12, "0.120.0 (c): the Sun behind the flat map's camera: phase 0");
        g.sun[0] = 1; g.sun[2] = 0;
        near(orbit::ringPhaseAngle(g, q), rg::kPi / 2, 1.0, 1e-12, "0.120.0 (c): the Sun across the picture: phase 90 degrees");
        const std::string rp = render::kRingsPart;
        check(rp.find("uSurgeA") != std::string::npos && rp.find("albV = uAlbVal * (vec4(1.0) + uSurgeA * exp(-ph * uSurgeK))") != std::string::npos && rp.find("atan(length(uSun - vw), length(uSun + vw))") != std::string::npos,
              "0.120.0 (c): the card's rings take the same surge and phase angle (kRingsPart)");
    }
    // ---- (d) Earth: twilight, the step rule, the full disc against Robinson 2025 ----
    {
        bool pos = true, cont = true;
        double worstStep = 0;
        // on the luminance Y (linear sRGB weights 0.2126, 0.7152, 0.0722): the blue channel alone reaches 0 by 0.03 past the terminator, where its CIE weights'
        // negative part cancels the rest (airTransmit's clamp, 0.101.5)
        const auto airY = [](double mu0, double mu) { return 0.2126 * render::earthAirLight(0, 0.0, mu0, mu, 0.0) + 0.7152 * render::earthAirLight(1, 0.0, mu0, mu, 0.0) + 0.0722 * render::earthAirLight(2, 0.0, mu0, mu, 0.0); };
        for (double mu : {1.0, 0.5, 0.1}) {
            double prev = -1;
            for (double mu0 = 0.01; mu0 >= -0.045; mu0 -= 1e-4) {
                const double v = airY(mu0, mu);
                pos = pos && v > 0;
                if (prev > 0) worstStep = std::max(worstStep, std::fabs(v - prev) / prev);
                prev = v;
            }
            const double lo = airY(-1e-7, mu), hi = airY(1e-7, mu);
            cont = cont && std::fabs(hi - lo) <= 1e-4 * hi;
        }
        say(pos, "0.120.0 (d): Earth's air is lit from 0.01 to -0.045 in mu0 (past the terminator: twilight; 0.119.0 gave 0 at mu0 <= 0)");
        say(cont && worstStep < 0.05, "0.120.0 (d): Earth's air light is continuous across mu0 = 0 (largest change over a step of 1e-4: " + std::to_string(100 * worstStep) + " %)");
        const double end = -std::sqrt(1 - std::pow(render::kEarthAirK / (render::kEarthAirK + 1), 2));   // the shadow's height reaches the shell's top: sin z = k / (k + 1)
        check(render::earthAirLight(1, 0.0, end - 1e-4, 0.5, 0.0) == 0 && render::earthAirLight(1, 0.0, end + 1e-4, 0.5, 0.0) > 0,
              "0.120.0 (d): the twilight ends where the Earth's shadow reaches the shell's top (" + std::to_string(std::acos(-end) * 180 / 3.14159265358979323846 - 90) + " degrees past the terminator)");
        double worst = 0;
        for (int c = 0; c < 3; c++)
            for (double mu0 : {0.9, 0.3, 0.02, 0.0, -0.01, -0.03})
                for (double mu : {1.0, 0.3, 0.02}) {
                    const double eight = render::earthAirLight(c, 0.0, mu0, mu, 0.3), fine = t0120::fineAir(c, mu0, mu, 0.3, 4000);
                    worst = std::max(worst, std::fabs(eight - fine) / fine);
                }
        say(worst < 0.01, "0.120.0 (d): the 24-step rule against a 4,000-step integral: worst " + std::to_string(100 * worst) + " %");
        double tw = 0;
        double tab[3 * render::kAirTableN];
        for (int i = 0; i < render::kAirTableN; i++) for (int c = 0; c < 3; c++) tab[3 * i + c] = render::airTransmit(c, render::airTableM(i));
        for (double m = 0; m < 3 * render::airMass(0, render::kEarthAirK); m += 0.01) for (int c = 0; c < 3; c++) tw = std::max(tw, std::fabs(render::airTableLookup(tab, c, m) - render::airTransmit(c, m)));
        say(tw < 1e-3, "0.120.0 (d): the shader's air table from m = 0 to 3 horizon air masses: within " + std::to_string(tw) + " of the exact sum");
        const double gpuLike = render::earthAirLightT([&](int ch, double m) { return render::airTableLookup(tab, ch, m); }, 2, 0.1, -0.02, 0.4, 0.2);
        const double exact = render::earthAirLight(2, 0.1, -0.02, 0.4, 0.2);
        near(gpuLike, exact, 1.0, 0.02 * exact, "0.120.0 (d): the twilight through the shader's table is the exact one's within 2 %");
        const render::MapAlbedo* ea = render::mapAlbedo(render::Map::Earth);
        const double full = fullPhaseAlbedo(render::Map::Earth, ea ? ea->factor : 1.0, false, true, 64, 48);
        say(ea && std::fabs(full - 0.226) < 0.005 && ea->reached, "0.120.0 (d): Earth fully lit with its clouds and air: " + std::to_string(full) + " (Robinson 2025, V band: 0.226 +0.004 -0.004)");
    }
    // ---- (e) the icy moons reach their measured geometric albedos ----
    {
        for (render::Map m : {render::Map::Europa, render::Map::Rhea, render::Map::Triton}) {
            const render::MapAlbedo* a = render::mapAlbedo(m);
            const double got = a ? fullPhaseAlbedo(m, a->factor, false, false, 160, 96) : -1;
            say(a && a->reached && std::fabs(got - a->p) < 0.01 * a->p,
                std::string("0.120.0 (e): ") + render::mapInfo(m).file + " reaches its measured geometric albedo " + (a ? std::to_string(a->p) : "?") + " (drawn " + std::to_string(got) + ", with Deau et al.'s surge at phase 0)");
        }
        const std::string fs = render::kPlanetFS;
        check(fs.find("uniform vec2 uSurge;") != std::string::npos && fs.find("lit *= 1.0 + uSurge.x * exp(-2.0 * atan(length(L - vh), length(L + vh)) * uSurge.y)") != std::string::npos,
              "0.120.0 (e): the planet shader multiplies a moon's light by its surge at the pixel's phase angle");
    }
}
