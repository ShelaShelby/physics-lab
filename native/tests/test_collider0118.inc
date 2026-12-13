// 0.118.0, WRITTEN BEFORE the code (included by test_collider.cpp): the Collider Lab's realism overhaul.
// Every expectation is an independent reference: a saved published value (the extracts), a textbook formula written out here, or a conservation law.
//   1. the running of alpha: PDG 2025 Review 10, Eq. (10.20) with Delta alpha_had (the PDG fit's input) and the three-loop leptonic value of
//      Actis et al. 2010; the one-loop leptonic part against its leading-log form (alpha / 3 pi) sum (ln(s / m^2) - 5/3)
//   2. the massive Born cross section: the vector part goes as beta (3 - beta^2) / 2, the axial part as beta^3 (integrals of the helicity sum)
//   3. gamma* + J/psi and Upsilon(1S) in mu+ mu-: below the peak under the pure QED + Z continuum, above it over it
//   4. the phi's P-wave width: 0 at 2 m_K, Gamma B_KK at M^2
//   5. Bhabha: Actis Eq. (61) at a = 2 against the textbook s + t channel formula; the forward peak; the detector cut
//   6. the Z: hadrons, invisible and lepton pairs against PDG 2025's Z decay fractions; e+e- -> q qbar conserving four-momentum and charge
//   7. tau -> pi pi0 nu: m(pi pi0) peaks at the rho(770)
//   8. the realistic detector: Bethe dE/dx (minimum ionisation of the saved tables), Highland, the yoke's returned field, showers, conversions, bremsstrahlung
//   9. Discovery: the tracker's resolution with the field, the measured direction, the beams' energy spread
//  10. chromatic Cherenkov light: the Sellmeier fits as saved, normal dispersion, Frank-Tamm
static double blockNumber(const std::map<std::string, std::vector<std::string>>& ex, const std::string& blk, const std::string& key, bool& ok) {
    std::string all;
    const auto it = ex.find(blk);
    if (it != ex.end()) for (const std::string& l : it->second) all += l + " ";
    return numberAfter(all, key, ok);
}
// the first number on a line of an HTML table block that starts with spaces and a digit (the ANP pages): column 0 the first such line, 1 the second
static double anpNumber(const std::map<std::string, std::vector<std::string>>& ex, const std::string& blk, int column, bool& ok) {
    ok = false;
    const auto it = ex.find(blk);
    if (it == ex.end()) return 0;
    int seen = 0;
    for (const std::string& l : it->second) {
        std::size_t i = 0;
        while (i < l.size() && l[i] == ' ') i++;
        if (i < l.size() && std::isdigit(static_cast<unsigned char>(l[i]))) {
            if (seen++ == column) { ok = true; return std::strtod(l.c_str() + i, nullptr); }
        }
    }
    return 0;
}

static void testRunningAlpha0118() {
    const double MZ = mass(kZ), s = MZ * MZ;
    const auto sm = readExtract("pdg2025_standard_model.extract.txt");
    const auto act = readExtract("actis2010_vp.extract.txt");
    bool ok1 = false, ok2 = false;
    const double dHad = blockNumber(sm, "sm.dahad", "(MZ2 ) = ", ok1);
    const double dLep3 = blockNumber(act, "actis.dalep", "(MZ2 ) = ", ok2) * 1e-5;   // "3149.7686 × 10−5"
    check(ok1 && ok2 && rel(dHad, 0.02760, 1e-12) && rel(dLep3, 0.031497686, 1e-12), "running alpha: the saved Delta alpha_had (" + f(dHad) + ") and Actis' leptonic Delta alpha (" + f(dLep3) + ")");
    check(rel(deltaAlphaHad(s), dHad, 1e-12), "running alpha: Delta alpha_had(M_Z^2) is the PDG fit's input");
    // the one-loop leptonic part: (alpha / 3 pi) sum (ln(s / m^2) - 5/3) up to O(m^2 / s)
    double ll = 0;
    for (int id : {kElectron, kMuon, kTau}) ll += std::log(s / (mass(id) * mass(id))) - 5.0 / 3;
    ll *= kAlpha / (3 * kPi);
    // (the next term is O(m_tau^2 / s) = 4e-4 in the tau's loop: 6e-5 of the sum)
    check(rel(deltaAlphaLep(s), ll, 1e-4), "running alpha: one-loop leptonic Delta alpha(M_Z^2) = its leading-log form (" + f(deltaAlphaLep(s)) + " vs " + f(ll) + ")");
    check(rel(deltaAlphaLep(s), dLep3, 3e-3), "running alpha: one loop within 0.3 % of Actis' three-loop value (" + f(deltaAlphaLep(s)) + " vs " + f(dLep3) + ")");
    // Eq. (10.20) with the published parts: 1/alpha(M_Z^2) = (1/alpha) (1 - Delta alpha_lep - Delta alpha_had)
    const double inv = 1 / alphaQED(s), invRef = (1 - dLep3 - dHad) / kAlpha;
    check(rel(inv, invRef, 1e-4), "running alpha: 1/alpha(M_Z^2) = " + f(inv) + " vs " + f(invRef) + " from Eq. (10.20) with the published parts (one loop: within 1e-4)");
    std::printf("alpha(-M_Z^2) = 1/%.6f, alpha(M_Z^2) = 1/%.6f, alpha(1e-8 GeV^2) = 1/%.9f\n", 1 / alphaQED(-s), 1 / alphaQED(s), 1 / alphaQED(1e-8));
    // small q^2 (Feynman parameters: Delta alpha = (2 alpha / pi) int x (1 - x) ln|1 - x (1 - x) q^2 / m^2| dx; ln(1 - y) = -y - y^2 / 2 - ...:
    // -(2 alpha / pi) (r / 30 + r^2 / 280), r = q^2 / m^2): the electron's loop at q^2 = 1e-8 GeV^2 (r = 0.038; the next order is r^3: 1e-9 of alpha)
    const double q2 = 1e-8, rr = q2 / (mass(kElectron) * mass(kElectron)), small = kAlpha / (1 + 2 * kAlpha / kPi * (rr / 30 + rr * rr / 280));
    check(alphaQED(-s) > kAlpha && rel(alphaQED(-s), alphaQED(s), 0.01) && rel(alphaQED(q2), small, 1e-9),
          "running alpha: spacelike too, and near q^2 = 0 the electron loop's first term (" + f(1 / alphaQED(q2)) + " vs " + f(1 / small) + ")");
    check(alphaQED(100.0) < alphaQED(1000.0) && alphaQED(1000.0) < alphaQED(10000.0), "running alpha: grows with q^2");
}

