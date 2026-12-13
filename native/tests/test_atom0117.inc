// 0.117.0: the Atom Lab realism job. Written before the fixes; on 0.116.0's behaviour each group below failed (REPORT.md, "Tests run").
// References are typed here from textbooks and conservation rules, never taken from the module under test:
//  - a 2D Gaussian exp(-b^2 / w) has <b^2> = w (the glow under the quark dots must keep it: quark_tomo.h pkGlow);
//  - hydrogen n = 2, second-order perturbation theory of 2s1/2 in a weak field: |<2s 0|z|2p 0>| = 3 a0 (Bethe & Salpeter 1957, the Stark-effect section),
//    the Clebsch-Gordan weights 1/3 (2p1/2) and 2/3 (2p3/2) for m_j = 1/2 (Condon & Shortley 1935), the zero-field levels from dirac.h (Dirac, recoil, Lamb shift);
//  - the diamagnetic term (e^2 B^2 / 8 m_e) r^2 sin^2(theta) = (mu_B B)^2 / (2 E_h) <r^2 sin^2 theta> / a0^2 (atomic units: B^2 / 8 r_perp^2), with
//    <r^2>_nl = (n^2 / 2) (5 n^2 + 1 - 3 l (l + 1)) a0^2 (Bethe & Salpeter eq. 3.26) and <sin^2 theta>_{l, m = l} = 2 (l + 1) / (2 l + 3); 1s: <r^2 sin^2 theta> = 2 a0^2.
//    E_h = 219474.6313632 cm^-1 (CODATA 2022, 2 R_inf).

static void testDensityLook0117() {
    using namespace atom;
    for (const auto& zn : std::vector<std::pair<int, int>>{{6, 6}, {1, 1}, {2, 2}, {8, 8}, {20, 20}, {82, 126}}) {
        AtomLab L; L.nowMs = [] { return 0.0; };
        L.viewW = 1280; L.viewH = 800;
        L.setParam("Z", double(zn.first)); L.setParam("N", double(zn.second));
        L.setParam("style", std::string("Density"));
        L.setParam("zoom", L.zoomForNucleus());
        const NucLook k = L.nucLook();
        checkTrue("Density look: Z = " + std::to_string(zn.first) + ", N = " + std::to_string(zn.second) + " at zoomForNucleus (1280 x 800) draws the charge density (layer " + k.layer +
                  ", nucleon radius " + fmt::fixed(k.rn, 1) + " points)", k.layer == "Nucleus" && k.density);
        L.setParam("zoom", L.zoomForNucleon());
        checkTrue("Density look: Z = " + std::to_string(zn.first) + " at zoomForNucleon draws the nucleons", !L.nucLook().density);
    }
}

static void testGlowMoment0117() {
    using namespace atom;
    // the drawn glow of one Gaussian of width w: the kernel the shader draws, out to the quad's radius R = pkGlowRadius(w); <b^2> = R^2 int d^3 g / int d g
    for (const double w : {0.05, 0.2, 0.42}) {
        const double R = pkGlowRadius(w);
        double num = 0, den = 0;
        const int n = 200000;
        for (int i = 0; i < n; i++) { const double d = (i + 0.5) / n, g = pkGlowKernel(d); num += d * d * d * g; den += d * g; }
        const double ratio = R * R * num / den / w;
        checkNum("nucleon glow: the drawn Gaussian's <b^2> / w for w = " + fmt::fixed(w, 2) + " fm^2 (got " + fmt::fixed(ratio, 5) + ")", ratio, 1.0, 0.005);
        checkTrue("nucleon glow: the kernel is 1 at the centre and 0 at the edge", std::fabs(pkGlowKernel(0) - 1) < 1e-12 && std::fabs(pkGlowKernel(1)) < 1e-12 && pkGlowKernel(1.01) == 0);
    }
}

static void testIsolation0117() {
    using namespace atom;
    for (const auto& zn : std::vector<std::pair<int, int>>{{82, 126}, {101, 157}, {6, 6}}) {
        for (const char* layer : {"Nucleon", "Quarks"}) {
            const NucleonContext f = nucleonContext(layer, 0, 0, zn.first + zn.second), o = nucleonContext(layer, 0, 1, zn.first + zn.second);
            checkTrue(std::string("isolation: ") + layer + ", A = " + std::to_string(zn.first + zn.second) + ": the focused nucleon at full strength", f.glow == 1 && f.dots == 1);
            checkTrue(std::string("isolation: ") + layer + ", A = " + std::to_string(zn.first + zn.second) + ": a neighbour's glow is faint context (<= 0.2) and its dots dimmer still (<= 0.1)",
                      o.glow <= 0.2 && o.glow > 0 && o.dots <= 0.1);
        }
        const NucleonContext none = nucleonContext("Nucleon", -1, 1, zn.first + zn.second), nuc = nucleonContext("Nucleus", 0, 1, zn.first + zn.second);
        checkTrue("isolation: nothing focused, or the whole nucleus in view: every nucleon as before", none.glow == 1 && none.dots == 1 && nuc.glow == 1 && nuc.dots == 1);
    }
    const NucleonContext h = nucleonContext("Nucleon", 0, 0, 1);
    checkTrue("isolation: hydrogen-1 (one nucleon) unchanged", h.glow == 1 && h.dots == 1);
}

