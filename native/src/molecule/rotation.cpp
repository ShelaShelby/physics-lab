// Molecule Lab (0.53): rotation of the linear molecules. See rotation.h for the physics, its sources and its limits.
#include "molecule/rotation.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

#include "atom/atom_core.h"
#include "molecule/vibration.h"

namespace molecule::rot {

namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
const double kHcOverK = atom::kPlanckJs * atom::kC * 100 / atom::kBoltzmann;   // hc/k, cm K (CODATA 2022, exact): a term of F cm^-1 at T K weighs exp(-kHcOverK F / T)

// Huber & Herzberg (1979), "Constants of Diatomic Molecules", via the NIST Chemistry WebBook (SRD 69), the X state's row, pages saved in
// data/molecules/vib/webbook_diatomic/ (read 6 Nov 2026; the DCl page 14 Nov 2026). A subscript digit in the table is its extra, uncertain digit, kept here.
//   H2  (C1333740)  Be 60.853_0, alpha_e 3.062_2, De 0.0471 (footnote 120: alpha_v has higher terms, Foltz, Rank et al. 1966; footnote 121: D_v changes with v)
//                   (0.106.3: the levels no longer use these. H2 takes Woolley et al. 1948 eq. 2.18, below, which has those higher terms.)
//   N2  (C7727379)  Be 1.99824_1, alpha_e 0.017318 (footnote 110: from B0 and B1 of Bendtsen 1974), D [5.76E-6] (in brackets: D0)
//   O2  (C7782447)  [1.4376766] (in brackets: B0, footnote 70, Johns & Lepard 1975), alpha_e 0.0159_3, D [4.839E-6] (D0)
//   HCl (C7647010)  Be 10.59341_6, alpha_e 0.30718_1, De 5.3194E-4. Footnote 29 (to alpha_e): "+0.001772_4(v+1/2)^2 - 0.0001201(v+1/2)^3"; footnote 30 (to De):
//                   "-7.51_0E-6(v+1/2) + 4.0_0E-7(v+1/2)^2; higher order terms in Rank, Rao, et al., 1965" (not saved). The table's columns are Be, alpha_e, gamma_e, De,
//                   beta_e (B_v = Be - alpha_e (v+1/2) + gamma_e (v+1/2)^2 + ..., D_v = De + beta_e (v+1/2) + ...), and for the X state gamma_e and beta_e are empty with
//                   these footnotes on alpha_e and De instead, so they are read as the further terms of the same two series, with the signs as printed:
//                   B_v = Be - alpha_e x + 0.0017724 x^2 - 0.0001201 x^3, D_v = De - 7.510E-6 x + 4.00E-7 x^2, x = v + 1/2. (The page itself does not write the
//                   series out; the reading is checked by Rank et al. 1962's lines and by the DCl page's own measured gamma_e, 0.0004589 > 0, in tests/test_rotation.cpp.)
const Measured kMeasured[] = {
    // 0.106.3: H2 from Woolley, Scott & Brickwedde 1948 eq. 2.18 (data/molecules/rotation/wsb1948.extract.txt), read on the page image (p. 383). Until 0.106.2: H&H's
    // Be 60.853, alpha_e 3.0622, De 0.0471 alone, which put F_0(1) 0.031 cm^-1 under the measured para-ortho difference (Hoelsch et al. 2019).
    {"H2", 60.8483, 3.06635, 0.046435, false, "B_v, D_v, F_v, H_v (Woolley, Scott & Brickwedde 1948, eq. 2.17-2.18)", 0.068361, -0.0065, -0.0014904, 0.000063648, 4.93203e-5, 0.02800e-5, -6.7217e-8, 25000},
    {"N2", 1.998241, 0.017318, 5.76e-6, false, "Be, alpha_e, D0 (Huber & Herzberg 1979)"},
    {"O2", 1.4376766, 0.01593, 4.839e-6, true, "B0, alpha_e, D0 (Huber & Herzberg 1979; Johns & Lepard 1975)"},
    {"HCl", 10.593416, 0.307181, 5.3194e-4, false, "Be, alpha_e, De of H35Cl and the higher terms of B_v and D_v (Huber & Herzberg 1979, footnotes 29, 30; Rank, Rao et al. 1965)", 0.0017724, -0.0001201, -7.510e-6, 4.00e-7},
};
// NIST "Atomic Weights and Isotopic Compositions" (from AME2020), saved as data/molecules/nist_compositions_H.html and _Cl.html (18 Oct 2026): relative atomic
// mass and isotopic composition. 1H 1.00782503223(9), 0.999885(70); 2H 2.01410177812(12), 0.000115(70); 35Cl 34.968852682(37), 0.7576(10); 37Cl 36.965902602(55), 0.2424(10)
struct IsoMass { int z, a; double mass, ab; };
const IsoMass kIso[] = {{1, 1, 1.00782503223, 0.999885}, {1, 2, 2.01410177812, 0.000115}, {17, 35, 34.968852682, 0.7576}, {17, 37, 36.965902602, 0.2424}};
// The nuclear spins (2I) of the exchanged nuclei: NUBASE2020 (data/nubase/nubase_4.mas20.txt): 1H 1/2+, 14N 1+, 16O 0+ (12C 0+)
constexpr int kTwoI_H = 1, kTwoI_N14 = 2, kTwoI_O16 = 0;

// H35Cl's measured 1-0 lines (observed, vacuum, cm^-1): D. H. Rank, D. P. Eastman, B. S. Rao and T. A. Wiggins, "Rotational and vibrational constants of the HCl35 and
// DCl35 molecules", J. Opt. Soc. Am. 52, 1 (1962), Table III; the paper saved as data/molecules/vib/hcl_lines/rank_eastman_rao_wiggins_1962_josa52_1.pdf, the table
// read from it into rank1962_table3.txt (how: that file's head). tests/test_rotation.cpp checks this list against the file row for row.
const MeasuredLine kRank1962[] = {{'P', 1, 2865.0967}, {'P', 2, 2843.6234}, {'P', 3, 2821.5713}, {'P', 4, 2798.9401}, {'P', 5, 2775.7602}, {'P', 6, 2752.0363}, {'P', 7, 2727.7774}, {'P', 8, 2703.0068}, {'P', 9, 2677.7320}, {'P', 10, 2651.9664}, {'P', 11, 2625.7272}, {'P', 12, 2599.0208}, {'P', 13, 2571.8703}, {'P', 14, 2544.2817}, {'P', 15, 2516.2724}, {'R', 0, 2906.2521}, {'R', 1, 2925.8950}, {'R', 2, 2944.9154}, {'R', 3, 2963.2865}, {'R', 4, 2981.0013}, {'R', 5, 2998.0438}, {'R', 6, 3014.4114}, {'R', 7, 3030.0862}, {'R', 8, 3045.0569}, {'R', 9, 3059.3179}, {'R', 10, 3072.8490}, {'R', 11, 3085.6539}, {'R', 12, 3097.7034}, {'R', 13, 3109.0026}, {'R', 14, 3119.5362}, {'R', 15, 3129.2972}};

double reduced(double a, double b) { return a * b / (a + b); }
}  // namespace