static void testMassiveBorn0118() {
    // a fermion with Q = 0, T3 = 1/2 through the Z alone has v_f = a_f: sigma(m) / sigma(0) = [beta (3 - beta^2) / 2 + beta^3] / 2
    for (double rs : {40.0, 60.0, 91.0}) {
        for (double frac : {0.2, 0.6, 0.95}) {
            const double b = frac, mf = 0.5 * rs * std::sqrt(1 - b * b);
            const double r = sigmaVA(rs, mf, 0, 0.5, 1, false, true) / sigmaVA(rs, 0, 0, 0.5, 1, false, true);
            const double want = 0.5 * (b * (3 - b * b) / 2 + b * b * b);
            check(rel(r, want, 1e-10), "massive Born: the axial part goes as beta^3, the vector as beta (3 - beta^2)/2 (sqrt s " + f(rs) + ", beta " + f(b) + "): " + f(r) + " vs " + f(want));
        }
    }
    // near threshold the axial part is suppressed (beta^3 << beta): at beta = 0.1 the ratio is 0.5 (0.1485 + 0.001)
    const double rs = 50.0, b = 0.1, mf = 0.5 * rs * std::sqrt(1 - b * b);
    const double r = sigmaVA(rs, mf, 0, 0.5, 1, false, true) / sigmaVA(rs, 0, 0, 0.5, 1, false, true);
    check(r < 0.08 && rel(r, 0.5 * (b * (3 - b * b) / 2 + b * b * b), 1e-10), "massive Born: near threshold the axial term is beta^3 (" + f(r) + ")");
}

static void testVmdInterference0118() {
    const double mmu = mass(kMuon);
    for (int res : {kJpsi, kUpsilon}) {
        const double M = mass(res);
        const std::string n = res == kJpsi ? "J/psi" : "Upsilon(1S)";
        for (double d : {0.005, 0.020}) {
            const double below = sigma(Channel::MuMu, M - d), above = sigma(Channel::MuMu, M + d);
            const double cBelow = sigmaVA(M - d, mmu, -1, -0.5, 1, true, true, false), cAbove = sigmaVA(M + d, mmu, -1, -0.5, 1, true, true, false);
            check(below < cBelow, "gamma* + " + n + ": " + f(1000 * d) + " MeV below the peak mu+ mu- dips under the continuum (" + f(below / cBelow) + ")");
            check(above > cAbove, "gamma* + " + n + ": " + f(1000 * d) + " MeV above the peak it is over the continuum (" + f(above / cAbove) + ")");
        }
        const double peak = sigma(Channel::MuMu, M), cont = sigmaVA(M, mmu, -1, -0.5, 1, true, true, false);
        check(peak > 10 * cont, "gamma* + " + n + ": the peak stands far over the continuum (" + f(peak / cont) + ")");
    }
}

static void testPhiWidth0118() {
    const double mk = mass(kKPlus), mk0 = 0.5 * (mass(kKS) + mass(kKL)), M = mass(kPhi), G = find(kPhi)->width;
    check(phiWidthKK(4 * mk * mk, true) == 0 && phiWidthKK(4 * mk0 * mk0, false) == 0, "phi width: the K K widths vanish at threshold");
    check(phiWidthKK(4 * mk * mk * 1.0001, true) > 0 && phiWidthKK(4 * mk * mk * 1.0001, true) < 1e-4 * G, "phi width: just above threshold it starts as p^3");
    check(rel(phiWidth(M * M), G, 1e-12), "phi width: Gamma_phi(M^2) = Gamma_phi (" + f(phiWidth(M * M)) + ")");
    check(rel(phiWidthKK(M * M, true), 0.499 * G, 1e-12) && rel(phiWidthKK(M * M, false), 0.336 * G, 1e-12), "phi width: Gamma_KK(M^2) = Gamma B_KK");
    const double s1 = (M + 0.01) * (M + 0.01);
    const double p = std::sqrt(s1 / 4 - mk * mk), p0 = std::sqrt(M * M / 4 - mk * mk);
    check(rel(phiWidthKK(s1, true), 0.499 * G * std::pow(p / p0, 3), 1e-12), "phi width: Gamma_K+K-(s) = Gamma B (p / p0)^3");
}

