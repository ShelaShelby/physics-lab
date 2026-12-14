// 0.128.0: the granulation pattern's speed-up (render/sun_surface.h granCell and its shader twin): squared distances compared, one sqrt each for F1 and F2,
// the z and y hashes made once per row. The values must be 0.127.0's bit for bit. granCell0127 below is 0.127.0's code, copied unchanged.
static double granCell0127(const double qIn[3], std::uint32_t k) {
    using render::pcgHash;
    const std::uint32_t hk = pcgHash(k);
    const double q[3] = {qIn[0] + pcgHash(hk + 1u) * (1.0 / 4294967296.0), qIn[1] + pcgHash(hk + 2u) * (1.0 / 4294967296.0), qIn[2] + pcgHash(hk + 3u) * (1.0 / 4294967296.0)};
    const double fx = std::floor(q[0]), fy = std::floor(q[1]), fz = std::floor(q[2]);
    double f1 = 9, f2 = 9;
    for (int dz = -1; dz <= 1; dz++)
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                const double cx = fx + dx, cy = fy + dy, cz = fz + dz;
                const std::uint32_t h = pcgHash(static_cast<std::uint32_t>(static_cast<std::int32_t>(cx)) + pcgHash(static_cast<std::uint32_t>(static_cast<std::int32_t>(cy)) +
                                                pcgHash(static_cast<std::uint32_t>(static_cast<std::int32_t>(cz)) + hk)));
                const std::uint32_t h2 = pcgHash(h), h3 = pcgHash(h2);
                const double px = cx + h * (1.0 / 4294967296.0), py = cy + h2 * (1.0 / 4294967296.0), pz = cz + h3 * (1.0 / 4294967296.0);
                const double d = std::sqrt((q[0] - px) * (q[0] - px) + (q[1] - py) * (q[1] - py) + (q[2] - pz) * (q[2] - pz));
                f2 = std::min(f2, std::max(f1, d));
                f1 = std::min(f1, d);
            }
    const double t = std::clamp((f2 - f1) / render::kGranLane, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

static void testSun0128() {
    std::uint64_t s = 0x9e3779b97f4a7c15ull;
    const auto next = [&s] { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; };
    long n = 0, same = 0;
    for (int i = 0; i < 200000; i++) {
        const double scale = (i % 3 == 0) ? 580.0 : (i % 3 == 1) ? 4.0 : 2e6;   // (the Sun's ball in grid spacings, small cells near 0, and large coordinates)
        double q[3];
        for (double& v : q) v = (static_cast<double>(next() >> 11) / 9007199254740992.0 * 2 - 1) * scale;
        const std::uint32_t k = static_cast<std::uint32_t>(next());
        const double a = render::granCell(q, k), b = granCell0127(q, k);
        n++;
        if (std::memcmp(&a, &b, sizeof a) == 0) same++;
    }
    check(n == same, "0.128.0: granCell with squared distances and the hashes made once per row = 0.127.0's, bit for bit (" + std::to_string(same) + " of " + std::to_string(n) + " points)");
    const std::string fs = render::kPlanetFS;
    check(fs.find("uint hz = pcgHash(uint(iq.z + dz) + hk);") != std::string::npos && fs.find("uint hy = pcgHash(uint(iq.y + dy) + hz);") != std::string::npos &&
              fs.find("uint h = pcgHash(uint(iq.x + dx) + hy);") != std::string::npos && fs.find("float d2 = dot(e, e);") != std::string::npos,
          "0.128.0: kPlanetFS's granCell has the same hash chain and squared distances as the C++ twin");
}
