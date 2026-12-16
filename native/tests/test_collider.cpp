// Collider Lab (0.104.0) physics tests, written before the code (src/collider). Independent references only:
//  - pdg.cpp's numbers against the saved PDG 2025 lines (data/collider/*.extract.txt), read here from the extracts;
//  - four-momentum conservation: the whole event at B = 0 and every decay vertex at any B (< 1e-10 GeV);
//  - the helix: R = p_T / (0.299792458 |q| B) (PDG Review 49 / the SI c), a half turn ends 2R away, a positive charge turns clockwise in B > 0
//    seen from +z, straight lines at B = 0;
//  - time dilation: the mean lab decay length is beta gamma c tau (the exponential law's mean);
//  - the Breit-Wigner: 1 at M^2, full width at half maximum 2 M Gamma in s (Gamma (1 + Gamma^2 / 8 M^2 + ...) in sqrt s);
//  - cross sections: (51.3) 4 pi alpha^2 / 3s; (51.2) integrated, beta (3 - beta^2) / 2 of it; (51.8) integrated by Simpson's rule from its
//    Mandelstam form; the Z alone at its peak against (51.1) with the partial widths of (51.24); a resonance at its peak against (51.1);
//  - invariant masses (< 1e-10 GeV) of the Z, J/psi, Upsilon(1S) pairs and K_S's daughters; missing p_T equals the neutrinos' p_T sum;
//  - the V-A muon decay: the mean electron energy fraction 7/10 and <x^2> = 8/15 of the Michel spectrum x^2 (3 - 2x) (PDG Review 57, (57.3),
//    rho = 3/4, eta = 0);
//  - the detector's signatures for e, photon, mu, neutrino.
// 0.106.0 (written before the code):
//  - Cherenkov light (PDG 2025 Review 34, Eq. (34.41)): the radiators' indices against the saved Review 35 lines; no light below
//    p_thr = m / sqrt(n^2 - 1); light just above it; cos theta_c -> 1/n for p >> m; theta_c = acos(1/(n beta)) computed here directly;
//    theta(pi) > theta(K) > theta(p) at one momentum; the relative yield sin^2 theta_c / (1 - 1/n^2) (Eq. (34.43));
//  - initial-state radiation: the integral of the radiator (Benayoun et al. 1999, Eq. (8), first order) against its closed form for a flat and
//    a linear sigma_0; the peak lowered and the tail above the mass (Z, J/psi); alpha -> 0 and ISR off give the Born curve; the quadrature
//    converged (16 times the nodes); the Z peak lowered by about the "~25 %" of PDG 2025 Review 55;
//  - Discovery's decay-or-stop test: a steep particle uses the end cap's distance (h / |cos theta|), not the barrel's radius.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "collider/cherenkov.h"
#include "collider/detector.h"
#include "collider/discovery.h"
#include "collider/ee_sim.h"
#include "collider/kinematics.h"
#include "collider/lab.h"
#include "collider/pdg.h"
#include "collider/ww.h"

using namespace collider;

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL: %s\n", what.c_str()); }
    else if (std::getenv("PL_COLLIDER_VERBOSE")) std::printf("ok: %s\n", what.c_str());
}
static std::string f(double v) { char b[64]; std::snprintf(b, sizeof b, "%.12g", v); return b; }
static bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static bool rel(double a, double b, double tol) { return std::fabs(a - b) <= tol * std::fabs(b); }

// ---- the saved lines ----
static std::map<std::string, std::vector<std::string>> readExtract(const std::string& name) {
    std::map<std::string, std::vector<std::string>> out;
    std::ifstream in(std::string(PL_DATA_DIR) + "/collider/" + name);
    std::string l, blk;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("#--- begin ", 0) == 0) { blk = l.substr(11); out[blk]; continue; }
        if (l.rfind("#--- end ", 0) == 0) { blk.clear(); continue; }
        if (!blk.empty()) out[blk].push_back(l);
    }
    return out;
}
static const std::string kMinus = "\xE2\x88\x92";    // U+2212, the PDG text's minus sign
// "10−N" or "10N" after position p: the power of ten (0 if none)
static int powerAfter(const std::string& s, std::size_t p) {
    const std::size_t t = s.find("10", p);
    if (t == std::string::npos || t > p + 12) return 0;
    std::size_t q = t + 2;
    int sign = 1;
    if (s.compare(q, kMinus.size(), kMinus) == 0) { sign = -1; q += kMinus.size(); }
    return sign * std::atoi(s.c_str() + q);
}
static double parseQuote(const std::vector<std::string>& lines, int column, bool& ok) {
    ok = false;
    std::string all;
    for (const std::string& l : lines) all += l + "\n";
    if (column == -1 || column == -2) {                // the MC table: id, mass, +err, -err, width, +err, -err, name
        char* e = nullptr;
        const char* c = lines.empty() ? "" : lines[0].c_str();
        std::strtol(c, &e, 10);
        const double m = std::strtod(e, &e);
        std::strtod(e, &e); std::strtod(e, &e);
        const double w = std::strtod(e, &e);
        ok = !lines.empty();
        return column == -1 ? m : w;
    }
    if (column == 0) {                                 // "(X ± ..) × 10−N" or "(X ± ..) %"
        const std::size_t a = all.find('(');
        if (a == std::string::npos) return 0;
        const double v = std::strtod(all.c_str() + a + 1, nullptr);
        const std::size_t b = all.find(')', a);
        if (b == std::string::npos) return 0;
        std::size_t q = b + 1;
        while (q < all.size() && all[q] == ' ') q++;
        ok = true;
        if (all[q] == '%') return v / 100;
        if (all.compare(q, 2, "\xC3\x97") == 0) return v * std::pow(10.0, powerAfter(all, q));   // U+00D7
        return v;
    }
    if (column == 1) {                                 // "1.166 378 5(6) ×10−5": the digits before "(" with their spaces
        const std::size_t x = all.find("\xC3\x97" "10");
        const std::size_t b = all.rfind('(', x);
        if (x == std::string::npos || b == std::string::npos) return 0;
        std::size_t a = b;
        while (a > 0 && (std::isdigit(static_cast<unsigned char>(all[a - 1])) || all[a - 1] == '.' || (all[a - 1] == ' ' && a > 1 && all[a - 2] != ' '))) a--;
        std::string digits;
        for (std::size_t i = a; i < b; i++) if (all[i] != ' ') digits += all[i];
        ok = !digits.empty();
        return std::strtod(digits.c_str(), nullptr) * std::pow(10.0, powerAfter(all, x + 2));
    }
    if (column == 2) {
        const std::size_t a = all.find("= ");
        if (a == std::string::npos) return 0;
        ok = true;
        return std::strtod(all.c_str() + a + 2, nullptr);
    }
    if (column == 3) { ok = all.find("\xE2\x89\x88 100%") != std::string::npos; return 1.0; }   // "≈ 100%"
    return 0;
}

static void testQuotes() {
    std::map<std::string, std::map<std::string, std::vector<std::string>>> files;
    for (const Quote& q : quotes()) {
        if (!files.count(q.file)) files[q.file] = readExtract(q.file);
        const auto& blocks = files[q.file];
        const auto it = blocks.find(q.block);
        check(it != blocks.end(), std::string("extract block ") + q.file + " " + q.block);
        if (it == blocks.end()) continue;
        bool ok = false;
        const double v = parseQuote(it->second, q.column, ok);
        check(ok && rel(v, q.value, 1e-12), std::string("pdg value ") + q.block + ": table " + f(q.value) + ", source " + f(v));
        // the table's masses and widths are the quoted ones
        if (q.column == -1 || q.column == -2) {
            const int id = std::atoi(q.block + 3);
            const Particle* P = find(id);
            check(P && rel(q.column == -1 ? P->mass : P->width, q.value, 1e-15), std::string("table entry for ") + q.block);
        }
    }
    check(quotes().size() >= 50, "every PDG number is quoted (" + std::to_string(quotes().size()) + ")");
    // each decay mode's fraction is one of the quoted ones (K_L semileptonic: half the quoted sum per charge)
    for (const Particle& P : table())
        for (const Mode& m : P.modes) {
            bool found = false;
            for (const Quote& q : quotes()) if (q.column >= 0 && (rel(m.br, q.value, 1e-12) || rel(2 * m.br, q.value, 1e-12))) found = true;
            check(found, std::string("decay fraction of ") + P.name + " " + f(m.br) + " is quoted");
        }
    // lifetimes vs widths: hbar / tau for those with a mean life
    check(rel(meanLife(kMuon), 2.1969811e-6, 1e-15), "muon mean life");
    check(rel(meanLife(kZ), kHbarGeVs / 2.4955, 1e-12), "Z mean life is hbar / Gamma");
    check(rel(kHbarGeVs, 6.582119569e-25, 1e-9), "hbar in GeV s (CODATA 2022: 6.582 119 569... e-25)");
    check(rel(cTau(kKS), kC * 0.8954e-10, 1e-15), "K_S c tau");
}

// CODATA 2022 (data/collider/codata2022_allascii.txt, NIST): the value column of a named line, its spaces removed ("..." of an exact value dropped)
static double codata(const std::string& quantity) {
    std::ifstream in(std::string(PL_DATA_DIR) + "/collider/codata2022_allascii.txt");
    std::string l;
    while (std::getline(in, l)) {
        if (l.rfind(quantity, 0) != 0 || l.size() < 60 || l[quantity.size()] != ' ') continue;
        if (l.find_first_not_of(' ', quantity.size()) < 60) continue;            // a longer name that starts the same
        std::string v;
        const std::string col = l.substr(60, 25);
        for (std::size_t i = 0; i < col.size(); i++) {
            if (col.compare(i, 3, "...") == 0) { i += 2; continue; }
            if (col[i] != ' ') v += col[i];
        }
        return std::strtod(v.c_str(), nullptr);
    }
    return 0;
}
static void testCodata() {
    check(rel(kAlpha, codata("fine-structure constant"), 1e-15), "alpha is CODATA 2022's: " + f(codata("fine-structure constant")));
    check(rel(kMe * 1e3, codata("electron mass energy equivalent in MeV"), 1e-15), "m_e is CODATA 2022's");
    check(rel(kMp * 1e3, codata("proton mass energy equivalent in MeV"), 1e-15), "m_p is CODATA 2022's");
    check(rel(kC, codata("speed of light in vacuum"), 0), "c is CODATA 2022's");
    check(rel(kE, codata("elementary charge"), 1e-15) && rel(kH, codata("Planck constant"), 1e-15), "e and h are CODATA 2022's");
    check(rel(kHbarGeVs * 1e9, codata("reduced Planck constant in eV s"), 1e-9), "hbar in eV s from h and e is CODATA 2022's 6.582 119 569...");
    check(rel(mass(kElectron), kMe, 0) && rel(mass(kProton), kMp, 0), "the table's electron and proton are CODATA 2022's");
}