const char* isoName(int iso) {
    static const char* const n[] = {"H³⁵Cl", "H³⁷Cl", "D³⁵Cl", "D³⁷Cl", "Natural mix"};
    return n[std::clamp(iso, 0, kIsoCount - 1)];
}
const char* isoShort(int iso) {
    static const char* const n[] = {"H³⁵Cl", "H³⁷Cl", "D³⁵Cl", "D³⁷Cl", "Mix"};
    return n[std::clamp(iso, 0, kIsoCount - 1)];
}

std::vector<MeasuredLine> measuredHClLines() { return std::vector<MeasuredLine>(std::begin(kRank1962), std::end(kRank1962)); }
double measuredHClLine(char branch, int J) { for (const MeasuredLine& l : kRank1962) if (l.branch == branch && l.J == J) return l.nu; return kNaN; }

const Measured* measured(const std::string& id) {
    for (const Measured& m : kMeasured) if (id == m.id) return &m;
    return nullptr;
}

double massU(int z, int a) { for (const IsoMass& i : kIso) if (i.z == z && i.a == a) return i.mass; return kNaN; }
double abundance(int z, int a) { for (const IsoMass& i : kIso) if (i.z == z && i.a == a) return i.ab; return kNaN; }

void spinWeights(int twoI, bool sigmaMinus, int& gEven, int& gOdd) {
    // (2I+1)^2 spin states: (I+1)(2I+1) symmetric, I(2I+1) antisymmetric under the exchange (in units of 1/2: (twoI+2)(twoI+1)/2 and twoI(twoI+1)/2)
    const int sym = (twoI + 2) * (twoI + 1) / 2, anti = twoI * (twoI + 1) / 2;
    const bool fermion = twoI % 2 == 1;
    // the rotational (with the electronic) part: symmetric for even J in Sigma_g+, for odd N in Sigma_g-. The whole must be symmetric (bosons) or antisymmetric (fermions).
    const bool evenSym = !sigmaMinus;
    const int evenSpin = (evenSym != fermion) ? sym : anti;   // the spin part that makes the whole right for an even level
    const int oddSpin = (evenSym != fermion) ? anti : sym;
    gEven = evenSpin; gOdd = oddSpin;
}

bool hasRotation(const Molecule& m) { return m.rotB > 0; }
Molecule turned(const Molecule& m, int iso, double angle) {
    // 0.106.2: the centre of mass of the isotopologue shown (HCl's iso: kNatural is H35Cl as rotor()); the atoms are placed with the main
    // isotopologue's at the origin, so DCl's lies off it. Until 0.106.1 every isotope turned about the origin.
    const bool hcl = m.id == "HCl";
    const int i = iso == kNatural ? kH35Cl : iso;
    double M = 0, px = 0, py = 0;
    for (const Atom& a : m.atoms) {
        const double w = hcl && element(a.el).Z == 1 ? massU(1, i == kD35Cl || i == kD37Cl ? 2 : 1) : hcl && element(a.el).Z == 17 ? massU(17, i == kH37Cl || i == kD37Cl ? 37 : 35) : element(a.el).massU;
        M += w; px += w * a.x; py += w * a.y;
    }
    if (M > 0) { px /= M; py /= M; }
    Molecule out = m;
    const double c = std::cos(angle), s = std::sin(angle);
    for (Atom& a : out.atoms) { const double x = a.x - px, y = a.y - py; a.x = px + c * x - s * y; a.y = py + s * x + c * y; }
    return out;
}

