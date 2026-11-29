// 0.99.4: Atom Lab fixes. Written before the code; every check here failed on 0.99.3 (or did not compile there: wsSampleRmax, nucleusChance, starkMu are new).
// The references are independent of the code they check:
//  - the 90 % outline: the lab's exact density (atom::density) and the CPU's own contour (outlineSlice);
//  - Cloud 3D Glow: a dot in front and its mirror image behind, of equal density, must weigh the same;
//  - the nucleus line: |psi(0)|^2 = Z^3 / (pi n^3) times the s part of a parabolic state, |<n 0 0|n n1 n2 0>|^2 = 1 / n (the Clebsch-Gordan coefficient
//    <j m1; j -m1|0 0> = (-1)^(j - m1) / sqrt(2 j + 1) with 2 j + 1 = n: Bethe & Salpeter, section 6; Landau & Lifshitz QM, section 37), and for the Dirac state the
//    sampler's own table (diracCdf, another code path) and the power law r^(2 gamma) of P^2 + Q^2 near 0 (BLP section 36: P, Q ~ r^gamma);
//  - the deuteron: CODATA 2022 m_d / m_e = 3670.482 967 655(63) (https://physics.nist.gov/cgi-bin/cuu/Value?mdsme, "Source: 2022 CODATA", read 2026-11-29).

static void testOutlineSixCoefficients0994() {
    // 1. the description the GPU gets holds every Laguerre coefficient: 5s (5), 6s (6), 6p (5), 5p (4 + 0), 6d (4)
    const int orbs[] = {orbIndex("5s"), orbIndex("6s"), orbIndex("6p|z"), orbIndex("5p|x"), orbIndex("6d|z2")};
    // The tolerance is vk_compare's for the GPU's planes: 2e-4 relative above 0.1 % of the largest value, 2e-6 of the largest elsewhere. The coefficients are floats, and near a
    // radial node the polynomial's terms cancel, so a relative 1e-6 is not reached there (measured 3.2e-5). A coefficient left out is an error of order 1.
    bool desc = true; double worst = 0;
    for (const int orb : orbs) {
        const render::OutlineDensity d = outlineDensityOf(orb);
        std::vector<std::array<double, 3>> pts;
        double top = 0;
        for (int k = 0; k < 40; k++) {
            const double s = 1 + k % 7, x = 2.1 * std::sin(1.3 * k + 0.2) * s, y = 1.7 * std::cos(0.7 * k) * s, z = 2.3 * std::sin(2.1 * k + 1) * s;
            pts.push_back({x, y, z}); top = std::max(top, density(orb, 1, x, y, z));
        }
        for (const auto& q : pts) {
            const double a = descDensity(d, q[0], q[1], q[2]), b = density(orb, 1, q[0], q[1], q[2]);
            if (b > 1e-3 * top) { worst = std::max(worst, std::fabs(a - b) / b); desc = desc && std::fabs(a - b) <= 2e-4 * b; }
            else desc = desc && std::fabs(a - b) <= 2e-6 * top;
        }
    }
    std::printf("outline 0.99.4: the GPU's description of 5s, 6s, 6p z, 5p x, 6d z2 against the lab's density: worst relative difference %.2e\n", worst);
    checkTrue("outline 0.99.4: the description handed to the GPU gives the lab's density for 5s, 6s, 6p, 5p and 6d (all n - l Laguerre coefficients; vk_compare's float bounds)", desc);
    // 2. the Slice's 90 % contour made from the kernel's density (its C++ twin, in float as the GPU) equals the CPU's contour, for 5s, 6s, 6p in both planes and three cuts
    bool same = true; long worstSeg = 0; int filled = 0;
    for (const int orb : {orbIndex("5s"), orbIndex("6s"), orbIndex("6p|z")}) {
        const Outline& O = outlineOf(orb);
        const render::OutlineDensity d = outlineDensityOf(orb);
        const int n = 200;
        const double h = 2 * O.half / n;
        for (const bool hz : {false, true})
            for (const double off : {0.0, 0.3 * O.rmax, -0.6 * O.rmax}) {                 // (inside the region's reach, so every plane has a contour)
                std::vector<float> v(std::size_t(n) * n);
                for (int b = 0; b < n; b++) for (int a = 0; a < n; a++) {
                    const double u = -O.half + (a + 0.5) * h, w = -O.half + (b + 0.5) * h;
                    v[std::size_t(b) * n + a] = float(hz ? descDensity(d, u, w, off) : descDensity(d, u, off, w));
                }
                const std::vector<OutSeg2> g = outlineSliceFromValues(O, v), c = outlineSlice(orb, hz, off);
                const long dn = std::labs(long(g.size()) - long(c.size()));
                worstSeg = std::max(worstSeg, dn);
                same = same && c.empty() == g.empty() && dn <= 2;
                filled += c.empty() ? 0 : 1;
            }
    }
    std::printf("outline 0.99.4: Slice contour from the kernel's density against the CPU's (5s, 6s, 6p z; 2 planes x 3 cuts): largest difference in segments %ld\n", worstSeg);
    // every plane crosses the region except 6p z's horizontal plane z = 0, its nodal plane (17 of 18)
    checkTrue("outline 0.99.4: the GPU-path Slice contour of 5s, 6s and 6p equals the CPU's outlineSlice (segment counts within 2: a cell within rounding of the level; 17 of 18 planes have a contour)", same && filled == 17);
    // 3. outlineReady sends 5s and 6s to the GPU (until 0.99.3 they fell back to the CPU there)
    OcFake fake; fake.delay = 1000;
    clearOutlineCache(); setOutlineCompute(&fake);
    const bool gpu5s = outlineReady(orbIndex("5s"), true) == nullptr, gpu6p = outlineReady(orbIndex("6p|z"), true) == nullptr;
    const int calls = fake.gridCalls;
    clearOutlineCache(); setOutlineCompute(nullptr);
    checkTrue("outline 0.99.4: the first use of the 5s and 6p outlines starts a GPU job (two grid jobs), not the CPU's pass", gpu5s && gpu6p && calls == 2);
}

