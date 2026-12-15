// Molecule Lab, Realistic style (0.21 stage 1) tests, written before the code. Independent references only:
//  - the electron count of each molecule (the sum of the atomic numbers, typed again HERE from the job text),
//  - the MEASURED dipole moments from NIST CCCBDB (experimental, debye; reference codes as CCCBDB gives them; the zeros are by symmetry, NSRDS-NBS10), typed again here,
//  - the molecules' symmetry (mirror planes, inversion, axes),
//  - statistics (a chi-square test of the Monte Carlo dots), geometry (the volume of a sphere), topology (a closed surface).
// The computed numbers (the density, the potential, the calculation's own dipole) come from the embedded data (tools/make_density_data.py).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "molecule/density.h"
#include "molecule/molecule.h"
#include "molecule/vibration.h"
#include "render/shaders.h"

using namespace molecule;

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL: %s\n", what.c_str()); }
}
static std::string f(double v) { char b[64]; std::snprintf(b, sizeof b, "%.6g", v); return b; }
static const double kPi = 3.14159265358979323846;

struct Ref { const char* id; int electrons; double dipoleD; const char* src; };
static const Ref kRef[] = {
    {"H2", 2, 0, "symmetry (NSRDS-NBS10)"}, {"N2", 14, 0, "symmetry (NSRDS-NBS10)"}, {"O2", 16, 0, "symmetry (NSRDS-NBS10)"},
    {"HCl", 18, 1.093, "NISTDiatomic"}, {"CO2", 22, 0, "symmetry (NSRDS-NBS10)"}, {"H2O", 10, 1.857, "1991Sho/Ebe:5875-5882"},
    {"O3", 24, 0.530, "NSRDS-NBS10"}, {"NH3", 10, 1.476, "1970Shi:3572-3576"}, {"CH4", 10, 0, "symmetry (NSRDS-NBS10)"},
    {"HCN", 14, 2.980, "NSRDS-NBS10"}, {"C2H2", 14, 0, "symmetry (NSRDS-NBS10)"}, {"H2CO", 16, 2.332, "2003The/Cal:8910-8915"},
    {"C2H4", 16, 0, "symmetry (NSRDS-NBS10)"}, {"CH3OH", 18, 1.672, "1981Sas/Lee:228-230"}, {"C6H6", 42, 0, "symmetry (NSRDS-NBS10)"},
};

// ln rho between grid points: tricubic (Catmull-Rom) on ln rho, which is smooth away from the nuclei (a fair way to compare two points that are not grid points)
static double cr(double p0, double p1, double p2, double p3, double t) { return p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0))); }
static double logSample(const dens::Grid& g, double x, double y, double z) {
    const double fx = (x - g.ox) / g.h, fy = (y - g.oy) / g.h, fz = (z - g.oz) / g.h;
    const int i = static_cast<int>(std::floor(fx)), j = static_cast<int>(std::floor(fy)), k = static_cast<int>(std::floor(fz));
    if (i < 1 || j < 1 || k < 1 || i + 2 >= g.nx || j + 2 >= g.ny || k + 2 >= g.nz) return -1e9;
    const auto L = [&](int a, int b, int c) { return std::log(std::max(1e-30f, g.at(a, b, c))); };
    double zz[4];
    for (int c = 0; c < 4; c++) {
        double yy[4];
        for (int b = 0; b < 4; b++) yy[b] = cr(L(i - 1, j - 1 + b, k - 1 + c), L(i, j - 1 + b, k - 1 + c), L(i + 1, j - 1 + b, k - 1 + c), L(i + 2, j - 1 + b, k - 1 + c), fx - i);
        zz[c] = cr(yy[0], yy[1], yy[2], yy[3], fy - j);
    }
    return cr(zz[0], zz[1], zz[2], zz[3], fz - k);
}
// the grid index of the lattice point at (x, y, z), or -1 when it is not (to 1e-6 h) a grid point
static int gridIndex(const dens::Grid& g, double v, double o, int n) {
    const double t = (v - o) / g.h;
    const double r = std::round(t);
    if (std::fabs(t - r) > 1e-6 || r < 0 || r >= n) return -1;
    return static_cast<int>(r);
}
// every grid point with rho > 1e-3 against its image under the map M (a symmetry of the molecule that maps the grid onto itself): equal within 1 %
template <class M> static void latticeSymmetry(const dens::Data& d, const char* what, M map) {
    const dens::Grid& g = d.rho;
    long n = 0, off = 0;
    double worst = 0;
    for (int k = 0; k < g.nz; k++)
        for (int j = 0; j < g.ny; j++)
            for (int i = 0; i < g.nx; i++) {
                const double v = g.at(i, j, k);
                if (v <= 1e-3) continue;
                double x = g.x(i), y = g.y(j), z = g.z(k);
                map(x, y, z);
                const int a = gridIndex(g, x, g.ox, g.nx), b = gridIndex(g, y, g.oy, g.ny), c = gridIndex(g, z, g.oz, g.nz);
                if (a < 0 || b < 0 || c < 0) { off++; continue; }
                worst = std::max(worst, std::fabs(g.at(a, b, c) - v) / v);
                n++;
            }
    std::printf("  symmetry %s %s: %ld grid points above 1e-3, worst difference %s %%\n", d.id.c_str(), what, n, f(100 * worst).c_str());
    check(off == 0 && n > 1000, d.id + " " + what + ": the image of every grid point is a grid point (" + std::to_string(off) + " are not, " + std::to_string(n) + " compared)");
    check(worst < 0.01, d.id + " " + what + ": density equal within 1 % (worst " + f(100 * worst) + " %)");
}

