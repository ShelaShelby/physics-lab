#!/usr/bin/env python3
"""0.115.0: the colour of a star from measured stellar spectra: A. J. Pickles, "A Stellar Spectral Flux Library: 1150-25000 A", PASP 110, 863 (1998).

  python3 native/tools/star_colour.py <checkout of ShelaShelby/physics-lab-sources> spectra > native/src/orbit/star_spectra.inc
  python3 native/tools/star_colour.py <checkout of ShelaShelby/physics-lab-sources> colours > native/src/orbit/star_colours.inc
  python3 native/tools/star_colour.py <checkout of ShelaShelby/physics-lab-sources> report

Inputs (all saved in the sources repo; each file's sha256 is checked against native/data/SOURCES.md before it is read):
  - data/stars/pickles1998/pickles_uk_<n>.fits: the 36 solar-metallicity dwarf (V) spectra of Pickles' UVKLIB, O5V to M6V, as STScI's CDBS serves them
    (wavelength in angstrom, 1150 to 25000 every 5; F_lambda in erg/s/cm2/A, normalised by STScI to V = 0 vegamag). Files 17, 19, 21, 22, 24, 25, 28,
    29 and 32 are the metal-weak and metal-rich F-K dwarfs: not used (the sky's stars have no metallicity).
  - data/stars/EEM_dwarf_UBVIJHK_colors_Teff_2026-11-28.txt: E. Mamajek's dwarf sequence, version 2022.04.16 (Pecaut & Mamajek 2013, ApJS 208, 9): the
    B-V and Teff of each template's spectral type (B5-7V takes B6V, the middle type).
  - data/stars/svo_generic_bessell_{B,V}_2026-11-28.dat: Bessell (1990) B and V, with the SVO's Vega zero points 6.13268e-9 and 3.62708e-9 erg/cm2/s/A:
    synthetic B - V = -2.5 log10(<F>_B / <F>_V) + 2.5 log10(ZP_B / ZP_V), <F> = int F S dlambda / int S dlambda (the energy-counter mean, the passband
    linear between its 10 nm points, 20 sub-steps; the spectrum linear between its 5 A points): the same rule as tools/bv_blackbody.py.
The CIE 1931 2-degree observer: native/data/stars/colour-science_v0.4.7_cmfs.py (CVRL's 1 nm table, 360-830 nm), as before.

The rule (src/orbit/star_spectra.h states it for the app):
  1. Each template's synthetic B - V. The templates are sorted by it (it is not in spectral-type order at O9V/B0V and K7V/M0V).
  2. A star of B - V x between two neighbours i and j: S = (1 - w) F_i / <F_i>_V + w F_j / <F_j>_V, with w chosen so that S's synthetic B - V is exactly x
     (closed form, the means are linear in w). Bluer than the bluest template or redder than the reddest: that template alone.
  3. Its colour: XYZ = the sum over the spectrum's own 5 A points from 360 to 830 nm of S x xbar, ybar, zbar (linear between the observer's 1 nm rows). XYZ -> linear sRGB (IEC 61966-2-1, D65); outside the gamut it moves
     towards D65 white at fixed luminance (as 0.102.0); linear values scaled to unit CIE luminance Y = 1; bytes: largest channel 1, sRGB-encoded.
Python 3, standard library only."""
import hashlib, math, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
NATIVE = os.path.normpath(os.path.join(HERE, ".."))

# (Pickles file number, spectral type in the file's COMMENT1 card, Mamajek's type for its B-V and Teff)
TEMPLATES = [(1, "O5V", "O5V"), (2, "O9V", "O9V"), (3, "B0V", "B0V"), (4, "B1V", "B1V"), (5, "B3V", "B3V"), (6, "B57V", "B6V"), (7, "B8V", "B8V"),
             (8, "B9V", "B9V"), (9, "A0V", "A0V"), (10, "A2V", "A2V"), (11, "A3V", "A3V"), (12, "A5V", "A5V"), (13, "A7V", "A7V"), (14, "F0V", "F0V"),
             (15, "F2V", "F2V"), (16, "F5V", "F5V"), (18, "F6V", "F6V"), (20, "F8V", "F8V"), (23, "G0V", "G0V"), (26, "G2V", "G2V"), (27, "G5V", "G5V"),
             (30, "G8V", "G8V"), (31, "K0V", "K0V"), (33, "K2V", "K2V"), (34, "K3V", "K3V"), (35, "K4V", "K4V"), (36, "K5V", "K5V"), (37, "K7V", "K7V"),
             (38, "M0V", "M0V"), (39, "M1V", "M1V"), (40, "M2V", "M2V"), (41, "M2.5V", "M2.5V"), (42, "M3V", "M3V"), (43, "M4V", "M4V"), (44, "M5V", "M5V"),
             (45, "M6V", "M6V")]
