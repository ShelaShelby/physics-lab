// 0.101.3, written before the fixes (each part fails on 0.101.2). Independent references only:
//  Part A, the aligned GRASP2018 Slice. A dot on the plane through the centre (the z axis in it) has the joint density ~ D_0(r) / r x w(r, cos phi), w = 1 + sum_k (D_k / D_0) P_k
//    (the whole atom's electron density rho = D_0 / (4 pi r^2) w(r, theta); the plane's area element r dr dphi). Its radial marginal is D_0(r) / r x c(r), c(r) = 1 + sum_k (D_k / D_0)
//    <P_k>, with <P_k> the mean of P_k(cos phi) round the circle (summed numerically here, not by the sampler's own rejection). The dots' radii are compared with that in bins (chi-squared,
//    the p-value from the regularised incomplete gamma function as test_atom078.inc). Until 0.101.2 a dot was kept with odds w / B(r), B(r) the bound at its own radius, so the
//    aligned outer shell (large B) came out too faint against the round core (small B).
//  Part B, the camera in a jump: a level atom's jump is between level indices (jumpLevels), not orbitals() indices; with many electrons the fit is the many-electron cloud's size
//    (sizeM), never kExt[orbitals()[level].n] / Z; one electron in Fixed scale fits the bigger of the reference and the level (fitSizeOne) after and during a jump.
//  Part C, the Dirac cloud's jump pattern: the textbook E1 branching of |l j m = +j> to every m' of |l' j'> (Wigner-Eckart: (2j + 1) (j' 1 j; -m' q m)^2) and each q's own pattern about z
//    (q = 0: 3 sin^2 / (8 pi); q = +-1: 3 (1 + cos^2) / (16 pi), Jackson sect. 9.2). Known values: s1/2 -> p3/2 from m = 1/2: 1/2, 1/3, 1/6 to m' = 3/2, 1/2, -1/2 (the Clebsch-Gordan
//    squares of the D2 line: 1, 2/3, 1/3 over their sum 2); s1/2 -> p1/2: 1/3 (q = 0) and 2/3 (q = -1) with the sum p = 1 / (4 pi) exactly (isotropic); a stretched p3/2 (m = 3/2) -> s1/2:
//    q = -1 only. The round state is isotropic.
#include "atom/photon_pattern.h"

static double gammaQ01013(double a, double x) {   // the regularised upper incomplete gamma function Q(a, x) (Numerical Recipes 3rd ed. sect. 6.2)
    const double gln = std::lgamma(a);
    if (x < a + 1) {
        double ap = a, sum = 1 / a, del = sum;
        for (int n = 0; n < 1000; n++) { ap += 1; del *= x / ap; sum += del; if (std::fabs(del) < std::fabs(sum) * 1e-15) break; }
        return 1 - sum * std::exp(-x + a * std::log(x) - gln);
    }
    double b = x + 1 - a, c = 1 / 1e-300, d = 1 / b, h = d;
    for (int i = 1; i < 1000; i++) {
        const double an = -i * (i - a);
        b += 2; d = an * d + b; if (std::fabs(d) < 1e-300) d = 1e-300; c = b + an / c; if (std::fabs(c) < 1e-300) c = 1e-300;
        d = 1 / d; const double del = d * c; h *= del; if (std::fabs(del - 1) < 1e-15) break;
    }
    return std::exp(-x + a * std::log(x) - gln) * h;
}

// the expected shares of the dots over the radial bins `edge` (bohr), from a radial density f(r) per bohr: the integral of f in each bin (Simpson on 200 points)
static std::vector<double> binShares01013(const std::vector<double>& edge, const std::function<double(double)>& f) {
    std::vector<double> out;
    double tot = 0;
    for (std::size_t b = 0; b + 1 < edge.size(); b++) {
        const int n = 200; const double h = (edge[b + 1] - edge[b]) / n;
        double s = f(edge[b]) + f(edge[b + 1]);
        for (int i = 1; i < n; i++) s += f(edge[b] + h * i) * (i % 2 ? 4 : 2);
        out.push_back(s * h / 3); tot += out.back();
    }
    for (double& v : out) v /= tot;
    return out;
}
// chi-squared of the dots' radii against the expected shares, over the bins that expect at least 10 dots; the p-value
static double chiP01013(const std::vector<std::array<double, 3>>& pts, const std::vector<double>& edge, const std::vector<double>& share, double& chi2, int& dof) {
    std::vector<double> cnt(share.size(), 0);
    long inside = 0;
    for (const auto& q : pts) {
        const double r = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        for (std::size_t b = 0; b < share.size(); b++) if (r >= edge[b] && r < edge[b + 1]) { cnt[b]++; inside++; break; }
    }
    chi2 = 0; dof = -1;
    for (std::size_t b = 0; b < share.size(); b++) {
        const double e = share[b] * double(inside);
        if (e < 10) continue;
        chi2 += (cnt[b] - e) * (cnt[b] - e) / e; dof++;
    }
    return dof > 0 ? gammaQ01013(0.5 * dof, 0.5 * chi2) : 0;
}