static void testBhabha0118() {
    // the textbook s + t channel QED formula (Peskin & Schroeder, problem 5.2): with c2 = cos^2(theta/2), s2 = sin^2(theta/2),
    // dsigma/dOmega = (alpha^2 / 2s) [ (1 + c2^2) / s2^2 - 2 c2^2 / s2 + (1 + cos^2 theta) / 2 ]
    for (double rs : {1.0, 10.0}) {
        const double s = rs * rs;
        for (double c : {-0.9, -0.3, 0.0, 0.5, 0.9, 0.99}) {
            const double c2 = (1 + c) / 2, s2 = (1 - c) / 2;
            const double want = 2 * kPi * kAlpha * kAlpha / (2 * s) * ((1 + c2 * c2) / (s2 * s2) - 2 * c2 * c2 / s2 + (1 + c * c) / 2);
            check(rel(bhabhaQedDsdc(rs, c, kAlpha, kAlpha), want, 1e-12), "Bhabha: Actis (61) = the textbook s + t formula at sqrt s " + f(rs) + ", cos " + f(c));
        }
    }
    check(bhabhaDsdc(10, 0.96) == 0 && bhabhaDsdc(10, -0.96) == 0 && bhabhaDsdc(10, 0.94) > 0, "Bhabha: only within |cos theta| <= kBhabhaCosMax");
    bool rising = true;
    for (double c = 0.0; c < 0.94; c += 0.02) rising = rising && bhabhaDsdc(10, c + 0.02) > bhabhaDsdc(10, c);
    check(rising && bhabhaDsdc(10, 0.94) > 100 * bhabhaDsdc(10, -0.94), "Bhabha: the forward peak (dsigma/dcos rises from 90 degrees towards cos theta = +1)");
    check(sigma(Channel::Bhabha, 10) > 10 * sigma(Channel::MuMu, 10), "Bhabha: the t channel makes it far larger than mu pairs at 10 GeV");
}

static void testZPole0118() {
    const auto zb = readExtract("pdg2025_gauge_bosons.extract.txt");
    std::string all;
    for (const auto& kv : zb) for (const std::string& l : kv.second) all += l + "\n";
    const auto pct = [&](const std::string& key, bool& ok) { const std::size_t a = all.find(key); ok = false; if (a == std::string::npos) return 0.0; const std::size_t b = all.find('(', a); ok = b != std::string::npos; return ok ? std::strtod(all.c_str() + b + 1, nullptr) / 100 : 0.0; };
    bool o1, o2, o3, o4;
    const double bHad = pct("hadrons", o1), bInv = pct("invisible", o2), bMu = pct("µ+ µ−", o3), bTau = pct("τ+ τ−", o4);
    check(o1 && o2 && o3 && o4 && rel(bHad, 0.69911, 1e-9) && rel(bInv, 0.20000, 1e-9), "Z: the saved PDG 2025 fractions (hadrons " + f(bHad) + ", invisible " + f(bInv) + ", mu " + f(bMu) + ")");
    // at the peak the Z dominates: the channels' cross sections in the ratio of the partial widths. Lowest order (sin^2 theta_eff for the couplings,
    // QCD to first order, the photon kept): within 1.5 % of the measured fractions
    const double MZ = mass(kZ);
    const double h = sigma(Channel::QQbar, MZ), inv = sigma(Channel::NuNu, MZ), mu = sigma(Channel::MuMu, MZ), ta = sigma(Channel::TauTau, MZ);
    const double tot = h + inv + mu + ta + mu;                                           // (e+ e- through the s channel only: as mu+ mu-, lepton universality)
    check(rel(h / tot, bHad, 0.015), "Z: hadrons " + f(100 * h / tot) + " % (PDG 2025: " + f(100 * bHad) + " %)");
    check(rel(inv / tot, bInv, 0.015), "Z: invisible (3 neutrino kinds) " + f(100 * inv / tot) + " % (PDG 2025: " + f(100 * bInv) + " %)");
    check(rel(mu / tot, bMu, 0.015) && rel(ta / tot, bTau, 0.015), "Z: mu+ mu- " + f(100 * mu / tot) + " %, tau+ tau- " + f(100 * ta / tot) + " % (PDG 2025: about 3.37 % each)");
    // Natural at the Z picks them in these proportions (the Bhabha t channel and photon pairs besides)
    Rng r(11);
    bool ok = false;
    long nH = 0, nI = 0, nM = 0, n = 0;
    for (int i = 0; i < 40000; i++) {
        const Channel c = pickChannel(Process::Natural, MZ, r, ok);
        if (!ok) continue;
        n++;
        nH += c == Channel::QQbar; nI += c == Channel::NuNu; nM += c == Channel::MuMu;
    }
    double natTot = 0;
    for (int c = 0; c < static_cast<int>(Channel::Count); c++) if (inNaturalMix(static_cast<Channel>(c))) natTot += sigma(static_cast<Channel>(c), MZ);
    const double wH = h / natTot, wI = inv / natTot;
    check(std::fabs(nH - wH * n) <= 5 * std::sqrt(wH * n) && std::fabs(nI - wI * n) <= 5 * std::sqrt(wI * n),
          "Z: Natural picks hadrons and neutrinos in proportion to their cross sections (" + std::to_string(nH) + ", " + std::to_string(nI) + " of " + std::to_string(n) + ")");
    // e+e- -> q qbar: each event's hadrons carry (sqrt s, 0) and charge 0 exactly; after their decays the final particles do too
    for (double rs : {3.0, 10.0, MZ, 200.0}) {
        bool all4 = true, allQ = true, allF = true;
        int made = 0;
        for (int i = 0; i < 300; i++) {
            const Event e = generate(Channel::QQbar, rs, 1000 + static_cast<std::uint64_t>(i));
            if (!e.ok) continue;
            made++;
            P4 sum;
            int q = 0, nPrim = 0;
            for (const GenParticle& g : e.parts) if (g.parent < 0) { sum = sum + g.p; q += charge(g.id); nPrim++; }
            all4 = all4 && near(sum.E, rs, 1e-9 * rs) && near(sum.px, 0, 1e-9 * rs) && near(sum.py, 0, 1e-9 * rs) && near(sum.pz, 0, 1e-9 * rs) && nPrim >= 2;
            allQ = allQ && q == 0;
            // every decay conserves four-momentum: the kids' rest-frame momenta sum to (m, 0) of the parent
            for (const GenParticle& g : e.parts) {
                if (g.nKids <= 0) continue;
                P4 k;
                for (int c = 0; c < g.nKids; c++) k = k + e.parts[static_cast<std::size_t>(g.kids[c])].p;
                allF = allF && near(k.E, mass(g.id), 1e-9) && near(k.p(), 0, 1e-9);
            }
        }
        check(made == 300, "q qbar at " + f(rs) + " GeV: every event made (" + std::to_string(made) + ")");
        check(all4, "q qbar at " + f(rs) + " GeV: the hadrons' four-momenta sum to (sqrt s, 0) in every event");
        check(allQ, "q qbar at " + f(rs) + " GeV: the hadrons' charges sum to 0 in every event");
        check(allF, "q qbar at " + f(rs) + " GeV: every decay conserves four-momentum");
    }
    check(sigma(Channel::QQbar, 1.9) == 0 && sigma(Channel::QQbar, 2.0) > 0, "q qbar: from kQQMinSqrtS = 2 GeV");
    const Event nu = generate(Channel::NuNu, MZ, 5);
    int vis = 0;
    for (const GenParticle& g : nu.parts) if (kind(g.id) != Kind::Neutrino) vis++;
    check(nu.ok && vis == 0, "Z -> nu nubar: no visible particle");
}