static void testGlowDepth0994() {
    // camera along -y (ca = 1, sa = 0, cb = 1, sb = 0: depth = y): the dot at y = -d is in front, y = +d behind, both on the picture's centre
    const CloudCamera cam{400, 300, 1e10, 1, 0, 1, 0, 2e-10};
    for (const double dd : {0.5e-10, 1.5e-10}) {
        const float pts[6] = {0, float(-dd), 0, 0, float(dd), 0};
        const unsigned char grp[2] = {0, 0};
        std::vector<GlowDot> out;
        glowDotsNear(pts, 2, grp, cam, 400, 300, out);
        const bool ok = out.size() == 2 && out[0].r == out[1].r && out[0].wt == out[1].wt;
        std::printf("Cloud 3D glow 0.99.4: front dot r %.3f wt %.3f, back dot r %.3f wt %.3f (depth +-%.2f of the radius)\n", out.size() > 0 ? out[0].r : -1.f, out.size() > 0 ? out[0].wt : -1.f,
                    out.size() > 1 ? out[1].r : -1.f, out.size() > 1 ? out[1].wt : -1.f, dd / cam.ext);
        checkTrue("Cloud 3D glow 0.99.4: a dot in front and its mirror image behind have the same radius and weight (no depth bias; was 4 x the weight, 9 x the flux at the ends)", ok);
    }
}