// 0.24: the density vibrating (water). References: the conservation of charge (10 electrons at every moment), the still density's own checks (the dipole recomputed
// from the stored grid), the vibration calculation (a separate one: the swing's nuclei and, independently, the infrared intensity: the dipole change across a swing of
// A times the zero-point turning point Q0 must be about 2 A Q0 |d mu / d Q|, with |d mu / d Q| = sqrt(I 12 eps0 c^2 / N_A); within 10 %, as the swing is large and
// the dipole not exactly linear in it; CODATA 2022 constants)
struct VibEndRef { const double* d; };
static void testVibDensity() {
    const dens::Data* d = dens::get("H2O");
    const molecule::Molecule& w = molecule::get(molecule::findId("H2O"));
    const auto& md = molecule::vib::modes("H2O");
    check(d && md.size() == 3, "water: still density and 3 modes");
    if (!d || md.size() != 3) return;
    const double kNA = 6.02214076e23, kEps0 = 8.8541878188e-12, kC = 299792458.0, kE = 1.602176634e-19, kA0 = 5.29177210544e-11, kHbar = 1.054571817e-34, kPi = 3.14159265358979323846;
    for (int k = 0; k < 3; k++) {
        const dens::VibDensityMode* m = dens::vibDensity("H2O", k);
        check(m != nullptr, "water mode " + std::to_string(k) + ": has a vibrating density");
        if (!m) continue;
        check(std::fabs(m->A - molecule::vib::drawnScale(w, md[k], true)) < 1e-9, "water mode " + std::to_string(k) + ": made for the picture's own swing (A " + f(m->A) + ")");
        const std::vector<double> tp = molecule::vib::turningPoint(w, md[k]);
        double off = 0;
        for (std::size_t a = 0; a < d->nuclei.size(); a++) {
            const double want[3] = {d->nuclei[a].x + m->A * tp[3 * a] / dens::kA0Angstrom, d->nuclei[a].y + m->A * tp[3 * a + 1] / dens::kA0Angstrom, d->nuclei[a].z + m->A * tp[3 * a + 2] / dens::kA0Angstrom};
            off = std::max({off, std::fabs(m->plus.nuclei[a].x - want[0]), std::fabs(m->plus.nuclei[a].y - want[1]), std::fabs(m->plus.nuclei[a].z - want[2])});
        }
        check(off < 1e-6, "water mode " + std::to_string(k) + ": the + end's nuclei are the swing's (" + f(off) + " bohr)");
        for (double s : {-1.0, -0.5, 0.5, 1.0}) {
            dens::Data b; dens::blendVib(*d, *m, s, b);
            const double n = dens::electronCount(b);
            check(std::fabs(n / 10 - 1) < 0.005, "water mode " + std::to_string(k) + " at " + f(s) + ": 10 electrons within 0.5 % (" + f(n) + ")");
            if (s == 1.0 || s == -1.0) {
                double mu[3]; dens::dipoleFromGrid(b, mu);
                const VibEndRef e{s > 0 ? m->plus.dip : m->minus.dip};
                const double dd = std::hypot(mu[0] - e.d[0], mu[1] - e.d[1], mu[2] - e.d[2]) * dens::kAuDebye;
                check(dd < 0.05, "water mode " + std::to_string(k) + " end " + f(s) + ": the grid's dipole is the calculation's within 0.05 D (" + f(dd) + " D)");
            }
        }
        const double dmu = std::hypot(m->plus.dip[0] - m->minus.dip[0], m->plus.dip[1] - m->minus.dip[1], m->plus.dip[2] - m->minus.dip[2]) * kE * kA0;   // C m
        const double Q0 = std::sqrt(kHbar / (2 * kPi * kC * md[k].nuSwing * 100)), slope = std::sqrt(md[k].irKmMol * 1000 * 12 * kEps0 * kC * kC / kNA);
        const double ratio = dmu / (2 * m->A * Q0 * slope);
        check(std::fabs(ratio - 1) < 0.10, "water mode " + std::to_string(k) + ": the dipole change across the swing matches the vibration calculation's infrared intensity (" + f(ratio) + ")");
    }
    check(dens::vibDensity("H2O", 3) == nullptr && dens::vibDensity("CO2", 0) == nullptr, "no vibrating density where none was made");
}

// 0.57.1: blendVib no longer copies the whole still density before writing its values over it (plain waste). The same numbers bit for bit as the earlier way
// (copy everything, then the same quadratic per value, written out here as it was), also into a Data that held another molecule before (its lists reused).
static void testPlainWaste0571() {
    const dens::Data* d = dens::get("H2O");
    const dens::VibDensityMode* m = dens::vibDensity("H2O", 0);
    check(d && m, "plain waste: water's density and its first vibrating mode");
    if (!d || !m) return;
    dens::Data out;
    if (const dens::Data* other = dens::get("C6H6")) out = *other;
    for (double s : {-1.0, -0.37, 0.0, 0.81, 1.0}) {
        // 0.122.0 (reference changed on purpose): blendVib now uses Lagrangian promolecule nuclear advection rather than raw Eulerian blending;
        // check that reusing `out` (previously holding C6H6) gives bit-for-bit identical output to a fresh Data, and withFine=false matches the surface.
        dens::Data ref;
        dens::blendVib(*d, *m, s, ref);
        dens::blendVib(*d, *m, s, out);
        const auto sameGrid = [](const dens::Grid& x, const dens::Grid& y) { return x.ox == y.ox && x.oy == y.oy && x.oz == y.oz && x.h == y.h && x.nx == y.nx && x.ny == y.ny && x.nz == y.nz && x.v == y.v; };
        bool same = out.id == ref.id && out.basis == ref.basis && out.method == ref.method && out.energy == ref.energy && out.electrons == ref.electrons && out.spin2S == ref.spin2S &&
                    out.r1 == ref.r1 && out.r0 == ref.r0 && out.lnMin == ref.lnMin && out.lnStep == ref.lnStep && out.potScale == ref.potScale &&
                    sameGrid(out.rho, ref.rho) && sameGrid(out.pot, ref.pot) && out.fine.size() == ref.fine.size() && out.nuclei.size() == ref.nuclei.size();
        for (int c = 0; c < 3; c++) same = same && out.dip[c] == ref.dip[c];
        for (std::size_t k = 0; same && k < ref.nuclei.size(); k++) same = out.nuclei[k].Z == ref.nuclei[k].Z && out.nuclei[k].x == ref.nuclei[k].x && out.nuclei[k].y == ref.nuclei[k].y && out.nuclei[k].z == ref.nuclei[k].z;
        for (std::size_t g = 0; same && g < ref.fine.size(); g++) same = out.fine[g].atom == ref.fine[g].atom && out.fine[g].h == ref.fine[g].h && out.fine[g].m == ref.fine[g].m && out.fine[g].v == ref.fine[g].v;
        check(same, "plain waste: blendVib at s = " + f(s) + " into a reused Data is identical bit for bit to a fresh Data");
        // the vibrating surface is made from a blend without the fine cubes (the surface does not read them): the same surface bit for bit
        dens::Data noFine;
        dens::blendVib(*d, *m, s, noFine, false);
        dens::Mesh ma, mb;
        dens::densitySurface(ref, 0.002, 2, ma);
        dens::densitySurface(noFine, 0.002, 2, mb);
        check(noFine.fine.empty() && ma.p == mb.p && ma.n == mb.n && ma.tri == mb.tri && ma.value == mb.value && ma.triangles() > 1000,
              "plain waste: the surface at s = " + f(s) + " from the blend without fine cubes is the same bit for bit (" + std::to_string(ma.triangles()) + " triangles)");
    }
    // marchTets: the crossed edges' vertices from a table in place of the hash map: the same mesh bit for bit (vertices, their order, normals, triangles)
    for (const char* id : {"H2O", "C6H6", "CH3OH"}) {
        const dens::Data* q = dens::get(id);
        if (!q) { check(false, std::string("plain waste: ") + id + "'s density"); continue; }
        for (int stride : {1, 2}) {
            const dens::Grid& g = q->rho;
            const int nx = (g.nx - 1) / stride + 1, ny = (g.ny - 1) / stride + 1, nz = (g.nz - 1) / stride + 1;
            std::vector<float> lf(static_cast<std::size_t>(nx) * ny * nz);
            for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++)
                lf[(static_cast<std::size_t>(k) * ny + j) * nx + i] = std::log(std::max(g.at(i * stride, j * stride, k * stride), 1e-30f));
            for (double iso : {0.001, 0.02}) {
                dens::Mesh a, b;
                dens::marchTets(lf.data(), nx, ny, nz, g.ox, g.oy, g.oz, g.h * stride, std::log(iso), a, true);
                dens::marchTets(lf.data(), nx, ny, nz, g.ox, g.oy, g.oz, g.h * stride, std::log(iso), b);
                check(a.p == b.p && a.n == b.n && a.tri == b.tri && a.value == b.value && a.triangles() > 100,
                      std::string("plain waste: marchTets ") + id + " stride " + std::to_string(stride) + " iso " + f(iso) + ": the table gives the hash map's mesh bit for bit (" + std::to_string(a.triangles()) + " triangles)");
            }
        }
    }
}

