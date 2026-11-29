// 0.98.3 (28 Nov review): the grey pass (render/shaders.h kGrayFS, C++ twin render/shading.h greyOf) keeps each pixel's luminance in linear light.
// Written before the code. Reference: IEC 61966-2-1 (the sRGB transfer functions) and its luminance row Y = 0.2126 R + 0.7152 G + 0.0722 B of LINEAR sRGB.
// Until 0.98.2 the weights were applied to the encoded values: pure green then came out as 0.7152 encoded (0.47 linear) instead of 0.7152 linear.
namespace t0983 {
double dec(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }   // IEC 61966-2-1, written out again here
double lumLinear(double r, double g, double b) { return 0.2126 * dec(r) + 0.7152 * dec(g) + 0.0722 * dec(b); }
}  // namespace t0983

static void testGrey0983() {
    std::mt19937_64 rng(983);
    std::uniform_real_distribution<double> u(0, 1);
    double worst = 0;
    for (int i = 0; i < 2000; i++) {
        const double r = u(rng), g = u(rng), b = u(rng);
        const double y = render::greyOf(r, g, b);
        worst = std::max(worst, std::fabs(t0983::dec(y) - t0983::lumLinear(r, g, b)));
    }
    check(worst < 1e-12, "grey0983: the grey pixel has the colour's linear luminance (worst " + std::to_string(worst) + ")");
    bool neutral = true;
    for (const double v : {0.0, 0.02, 0.2, 0.5, 0.8, 1.0}) neutral = neutral && std::fabs(render::greyOf(v, v, v) - v) < 1e-12;
    check(neutral, "grey0983: a grey colour stays the same grey");
    check(std::fabs(t0983::dec(render::greyOf(0, 1, 0)) - 0.7152) < 1e-12 && std::fabs(t0983::dec(render::greyOf(1, 0, 0)) - 0.2126) < 1e-12,
          "grey0983: pure green and pure red keep their luminance (0.7152 and 0.2126 in linear light)");
    const std::string fs = render::kGrayFS;
    check(fs.find("srgbDecode(c.rgb)") != std::string::npos && fs.find("srgbEncode(vec3(y))") != std::string::npos && fs.find("vec3(0.2126, 0.7152, 0.0722)") != std::string::npos,
          "grey0983: kGrayFS decodes, weighs in linear light, and encodes again (as greyOf)");
}