static void testGraspSlice01013() {
    using namespace atom;
    struct Case { int Z; const char* name; int n, l, level; };
    for (const Case c : {Case{11, "Na 3d (J = 5/2)", 3, 2, -1}, Case{11, "Na 3p (J = 3/2)", 3, 1, -1}, Case{12, "Mg 3s3p 1P1", 0, 0, -2}}) {
        AtomLab L; L.nowMs = [] { return 0.0; }; L.p = AtomParams(); L.reducedMotion = true; L.restart();
        L.setParam("view", std::string("Slice")); L.setParam("Z", double(c.Z)); L.setParam("elec", std::string("All")); L.setParam("cut", 0.0); L.setParam("cutAxis", std::string("Vertical"));
        int level = c.level;
        if (level == -2) {   // the level 3s.3p 1P* J = 1, as test_atom0473.inc finds it
            for (int i = 0; i < int(jumpLevels(12).size()); i++) { const JLevel& q = jumpLevels(12)[std::size_t(i)]; if (q.conf == "3s.3p" && q.term == "1P*" && q.j2 == 2) level = i; }
        }
        const bool placed = level >= 0 ? L.placeLevel(level) : L.placeValence(c.n, c.l);
        const hf::Atom* a = L.manyAtom();
        const GraspLevel* g = a ? graspOfAtom(a) : nullptr;
        checkTrue(std::string("0.101.3 Slice ") + c.name + ": a GRASP level with an aligned state (k > 0 terms), the plane holds the z axis", placed && g && !g->ks.empty() && L.sliceAxisForTests() != 2 && std::fabs(L.sliceOffNowForTests()) < 1e-12);
        if (!(placed && g && !g->ks.empty())) continue;
        // <P_k> round the circle, summed over 3600 angles
        std::vector<double> pk(g->ks.size());
        for (std::size_t i = 0; i < g->ks.size(); i++) {
            double s = 0;
            for (int t = 0; t < 3600; t++) { const double cz = std::cos(2 * 3.14159265358979323846 * (t + 0.5) / 3600); double p0 = 1, p1 = cz; for (int k = 2; k <= g->ks[i]; k++) { const double p2 = ((2 * k - 1) * cz * p1 - (k - 1) * p0) / k; p0 = p1; p1 = p2; } s += p1; }
            pk[i] = s / 3600;
        }
        const auto f = [&](double r) { const double d0 = hf::totalRadial(g->atom, r); double cc = 1; for (std::size_t i = 0; i < g->ks.size(); i++) cc += graspDk(*g, i, r) / d0 * pk[i]; return d0 / r * cc; };
        std::vector<double> edge;
        for (int i = 0; i <= 28; i++) edge.push_back(0.05 * std::pow(300.0 / 0.05, i / 28.0));
        const std::vector<double> share = binShares01013(edge, f);
        // (the whole atom: the outer shell's share of the dots is small, so many dots are needed for the shell's bins to count)
        std::vector<std::array<double, 3>> pts;
        const long failed = L.sliceDotsFor(400000, 101301u, false, pts);
        double chi2 = 0; int dof = 0;
        const double pv = chiP01013(pts, edge, share, chi2, dof);
        std::printf("  0.101.3 Slice %s: %zu dots (%ld failed), chi-squared %.1f for %d degrees of freedom, p = %.4f\n", c.name, pts.size(), failed, chi2, dof, pv);
        checkTrue(std::string("0.101.3 Slice ") + c.name + ": the dots' radii follow the aligned density D_0 / r (1 + sum D_k / D_0 <P_k>) (chi-squared p > 0.001)", pts.size() > 390000 && pv > 0.001);
        // the outer electron alone: its own radial density f_v(r) x c(r) with the same c (a_k from the whole atom's multipoles: the limit the app says)
        const int vi = [&] { for (std::size_t i = a->sub.size(); i-- > 0;) if (a->sub[i].occ == 1) return int(i); return -1; }();
        if (c.level == -1 && vi >= 0) {   // (one outer subshell: the alkalis; a level atom's outer set is several subshells)
            L.setParam("sdots", std::string("Outer electron alone"));
            const auto fa = [&](double r) { const double d0 = hf::totalRadial(g->atom, r); double cc = 1; for (std::size_t i = 0; i < g->ks.size(); i++) cc += graspDk(*g, i, r) / d0 * pk[i]; return hf::radialDensity(a->sub[std::size_t(vi)], r) / r * cc; };
            const std::vector<double> sa = binShares01013(edge, fa);
            std::vector<std::array<double, 3>> pa;
            L.sliceDotsFor(100000, 101302u, true, pa);
            double c2 = 0; int df = 0;
            const double p2 = chiP01013(pa, edge, sa, c2, df);
            std::printf("  0.101.3 Slice %s, Outer electron alone: %zu dots, chi-squared %.1f for %d degrees of freedom, p = %.4f\n", c.name, pa.size(), c2, df, p2);
            checkTrue(std::string("0.101.3 Slice ") + c.name + ", Outer electron alone: its radii follow its own density times the same aligned factor, with no ring where the bound is small (p > 0.001)", pa.size() > 99000 && p2 > 0.001);
        }
    }
}