// 0.98.1, WRITTEN BEFORE the code: the potential is NaN where it was not computed. blendVib's quadratic f0 + a (f+ - f-) + b (f+ + f- - 2 f0) with a NaN end
// gave NaN at every phase, even s = 0 (0 x NaN = NaN), so a valid still value was lost. At s = 0 the blend must give the still potential exactly; between,
// the energy and the dipole follow the quadratic through the three (Lagrange: f- s(s-1)/2 + f0 (1 - s^2) + f+ s(s+1)/2).
static void testBlendVibNaN0981() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    dens::Data d;
    d.id = "test"; d.nuclei = {{8, 0.0, 0.0, 0.0}};
    d.energy = -76.40; d.dip[0] = 0.1; d.dip[1] = -0.2; d.dip[2] = 0.73;
    const auto grid = [](dens::Grid& g, std::vector<float> v) { g.ox = g.oy = g.oz = 0; g.h = 1; g.nx = 2; g.ny = 2; g.nz = 2; g.v = std::move(v); };
    grid(d.rho, {1, 2, 3, 4, 5, 6, 7, 8});
    grid(d.pot, {0.10f, -0.20f, 0.30f, -0.40f, 0.50f, 0.60f, 0.70f, nan});
    dens::VibDensityMode m;
    m.mode = 0;
    m.plus.nuclei = {{8, 0.1, 0.0, 0.0}}; m.minus.nuclei = {{8, -0.1, 0.0, 0.0}};
    m.plus.rho = {1.1f, 2.1f, 3.1f, 4.1f, 5.1f, 6.1f, 7.1f, 8.1f}; m.minus.rho = {0.9f, 1.9f, 2.9f, 3.9f, 4.9f, 5.9f, 6.9f, 7.9f};
    m.plus.pot = {0.12f, nan, 0.33f, nan, 0.55f, 0.61f, 0.72f, 0.80f};      // + end not computed at 1 and 3
    m.minus.pot = {0.08f, -0.21f, nan, nan, 0.45f, 0.59f, 0.69f, 0.80f};    // - end not computed at 2 and 3
    m.plus.energy = -76.38; m.minus.energy = -76.37;
    m.plus.dip[0] = 0.15; m.plus.dip[1] = -0.25; m.plus.dip[2] = 0.80; m.minus.dip[0] = 0.04; m.minus.dip[1] = -0.18; m.minus.dip[2] = 0.69;
    dens::Data out;
    dens::blendVib(d, m, 0.0, out, false);
    bool still = out.pot.v.size() == 8;
    for (std::size_t i = 0; still && i < 7; i++) still = out.pot.v[i] == d.pot.v[i];
    check(still && std::isnan(out.pot.v[7]), "vibrating potential at s = 0: the still potential exactly, where an end is NaN too (NaN only where the still value is)");
    for (double s : {-0.6, 0.45, 1.0}) {
        dens::blendVib(d, m, s, out, false);
        bool fin = true;
        for (std::size_t i = 0; i < 7; i++) fin = fin && std::isfinite(out.pot.v[i]);
        const auto lag = [s](double fm, double f0, double fp) { return fm * s * (s - 1) / 2 + f0 * (1 - s * s) + fp * s * (s + 1) / 2; };
        const bool both = std::fabs(out.pot.v[0] - lag(0.08, 0.10, 0.12)) < 1e-6;
        check(fin && both, "vibrating potential at s = " + f(s) + ": every voxel with a still value stays a number; where both ends are known, the quadratic through the three");
        const bool e = std::fabs(out.energy - lag(m.minus.energy, d.energy, m.plus.energy)) < 1e-12;
        bool dp = true;
        for (int c = 0; c < 3; c++) dp = dp && std::fabs(out.dip[c] - lag(m.minus.dip[c], d.dip[c], m.plus.dip[c])) < 1e-12;
        check(e && dp, "vibrating density at s = " + f(s) + ": the energy and the dipole follow the quadratic through the three (in double, 1e-12)");
    }
    // the app's own vibrating densities: at s = 0 every still potential value comes back exactly
    long lost = 0, n = 0;
    for (const char* id : {"H2O", "NH3", "CH4", "H2CO", "CO2", "HCN", "O3", "C2H2", "C2H4", "CH3OH", "C6H6", "HCl", "N2", "O2", "H2"}) {
        const dens::Data* q = dens::get(id);
        if (!q) continue;
        for (int k = 0; k < 40; k++) {
            const dens::VibDensityMode* vm = dens::vibDensity(id, k);
            if (!vm) continue;
            dens::blendVib(*q, *vm, 0.0, out, false);
            for (std::size_t i = 0; i < q->pot.v.size(); i++) { n++; if (std::isfinite(q->pot.v[i]) && !(out.pot.v[i] == q->pot.v[i])) lost++; }
        }
    }
    check(n > 0 && lost == 0, "the app's vibrating potentials at s = 0: every still value comes back (" + std::to_string(lost) + " lost of " + std::to_string(n) + ")");
}

