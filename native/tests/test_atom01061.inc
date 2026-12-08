// 0.106.1, WRITTEN BEFORE the code. Fail on 0.106.0.
// (1) The deuteron's Density look at its centre. The fold of the proton's exponential charge over the proton's position (x = s / 2) gives at R = 0
//     rho(0) = int 4 pi x^2 P_x(x) K(x) dx, P_x(x) = 8 (u^2 + w^2)(2x) / (4 pi (2x)^2), K(x) = e^(-x / b) / (8 pi b^3), b = r_p / sqrt(12)
//     (the S + D waves of CD-Bonn, unpolarised). Worked out here by its own quadrature (Simpson, 0.001 fm steps), then scaled as the model scales
//     (Z / fx^3: the density's integral is 1 before the scale). Until 0.106.0 the R = 0 node of the fold left out the step 0.025 fm and was 40 x too high.
//     Also: the density at R = 0 and at the next node (0.025 fm, the fold table's step) agree within 2 % (a smooth middle, no spike).
// (2) The deformed charge density's intrinsic quadrupole moment. The shape's beta2 comes from Q0 / (Z <r^2>_point) (quadrupole.h betaFromRatio,
//     atom_core.cpp nucBE2ShapeBeta), so Q0 = Z shapeMomentRatio(beta2) pointProtonMs(Z, N). The nucleons' own sizes are round and add nothing to a
//     quadrupole moment, so the charge density must carry the same Q0. 0.106.0 set <3z^2 - r^2> = shapeMomentRatio x <r^2>_charge and so overshot Q0 by
//     <r^2>_charge / <r^2>_point (5 % for U-238, 30 % for Ne-20). Checked for Ne-20, Mg-24 (light) and U-238 (heavy) by a midpoint sum of the
//     density here (body frame), and for U-238's dots; where the shape comes from the measured B(E2) also against the measured Q0 itself (nucBE2Q0Fm2).
static void testNuclear01061() {
    {
        const NucleusChargeDensity d = nucleusChargeDensity(1, 1, 0, 0, 1, 0);
        const double b = kProtonRmsFm / std::sqrt(12.0), h = 0.001;
        double I = 0;
        for (int i = 0; i <= 30000; i++) {
            const double x = i * h, s = 2 * x, w = (i == 0 || i == 30000) ? 1 : (i % 2 ? 4 : 2);
            if (x <= 0) continue;
            const double u = deuteronU(s), ww = deuteronW(s), px = 8 * (u * u + ww * ww) / (4 * kPi * s * s), k = std::exp(-x / b) / (8 * kPi * b * b * b);
            I += w * 4 * kPi * x * x * px * k;
        }
        I *= h / 3;
        const double want = 1.0 * I / (d.fx * d.fx * d.fz), got = d.atBody(0, 0), next = d.atBody(0, 0.025 * d.fz);
        std::printf("  deuteron centre: rho(0) %.6g e/fm^3 (by hand %.6g), rho(0.025 fm x scale) %.6g, ratio %.4f\n", got, want, next, got / next);
        checkNum("0.106.1 deuteron: the charge density at the centre = the fold by hand (int 4 pi x^2 P_x K dx, scaled) within 0.5 %", got, want, 5e-3);
        checkTrue("0.106.1 deuteron: the centre and the fold table's next node agree within 2 % (no spike at R = 0)", std::fabs(got / next - 1) < 0.02);
    }
    struct Nuc { int Z, N; const char* name; };
    for (const Nuc& u : {Nuc{10, 10, "Ne-20"}, Nuc{12, 12, "Mg-24"}, Nuc{92, 146, "U-238"}}) {
        const NucleusChargeDensity d = nucleusChargeDensity(u.Z, u.N, 0, 0, 1);
        if (d.beta == 0) { checkTrue(std::string("0.106.1 ") + u.name + " is deformed in the lab", false); continue; }
        const int M = 1200;
        const double R = d.rEff, hh = R / M;
        double q = 0, zz = 0, rr = 0;
        for (int iz = 0; iz < M; iz++) for (int ip = 0; ip < M; ip++) {
            const double rp = (ip + 0.5) * hh, z = (iz + 0.5) * hh, v = d.atBody(rp, z) * 2 * kPi * rp * hh * hh * 2;
            q += v; zz += v * z * z; rr += v * (rp * rp + z * z);
        }
        const double q0 = (3 * zz - rr), want = u.Z * shapeMomentRatio(d.beta) * pointProtonMs(u.Z, u.N);
        std::printf("  %s (beta %.4f): Q0 of the charge density %.4f e fm^2, Z ratio <r^2>_point %.4f, measured B(E2) Q0 %.4f; charge %.5f\n", u.name, d.beta, q0, want, nucBE2Q0Fm2(u.Z, u.N), q);
        checkNum(std::string("0.106.1 ") + u.name + ": the charge density's Q0 = Z shapeMomentRatio(beta2) <r^2>_point (pointProtonMs) within 2e-3", q0, want, 2e-3);
        checkNum(std::string("0.106.1 ") + u.name + ": its <r^2> is still the measured charge radius squared", rr / q, std::pow(chargeRadius(u.Z, u.N)->rms, 2), 2e-3);
        const double qm = nucBE2Q0Fm2(u.Z, u.N), bm = nucBE2ShapeBeta(u.Z, u.N);
        if (std::isfinite(qm) && std::isfinite(bm) && std::fabs(bm - d.beta) < 1e-12)
            checkNum(std::string("0.106.1 ") + u.name + ": the charge density's Q0 = the measured B(E2)'s Q0 = sqrt(16 pi B(E2) / 5) within 2e-3", q0, qm, 2e-3);
    }
    {
        const std::vector<double> p = nucleusChargeDots(92, 146, 20000, 0, 0, 1, 3);
        double zz = 0, rr = 0;
        const std::size_t n = p.size() / 3;
        for (std::size_t i = 0; i < n; i++) { const double x = p[3 * i], y = p[3 * i + 1], z = p[3 * i + 2]; zz += z * z; rr += x * x + y * y + z * z; }
        const double beta = nucleusChargeDensity(92, 146, 0, 0, 1).beta;
        checkNum("0.106.1 U-238 charge dots: Z <3z^2 - r^2> = Z shapeMomentRatio(beta2) <r^2>_point", 92 * (3 * zz - rr) / double(n), 92 * shapeMomentRatio(beta) * pointProtonMs(92, 146), 1e-9);
    }
}