Rotor rotor(const std::string& id, int iso) {
    Rotor r;
    r.id = id;
    const int mi = findId(id);
    if (mi < 0) return r;
    const Molecule& mol = get(mi);
    r.label = prettyFormula(mol.formula);
    if (const Measured* m = measured(id)) {
        double s = 1;   // mu(H35Cl) / mu(this isotope)
        if (id == "HCl") {
            if (iso == kNatural) iso = kH35Cl;
            r.iso = iso;
            const double mh = massU(1, iso == kD35Cl || iso == kD37Cl ? 2 : 1), mcl = massU(17, iso == kH37Cl || iso == kD37Cl ? 37 : 35);
            r.muU = reduced(mh, mcl);
            s = reduced(massU(1, 1), massU(17, 35)) / r.muU;
            r.scaled = iso != kH35Cl;
            r.abundance = iso == kH37Cl ? abundance(17, 37) : iso == kH35Cl ? abundance(17, 35) : 1;
            r.label = isoName(iso);
            r.dipole = true;
            // 0.122.0: H35Cl fundamental Herman-Wallis F(m) = 1 + C1 m + D1 m^2 (Ogilvie, Rodwell & Tipping, JCP 73, 5221 (1980), Table IV, Ref. 18);
            // mass-scaled by C1 ~ mu^(-1/2), D1 ~ mu^(-1) for isotopologues
            r.hwC1 = -0.0260 * std::sqrt(s);
            r.hwD1 = 4.5e-4 * s;
            if (const vib::Anharmonic* a = vib::anharmonic("HCl")) {   // the band origin from the measured ladder (scaled: Y_k0 ~ mu^-k/2)
                vib::Anharmonic b = *a;
                b.we *= std::sqrt(s); b.wexe *= s; b.weye *= std::pow(s, 1.5); b.weze *= s * s;
                r.nu0 = vib::termG(b, 1) - vib::termG(b, 0);
            }
        } else {
            const int e0 = mol.atoms[0].el;
            r.muU = reduced(element(e0).massU, element(e0).massU);
        }
        // Dunham's Y_kl ~ mu^-(k/2 + l): Be (Y_01) ~ s, alpha_e (Y_11) ~ s^3/2, gamma_e (Y_21) ~ s^2, the x^3 term (Y_31) ~ s^5/2; De (Y_02) ~ s^2, beta_e (Y_12) ~ s^5/2, Y_22 ~ s^3
        const double Be = m->Be * s, al = m->alphaE * std::pow(s, 1.5), g2 = m->bv2 * s * s, g3 = m->bv3 * std::pow(s, 2.5);
        const double De = m->De * s * s, d1 = m->dv1 * std::pow(s, 2.5), d2 = m->dv2 * s * s * s;
        for (int v = 0; v < 2; v++) {
            const double x = v + 0.5;
            r.B[v] = m->b0 ? Be - al * v : Be - al * x + g2 * x * x + g3 * x * x * x;
            r.D[v] = De + d1 * x + d2 * x * x;
            r.F[v] = m->fv0 + m->fv1 * x;
            r.H[v] = m->hv;
        }
        if (m->validTo > 0) {
            // 0.106.3: the highest J whose term, counted from v = 0, J = 0, is inside the stated range. H2's G_v - G_0 from the same paper's eq. 2.18:
            // G_v = 4405.3 x - 125.325 x^2 + 1.9473 x^3 - 0.11265 x^4 (only H2 states a range)
            const auto G = [](double x) { return 4405.3 * x - 125.325 * x * x + 1.9473 * x * x * x - 0.11265 * x * x * x * x; };
            for (int v = 0; v < 2; v++) {
                const double g = G(v + 0.5) - G(0.5);
                int J = 0;
                while (J < 1000 && g + term(r, v, J + 1) <= m->validTo) J++;
                r.topJ[v] = J;
            }
        }
        r.source = m->note;
    } else if (mol.linear) {
        r.B[0] = mol.rotB; r.B[1] = 0; r.D[0] = r.D[1] = 0;
        r.source = "B0 (NIST CCCBDB), rigid";
    } else {
        // 0.122.0: non-linear rigid top from CCCBDB / JPL A, B, C rotational constants
        r.A = mol.rotA; r.B[0] = mol.rotB; r.C = mol.rotC; r.B[1] = 0; r.D[0] = r.D[1] = 0;
        if (std::fabs(r.A - r.B[0]) < 1e-6 && std::fabs(r.B[0] - r.C) < 1e-6) r.top = Top::Spherical;
        else if (std::fabs(r.A - r.B[0]) < 1e-6 || std::fabs(r.B[0] - r.C) < 1e-6) r.top = Top::Symmetric;
        else r.top = Top::Asymmetric;
        r.source = id == "NH3" ? "B0, C0 (JPL catalogue 17002), rigid" : "A, B, C (NIST CCCBDB), rigid";
    }
    // the weights, O2 triplet constants, permanent dipole, and symmetry number
    if (id == "H2") spinWeights(kTwoI_H, false, r.gEven, r.gOdd);
    else if (id == "N2") spinWeights(kTwoI_N14, false, r.gEven, r.gOdd);
    else if (id == "O2") {
        spinWeights(kTwoI_O16, true, r.gEven, r.gOdd);
        r.nLevels = true;
        // 0.122.0: Huber & Herzberg (1979) / Johns & Lepard (1975), NIST WebBook O2 footnote 70
        r.o2Lambda = 1.9847511;
        r.o2Gamma = -0.00842536;
    }
    else if (id == "CO2") spinWeights(kTwoI_O16, false, r.gEven, r.gOdd);
    else if (id == "C2H2") spinWeights(kTwoI_H, false, r.gEven, r.gOdd);
    if (id == "HCN") r.dipole = true;
    else if (id == "H2O" || id == "O3") { r.dipole = true; r.dipoleAxis = 'b'; }
    else if (id == "NH3") { r.dipole = true; r.dipoleAxis = 'c'; }
    else if (id == "H2CO" || id == "CH3OH") { r.dipole = true; r.dipoleAxis = 'a'; }
    if (id == "HCl" || id == "HCN" || id == "CH3OH") r.sigma = 1;
    else if (id == "NH3") r.sigma = 3;
    else if (id == "C2H4") r.sigma = 4;
    else if (id == "CH4" || id == "C6H6") r.sigma = 12;
    else r.sigma = 2;
    return r;
}