L0, STEP, N = 1150.0, 5.0, 4771          # angstrom
ZPB, ZPV = 6.13268e-9, 3.62708e-9         # SVO, Generic/Bessell.B and .V, Vega


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def manifest():
    out = {}
    for line in open(os.path.join(NATIVE, "data", "SOURCES.md"), encoding="utf-8"):
        if line.startswith("| data/"):
            c = [x.strip() for x in line.strip().strip("|").split("|")]
            out[c[0]] = c[4]
    return out


def checked(src, rel, man):
    p = os.path.join(src, rel)
    if man.get(rel) != sha256(p):
        sys.exit("star_colour.py: %s: sha256 is not the one in native/data/SOURCES.md" % rel)
    return p


def read_fits(path):
    """the primary header's cards and the BINTABLE's two big-endian float32 columns (WAVELENGTH, FLUX), as received"""
    b = open(path, "rb").read()
    cards, pos, hdus = [], 0, []
    while pos < len(b):
        hdr = []
        while True:
            block = b[pos:pos + 2880].decode("ascii")
            pos += 2880
            hdr += [block[k:k + 80] for k in range(0, 2880, 80)]
            if any(c.startswith("END     ") or c.rstrip() == "END" for c in block_cards(block)):
                break
        kv = {}
        for c in hdr:
            if c[8:10] == "= ":
                v = c[10:].split("/")[0].strip() if "'" not in c[10:] else c[10:].split("'")[1].strip()
                kv[c[:8].strip()] = v
        hdus.append((hdr, kv, pos))
        if kv.get("XTENSION") == "BINTABLE":
            n, w = int(kv["NAXIS2"]), int(kv["NAXIS1"])
            assert w == 8 and kv["TFORM1"] == "1E" and kv["TFORM2"] == "1E" and kv["TTYPE1"] == "WAVELENGTH" and kv["TTYPE2"] == "FLUX"
            raw = b[pos:pos + n * w]
            vals = struct.unpack(">%df" % (2 * n), raw)
            bits = struct.unpack(">%dI" % (2 * n), raw)
            return hdus[0][1], vals[0::2], vals[1::2], bits[1::2]
        if kv.get("NAXIS") == "0" or kv.get("NAXIS") is None:
            continue
    raise ValueError("no BINTABLE in " + path)


def block_cards(block):
    return [block[k:k + 80] for k in range(0, 2880, 80)]


def passband(path):
    pts = []
    for line in open(path, encoding="utf-8"):
        f = line.split()
        if len(f) == 2:
            pts.append((float(f[0]), float(f[1])))     # angstrom, response
    return pts


def at(flux, lam):
    """F at lam (angstrom): linear between the 5 A points (inside the measured range only)"""
    u = (lam - L0) / STEP
    i = min(int(u), N - 2)
    t = u - i
    return flux[i] + t * (flux[i + 1] - flux[i])


def band_mean(flux, band, n=20):
    num = den = 0.0
    for (l0, s0), (l1, s1) in zip(band, band[1:]):
        for i in range(n):
            l = l0 + (l1 - l0) * (i + 0.5) / n
            s = s0 + (s1 - s0) * (i + 0.5) / n
            num += at(flux, l) * s
            den += s
    return num / den


def cmf():
    t = open(os.path.join(NATIVE, "data", "stars", "colour-science_v0.4.7_cmfs.py"), encoding="utf-8").read()
    a = t.index('"CIE 1931 2 Degree Standard Observer": {', t.index("DATA_CMFS_STANDARD_OBSERVER"))
    b = t.index("}", a)
    rows = {int(m.group(1)): tuple(float(m.group(k)) for k in (2, 3, 4)) for m in re.finditer(r"(\d+): \(([-0-9.e+]+), ([-0-9.e+]+), ([-0-9.e+]+)\)", t[a:b])}
    assert len(rows) == 471 and min(rows) == 360 and max(rows) == 830
    assert rows[600][0] == 1.0622 and rows[555][1] == 1.0 and rows[450][2] == 1.77211
    return rows