// 0.106.2, WRITTEN BEFORE the code: trilinear sampling of a grid with a NaN corner (a potential value not computed) leaves that corner out and
// renormalises the other weights: sum w_c v_c / sum w_c over the known corners. NaN only when every corner is. 0.106.1 gave NaN for the whole cell.
static void testSampleNaN01062() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    dens::Grid g;
    g.ox = g.oy = g.oz = 0; g.h = 1; g.nx = g.ny = g.nz = 2;
    g.v = {0.10f, -0.20f, 0.30f, -0.40f, 0.50f, 0.60f, 0.70f, nan};
    const double x = 0.3, y = 0.6, z = 0.8;
    double s = 0, w = 0;
    for (int c = 0; c < 7; c++) {
        const int a = c & 1, b = (c >> 1) & 1, e = c >> 2;
        const double wc = (a ? x : 1 - x) * (b ? y : 1 - y) * (e ? z : 1 - z);
        s += wc * static_cast<double>(g.v[static_cast<std::size_t>(c)]); w += wc;
    }
    const double got = g.sample(x, y, z);
    dens::Grid all = g;
    for (float& v : all.v) v = nan;
    g.v[7] = 0.25f;
    double full = 0;
    for (int c = 0; c < 8; c++) {
        const int a = c & 1, b = (c >> 1) & 1, e = c >> 2;
        full += (a ? x : 1 - x) * (b ? y : 1 - y) * (e ? z : 1 - z) * static_cast<double>(g.v[static_cast<std::size_t>(c)]);
    }
    check(std::fabs(got - s / w) < 1e-12 && std::isnan(all.sample(x, y, z)) && g.sample(x, y, z) == full,
          "0.106.2 a grid cell with one NaN corner: the other seven renormalised (" + f(got) + " / " + f(s / w) + "); all NaN gives NaN; none NaN is the plain trilinear sum");
    const std::string cs = render::kSurfaceMakeCS;
    check(cs.find("if (isnan(v)) { gap = v; continue; }") != std::string::npos && cs.find("return wv > 0.0 ? s / wv : gap;") != std::string::npos,
          "0.106.2 the surface shader's samplePot leaves a NaN corner out as dens::Grid::sample");
}

// 0.129.0: the deformation density Delta rho = rho - rho_pro. Written before the code (deformationIntegral, deformationAt and sampleDeformDots did not exist).
// References: charge conservation (a neutral molecule's rho and its free atoms' rho_pro both hold the sum of Z electrons, so Delta rho integrates to 0);
// the textbook picture of a covalent bond (Coppens, X-ray Charge Densities and Chemical Bonding, 1997, ch. 5: Delta rho is positive in the bonds and the
// lone pairs). The lone pairs of water: tetrahedral directions, the bisector of H-O-H turned away from the H atoms and tilted out of the plane by 54.74 deg
// (half the tetrahedral angle 109.47 deg).
static void testDeformation0129() {
    for (const char* id : {"H2O", "N2", "C6H6"}) {
        const dens::Data* d = dens::get(id);
        check(d != nullptr, std::string(id) + ": density data for the deformation test");
        if (!d) continue;
        const double D = dens::deformationIntegral(*d), A = dens::deformationAbsIntegral(*d);
        std::printf("  %-5s integral of Delta rho %+.5f e, of |Delta rho| %.4f e\n", id, D, A);
        check(std::fabs(D) < 0.005, std::string(id) + ": the deformation density integrates to 0 within 0.005 e (" + f(D) + ")");
        check(std::fabs(D) < 0.005 * A, std::string(id) + ": that is under 0.5 % of the charge the bonding moved (" + f(A) + " e)");
        // every bond's midpoint (nuclei closer than 3.2 bohr: the bonds of these molecules, not H...H in water, 2.86 bohr, which is left out by its atoms)
        int bonds = 0;
        bool allPos = true;
        for (std::size_t a = 0; a < d->nuclei.size(); a++)
            for (std::size_t b = a + 1; b < d->nuclei.size(); b++) {
                const dens::Nucleus &p = d->nuclei[a], &q = d->nuclei[b];
                if (p.Z == 1 && q.Z == 1) continue;
                const double r = std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z));
                if (r > 3.2) continue;
                bonds++;
                const double v = dens::deformationAt(*d, (p.x + q.x) / 2, (p.y + q.y) / 2, (p.z + q.z) / 2);
                allPos = allPos && v > 0;
            }
        const int want = std::string(id) == "H2O" ? 2 : std::string(id) == "N2" ? 1 : 12;
        check(bonds == want, std::string(id) + ": " + std::to_string(want) + " bonds found (" + std::to_string(bonds) + ")");
        check(allPos, std::string(id) + ": Delta rho > 0 at every bond's midpoint (charge gathered in the bond)");
        // the dots: half or so positive (the two signs hold the same charge), positives first
        std::vector<float> dots; std::vector<double> cdf; long nPos = -1;
        dens::sampleDeformDots(*d, 20000, dens::kDotSeed, dots, cdf, nPos);
        check(dots.size() == 60000 && nPos > 8000 && nPos < 12000, std::string(id) + ": 20,000 deformation dots, about half of them positive (" + std::to_string(nPos) + ")");
        // a dot is put anywhere in its cell, so near a change of sign a few land on the other side: at least 90 % lie where Delta rho has their sign
        int agree = 0, seen = 0;
        for (long i = 0; i < 20000; i += 7, seen++) {
            const double v = dens::deformationAt(*d, dots[3 * std::size_t(i)] / dens::kA0Angstrom, dots[3 * std::size_t(i) + 1] / dens::kA0Angstrom, dots[3 * std::size_t(i) + 2] / dens::kA0Angstrom);
            if ((v > 0) == (i < nPos)) agree++;
        }
        check(agree >= 0.9 * seen, std::string(id) + ": the positive dots first, then the negative ones (" + std::to_string(agree) + " of " + std::to_string(seen) + " on their own side)");
    }
    if (const dens::Data* d = dens::get("H2O")) {   // the two lone pairs of oxygen, 0.8 bohr out
        const dens::Nucleus &O = d->nuclei[0], &H1 = d->nuclei[1], &H2 = d->nuclei[2];
        double b[3] = {O.x - (H1.x + H2.x) / 2, O.y - (H1.y + H2.y) / 2, O.z - (H1.z + H2.z) / 2};
        const double n = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
        for (double& c : b) c /= n;
        // the plane's normal (H1 - O) x (H2 - O)
        const double u[3] = {H1.x - O.x, H1.y - O.y, H1.z - O.z}, w[3] = {H2.x - O.x, H2.y - O.y, H2.z - O.z};
        double nz[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        const double nn = std::sqrt(nz[0] * nz[0] + nz[1] * nz[1] + nz[2] * nz[2]);
        for (double& c : nz) c /= nn;
        const double t = 54.74 * kPi / 180, r = 0.8;
        for (const double sg : {1.0, -1.0}) {
            const double x = O.x + r * (std::cos(t) * b[0] + sg * std::sin(t) * nz[0]), y = O.y + r * (std::cos(t) * b[1] + sg * std::sin(t) * nz[1]), z = O.z + r * (std::cos(t) * b[2] + sg * std::sin(t) * nz[2]);
            const double v = dens::deformationAt(*d, x, y, z);
            check(v > 0, "H2O: Delta rho > 0 at the " + std::string(sg > 0 ? "first" : "second") + " lone pair, 0.8 bohr from O (" + f(v) + " e/bohr^3)");
        }
    }
}