double term(const Rotor& r, int v, int J) {
    const double x = static_cast<double>(J) * (J + 1);
    const int i = v == 1 ? 1 : 0;
    double t = r.B[i] * x - r.D[i] * x * x;
    if (r.F[i] != 0 || r.H[i] != 0) {   // 0.106.3: H2's higher terms and the geometric tail of Woolley et al. 1948 eq. 2.17
        const double x3 = x * x * x, x4 = x3 * x;
        t += r.F[i] * x3 + r.H[i] * x4;
        const double den = r.F[i] * x3 - r.H[i] * x4;
        if (den != 0) t += (r.H[i] * x4) * (r.H[i] * x4) / den;
    }
    return t;
}
double termG(const Rotor& r, int v) {
    // 0.99.5: G(v) - G(0), held for v = 0 and v = 1 only (the band origin nu0). Until 0.99.4 every v != 0 gave nu0 and rotation.h said G(v).
    if (v == 0) return 0;
    return v == 1 ? r.nu0 : std::numeric_limits<double>::quiet_NaN();
}
double hermanWallis(const Rotor& r, int m) { return 1.0 + r.hwC1 * m + r.hwD1 * m * m; }
void o2Triplet(int N, double& eMinus, double& eZero, double& ePlus) {
    // 0.122.0: exact X 3Sigma_g- (v = 0) Hamiltonian H = F0(N) + (2/3) lambda_0 (3 S_z^2 - S^2) + gamma_0 (N . S)
    // Constants: Huber & Herzberg (1979) / Johns & Lepard (1975), NIST WebBook O2 X-row and footnote 70.
    const Rotor r = rotor("O2");
    const double lam = r.o2Lambda, gam = r.o2Gamma;
    const auto F0 = [&](int n) { return term(r, 0, n); };
    eZero = F0(N) + (2.0 / 3.0) * lam - gam;   // F2 (J = N)
    const auto block2x2 = [&](int J, bool upper) {
        const double h11 = F0(J - 1) - (2.0 / 3.0) * lam * (J - 1) / (2 * J + 1) + gam * (J - 1);
        const double h22 = F0(J + 1) - (2.0 / 3.0) * lam * (J + 2) / (2 * J + 1) - gam * (J + 2);
        const double h12 = 2.0 * lam * std::sqrt(static_cast<double>(J) * (J + 1)) / (2 * J + 1);
        const double avg = 0.5 * (h11 + h22), dif = 0.5 * (h22 - h11), rad = std::sqrt(dif * dif + h12 * h12);
        return upper ? avg + rad : avg - rad;
    };
    eMinus = (N <= 1) ? (F0(1) - (4.0 / 3.0) * lam - 2.0 * gam) : block2x2(N - 1, true);   // F3 (J = N - 1)
    ePlus = block2x2(N + 1, false);                                                        // F1 (J = N + 1)
}
int weight(const Rotor& r, int J) { return J % 2 ? r.gOdd : r.gEven; }
int lowestJ(const Rotor& r) { return r.gEven == 0 ? 1 : 0; }
bool hasSpinForms(const Rotor& r) { return r.gEven > 0 && r.gOdd > 0 && r.gEven != r.gOdd; }
double formShare(const Rotor& r, int parity) {
    const int g = parity % 2 ? r.gOdd : r.gEven;
    return r.gEven + r.gOdd > 0 ? static_cast<double>(g) / (r.gEven + r.gOdd) : 0;
}
double liquidOrthoHalfHours(double x0) { return x0 > 0 ? (2 / x0 - 1 / x0) / kLiquidH2ConvPerHour : 0; }
static bool kept(const Rotor& r) { return r.mix == SpinMix::Kept && hasSpinForms(r); }