// ---- kinematics ----
static void testKinematics() {
    const double mpi = mass(kPiPlus), mmu = mass(kMuon);
    check(rel(twoBodyP(mpi, mmu, 0), (mpi * mpi - mmu * mmu) / (2 * mpi), 1e-14), "(49.17): pi -> mu nu momentum");
    const P4 P = fromMomentum({3, -4, 12}, 2.0);
    const P4 v{1.5, 0.3, -0.7, 0.4};
    const P4 lab = boostFromRest(v, P, 2.0), back = boostToRest(lab, P, 2.0);
    check(near(back.E, v.E, 1e-13) && near(back.px, v.px, 1e-13) && near(back.pz, v.pz, 1e-13), "boost there and back");
    check(near(lab.m2(), v.m2(), 1e-12), "a boost keeps the invariant mass");
    const P4 rest = boostToRest(P, P, 2.0);
    check(near(rest.E, 2.0, 1e-13) && near(rest.p(), 0, 1e-13), "the parent at rest in its own frame");
}

// ---- cross sections ----
static void testCrossSections() {
    const double a2 = kAlpha * kAlpha;
    for (double rs : {5.0, 10.0, 30.0}) {
        const double s = rs * rs;
        // 0.118.0 (REPORT, References changed on purpose): alpha runs, alpha(s) from the vacuum polarisation (ee_sim.h alphaQED); 0.117.0 used alpha(0)
        const double as2 = alphaQED(s) * alphaQED(s);
        check(alphaQED(s) > kAlpha, "alpha(s) > alpha(0) at sqrt s = " + f(rs));
        check(rel(sigmaBorn(rs, 0, -1, -0.5, true, false), 4 * kPi * as2 / (3 * s), 1e-12), "(51.3) at sqrt s = " + f(rs));
    }
    const double mt = mass(kTau);
    for (double rs : {3.6, 4.0, 6.0}) {
        const double b = std::sqrt(1 - 4 * mt * mt / (rs * rs));
        const double as2 = alphaQED(rs * rs) * alphaQED(rs * rs);   // (0.118.0: alpha(s), as above)
        check(rel(sigmaBorn(rs, mt, -1, -0.5, true, false), 4 * kPi * as2 / (3 * rs * rs) * b * (3 - b * b) / 2, 1e-12), "(51.2) integrated, tau pairs at " + f(rs));
    }
    check(sigma(Channel::TauTau, 3.5) == 0, "no tau pairs below threshold");
    // the Z alone at its peak: (51.1) with k = sqrt(s) / 2, B_in = B_out = Gamma_ll / Gamma, Gamma_ll from (51.24)
    {
        const double M = 91.1880, G = 2.4955, sw = 0.23154, GF = 1.1663785e-5;
        const double gll = std::sqrt(2.0) * GF * M * M * M / (6 * kPi) * ((-0.5 + sw) * (-0.5 + sw) + sw * sw);
        const double peak = 3 * kPi / (M * M / 4) * (gll / G) * (gll / G);
        check(rel(sigmaBorn(M, 0, -1, -0.5, false, true), peak, 1e-12), "the Z alone at its peak: (51.1) with (51.24): " + f(peak * kGeV2mb * 1e6) + " nb");
        // the full mu pair cross section near the Z is close to the Z alone (the photon part is small there)
        const double full = sigma(Channel::MuMu, M);
        check(full > 0.95 * peak && full < 1.05 * peak, "mu pairs at the Z: " + f(full * kGeV2mb * 1e6) + " nb");
    }
    // e+e- -> gamma gamma: (51.8) dsigma/dOmega = alpha^2 / (2s) (u^2 + t^2) / (t u), t = -s (1 - c)/2, u = -s (1 + c)/2, 2 pi in phi,
    // each pair once (identical photons): 1/2. Simpson's rule on |c| < kGammaCosMax.
    {
        const double rs = 10, s = rs * rs;
        const auto d = [&](double c) { const double t = -s * (1 - c) / 2, u = -s * (1 + c) / 2; return 0.5 * 2 * kPi * a2 / (2 * s) * (u * u + t * t) / (t * u); };
        const int n = 20000;
        const double h = 2 * kGammaCosMax / n;
        double sum = d(-kGammaCosMax) + d(kGammaCosMax);
        for (int i = 1; i < n; i++) sum += (i % 2 ? 4 : 2) * d(-kGammaCosMax + i * h);
        const double ref = sum * h / 3;
        check(rel(sigma(Channel::GammaGamma, rs), ref, 1e-9), "(51.8) integrated: " + f(ref));
        check(rel(dsigmaDcos(Channel::GammaGamma, rs, 0.3), d(0.3), 1e-12), "(51.8) at cos = 0.3");
        check(dsigmaDcos(Channel::GammaGamma, rs, 0.97) == 0, "no photons inside the beam cone");
    }
    // a narrow resonance at its peak: (51.1), J = 1, two spin-1/2 beams: 3 pi / k^2 B_in B_out
    {
        const double M = 3.096900, k2 = M * M / 4 - kMe * kMe;
        check(rel(sigma(Channel::JpsiMuMu, M), 3 * kPi / k2 * 0.05971 * 0.05961, 1e-12), "J/psi -> mu mu at its peak, (51.1)");
        const double Mu = 9.46040, ku = Mu * Mu / 4 - kMe * kMe;
        check(rel(sigma(Channel::UpsTauTau, Mu), 3 * kPi / ku * 0.0239 * 0.0260, 1e-12), "Upsilon(1S) -> tau tau at its peak, (51.1)");
    }
    // the Breit-Wigner shape
    {
        const double M = mass(kZ), G = find(kZ)->width;
        check(near(bwShape(M * M, M, G), 1.0, 1e-15), "Breit-Wigner: 1 at the Z mass");
        double best = 0, at = 0;
        for (int i = -2000; i <= 2000; i++) { const double rs = M + i * 1e-4; const double v = bwShape(rs * rs, M, G); if (v > best) { best = v; at = rs; } }
        check(near(at, M, 1e-4), "Breit-Wigner: its peak at the PDG Z mass (" + f(at) + ")");
        const auto half = [&](double lo, double hi) {
            for (int i = 0; i < 200; i++) { const double c = 0.5 * (lo + hi); ((bwShape(c * c, M, G) < 0.5) == (lo < M) ? lo : hi) = c; }
            return 0.5 * (lo + hi);
        };
        const double a = half(M - 5, M), b = half(M, M + 5);
        check(rel(b * b - a * a, 2 * M * G, 1e-12), "Breit-Wigner: full width 2 M Gamma in s");
        check(rel(b - a, std::sqrt(M * M + M * G) - std::sqrt(M * M - M * G), 1e-10), "Breit-Wigner: full width in sqrt s, exact");
        check(rel(b - a, G, 2e-4), "Breit-Wigner: full width in sqrt s is Gamma_Z (" + f(b - a) + " GeV)");
    }
    // the Natural mix: only channels open at this energy
    Rng r(7);
    bool ok = false;
    { bool all = true; for (int i = 0; i < 200; i++) { const Channel c = pickChannel(Process::Natural, 2.0, r, ok); all = all && ok && (c == Channel::MuMu || c == Channel::GammaGamma || c == Channel::Bhabha || c == Channel::QQbar); }
      // 0.118.0 (REPORT, References changed on purpose): Bhabha and q qbar (from kQQMinSqrtS = 2 GeV) are in the mix; still no tau pairs below 2 m_tau
      // 0.129.0 (REPORT, References changed on purpose): running alpha_s changed sigma(q qbar), so the random stream drew one phi(1020) tail event (sigma > 0 at 2 GeV).
      // The check is now: every pick is open at 2 GeV, and never tau pairs (below 2 m_tau) or W pairs (below 2 M_W).
      (void)all;
      Rng r2(7);
      bool open = true;
      for (int i = 0; i < 200; i++) { const Channel c = pickChannel(Process::Natural, 2.0, r2, ok); open = open && ok && sigma(c, 2.0) > 0 && c != Channel::TauTau && c != Channel::WW; }
      check(open, "at 2 GeV: only open channels, no tau pairs, no W pairs"); }
}

// ---- events ----
static void conservation(const Event& e, double B, const std::string& what) {
    const Reco r = reconstruct(e, B);
    if (B == 0) {
        const P4 t = r.visible + r.invisible;
        check(near(t.E, e.sqrtS, 1e-10) && near(t.px, 0, 1e-10) && near(t.py, 0, 1e-10) && near(t.pz, 0, 1e-10), "four-momentum conserved: " + what);
        check(near(r.metX, r.invisible.px, 1e-10) && near(r.metY, r.invisible.py, 1e-10), "missing p_T is the neutrinos' p_T: " + what);
    }
    for (std::size_t i = 0; i < r.tracks.size(); i++) {
        const Track& t = r.tracks[i];
        if (t.end_ != End::Decay) continue;
        P4 sum;
        int n = 0;
        for (const Track& k : r.tracks) if (k.parentTrack == static_cast<int>(i)) { sum = sum + k.p0; n++; }
        const P4 d = sum - t.p1;
        check(n >= 2 && near(d.E, 0, 1e-10) && near(d.px, 0, 1e-10) && near(d.py, 0, 1e-10) && near(d.pz, 0, 1e-10), "vertex conserves four-momentum: " + what);
    }
}

static void testEvents() {
    const struct { Channel c; double rs; } runs[] = {
        {Channel::MuMu, 91.1880}, {Channel::TauTau, 91.1880}, {Channel::TauTau, 10.0}, {Channel::GammaGamma, 10.0},
        {Channel::JpsiEE, 3.096900}, {Channel::JpsiMuMu, 3.096900}, {Channel::UpsEE, 9.46040}, {Channel::UpsMuMu, 9.46040},
        {Channel::UpsTauTau, 9.46040}, {Channel::PhiKK, 1.019460}, {Channel::PhiKSKL, 1.019460}};
    const int before = g_failed;
    for (const auto& run : runs)
        for (std::uint64_t seed = 1; seed <= 40; seed++) {
            const Event e = generate(run.c, run.rs, seed);
            check(e.ok, std::string("event made: ") + channelName(run.c));
            for (double B : {0.0, 2.0, 4.0}) conservation(e, B, std::string(channelName(run.c)) + " seed " + std::to_string(seed) + " B " + f(B));
            if (g_failed > before + 20) return;
        }
    // invariant masses
    const auto pairMass = [](Channel c, double rs, double B) { const Event e = generate(c, rs, 3); return reconstruct(e, B).pairMass; };
    check(near(pairMass(Channel::MuMu, 91.1880, 2), 91.1880, 1e-10), "mu pair mass at the Z: " + f(pairMass(Channel::MuMu, 91.1880, 2)));
    check(near(pairMass(Channel::JpsiEE, 3.096900, 2), 3.096900, 1e-10), "J/psi -> e e pair mass");
    check(near(pairMass(Channel::UpsMuMu, 9.46040, 2), 9.46040, 1e-10), "Upsilon(1S) -> mu mu pair mass");
    {
        int found = 0;
        for (std::uint64_t seed = 1; seed < 200 && found < 20; seed++) {
            const Reco r = reconstruct(single(kKS, {1.0, 0.5, 2.0}, seed), 2.0);
            if (r.tracks.empty() || r.tracks[0].end_ != End::Decay) continue;
            P4 s;
            for (const Track& k : r.tracks) if (k.parentTrack == 0) s = s + k.p0;
            check(near(s.m(), mass(kKS), 1e-10), "K_S daughters' invariant mass " + f(s.m()));
            found++;
        }
        check(found == 20, "K_S decays inside the detector");
    }
    // the same event re-curves with the field: same particles, same production momenta
    {
        const Event e = generate(Channel::TauTau, 10.0, 11);
        const Reco a = reconstruct(e, 1.0), b = reconstruct(e, 3.0);
        check(a.tracks.size() >= 4 && a.tracks[0].id == b.tracks[0].id && near(a.tracks[0].p0.px, b.tracks[0].p0.px, 0) && near(a.tracks[0].radius * 1.0, b.tracks[0].radius * 3.0, 1e-12),
              "a changed field re-curves the same event (R B fixed)");
    }
    // a determined event: the same seed gives the same event
    {
        const Event a = generate(Process::Natural, 91.1880, 42), b = generate(Process::Natural, 91.1880, 42);
        check(a.parts.size() == b.parts.size() && a.parts[0].p.px == b.parts[0].p.px, "the same seed gives the same event");
    }
    // the angular distribution of mu pairs well below the Z: (51.2), 1 + c^2: <c^2> = 2/5 over [-1, 1] at beta = 1
    {
        double s2 = 0;
        const int n = 20000;
        for (int i = 0; i < n; i++) { const Event e = generate(Channel::MuMu, 10.0, 1000 + static_cast<std::uint64_t>(i)); const double c = e.parts[0].p.pz / e.parts[0].p.p(); s2 += c * c; }
        // the Z changes <c^2> at 10 GeV by less than 1e-3; the statistics: sd(c^2) / sqrt n
        check(near(s2 / n, 0.4, 4 * 0.3 / std::sqrt(static_cast<double>(n)) + 1e-3), "(51.2): <cos^2> of mu pairs at 10 GeV " + f(s2 / n));
    }
}

