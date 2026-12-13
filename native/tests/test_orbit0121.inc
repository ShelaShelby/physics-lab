// 0.121.0: Real's dynamics (the full EIH 1PN equations, the Sun's J2, Ceres, Pallas, Vesta and Hygiea pulling), the Trojans' libration, the belts' colours from
// published reflectance, and the comets' dust (ejection speed, sublimation law, Poynting-Robertson drag). Written before the code: on 0.120.0 the names
// orbit::kSunJ2, kRealGMAsteroid, sunPoleEcliptic, nbodyStepAccurateN's sunJ2, orbit/belt_colour.h, trojanLibrationRate and tail::grainPropagate do not exist (the
// file does not build), and the old physics fails (a), (b), (d), (e), (g) below:
//  (a) the constants are the saved files' (gm_de440.tpc, header.441, pck00011, Horizons' 2026 rows);
//  (b) an equal-mass binary under the EIH equations advances its periastron by Will 2014 Eqs. (106) (the Sun-only 1PN field of 0.120.0 gives about half);
//  (c) an orbit about the oblate Sun regresses its node at the textbook J2 rate; with J2 and the asteroids the energy (with the J2 potential), the momentum and the
//      angular momentum about the Sun's pole are kept;
//  (d) every Trojan stays on its side of Jupiter, inside its libration room, at Horizons' Jupiter 1926-2100 (0.120.0's own-period ellipses drift out);
//  (e) the belts' reflectance is the extracts' and SBDB's numbers;
//  (f) the dust's production follows g(r) / g(q) with no step at 4 AU;
//  (g) the grains of a release leave with the ejection speed (spread across the zero-speed synchrone), and the drag takes energy and angular momentum at its rate.
#include "orbit/belt_colour.h"
#include "orbit/comet_tail.h"

namespace t0121 {
const std::string kData = PL_DATA_DIR;
std::string slurp(const std::string& rel) { std::ifstream f(kData + "/" + rel, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
std::vector<std::string> extractBlock(const std::string& rel, const std::string& name) {
    std::vector<std::string> out;
    std::istringstream in(slurp(rel));
    std::string line;
    bool on = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("#--- begin " + name, 0) == 0) { on = true; continue; }
        if (on && line.rfind("#--- end", 0) == 0) break;
        if (on) out.push_back(line);
    }
    return out;
}
// the number in [ ] on the extract's line that starts with key (Horizons manual: "R0 ........ ... [2.808]")
double bracketValue(const std::vector<std::string>& lines, const std::string& key) {
    for (const auto& l : lines) {
        const std::size_t k = l.find_first_not_of(' ');
        if (k == std::string::npos || l.compare(k, key.size() + 1, key + " ") != 0) continue;
        const std::size_t a = l.find('['), b = l.find(']');
        if (a != std::string::npos && b != std::string::npos) return std::stod(l.substr(a + 1, b - a - 1));
    }
    return -1;
}
// "BODY2000001_GM = ( 6.26E+01 )" in gm_de440.tpc, km^3/s^2
double tpcValue(const std::string& text, const std::string& key) {
    const std::size_t k = text.find(key);
    if (k == std::string::npos) return -1;
    const std::size_t a = text.find('(', k);
    return std::stod(text.substr(a + 1));
}
// DE441 header: GROUP 1040 (names) and GROUP 1041 (values, D exponents)
double headerConstant(const std::string& name) {
    std::istringstream in(slurp("jpl/header.441"));
    std::string w;
    std::vector<std::string> names, vals;
    int group = 0;
    while (in >> w) {
        if (w == "GROUP") { in >> group; in >> w; continue; }   // (the count after the group number)
        if (group == 1040) names.push_back(w);
        else if (group == 1041) { for (char& c : w) if (c == 'D') c = 'E'; vals.push_back(w); }
    }
    for (std::size_t i = 0; i < names.size() && i < vals.size(); i++) if (names[i] == name) return std::stod(vals[i]);
    return -1;
}
// a Horizons vector table's row of this JD: x, y, z (km), vx, vy, vz (km/s)
bool horizonsRow(const std::string& rel, double jd, double out[6]) {
    std::istringstream in(slurp(rel));
    std::string line;
    bool soe = false;
    while (std::getline(in, line)) {
        if (line.rfind("$$SOE", 0) == 0) { soe = true; continue; }
        if (!soe || line.rfind("$$EOE", 0) == 0) continue;
        if (std::fabs(std::atof(line.c_str()) - jd) > 1e-6 || line.find("A.D.") == std::string::npos) continue;
        std::string l1, l2;
        std::getline(in, l1); std::getline(in, l2);
        const auto num = [](const std::string& l, const std::string& k) { const std::size_t p = l.find(k); return std::stod(l.substr(p + k.size())); };
        out[0] = num(l1, "X ="); out[1] = num(l1, "Y ="); out[2] = num(l1, "Z =");
        out[3] = num(l2, "VX="); out[4] = num(l2, "VY="); out[5] = num(l2, "VZ=");
        return true;
    }
    return false;
}
// the "data" rows of an SBDB query reply: each a list of strings (null as "")
std::vector<std::vector<std::string>> sbdbRows(const std::string& rel) {
    const std::string t = slurp(rel);
    std::vector<std::vector<std::string>> rows;
    std::size_t p = t.find("\"data\"");
    if (p == std::string::npos) return rows;
    p = t.find('[', p) + 1;
    while (p < t.size()) {
        while (p < t.size() && (t[p] == ' ' || t[p] == ',' || t[p] == '\n')) p++;
        if (t[p] != '[') break;
        p++;
        std::vector<std::string> row;
        while (p < t.size() && t[p] != ']') {
            if (t[p] == '"') { const std::size_t q = t.find('"', p + 1); row.push_back(t.substr(p + 1, q - p - 1)); p = q + 1; }
            else if (t.compare(p, 4, "null") == 0) { row.push_back(""); p += 4; }
            else p++;
        }
        p++;
        rows.push_back(row);
    }
    return rows;
}
std::string trim(const std::string& s) { const std::size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' '); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
// the drawn rocks of a belt (tools/make_asteroids.py: the first `want` of the reply, leaving out the dwarf planets drawn as bodies)
std::set<std::string> drawnNames(const std::string& key, int want) {
    std::set<std::string> out;
    int n = 0;
    for (const auto& r : sbdbRows("sbdb/" + key + ".json")) {
        if (r.empty()) continue;
        bool skip = false;
        for (const char* s : {"Ceres", "Pluto", "Haumea", "Makemake", "Eris"}) skip = skip || r[0].find(s) != std::string::npos;
        if (skip || n >= want) continue;
        out.insert(trim(r[0])); n++;
    }
    return out;
}
// a line fit's slope
double slope(const std::vector<double>& x, const std::vector<double>& y) {
    double mx = 0, my = 0;
    for (std::size_t i = 0; i < x.size(); i++) { mx += x[i]; my += y[i]; }
    mx /= double(x.size()); my /= double(x.size());
    double sxy = 0, sxx = 0;
    for (std::size_t i = 0; i < x.size(); i++) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); }
    return sxy / sxx;
}
// the angle of v in the plane of (e1, e2), unwrapped against the last one
double unwrap(double a, double last) { while (a - last > units::kPi) a -= 2 * units::kPi; while (a - last < -units::kPi) a += 2 * units::kPi; return a; }
}  // namespace t0121