static void testJumpFit01013() {
    using namespace atom;
    // a level atom (magnesium): a jump whose level index is past the end of orbitals() fits the many-electron cloud
    {   AtomLab L; L.nowMs = [] { return 0.0; }; L.p = AtomParams(); L.restart(); L.setParam("view", std::string("Cloud 3D")); L.setParam("Z", 12.0);
        const int nOrb = int(orbitals().size());
        // a line with a level index past the end of orbitals(), where one exists (Mg's levels end below it; the test then takes Mg's first offered line, which the old fit
        // also got wrong: kExt[orbitals()[level].n] / Z, hydrogenic, instead of the many-electron cloud)
        int line = -1;
        for (int i = 0; i < int(jumpLines(12).size()) && line < 0; i++) if (jumpOffered(12, i)) line = i;
        checkTrue("0.101.3 magnesium: an offered line to test with (" + std::to_string(nOrb) + " orbitals, " + std::to_string(jumpLevels(12).size()) + " levels)", line >= 0);
        if (line >= 0) {
            checkTrue("0.101.3 magnesium: the jump starts", L.levelOn() && L.emitLevelLine(line) && L.s.trans.has_value());
            for (int i = 0; i < 400; i++) L.tick(0.05);   // the camera glides to its target during the jump (step() is not called: the jump stays on)
            checkTrue("0.101.3 magnesium: the jump is still running while the camera is read", L.s.trans.has_value() && L.s.szCur.has_value());
            checkNum("0.101.3 magnesium, during a jump to level index >= orbitals().size(): the camera fits the many-electron cloud (sizeM)", L.s.szCur ? *L.s.szCur : -1, L.sizeM(), 1e-9);
            checkNum("0.101.3 magnesium: that size is manyExtM, not a hydrogenic kExt[n] / Z", L.sizeM(), L.manyExtM(), 1e-12);
        }
    }
    // one electron, Fixed scale: n = 6 is bigger than the reference (n = 4); the camera fits it at rest and during a jump (sizeM = fitSizeOne), it never clips it
    {   AtomLab L; L.nowMs = [] { return 0.0; }; L.p = oneParams(); L.restart(); L.setParam("view", std::string("Cloud 3D")); L.setParam("Z", 1.0); L.setParam("scale", std::string("Fixed")); L.setParam("orb", std::string("6p"));
        for (int i = 0; i < 400; i++) L.tick(0.05);
        const double want = kExt[6] * kA0;   // (aUnit: the reduced mass makes the lab's length 0.05 % longer)
        checkNum("0.101.3 hydrogen 6p, Fixed scale: sizeM is the level's own size (bigger than the n = 4 reference)", L.sizeM(), want, 1e-3);
        checkTrue("0.101.3 hydrogen 6p, Fixed scale: that is bigger than the reference kExt[4]", L.sizeM() > 1.4 * kExt[4] * kA0);
        const double fitted = L.sizeM();
        checkNum("0.101.3 hydrogen 6p, Fixed scale, at rest: the camera fits sizeM (was clipped to the n = 4 reference)", L.s.szCur ? *L.s.szCur : -1, L.sizeM(), 1e-9);
        L.startJump("emit", orbIndex("2p"));
        checkTrue("0.101.3 hydrogen 6p -> 2p: the jump starts", L.s.trans.has_value());
        for (int i = 0; i < 400; i++) L.tick(0.05);
        checkNum("0.101.3 hydrogen 6p -> 2p, Fixed scale, during the jump: the camera still fits the bigger level", L.s.szCur ? *L.s.szCur : -1, fitted, 1e-9);
    }
}