static void testTauRho0118() {
    // m(pi pi0) of tau -> pi pi0 nu: the rho(770) Breit-Wigner puts the peak at M_rho (flat phase space peaks near the upper end)
    const double Mr = mass(kRhoPlus);
    const int nb = 30;
    std::vector<long> hist(nb, 0);
    long n = 0;
    for (int i = 0; i < 6000 && n < 20000; i++) {
        const Event e = generate(Channel::TauTau, 10.0, 7000 + static_cast<std::uint64_t>(i));
        for (const GenParticle& g : e.parts) {
            if (std::abs(g.id) != kTau || g.nKids != 3) continue;
            int ip = -1, i0 = -1;
            for (int c = 0; c < 3; c++) { const int id = e.parts[static_cast<std::size_t>(g.kids[c])].id; if (std::abs(id) == kPiPlus) ip = g.kids[c]; if (id == kPi0) i0 = g.kids[c]; }
            if (ip < 0 || i0 < 0) continue;
            const double m = (e.parts[static_cast<std::size_t>(ip)].p + e.parts[static_cast<std::size_t>(i0)].p).m();
            const int b = static_cast<int>(m / (mass(kTau) / nb));
            if (b >= 0 && b < nb) hist[static_cast<std::size_t>(b)]++;
            n++;
        }
    }
    int best = 0;
    for (int b = 1; b < nb; b++) if (hist[static_cast<std::size_t>(b)] > hist[static_cast<std::size_t>(best)]) best = b;
    const double lo = best * mass(kTau) / nb, hi = (best + 1) * mass(kTau) / nb;
    check(n > 3000, "tau -> pi pi0 nu: enough decays (" + std::to_string(n) + ")");
    check(lo - 0.5 * (hi - lo) <= Mr && Mr <= hi + 0.5 * (hi - lo), "tau -> pi pi0 nu: m(pi pi0) peaks at M_rho = " + f(Mr) + " (bin " + f(lo) + "-" + f(hi) + ")");
    // the shape: M^4 / ((s - M^2)^2 + M^2 Gamma(s)^2), Gamma(s) = Gamma (p / p0)^3, written out at 0.9 GeV
    const double Gr = find(kRhoPlus)->width, s9 = 0.81, p9 = twoBodyP(0.9, mass(kPiPlus), mass(kPi0)), p0 = twoBodyP(Mr, mass(kPiPlus), mass(kPi0));
    const double G9 = Gr * std::pow(p9 / p0, 3);
    check(rel(rhoShape(s9), std::pow(Mr, 4) / ((s9 - Mr * Mr) * (s9 - Mr * Mr) + Mr * Mr * G9 * G9), 1e-12), "tau -> pi pi0 nu: the rho shape, the P-wave Breit-Wigner");
    check(rhoShape(0.5 * 0.5) < 0.2 * rhoShape(Mr * Mr) && rhoShape(1.2 * 1.2) < 0.2 * rhoShape(Mr * Mr), "tau -> pi pi0 nu: the shape falls off either side of M_rho");
}

// one particle from the origin along (theta, phi) with momentum p
static Event single(int id, double p, double cosT, double phi) {
    Event e;
    e.ok = true;
    const double sT = std::sqrt(1 - cosT * cosT), m = mass(id);
    GenParticle g;
    g.id = id;
    g.p = {std::sqrt(p * p + m * m), p * sT * std::cos(phi), p * sT * std::sin(phi), p * cosT};
    e.parts = {g};
    e.sqrtS = std::sqrt(p * p + m * m);
    return e;
}