static void testHelix() {
    const double B = 2.0;
    const P4 p = fromMomentum({1.0, 0, 0}, mass(kMuon));
    const double R = 1.0 / (0.299792458 * B);
    check(rel(helixRadius(1.0, 1, B), R, 1e-15), "R = p_T / (0.2998 |q| B): " + f(R) + " m");
    V3 x;
    P4 q;
    helixAt({0, 0, 0}, p, +1, B, kPi * R, x, q);
    check(near(x.x, 0, 1e-12) && near(x.y, -2 * R, 1e-12) && near(q.px, -1, 1e-12), "mu+ in B > 0: half a clockwise turn ends at (0, -2R)");
    helixAt({0, 0, 0}, p, -1, B, kPi * R, x, q);
    check(near(x.y, 2 * R, 1e-12), "mu-: anticlockwise");
    helixAt({0, 0, 0}, p, +1, 0.0, 2.0, x, q);
    check(near(x.x, 2, 1e-15) && x.y == 0, "B = 0: a straight line");
    const P4 p3 = fromMomentum({0.6, 0.8, 1.5}, mass(kMuon));
    helixAt({0, 0, 0}, p3, +1, B, 1.7, x, q);
    check(rel(q.p(), p3.p(), 1e-14) && rel(q.pz, p3.pz, 1e-15) && near(x.z, 1.7 * 1.5 / p3.p(), 1e-14), "a helix keeps |p| and p_z");
    // the detector's tracks at B = 0 are straight
    const Reco r = reconstruct(generate(Channel::MuMu, 10.0, 5), 0.0);
    for (const Track& t : r.tracks) {
        bool straight = t.radius == 0;
        for (const V3& v : t.pts) {
            const V3 d = v - t.start;
            const double cr = std::hypot(d.y * t.p0.pz - d.z * t.p0.py, d.z * t.p0.px - d.x * t.p0.pz) + std::fabs(d.x * t.p0.py - d.y * t.p0.px);
            if (cr > 1e-9 * (1 + d.norm())) straight = false;
        }
        check(straight, "B = 0: straight tracks");
    }
    const Reco r2 = reconstruct(generate(Channel::MuMu, 10.0, 5), B);
    for (const Track& t : r2.tracks) check(rel(t.radius, t.p0.pt() / (0.299792458 * B), 1e-14) && t.turn == (t.charge > 0 ? -1 : 1), "track radius and turn");
}

static void testTimeDilation() {
    for (const int id : {kKS, kTau}) {
        const V3 p{0, 0, id == kKS ? 2.0 : 5.0};
        const double bg = p.norm() / mass(id);
        double sum = 0;
        const int n = 100000;
        for (int i = 0; i < n; i++) {
            const Event e = single(id, p, 77 + static_cast<std::uint64_t>(i));
            sum += bg * e.parts[0].properLength;
        }
        const double ref = bg * cTau(id);
        check(near(sum / n, ref, 4 * ref / std::sqrt(static_cast<double>(n))), std::string("mean lab decay length beta gamma c tau of ") + symbol(id) + ": " + f(sum / n) + " m vs " + f(ref));
        const Reco r = reconstruct(single(id, p, 5), 2.0);
        check(rel(r.tracks[0].decayLength, bg * single(id, p, 5).parts[0].properLength, 1e-14), "the track's decay length is beta gamma x its proper length");
    }
}

static void testMichel() {
    // mu- -> e- nubar_e nu_mu at rest: x = 2 E_e / m_mu; Michel (57.3) at rho = 3/4, eta = 0 (the SM values, the extract's sm.rho) and m_e -> 0:
    // the spectrum x^2 (3 - 2x) on [0, 1], <x> = 7/10, <x^2> = 8/15
    Rng r(3);
    const double M = mass(kMuon), ms[3] = {mass(kElectron), 0, 0};
    double s1 = 0, s2 = 0;
    const int n = 200000;
    for (int i = 0; i < n; i++) {
        P4 out[3];
        if (!vaDecayAtRest(M, ms, r, out)) { check(false, "V-A decay made"); return; }
        const double x = 2 * out[0].E / M;
        s1 += x; s2 += x * x;
    }
    const double sd1 = std::sqrt(8.0 / 15 - 0.49);
    check(near(s1 / n, 0.7, 4 * sd1 / std::sqrt(static_cast<double>(n)) + 2e-4), "Michel <x> = 7/10: " + f(s1 / n));
    check(near(s2 / n, 8.0 / 15, 4 * 0.25 / std::sqrt(static_cast<double>(n)) + 2e-4), "Michel <x^2> = 8/15: " + f(s2 / n));
}

static void testSignatures() {
    const double B = 2.0;
    const auto one = [&](int id, const V3& p) { return reconstruct(single(id, p, 9), B); };
    {
        const Reco r = one(kElectron, {5, 0, 0.5});
        check(r.tracks.size() == 1 && r.tracks[0].end_ == End::Ecal && r.deposits.size() == 1 && r.deposits[0].layer == Layer::Ecal &&
              rel(r.deposits[0].E, r.tracks[0].p0.E, 1e-15) && r.hits.size() == kSiliconLayers, "electron: a track and its whole energy in the ECAL");
    }
    {
        const Reco r = one(kPhoton, {5, 0, 0.5});
        check(r.tracks.size() == 1 && r.tracks[0].end_ == End::Ecal && r.deposits.size() == 1 && r.hits.empty() && r.tracks[0].radius == 0, "photon: no track, all in the ECAL");
    }
    {
        const Reco r = one(-kMuon, {5, 0, 0.5});
        int mu = 0, si = 0;
        for (const Hit& h : r.hits) (h.muon ? mu : si)++;
        check(r.tracks[0].end_ == End::Exit && r.deposits.empty() && si == kSiliconLayers && mu == kMuonStations && r.tracks[0].visible, "muon: tracker and muon-station hits, leaves the detector");
    }
    {
        const Reco r = one(kNuMu, {5, 0, 0.5});
        check(r.tracks[0].end_ == End::Exit && r.deposits.empty() && r.hits.empty() && !r.tracks[0].visible && near(r.invisible.pt(), 5, 1e-12) && r.met == 0,
              "neutrino: unseen (no hits, no energy; alone in its event, nothing visible to balance)");
    }
    {
        const Reco r = one(kElectron, {0.1, 0, 0});
        check(r.tracks[0].end_ == End::Looper, "a 0.1 GeV electron curls in the tracker at 2 T (R = 17 cm)");
    }
}

static void testLab() {
    // the settings: kept and read back, bad values to the defaults or the range's edge
    Settings s = settingsDefaults();
    s.sqrtS = 9.4604; s.B = 0.5; s.process = Process::TauTau; s.ecal = false; s.endOn = true; s.yaw = 0.3; s.pitch = -0.2; s.zoom = 40; s.seed = 123456789012ull;
    std::map<std::string, std::string> m;
    saveSettings(s, m);
    const Settings t = loadSettings(m);
    check(t.sqrtS == s.sqrtS && t.B == s.B && t.process == s.process && !t.ecal && t.hcal && t.endOn && t.yaw == s.yaw && t.pitch == s.pitch && t.zoom == s.zoom && t.seed == s.seed, "settings kept and read back");
    m["b"] = "9"; m["sqrts"] = "x"; m["zoom"] = "0"; m["process"] = "nonsense";
    const Settings u = loadSettings(m);
    check(u.B == kBMax && u.sqrtS == 91.1880 && u.zoom == kZoomMin && u.process == Process::Natural, "bad settings: the range's edge or the default");
    setProcess(s, Process::PhiKaons);
    check(s.sqrtS == mass(kPhi), "the phi showcase sets sqrt s to the phi's mass");
    {   std::map<std::string, std::string> q;
        saveSettings(settingsDefaults(), q);
        q["process"] = "phi";
        check(loadSettings(q).sqrtS == mass(kPhi), "the phi showcase read back: at the phi's mass, whatever sqrt s was kept"); }
    // the event and its field: a new field re-curves the same event
    Settings a = settingsDefaults();
    a.process = Process::MuMu;
    State st;
    check(refresh(a, st) && st.event.ok && st.reco.tracks.size() == 2, "the first event");
    const double px = st.event.parts[0].p.px, r2 = st.reco.tracks[0].radius;
    a.B = 1.0;
    check(refresh(a, st) && st.event.parts[0].p.px == px && rel(st.reco.tracks[0].radius, 2 * r2, 1e-14), "B halved: the same event, the radius doubled");
    check(!refresh(a, st), "nothing changed: nothing made again");
    a.B = 0;
    refresh(a, st);
    check(st.reco.tracks[0].radius == 0, "B = 0: straight");
    const std::uint64_t seed0 = a.seed;
    collide(a, st);
    check(a.seed == seed0 + 1 && st.event.parts[0].p.px != px, "Collide: the next event");
    // the projection: end-on, x to the right and y up; the 3D view keeps lengths along the screen's axes
    Settings e = settingsDefaults();
    e.endOn = true;
    const Projection P = projection(e, 1000, 800, 500, 400);
    double x = 0, y = 0, d = 0;
    P.toScreen({1, 0, 3}, x, y, d);
    check(near(x, 500 + P.scale, 1e-9) && near(y, 400, 1e-9), "end-on: x to the right, z along the view");
    P.toScreen({0, 1, 0}, x, y, d);
    check(near(x, 500, 1e-9) && near(y, 400 - P.scale, 1e-9), "end-on: y up");
    const Projection Q = projection(settingsDefaults(), 1000, 800, 500, 400);
    const V3 v = Q.viewDir();
    double vx = 0, vy = 0, vd = 0, ox = 0, oy = 0, od = 0;
    Q.toScreen(v, vx, vy, vd); Q.toScreen({0, 0, 0}, ox, oy, od);
    check(near(vx, ox, 1e-9) && near(vy, oy, 1e-9) && near(vd, -1, 1e-12), "3D: the view direction is the screen's depth");
    // picking: a click on a track's drawn path finds it
    const Projection Pe = projection(e, 1000, 800, 500, 400);
    const Track& tr = st.reco.tracks[0];
    double tx = 0, ty = 0, td = 0;
    Pe.toScreen(tr.pts[tr.pts.size() / 2], tx, ty, td);
    check(pickTrack(st.reco, Pe, tx + 1, ty, 6) == 0, "a click on the track picks it");
}