int risingTop(const Rotor& r, int v) {
    const int i = v == 1 ? 1 : 0;
    if (r.D[i] <= 0) return 100000;
    int J = 0;
    while (term(r, v, J + 1) > term(r, v, J) && (r.topJ[i] == 0 || J < r.topJ[i])) J++;   // 0.106.3: and inside the formula's stated range (H2)
    return J;
}

// the sum with the energies counted from the lowest allowed level (no underflow when cold); Q_textbook = Q_rel exp(-hc F(j0) / kT).
// parity 0 or 1 (0.97.0): only the even or the odd levels, counted from the lowest of them (one spin form's own sum); -1: all
static Partition partitionRel(const Rotor& r, double T, int parity = -1) {
    Partition p;
    const int j0 = parity < 0 ? lowestJ(r) : parity;
    const int top = risingTop(r);
    const double f0 = term(r, 0, j0);
    double lastT = 0;                                    // the last allowed level's term
    for (int J = j0; J <= top; J++) {
        if (parity >= 0 && J % 2 != parity) continue;
        const double t = weight(r, J) * (2 * J + 1) * std::exp(-kHcOverK * (term(r, 0, J) - f0) / T);
        p.Q += t;
        p.top = J;
        if (weight(r, J) > 0) lastT = t;
        // 0.101.3: an allowed level whose weight underflowed to 0.0 (very cold) ends the sum too. Until 0.101.2 the test was t > 0, which took that 0.0 for a forbidden
        // level and ran on to risingTop (100000 for a rigid rotor). A forbidden level (weight 0) never ends it: allowed levels follow it.
        if (J > j0 + 1 && weight(r, J) > 0 && t < 1e-12 * p.Q) return p;
    }
    // 0.107.3: the sum reached risingTop. The test is on the last ALLOWED level's term: until 0.107.2 it was J == top's own, which is 0 when top has no spin weight, and
    // never seen in one spin form's sum when top has the other parity (H2 kept: top = 23, the even sum ends at 22). Either way cut stayed false.
    if (p.Q > 0) { p.lastRel = lastT / p.Q; p.cut = p.lastRel >= 1e-6; }
    return p;
}
Partition partition(const Rotor& r, double T) {
    if (T <= 0) { Partition p; p.top = lowestJ(r); return p; }
    Partition p = partitionRel(r, T);
    p.Q *= std::exp(-kHcOverK * term(r, 0, lowestJ(r)) / T);
    return p;
}

namespace {
// The partition sums share() needs at one T, made once (0.101.3: mostPopulated and lines asked for the sum again at every J): the whole sum, or each spin form's own when kept.
struct ShareSums { Partition all, even, odd; };
ShareSums shareSums(const Rotor& r, double T) {
    ShareSums s;
    if (T <= 0) return s;
    if (kept(r)) { s.even = partitionRel(r, T, 0); s.odd = partitionRel(r, T, 1); }
    else s.all = partitionRel(r, T);
    return s;
}
double shareFrom(const Rotor& r, int J, double T, const ShareSums& sums) {
    if (J < 0 || weight(r, J) == 0) return 0;
    if (kept(r)) {   // 0.97.0: the form keeps its high-temperature share, spread over its own levels
        const int par = J % 2;
        if (T <= 0) return J == par ? formShare(r, par) : 0;
        const Partition& p = par ? sums.odd : sums.even;
        if (J > p.top) return 0;
        return formShare(r, par) * weight(r, J) * (2 * J + 1) * std::exp(-kHcOverK * (term(r, 0, J) - term(r, 0, par)) / T) / p.Q;
    }
    const int j0 = lowestJ(r);
    if (T <= 0) return J == j0 ? 1 : 0;
    if (J > sums.all.top) return 0;
    return weight(r, J) * (2 * J + 1) * std::exp(-kHcOverK * (term(r, 0, J) - term(r, 0, j0)) / T) / sums.all.Q;
}
}  // namespace

bool partitionCut(const Rotor& r, double T) {
    const ShareSums s = shareSums(r, T);
    return kept(r) ? s.even.cut || s.odd.cut : s.all.cut;
}

double share(const Rotor& r, int J, double T) {
    if (J < 0 || weight(r, J) == 0) return 0;
    return shareFrom(r, J, T, shareSums(r, T));
}

int mostPopulated(const Rotor& r, double T) {
    const int j0 = lowestJ(r);
    if (T <= 0) return kept(r) ? (formShare(r, 1) > formShare(r, 0) ? 1 : 0) : j0;
    const int top = partition(r, T).top;
    int best = j0; double bs = -1;
    const ShareSums sums = shareSums(r, T);
    for (int J = j0; J <= top; J++) { const double s = shareFrom(r, J, T, sums); if (s > bs) { bs = s; best = J; } }
    return best;
}