static void testDetectorMaterial0118() {
    // the saved tables
    struct M { const char* file; const Material& mat; double Z, A; };
    for (const M& mm : {M{"pdg2025_anp_silicon.extract.txt", materialSi(), 14, 28.0855}, M{"pdg2025_anp_iron.extract.txt", materialFe(), 26, 55.845},
                        M{"pdg2025_anp_beryllium.extract.txt", materialBe(), 4, 9.0121831}, M{"pdg2025_anp_pbwo4.extract.txt", materialPbWO4(), 0, 0}}) {
        const auto ex = readExtract(mm.file);
        bool a = false, b = false, c = false, d = false, e = false, g = false, h = false, k = false, z = true;
        const double rho = anpNumber(ex, "anp.density", 0, a), I = anpNumber(ex, "anp.I", 0, b), mip = anpNumber(ex, "anp.mip", 1, c);
        const double lam = anpNumber(ex, "anp.lambdaI", 1, d), X0 = anpNumber(ex, "anp.X0", 1, e), Ec = anpNumber(ex, "anp.Ec", 0, g), RM = anpNumber(ex, "anp.RM", 1, h);
        const double pl = anpNumber(ex, "anp.plasma", 0, k);
        double za = 0;
        if (mm.Z > 0) { bool o1 = false, o2 = false; const double Z = anpNumber(ex, "anp.Z", 0, o1), A = anpNumber(ex, "anp.A", 0, o2); z = o1 && o2 && Z == mm.Z && rel(A, mm.A, 1e-12); za = Z / A; }
        else { bool o = false; za = anpNumber(ex, "anp.ZA", 0, o); z = o; }
        const Material& m = mm.mat;
        check(a && b && c && d && e && g && h && k && z && rel(m.density, rho, 1e-12) && rel(m.I, I, 1e-12) && rel(m.mip, mip, 1e-12) && rel(m.lambdaI, lam, 1e-12) &&
              rel(m.X0, X0, 1e-12) && rel(m.Ec, Ec, 1e-12) && rel(m.RM, RM, 1e-12) && rel(m.plasma, pl, 1e-12) && rel(m.ZA, za, 1e-12),
              std::string("detector: ") + m.name + " as in the saved PDG 2025 table (rho " + f(rho) + ", I " + f(I) + ", X0 " + f(X0) + " cm, lambda_I " + f(lam) + " cm)");
        // the Bethe equation's minimum against the tables' minimum ionisation. The tables use Sternheimer's full density effect, which is already
        // positive near the minimum; ours is its high-energy form (34.6), 0 there, so ours lies above the table: by at most 4.5 %
        double best = 1e9;
        for (double bg = 1.0; bg < 10.0; bg *= 1.01) best = std::min(best, betheDedx(m, bg, mass(kMuon), 1));
        check(best >= 0.995 * mip && best <= 1.045 * mip, std::string("detector: Bethe's minimum in ") + m.name + " = " + f(best) + " MeV/cm (table: " + f(mip) + ")");
    }
    // Highland, Eq. (34.16), written out
    const double th = highlandTheta0(1.0, 1.0, 0.1, 1);
    check(rel(th, 0.0136 * std::sqrt(0.1) * (1 + 0.038 * std::log(0.1)), 1e-12) && rel(highlandTheta0(10.0, 1.0, 0.1, 1), th / 10, 1e-12), "detector: Highland's theta_0, 1/p");
    check(rel(bremsCount(0.02, 0.01), 0.02 * (4.0 / 3 * std::log(100.0) - 4.0 / 3 * 0.99 + 0.5 * (1 - 1e-4)), 1e-12), "detector: Eq. (34.30) photon count");
    check(rel(conversionProb(0.1), 1 - std::exp(-0.7 / 9), 1e-12), "detector: pair production 7/9 per X0");
    check(near(gammaP(2.5, 0), 0, 0) && rel(gammaP(1.0, 2.0), 1 - std::exp(-2.0), 1e-12) && rel(gammaP(3.0, 4.0), 1 - std::exp(-4.0) * (1 + 4 + 8), 1e-12) && rel(gammaP(2.0, 30.0), 1 - std::exp(-30.0) * 31, 1e-12),
          "detector: the incomplete gamma function against its closed forms");
    // the field
    const double By = yokeField(2.0);
    check(rel(By * (kMuonOut.r * kMuonOut.r - kMuonIn.r * kMuonIn.r), -2.0 * kSolenoidR * kSolenoidR, 1e-12) && By < 0, "detector: the yoke returns the coil's flux (B_yoke = " + f(By) + " T)");
    check(fieldAt({1, 0, 0}, 2, DetectorModel::Realistic) == 2 && fieldAt({4, 0, 0}, 2, DetectorModel::Realistic) == By && fieldAt({3.1, 0, 0}, 2, DetectorModel::Realistic) == 0 &&
          fieldAt({4, 0, 0}, 2, DetectorModel::Ideal) == 2, "detector: B inside the coil, the returned field in the yoke, none between");
    const DetectorOptions real{DetectorModel::Realistic, 1};
    // 1. a muon's energy loss in each layer: positive and of the order of the minimum ionisation times the path (relativistic rise: up to 1.6 times)
    {
        const Reco r = reconstruct(single(kMuon, 10.0, 0.0, 0.3), 2.0, real);
        double eE = 0, eH = 0;
        for (const Deposit& d : r.deposits) if (d.track == 0) (d.layer == Layer::Ecal ? eE : eH) += d.E;
        const double mipE = materialPbWO4().mip * (kEcalOut.r - kEcalIn.r) * 100 / 1000, mipH = materialFe().mip * (kHcalOut.r - kHcalIn.r) * 100 / 1000;
        check(!r.tracks.empty() && r.tracks[0].end_ == End::Exit, "detector: a 10 GeV muon leaves the detector");
        check(eE > 0.98 * mipE && eE < 1.6 * mipE, "detector: muon dE/dx in the ECAL " + f(1000 * eE) + " MeV (MIP x path " + f(1000 * mipE) + " MeV)");
        check(eH > 0.98 * mipH && eH < 1.6 * mipH, "detector: muon dE/dx in the HCAL " + f(1000 * eH) + " MeV (MIP x path " + f(1000 * mipH) + " MeV)");
        const Track& t = r.tracks[0];
        check(t.p1.E < t.p0.E && rel(t.p0.E - t.p1.E, eE + eH + t.eLost, 1e-9), "detector: the muon's lost energy is its deposits plus what the pipe, silicon and yoke took");
        // 2. the yoke's field turns it the other way: the turn of successive steps inside the coil and in the yoke
        double inside = 0, yoke = 0;
        for (std::size_t k = 2; k < t.pts.size(); k++) {
            const V3 a = t.pts[k - 1] - t.pts[k - 2], b = t.pts[k] - t.pts[k - 1];
            const double turn = a.x * b.y - a.y * b.x, rr = std::hypot(t.pts[k].x, t.pts[k].y);
            if (rr < 1.0) inside += turn;
            if (rr > kMuonIn.r + 0.2 && rr < kMuonOut.r - 0.2) yoke += turn;
        }
        check(inside != 0 && yoke != 0 && (inside > 0) != (yoke > 0), "detector: the muon bends back in the return yoke (" + f(inside) + " vs " + f(yoke) + ")");
    }
    // 3. multiple scattering: with no field a 3 GeV muon's direction at the end turns more than a 30 GeV muon's (Highland: 1/p)
    {
        double s3 = 0, s30 = 0;
        int n3 = 0, n30 = 0;
        for (int i = 0; i < 200; i++)
            for (double p : {3.0, 30.0}) {
                const Reco r = reconstruct(single(kMuon, p, 0.0, 0.0), 0.0, DetectorOptions{DetectorModel::Realistic, 500 + static_cast<std::uint64_t>(i)});
                const Track& t = r.tracks[0];
                if (t.pts.size() < 3) continue;
                const V3 d = t.pts[t.pts.size() - 1] - t.pts[t.pts.size() - 2];
                const double ang = std::atan2(std::hypot(d.y, d.z), d.x);
                (p < 10 ? s3 : s30) += ang * ang;
                (p < 10 ? n3 : n30)++;
            }
        const double r3 = std::sqrt(s3 / std::max(1, n3)), r30 = std::sqrt(s30 / std::max(1, n30));
        check(n3 == 200 && n30 == 200 && r3 > 3 * r30 && r30 > 0, "detector: multiple scattering turns a 3 GeV muon more than a 30 GeV one (rms " + f(r3) + " vs " + f(r30) + " rad)");
    }
    // 4. showers: a 20 GeV photon's slices hold all of its energy (deposits plus leakage), across many depths, their mean depth the Gamma profile's a / b
    {
        const Reco r = reconstruct(single(kPhoton, 20.0, 0.0, 0.0), 2.0, real);
        const Track& t = r.tracks[0];
        double sum = 0, sumR = 0;
        int n = 0;
        for (const Deposit& d : r.deposits) if (d.track == 0) { sum += d.E; sumR += d.E * (d.pos.x - kEcalIn.r); n++; }
        check(t.end_ == End::Ecal && n >= 5 && rel(sum + t.eLost, 20.0, 1e-9), "detector: a photon's shower: " + std::to_string(n) + " slices, deposits + leakage = its energy (" + f(sum) + " + " + f(t.eLost) + ")");
        const double a = emShowerA(20.0, materialPbWO4().Ec, true), meanX0 = sumR / sum / (materialPbWO4().X0 / 100);
        check(near(meanX0, a / 0.5, 0.6), "detector: the shower's mean depth " + f(meanX0) + " X0 = a / b = " + f(a / 0.5) + " (Eq. (34.35); slices of 2 X0)");
        check(sum / 20.0 > 0.99, "detector: 33 X0 of PbWO4 hold the photon's shower (" + f(100 * sum / 20.0) + " %)");
    }
    {
        const Reco r = reconstruct(single(kPiPlus, 20.0, 0.0, 0.0), 2.0, real);
        const Track& t = r.tracks[0];
        int n = 0;
        for (const Deposit& d : r.deposits) if (d.track == 0) n++;
        double dep = 0;
        for (const Deposit& d : r.deposits) if (d.track == 0) dep += d.E;
        check((t.end_ == End::Ecal || t.end_ == End::Hcal) && n >= 3 && rel(dep + t.eLost, t.p0.E, 1e-9), "detector: a 20 GeV pion's ionisation and shower: " + std::to_string(n) + " slices, deposits + losses = its energy");
    }
    // 5. conversions in the pipe and silicon: P = 1 - exp(-7/9 sum x / X0) at normal incidence
    {
        const double xX0 = kPipeThick * 100 / materialBe().X0 + kSiliconLayers * kSiliconThick * 100 / materialSi().X0;
        const double P = 1 - std::exp(-7.0 / 9 * xX0);
        const int N = 20000;
        int conv = 0;
        for (int i = 0; i < N; i++) {
            const Reco r = reconstruct(single(kPhoton, 10.0, 0.0, 0.0), 2.0, DetectorOptions{DetectorModel::Realistic, 9000 + static_cast<std::uint64_t>(i)});
            if (r.tracks[0].end_ == End::Convert) conv++;
        }
        check(std::fabs(conv - P * N) <= 5 * std::sqrt(P * (1 - P) * N), "detector: photons convert in the tracker " + std::to_string(conv) + " times in " + std::to_string(N) + " (expected " + f(P * N) + ")");
    }
    // 6. bremsstrahlung in the thin layers: the mean number of photons is Eq. (34.30) summed over the layers
    {
        const double nExp = bremsCount(kPipeThick * 100 / materialBe().X0, kBremsYMin) + kSiliconLayers * bremsCount(kSiliconThick * 100 / materialSi().X0, kBremsYMin);
        const int N = 5000;
        long nPh = 0;
        for (int i = 0; i < N; i++) {
            const Reco r = reconstruct(single(kElectron, 10.0, 0.0, 0.0), 0.0, DetectorOptions{DetectorModel::Realistic, 40000 + static_cast<std::uint64_t>(i)});
            for (const Track& t : r.tracks) if (t.material && t.id == kPhoton && t.parentTrack == 0) nPh++;
        }
        check(std::fabs(nPh - nExp * N) <= 5 * std::sqrt(nExp * N), "detector: an electron's bremsstrahlung photons " + std::to_string(nPh) + " in " + std::to_string(N) + " (Eq. (34.30): " + f(nExp * N) + ")");
    }
    // 7. the ideal detector is the 0.104.0 model (the older tests above use it)
    {
        const Event e = generate(Process::MuMu, 91.188, 3);
        const Reco a = reconstruct(e, 2.0), b = reconstruct(e, 2.0, DetectorOptions{});
        check(a.tracks.size() == b.tracks.size() && a.deposits.size() == b.deposits.size() && a.pairMass == b.pairMass && b.model == DetectorModel::Ideal, "detector: the ideal model is the old one");
    }
    // 8. the time: a realistic Z -> hadrons event is reconstructed in well under 2 ms (median of 20 on this machine)
    {
        std::vector<double> ms;
        for (int i = 0; i < 20; i++) {
            const Event e = generate(Channel::QQbar, 91.188, 300 + static_cast<std::uint64_t>(i));
            const auto t0 = std::chrono::steady_clock::now();
            const Reco r = reconstruct(e, 2.0, DetectorOptions{DetectorModel::Realistic, 300 + static_cast<std::uint64_t>(i)});
            ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            if (r.tracks.empty()) ms.back() = 1e9;
        }
        std::sort(ms.begin(), ms.end());
        std::printf("realistic reconstruct of Z -> q qbar: median %.3f ms, worst %.3f ms\n", ms[10], ms.back());
        check(ms[10] < 2.0, "detector: a Z -> q qbar event through the realistic detector in " + f(ms[10]) + " ms (median)");
    }
}