static void testVisibilitySettings() {
    const Settings d = settingsDefaults();
    check(!d.showNeutrinos && d.showMet, "visibility defaults: neutrinos off, missing pT on");
    {   // 0.106.0: the RICH radiator is kept by its key
        check(d.radiator == 0, "the RICH radiator's default is the first (C5F12 gas)");
        Settings r = d;
        r.radiator = 2;
        std::map<std::string, std::string> mm;
        saveSettings(r, mm);
        check(mm["rich"] == "silica" && loadSettings(mm).radiator == 2, "the RICH radiator is saved and loaded by its key");
        mm["rich"] = "nonsense";
        check(loadSettings(mm).radiator == 0, "an unknown radiator key loads the default");
    }
    Settings s = d;
    s.showNeutrinos = true;
    s.showMet = false;
    std::map<std::string, std::string> m;
    saveSettings(s, m);
    const Settings t = loadSettings(m);
    check(t.showNeutrinos && !t.showMet, "visibility settings round-trip");
    // 0.104.0 settings file without neutrinos/met keys keeps new defaults
    m.erase("neutrinos");
    m.erase("met");
    const Settings legacy = loadSettings(m);
    check(!legacy.showNeutrinos && legacy.showMet, "0.104.0 settings without visibility keys: neutrinos off, missing pT on");
}

static void testDiscovery() {
    // 1. Energy scan across all four PDG 2025 resonance windows
    for (int wi = 0; wi < static_cast<int>(ScanWindow::Count); wi++) {
        const ScanWindow w = static_cast<ScanWindow>(wi);
        ScanInput in;
        in.window = w;
        in.process = Process::Natural;
        in.nPoints = 41;
        in.targetPeakCounts = 1000;
        in.seed = 42 + static_cast<std::uint64_t>(wi);
        const ScanResult r = runScanCpu(in);
        check(r.points.size() == 41, std::string("scan ") + scanWindowName(w) + ": 41 energy points");
        if (w == ScanWindow::WW) {
            // 0.129.0: the W pair window is a threshold, not a resonance. Its own checks are in test_collider0129.inc.
            double expSum = 0.0;
            for (const ScanPoint& pt : r.points) expSum += pt.sigmaTheoryNb * r.lumiNbInv;
            check(std::fabs(static_cast<double>(r.totalCounts) - expSum) <= 5.0 * std::sqrt(std::max(1.0, expSum)),
                  std::string("scan ") + scanWindowName(w) + ": Poisson total matches theory (" + std::to_string(r.totalCounts) + " vs " + f(expSum) + ")");
            continue;
        }
        // Peak of theory curve at saved PDG mass
        std::size_t peakI = 0;
        for (std::size_t i = 1; i < r.points.size(); i++)
            if (r.points[i].sigmaTheoryNb > r.points[peakI].sigmaTheoryNb) peakI = i;
        const double step = (r.points.back().sqrtS - r.points.front().sqrtS) / 40.0;
        check(std::fabs(r.points[peakI].sqrtS - r.pdgMass) <= step * 1.01,
              std::string("scan ") + scanWindowName(w) + ": theory peaks at PDG mass (" + f(r.points[peakI].sqrtS) + " vs " + f(r.pdgMass) + ")");
        // FWHM above continuum baseline matches saved PDG width
        const double base = std::min(r.points.front().sigmaTheoryNb, r.points.back().sigmaTheoryNb);
        const double half = base + 0.5 * (r.points[peakI].sigmaTheoryNb - base);
        auto cross = [&](std::size_t a, std::size_t b) {
            const double ya = r.points[a].sigmaTheoryNb, yb = r.points[b].sigmaTheoryNb;
            const double frac = (half - ya) / (yb - ya);
            return r.points[a].sqrtS + frac * (r.points[b].sqrtS - r.points[a].sqrtS);
        };
        double eLo = r.points.front().sqrtS, eHi = r.points.back().sqrtS;
        for (std::size_t i = peakI; i > 0; i--)
            if (r.points[i - 1].sigmaTheoryNb <= half && r.points[i].sigmaTheoryNb >= half) { eLo = cross(i - 1, i); break; }
        for (std::size_t i = peakI; i + 1 < r.points.size(); i++)
            if (r.points[i].sigmaTheoryNb >= half && r.points[i + 1].sigmaTheoryNb <= half) { eHi = cross(i, i + 1); break; }
        const double fwhm = eHi - eLo;
        check(rel(fwhm, r.pdgWidth, 0.08),
              std::string("scan ") + scanWindowName(w) + ": FWHM matches PDG width (" + f(fwhm) + " vs " + f(r.pdgWidth) + ")");
        // Poisson-sampled scan total matches expected theory sum within 5 sigma
        double expSum = 0.0;
        for (const ScanPoint& pt : r.points) expSum += pt.sigmaTheoryNb * r.lumiNbInv;
        check(std::fabs(static_cast<double>(r.totalCounts) - expSum) <= 5.0 * std::sqrt(std::max(1.0, expSum)),
              std::string("scan ") + scanWindowName(w) + ": Poisson total matches theory (" + std::to_string(r.totalCounts) + " vs " + f(expSum) + ")");
    }

    // 2. Invariant-mass histogram: ideal e+e- -> mu+mu-
    {
        BurstInput in;
        in.process = Process::MuMu;
        in.sqrtS = mass(kZ);
        in.count = 1000;
        in.resolution = Resolution::Ideal;
        in.nBins = 60;
        in.seed = 123;
        const BurstResult r = runBurstCpu(in);
        std::uint32_t sumBins = r.underflow + r.overflow;
        for (std::uint32_t c : r.bins) sumBins += c;
        check(r.total == 1000u && sumBins == 1000u, "ideal burst: binned + under/overflow == N");
        const int expectBin = static_cast<int>((in.sqrtS - r.massMin) / (r.massMax - r.massMin) * r.nBins);
        check(expectBin >= 0 && expectBin < r.nBins && r.bins[static_cast<std::size_t>(expectBin)] == 1000u,
              "ideal e+e- -> mu+mu-: all events land in the bin containing sqrt(s)");
        check(near(r.meanMass, in.sqrtS, 1e-9) && r.stdMass < 1e-9, "ideal e+e- -> mu+mu-: exact mean and zero spread");
        // mergeBurst doubles counts
        BurstResult acc = r;
        mergeBurst(acc, r);
        check(acc.total == 2000u && acc.bins[static_cast<std::size_t>(expectBin)] == 2000u && near(acc.meanMass, in.sqrtS, 1e-9),
              "mergeBurst accumulates counts and stats");
    }

    // 3. Invariant-mass histogram: measured resolution smearing matches configured Gaussian sigma
    {
        BurstInput in;
        in.process = Process::MuMu;
        in.sqrtS = mass(kZ);
        in.count = 4000;
        in.resolution = Resolution::Measured;
        in.resParams.trackA = 0.0;               // pure constant 2% track momentum resolution => sigma_M / M = 0.02 / sqrt(2)
        in.resParams.trackB = 0.02;
        in.nBins = 60;
        in.seed = 456;
        const BurstResult r = runBurstCpu(in);
        std::uint32_t sumBins = r.underflow + r.overflow;
        for (std::uint32_t c : r.bins) sumBins += c;
        check(r.total == 4000u && sumBins == 4000u, "smeared burst: binned + under/overflow == N");
        const double wantSigma = in.sqrtS * 0.02 / std::sqrt(2.0);
        check(rel(r.stdMass, wantSigma, 0.06),
              "measured resolution: sample std dev matches Gaussian sigma (" + f(r.stdMass) + " vs " + f(wantSigma) + ")");
    }
}