std::string Line::name() const {
    if (!label.empty()) return label;
    if (branch == 'R') return "R(" + std::to_string(J) + ")";
    if (branch == 'P') return "P(" + std::to_string(J) + ")";
    return "J " + std::to_string(jLo) + " → " + std::to_string(jHi);
}

bool hasSpectrum(const Rotor& r, Spectrum s) {
    if (s == Spectrum::PureRotation) return r.dipole;
    return r.id == "HCl";
}

extern const double kC2 = kHcOverK;
double absorbanceFactor(double nuCm, double T) { return T > 0 ? nuCm * (1 - std::exp(-kC2 * nuCm / T)) : nuCm; }

namespace {
// 0.122.0: Jacobi eigensolver for small symmetric (2J+1)x(2J+1) asymmetric-top Hamiltonian matrices in the prolate |J, K> basis (I^r representation)
void jacobiSym(std::vector<double>& A, std::vector<double>& V, int n) {
    V.assign(static_cast<std::size_t>(n) * n, 0.0);
    for (int i = 0; i < n; i++) V[static_cast<std::size_t>(i) * n + i] = 1.0;
    for (int sweep = 0; sweep < 60; sweep++) {
        double off = 0.0;
        for (int p = 0; p < n; p++)
            for (int q = p + 1; q < n; q++) off = std::max(off, std::fabs(A[static_cast<std::size_t>(p) * n + q]));
        if (off < 1e-14) break;
        for (int p = 0; p < n; p++) {
            for (int q = p + 1; q < n; q++) {
                const double apq = A[static_cast<std::size_t>(p) * n + q];
                if (std::fabs(apq) < 1e-15) continue;
                const double app = A[static_cast<std::size_t>(p) * n + p], aqq = A[static_cast<std::size_t>(q) * n + q];
                const double tau = (aqq - app) / (2.0 * apq);
                const double t = (tau >= 0 ? 1.0 : -1.0) / (std::fabs(tau) + std::sqrt(1.0 + tau * tau));
                const double c = 1.0 / std::sqrt(1.0 + t * t), s = t * c;
                A[static_cast<std::size_t>(p) * n + p] = app - t * apq;
                A[static_cast<std::size_t>(q) * n + q] = aqq + t * apq;
                A[static_cast<std::size_t>(p) * n + q] = A[static_cast<std::size_t>(q) * n + p] = 0.0;
                for (int r = 0; r < n; r++) {
                    if (r == p || r == q) continue;
                    const double arp = A[static_cast<std::size_t>(r) * n + p], arq = A[static_cast<std::size_t>(r) * n + q];
                    A[static_cast<std::size_t>(r) * n + p] = A[static_cast<std::size_t>(p) * n + r] = c * arp - s * arq;
                    A[static_cast<std::size_t>(r) * n + q] = A[static_cast<std::size_t>(q) * n + r] = s * arp + c * arq;
                }
                for (int r = 0; r < n; r++) {
                    const double vrp = V[static_cast<std::size_t>(r) * n + p], vrq = V[static_cast<std::size_t>(r) * n + q];
                    V[static_cast<std::size_t>(r) * n + p] = c * vrp - s * vrq;
                    V[static_cast<std::size_t>(r) * n + q] = s * vrp + c * vrq;
                }
            }
        }
    }
}

struct AsymState {
    int J = 0, Ka = 0, Kc = 0, gSpin = 1;
    double E = 0;
    std::vector<double> c;   // coefficients in |J, K>, K = -J .. +J (length 2J+1)
};

// 0.122.0: pure-rotation lines for rigid asymmetric tops (H2O, O3, H2CO, CH3OH) via diagonalization of H = A J_a^2 + B J_b^2 + C J_c^2
void asymmetricPureLines(const Rotor& r, double T, std::vector<Line>& out) {
    const int jMax = (r.A > 10.0) ? 7 : 9;
    std::vector<AsymState> states;
    for (int J = 0; J <= jMax; J++) {
        const int n = 2 * J + 1;
        std::vector<double> H(static_cast<std::size_t>(n) * n, 0.0), V;
        const double bc = 0.5 * (r.B[0] + r.C), bm = 0.25 * (r.B[0] - r.C);
        const double jj = static_cast<double>(J) * (J + 1);
        for (int idx = 0; idx < n; idx++) {
            const int K = idx - J;
            H[static_cast<std::size_t>(idx) * n + idx] = bc * jj + (r.A - bc) * K * K;
            if (idx + 2 < n) {
                const double f1 = jj - K * (K + 1.0), f2 = jj - (K + 1.0) * (K + 2.0);
                const double v = bm * std::sqrt(std::max(0.0, f1 * f2));
                H[static_cast<std::size_t>(idx) * n + (idx + 2)] = H[static_cast<std::size_t>(idx + 2) * n + idx] = v;
            }
        }
        jacobiSym(H, V, n);
        std::vector<int> ord(static_cast<std::size_t>(n));
        for (int i = 0; i < n; i++) ord[static_cast<std::size_t>(i)] = i;
        std::sort(ord.begin(), ord.end(), [&](int a, int b) { return H[static_cast<std::size_t>(a) * n + a] < H[static_cast<std::size_t>(b) * n + b]; });
        for (int m = 0; m < n; m++) {
            AsymState st;
            st.J = J;
            st.Ka = (m + 1) / 2;
            st.Kc = J - m / 2;
            const int col = ord[static_cast<std::size_t>(m)];
            st.E = H[static_cast<std::size_t>(col) * n + col];
            if (r.id == "H2O") st.gSpin = ((st.Ka + st.Kc) % 2 == 1) ? 3 : 1;      // C2v ortho/para H2O
            else if (r.id == "O3") st.gSpin = ((st.Ka + st.Kc) % 2 == 0) ? 1 : 0;  // 16O3 spin-0 bosons
            else if (r.id == "H2CO") st.gSpin = (st.Ka % 2 == 1) ? 3 : 1;          // C2v H2CO (C2 along a)
            else st.gSpin = 1;
            st.c.resize(static_cast<std::size_t>(n));
            for (int row = 0; row < n; row++) st.c[static_cast<std::size_t>(row)] = V[static_cast<std::size_t>(row) * n + col];
            states.push_back(std::move(st));
        }
    }
    const double effT = T > 0 ? T : 1.0;
    double Q = 0.0;
    for (const AsymState& st : states)
        if (st.gSpin > 0) Q += st.gSpin * (2 * st.J + 1) * std::exp(-kHcOverK * st.E / effT);
    if (!(Q > 0)) return;
    const bool bType = (r.dipoleAxis == 'b');
    for (std::size_t i = 0; i < states.size(); i++) {
        const AsymState& lo = states[i];
        if (lo.gSpin == 0) continue;
        for (std::size_t j = 0; j < states.size(); j++) {
            const AsymState& hi = states[j];
            if (hi.gSpin == 0 || hi.E <= lo.E + 1e-6) continue;
            const int dJ = hi.J - lo.J;
            if (dJ != 0 && dJ != 1) continue;
            const int dKa = std::abs(hi.Ka - lo.Ka), dKc = std::abs(hi.Kc - lo.Kc);
            if (bType) { if (dKa % 2 != 1 || dKc % 2 != 1) continue; }
            else { if (dKa % 2 != 0 || dKc % 2 != 1) continue; }
            // Direction-cosine matrix element in the prolate |J, K> basis
            double amp = 0.0;
            const int J = lo.J;
            if (!bType) {   // a-type (Delta K = 0)
                for (int K = -J; K <= J; K++) {
                    const double cLo = lo.c[static_cast<std::size_t>(K + J)];
                    const double cHi = hi.c[static_cast<std::size_t>(K + hi.J)];
                    if (dJ == 0 && J > 0) amp += cLo * cHi * K * std::sqrt((2.0 * J + 1.0) / (static_cast<double>(J) * (J + 1.0)));
                    else if (dJ == 1) amp += cLo * cHi * std::sqrt((static_cast<double>(J + 1) * (J + 1) - K * K) / (J + 1.0));
                }
            } else {        // b-type (Delta K = +-1)
                for (int K = -J; K <= J; K++) {
                    const double cLo = lo.c[static_cast<std::size_t>(K + J)];
                    for (int sgn : {-1, 1}) {
                        const int Kp = K + sgn;
                        if (Kp < -hi.J || Kp > hi.J) continue;
                        const double cHi = hi.c[static_cast<std::size_t>(Kp + hi.J)];
                        if (dJ == 0 && J > 0)
                            amp += cLo * cHi * 0.5 * std::sqrt((2.0 * J + 1.0) * (J - sgn * K) * (J + sgn * K + 1.0) / (static_cast<double>(J) * (J + 1.0)));
                        else if (dJ == 1)
                            amp += cLo * cHi * (-0.5 * sgn) * std::sqrt(static_cast<double>(J + sgn * K + 1) * (J + sgn * K + 2) / (J + 1.0));
                    }
                }
            }
            const double S = amp * amp;
            if (S < 1e-12) continue;
            const double pop = lo.gSpin * std::exp(-kHcOverK * lo.E / effT) / Q;
            Line l;
            l.branch = 'J'; l.J = lo.J; l.m = hi.J; l.jLo = lo.J; l.jHi = hi.J; l.iso = r.iso;
            l.nu = hi.E - lo.E;
            l.strength = pop * S;
            l.label = std::to_string(hi.J) + "_" + std::to_string(hi.Ka) + std::to_string(hi.Kc) + " ← " +
                      std::to_string(lo.J) + "_" + std::to_string(lo.Ka) + std::to_string(lo.Kc);
            out.push_back(std::move(l));
        }
    }
}
}  // namespace

