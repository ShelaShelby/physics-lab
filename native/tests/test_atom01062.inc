// 0.106.2, WRITTEN BEFORE the code (the first two fail on 0.106.1; the third pins hfs.h's documented formula for l > 0).
// (1) alkali.cpp partDensity below the grid's first point: P = P(r0) (r / r0)^(l + 1) and Q = Q(r0) (r / r0)^(l' + 1), l' the small component's l
//     (l - 1 for kappa = +l, j = l - 1/2; l + 1 for kappa = -(l + 1)): the Dirac spinor's lower component has orbital angular momentum l' = 2j - l, and
//     a radial function of orbital l goes as r^(l + 1) at a finite nucleus; as hf.cpp evalPart since 0.102.1.
//     Checked on every part of sodium's and caesium's GRASP levels at r = r0 / 2 and r0 / 10, against the stored first points by hand.
// (2) dirac_cloud.cpp diracStateText: 2j >= 10 printed whole (h 11/2: "6h₁₁/₂"; 0.106.1 gave "6h₁/₂").
// (3) hfs.cpp aConstEV for l > 0 is hfs.h's formula as written: A = alpha^4 m_e c^2 g_I (m_e / m_p) Z^3 / (n^3 j (j + 1) (2l + 1)) (m_r / m_e)^3, with no
//     a_e and no Breit factor (Bethe & Salpeter 1957 sec. 22); for s levels times (1 + a_e) and the Breit factor.
static void testAtom01062() {
    using namespace atom;
    for (const int Z : {11, 55}) {
        long parts = 0, bad = 0;
        double worst = 0;
        for (const AlkLevel& v : alkaliLevels(Z)) {
            const GraspLevel* g = graspLevel(Z, v.n, v.l, v.j2);
            if (!g) continue;
            for (const hf::Subshell& sh : g->atom.sub)
                for (const hf::Part& pt : sh.parts) {
                    if (pt.tabP.empty() || pt.tabQ.empty()) continue;
                    parts++;
                    const int l = sh.l, lq = (l > 0 && pt.j2 == 2 * l - 1) ? l - 1 : l + 1;
                    for (const double f : {0.5, 0.1}) {
                        const double r = f * pt.tabR0, P = pt.tabP.front() * std::pow(f, l + 1), Q = pt.tabQ.front() * std::pow(f, lq + 1);
                        const double want = P * P + Q * Q, got = partDensity(pt, l, r);
                        const double e = want > 0 ? std::fabs(got / want - 1) : std::fabs(got);
                        worst = std::max(worst, e);
                        if (!(e <= 1e-12)) bad++;
                    }
                }
        }
        checkTrue("0.106.2 Z = " + std::to_string(Z) + ": below the grid P^2 + Q^2 with Q ~ r^(l' + 1) (" + std::to_string(parts) + " parts, " + std::to_string(bad) + " off, worst " +
                  sci(worst) + ")", parts > 10 && bad == 0);
    }
    checkStr("0.106.2 Dirac state text 2j = 11", diracStateText(6, 5, 11), "6h₁₁/₂");
    checkStr("0.106.2 Dirac state text 2j = 13", diracStateText(7, 6, 13), "7i₁₃/₂");
    checkStr("0.106.2 Dirac state text 2j = 9 unchanged", diracStateText(5, 4, 9), "5g₉/₂");
    {
        using namespace atom::hfs;
        const int Z = 1, N = 0;
        const Nucleus* nu = find(Z, Z + N);
        checkTrue("0.106.2 hyperfine: hydrogen is in the table", nu != nullptr);
        if (nu) {
            const double gI = nu->mu / (nu->twoI / 2.0), mr = 1 / (1 + 1 / nuclearMassMe(Z, N));
            const auto doc = [&](int n, int l, int twoJ) { const double j = twoJ / 2.0; return std::pow(kAlpha, 4) * kMecEV * gI / kMpOverMe * Z * Z * Z / (double(n) * n * n * j * (j + 1) * (2 * l + 1)) * mr * mr * mr; };
            checkNum("0.106.2 hyperfine: H 2p1/2 A is hfs.h's formula (no a_e, no Breit factor)", aConstEV(Z, N, 2, 1, 1), doc(2, 1, 1), 1e-14);
            checkNum("0.106.2 hyperfine: H 3d5/2 A is hfs.h's formula", aConstEV(Z, N, 3, 2, 5), doc(3, 2, 5), 1e-14);
            checkNum("0.106.2 hyperfine: H 2s A carries (1 + a_e) and the Breit factor", aConstEV(Z, N, 2, 0, 1), doc(2, 0, 1) * (1 + kAe) * relativisticFactorS(Z, 2), 1e-14);
        }
    }
}