// ---- 0.106.0: Cherenkov light ----
static double numberAfter(const std::string& text, const std::string& key, bool& ok) {
    ok = false;
    const std::size_t at = text.find(key);
    if (at == std::string::npos) return 0;
    const char* c = text.c_str() + at + key.size();
    char* end = nullptr;
    const double v = std::strtod(c, &end);
    ok = end != c;
    return v;
}
static void testCherenkov() {
    // 1. the radiators' indices are the saved PDG 2025 Review 35 lines
    const auto ex = readExtract("pdg2025_detectors.extract.txt");
    std::string all;
    for (const auto& kv : ex) for (const std::string& l : kv.second) all += l + " ";
    bool ok1 = false, ok2 = false, ok3 = false;
    const double nSilica = numberAfter(all, "fused silica radiator (n = ", ok1);
    const double nC5 = numberAfter(all, "C5 F12 , n = ", ok2);
    const double nC6 = numberAfter(all, "C6 F14 , n = ", ok3);
    check(ok1 && ok2 && ok3, "the three indices are in the saved Review 35 lines");
    const std::map<std::string, double> want = {{"silica", nSilica}, {"c5f12", nC5}, {"c6f14", nC6}};
    check(radiators().size() == want.size(), "three radiators (aerogel has only a range in the source: left out)");
    for (const Radiator& r : radiators()) {
        const auto it = want.find(r.key);
        check(it != want.end() && rel(r.n, it->second, 1e-15), std::string("radiator ") + r.key + ": n = " + f(r.n) + " is the saved line's");
    }
    const double mPi = mass(kPiPlus), mK = mass(kKPlus), mP = mass(kProton);
    // 2. threshold: no light below p_thr = m / sqrt(n^2 - 1), light just above
    for (const Radiator& r : radiators()) {
        for (int id : {kElectron, kMuon, kPiPlus, kKPlus, kProton}) {
            const double m = mass(id);
            const double pt = cherenkovThreshold(m, r.n);
            check(rel(pt, m / std::sqrt(r.n * r.n - 1.0), 1e-12), std::string("threshold formula ") + r.key + " " + std::to_string(id));
            check(near(r.n * pt / std::sqrt(pt * pt + m * m), 1.0, 1e-12), std::string("n beta = 1 at threshold ") + r.key + " " + std::to_string(id));
            const double below = pt * (1.0 - 1e-6), above = pt * (1.0 + 1e-6);
            check(cherenkovAngle(below, m, r.n) == 0.0 && !cherenkovEmits(below, m, r.n) && cherenkovYieldRel(below, m, r.n) == 0.0,
                  std::string("no light below threshold ") + r.key + " " + std::to_string(id));
            check(cherenkovAngle(above, m, r.n) > 0.0 && cherenkovEmits(above, m, r.n) && cherenkovYieldRel(above, m, r.n) > 0.0,
                  std::string("light just above threshold ") + r.key + " " + std::to_string(id));
        }
    }
    // 3. p >> m: cos theta_c -> 1/n
    for (const Radiator& r : radiators()) {
        const double c = std::cos(cherenkovAngle(1e6, mPi, r.n));
        check(near(c, 1.0 / r.n, 1e-10), std::string("cos theta_c -> 1/n for p >> m, ") + r.key + " (" + f(c - 1.0 / r.n) + ")");
        check(near(cherenkovAngle(1e6, mPi, r.n), cherenkovMaxAngle(r.n), 1e-10) && near(cherenkovMaxAngle(r.n), std::acos(1.0 / r.n), 1e-15),
              std::string("the largest angle acos(1/n), ") + r.key);
    }
    // 4. theta_c = acos(1/(n beta)) (Eq. (34.41)) away from the threshold, and the relative yield sin^2 theta_c / (1 - 1/n^2) (Eq. (34.43))
    double worst = 0;
    for (const Radiator& r : radiators())
        for (int id : {kElectron, kMuon, kPiPlus, kKPlus, kProton})
            for (double k : {1.5, 3.0, 10.0, 100.0}) {
                const double m = mass(id), p = k * cherenkovThreshold(m, r.n);
                const double beta = p / std::sqrt(p * p + m * m);
                const double th = std::acos(1.0 / (r.n * beta));
                worst = std::max(worst, std::fabs(cherenkovAngle(p, m, r.n) - th));
                const double s2 = std::sin(th);
                check(rel(cherenkovYieldRel(p, m, r.n), s2 * s2 / (1.0 - 1.0 / (r.n * r.n)), 1e-8), std::string("relative yield ") + r.key + " " + std::to_string(id) + " " + f(k));
            }
    check(worst < 1e-9, "theta_c = acos(1/(n beta)) within 1e-9 rad (" + f(worst) + ")");
    // 5. one momentum, three masses: the lighter particle has the wider ring
    const double nC5F12 = nC5, nC6F14 = nC6;
    const double a20pi = cherenkovAngle(20, mPi, nC5F12), a20K = cherenkovAngle(20, mK, nC5F12), a20p = cherenkovAngle(20, mP, nC5F12);
    check(a20pi > a20K && a20K > a20p && a20p > 0, "C5F12 at 20 GeV/c: theta(pi) > theta(K) > theta(p) > 0 (" + f(a20pi) + ", " + f(a20K) + ", " + f(a20p) + ")");
    const double a10K = cherenkovAngle(10, mK, nC5F12), a10p = cherenkovAngle(10, mP, nC5F12);
    check(a10K > 0 && a10p == 0, "C5F12 at 10 GeV/c: the kaon shines, the proton is below its threshold");
    const double a3pi = cherenkovAngle(3, mPi, nC6F14), a3K = cherenkovAngle(3, mK, nC6F14), a3p = cherenkovAngle(3, mP, nC6F14);
    check(a3pi > a3K && a3K > a3p && a3p > 0, "C6F14 at 3 GeV/c: theta(pi) > theta(K) > theta(p) > 0");
    // 6. the five hypotheses
    const std::vector<Hypothesis> h = cherenkovHypotheses(20, nC5F12);
    const int ids[5] = {kElectron, kMuon, kPiPlus, kKPlus, kProton};
    check(h.size() == 5, "five hypotheses: e, mu, pi, K, p");
    for (std::size_t i = 0; i < h.size() && i < 5; i++)
        check(h[i].id == ids[i] && h[i].mass == mass(ids[i]) && h[i].theta == cherenkovAngle(20, mass(ids[i]), nC5F12) && h[i].emits == (h[i].theta > 0),
              "hypothesis " + std::to_string(ids[i]));
}

// ---- 0.106.0: initial-state radiation ----
static void testIsr() {
    // 1. the integral of the radiator against its closed form (Benayoun et al. 1999, Eq. (8), first order)
    for (double rs : {1.019461, 3.0969, 9.4603, 91.188}) {
        const double s = rs * rs, b = isrBeta(s), d = isrDelta(s), xm = kIsrXMax;
        const double L = std::log(s / (kMe * kMe));
        check(rel(isrL(s), L, 1e-14) && rel(b, 2 * kAlpha / kPi * (L - 1), 1e-14) && rel(d, 1 + kAlpha / kPi * (1.5 * L + kPi * kPi / 3 - 2), 1e-14),
              "beta, Delta and L at " + f(rs) + " GeV");
        const double flat = d * std::pow(xm, b) - b / 2 * (2 * xm - xm * xm / 2);
        const double lin = d * (std::pow(xm, b) - b * std::pow(xm, b + 1) / (b + 1)) - b / 2 * (2 * xm - 1.5 * xm * xm + xm * xm * xm / 3);
        const double gFlat = isrConvolve(rs, [](double) { return 1.0; });
        const double gLin = isrConvolve(rs, [rs](double r) { return (r / rs) * (r / rs); });
        check(rel(gFlat, flat, 1e-6), "ISR of a flat sigma_0 at " + f(rs) + " GeV: " + f(gFlat) + " vs closed form " + f(flat));
        check(rel(gLin, lin, 1e-6), "ISR of sigma_0 = s'/s at " + f(rs) + " GeV: " + f(gLin) + " vs closed form " + f(lin));
    }
    // 2. Z and J/psi: the peak is lowered, the tail is above the mass, alpha -> 0 and ISR off are the Born curve
    for (ScanWindow w : {ScanWindow::Z, ScanWindow::Jpsi, ScanWindow::Upsilon, ScanWindow::Phi}) {
        int id = 0;
        double M = 0, G = 0, e0 = 0, e1 = 0;
        windowRange(w, id, M, G, e0, e1);
        const std::string n = scanWindowName(w);
        const double born = sigmaProcessNb(Process::Natural, M), isr = sigmaProcessIsrNb(Process::Natural, M);
        check(isr < born, n + ": the ISR peak is lower than the Born peak (" + f(isr) + " vs " + f(born) + " nb)");
        const double up = sigmaProcessIsrNb(Process::Natural, M + 2 * G), dn = sigmaProcessIsrNb(Process::Natural, M - 2 * G);
        // 0.118.0 (REPORT, References changed on purpose): at the phi the natural mix is mostly Bhabha (falling as 1/s) and the phi's width grows with p_K^3,
        // so the Born curve itself is lower at M + 2 Gamma. The radiative tail is then shown as ISR / Born, raised above the mass and lowered below it.
        const double bUp = sigmaProcessNb(Process::Natural, M + 2 * G), bDn = sigmaProcessNb(Process::Natural, M - 2 * G);
        if (w == ScanWindow::Phi) check(up / bUp > 1.0 && up / bUp > dn / bDn, n + ": radiative tail, ISR / Born at M + 2 Gamma > 1 and > at M - 2 Gamma (" + f(up / bUp) + " vs " + f(dn / bDn) + ")");
        else check(up > dn, n + ": radiative tail, sigma(M + 2 Gamma) > sigma(M - 2 Gamma) (" + f(up) + " vs " + f(dn) + " nb)");
        for (double e : {M - 2 * G, M, M + 2 * G}) {
            const double b0 = sigmaProcessNb(Process::Natural, e), a0 = sigmaProcessIsrNb(Process::Natural, e, 1e-9);
            check(rel(a0, b0, 1e-6), n + ": alpha -> 0 gives the Born cross section at " + f(e) + " (" + f(a0) + " vs " + f(b0) + ")");
            const double fine = sigmaProcessIsrNb(Process::Natural, e, kAlpha, 16 * kIsrNodes), ours = sigmaProcessIsrNb(Process::Natural, e);
            check(rel(ours, fine, 2e-5), n + ": the quadrature has converged at " + f(e) + " (" + f(ours) + " vs " + f(fine) + " with 16x the nodes)");
        }
        ScanInput in;
        in.window = w;
        in.nPoints = 21;
        in.seed = 9;
        const ScanResult off = runScanCpu(in);
        in.isr = true;
        const ScanResult on = runScanCpu(in);
        bool same = true, isrCurve = true;
        for (std::size_t i = 0; i < off.points.size(); i++) {
            same = same && off.points[i].sigmaTheoryNb == sigmaProcessNb(Process::Natural, off.points[i].sqrtS);
            isrCurve = isrCurve && on.points[i].sigmaTheoryNb == sigmaProcessIsrNb(Process::Natural, on.points[i].sqrtS);
        }
        check(same, n + ": ISR off: the scan's theory is the Born cross section");
        check(isrCurve && on.lumiNbInv == off.lumiNbInv, n + ": ISR on: the scan's theory is the ISR cross section, the same luminosity");
    }
    // 3. PDG 2025 Review 55: ISR effects at the Z are "large (~25 %)": the peak lowered by 20-30 % here
    const double mz = mass(kZ);
    const double drop = 1.0 - sigmaProcessIsrNb(Process::MuMu, mz) / sigmaProcessNb(Process::MuMu, mz);
    check(drop > 0.20 && drop < 0.30, "Z peak lowered by about 25 % (" + f(100 * drop) + " %)");
}

// ---- 0.106.0: Discovery's decay-or-stop test with the barrel and the end caps ----
static Event kshortAlong(double cosT, double flight) {
    // one K0S with |p| = 1 GeV/c at polar angle theta, decaying to pi+ pi- after a lab flight `flight` (m)
    Event e;
    e.ok = true;
    const double mk = mass(kKS), mpi = mass(kPiPlus), p = 1.0, sinT = std::sqrt(1 - cosT * cosT);
    GenParticle k;
    k.id = kKS;
    k.p = {std::sqrt(p * p + mk * mk), p * sinT, 0, p * cosT};
    k.nKids = 2;
    k.kids[0] = 1; k.kids[1] = 2;
    k.properLength = flight * mk / p;
    const double q = std::sqrt(mk * mk / 4 - mpi * mpi);
    GenParticle a, b;
    a.id = kPiPlus; a.parent = 0; a.p = {mk / 2, 0, q, 0};
    b.id = -kPiPlus; b.parent = 0; b.p = {mk / 2, 0, -q, 0};
    e.parts = {k, a, b};
    return e;
}
static void testStopGeometry() {
    Rng r(1);
    const ResolutionParams rp;
    // flight 2.5 m: across the beam the K0S reaches the hadron calorimeter (r = 1.60 m) first; at cos theta = 0.98 the end cap
    // (h = 3.40 m: 3.40 / 0.98 = 3.47 m away) is beyond 2.5 m, so it decays inside and its two pions make the K0S mass
    const double across = pairMassEvent(kshortAlong(0.0, 2.5), Resolution::Ideal, rp, r, 2.0);
    const double steep = pairMassEvent(kshortAlong(0.98, 2.5), Resolution::Ideal, rp, r, 2.0);
    check(across == 0.0, "K0S across the beam, 2.5 m flight: stopped in the barrel calorimeter (1.60 m), no pair");
    check(near(steep, mass(kKS), 1e-9), "K0S at cos theta = 0.98, 2.5 m flight: the end cap is 3.47 m away, it decays inside (" + f(steep) + ")");
    // flight 3.6 m at cos theta = 0.98: beyond the end cap (3.47 m), stopped
    check(pairMassEvent(kshortAlong(0.98, 3.6), Resolution::Ideal, rp, r, 2.0) == 0.0, "K0S at cos theta = 0.98, 3.6 m flight: stopped by the end cap");
    // at 45 degrees: barrel 1.60 / 0.7071 = 2.263 m, end cap 3.40 / 0.7071 = 4.81 m: the barrel decides
    const double c45 = std::sqrt(0.5);
    check(near(pairMassEvent(kshortAlong(c45, 2.2), Resolution::Ideal, rp, r, 2.0), mass(kKS), 1e-9) && pairMassEvent(kshortAlong(c45, 2.3), Resolution::Ideal, rp, r, 2.0) == 0.0,
          "K0S at 45 degrees: decays at 2.2 m, stopped at 2.3 m (barrel 2.263 m)");
}