static double sum3_01013(const double w[3]) { return w[0] + w[1] + w[2]; }

static void testDiracPattern01013() {
    using namespace atom;
    const double PI = 3.14159265358979323846;
    double w[3];
    // known branchings (the labels: q = -1, 0, +1 are w[0], w[1], w[2])
    checkTrue("0.101.3 Dirac E1: s1/2 -> p3/2 from m = 1/2: 1/6, 1/3, 1/2 (the D2 line's Clebsch-Gordan squares 1/3, 2/3, 1 over 2)", diracDipoleWeights(0, 1, 1, 3, false, w) &&
              std::fabs(w[0] - 1.0 / 6) < 1e-12 && std::fabs(w[1] - 1.0 / 3) < 1e-12 && std::fabs(w[2] - 1.0 / 2) < 1e-12);
    checkTrue("0.101.3 Dirac E1: s1/2 -> p1/2 from m = 1/2: 2/3 (q = -1) and 1/3 (q = 0)", diracDipoleWeights(0, 1, 1, 1, false, w) && std::fabs(w[0] - 2.0 / 3) < 1e-12 && std::fabs(w[1] - 1.0 / 3) < 1e-12 && std::fabs(w[2]) < 1e-12);
    {   // that mixture is isotropic: 1 / (4 pi) in every direction
        double worst = 0;
        for (const auto& n : {std::array<double, 3>{0, 0, 1}, {1, 0, 0}, {0.6, 0, 0.8}, {0.36, 0.48, 0.8}, {0, 1, 0}}) worst = std::max(worst, std::fabs(diracDipolePattern(w, n.data()) * 4 * PI - 1));
        checkTrue("0.101.3 Dirac E1: s1/2 -> p1/2 summed over m' is isotropic (p = 1 / (4 pi))", worst < 1e-12);
    }
    checkTrue("0.101.3 Dirac E1: stretched p3/2 (m = 3/2) -> s1/2: only q = -1 (m' = 1/2)", diracDipoleWeights(1, 3, 0, 1, false, w) && std::fabs(w[0] - 1) < 1e-12 && std::fabs(w[1]) < 1e-12 && std::fabs(w[2]) < 1e-12);
    checkTrue("0.101.3 Dirac E1: stretched d5/2 (m = 5/2) -> p3/2: only q = -1", diracDipoleWeights(2, 5, 1, 3, false, w) && std::fabs(w[0] - 1) < 1e-12 && std::fabs(w[1]) < 1e-12);
    checkTrue("0.101.3 Dirac E1: the round state: 1/3 each, isotropic", diracDipoleWeights(1, 3, 2, 5, true, w) && std::fabs(w[0] - 1.0 / 3) < 1e-12 && std::fabs(diracDipolePattern(w, std::array<double, 3>{0, 0, 1}.data()) * 4 * PI - 1) < 1e-12 &&
              std::fabs(diracDipolePattern(w, std::array<double, 3>{1, 0, 0}.data()) * 4 * PI - 1) < 1e-12);
    checkTrue("0.101.3 Dirac E1: no line for l' = l, for j' two away, for an impossible j", !diracDipoleWeights(1, 3, 1, 1, false, w) && !diracDipoleWeights(2, 5, 1, 1, false, w) && !diracDipoleWeights(1, 5, 0, 1, false, w));
    // every allowed line: the odds add up to 1, the pattern integrates to 1 over the sphere (midpoint in cos theta and phi)
    {   int lines = 0; bool ok = true;
        for (int l = 0; l <= 4; l++) for (const int lp : {l - 1, l + 1}) if (lp >= 0) for (const int j2 : {2 * l - 1, 2 * l + 1}) for (const int jp2 : {2 * lp - 1, 2 * lp + 1}) {
            if (j2 < 1 || jp2 < 1) continue;
            const bool ok1 = diracDipoleWeights(l, j2, lp, jp2, false, w);
            if (std::abs(j2 - jp2) > 2) { ok = ok && !ok1; continue; }
            if (!ok1) { ok = false; continue; }
            lines++;
            double integral = 0;
            for (int i = 0; i < 200; i++) for (int k = 0; k < 8; k++) { const double cz = -1 + 2 * (i + 0.5) / 200, sz = std::sqrt(1 - cz * cz), ph = 2 * PI * (k + 0.5) / 8; const double n[3] = {sz * std::cos(ph), sz * std::sin(ph), cz}; integral += diracDipolePattern(w, n) * (2.0 / 200) * (2 * PI / 8); }
            ok = ok && std::fabs(sum3_01013(w) - 1) < 1e-12 && std::fabs(integral - 1) < 1e-5 && w[0] >= 0 && w[1] >= 0 && w[2] >= 0;
        }
        std::printf("  0.101.3 Dirac E1: %d allowed lines up to l = 4 checked\n", lines);
        checkTrue("0.101.3 Dirac E1: every allowed line (l <= 4): the odds add up to 1 and the pattern integrates to 1", ok && lines > 10);
    }
    // drawn directions: <cos^2 theta> is 0.4 for (1 + cos^2) (q = +-1), 0.2 for sin^2 (q = 0), 1/3 for the isotropic one; within 5 standard errors
    {   std::mt19937_64 gen(1013);
        const auto rnd = [&gen] { return double(gen() >> 11) * (1.0 / 9007199254740992.0); };
        struct M { const char* name; double q[3]; };
        for (const M m : {M{"q = -1", {1, 0, 0}}, M{"q = 0", {0, 1, 0}}, M{"p3/2 from s1/2 (1/6, 1/3, 1/2)", {1.0 / 6, 1.0 / 3, 1.0 / 2}}, M{"isotropic", {1.0 / 3, 1.0 / 3, 1.0 / 3}}}) {
            const int N = 200000; double s = 0, s2 = 0;
            for (int i = 0; i < N; i++) { double n[3]; drawDiracDirection(m.q, rnd, n); const double c2 = n[2] * n[2]; s += c2; s2 += c2 * c2; }
            const double mean = s / N, sd = std::sqrt(std::max(0.0, s2 / N - mean * mean) / N);
            // (the mixture's exact mean: sum_q w_q <cos^2>_q with 0.4 for q = +-1 and 0.2 for q = 0)
            const double want = (m.q[0] + m.q[2]) * 0.4 + m.q[1] * 0.2;
            std::printf("  0.101.3 Dirac E1 draw %s: <cos^2> %.4f (want %.4f, se %.5f)\n", m.name, mean, want, sd);
            checkTrue(std::string("0.101.3 Dirac E1: drawn directions, ") + m.name + ": <cos^2 theta> agrees with the pattern's", std::fabs(mean - want) < 5 * sd + 1e-9);
        }
    }
    // in the lab: U91+ 2p3/2 -> 1s1/2 lined up gives q = -1 only; round gives 1/3 each; a Dirac jump has a 3D direction and no cubic-harmonic dipole
    for (const bool round : {false, true}) {
        AtomLab L; L.nowMs = [] { return 0.0; }; L.p = AtomParams(); L.p.elec = "Hydrogen-like"; L.restart();
        L.setParam("view", std::string("Cloud")); L.setParam("Z", 92.0); L.setParam("orb", std::string("2p"));
        if (round) L.setRound(true);
        L.startJump("emit", orbIndex("1s"));
        const bool got = L.s.photon.has_value() && L.s.photon->has3d && L.s.photon->mixed;
        checkTrue(std::string("0.101.3 Dirac lab, U91+ 2p3/2 -> 1s ") + (round ? "round" : "lined up") + ": the photon's pattern is the Dirac state's (mixed)", got);
        if (got) {
            const double* q = L.s.photon->qw;
            const bool right = round ? std::fabs(q[0] - 1.0 / 3) < 1e-12 && std::fabs(q[1] - 1.0 / 3) < 1e-12 && std::fabs(q[2] - 1.0 / 3) < 1e-12
                                     : std::fabs(q[0] - 1) < 1e-12 && std::fabs(q[1]) < 1e-12 && std::fabs(q[2]) < 1e-12;
            checkTrue(std::string("0.101.3 Dirac lab, 2p3/2 (m = 3/2) -> 1s1/2 ") + (round ? "round: 1/3 each" : "lined up: q = -1 only"), right);
        }
    }
}

static void test01013() {
    testDiracPattern01013();
    testJumpFit01013();
    testGraspSlice01013();
}
