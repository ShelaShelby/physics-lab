// 0.123.0: the Stark card's speed (atom.stark_drag fell to 130.7 frames a second on the owner's PC in 0.122.0: 7.5 ms of processor time a frame). fineSet now keeps
// the field-free parts of its matrix; the levels must be bit for bit those of fineSetDirect (0.122.0's fineSet, which builds everything each call), for every n the card
// shows, every m_j, fields from 0 to beyond the saddle point, hydrogen and deuterium (N enters the recoil term: a cache keyed wrongly on it would give H's levels for D).
static void testStarkCache0123() {
    namespace st = atom::stark;
    bool same = true, sizes = true;
    int blocks = 0;
    for (int N : {0, 1, 0}) {                                        // (H, then D, then H again: the kept terms of each isotope stay apart)
        for (const double mu : {st::reducedMassH(), 1.0}) {          // (hydrogen-1's reduced mass and the infinitely heavy nucleus: mu enters the per-field part only)
        for (int n = 1; n <= 5; n++)
            for (int mj2 = 1; mj2 <= 2 * n - 1; mj2 += 2)
                for (double frac : {0.0, 1e-9, 0.013, 0.37, 1.0, 1.6}) {
                    const double F = frac * st::saddleFieldAu(n, mu);
                    const st::FineSet a = st::fineSet(n, mj2, F, mu, N), b = st::fineSetDirect(n, mj2, F, mu, N);
                    blocks++;
                    if (a.level.size() != b.level.size() || a.level.empty()) { sizes = false; continue; }
                    for (std::size_t k = 0; k < a.level.size(); k++)
                        if (std::memcmp(&a.level[k].shiftAu, &b.level[k].shiftAu, sizeof(double)) != 0 || a.level[k].l != b.level[k].l ||
                            a.level[k].twoJ != b.level[k].twoJ || a.level[k].paired != b.level[k].paired) same = false;
                }
        }
    }
    checkTrue("0.123.0: fineSet with its kept field-free terms gives the levels of 0.122.0's fineSet bit for bit (n = 1 to 5, every m_j, 6 fields, two masses, N = 0 and 1; " +
          std::to_string(blocks) + " blocks)", same && sizes);
    // the line's components: kept field-free parts, bit for bit 0.122.0's
    bool sameC = true;
    int lines = 0;
    for (int nu = 2; nu <= 5; nu++)
        for (int nl = 1; nl < nu; nl++)
            for (double frac : {0.0, 0.2, 1.0}) {
                const double mu = st::reducedMassH(), F = frac * st::saddleFieldAu(nu, mu);
                const std::vector<st::Component> a = st::lineComponents(nu, nl, F, mu), b = st::lineComponentsDirect(nu, nl, F, mu);
                lines++;
                if (a.size() != b.size() || a.empty()) { sameC = false; continue; }
                for (std::size_t k = 0; k < a.size(); k++)
                    if (std::memcmp(&a[k].shiftAu, &b[k].shiftAu, sizeof(double)) != 0 || std::memcmp(&a[k].strength, &b[k].strength, sizeof(double)) != 0 || a[k].q != b[k].q ||
                        a[k].up.n1 != b[k].up.n1 || a[k].up.n2 != b[k].up.n2 || a[k].up.m != b[k].up.m || a[k].lo.n1 != b[k].lo.n1 || a[k].lo.n2 != b[k].lo.n2 || a[k].lo.m != b[k].lo.m) sameC = false;
            }
    checkTrue("0.123.0: lineComponents with its kept field-free parts gives 0.122.0's components bit for bit (every line of n = 2 to 5, 3 fields; " + std::to_string(lines) + " cases)", sameC);
    // the speed on the build machine (printed, not checked): the 15 blocks of n = 1 to 5 the card asks for at one field
    const double mu = st::reducedMassH(), F = 0.5 * st::saddleFieldAu(5, mu);
    double sink = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int r = 0; r < 20; r++) for (int n = 1; n <= 5; n++) for (int mj2 = 1; mj2 <= 2 * n - 1; mj2 += 2) sink += st::fineSetDirect(n, mj2, F, mu, 0).level[0].shiftAu;
    const double tOld = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20;
    t0 = std::chrono::steady_clock::now();
    for (int r = 0; r < 20; r++) for (int n = 1; n <= 5; n++) for (int mj2 = 1; mj2 <= 2 * n - 1; mj2 += 2) sink += st::fineSet(n, mj2, F, mu, 0).level[0].shiftAu;
    const double tNew = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20;
    std::printf("0.123.0 timing: the 15 Stark blocks of n = 1 to 5 at one field: %.3f ms (0.122.0: %.3f ms) [%g]\n", tNew, tOld, sink * 0);
}