static void testInfoPlate0117() {
    using namespace atom;
    const auto any = [](const std::vector<std::string>& v, const std::string& w) { for (const std::string& l : v) if (l.find(w) != std::string::npos) return true; return false; };
    {
        AtomLab L; L.nowMs = [] { return 0.0; };
        L.setParam("view", std::string("Cloud 3D")); L.setParam("Z", 82.0); L.setParam("N", 126.0); L.setParam("elec", std::string("All"));
        checkTrue("info: lead-208 with every electron is a many-electron atom", L.manyOn());
        L.ensureNucleus();
        L.s.layer = "Nucleon"; L.s.focus = 0;
        const std::vector<std::string> v = L.infoBody();
        checkTrue("info: Pb-208, Electrons All, Nucleon zoom: the nucleon header", any(v, "zoomed into one nucleon"));
        checkTrue("info: Pb-208, Electrons All, Nucleon zoom: the proton or neutron line", any(v, "proton: up + up + down") || any(v, "neutron: up + down + down"));
        checkTrue("info: Pb-208, Electrons All, Nucleon zoom: not the whole-atom electron header", !any(v, "neutral atom, 82 electrons"));
        L.s.layer = "Atom"; L.s.focus = -1;
        checkTrue("info: Pb-208, Electrons All, atom zoom: the electron header stays", any(L.infoBody(), "neutral atom, 82 electrons"));
    }
    for (int N : {0, 1}) {
        AtomLab L; L.nowMs = [] { return 0.0; };
        L.setParam("view", std::string("Cloud 3D")); L.setParam("Z", 1.0); L.setParam("N", double(N));
        L.ensureNucleus();
        L.s.layer = "Nucleon"; L.s.focus = 0;
        const std::vector<std::string> v = L.infoBody();
        checkTrue("info: H-" + std::to_string(1 + N) + " at Nucleon zoom: no electron wave-phase line", !any(v, "ψ"));
        L.s.layer = "Atom"; L.s.focus = -1;
        checkTrue("info: H-" + std::to_string(1 + N) + " at atom zoom: the wave-phase line is there", any(L.infoBody(), "ψ"));
    }
    {   // the proton's rest-frame exponential is frame dependent too (Miller 2007: only the transverse density is frame-free)
        AtomLab L; L.nowMs = [] { return 0.0; };
        L.setParam("Z", 1.0); L.setParam("N", 0.0); L.ensureNucleus(); L.s.layer = "Nucleon"; L.s.focus = 0; L.s.more = true;
        bool ok = false;
        for (const std::string& l : L.infoBody()) if (l.rfind("proton: 938.272", 0) == 0 && l.find("frame") != std::string::npos) ok = true;
        checkTrue("info: the proton's More info line says its rest-frame density is frame dependent", ok);
    }
}

static void testStarkFine0117() {
    namespace st = atom::stark;
    const double mu = st::reducedMassH();
    const double kHartreeCm = 219474.6313632;                        // CODATA 2022 (2 R_inf)
    // the zero-field levels of n = 2 in the module's own form, against dirac.h directly
    const double e2s = st::fineOffsetAu(2, 0, 1, 0), e2p1 = st::fineOffsetAu(2, 1, 1, 0), e2p3 = st::fineOffsetAu(2, 1, 3, 0);
    std::printf("  Stark fine: 2s1/2 - 2p1/2 %.6f cm^-1 (Lamb shift), 2p3/2 - 2s1/2 %.6f cm^-1\n", (e2s - e2p1) * kHartreeCm, (e2p3 - e2s) * kHartreeCm);
    checkTrue("Stark fine: 2s1/2 above 2p1/2 by the Lamb shift (about 0.035 cm^-1)", (e2s - e2p1) * kHartreeCm > 0.030 && (e2s - e2p1) * kHartreeCm < 0.040);
    checkTrue("Stark fine: 2p3/2 above 2s1/2 (about 0.33 cm^-1)", (e2p3 - e2s) * kHartreeCm > 0.30 && (e2p3 - e2s) * kHartreeCm < 0.37);
    // weak field: 2s1/2 (m_j = 1/2) is the middle of the three m_j = 1/2 levels of n = 2; second-order perturbation theory
    const auto at = [&](double F) { return st::fineLevelsAu(2, 1, F, mu, 0); };
    const std::vector<double> z0 = at(0);
    checkTrue("Stark fine: n = 2, m_j = 1/2 has three levels", z0.size() == 3);
    if (z0.size() == 3) {
        checkNum("Stark fine: at F = 0 the middle level is 2s1/2", z0[1], e2s, 1e-12, 1e-15);
        for (const double F : {1e-10, 1e-9, 4e-9}) {
            const double f = F / mu;                                  // the field term is (F / mu) z, z in a0 (stark.h energyAu)
            const double pt = f * f * (9.0 / 3 / (e2s - e2p1) + 9.0 * 2 / 3 / (e2s - e2p3)) - 84.0 * F * F / (mu * mu * mu);   // + the other n's mean (secondAu of (1,0,0) and (0,1,0))
            const double got = at(F)[1] - z0[1];
            checkNum("Stark fine: 2s1/2 shifts with the square of the field at F = " + fmt::fixed(F * 1e9, 1) + "e-9 au (second-order perturbation theory with the Lamb shift)", got, pt, 2e-3);
        }
        // strong field: the linear Stark effect comes back, slope 3 / mu for the top level of n = 2 (the parabolic state (1, 0, 0))
        const double F1 = 2e-4, F2 = 3e-4;
        const std::vector<double> a = at(F1), b = at(F2);
        st::Par top; top.n = 2; top.n1 = 1; top.n2 = 0; top.m = 0;
        const double want = (st::energyAu(top, F2, mu) - st::energyAu(top, F1, mu)) / (F2 - F1), got = (b[2] - a[2]) / (F2 - F1);
        checkNum("Stark fine: far above the fine structure the top level's slope is the linear Stark slope 3 n k / 2 (with the second-order term)", got, want, 1e-3);
    }
    // the whole manifold: 2 n^2 levels, and at F = 0 each n's levels are the fine-structure levels with their 2j + 1 sublevels
    for (int n = 1; n <= 5; n++) {
        std::size_t cnt = 0;
        for (int mj2 = 1; mj2 <= 2 * n - 1; mj2 += 2) cnt += 2 * st::fineLevelsAu(n, mj2, 1e-6, mu, 0).size();   // m_j and -m_j alike
        checkTrue("Stark fine: n = " + std::to_string(n) + " has 2 n^2 levels", cnt == std::size_t(2 * n * n));
    }
    checkTrue("Stark fine: the limits text names the fine structure and the Lamb shift", st::limitsText().find("Lamb shift") != std::string::npos);
}