static void testOrbit0121() {
    using namespace orbit;
    using namespace t0121;
    const double kD = units::kPi / 180;
    // (a) the constants
    {
        const std::string tpc = slurp("jpl/gm_de440.tpc");
        const double ce = tpcValue(tpc, "BODY2000001_GM"), pa = tpcValue(tpc, "BODY2000002_GM"), ve = tpcValue(tpc, "BODY2000004_GM"), hy = tpcValue(tpc, "BODY2000010_GM");
        check(ce * 1e9 == kRealGMCeres && pa * 1e9 == kRealGMAsteroid[0] && ve * 1e9 == kRealGMAsteroid[1] && hy * 1e9 == kRealGMAsteroid[2] && std::string(kNBodyAstName[0]) == "Pallas" &&
                  std::string(kNBodyAstName[1]) == "Vesta" && std::string(kNBodyAstName[2]) == "Hygiea",
              "0.121.0: Ceres', Pallas', Vesta's and Hygiea's GM are NAIF gm_de440.tpc's (km^3/s^2 x 1e9)");
        const double j2 = headerConstant("J2SUN"), as = headerConstant("ASUN");
        std::printf("  DE441 header: J2SUN %.17g, ASUN %.17g km\n", j2, as);
        check(j2 == kSunJ2 && as * 1e3 == kSunJ2Radius, "0.121.0: the Sun's J2 and its radius are the DE441 header's J2SUN and ASUN");
        // the pole: pck00011 BODY10_POLE_RA / DEC (ICRF), turned into the ecliptic of J2000 (obliquity 84381.448 arcsec, the lab's frame)
        const std::string pck = slurp("jpl/naif_pck00011.tpc");
        const double ra = tpcValue(pck, "BODY10_POLE_RA") * kD, dec = tpcValue(pck, "BODY10_POLE_DEC") * kD, eps = 84381.448 / 3600 * kD;
        const Vec3 q{std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
        const Vec3 want{q.x, std::cos(eps) * q.y + std::sin(eps) * q.z, -std::sin(eps) * q.y + std::cos(eps) * q.z};
        check(length(sunPoleEcliptic() - want) < 1e-15, "0.121.0: the Sun's pole is pck00011's RA 286.13, Dec 63.87 in the J2000 ecliptic");
        // the asteroids' start, Sun-centred, is Horizons' 2026-01-01 12:00 TDB rows (km, km/s)
        const NBodyState s = nbodyStartState(true);
        double sun[6] = {}, worstX = 0, worstV = 0;
        bool rows = horizonsRow("jpl/horizons-sun.txt", 2461042.0, sun);
        const char* files[kNBodyAst] = {"jpl/horizons-pallas.txt", "jpl/horizons-vesta.txt", "jpl/horizons-hygiea.txt"};
        for (int i = 0; i < kNBodyAst; i++) {
            double h[6] = {};
            rows = rows && horizonsRow(files[i], 2461042.0, h);
            const Vec3 wx{(h[0] - sun[0]) * 1e3, (h[1] - sun[1]) * 1e3, (h[2] - sun[2]) * 1e3}, wv{(h[3] - sun[3]) * 1e3, (h[4] - sun[4]) * 1e3, (h[5] - sun[5]) * 1e3};
            worstX = std::max(worstX, length(s.ax[i] - s.x[0] - wx));
            worstV = std::max(worstV, length(s.av[i] - s.v[0] - wv));
        }
        std::printf("  Pallas, Vesta, Hygiea at the start against Horizons (Sun-centred): %.2e m, %.2e m/s\n", worstX, worstV);
        check(rows && s.dwarfs && worstX < 1e-3 && worstV < 1e-9, "0.121.0: Pallas', Vesta's and Hygiea's start is Horizons' 2026-01-01 12:00 TDB row (to 1 mm, 1e-9 m/s)");
    }
    // (b) the EIH equations: an equal-mass binary (two Suns, a = 0.05 AU, e = 0.3). Will 2014 Eqs. (106): <omega dot> = 6 pi fb (2 pi m fb)^(2/3) / (1 - e^2) with G = c = 1
    // and m the total mass, that is 6 pi G m / (c^2 a (1 - e^2)) an orbit
    {
        const std::vector<std::string> w = extractBlock("jpl/will_2014_periastron.extract.txt", "periastron");
        check(w.size() == 1 && w[0].find("6πfb (2πmfb )2/3 (1 − e2 )−1") != std::string::npos, "0.121.0: Will 2014 Eqs. (106), the periastron advance, is in its extract");
        const double GM = units::kGMSun, m = 2 * GM, a = 0.05 * units::kAU, e = 0.3, c2 = units::kLightSpeed * units::kLightSpeed;
        const double P = 2 * units::kPi * std::sqrt(a * a * a / m), want = 6 * units::kPi * m / (c2 * a * (1 - e * e));
        double rate[2] = {0, 0};
        for (int gr = 0; gr < 2; gr++) {
            const double gm[2] = {GM, GM}, rp = a * (1 - e), vp = std::sqrt(m * (1 + e) / rp);
            Vec3 x[2] = {Vec3{-rp / 2, 0, 0}, Vec3{rp / 2, 0, 0}}, v[2] = {Vec3{0, -vp / 2, 0}, Vec3{0, vp / 2, 0}};
            const int perOrbit = 400, orbits = 60;
            std::vector<double> ts, ws;
            double last = 0;
            for (int k = 0; k <= perOrbit * orbits; k++) {
                if (k) nbodyStepAccurateN(2, gm, x, v, P / perOrbit, gr == 1);
                const Vec3 r = x[1] - x[0], u = v[1] - v[0], h = cross(r, u);
                const Vec3 A = cross(u, h) - r * (m / length(r));            // the Laplace-Runge-Lenz vector of the relative orbit
                last = unwrap(std::atan2(A.y, A.x), last);
                ts.push_back(k / double(perOrbit)); ws.push_back(last);
            }
            rate[gr] = slope(ts, ws);
        }
        const double got = rate[1] - rate[0];
        std::printf("  EIH equal-mass binary: periastron advance %.6e rad an orbit (Newton alone %.2e), Will 2014 %.6e: ratio %.5f\n", got, rate[0], want, got / want);
        check(std::fabs(got / want - 1) < 0.01 && std::fabs(rate[0]) < 0.01 * want, "0.121.0: EIH: an equal-mass binary's periastron advances by Will 2014 Eqs. (106) (to 1 %; Newton alone below 1 % of it)");
    }
    // (c) the Sun's J2: a test body at a = 0.03 AU, e = 0.1, tilted 30 degrees to the Sun's equator; dOmega/dt = -(3/2) (R / (a (1 - e^2)))^2 J2 n cos i (the textbook
    // first-order rate; data/jpl/wikipedia_nodal_precession.extract.txt)
    {
        check(extractBlock("jpl/wikipedia_nodal_precession.extract.txt", "rate").size() == 1, "0.121.0: the nodal precession formula is in its extract");
        const double GM = units::kGMSun, a = 0.03 * units::kAU, e = 0.1, inc = 30 * kD;
        const Vec3 k = sunPoleEcliptic(), t = cross(k, Vec3{1, 0, 0}), e1 = t * (1 / length(t)), e2 = cross(k, e1);
        const double rp = a * (1 - e), vp = std::sqrt(GM * (1 + e) / rp), n = std::sqrt(GM / (a * a * a)), P = 2 * units::kPi / n;
        const double want = -1.5 * std::pow(kSunJ2Radius / (a * (1 - e * e)), 2) * kSunJ2 * n * std::cos(inc);
        const double gm[2] = {GM, 0};
        Vec3 x[2] = {Vec3{}, e1 * rp}, v[2] = {Vec3{}, (e2 * std::cos(inc) + k * std::sin(inc)) * vp};
        std::vector<double> ts, ws;
        double last = 0;
        const int perOrbit = 100, orbits = 3000;
        for (int s = 0; s <= perOrbit * orbits; s++) {
            if (s) nbodyStepAccurateN(2, gm, x, v, P / perOrbit, false, -1, nullptr, true);
            if (s % 10) continue;
            const Vec3 h = cross(x[1] - x[0], v[1] - v[0]), N = cross(k, h);
            last = unwrap(std::atan2(dot(N, e2), dot(N, e1)), last);
            ts.push_back(s * P / perOrbit); ws.push_back(last);
        }
        const double got = slope(ts, ws);
        std::printf("  the Sun's J2: node %.6e rad/s, textbook %.6e: ratio %.5f\n", got, want, got / want);
        check(std::fabs(got / want - 1) < 0.01, "0.121.0: an orbit about the oblate Sun regresses its node at -(3/2) (R / p)^2 J2 n cos i (to 1 %)");
    }
    {   // the bodies that pull (nine, Pluto, Ceres, the three asteroids), Newton + J2, 100 years: energy with the J2 potential U = GM0 GMi J2 R^2 (3 s^2 - 1) / (2 r^3),
        // the momentum, and the angular momentum about the Sun's pole are constants of these pulls (the J2 torque turns the rest)
        const NBodyState s = nbodyStartState(true);
        double gm[14]; Vec3 x[14], v[14];
        for (int i = 0; i < kNBodies; i++) { gm[i] = kRealGM[i]; x[i] = s.x[i]; v[i] = s.v[i]; }
        gm[9] = kRealGMPluto; x[9] = s.px; v[9] = s.pv;
        gm[10] = kRealGMCeres; x[10] = s.dx[0]; v[10] = s.dv[0];
        for (int i = 0; i < kNBodyAst; i++) { gm[11 + i] = kRealGMAsteroid[i]; x[11 + i] = s.ax[i]; v[11 + i] = s.av[i]; }
        const Vec3 k = sunPoleEcliptic();
        const auto energy = [&]() {
            double E = 0;
            for (int i = 0; i < 14; i++) {
                E += 0.5 * gm[i] * dot(v[i], v[i]);
                for (int j = i + 1; j < 14; j++) E -= gm[i] * gm[j] / length(x[j] - x[i]);
                if (i) { const Vec3 r = x[i] - x[0]; const double rr = length(r), sk = dot(r, k) / rr; E += gm[0] * gm[i] * kSunJ2 * kSunJ2Radius * kSunJ2Radius * (3 * sk * sk - 1) / (2 * rr * rr * rr); }
            }
            return E;
        };
        const auto momentum = [&]() { Vec3 p; for (int i = 0; i < 14; i++) p = p + v[i] * gm[i]; return p; };
        const auto lz = [&]() { double l = 0; for (int i = 0; i < 14; i++) l += gm[i] * dot(cross(x[i], v[i]), k); return l; };
        double pScale = 0;
        for (int i = 0; i < 14; i++) pScale += gm[i] * length(v[i]);
        const double e0 = energy(), l0 = lz();
        const Vec3 p0 = momentum();
        double maxE = 0, maxP = 0, maxL = 0;
        for (int d = 1; d <= 36525; d++) {
            nbodyStepAccurateN(14, gm, x, v, kNBodyStep, false, -1, nullptr, true);
            if (d % 365 == 0) {
                maxE = std::max(maxE, std::fabs(energy() / e0 - 1)); maxP = std::max(maxP, length(momentum() - p0) / pScale); maxL = std::max(maxL, std::fabs(lz() / l0 - 1));
            }
        }
        std::printf("  14 bodies with the Sun's J2, 100 years: energy %.1e, momentum %.1e, L about the pole %.1e\n", maxE, maxP, maxL);
        check(maxE < 1e-11 && maxP < 1e-13 && maxL < 1e-11, "0.121.0: with Ceres, Pallas, Vesta, Hygiea and the Sun's J2, the energy, momentum and pole angular momentum stay (100 years; 1e-11, 1e-13, 1e-11)");
    }
    // (d) the Trojans at Horizons' Jupiter (1926 to 2100, every 2 years: 100 years before the start and the table's end): each on its own side of Jupiter, within its
    // libration room of the point: A + 2 e + 2 e_J (rad; e and e_J move the longitude by up to 2 e) and 5 degrees for Jupiter's own tilt and the osculating wobble
    {
        const double jd0 = 2461042.0;
        const int64_t ms0 = int64_t(std::llround((jd0 - 2440587.5) * 86400000.0));
        const std::vector<BeltGroup> bs = makeBelts(ms0);
        const BeltGroup* tg = nullptr;
        for (const BeltGroup& g : bs) if (g.key == "trojan") tg = &g;
        check(tg && tg->n == 300, "0.121.0: the Trojans are a belt of 300 rocks");
        if (tg) {
            const auto lon = [](const Vec3& p) { return std::atan2(p.y, p.x); };
            const auto wrap = [](double d) { while (d > units::kPi) d -= 2 * units::kPi; while (d < -units::kPi) d += 2 * units::kPi; return d; };
            double sun[6] = {}, jup[6] = {};
            horizonsRow("jpl/horizons-sun.txt", jd0, sun); horizonsRow("jpl/horizons-jupiter.txt", jd0, jup);
            const double lJ0 = std::atan2(jup[1] - sun[1], jup[0] - sun[0]), eJ = 0.0484;   // e_J: JPL's approximate elements (solar_data.cpp, 0.04838624)
            std::vector<int> side(std::size_t(tg->n));
            for (int r = 0; r < tg->n; r++) side[std::size_t(r)] = wrap(lon(beltPoint(*tg, r, 0)) - lJ0) > 0 ? 1 : -1;
            int out = 0, checked = 0, l4 = 0;
            double worst = 0;
            for (int r = 0; r < tg->n; r++) l4 += side[std::size_t(r)] > 0;
            for (int y = 1926; y <= 2100; y += 2) {
                const double jd = 2378497.0 + 0.0;   // (1800-01-01 12:00 TDB; the rows are on 1 January 12:00 of each year)
                double jdy = jd;
                for (int yy = 1800; yy < y; yy++) jdy += ((yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0) ? 366 : 365;
                if (!horizonsRow("jpl/horizons-sun.txt", jdy, sun) || !horizonsRow("jpl/horizons-jupiter.txt", jdy, jup)) { out++; continue; }
                const double lJ = std::atan2(jup[1] - sun[1], jup[0] - sun[0]);
                for (int r = 0; r < tg->n; r++) {
                    const double d = wrap(lon(beltPoint(*tg, r, (jdy - jd0) * units::kDay)) - lJ), centre = side[std::size_t(r)] * 60 * kD;
                    const double room = std::hypot(double(tg->libC[std::size_t(r)]), double(tg->libS[std::size_t(r)])) + 2 * double(tg->e[std::size_t(r)]) + 2 * eJ + 5 * kD;
                    worst = std::max(worst, std::fabs(d - centre) / room);
                    out += std::fabs(d - centre) > room;
                    checked++;
                }
            }
            std::printf("  Trojans at Horizons' Jupiter 1926-2100: %d of %d places outside their room (worst %.2f of it); %d at L4, %d at L5\n", out, checked, worst, l4, tg->n - l4);
            check(out == 0 && checked == 88 * 300, "0.121.0: every Trojan stays on its side of Jupiter within its libration room, 1926-2100 (Horizons' Jupiter)");
            check(std::fabs(2 * units::kPi / trojanLibrationRate() / units::kYear - 147.4) < 0.5, "0.121.0: the Trojans swing once in about 147 years (linear libration, lagrange.h)");
        }
    }
    // (e) the belts' reflectance: the Bus-DeMeo means (extract), SBDB's albedos and classes, Hainaut 2012's gradients and Mueller 2020's albedo, worked out again here
    {
        const std::vector<std::string> sp = extractBlock("sbdb/busdemeo_meanspectra.extract.txt", "mean spectra");
        std::vector<std::string> head;
        std::map<std::string, std::vector<double>> col;
        for (std::size_t li = 0; li < sp.size(); li++) {
            std::vector<std::string> f;
            std::stringstream ss(sp[li]);
            std::string w;
            while (std::getline(ss, w, ',')) f.push_back(w);
            if (li == 0) { head = f; continue; }
            for (std::size_t c = 0; c < f.size() && c < head.size(); c++) col[head[c]].push_back(f[c].empty() ? -1 : std::stod(f[c]));
        }
        const std::vector<double>& wl = col["Wavelength"];
        check(wl.size() == 41 && col.count("D_Mean") && col.count("S_Mean") && col.count("C_Mean"), "0.121.0: the Bus-DeMeo mean spectra are in their extract (41 wavelengths)");
        // Trojans: p (mean SBDB albedo of the drawn Trojans) x the D mean
        const std::set<std::string> tn = drawnNames("trojan", 300);
        double ts = 0; int tc = 0, tD = 0, tT = 0;
        for (const auto& r : sbdbRows("sbdb/trojan_taxonomy.json")) if (r.size() >= 5 && tn.count(trim(r[0]))) {
            if (!r[2].empty()) { ts += std::stod(r[2]); tc++; }
            if (!r[4].empty()) { tT++; tD += r[4][0] == 'D'; }
        }
        const double pT = ts / tc;
        // main belt: p (mean albedo of the drawn rocks with one) x the albedo-weighted mean of the Bus classes' means
        const std::set<std::string> mn = drawnNames("main", 1800);
        double ms = 0, wsum = 0; int mc = 0;
        std::map<std::string, double> wcls;
        for (const auto& r : sbdbRows("sbdb/main_taxonomy.json")) if (r.size() >= 4 && mn.count(trim(r[0])) && !r[2].empty()) {
            ms += std::stod(r[2]); mc++;
            if (col.count(r[3] + "_Mean")) { wcls[r[3]] += std::stod(r[2]); wsum += std::stod(r[2]); }
        }
        const double pM = ms / mc;
        double worstT = 0, worstM = 0;
        for (std::size_t i = 0; i < wl.size(); i++) {
            worstT = std::max(worstT, std::fabs(beltcolour::reflectance("trojan", wl[i] * 1000) / (pT * col["D_Mean"][i]) - 1));
            double s = 0;
            for (const auto& kv : wcls) s += kv.second * col[kv.first + "_Mean"][i];
            worstM = std::max(worstM, std::fabs(beltcolour::reflectance("main", wl[i] * 1000) / (pM * s / wsum) - 1));
        }
        std::printf("  belts: Trojans p %.6f (%d with an albedo; %d of %d Tholen classes D), main p %.6f (%d), %zu Bus classes; worst %.1e, %.1e\n", pT, tc, tD, tT, pM, mc, wcls.size(), worstT, worstM);
        // (the generated table keeps 6 decimals of the albedos and weights: 1e-5 of the reflectance)
        check(tc == 300 && worstT < 1e-5, "0.121.0: the Trojans' reflectance is the drawn Trojans' SBDB albedo times the Bus-DeMeo D mean (to 1e-5)");
        check(mc == 1782 && worstM < 1e-5, "0.121.0: the main belt's reflectance is the SBDB albedo times the albedo-weighted Bus classes' means (to 1e-5)");
        // Kuiper belt: Hainaut 2012 Table 7's six TNO classes, Grt weighted by their counts; Mueller 2020's median albedo
        const std::vector<std::string> g = extractBlock("sbdb/hainaut_2012_table7.extract.txt", "Grt");
        double S = 0; int N = 0;
        if (g.size() == 2) {
            std::stringstream c(g[0]), m(g[1]);
            std::string w;
            c >> w;   // "Grt"
            for (int i = 0; i < 6; i++) { int cnt = 0; std::string mv; c >> cnt; m >> mv; S += cnt * std::stod(mv.substr(0, mv.find("±"))); N += cnt; }
        }
        S /= N;
        const std::vector<std::string> mu = extractBlock("sbdb/muller_2020_table1.extract.txt", "all");
        double pK = -1;
        if (mu.size() == 1) { std::stringstream ss(mu[0].substr(mu[0].find("Centaurs") + 8)); int n = 0; ss >> n >> pK; }
        const double r550 = beltcolour::reflectance("kuiper", 550), r650 = beltcolour::reflectance("kuiper", 650);
        std::printf("  Kuiper belt: gradient %.4f %%/100 nm (%d objects), albedo %.3f; reflectance at 550 nm %.4f, slope %.4f %%/100 nm\n", S, N, pK, r550, (r650 / r550 - 1) * 100);
        check(std::fabs(r550 - pK) < 1e-12 && std::fabs((r650 / r550 - 1) * 100 - S) < 1e-5, "0.121.0: the Kuiper belt's reflectance: Mueller 2020's albedo at 550 nm, Hainaut 2012's mean gradient");
        {   // the display scale keeps the main belt's luminance Y (Rec. 709 / sRGB weights) that of 0.120.0's #8a7f72; the hues are the measured ones
            const auto dec = [](int v) { const double c = v / 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
            const auto lum = [&](const std::string& h) { return 0.2126 * dec(std::stoi(h.substr(1, 2), nullptr, 16)) + 0.7152 * dec(std::stoi(h.substr(3, 2), nullptr, 16)) + 0.0722 * dec(std::stoi(h.substr(5, 2), nullptr, 16)); };
            const std::string hm = beltcolour::hex("main"), ht = beltcolour::hex("trojan"), hk = beltcolour::hex("kuiper");
            std::printf("  belt colours: main %s, Trojans %s, Kuiper belt %s (0.120.0: #8a7f72, #c4783a, #4a6f9e)\n", hm.c_str(), ht.c_str(), hk.c_str());
            // (one step of 8-bit rounding moves Y by under 1 %)
            check(std::fabs(lum(hm) / lum("#8a7f72") - 1) < 0.01 && ht != "#c4783a" && hk != "#4a6f9e",
                  "0.121.0: the main belt keeps the brightness of #8a7f72 (" + hm + "); the Trojans and the Kuiper belt get their measured colours (" + ht + ", " + hk + ")");
            // all three spectra rise from 450 to 700 nm (the extracts' numbers), so each colour has more red than blue in linear light
            const beltcolour::Rgb t = beltcolour::linearColour("trojan"), m = beltcolour::linearColour("main"), k = beltcolour::linearColour("kuiper");
            check(t.r > t.b && m.r > m.b && k.r > k.b, "0.121.0: the three belts' colours are reddish (red above blue in linear light), as their spectra rise to the red");
        }
        for (const BeltGroup& b : makeBelts(0)) if (b.key == "trojan" || b.key == "kuiper" || b.key == "main")
            check(std::string(b.color) == beltcolour::hex(b.key), "0.121.0: the " + b.key + " dots are drawn in their measured colour " + b.color);
    }
    // (f), (g): the dust
    {
        using namespace orbit::tail;
        const std::vector<std::string> L = extractBlock("comets/liu_2024_ejection.extract.txt", "ejection speed");
        check(L.size() == 1 && L[0].find("139β1/2 m s−1") != std::string::npos && kEjectV0 == 139, "0.121.0: the ejection speed 139 beta^1/2 m/s is Liu & Liu 2024's (extract)");
        const std::vector<std::string> H = extractBlock("comets/horizons_manual_gice.extract.txt", "constants");
        check(bracketValue(H, "R0") == kSubR0 && bracketValue(H, "ALN") == kSubALN && bracketValue(H, "NM") == kSubM && bracketValue(H, "NN") == kSubN && bracketValue(H, "NK") == kSubK,
              "0.121.0: the sublimation law's constants are JPL's Horizons manual defaults (extract)");
        const auto gLaw = [&](double r) { const double x = r / bracketValue(H, "R0"); return bracketValue(H, "ALN") * std::pow(x, -bracketValue(H, "NM")) * std::pow(1 + std::pow(x, bracketValue(H, "NN")), -bracketValue(H, "NK")); };
        double worstG = 0, jump = 0;
        for (double r = 0.3; r < 8; r += 0.01) worstG = std::max(worstG, std::fabs(sublimation(r) / gLaw(r) - 1));
        jump = std::fabs(sublimation(4 + 1e-12) - sublimation(4 - 1e-12)) / sublimation(4);
        std::printf("  sublimation: worst %.1e against the law; g(1 AU) = %.9f; relative jump across 4 AU %.1e\n", worstG, sublimation(1), jump);
        check(worstG < 1e-14 && std::fabs(sublimation(1) - 1) < 1e-6 && jump < 1e-9, "0.121.0: the production follows g(r) (g(1 AU) = 1) with no step at 4 AU");
        const CometData* hb = nullptr; const CometData* ha = nullptr;
        for (std::size_t i = 0; i < kCometCount; i++) { const std::string n = kComets[i].name; if (n == "Hale–Bopp") hb = &kComets[i]; if (n == "Halley") ha = &kComets[i]; }
        if (!hb || !ha) { check(false, "0.121.0: Hale-Bopp and Halley are in the comet list"); return; }
        {   // the made share by distance, over Hale-Bopp's way out from perihelion to 6 AU: each 0.25 AU bin against the mean of g(r) / g(q) in it (4 binomial sigma)
            std::map<int, std::array<double, 3>> bin;   // made, all, sum of shares
            CometGrains G;
            for (double day = 0; day < 1500; day += kReleases * kReleaseStepDays) {
                G.update(*hb, hb->perihelionJD + day);
                for (int gi = 0; gi < kGrains; gi++) {
                    const double t0 = G.t0()[std::size_t(gi)];
                    const double R0 = length(cometState(*hb, kJ2000 + t0).pos) / units::kAU;
                    if (R0 < 1 || R0 > 6) continue;
                    auto& b = bin[int(R0 * 4)];
                    b[0] += G.el()[std::size_t(gi) * kStride + 6] > 0; b[1] += 1; b[2] += gLaw(R0) / gLaw(hb->qAU);
                }
            }
            bool ok = !bin.empty();
            double at4 = -1;
            for (const auto& kv : bin) {
                const double f = kv.second[0] / kv.second[1], s = kv.second[2] / kv.second[1], sig = std::sqrt(s * (1 - s) / kv.second[1]);
                ok = ok && std::fabs(f - s) <= 4 * sig + 1e-9;
                if (kv.first == 15) at4 = f;   // 3.75 to 4 AU
            }
            std::printf("  Hale-Bopp's grains made by distance: %zu bins of 0.25 AU from 1 to 6 AU, share 3.75-4 AU %.4f\n", bin.size(), at4);
            check(ok && at4 >= 0 && at4 < 0.01, "0.121.0: the grains made follow g(r) / g(q) in every 0.25 AU from 1 to 6 AU (4 sigma); just inside 4 AU almost none (0.120.0: all)");
        }
        {   // the ejection: grains of one release spread across the zero-speed synchrone, by about v t (Hale-Bopp at perihelion, the release 20 days old)
            CometGrains G;
            G.update(*hb, hb->perihelionJD);
            int n = 0;
            double sumRatio = 0, minRatio = 1e9, maxRatio = 0;
            Vec3 first;
            double across = 0;
            for (int gi = 0; gi < kGrains; gi++) {
                Vec3 p;
                const double age = G.now() - G.t0()[std::size_t(gi)];
                if (std::fabs(age - 20) > 0.13 || !G.position(gi, p)) continue;   // (the release nearest 20 days old: releases are 0.25 day apart)
                const double beta = betaOf(gi % kBetas);
                const State s0 = cometState(*hb, kJ2000 + G.t0()[std::size_t(gi)]);
                Vec3 q, qv;
                grainPropagate(s0.pos * (1 / units::kAU), s0.vel * (units::kDay / units::kAU), beta, age, q, qv);   // the same grain without the ejection
                const double vt = kEjectV0 * std::sqrt(beta) * age * units::kDay / units::kAU, d = length(p - q);
                const double ratio = d / vt;
                sumRatio += ratio; minRatio = std::min(minRatio, ratio); maxRatio = std::max(maxRatio, ratio);
                if (!n) first = (p - q) * (1 / d); else across = std::max(across, length(cross(first, (p - q) * (1 / d))));
                n++;
            }
            std::printf("  Hale-Bopp's release 20 days old: %d grains, offset from the zero-speed synchrone %.2f to %.2f of v t (mean %.2f); directions differ by up to sin %.2f\n", n, minRatio,
                        maxRatio, sumRatio / std::max(1, n), across);
            check(n > 10 && minRatio > 0.1 && maxRatio < 10 && across > 0.5, "0.121.0: the grains of a release leave with their ejection speed: offsets of order v t, in different directions");
            CometGrains G2;
            G2.update(*hb, hb->perihelionJD);
            check(G2.el() == G.el(), "0.121.0: the ejection directions and the production draw are the same every time (a hash of release and beta)");
        }
        {   // the drag: a grain of beta 0.5 on a round orbit of 1 AU, 40 days. Moro-Martin 2012 eq. (3): dh/dt = -(beta GM / (c r^2)) h; dE/dt = -(beta GM / (c r^2)) v^2
            const std::vector<std::string> M = extractBlock("comets/moro_martin_2012_pr.extract.txt", "equation 3");
            check(M.size() == 6, "0.121.0: Moro-Martin 2012 eq. (3) is in its extract");
            const double beta = 0.5, mu = (1 - beta) * gmSunAuDay(), c = cAuDay(), vc = std::sqrt(mu), T = 40;
            const Vec3 r0{1, 0, 0}, v0{0, vc, 0};
            Vec3 r, v;
            grainPropagate(r0, v0, beta, T, r, v);
            const double k = beta * gmSunAuDay() / c;                          // 1 / r^2 = 1 at 1 AU
            const double dh = length(cross(r, v)) / length(cross(r0, v0)) - 1, wantH = -k * T;
            const double E0 = 0.5 * vc * vc - mu, E1 = 0.5 * dot(v, v) - mu / length(r), dE = E1 - E0, wantE = -k * vc * vc * T;
            std::printf("  drag, beta 0.5, 1 AU, 40 days: dh/h %.5e (want %.5e), dE %.5e (want %.5e) AU^2/day^2\n", dh, wantH, dE, wantE);
            check(dh < 0 && dE < 0 && std::fabs(dh / wantH - 1) < 0.01 && std::fabs(dE / wantE - 1) < 0.01,
                  "0.121.0: the Poynting-Robertson drag takes angular momentum and energy at Moro-Martin 2012's rate (to 1 %)");
        }
    }
}
