// 0.119.0: the Sun's granulation contrast against mu (Wedemeyer-Bohm & Rouppe van der Voort 2009, Table 2) and the sunspots' differential rotation
// (Jha et al. 2021). Written before the code: on 0.118.0 the functions below do not exist and the contrast is the disc centre's everywhere.
//  (a) the code's tables are the extracts' numbers (every row);
//  (b) the drawn rms contrast falls from the disc centre to the limb as the table does (a patch at mu = 0.3 and at mu = 0.125, per channel);
//  (c) a spot at 30 deg latitude falls behind one at the equator by (B sin^2 30) per day in the Carrington frame; at the record's time nothing moves.
#include "orbit/sunspots.h"

namespace t0119 {
// the rows "0.05 - 0.10  4.8 ( 5.0)  3.7 ( 3.8)  3.2 ( 3.2)" of Table 2: mu bin and the three average contrasts (the peak values in brackets are not used)
std::vector<std::array<double, 5>> wbRows() {
    std::vector<std::array<double, 5>> out;
    const std::regex re(R"((\d\.\d\d) - (\d\.\d\d)\s+(\d+\.\d)\s*\(\s*\d+\.\d\)\s+(\d+\.\d)\s*\(\s*\d+\.\d\)\s+(\d+\.\d)\s*\(\s*\d+\.\d\))");
    for (const auto& l : t085::block("sun/granulation/wedemeyer_2009_table2.extract.txt", "table2")) {
        std::smatch m;
        const std::string s = t094::noCr(l);
        if (std::regex_search(s, m, re)) out.push_back({std::stod(m[1]), std::stod(m[2]), std::stod(m[3]), std::stod(m[4]), std::stod(m[5])});
    }
    return out;
}
}  // namespace t0119