std::vector<Line> lines(const std::string& id, int iso, Spectrum s, double T, double minRel, Measure meas, SpinMix mix) {
    std::vector<Line> out;
    std::vector<int> isos{iso};
    if (id == "HCl" && iso == kNatural) isos = {kH35Cl, kH37Cl};
    for (const int is : isos) {
        Rotor r = rotor(id, is);
        r.mix = mix;
        if (!hasSpectrum(r, s)) return {};
        if (s == Spectrum::PureRotation && r.top == Top::Asymmetric) {
            asymmetricPureLines(r, T, out);
            continue;
        }
        if (s == Spectrum::PureRotation && r.top == Top::Symmetric) {
            const double effT = T > 0 ? T : 1.0;
            const int top = std::min(40, std::max(1, partition(r, effT).top));
            double Q = 0.0;
            for (int J = 0; J <= top; J++)
                for (int K = -J; K <= J; K++)
                    Q += (2 * J + 1) * std::exp(-kHcOverK * (r.B[0] * J * (J + 1) + (r.C - r.B[0]) * K * K) / effT);
            for (int J = 0; J <= top; J++) {
                double str = 0.0;
                for (int K = -J; K <= J; K++) {
                    const double E = r.B[0] * J * (J + 1) + (r.C - r.B[0]) * K * K;
                    const double hl = (static_cast<double>(J + 1) * (J + 1) - K * K) / (J + 1.0);
                    str += hl * std::exp(-kHcOverK * E / effT) / Q;
                }
                Line l; l.branch = 'J'; l.J = J; l.m = J + 1; l.jLo = J; l.jHi = J + 1; l.iso = r.iso;
                l.nu = 2.0 * r.B[0] * (J + 1);
                l.strength = str;
                if (l.nu > 0 && l.strength > 0) out.push_back(l);
            }
            continue;
        }
        const double ab = (id == "HCl" && iso == kNatural) ? r.abundance : 1;
        const int top = std::max(1, partition(r, T > 0 ? T : 1).top);
        const ShareSums sums = shareSums(r, T > 0 ? T : 0);   // 0.101.3: once, not at every J
        // 0.99.5: a line's upper level at most risingTop of its v. Beyond it the one-term centrifugal formula falls, and when hot the sum reaches
        // risingTop, so until 0.99.4 the last J gave lines with nu <= 0 (and a positive absorbance, nu (1 - e^(-c2 nu/T)) > 0 for nu < 0).
        const int top0 = risingTop(r, 0), top1 = risingTop(r, 1);
        const auto keep = [&out](const Line& l) { if (l.nu > 0) out.push_back(l); };
        for (int J = lowestJ(r); J <= top; J++) {
            const double n = shareFrom(r, J, T > 0 ? T : 0, sums) * ab;
            if (s == Spectrum::PureRotation) {
                if (J + 1 > top0) continue;
                Line l; l.branch = 'J'; l.J = J; l.m = J + 1; l.jLo = J; l.jHi = J + 1; l.iso = r.iso;
                l.nu = term(r, 0, J + 1) - term(r, 0, J);
                l.strength = n * (J + 1.0) / (2 * J + 1);
                keep(l);
            } else {
                Line R; R.branch = 'R'; R.J = J; R.m = J + 1; R.vLo = 0; R.vHi = 1; R.jLo = J; R.jHi = J + 1; R.iso = r.iso;
                R.nu = r.nu0 + term(r, 1, J + 1) - term(r, 0, J);
                R.strength = n * (J + 1.0) / (2 * J + 1) * std::max(0.0, hermanWallis(r, R.m));
                if (J + 1 <= top1) keep(R);
                if (J >= 1 && J - 1 <= top1) {
                    Line P; P.branch = 'P'; P.J = J; P.m = -J; P.vLo = 0; P.vHi = 1; P.jLo = J; P.jHi = J - 1; P.iso = r.iso;
                    P.nu = r.nu0 + term(r, 1, J - 1) - term(r, 0, J);
                    P.strength = n * static_cast<double>(J) / (2 * J + 1) * std::max(0.0, hermanWallis(r, P.m));
                    keep(P);
                }
            }
        }
    }
    if (meas == Measure::Absorbance) for (Line& l : out) l.strength *= absorbanceFactor(l.nu, T);   // 0.96.0: HITRAN's line intensity (rotation.h, Measure)
    double top = 0;
    for (const Line& l : out) top = std::max(top, l.strength);
    if (top <= 0) return {};
    std::vector<Line> kept;
    for (Line& l : out) { l.strength /= top; if (l.strength >= minRel) kept.push_back(l); }
    std::sort(kept.begin(), kept.end(), [](const Line& a, const Line& b) { return a.nu < b.nu; });
    return kept;
}

double inertiaKgM2(const Rotor& r) { return r.B[0] > 0 ? atom::kPlanckJs / (8 * atom::kPi * atom::kPi * atom::kC * 100 * r.B[0]) : 0; }
double omegaRadS(const Rotor& r, int J) {
    const double I = inertiaKgM2(r);
    return I > 0 ? std::sqrt(static_cast<double>(J) * (J + 1)) * atom::kPlanckJs / (2 * atom::kPi) / I : 0;
}
double screenTurnS(const Rotor& r, int J) { const double w = omegaRadS(r, J); return w > 0 ? 2 * atom::kPi / w * kSlowDown : 0; }

}  // namespace molecule::rot