static void testZeemanDia0117() {
    namespace zm = atom::zeeman;
    const double kHartreeCm = 219474.6313632;                        // CODATA 2022 (2 R_inf)
    const double gs = zm::gsCodata();
    for (const double B : {30.0, 100.0}) {
        const double b = B * zm::lorentzCmPerT(), k = b * b / (2 * kHartreeCm);   // (mu_B B)^2 / (2 E_h), cm^-1 per a0^2
        {   // 1s: <r^2 sin^2 theta> = 2 a0^2; the two sublevels' mean moves by it, their difference stays linear
            const zm::Term t = zm::termOneElectron(1, 0, 1, 0);
            const std::vector<zm::Sub> s0 = zm::sublevels(t, 0, gs), s = zm::sublevels(t, B, gs);
            if (s.size() == 2 && s0.size() == 2)
                checkNum("Zeeman diamagnetic: hydrogen 1s at " + fmt::fixed(B, 0) + " T moves up by (mu_B B)^2 / (2 E_h) x 2 a0^2", 0.5 * (s[0].cm + s[1].cm) - s0[0].cm, 2 * k, 1e-6);
            else checkTrue("Zeeman diamagnetic: 1s has two sublevels", false);
        }
        for (int n = 2; n <= 5; n++) {   // the stretched states M = +-(l + 1/2) of l = n - 1: unmixed, so their mean is E_J + the diamagnetic shift exactly
            const int l = n - 1;
            const zm::Term t = zm::termOneElectron(1, 0, n, l);
            const std::vector<zm::Sub> s0 = zm::sublevels(t, 0, gs), s = zm::sublevels(t, B, gs);
            double eJ = NAN, up = NAN, dn = NAN;
            for (const zm::Sub& q : s0) if (q.J2 == 2 * l + 1) eJ = q.cm;
            for (const zm::Sub& q : s) { if (q.M2 == 2 * l + 1) up = q.cm; if (q.M2 == -(2 * l + 1)) dn = q.cm; }
            const double r2 = 0.5 * n * n * (5.0 * n * n + 1 - 3.0 * l * (l + 1)), sin2 = 2.0 * (l + 1) / (2 * l + 3);
            checkNum("Zeeman diamagnetic: hydrogen n = " + std::to_string(n) + ", l = " + std::to_string(l) + " stretched states at " + fmt::fixed(B, 0) + " T: <r^2> " + fmt::fixed(r2, 0) + " a0^2 x <sin^2> " + fmt::fixed(sin2, 3),
                     0.5 * (up + dn) - eJ, k * r2 * sin2, 1e-6);
        }
    }
    checkTrue("Zeeman: the limits text says the diamagnetic term is in for one electron", zm::limitsText(1, 0, 0).find("diamagnetic") != std::string::npos &&
              zm::limitsText(1, 0, 0).find("no diamagnetic") == std::string::npos);
}

static void testAtom0117() {
    testDensityLook0117();
    testGlowMoment0117();
    testIsolation0117();
    testInfoPlate0117();
    testStarkFine0117();
    testZeemanDia0117();
}