// 0.106.2: a muon that decays beyond the ECAL: its electron is not stopped in the ECAL at its birth point. B = 0 (straight lines), the muon across the beam
// (p = 5 GeV/c along x), its decay point put at a chosen radius by its proper flight (decay length = (p / m) c tau). In the gap before the HCAL (1.58 m): the
// electron flies on to the HCAL (r = 1.60 m) and stops there; in the HCAL's material (2.2 m): stopped there; in the muon chambers (4.0 m): it leaves the
// detector. In the ECAL's material (1.40 m) it still showers there. detector.h: kEcalIn r 1.25, kEcalOut 1.55, kHcalIn 1.60, kHcalOut 2.90.
static void testDaughterOutsideEcal0106() {
    for (const double rd : {1.40, 1.58, 2.2, 4.0}) {
        Event e = single(kMuon, {5, 0, 0}, 21);
        if (e.parts.empty() || e.parts[0].nKids == 0) { check(false, "0.106.2: the muon has its decay"); return; }
        e.parts[0].properLength = rd * mass(kMuon) / e.parts[0].p.p();
        const Reco r = reconstruct(e, 0.0);
        int ie = -1;
        for (int i = 0; i < static_cast<int>(r.tracks.size()); i++) if (std::abs(r.tracks[static_cast<std::size_t>(i)].id) == kElectron) ie = i;
        if (ie < 0 || r.tracks[0].end_ != End::Decay) { check(false, "0.106.2: the muon decays at " + f(rd) + " m into an electron"); continue; }
        const Track& t = r.tracks[static_cast<std::size_t>(ie)];
        const double r0 = std::hypot(t.start.x, t.start.y), r1 = std::hypot(t.end.x, t.end.y);
        int dep = 0;
        for (const Deposit& d : r.deposits) if (d.track == ie) dep += d.layer == Layer::Hcal ? 2 : d.layer == Layer::Ecal ? 1 : 4;
        if (rd < 1.55) check(t.end_ == End::Ecal && dep == 1 && near(r1, r0, 1e-12), "0.106.2: an electron born in the ECAL's material (" + f(r0) + " m) showers there (" + endName(t.end_) + ")");
        else if (rd < 1.60) check(t.end_ == End::Hcal && dep == 2 && (near(r1, 1.60, 1e-9) || std::fabs(t.end.z) >= 3.40 - 1e-9), "0.106.2: an electron born in the gap (" + f(r0) + " m) stops at the HCAL (ends at " + f(r1) + " m, " + endName(t.end_) + ")");
        else if (rd < 2.90) check(t.end_ == End::Hcal && dep == 2 && near(r1, r0, 1e-12), "0.106.2: an electron born in the HCAL's material (" + f(r0) + " m) stops there (" + endName(t.end_) + ")");
        else check(t.end_ == End::Exit && dep == 0 && (near(r1, 5.50, 1e-9) || std::fabs(t.end.z) >= 7.0 - 1e-9), "0.106.2: an electron born in the muon chambers (" + f(r0) + " m) leaves the detector (ends at " + f(r1) + " m, " + endName(t.end_) + ")");
    }
}

// 0.107.1, WRITTEN BEFORE the code (fails on 0.107.0; second PhD audit):
//  1. phi -> kaons: the default histogram runs from 0 to 1.15 sqrt(s) (as tau pairs), so the kaons' decay products are counted. 0.107.0 started at
//     0.85 sqrt(s) and about 98 % of the events fell below it. Also the natural mix at the phi(1020), where the kaon channels dominate.
//  2. The energy scan's axis: the tick labels of the J/psi and Upsilon(1S) windows (M +- 4 Gamma, Gamma below 0.1 MeV) are all different, and each is
//     within a tenth of a tick step of its true value. 0.107.0 printed 4 significant figures: "3.097" five times.
//  3. Narrow widths in keV or MeV: the J/psi's Gamma = 9.26e-5 GeV (PDG 2025 mc.443) is "92.6 keV"; the phi's 4.249e-3 GeV (mc.333) is "4.249 MeV".
//  4. A resonance's channel far from its peak (more than kFarOffPeak of its mass) is marked: there the fixed-width Breit-Wigner tail is not physics.
static void testAudit01071() {
    using namespace collider;
    const double Mphi = mass(kPhi);
    double lo = -1, hi = -1;
    defaultMassRange(Process::PhiKaons, Mphi, lo, hi);
    check(lo == 0.0 && rel(hi, 1.15 * Mphi, 1e-12), "0.107.1 phi -> kaons: the default mass range is 0 to 1.15 sqrt(s) (" + f(lo) + " to " + f(hi) + ")");
    defaultMassRange(Process::Natural, Mphi, lo, hi);
    check(lo == 0.0, "0.107.1 natural mix at the phi(1020): the default mass range starts at 0 (" + f(lo) + ")");
    defaultMassRange(Process::MuMu, Mphi, lo, hi);
    check(rel(lo, 0.85 * Mphi, 1e-12), "0.107.1 mu pairs keep 0.85 to 1.15 sqrt(s)");
    BurstInput in;
    in.process = Process::PhiKaons;
    in.sqrtS = Mphi;
    in.count = 4000;
    in.nBins = 61;
    in.seed = 4040;
    const BurstResult b = runBurstCpu(in);
    int filled = 0;
    for (std::uint32_t c : b.bins) if (c) filled++;
    const double outside = b.total ? double(b.underflow + b.overflow) / double(b.total) : 1.0;
    check(b.total == 4000u && outside < 0.01 && filled >= 10, "0.107.1 phi -> kaons burst: " + f(100 * outside) + " % outside the histogram (under 1 %), " +
          std::to_string(filled) + " bins filled (at least 10)");

    for (ScanWindow w : {ScanWindow::Jpsi, ScanWindow::Upsilon, ScanWindow::Phi, ScanWindow::Z}) {
        int id = 0;
        double M = 0, G = 0, e0 = 0, e1 = 0;
        windowRange(w, id, M, G, e0, e1);
        const std::vector<std::string> t = axisTickLabels(e0, e1, 4);
        bool distinct = t.size() == 5, close = t.size() == 5;
        std::string all;
        for (std::size_t i = 0; i < t.size(); i++) {
            all += t[i] + " ";
            for (std::size_t j = 0; j < i; j++) if (t[i] == t[j]) distinct = false;
            const double want = e0 + (e1 - e0) * double(i) / 4.0;
            if (!(std::fabs(std::atof(t[i].c_str()) - want) <= 0.1 * (e1 - e0) / 4.0)) close = false;
        }
        check(distinct && close, std::string("0.107.1 energy scan ticks of ") + scanWindowName(w) + ": all different and within a tenth of a step (" + all + ")");
    }
    check(energyText(find(kJpsi)->width) == "92.6 keV", "0.107.1 the J/psi width reads 92.6 keV (" + energyText(find(kJpsi)->width) + ")");
    check(energyText(find(kPhi)->width) == "4.249 MeV", "0.107.1 the phi width reads 4.249 MeV (" + energyText(find(kPhi)->width) + ")");
    check(energyText(91.1880) == "91.19 GeV", "0.107.1 91.188 GeV reads 91.19 GeV (" + energyText(91.1880) + ")");

    check(farOffPeak(Channel::JpsiMuMu, mass(kZ)) && farOffPeak(Channel::UpsEE, 3.0969) && farOffPeak(Channel::PhiKK, 3.0969),
          "0.107.1 resonance channels several GeV from their peak are marked far off peak");
    check(!farOffPeak(Channel::JpsiMuMu, mass(kJpsi)) && !farOffPeak(Channel::UpsTauTau, mass(kUpsilon) + 0.5) && !farOffPeak(Channel::PhiKK, Mphi + 0.05) &&
          !farOffPeak(Channel::MuMu, 3.0) && !farOffPeak(Channel::GammaGamma, 200.0),
          "0.107.1 on or near a peak, and every continuum channel, are not marked");
}

// 0.107.2 (3rd PhD audit C1): the field turns a charged parent before it decays. Its daughters start along the turned momentum p1, not p0.
// The magnet takes the impulse p1 - p0, so minus the visible p_T sum is not the neutrinos' p_T. Missing p_T must be the neutrinos' p_T at any field
// (momentum conservation: the beams carry no p_T, the decays conserve four-momentum, the magnet's impulse is not missing).
static void testAudit01072() {
    using namespace collider;
    int curved = 0, noNu = 0;
    double worst = 0, worstNoNu = 0;
    for (std::uint64_t seed = 1; seed <= 400; seed++) {
        const Event e = generate(Channel::PhiKK, 1.019460, seed);
        if (!e.ok) continue;
        const Reco r = reconstruct(e, 2.0);
        bool decayCharged = false;
        for (const Track& t : r.tracks) if (t.end_ == End::Decay && t.charge != 0) decayCharged = true;
        if (!decayCharged) continue;
        curved++;
        worst = std::max(worst, std::fabs(r.met - r.invisible.pt()));
        worst = std::max(worst, std::hypot(r.metX - r.invisible.px, r.metY - r.invisible.py));
        if (r.invisible.E == 0) { noNu++; worstNoNu = std::max(worstNoNu, r.met); }
    }
    check(curved >= 20, "0.107.2 phi -> K+ K- at 2 T: charged kaons decay inside the detector (" + std::to_string(curved) + " events)");
    check(noNu >= 3, "0.107.2 phi -> K+ K- at 2 T: some of them have no neutrino (" + std::to_string(noNu) + " events)");
    check(worst < 1e-10, "0.107.2 phi -> K+ K- at 2 T: missing p_T is the neutrinos' p_T (worst " + f(worst) + " GeV)");
    check(worstNoNu < 1e-12, "0.107.2 phi -> K+ K- at 2 T without neutrinos: missing p_T is 0 (worst " + f(worstNoNu) + " GeV)");
    // multi-step chains: tau -> pi/mu -> e, at 2 and 4 T
    double worstTau = 0;
    for (double B : {2.0, 4.0})
        for (std::uint64_t seed = 1; seed <= 100; seed++) {
            const Event e = generate(Channel::TauTau, 10.0, seed);
            if (!e.ok) continue;
            const Reco r = reconstruct(e, B);
            worstTau = std::max(worstTau, std::hypot(r.metX - r.invisible.px, r.metY - r.invisible.py));
        }
    check(worstTau < 1e-10, "0.107.2 tau pairs at 2 and 4 T: missing p_T is the neutrinos' p_T (worst " + f(worstTau) + " GeV)");
}