M = ((3.2406, -1.5372, -0.4986), (-0.9689, 1.8758, 0.0415), (0.0557, -0.2040, 1.0570))   # IEC 61966-2-1, XYZ (D65) -> linear sRGB


def enc(l):
    return 12.92 * l if l <= 0.0031308 else 1.055 * l ** (1 / 2.4) - 0.055


def rgb_of_xyz(X, Y, Z):
    lin = [r[0] * X + r[1] * Y + r[2] * Z for r in M]
    y = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]
    mn = min(lin)
    if mn < 0.0 and y > 0.0:   # 0.102.0: towards D65 white at fixed luminance
        t = y / (y - mn)
        lin = [y + t * (v - y) for v in lin]
        y = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]
    unit = [v / y for v in lin]
    m = max(lin)
    return [int(round(enc(v / m) * 255)) for v in lin], unit


def load(src):
    man = manifest()
    d = "data/stars/"
    B = passband(checked(src, d + "svo_generic_bessell_B_2026-11-28.dat", man))
    V = passband(checked(src, d + "svo_generic_bessell_V_2026-11-28.dat", man))
    eem = {}
    for line in open(checked(src, d + "EEM_dwarf_UBVIJHK_colors_Teff_2026-11-28.txt", man), encoding="utf-8"):
        f = line.split()
        if len(f) > 9 and re.match(r"^[OBAFGKM]\d", f[0]) and f[0] not in eem:
            try:
                eem[f[0]] = (float(f[1]), float(f[8]))
            except ValueError:
                pass
    out = []
    for num, spt, mspt in TEMPLATES:
        rel = d + "pickles1998/pickles_uk_%d.fits" % num
        p = checked(src, rel, man)
        hdr, lam, flux, bits = read_fits(p)
        assert hdr["COMMENT1"] == "spectral type: " + spt and hdr["COMMENT2"] == "metallicity: solar", (num, hdr)
        assert len(lam) == N and all(lam[k] == L0 + STEP * k for k in range(N)), num
        b, v = band_mean(flux, B), band_mean(flux, V)
        bv = -2.5 * math.log10(b / v) + 2.5 * math.log10(ZPB / ZPV)
        teff, mbv = eem[mspt]
        out.append(dict(num=num, spt=spt, mspt=mspt, teff=teff, mbv=mbv, flux=flux, bits=bits, b=b, v=v, bv=bv, sha=man[rel], neg=sum(1 for x in flux if x < 0)))
    out.sort(key=lambda t: t["bv"])
    return out


def mix(T, x):
    """[(weight on F / <F>_V, template)]: the synthetic B - V of the mix is exactly x (inside the templates' range)"""
    if x <= T[0]["bv"]:
        return [(1.0, T[0])]
    if x >= T[-1]["bv"]:
        return [(1.0, T[-1])]
    j = next(k for k in range(1, len(T)) if T[k]["bv"] >= x)
    i = j - 1
    bi, bj = T[i]["b"] / T[i]["v"], T[j]["b"] / T[j]["v"]
    target = 10 ** (-0.4 * (x - 2.5 * math.log10(ZPB / ZPV)))
    w = (target - bi) / (bj - bi)
    return [(1 - w, T[i]), (w, T[j])]


def cmf_at(C, nm):
    """xbar, ybar, zbar at nm: linear between the 1 nm rows, 0 outside 360-830 nm"""
    if nm < 360 or nm > 830:
        return 0.0, 0.0, 0.0
    i = min(int(nm), 829)
    t = nm - i
    a, b = C[i], C[i + 1]
    return tuple(a[k] + t * (b[k] - a[k]) for k in range(3))


def xyz(T, x, C):
    """the sum over the spectrum's own 5 A points (3600 to 8300 A) of S x the observer at that wavelength, times 0.5 nm"""
    X = Y = Z = 0.0
    m = mix(T, x)
    for k in range(720, 1661):
        lam = 5.0 * k
        s = sum(w * t["flux"][int(round((lam - L0) / STEP))] / t["v"] for w, t in m)
        a, b, c = cmf_at(C, lam / 10.0)
        X += s * a; Y += s * b; Z += s * c
    return 0.5 * X, 0.5 * Y, 0.5 * Z