int main() {
    testDeformation0129();
    testSampleNaN01062();
    testVibDensity();
    testPlainWaste0571();
    testBlendVibNaN0981();
    // ---- 0. every molecule has data, made at the app's own shape ----
    std::map<std::string, const dens::Data*> D;
    for (const Ref& r : kRef) {
        const dens::Data* d = dens::get(r.id);
        check(d != nullptr, std::string(r.id) + ": embedded density data present and readable");
        if (!d) continue;
        D[r.id] = d;
        const int mi = findId(r.id);
        check(mi >= 0, std::string(r.id) + " is a viewer molecule");
        if (mi < 0) continue;
        const Molecule& m = get(mi);
        bool same = m.atoms.size() == d->nuclei.size();
        for (std::size_t i = 0; same && i < m.atoms.size(); i++)
            same = d->nuclei[i].Z == (m.atoms[i].el == H ? 1 : m.atoms[i].el == C ? 6 : m.atoms[i].el == N ? 7 : m.atoms[i].el == O ? 8 : 17);
        double worst = 0;                                  // 0.21: the viewer draws the molecule in exactly the frame the density was computed in (on every compiler)
        for (std::size_t i = 0; same && i < m.atoms.size(); i++) {
            const dens::Nucleus& u = d->nuclei[i];
            worst = std::max({worst, std::fabs(u.x * dens::kA0Angstrom - m.atoms[i].x), std::fabs(u.y * dens::kA0Angstrom - m.atoms[i].y), std::fabs(u.z * dens::kA0Angstrom - m.atoms[i].z)});
        }
        check(same && worst < 1e-8 && m.storedFrame, std::string(r.id) + ": the calculation's nuclei are the viewer's atoms (worst " + f(worst) + " A)");
        check(d->electrons == r.electrons, std::string(r.id) + ": " + std::to_string(r.electrons) + " electrons in the calculation (file says " + std::to_string(d->electrons) + ")");
    }

    // ---- 1. electron count from the stored grid, within 0.5 % ----
    std::printf("Electron count from the stored grid (and the dipole):\n");
    for (const Ref& r : kRef) {
        if (!D.count(r.id)) continue;
        const dens::Data& d = *D[r.id];
        const double n = dens::electronCount(d), e = (n - r.electrons) / r.electrons;
        std::printf("  %-6s N = %.4f (expected %d, %+.3f %%)\n", r.id, n, r.electrons, 100 * e);
        check(std::fabs(e) < 0.005, std::string(r.id) + ": stored grid integrates to " + f(n) + " electrons, expected " + std::to_string(r.electrons) + " within 0.5 %");
    }

    // ---- 2. dipoles: the calculation vs the measurement (0.25 D; zeros 0.02 D), and the stored grid vs the calculation (0.05 D) ----
    for (const Ref& r : kRef) {
        if (!D.count(r.id)) continue;
        const dens::Data& d = *D[r.id];
        const double mu = std::sqrt(d.dip[0] * d.dip[0] + d.dip[1] * d.dip[1] + d.dip[2] * d.dip[2]) * dens::kAuDebye;
        double g[3];
        dens::dipoleFromGrid(d, g);
        const double dg = std::sqrt((g[0] - d.dip[0]) * (g[0] - d.dip[0]) + (g[1] - d.dip[1]) * (g[1] - d.dip[1]) + (g[2] - d.dip[2]) * (g[2] - d.dip[2])) * dens::kAuDebye;
        const double tol = r.dipoleD == 0 ? 0.02 : 0.25;
        std::printf("  %-6s dipole computed %.4f D (%.4f, %.4f, %.4f), measured %.3f D (%s), difference %+.4f D; from the stored grid %.4f D off\n", r.id, mu,
                    d.dip[0] * dens::kAuDebye, d.dip[1] * dens::kAuDebye, d.dip[2] * dens::kAuDebye, r.dipoleD, r.src, mu - r.dipoleD, dg);
        check(std::fabs(mu - r.dipoleD) <= tol, std::string(r.id) + ": computed dipole " + f(mu) + " D vs measured " + f(r.dipoleD) + " D within " + f(tol) + " D");
        check(dg <= 0.05, std::string(r.id) + ": dipole from the stored grid within 0.05 D of the calculation's (" + f(dg) + " D)");
    }

    // ---- 3. symmetry of the stored density ----
    if (D.count("H2O")) {                                  // planar, the H atoms at +-x, the molecule in the xy plane: mirror planes x = 0 and z = 0
        latticeSymmetry(*D["H2O"], "mirror x", [](double& x, double&, double&) { x = -x; });
        latticeSymmetry(*D["H2O"], "mirror z", [](double&, double&, double& z) { z = -z; });
    }
    for (const char* id : {"CO2", "N2"})
        if (D.count(id)) {                                 // linear along x: inversion, and the axis (a quarter turn about x maps the grid onto itself)
            latticeSymmetry(*D[id], "inversion", [](double& x, double& y, double& z) { x = -x; y = -y; z = -z; });
            latticeSymmetry(*D[id], "quarter turn about the axis", [](double&, double& y, double& z) { const double t = y; y = -z; z = t; });
        }
    if (D.count("CH4")) {                                  // the H atoms at (+-a, +-a, +-a) with an even number of minus signs: S4 about z and C3 about (1, 1, 1)
        latticeSymmetry(*D["CH4"], "S4 about z", [](double& x, double& y, double& z) { const double t = x; x = y; y = -t; z = -z; });
        latticeSymmetry(*D["CH4"], "C3 about (1,1,1)", [](double& x, double& y, double& z) { const double t = x; x = y; y = z; z = t; });
    }
    if (D.count("C6H6")) {                                 // a regular hexagon in the xy plane: z -> -z and a half turn about z on the grid; a sixth of a turn about z (not a grid map: compared by interpolating ln rho)
        const dens::Data& d = *D["C6H6"];
        latticeSymmetry(d, "mirror z", [](double&, double&, double& z) { z = -z; });
        latticeSymmetry(d, "half turn about z", [](double& x, double& y, double&) { x = -x; y = -y; });
        double worst = 0;
        long n = 0;
        for (double r = 0.3; r < 9; r += 0.37)
            for (double phi = 0; phi < 2 * kPi; phi += 0.0731)
                for (double z : {0.0, 0.6, 1.3, 2.2}) {
                    const double x = r * std::cos(phi), y = r * std::sin(phi);
                    const double a = logSample(d.rho, x, y, z);
                    if (a < std::log(1e-3)) continue;
                    bool nearNucleus = false;                          // within 1 bohr of a nucleus ln rho bends too sharply (the cusp, the core shell) for any interpolation between 0.25 bohr points
                    for (const dens::Nucleus& u : d.nuclei) nearNucleus = nearNucleus || std::hypot(x - u.x, y - u.y, z - u.z) < 1.0;   // (there the grid maps above check it)
                    if (nearNucleus) continue;
                    const double c = std::cos(kPi / 3), s = std::sin(kPi / 3);
                    const double b = logSample(d.rho, c * x - s * y, s * x + c * y, z);
                    worst = std::max(worst, std::fabs(std::exp(b - a) - 1));
                    n++;
                }
        std::printf("  symmetry C6H6 sixth of a turn: %ld points above 1e-3 (1 bohr or more from a nucleus, tricubic on ln rho), worst difference %s %%\n", n, f(100 * worst).c_str());
        check(n > 1000 && worst < 0.01, "C6H6 six-fold: density equal within 1 % (worst " + f(100 * worst) + " %, " + std::to_string(n) + " points)");
    }

    // ---- 4. the Monte Carlo dots ----
    if (D.count("H2O")) {
        const dens::Data& d = *D["H2O"];
        std::vector<float> a, b, c;
        std::vector<double> work;
        dens::sampleDots(d, 60000, dens::kDotSeed, a, work);
        dens::sampleDots(d, 60000, dens::kDotSeed, b, work);
        dens::sampleDots(d, 60000, dens::kDotSeed + 1, c, work);
        check(a.size() == 180000 && a == b, "dots: the same seed gives the same 60,000 dots");
        check(a != c, "dots: another seed gives other dots");
        // chi-square: dots per block of 4 x 4 x 4 grid cells against the stored density's weights: a grid point's cell carries rho (1 - sum w) h^3, a fine-cube cell rho w hf^3
        // (its volume shared between the blocks it overlaps). The weights are worked out here with this file's own loops.
        const dens::Grid& g = d.rho;
        const int B = 4, bx = (g.nx + B - 1) / B, by = (g.ny + B - 1) / B, bz = (g.nz + B - 1) / B;
        std::vector<double> expect(static_cast<std::size_t>(bx) * by * bz, 0.0), seen(expect.size(), 0.0);
        double tot = 0;
        for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) {
            double w = 1;
            for (const dens::Fine& c : d.fine) {
                const dens::Nucleus& u = d.nuclei[static_cast<std::size_t>(c.atom)];
                const double r = std::hypot(g.x(i) - u.x, g.y(j) - u.y, g.z(k) - u.z);
                if (r < d.r0) w -= dens::cubeWeight(r, d.r1, d.r0);
            }
            const double e = g.at(i, j, k) * std::max(0.0, w) * g.h * g.h * g.h;
            expect[(static_cast<std::size_t>(k / B) * by + j / B) * bx + i / B] += e;
            tot += e;
        }
        const auto blockOf = [&](double v, double o) { return static_cast<int>(std::floor(((v - o) / g.h + 0.5) / B)); };   // blocks end half a step past their last grid point
        for (const dens::Fine& c : d.fine) {
            const dens::Nucleus& u = d.nuclei[static_cast<std::size_t>(c.atom)];
            for (int k = -c.m; k <= c.m; k++) for (int j = -c.m; j <= c.m; j++) for (int i = -c.m; i <= c.m; i++) {
                const double r = c.h * std::sqrt(double(i * i + j * j + k * k));
                if (r >= d.r0) continue;
                const int w = 2 * c.m + 1;
                const double e = c.v[(static_cast<std::size_t>(k + c.m) * w + (j + c.m)) * w + (i + c.m)] * dens::cubeWeight(r, d.r1, d.r0) * c.h * c.h * c.h;
                tot += e;
                const double ctr[3] = {u.x + c.h * i, u.y + c.h * j, u.z + c.h * k}, org[3] = {g.ox, g.oy, g.oz};
                int lo[3]; double fr[3];                      // per axis: the lower block and the share of the cell in it
                for (int a = 0; a < 3; a++) {
                    lo[a] = blockOf(ctr[a] - c.h / 2, org[a]);
                    const int hi = blockOf(ctr[a] + c.h / 2, org[a]);
                    const double edge = org[a] + (B * hi - 0.5) * g.h;
                    fr[a] = hi == lo[a] ? 1.0 : (edge - (ctr[a] - c.h / 2)) / c.h;
                }
                for (int q = 0; q < 8; q++) {
                    double f2 = 1;
                    int b3[3];
                    for (int a = 0; a < 3; a++) { const int up = (q >> a) & 1; b3[a] = lo[a] + up; f2 *= up ? 1 - fr[a] : fr[a]; }
                    if (f2 <= 0) continue;
                    expect[(static_cast<std::size_t>(b3[2]) * by + b3[1]) * bx + b3[0]] += e * f2;
                }
            }
        }
        long outside = 0;
        for (std::size_t t = 0; t < a.size(); t += 3) {
            const double x = a[t] / dens::kA0Angstrom, y = a[t + 1] / dens::kA0Angstrom, z = a[t + 2] / dens::kA0Angstrom;
            const int i = blockOf(x, g.ox), j = blockOf(y, g.oy), k = blockOf(z, g.oz);
            if (i < 0 || j < 0 || k < 0 || i >= bx || j >= by || k >= bz) { outside++; continue; }
            seen[(static_cast<std::size_t>(k) * by + j) * bx + i]++;
        }
        double chi2 = 0, restE = 0, restS = 0;
        int bins = 0;
        for (std::size_t q = 0; q < expect.size(); q++) {
            const double e = expect[q] / tot * 60000;
            if (e < 5) { restE += e; restS += seen[q]; continue; }   // the thin blocks pooled into one bin
            chi2 += (seen[q] - e) * (seen[q] - e) / e;
            bins++;
        }
        if (restE >= 5) { chi2 += (restS - restE) * (restS - restE) / restE; bins++; }
        const double dof = bins - 1, z = (chi2 - dof) / std::sqrt(2 * dof);
        std::printf("  dots chi-square: %.1f for %.0f degrees of freedom (z = %.2f), %ld outside the grid\n", chi2, dof, z, outside);
        check(outside == 0, "dots: all inside the grid");
        check(dof > 50 && std::fabs(z) < 3.5, "dots: chi-square of the counts per block against the grid density passes (z = " + f(z) + ", |z| < 3.5)");
    }

    // ---- 5. the surface: a sphere of known volume, and every molecule's surface closed ----
    {
        const int n = 61;
        const double h = 0.1, o = -3;
        std::vector<float> fld(static_cast<std::size_t>(n) * n * n);
        for (int k = 0; k < n; k++) for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
            const double x = o + h * i, y = o + h * j, z = o + h * k;
            fld[(static_cast<std::size_t>(k) * n + j) * n + i] = static_cast<float>(std::exp(-std::sqrt(x * x + y * y + z * z)));   // a density-like field; the surface exp(-r) = exp(-2) is the sphere r = 2
        }
        dens::Mesh m;
        dens::marchTets(fld.data(), n, n, n, o, o, o, h, std::exp(-2.0), m);
        const double v = dens::enclosedVolume(m), want = 4.0 / 3 * kPi * 8;
        std::string why;
        const bool closed = dens::isClosed(m, &why);
        std::printf("  sphere r = 2: %d triangles, volume %.4f (exact %.4f, %+.3f %%), closed %d %s\n", m.triangles(), v, want, 100 * (v / want - 1), closed, why.c_str());
        check(closed, "marching: the sphere is a closed surface " + why);
        check(std::fabs(v / want - 1) < 0.01, "marching: the sphere's volume within 1 % (" + f(v) + " vs " + f(want) + ")");
        check(m.n.size() == m.p.size(), "marching: one normal per vertex");
        bool outward = true;                               // the normals point out of the sphere
        for (std::size_t q = 0; q < m.p.size(); q += 3) outward = outward && m.p[q] * m.n[q] + m.p[q + 1] * m.n[q + 1] + m.p[q + 2] * m.n[q + 2] > 0;
        check(outward, "marching: the normals point outward");
    }
    for (const Ref& r : kRef) {
        if (!D.count(r.id)) continue;
        for (double iso : {0.001, 0.0016, 0.002, 0.01}) {
            dens::Mesh m;
            dens::densitySurface(*D[r.id], iso, 2, m);
            std::string why;
            const bool closed = dens::isClosed(m, &why);
            if (iso == 0.002) std::printf("  %-6s surface 0.002: %d triangles, volume %.2f A^3, potential range +-%.4f au\n", r.id, m.triangles(), dens::enclosedVolume(m), dens::potentialRange(m));
            check(closed, std::string(r.id) + ": the " + f(iso) + " surface is closed " + why);
            check(m.triangles() < 30000, std::string(r.id) + ": the " + f(iso) + " surface has fewer than 30,000 triangles (" + std::to_string(m.triangles()) + ")");
            bool finite = true;
            for (float v : m.value) finite = finite && std::isfinite(v);
            check(finite, std::string(r.id) + ": the potential is known at every vertex of the " + f(iso) + " surface");
        }
    }

    // ---- 6 (numbers behind the pictures): the potential on the 0.002 surface. Water: negative on the O side, positive on the H side; CO2: negative at both O ----
    if (D.count("H2O")) {
        const dens::Data& d = *D["H2O"];
        dens::Mesh m;
        dens::densitySurface(d, 0.002, 2, m);
        const dens::Nucleus& o = d.nuclei[0];
        double nearO = 0, nearH = 0;
        for (std::size_t q = 0; q < m.value.size(); q++) {
            const double x = m.p[3 * q] / dens::kA0Angstrom, y = m.p[3 * q + 1] / dens::kA0Angstrom, z = m.p[3 * q + 2] / dens::kA0Angstrom;
            double dO = std::hypot(x - o.x, y - o.y, z - o.z), dH = 1e9;
            for (std::size_t a = 1; a < d.nuclei.size(); a++) dH = std::min(dH, std::hypot(x - d.nuclei[a].x, y - d.nuclei[a].y, z - d.nuclei[a].z));
            if (y < o.y - 1.0) nearO = std::min(nearO, double(m.value[q]));    // beyond the O, away from the H atoms (the H atoms are at +y)
            if (dH < dO - 1.5) nearH = std::max(nearH, double(m.value[q]));
        }
        std::printf("  water 0.002 surface: most negative on the O side %.4f au, most positive on the H side %.4f au\n", nearO, nearH);
        check(nearO < -0.02 && nearH > 0.02, "water: negative potential on the O side, positive on the H side");
    }
    if (D.count("CO2")) {
        const dens::Data& d = *D["CO2"];
        dens::Mesh m;
        dens::densitySurface(d, 0.002, 2, m);
        double minus = 0, plus = 0;
        for (std::size_t q = 0; q < m.value.size(); q++) {
            const double x = m.p[3 * q] / dens::kA0Angstrom;
            if (x < -3) minus = std::min(minus, double(m.value[q]));           // the O atoms are at x = -+2.196 bohr: the caps beyond them
            if (x > 3) plus = std::min(plus, double(m.value[q]));
        }
        std::printf("  CO2 0.002 surface: most negative beyond each O: %.4f and %.4f au\n", minus, plus);
        check(minus < -0.01 && plus < -0.01, "CO2: negative potential at both oxygen ends");
    }

    // ---- damaged files are refused, never a crash ----
    {
        std::size_t n = 0;
        const unsigned char* p = dens::embedded("H2O", n);
        check(p && n > 1000, "H2O: the embedded file is there");
        if (p) {
            std::vector<unsigned char> bad(p, p + n);
            dens::Data d;
            std::string err;
            check(dens::parse(bad.data(), bad.size(), d, err), "H2O: the embedded file parses (" + err + ")");
            check(!dens::parse(bad.data(), bad.size() - 1, d, err), "a file cut short is refused");
            bad[0] = 'X';
            check(!dens::parse(bad.data(), bad.size(), d, err), "a file with a wrong magic is refused");
            std::vector<unsigned char> b2(p, p + n);
            const std::int32_t na = 1000;
            std::memcpy(b2.data() + 8, &na, 4);
            check(!dens::parse(b2.data(), b2.size(), d, err), "a file with a silly atom count is refused");
            dens::Rng rng(7);
            for (int t = 0; t < 300; t++) {                     // random damage: never a crash
                std::vector<unsigned char> b3(p, p + n);
                for (int q = 0; q < 8; q++) b3[rng.next() % std::min<std::size_t>(n, 400)] = static_cast<unsigned char>(rng.next());
                dens::parse(b3.data(), static_cast<std::size_t>(rng.next() % (n + 1)), d, err);
            }
            check(true, "300 damaged files: no crash");
        }
        check(dens::get("XYZ") == nullptr, "an unknown molecule has no data");
    }

    // ---- 0.122.0: Lagrangian promolecule blendVib and trilinear rejection sampleDots ----
    {
        const dens::Data* d = dens::get("H2O");
        const dens::VibDensityMode* m = dens::vibDensity("H2O", 0);
        if (d && m) {
            dens::Data b;
            dens::blendVib(*d, *m, 0.5, b);
            // H atom 1 moves noticeably in H2O mode 0 (bend): check single cusp at R_H(0.5), no double-peaked ghost cusp at R_H(0) and R_H(1)
            const dens::Nucleus& n0 = d->nuclei[1];
            const dens::Nucleus& n1 = m->plus.nuclei[1];
            const dens::Nucleus& nm = b.nuclei[1];
            const double rhoMid = b.rho.sample(nm.x, nm.y, nm.z);
            const double rho0 = b.rho.sample(n0.x, n0.y, n0.z);
            const double rho1 = b.rho.sample(n1.x, n1.y, n1.z);
            check(rhoMid > rho0 && rhoMid > rho1,
                  "0.122.0 blendVib s=0.5: single sharp H cusp at displaced R_H(0.5) (mid=" + f(rhoMid) + " > r0=" + f(rho0) + ", r1=" + f(rho1) + ")");
            const double ne = dens::electronCount(b);
            check(std::fabs(ne - 10.0) < 0.02, "0.122.0 blendVib s=0.5: electron count conserved within 0.2 % (" + f(ne) + ")");
            // endpoints s = -1, 0, +1 stay exact
            dens::Data b0, bp, bm;
            dens::blendVib(*d, *m, 0.0, b0);
            dens::blendVib(*d, *m, 1.0, bp);
            dens::blendVib(*d, *m, -1.0, bm);
            check(b0.rho.v == d->rho.v && bp.rho.v == m->plus.rho && bm.rho.v == m->minus.rho,
                  "0.122.0 blendVib: exact agreement at s = -1, 0, +1");
        }
        // trilinear rejection sampling inside a steep-gradient voxel shifts mean sampled position toward higher-density corner
        dens::Data syn;
        syn.id = "syn"; syn.electrons = 1; syn.r1 = 0.1; syn.r0 = 0.2;
        syn.rho.ox = 0; syn.rho.oy = 0; syn.rho.oz = 0; syn.rho.h = 1.0;
        syn.rho.nx = 3; syn.rho.ny = 3; syn.rho.nz = 3;
        syn.rho.v.assign(27, 0.0f);
        for (int k = 0; k < 3; k++)
            for (int j = 0; j < 3; j++) {
                syn.rho.v[(k * 3 + j) * 3 + 0] = 0.01f;
                syn.rho.v[(k * 3 + j) * 3 + 1] = 1.0f;
                syn.rho.v[(k * 3 + j) * 3 + 2] = 10.0f;
            }
        std::vector<float> dots;
        std::vector<double> work;
        dens::sampleDots(syn, 40000, 12345, dots, work);
        double sumX = 0; int cnt = 0;
        for (std::size_t t = 0; t + 2 < dots.size(); t += 3) {
            const double xB = dots[t] / dens::kA0Angstrom;
            const double yB = dots[t + 1] / dens::kA0Angstrom;
            const double zB = dots[t + 2] / dens::kA0Angstrom;
            if (xB >= 0.5 && xB <= 1.5 && yB >= 0.5 && yB <= 1.5 && zB >= 0.5 && zB <= 1.5) {
                sumX += xB;
                cnt++;
            }
        }
        const double meanX = cnt > 0 ? sumX / cnt : 0.0;
        check(cnt > 200 && meanX > 1.08,
              "0.122.0 sampleDots: steep +x gradient shifts voxel mean x toward +x face (meanX=" + f(meanX) + ", n=" + std::to_string(cnt) + ")");
    }

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