static void testDiscovery0118() {
    // two muons at 90 degrees in the transverse plane, 10 GeV each: with no momentum smearing the mass varies only through the measured phi:
    // m = 2 E sin(psi / 2), dm = m cot(psi / 2) / 2 dpsi, dpsi = dphi_2 - dphi_1: sigma_m = m / 2 sqrt(2) sigma_phi (theta's error is second order here)
    Event e;
    e.ok = true;
    const double p = 10.0, m = mass(kMuon), E = std::sqrt(p * p + m * m);
    GenParticle a, b;
    a.id = kMuon; a.p = {E, p, 0, 0};
    b.id = -kMuon; b.p = {E, 0, p, 0};
    e.parts = {a, b};
    ResolutionParams rp;
    rp.trackA = 0; rp.trackB = 0;
    const double m0 = (a.p + b.p).m();
    Rng r(5);
    double s1 = 0, s2 = 0;
    const int N = 40000;
    for (int i = 0; i < N; i++) { const double v = pairMassEvent(e, Resolution::Measured, rp, r, 2.0); s1 += v; s2 += v * v; }
    const double sd = std::sqrt(std::max(0.0, s2 / N - (s1 / N) * (s1 / N))), want = m0 / 2 * std::sqrt(2.0) * rp.sigPhi;
    check(rel(sd, want, 0.03), "Discovery: the measured direction alone smears the mass by m sqrt(2) sigma_phi / 2 (" + f(sd) + " vs " + f(want) + " GeV)");
    // the tracker's resolution with the field: at half the field the muon pair's mass is about twice as wide
    {
        const Event z = generate(Process::MuMu, mass(kZ), 9);
        ResolutionParams q;
        q.sigTheta = q.sigPhi = 0;
        Rng r2(8), r1(8);
        double a2 = 0, b2 = 0, a1 = 0, b1 = 0;
        for (int i = 0; i < N; i++) {
            const double v2 = pairMassEvent(z, Resolution::Measured, q, r2, 2.0), v1 = pairMassEvent(z, Resolution::Measured, q, r1, 1.0);
            a2 += v2; b2 += v2 * v2; a1 += v1; b1 += v1 * v1;
        }
        const double sd2 = std::sqrt(b2 / N - (a2 / N) * (a2 / N)), sd1 = std::sqrt(b1 / N - (a1 / N) * (a1 / N));
        check(rel(sd1 / sd2, 2.0, 0.05), "Discovery: half the field, twice the tracker's mass spread (" + f(sd2) + " at 2 T, " + f(sd1) + " at 1 T)");
    }
    // the beams' spread: a narrow J/psi peak is lowered and widened, its area kept
    {
        const double M = mass(kJpsi), G = find(kJpsi)->width, sE = 0.0009;
        const auto bw = [](double x) { return sigma(Channel::JpsiMuMu, x); };
        double areaB = 0, areaS = 0, peakB = 0, peakS = 0;
        const int K = 4000;
        const double lo = M - 0.03, hi = M + 0.03, h = (hi - lo) / K;
        std::vector<double> sv(static_cast<std::size_t>(K + 1));
        for (int i = 0; i <= K; i++) {
            const double x = lo + i * h, b0 = bw(x), s0 = spreadConvolve(x, sE, M, G, bw);
            const double w = (i == 0 || i == K) ? 0.5 : 1.0;
            areaB += w * b0 * h; areaS += w * s0 * h;
            peakB = std::max(peakB, b0); peakS = std::max(peakS, s0);
            sv[static_cast<std::size_t>(i)] = s0;
        }
        int nHalf = 0;
        for (double v : sv) if (v >= 0.5 * peakS) nHalf++;
        const double fwhm = nHalf * h, wantFwhm = 2 * std::sqrt(2 * std::log(2.0)) * sE;
        check(peakS < 0.1 * peakB, "beam spread: the J/psi peak is lowered (" + f(peakS / peakB) + " of the Born peak)");
        check(rel(fwhm, wantFwhm, 0.05), "beam spread: its width is the Gaussian's, FWHM " + f(1000 * fwhm) + " MeV (2.355 sigma_E = " + f(1000 * wantFwhm) + ")");
        check(rel(areaS, areaB, 2e-3), "beam spread: the area is kept (" + f(areaS) + " vs " + f(areaB) + " GeV^-1)");
    }
    // the scan uses it
    ScanInput in;
    in.window = ScanWindow::Jpsi; in.process = Process::MuMu; in.nPoints = 21; in.beamSpread = 0.0009;
    const ScanResult sr = runScanCpu(in);
    ScanInput in0 = in;
    in0.beamSpread = 0;
    const ScanResult s0 = runScanCpu(in0);
    double mx = 0, mx0 = 0;
    for (const ScanPoint& pt : sr.points) mx = std::max(mx, pt.sigmaTheoryNb);
    for (const ScanPoint& pt : s0.points) mx0 = std::max(mx0, pt.sigmaTheoryNb);
    check(mx < 0.5 * mx0 && mx > 0, "beam spread: the scan's theory curve is the convolved one (" + f(mx) + " vs " + f(mx0) + " nb)");
}