// 0.107.3 (3rd PhD audit, detector.cpp): a particle made with no momentum. Written before the fix: until 0.107.2 a stable one (an electron) stepped 200,000 times on
// the spot (its path length counted up to 4,000 m with no motion) and was called "left the detector".
static void testAtRest01073() {
    const Reco e = reconstruct(single(kElectron, {0, 0, 0}, 3), 2.0);
    check(e.tracks.size() == 1 && e.tracks[0].end_ == End::Rest && e.tracks[0].length == 0 && e.tracks[0].pts.size() <= 1 && e.deposits.empty() && e.tracks[0].final_,
          "at rest: a stable particle with no momentum stays where it was made (no steps, no path, no deposit)");
    const Reco m = reconstruct(single(kMuon, {0, 0, 0}, 3), 2.0);
    bool kidsAtOrigin = m.tracks.size() > 1;
    for (std::size_t i = 1; i < m.tracks.size(); i++) kidsAtOrigin = kidsAtOrigin && m.tracks[i].start.x == 0 && m.tracks[i].start.y == 0 && m.tracks[i].start.z == 0;
    check(!m.tracks.empty() && m.tracks[0].end_ == End::Decay && m.tracks[0].length == 0 && kidsAtOrigin, "at rest: an unstable one decays where it was made, its daughters start there");
}

// 0.108.0 (written before the code): the flight's clock. Independent references: a particle of energy E and momentum p moves at v = (p / E) c
// (special relativity; c exact, CODATA 2022), so a path of length L takes L / (beta c); a photon takes L / c. A daughter is born at its parent's
// decay. Hits lie on the path between its start and its end, in the order the path reaches them, and a calorimeter takes the energy at the track's end.
static void testFlightTiming0108() {
    int tracks = 0, kids = 0, hits = 0, deps = 0;
    double worstKid = 0, worstSpeed = 0;
    bool causal = true, hitIn = true, hitOrder = true, depAt = true, endOk = true;
    const struct { Channel c; double rs; } runs[] = {{Channel::TauTau, 10.0}, {Channel::PhiKK, 1.019460}, {Channel::PhiKSKL, 1.019460}, {Channel::MuMu, 91.1880},
                                                     {Channel::GammaGamma, 10.0}, {Channel::JpsiEE, 3.096900}};
    for (const auto& run : runs)
        for (double B : {0.0, 2.0, 4.0})
            for (std::uint64_t seed = 1; seed <= 30; seed++) {
                const Event e = generate(run.c, run.rs, seed);
                if (!e.ok) continue;
                const Reco r = reconstruct(e, B);
                double tMax = 0;
                for (std::size_t i = 0; i < r.tracks.size(); i++) {
                    const Track& t = r.tracks[i];
                    tracks++;
                    if (!(t.t0 >= 0 && t.t1 >= t.t0 && std::isfinite(t.t1))) causal = false;
                    if (t.parentTrack >= 0) { kids++; worstKid = std::max(worstKid, std::fabs(t.t0 - r.tracks[static_cast<std::size_t>(t.parentTrack)].t1)); }
                    else if (t.t0 != 0) causal = false;
                    const double pm = t.p0.p();
                    const double want = pm > 0 ? t.length / (pm / t.p0.E * kC) : 0.0;
                    worstSpeed = std::max(worstSpeed, std::fabs((t.t1 - t.t0) - want));
                    if (kind(t.id) != Kind::Neutrino) tMax = std::max(tMax, t.t1);
                    double last = -1;
                    for (const Hit& h : r.hits) {
                        if (h.track != static_cast<int>(i)) continue;
                        hits++;
                        if (!(h.t >= t.t0 && h.t <= t.t1)) hitIn = false;
                        if (h.t < last) hitOrder = false;
                        last = h.t;
                    }
                }
                for (const Deposit& d : r.deposits) {
                    deps++;
                    if (d.t != r.tracks[static_cast<std::size_t>(d.track)].t1) depAt = false;
                    tMax = std::max(tMax, d.t);
                }
                if (r.tEnd != tMax) endOk = false;
            }
    check(tracks > 1000 && causal, "0.108.0 flight: every track starts at t0 >= 0 (0 for the collision's own particles) and ends at t1 >= t0 (" + std::to_string(tracks) + " tracks)");
    check(kids > 200 && worstKid < 1e-12, "0.108.0 flight: a daughter starts at its parent's decay, child t0 = parent t1 (" + std::to_string(kids) + " daughters, worst " + f(worstKid) + " s)");
    check(worstSpeed < 1e-12, "0.108.0 flight: t1 - t0 = length / (beta c), beta = p / E (worst " + f(worstSpeed) + " s)");
    check(hits > 1000 && hitIn && hitOrder, "0.108.0 flight: every hit's time lies in [t0, t1] of its track, in the order the path reaches them (" + std::to_string(hits) + " hits)");
    check(deps > 100 && depAt, "0.108.0 flight: a deposit's time is its track's end time (" + std::to_string(deps) + " deposits)");
    check(endOk, "0.108.0 flight: tEnd is the latest end of a drawn track (neutrinos aside) or a deposit");
    // a photon at c; a slow kaon from the phi slower than light over the same path
    {   const Reco r = reconstruct(single(kPhoton, {3, 1, 0.5}, 4), 2.0);
        const Track& g = r.tracks[0];
        check(g.length > 1 && near(g.t1 - g.t0, g.length / kC, 1e-12 * g.length / kC), "0.108.0 flight: a photon takes length / c (" + f(g.t1 - g.t0) + " s for " + f(g.length) + " m)"); }
    {   bool found = false;
        for (std::uint64_t seed = 1; seed < 50 && !found; seed++) {
            const Event e = generate(Channel::PhiKK, 1.019460, seed);
            if (!e.ok) continue;
            const Reco r = reconstruct(e, 2.0);
            for (const Track& t : r.tracks) {
                if (std::abs(t.id) != kKPlus || t.parentTrack >= 0 || t.length <= 0) continue;
                const double beta = t.p0.p() / t.p0.E;
                found = true;
                check(beta < 0.3 && rel(t.t1 - t.t0, t.length / (beta * kC), 1e-12) && t.t1 - t.t0 > 3 * t.length / kC,
                      "0.108.0 flight: a kaon from the phi (beta " + f(beta) + ") takes length / (beta c), more than 3 times a photon's time over its path");
                break;
            }
        }
        check(found, "0.108.0 flight: a phi -> K+ K- event with a kaon track"); }
    // a particle at rest takes no time
    {   const Reco r = reconstruct(single(kElectron, {0, 0, 0}, 3), 2.0);
        check(r.tracks.size() == 1 && r.tracks[0].t1 == r.tracks[0].t0 && r.tEnd == 0, "0.108.0 flight: a particle at rest ends where and when it starts"); }
}

// 0.108.0 (written before the code): the flight's picture at a lab time t. The path drawn is s(t) = beta c (t - t0), clamped to [0, length]: nothing
// before t0; the helix point at s = length / 2 halfway; the whole stored path from the event's end time on.
static void testFlightPath0108() {
    const Event e = generate(Channel::TauTau, 10.0, 7);
    const Reco r = reconstruct(e, 2.0);
    std::vector<V3> pts;
    V3 tip;
    bool before = true, half = true, full = true;
    for (const Track& t : r.tracks) {
        if (t.length <= 0) continue;
        if (t.t0 > 0 && flightPath(t, r.B, t.t0 * (1 - 1e-9), pts, tip)) before = false;
        if (flightPath(t, r.B, -1e-9, pts, tip)) before = false;
        const double tm = 0.5 * (t.t0 + t.t1);
        if (!near(flightS(t, tm), 0.5 * t.length, 1e-9 * t.length)) half = false;
        V3 want; P4 pw;
        helixAt(t.start, t.p0, t.charge, r.B, 0.5 * t.length, want, pw);
        if (!flightPath(t, r.B, tm, pts, tip) || std::hypot(std::hypot(tip.x - want.x, tip.y - want.y), tip.z - want.z) > 1e-9) half = false;
        if (kind(t.id) == Kind::Neutrino) continue;
        if (!flightPath(t, r.B, r.tEnd, pts, tip) || pts.size() != t.pts.size()) { full = false; continue; }
        for (std::size_t k = 0; k < pts.size(); k++)
            if (std::hypot(std::hypot(pts[k].x - t.pts[k].x, pts[k].y - t.pts[k].y), pts[k].z - t.pts[k].z) > 1e-12) full = false;
    }
    check(r.tracks.size() >= 4 && before, "0.108.0 flight path: nothing drawn before the track's start time");
    check(half, "0.108.0 flight path: at (t0 + t1) / 2 the tip is at s = length / 2 on the helix");
    check(full, "0.108.0 flight path: at the event's end time every track is the whole stored path");
}