def main():
    if len(sys.argv) < 3 or sys.argv[2] not in ("spectra", "colours", "report"):
        print(__doc__)
        return 1
    T = load(sys.argv[1])
    what = sys.argv[2]
    if what == "report":
        print("file SpT    synthetic B-V  Mamajek B-V  diff    Teff(Mamajek)  negative points")
        for t in T:
            print("%3d  %-6s %+.3f         %+.3f       %+.3f   %6.0f         %d" % (t["num"], t["spt"], t["bv"], t["mbv"], t["bv"] - t["mbv"], t["teff"], t["neg"]))
        d = [t["bv"] - t["mbv"] for t in T]
        print("rms difference %.3f, mean %.3f" % (math.sqrt(sum(x * x for x in d) / len(d)), sum(d) / len(d)))
        return 0
    if what == "spectra":
        print("// Made by tools/star_colour.py spectra (0.115.0). Do not edit by hand. The 36 solar-metallicity dwarf spectra of A. J. Pickles, PASP 110, 863 (1998),")
        print("// UVKLIB, as STScI's CDBS serves them (https://archive.stsci.edu/hlsps/reference-atlases/cdbs/grid/pickles/dat_uvk/, saved 2026-12-13 in the sources")
        print("// repo, data/stars/pickles1998; native/data/SOURCES.md). F_lambda in erg/s/cm2/A at 1150 + 5 k angstrom (k = 0..4770), each value the file's own")
        print("// 32-bit float, written as its bits. Sorted by the synthetic B-V (Bessell 1990 B and V, the SVO's Vega zero points; tools/star_colour.py).")
        print("// {Pickles SpT, file number, Mamajek type for Teff, Teff K (Mamajek 2022.04.16), <F>_B, <F>_V (erg/s/cm2/A), synthetic B-V, Mamajek B-V, sha256}")
        print("static constexpr int kPkCount = %d, kPkN = %d;" % (len(T), N))
        print("static constexpr double kPkL0 = %.1f, kPkStep = %.1f;" % (L0, STEP))
        print("static const PicklesTemplate kPkTemplates[kPkCount] = {")
        for t in T:
            print('    {"%s", %d, "%s", %.0f, %.9e, %.9e, %.6f, %.3f, "%s"},' % (t["spt"], t["num"], t["mspt"], t["teff"], t["b"], t["v"], t["bv"], t["mbv"], t["sha"]))
        print("};")
        print("static const std::uint32_t kPkFluxBits[kPkCount][kPkN] = {")
        for t in T:
            print("    {  // %s (pickles_uk_%d.fits)" % (t["spt"], t["num"]))
            for k in range(0, N, 12):
                print("        " + ",".join("0x%08x" % x for x in t["bits"][k:k + 12]) + ",")
            print("    },")
        print("};")
        return 0
    C = cmf()
    lo, hi, step = -0.40, 2.00, 0.01
    n = int(round((hi - lo) / step)) + 1
    print("// Made by tools/star_colour.py colours (0.115.0): the colour of the Pickles (1998) dwarf spectrum mixed to each B-V (src/orbit/star_spectra.h), under")
    print("// the CIE 1931 2-degree observer. Until 0.114.0: a black body at the Ballesteros (2012) eq. (14) temperature, too cool for B and O stars.")
    print("// {B-V, sRGB R, G, B (max channel 1), linear lr, lg, lb (unit CIE luminance Y = 1)}; B-V from %.2f to %.2f in steps of %.2f." % (lo, hi, step))
    print("static constexpr double kStarBvLo = %.2f, kStarBvStep = %.2f;" % (lo, step))
    print("static constexpr int kStarBvCount = %d;" % n)
    print("struct StarColourRow { double bv; unsigned char r, g, b; float lr, lg, lb; };")
    print("static const StarColourRow kStarColours[kStarBvCount] = {")
    for i in range(n):
        bv = lo + i * step
        c, u = rgb_of_xyz(*xyz(T, bv, C))
        print("    {%.2f, %d, %d, %d, %.6ff, %.6ff, %.6ff}," % (bv, c[0], c[1], c[2], u[0], u[1], u[2]))
    print("};")
    return 0


if __name__ == "__main__":
    sys.exit(main())