static void testNucleusLine0994() {
    auto lab = [](int Z, const char* view, const char* orb) {
        AtomLab L; L.nowMs = [] { return 0.0; }; L.p = AtomParams(); L.p.elec = "Hydrogen-like"; L.restart();
        L.setParam("view", std::string(view)); L.setParam("Z", double(Z)); L.setParam("orb", std::string(orb)); L.setParam("zoom", 2.0);
        L.s.more = true;
        return L;
    };
    auto all = [](AtomLab& L) { L.setParam("zoom", 2.0); L.s.more = true; std::string s; for (const std::string& l : L.info()) s += l + "\n"; return s; };   // (after the settings: a new state may reset them)
    // Dirac 2p1/2 of uranium: P and Q go as r^gamma with gamma = sqrt(1 - (Z alpha)^2) < 1, so the density at r -> 0 is not 0
    {
        AtomLab L = lab(92, "Cloud", "2p"); L.setParam("hrel", std::string("Dirac")); L.setParam("hj", std::string("l - 1/2"));
        const std::string t = all(L);
        int kind = -1;
        const double P = L.nucleusChance(&kind), R = L.nucRA0() / L.lenScale();
        const double cdf = diracCdf(92, 2, 1, R), g = diracGamma(92, 1), lim = diracRadialDensity(92, 2, 1, R) * R / (2 * g + 1);
        std::printf("nucleus 0.99.4: U91+ 2p1/2 inside R = %.4e a0: %.6e (sampler's table %.6e, power law %.6e)\n", R, P, cdf, lim);
        checkTrue("nucleus 0.99.4: U91+ 2p1/2 (Dirac) gives a chance inside the nucleus, not 'density 0'", L.diracCloudOn() && kind == 1 && t.find(kNucPrefix) != std::string::npos && t.find("density at the nucleus: 0") == std::string::npos);
        checkTrue("nucleus 0.99.4: U91+ 2p1/2's chance inside the nucleus is the sampler's table at R (1e-3) and the r^(2 gamma) power law (2 %)", P > 0 && std::fabs(P / cdf - 1) < 1e-3 && std::fabs(P / lim - 1) < 0.02);
        L.setParam("hj", std::string("l + 1/2"));
        checkTrue("nucleus 0.99.4: U91+ 2p3/2 (|kappa| = 2) still says density 0 at the nucleus", std::isnan(L.nucleusChance()) && all(L).find("density at the nucleus: 0") != std::string::npos);
    }
    // the Dirac 1s of hydrogen is the non-relativistic one: 4/3 (R / n)^3 to (Z alpha)^2
    {
        AtomLab L = lab(1, "Cloud", "1s"); L.setParam("hrel", std::string("Dirac"));
        const double R = L.nucRA0() / L.lenScale(), want = 4.0 / 3 * R * R * R;
        checkNum("nucleus 0.99.4: H 1s (Dirac) chance inside the nucleus is the non-relativistic 4/3 R^3 (to 1e-3)", L.nucleusChance(), want, 1e-3);
    }
    // Stark: (1, 0, 0) of n = 2 on 2p: m = 0, its s part is 1 / n of it
    {
        AtomLab L = lab(1, "Cloud", "2p"); L.setParam("pstate", std::string("1 0 0"));
        const std::string t = all(L);
        int kind = -1;
        const double P = L.nucleusChance(&kind), R = L.nucRA0() / L.lenScale(), want = (1.0 / 2) * (1 / (kPi * 8)) * 4.0 / 3 * kPi * R * R * R;
        std::printf("nucleus 0.99.4: Stark (1, 0, 0) of n = 2: %.6e, (1/n) Z^3/(pi n^3) (4 pi/3) R^3 = %.6e\n", P, want);
        checkTrue("nucleus 0.99.4: the parabolic state (1, 0, 0) of n = 2 on 2p gives a chance inside the nucleus, not 'density 0'", L.starkCloudOn() && kind == 2 && t.find(kNucPrefix) != std::string::npos && t.find("density at the nucleus: 0") == std::string::npos);
        checkNum("nucleus 0.99.4: Stark (1, 0, 0): |psi(0)|^2 V = (1/n) |psi_2s(0)|^2 V", P, want, 1e-10);
        AtomLab M = lab(1, "Cloud", "2s"); M.setParam("pstate", std::string("0 0 1"));
        checkTrue("nucleus 0.99.4: the parabolic state (0, 0, 1) of n = 2 on 2s (m = 1) says density 0 at the nucleus", M.starkCloudOn() && std::isnan(M.nucleusChance()) && all(M).find("density at the nucleus: 0") != std::string::npos);
    }
}