// 0.108.0 (written before the code): the 3D view's pinhole camera. A segment across the view looks longer when it is nearer (3D); end-on the view
// stays orthographic (circles and radii undistorted). Every point of the detector gives finite screen numbers at every yaw, pitch and zoom (1 to
// 2000 x), and nothing behind the camera is turned over. A click on a track's or a tower's projection picks it.
static void testPerspective0108() {
    Settings s = settingsDefaults();
    const double R = std::hypot(kMuonOut.r, kMuonOut.h);
    bool finite = true, inFront = true;
    for (double zoom : {1.0, 3.0, 40.0, 500.0, 2000.0})
        for (double yaw = -3.1; yaw < 3.2; yaw += 0.7)
            for (double pitch : {-1.5, -0.8, 0.0, 0.32, 0.9, 1.5}) {
                s.yaw = yaw; s.pitch = pitch; s.zoom = zoom; s.endOn = false;
                const Projection P = projection(s, 1280, 800, 640, 400);
                for (double a = 0; a < 6.3; a += 0.5)
                    for (double z : {-kMuonOut.h, -1.0, 0.0, 1e-4, kMuonOut.h})
                        for (double rad : {0.0, kPipeR, kEcalIn.r, kMuonOut.r}) {
                            double x = 0, y = 0, d = 0;
                            P.toScreen({rad * std::cos(a), rad * std::sin(a), z}, x, y, d);
                            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(d)) finite = false;
                            if (!(P.scaleAt(d) > 0) || !std::isfinite(P.scaleAt(d))) inFront = false;
                        }
                double x = 0, y = 0, d = 0;                                   // a point far outside the detector still comes out finite and not turned over
                P.toScreen({0, 0, 5 * R}, x, y, d);
                if (!std::isfinite(x) || !std::isfinite(y) || !(P.scaleAt(d) > 0)) finite = false;
            }
    check(finite && inFront, "0.108.0 camera: finite screen points and a positive scale at every yaw, pitch and zoom 1 to 2000 x");
    // nearer looks larger (3D), the same end-on
    const auto across = [](const Projection& P, double depthSign) {
        const V3 v = P.viewDir();
        const V3 c = v * (-2.0 * depthSign);                                  // 2 m nearer (+) or farther (-) than the collision point along the view
        V3 u{v.y, -v.x, 0};                                                    // a direction across the view
        const double ul = std::hypot(u.x, u.y);
        u = ul > 1e-9 ? u * (1.0 / ul) : V3{1, 0, 0};
        double ax = 0, ay = 0, bx = 0, by = 0, d = 0;
        P.toScreen(c, ax, ay, d); P.toScreen(c + u, bx, by, d);
        return std::hypot(bx - ax, by - ay);
    };
    const Projection P3 = projection(settingsDefaults(), 1280, 800, 640, 400);
    const double nearL = across(P3, 1), farL = across(P3, -1);
    check(nearL > 1.05 * farL && rel(nearL, P3.scaleAt(2.0), 1e-9) && rel(farL, P3.scaleAt(-2.0), 1e-9), "0.108.0 camera: 3D is a pinhole view, a metre 2 m nearer looks larger (" + f(nearL) + " px) than 2 m farther (" + f(farL) + " px)");
    Settings eo = settingsDefaults();
    eo.endOn = true;
    const Projection PE = projection(eo, 1280, 800, 640, 400);
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, d = 0;
    PE.toScreen({1, 0, 3}, x0, y0, d); PE.toScreen({1, 0, -3}, x1, y1, d);
    check(x0 == x1 && y0 == y1 && PE.scaleAt(3) == PE.scaleAt(-3), "0.108.0 camera: end-on stays orthographic, the same scale at every depth");
    // picking in the 3D pinhole view: a track, a tower
    Settings a = settingsDefaults();
    a.process = Process::MuMu;
    State st;
    refresh(a, st);
    const Projection Q = projection(a, 1280, 800, 640, 400);
    const Track& tr = st.reco.tracks[0];
    double tx = 0, ty = 0, td = 0;
    Q.toScreen(tr.pts[tr.pts.size() / 3], tx, ty, td);
    check(pickTrack(st.reco, Q, tx + 1, ty, 6) == 0, "0.108.0 camera: a click on a track in the 3D view picks it");
    Settings g = settingsDefaults();
    g.process = Process::GammaGamma; g.sqrtS = 10.0;
    State sg;
    refresh(g, sg);
    bool towerPicked = !sg.reco.deposits.empty();
    for (int i = 0; i < static_cast<int>(sg.reco.deposits.size()); i++) {
        const Tower tw = depositTower(sg.reco, i);
        const V3 mid = (tw.base + tw.tip) * 0.5;
        double mx = 0, my = 0, md = 0;
        const Projection G = projection(g, 1280, 800, 640, 400);
        G.toScreen(mid, mx, my, md);
        if (pickDeposit(sg.reco, G, mx, my, 4) != i) towerPicked = false;
        if (!(std::hypot(std::hypot(tw.tip.x - tw.base.x, tw.tip.y - tw.base.y), tw.tip.z - tw.base.z) > 0)) towerPicked = false;
    }
    check(towerPicked, "0.108.0 camera: a click on the middle of each 3D tower picks its deposit");
}

// 0.108.0: Collide plays the flight; Reduce motion and a finished flight show the whole event; Replay plays it again.
static void testFlightState0108() {
    Settings s = settingsDefaults();
    s.process = Process::TauTau; s.sqrtS = 10.0;
    State st;
    refresh(s, st);
    check(!st.flying && std::isinf(shownTime(st)), "0.108.0 replay: the first event is shown whole");
    collide(s, st);
    check(st.flying && shownTime(st) < 0, "0.108.0 replay: Collide starts the flight, the bunches still coming in (t < 0)");
    flightTick(st, kFlightInWall + 0.5 * kFlightOutWall, false);
    check(st.flying && near(shownTime(st), 0.5 * flightEnd(st.reco, false), 1e-9 * flightEnd(st.reco, false)), "0.108.0 replay: halfway through, the lab clock is at half the event's end time");
    flightTick(st, kFlightOutWall, false);
    check(!st.flying && std::isinf(shownTime(st)), "0.108.0 replay: the flight ends, the whole event stays");
    replay(st);
    check(st.flying, "0.108.0 replay: Replay plays it again");
    flightTick(st, 0.01, true);
    check(!st.flying && std::isinf(shownTime(st)), "0.108.0 replay: Reduce motion shows the whole event at once");
    check(kFlightInWall + kFlightOutWall >= 1.2 && kFlightInWall + kFlightOutWall <= 1.8, "0.108.0 replay: the flight lasts 1.2 to 1.8 s");
}

#include "test_collider0118.inc"
#include "test_collider0129.inc"

// 0.125.0: the RICH readout's numbers kept between frames (cherenkov.h richReadout, RichCache). Each value against the calls the panel made each frame
// until 0.124.0 (the same functions in the same order, so the same bits), the 48 photons from the same seed; the cache makes them again exactly when the
// radiator, the momentum, the track's number or its particle change, and not otherwise.
static void testRichCache0125() {
    long values = 0, differ = 0;
    const int ids[2] = {211, 2212};
    for (const Radiator& rd : radiators())
        for (const int id : ids)
            for (const double pm : {0.3, 1.7, 4.0, 25.0}) {
                const int gen = 3;
                const double m = mass(id), n = rd.n;
                const RichReadout o = richReadout(rd, pm, m, gen);
                const double th = cherenkovAngle(pm, m, n);
                const auto same = [&](double a, double b) { values++; if (!(a == b)) differ++; };
                same(o.theta, th); same(o.threshold, cherenkovThreshold(m, n)); same(o.yieldRel, cherenkovYieldRel(pm, m, n)); same(o.thetaMax, cherenkovMaxAngle(n));
                const std::vector<Hypothesis> hyp = cherenkovHypotheses(pm, n);
                same(static_cast<double>(o.hyp.size()), static_cast<double>(hyp.size()));
                for (std::size_t i = 0; i < hyp.size() && i < o.hyp.size(); i++) { same(o.hyp[i].theta, hyp[i].theta); same(o.hyp[i].emits ? 1 : 0, hyp[i].emits ? 1 : 0); }
                if (th > 0) same(o.perM, frankTammYield(rd, pm, m));
                const bool chroma = rd.sellmeierTerms > 0 && th > 0;
                same(o.chroma ? 1 : 0, chroma ? 1 : 0);
                if (chroma) {
                    same(o.th400, cherenkovAngleAt(rd, pm, m, kLambdaMin)); same(o.th700, cherenkovAngleAt(rd, pm, m, kLambdaMax));
                    same(o.n400, refractiveIndex(rd, kLambdaMin)); same(o.n700, refractiveIndex(rd, kLambdaMax));
                    Rng rr(static_cast<std::uint64_t>(gen + 7) * 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(pm * 1e6));   // (shell_collider.cpp 0.124.0)
                    std::size_t k2 = 0;
                    for (int k = 0; k < 48; k++) {
                        const double l = sampleWavelength(rd, pm, m, [&rr] { return rr.uniform(); });
                        const double tl = cherenkovAngleAt(rd, pm, m, l);
                        if (!(tl > 0)) continue;
                        const double a = 2 * kPi * rr.uniform();
                        if (k2 < o.photons.size()) { same(o.photons[k2].lambda, l); same(o.photons[k2].theta, tl); same(o.photons[k2].azimuth, a); }
                        k2++;
                    }
                    same(static_cast<double>(o.photons.size()), static_cast<double>(k2));
                }
            }
    check(values > 500 && differ == 0, "0.125.0: the RICH readout's numbers = the panel's calls of 0.124.0, to the last bit (" + f(values) + " values, " + f(differ) + " differ)");
    RichCache c;
    const std::vector<Radiator>& R = radiators();
    const RichReadout& a = c.get(R[0], 2.0, mass(211), 4, 211);
    const double th0 = a.theta;
    for (int i = 0; i < 100; i++) c.get(R[0], 2.0, mass(211), 4, 211);
    check(c.made() == 1 && c.get(R[0], 2.0, mass(211), 4, 211).theta == th0, "0.125.0: the RICH readout is made once while nothing changes (" + f(c.made()) + ")");
    c.get(R[1], 2.0, mass(211), 4, 211);
    const long m1 = c.made();
    c.get(R[1], 2.5, mass(211), 4, 211);
    const long m2 = c.made();
    c.get(R[1], 2.5, mass(211), 5, 211);
    const long m3 = c.made();
    c.get(R[1], 2.5, mass(211), 5, -211);
    const long m4 = c.made();
    const RichReadout& b = c.get(R[1], 2.5, mass(2212), 5, 2212);
    check(m1 == 2 && m2 == 3 && m3 == 4 && m4 == 5 && c.made() == 6 && b.theta == cherenkovAngle(2.5, mass(2212), R[1].n),
          "0.125.0: the RICH readout is made again when the radiator, the momentum, the track or its particle changes");
}

// 0.126.0: SigmaCache (the Controls panel's cross sections) gives sigma()'s values to the last bit at every energy, and makes them again only when the
// energy changes. Energies: below every threshold, the J/psi, the phi, the Upsilon, the Z and above it, and back again.
static void testSigmaCache0126() {
    SigmaCache c;
    long values = 0, differ = 0, totalDiffer = 0;
    const double es[] = {0.5, 1.019461, 3.0969, 3.0969, 10.0, 10.5794, 45.0, 91.1876, 91.1876, 91.1876, 200.0, 3.0969, 0.5};
    for (const double e : es) {
        const auto& v = c.at(e);
        double tot = 0;
        for (int i = 0; i < SigmaCache::kN; i++) {
            const double x = sigma(static_cast<Channel>(i), e);
            tot += x;
            values++;
            if (!(v[static_cast<std::size_t>(i)] == x)) differ++;
        }
        if (!(c.total(e) == tot)) totalDiffer++;
    }
    check(values == static_cast<long>(Channel::Count) * 13L && differ == 0, "0.126.0: SigmaCache = sigma() to the last bit for all channels at 13 energies (" + std::to_string(differ) + " of " +
                                                  std::to_string(values) + " differ)");
    check(totalDiffer == 0, "0.126.0: SigmaCache's total = the sum of sigma() in channel order");
    check(c.made() == 10, "0.126.0: SigmaCache is made again only when the energy changes (13 energies, 10 changes: made " + std::to_string(c.made()) + " times)");
    for (int k = 0; k < 1000; k++) c.at(91.1876);
    check(c.made() == 11, "0.126.0: SigmaCache: 1000 more frames at the Z make it once more (" + std::to_string(c.made()) + ")");
}

#include "test_collider0132.inc"
int main() {
    testAtRest01073();
    testQuotes();
    testCodata();
    testKinematics();
    testCrossSections();
    testHelix();
    testTimeDilation();
    testMichel();
    testEvents();
    testSignatures();
    testLab();
    testDisplay0132();
    testVisibilitySettings();
    testDiscovery();
    testCherenkov();
    testIsr();
    testStopGeometry();
    testDaughterOutsideEcal0106();
    testAudit01071();
    testAudit01072();
    testFlightTiming0108();
    testFlightPath0108();
    testPerspective0108();
    testFlightState0108();
    test0118();
    testRichCache0125();   // 0.125.0
    testSigmaCache0126();   // 0.126.0
    test0129();             // 0.129.0
    std::printf("collider_tests: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
