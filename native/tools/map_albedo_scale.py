# 0.77.0: one brightness factor per map, so the app's shaded ball, seen fully lit, has the body's measured geometric albedo (V band).
# Usage: python3 native/tools/map_albedo_scale.py [native/assets/maps]   (needs numpy and Pillow; its output is saved as tools/map_albedo_scale.txt)
#
# The app's light (render/shading.h): a pixel's linear value is rho * f, rho the map's linear colour and f the light factor.
# Lambert: f = cos i. Fully lit (phase 0) cos i = cos e = mu, and the disc's mean of rho * mu, over the disc's area (dA_disc = mu dA),
# averaged over every direction the ball can be seen from, is (2/3) <rho> (<rho>: the map's mean over the ball's surface).
# Proof: the average over view directions of max(0, cos)^2 is 1/6, and the disc has area pi for a unit ball: (1/pi) <rho> 4 pi / 6 = 2/3 <rho>.
# For a uniform ball this is the textbook result p = (2/3) A (Lambert sphere): Russell 1916, ApJ 43, 173, and e.g. Hapke, Theory of Reflectance
# and Emittance Spectroscopy (2nd ed. 2012), the Lambert sphere's geometric albedo 2/3.
# The Moon (uLunar, McEwen's function): at phase 0, g = 1 and f = 2 cos i / (cos i + cos e) = 1, the disc is flat: p = <rho>.
# The V band is taken as the map's luminance Y (linear sRGB, Rec. 709 / IEC 61966-2-1 weights 0.2126, 0.7152, 0.0722). Y and V both peak near 550 nm.
# A factor that pushes a pixel above 1 in a channel: the pixel is divided by its largest channel (its hue kept, its brightness clipped; kPlanetFS does
# the same, render/shading.h albedoScaled). The clip loses light, so the factor is then raised (bisection) until the clipped ball gives p again.
# Where no factor can (p above the ceiling of the clipped map; any Lambert ball is at most 2/3), the plain factor p / (g <Y>) is kept and the ball is darker
# than measured: the shortfall is printed and stated in the app.
# Earth: the measured albedo is of the whole planet, clouds and air included. Blue Marble is the ground alone, so its factor is not made here: 0.120.0
# solves it by bisection on the full disc with clouds and air (tests/test_orbit.cpp fullPhaseAlbedo) against Robinson 2025's V-band 0.226: 2.1269
# (render/planet_maps.cpp); tests/test_orbit0120.inc checks that the full disc gives 0.226.
# 0.120.0: law 'surge': Lambert times the opposition surge at phase 0, 1 + Ip / Ib (Deau et al. 2009, arXiv:0902.0345, Table 3 linear-exponential fit;
# render/planet_maps.h moonSurge), so the fully lit ball's albedo is (2/3)(1 + Ip / Ib) <rho>: Europa, Rhea and Triton reach their measured p.
import sys, os
import numpy as np
from PIL import Image

D = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'assets', 'maps')
# body: (map file, geometric albedo V, source, law)
P = {
    'Mercury':  ('mercury',  0.142, 'Mallama et al. 2017 Table 7 V', 'lambert'),
    'Earth':    ('earth',    0.226, 'Robinson 2025 V (0.5-0.6 um)', 'lambert'),
    'Mars':     ('mars',     0.170, 'Mallama et al. 2017 Table 7 V', 'lambert'),
    'Jupiter':  ('jupiter',  0.538, 'Mallama et al. 2017 Table 7 V', 'lambert'),
    'Saturn':   ('saturn',   0.499, 'Mallama et al. 2017 Table 7 V', 'lambert'),
    'Uranus':   ('uranus',   0.488, 'Mallama et al. 2017 Table 7 V', 'minnaert'),
    'Neptune':  ('neptune',  0.442, 'Mallama et al. 2017 Table 7 V', 'minnaert'),
    'Moon':     ('moon',     0.12,  'NSSDC Moon fact sheet', 'lunar'),
    'Pluto':    ('pluto',    0.52,  'NSSDC Pluto fact sheet', 'lambert'),
    'Charon':   ('charon',   0.42,  'NSSDC Pluto fact sheet (Charon)', 'lambert'),
    'Io':       ('io',       0.62,  'NSSDC Jovian satellite fact sheet', 'surge'),
    'Europa':   ('europa',   0.68,  'NSSDC Jovian satellite fact sheet', 'surge'),
    'Ganymede': ('ganymede', 0.44,  'NSSDC Jovian satellite fact sheet', 'surge'),
    'Callisto': ('callisto', 0.19,  'NSSDC Jovian satellite fact sheet', 'surge'),
    'Rhea':     ('rhea',     0.7,   'NSSDC Saturnian satellite fact sheet', 'surge'),
    'Triton':   ('triton',   0.72,  'NSSDC Neptunian satellite fact sheet', 'surge'),
    'Phobos':   ('phobos',   0.07,  'NSSDC Mars fact sheet (Phobos)', 'lambert'),
}
W709 = np.array([0.2126, 0.7152, 0.0722])
# 0.112.0: Uranus and Neptune are drawn with Minnaert's law, I/F = A mu0^k mu^(k-1) per channel (render/giant_photometry.h), k from the Hubble OPAL READMEs
# (F657N, F547M, F467M for red, green, blue). Fully lit, mu0 = mu: A mu^(2k-1), so the disc's geometric albedo is 2 A / (2k + 1) per channel (k = 1: Lambert's 2/3).
# 0.120.0: Deau et al. 2009 Table 3, linear-exponential fit: (Ip, Ib) (data/planets/photometry/0902.0345_deau2009.extract.txt)
SURGE = {'io': (0.100, 0.699), 'europa': (0.076, 0.572), 'ganymede': (0.100, 0.349), 'callisto': (0.070, 0.140), 'rhea': (0.085, 0.573), 'triton': (0.140, 0.560)}
MINNAERT_K = {'uranus': (0.57, 0.80, 0.85), 'neptune': (0.50, 0.80, 0.88)}

# 0.88.0: Pluto's bytes are LINEAR light, not sRGB: USGS's page says "The original 32bit pixel values were linearly stretched to 8bit (1-255) using the input range of
# 0.03344 to 0.99981" (saved data/maps/usgs_pluto_new_horizons_lorri_mvic_global_mosaic_300m_2026-11-23.html), so a byte is proportional to the measured value
# (render/planet_maps.h MapInfo::linear). Until 0.87.x it was decoded as sRGB, which made Pluto's map look darker in the middle and its mean 0.161 instead of 0.397.
LINEAR = {'pluto'}

def decode(c, linear=False):
    c = c / 255.0
    if linear: return c
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

def solve(lin, w, p, g):
    W = lin.shape[1]
    def pk(k):
        c = lin * k
        mx = np.maximum(c.max(-1, keepdims=True), 1.0)
        return float((((c / mx) * g @ W709) * w).sum() / (w.sum() * W)), float((mx > 1).mean() * 100)
    m = float(((lin @ W709) * w).sum() / (w.sum() * W))
    gY = pk(1.0)[0] / m       # the law's factor on the map's luminance (g itself for a grey law)
    k0 = p / (gY * m)
    ceil = pk(1e9)[0]
    if ceil < p:
        return m, k0, k0, pk(k0)[0], pk(k0)[1], ceil
    lo, hi = min(k0, 1.0) * 0.5, k0
    while pk(hi)[0] < p: hi *= 1.5
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        if pk(mid)[0] < p: lo = mid
        else: hi = mid
    return m, k0, hi, pk(hi)[0], pk(hi)[1], ceil

print('body       map mean Y  albedo p  law      plain k  factor   drawn p  clipped px %  ceiling  source')
for body, (f, p, src, law) in P.items():
    im = np.asarray(Image.open(os.path.join(D, f + '.jpg')).convert('RGB'), dtype=np.float64)
    H = im.shape[0]
    lin = decode(im, f in LINEAR)
    lat = 90 - (np.arange(H) + 0.5) * 180 / H
    w = np.cos(np.radians(lat))[:, None]
    g = np.full(3, 2.0 / 3.0 if law == 'lambert' else 1.0)
    if law == 'minnaert': g = 2.0 / (2.0 * np.array(MINNAERT_K[f]) + 1.0)
    if law == 'surge': g = np.full(3, 2.0 / 3.0 * (1 + SURGE[f][0] / SURGE[f][1]))
    m, k0, k, pd, clip, ceil = solve(lin, w, p, g)
    if body == 'Earth': k, pd, clip = 1.0, g[1] * m, 0.0
    print(f'{body:9s} {m:10.4f} {p:9.3f}  {law:7s} {k0:8.4f} {k:8.4f} {pd:8.4f} {clip:12.2f} {ceil:8.3f}  {src}')
