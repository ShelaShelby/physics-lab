// 0.106.3, WRITTEN BEFORE the code (fails on 0.106.2): nuclearMassMe takes the binding energy from the unrounded AME2020 table (ame.h, B/A in keV to 4 decimals),
// not from kBeaLines (whole keV per nucleon). Reference: AME2020 mass.mas20.txt as typed into ame_data.inc (H-2: B/A = 1112.2831 keV).
// M = Z m_p + N m_n - B / c^2 with the CODATA 2022 masses of atom_core.h. Rounding B to whole keV per nucleon moved the deuteron 0.57 keV (1.1e-3 m_e).
static void testAtom01063() {
    using namespace atom;
    long n = 0, bad = 0; double worst = 0;
    for (int Z = 1; Z <= 118; Z++)
        for (int N = 0; N <= 180; N++) {
            const AmeRow* r = ame(Z, N);
            if (!r) continue;
            n++;
            const double want = Z * kMpOverMe + N * (kMnU / kMeInU) - r->bindPerA * (Z + N) * 1e3 / kMecEV;
            const double e = std::fabs(nuclearMassMe(Z, N) - want);
            worst = std::max(worst, e / want);
            if (!(e <= 1e-12 * want)) bad++;
        }
    std::printf("atom 0.106.3: nuclearMassMe against the unrounded AME2020 binding: %ld nuclides, %ld off, worst relative %.3e\n", n, bad, worst);
    checkTrue("atom 0.106.3: every AME2020 nuclide's nuclearMassMe uses the unrounded binding energy (1e-12 relative)", n == ameCount() && bad == 0);
    const double d = 1 * kMpOverMe + 1 * (kMnU / kMeInU) - 2 * 1112.2831e3 / kMecEV;   // the deuteron, AME2020 B/A typed from mass.mas20.txt
    checkNum("atom 0.106.3: the deuteron's mass is Z m_p + N m_n - 2 x 1112.2831 keV (AME2020, no rounding), 1e-12 m_e", nuclearMassMe(1, 1), d, 1e-12);
}