static void testSmallFixes0994() {
    namespace st = atom::stark;
    // psiPar on the -z axis where z^2 underflows (r = 0, r + z < 0): finite for odd |m|
    {
        bool fin = true;
        for (const st::Par& s : {st::Par{2, 0, 0, 1}, st::Par{4, 0, 0, 3}, st::Par{4, 1, 0, -1}}) {
            const st::ParSampler ps = st::parSampler(s);
            for (const double z : {-1e-170, -1e-200, -2.5}) { const std::complex<double> v = st::psiPar(ps, 0, 0, z); fin = fin && std::isfinite(v.real()) && std::isfinite(v.imag()); }
        }
        checkTrue("stark 0.99.4: psiPar is finite on the -z axis for odd |m| (also where z^2 underflows to 0)", fin);
    }
    // Woods-Saxon: the trial radius reaches 9 a + 1 fm past the surface in every direction, at the largest prolate and oblate beta2 the lab takes and for the old rule
    {
        const double a = kWsDiffuseFm, R = 7.1;
        bool cover = true;
        for (const double beta : {0.0, 0.3, kShapeBetaLimit, -0.3})
            for (const bool ns : {true, false}) {
                const double Rmax = wsSampleRmax(R, a, beta, ns);
                for (int k = 0; k <= 200; k++) {
                    const double u = -1 + k / 100.0, Rth = ns ? R * shapeRadiusFactor(beta, u) : R * (1 + beta * 0.3154 * (3 * u * u - 1));
                    cover = cover && Rmax - Rth >= 9 * a + 1 - 1e-12;
                }
            }
        checkTrue("nucleus 0.99.4: Woods-Saxon trial points reach 9 a + 1 fm past the surface at the poles of a prolate shape (beta2 to 0.6) and everywhere else", cover && wsSampleRmax(R, a, 0, true) == R + 9 * a + 1);
    }
    // deuterium in the field: its own reduced mass
    {
        AtomLab H; H.nowMs = [] { return 0.0; }; H.p = oneParams(); H.restart(); H.setParam("Z", 1.0); H.setParam("N", 0.0);
        AtomLab D; D.nowMs = [] { return 0.0; }; D.p = oneParams(); D.restart(); D.setParam("Z", 1.0); D.setParam("N", 1.0);
        const double muD = 1 / (1 + 1 / 3670.482967655);     // CODATA 2022 m_d / m_e (header)
        // The lab's nuclear mass (nuclearMassMe) takes the binding energy from kBeaLines, whole keV per nucleon: for the deuteron 1112 keV against AME2020's 1112.2831 keV
        // (ame.h), so its mass is 0.57 keV (1.1e-3 m_e) high and mu 8.2e-11 high. The tolerance is that rounding's bound: 0.5 keV x A / (m_e c^2 M) = 1.5e-10. (REPORT.md, ROADMAP.md)
        std::printf("stark 0.99.4: mu(D) = %.12f (CODATA m_d/m_e: %.12f), mu(H) = %.12f\n", D.starkMu(), muD, H.starkMu());
        checkTrue("stark 0.99.4: deuterium (Z = 1, N = 1) has the electric field", D.starkOk() && D.p.N == 1);
        checkNum("stark 0.99.4: deuterium's reduced mass is CODATA 2022's m_d / (m_e + m_d) (to the binding table's 1 keV rounding, 1.5e-10)", D.starkMu(), muD, 1.5e-10);
        checkNum("stark 0.99.4: deuterium's reduced mass is the one its cloud's lengths use (1 / lenScale)", D.starkMu(), 1 / D.lenScale(), 1e-15);
        checkNum("stark 0.99.4: hydrogen-1's is stark::reducedMassH() as before", H.starkMu(), st::reducedMassH(), 1e-12);
        checkNum("stark 0.99.4: the field slider's top scales as mu^2 (deuterium over hydrogen)", D.starkTopVm() / H.starkTopVm(), (muD / st::reducedMassH()) * (muD / st::reducedMassH()), 3e-10);
    }
    // the n = 3 fine-structure gap row of the Dirac levels (no Lamb shift for n = 3): the difference of the rows' own levels, recoil term included
    {
        const std::vector<std::string> rows = diracLevelRows(1, 0);
        double got = -1;
        for (const std::string& r : rows) if (r.rfind("n = 3 gap", 0) == 0) { const std::size_t k = r.rfind(" ("); if (k != std::string::npos) got = std::atof(r.c_str() + k + 2); }   // "... µeV (4.323 GHz)"
        const double want = (diracEV(1, 0, 3, 5) - diracEV(1, 0, 3, 1)) / kPlanckEVs * 1e-9, old = (diracCorrectionEV(1, 3, 5) - diracCorrectionEV(1, 3, 1)) / kPlanckEVs * 1e-9;
        std::printf("dirac 0.99.4: H n = 3 gap row %.6g GHz, the levels' difference %.6g GHz (without recoil %.6g GHz)\n", got, want, old);
        const double halfDigit = 0.5 * std::pow(10.0, std::floor(std::log10(want)) - 3) * (1 + 1e-9);   // the row prints 4 significant digits
        checkTrue("dirac 0.99.4: the n = 3 gap row is the difference of the Dirac levels with recoil (to half its 4th digit; without the recoil it is 2.4e-3 GHz off)", got > 0 && std::fabs(got - want) <= halfDigit);
    }
}

static void testAtom0994() {
    testOutlineSixCoefficients0994();
    testGlowDepth0994();
    testNucleusLine0994();
    testSmallFixes0994();
}