static void testSun0119() {
    const auto say = [](bool ok, const std::string& w) { check(ok, w); std::printf("   %s\n", w.c_str()); };
    // ---- (a) the sources' numbers ----
    {
        const auto rows = t0119::wbRows();
        int same = 0;
        for (const auto& r : rows)
            for (int i = 0; i < render::kGranClvN; i++)
                if (std::fabs(render::kGranClvMu[i] - 0.5 * (r[0] + r[1])) < 1e-9 && std::fabs(render::kGranClvRms[0][i] - r[2]) < 1e-12 &&
                    std::fabs(render::kGranClvRms[1][i] - r[3]) < 1e-12 && std::fabs(render::kGranClvRms[2][i] - r[4]) < 1e-12) same++;
        check(rows.size() == 19 && same == 19, "0.119.0 (a): all 19 rows of Wedemeyer-Bohm & Rouppe van der Voort 2009 Table 2 are the code's (" + std::to_string(rows.size()) + " read, " + std::to_string(same) + " equal)");
        bool eq = false, ab = false;
        for (const auto& l : t085::block("sun/rotation/jha_2021_rotation.extract.txt", "table1")) if (l.find("Current Work") != std::string::npos && l.find("14.381") != std::string::npos && l.find("2.72") != std::string::npos) ab = true;
        for (const auto& l : t085::block("sun/rotation/jha_2021_rotation.extract.txt", "eq2")) if (l.find("A + B sin2") != std::string::npos) eq = true;
        check(ab && eq && orbit::kSunRotA == 14.381 && orbit::kSunRotB == -2.72, "0.119.0 (a): Jha et al. 2021: Omega = A + B sin^2(lat), A = 14.381, B = -2.72 deg/day (Table 1, Eq. 2)");
    }
    // ---- (b) the drawn contrast against mu ----
    {
        // the table's own ratio at each band, against the code's per-wavelength function
        check(std::fabs(render::granContrastMuAt(555.0, 0.975) - render::granContrastAt(555.0)) < 1e-12 && std::fabs(render::granContrastMuAt(555.0, 1.0) - render::granContrastAt(555.0)) < 1e-12,
              "0.119.0 (b): at the disc centre (the top bin and above) the contrast is Mathew et al. 2009's");
        check(std::fabs(render::granContrastMuAt(450.4, 0.125) / render::granContrastAt(450.4) - 5.1 / 12.8) < 1e-9 && std::fabs(render::granContrastMuAt(668.4, 0.475) / render::granContrastAt(668.4) - 4.1 / 6.2) < 1e-9,
              "0.119.0 (b): the contrast falls as Table 2's rows: 5.1 / 12.8 at mu = 0.125 (450 nm), 4.1 / 6.2 at mu = 0.475 (668 nm)");
        const auto C1 = render::granContrastRgbAt(1.0);
        const auto& C0 = render::granContrastRgb();
        check(C1[0] == C0[0] && C1[1] == C0[1] && C1[2] == C0[2], "0.119.0 (b): per channel at mu = 1 the disc-centre values of 0.94.0");
        for (const double muT : {0.3, 0.125}) {
            const auto C = render::granContrastRgbAt(muT);
            // the expected: the source's contrast at this mu, weighted per channel as at the centre (perChannel)
            const auto W = render::perChannel([muT](double nm) { return render::granContrastMuAt(nm, muT); });
            // a patch 30 Mm across round the point at mu = muT on the x axis; the drawn intensity as planet_picture.cpp draws it (without the spots and the photo)
            const double x0 = std::sqrt(1 - muT * muT);
            double s[3] = {}, s2[3] = {};
            int n = 0;
            const render::GranTime t{1919u, 0.4};
            for (int j = 0; j < 200; j++)
                for (int i = 0; i < 200; i++) {
                    // points on the ball: along the line of sight's foreshortened x and the y, 0.15 Mm apart on the surface
                    const double ang = std::asin(x0) + (i - 100) * 0.15 / render::kSunRadiusMm, y = (j - 100) * 0.15 / render::kSunRadiusMm;
                    const double cy = std::cos(y);
                    const double b[3] = {std::sin(ang) * cy, std::sin(y), std::cos(ang) * cy};
                    const double mu = b[2];
                    const auto Cm = render::granContrastRgbAt(mu);
                    const double g = render::granAt(b, t);
                    for (int c = 0; c < 3; c++) {
                        const double I = (1 + g * Cm[std::size_t(c)]) / 1.0;   // relative to the local mean (the limb law divides out: one mu per patch)
                        s[c] += I; s2[c] += I * I;
                    }
                    n++;
                }
            for (int c = 0; c < 3; c++) {
                const double m = s[c] / n, r = std::sqrt(s2[c] / n - m * m) / m;
                say(std::fabs(C[std::size_t(c)] / W[std::size_t(c)] - 1) < 1e-12 && std::fabs(r / W[std::size_t(c)] - 1) < 0.06 && r < 0.75 * C0[std::size_t(c)],
                    "0.119.0 (b): the rms contrast at mu = " + std::to_string(muT) + ", channel " + std::to_string(c) + ": " + std::to_string(r) + " (source weighted " +
                        std::to_string(W[std::size_t(c)]) + ", disc centre " + std::to_string(C0[std::size_t(c)]) + ")");
            }
        }
        // the shader's interpolation: nodes at the bin centres, linear between, held at the ends
        const auto a = render::granContrastRgbAt(0.0), b = render::granContrastRgbAt(0.075), h = render::granContrastRgbAt(0.1), lo = render::granContrastRgbAt(0.075), hi = render::granContrastRgbAt(0.125);
        check(a[1] == b[1] && std::fabs(h[1] - 0.5 * (lo[1] + hi[1])) < 1e-12, "0.119.0 (b): held below mu = 0.075 (the table's first bin centre), linear between bin centres");
    }
    // ---- (c) differential rotation ----
    {
        check(std::fabs(orbit::sunRotationDegPerDay(0) - 14.381) < 1e-12 && std::fabs(orbit::sunRotationDegPerDay(30) - (14.381 - 2.72 * 0.25)) < 1e-12,
              "0.119.0 (c): Omega(0) = 14.381, Omega(30 deg) = 14.381 - 2.72 / 4 deg/day");
        const orbit::SpotGroup eq{0.0, 100.0, 50}, mid{30.0, 100.0, 50};
        const double jd0 = 2460000.5;
        const orbit::SpotGroup e1 = orbit::spotTurned(eq, jd0, jd0 + 0.5), m1 = orbit::spotTurned(mid, jd0, jd0 + 0.5), m0 = orbit::spotTurned(mid, jd0, jd0);
        // the Carrington frame turns at 14.1844 deg/day (IAU, orbit/spin.cpp): a spot moves by (Omega - 14.1844) x days in Carrington longitude
        say(std::fabs(e1.lonDeg - (100 + 0.5 * (14.381 - orbit::kCarringtonDegPerDay))) < 1e-9 && std::fabs(m1.lonDeg - (100 + 0.5 * (14.381 - 0.68 - orbit::kCarringtonDegPerDay))) < 1e-9 &&
                m0.lonDeg == 100 && m1.latDeg == 30 && m1.area == 50,
            "0.119.0 (c): over half a day the equator's spot moves " + std::to_string(e1.lonDeg - 100) + " deg, the 30 deg one " + std::to_string(m1.lonDeg - 100) + " deg in Carrington longitude");
        const orbit::SpotGroup back = orbit::spotTurned(mid, jd0, jd0 - 0.5);
        check(std::fabs((back.lonDeg - 100) + (m1.lonDeg - 100)) < 1e-9, "0.119.0 (c): backwards in time the same amount the other way");
    }
}