static void testChromatic0118() {
    struct D { const char* file; const char* key; };
    for (const D& d : {D{"dispersion_silica_malitson.extract.txt", "silica"}, D{"dispersion_c6f14_chang.extract.txt", "c6f14"}}) {
        const auto ex = readExtract(d.file);
        std::vector<double> co;
        const auto it = ex.find("disp.data");
        if (it != ex.end())
            for (const std::string& l : it->second) {
                const std::size_t a = l.find("coefficients:");
                if (a == std::string::npos) continue;
                const char* c = l.c_str() + a + 13;
                char* end = nullptr;
                for (double v = std::strtod(c, &end); end != c; v = std::strtod(c, &end)) { co.push_back(v); c = end; }
            }
        const Radiator* rad = nullptr;
        for (const Radiator& r : radiators()) if (std::string(r.key) == d.key) rad = &r;
        check(rad && co.size() >= 3 && co[0] == 0 && static_cast<int>((co.size() - 1) / 2) == rad->sellmeierTerms, std::string("Cherenkov: ") + d.key + " has the saved Sellmeier terms");
        if (!rad || co.size() < 3) continue;
        bool same = true, falling = true;
        double prev = 1e9;
        for (double l = kLambdaMin; l <= kLambdaMax + 1e-9; l += 10) {
            const double um2 = (l * 1e-3) * (l * 1e-3);
            double n2 = 1;
            for (std::size_t i = 1; i + 1 < co.size(); i += 2) n2 += co[i] * um2 / (um2 - co[i + 1] * co[i + 1]);
            const double n = refractiveIndex(*rad, l);
            same = same && rel(n, std::sqrt(n2), 1e-14);
            falling = falling && n < prev;
            prev = n;
        }
        check(same, std::string("Cherenkov: ") + d.key + " n(lambda) is the saved Sellmeier fit across the band");
        check(falling, std::string("Cherenkov: ") + d.key + " normal dispersion, n falls as lambda grows (" + f(refractiveIndex(*rad, kLambdaMin)) + " to " + f(refractiveIndex(*rad, kLambdaMax)) + ")");
        // Frank-Tamm against a fine trapezoid of 2 pi alpha / lambda^2 sin^2 theta_c(lambda) for a pion at 5 GeV/c
        const double p = 5.0, mpi = mass(kPiPlus), beta = p / std::sqrt(p * p + mpi * mpi);
        const int K = 30000;
        double sum = 0;
        for (int i = 0; i <= K; i++) {
            const double l = kLambdaMin + (kLambdaMax - kLambdaMin) * i / K, n = refractiveIndex(*rad, l), lm = l * 1e-9;
            const double s2 = std::max(0.0, 1 - 1 / (beta * beta * n * n));
            sum += (i == 0 || i == K ? 0.5 : 1.0) * 2 * kPi * kAlpha / (lm * lm) * s2 * ((kLambdaMax - kLambdaMin) * 1e-9 / K);
        }
        check(rel(frankTammYield(*rad, p, mpi), sum, 1e-6), std::string("Cherenkov: ") + d.key + " Frank-Tamm photons per metre " + f(frankTammYield(*rad, p, mpi)) + " = the integral " + f(sum));
        // the sampled wavelengths follow the spectrum: their mean is the spectrum's mean
        Rng r(3);
        double ms = 0, num = 0, den = 0;
        const int N = 20000;
        for (int i = 0; i < N; i++) ms += sampleWavelength(*rad, p, mpi, [&r] { return r.uniform(); });
        for (int i = 0; i <= 3000; i++) { const double l = kLambdaMin + (kLambdaMax - kLambdaMin) * i / 3000; const double w = frankTammDensity(*rad, p, mpi, l); num += l * w; den += w; }
        check(near(ms / N, num / den, 5 * 87.0 / std::sqrt(double(N))), std::string("Cherenkov: ") + d.key + " the photons' mean wavelength " + f(ms / N) + " nm = the spectrum's " + f(num / den));
        check(cherenkovAngleAt(*rad, p, mpi, kLambdaMin) > cherenkovAngleAt(*rad, p, mpi, kLambdaMax), std::string("Cherenkov: ") + d.key + " blue light at the larger angle");
    }
    for (const Radiator& r : radiators())
        if (std::string(r.key) == "c5f12") check(r.sellmeierTerms == 0 && refractiveIndex(r, 450) == r.n && refractiveIndex(r, 650) == r.n, "Cherenkov: C5F12 has no saved dispersion: its one n everywhere");
}

static void test0118() {
    testRunningAlpha0118();
    testMassiveBorn0118();
    testVmdInterference0118();
    testPhiWidth0118();
    testBhabha0118();
    testZPole0118();
    testTauRho0118();
    testDetectorMaterial0118();
    testDiscovery0118();
    testChromatic0118();
}
