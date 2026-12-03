// 0.78.0: the comets' dust grains on the GPU (kGrainsCS) against the CPU (orbit::tail::CometGrains::position, double, then orbit::beltScreen), through the
// real layer (orbit/tail_layer.h: the ring sent whole, then only the new releases) and the real renderer (included by vk_compare.cpp).
// FLOAT RULE as the rocks' (vk_rocks.inc): the GPU's float orbit may differ from the CPU's double one only by float rounding, bounded and stated. The camera
// puts the comet in the middle with its dust tail's reach (the farthest grain) at 300 points, so kGrainPx points are kGrainPx / 300 of the tail's length.
static const double kGrainPx = 0.01;   // (3.3e-5 of the tail's length; measured 0.00107 on Linux llvmpipe, 0.78.0: the rocks' kRockPx)

struct GrainDiff { double worst = 0; long grains = 0, missing = 0; };

static GrainDiff compareGrains(render::Renderer2D& R, orbit::TailLayer& layer, const orbit::SolarSystem& sys, const orbit::Body& b, orbit::BeltCamera cam) {
    GrainDiff d;
    layer.prepare(R, sys, true);
    const orbit::tail::CometGrains* G = layer.grains(b.comet);
    orbit::Vec3 far;
    if (!G || !G->farthest(far)) { check(std::string("grains: ") + b.comet->name + " has grains", false); return d; }
    const double reach = orbit::length(far * units::kAU - b.pos);
    cam.px = 300 / reach;
    cam.ox = cam.oy = 0; cam.finish();
    double X, Y;
    orbit::beltScreen(cam, b.pos, X, Y);                                         // the comet to the middle
    cam.ox -= X - cam.W / 2; cam.oy -= Y - cam.H / 2; cam.finish();
    draw1(R, int(cam.W), int(cam.H), Color{0, 0, 0, 1}, [&] { layer.drawDust(R, b, cam, true, render::hexColor("#ffe6a0"), 1.4); });
    check(std::string("grains: ") + b.comet->name + ": drawn by the GPU", layer.lastPath() == orbit::TailLayer::Path::Gpu);
    std::vector<float> gpu, cpu;
    const int slot = layer.gpuSlot(b);
    if (slot < 0 || !R.rockCompute()->readPositions(slot, gpu) || int(gpu.size()) != 2 * orbit::tail::kGrains) { check("grains: the GPU places can be read back", false); return d; }
    layer.cpuScreen(b, cam, cpu);
    for (int g = 0; g < orbit::tail::kGrains; g++) {
        const float cx = cpu[std::size_t(2 * g)], cy = cpu[std::size_t(2 * g + 1)], gx = gpu[std::size_t(2 * g)], gy = gpu[std::size_t(2 * g + 1)];
        const bool cOn = cx > -1e8f, gOn = gx > -1e8f;
        if (cOn != gOn) { d.missing++; continue; }
        if (!cOn) continue;
        d.grains++;
        d.worst = std::max(d.worst, std::hypot(double(gx) - double(cx), double(gy) - double(cy)));
    }
    return d;
}

static void gpuGrains(render::Renderer2D& R) {
    render::IRockCompute* rc = R.rockCompute();
    check("grains: the rock compute object has the grains' program (kGrainsCS, its start-up check passed)", rc && rc->grainsOk());
    if (!rc || !rc->grainsOk()) return;
    struct Case { const char* comet; double days; bool d3; };
    // near perihelion (the fastest change), 30 days before and after; Hale-Bopp (e 0.995), NEOWISE (q 0.29 AU, e 0.9992), Encke (e 0.85), Halley (retrograde)
    const Case cases[] = {{"Hale\xE2\x80\x93" "Bopp", 0, false}, {"Hale\xE2\x80\x93" "Bopp", 0, true}, {"Hale\xE2\x80\x93" "Bopp", -30, true}, {"NEOWISE", 0, false}, {"NEOWISE", 25, true},
                          {"Encke", 0, false}, {"Encke", -20, true}, {"Halley", 0, true}, {"Halley", 30, false}};
    double worstAll = 0;
    long all = 0, missingAll = 0;
    for (const Case& c : cases) {
        const orbit::CometData* cd = nullptr;
        for (std::size_t i = 0; i < orbit::kCometCount; i++) if (std::string(orbit::kComets[i].name) == c.comet) cd = &orbit::kComets[i];
        if (!cd) { check(std::string("grains: ") + c.comet + " is in the comet list", false); continue; }
        orbit::TailLayer layer;                                                  // (one layer a case: the first draw sends the whole ring; the steps after send only new releases)
        double worst = 0;
        long n = 0, missing = 0;
        for (int step = 0; step < 4; step++) {
            orbit::SolarSystem sys;
            const double jdUT = cd->perihelionJD + c.days + 0.3 * step;          // (UT for loadAt; the lab turns it into TDB itself)
            sys.loadAt(static_cast<std::int64_t>(std::llround((jdUT - 2440587.5) * 86400000.0)));
            const orbit::Body* b = nullptr;
            for (const orbit::Body& x : sys.bodies) if (x.comet == cd) b = &x;
            if (!b) { check("grains: the comet is a body", false); break; }
            const GrainDiff d = compareGrains(R, layer, sys, *b, rockCamera(sys, 0, c.d3, 0, 0, 0.02, 1040, 713));
            worst = std::max(worst, d.worst); n += d.grains; missing += d.missing;
        }
        std::printf("grains: %s, %+.0f days from perihelion, %s: %ld grain places over 4 times 0.3 day apart, worst %.3g points (tail 300 points), %ld present on one side only\n",
                    c.comet, c.days, c.d3 ? "3D" : "2D", n, worst, missing);
        check(std::string("grains: ") + c.comet + ": every grain within " + std::to_string(kGrainPx) + " points of the CPU's double place (worst " + std::to_string(worst) + ")", n > 0 && worst <= kGrainPx);
        check(std::string("grains: ") + c.comet + ": the same grains present on the GPU and the CPU (" + std::to_string(missing) + " differ)", missing == 0);
        worstAll = std::max(worstAll, worst); all += n; missingAll += missing;
    }
    std::printf("grains: GPU against CPU over %ld grain places: worst %.3g points at 300 points to the dust tail's reach (%.2g of the tail), limit %.2f\n", all, worstAll, worstAll / 300, kGrainPx);
    // 0.101.5 Bug #10: exact parabolic (alpha = 0), near-parabolic (alpha = +-1e-24, +-1e-6), and cancellation-sensitive inbound/outbound grains
    {
        const double mu = orbit::tail::gmSunAuDay();
        struct ParCase { const char* tag; orbit::Vec3 r0; orbit::Vec3 v0; double mu; double dt; };
        const double vEsc1 = std::sqrt(2 * mu), vEsc035 = std::sqrt(2 * mu / 0.35), vEsc03 = std::sqrt(2 * mu / 0.3);
        const ParCase pcases[] = {
            {"exact parabola outbound", {1.0, 0.0, 0.0}, {0.5 * vEsc1, std::sqrt(0.75) * vEsc1, 0.0}, mu, 35.0},
            {"exact parabola inbound", {1.0, 0.0, 0.0}, {-std::sqrt(0.5) * vEsc1, std::sqrt(0.5) * vEsc1, 0.0}, mu, 40.0},
            {"parabola tight-perihelion inbound", {0.3, 0.0, 0.0}, {-0.99 * vEsc03, std::sqrt(1.0 - 0.99 * 0.99) * vEsc03, 0.0}, mu, 25.0},
            {"near-parabolic alpha=-1e-24 tight-perihelion", {0.3, 0.0, 0.0}, {-0.99 * vEsc03, std::sqrt((1.0 - 0.99 * 0.99) * vEsc03 * vEsc03 + 1e-24 * mu), 0.0}, mu, 25.0},
            {"near-parabolic alpha=-1e-24 inbound", {1.0, 0.0, 0.0}, {-std::sqrt(0.5) * vEsc1, std::sqrt(0.5 * vEsc1 * vEsc1 + 1e-24 * mu), 0.0}, mu, 40.0},
            {"near-parabolic alpha=+1e-24 inbound", {1.0, 0.0, 0.0}, {-std::sqrt(0.5) * vEsc1, std::sqrt(0.5 * vEsc1 * vEsc1 - 1e-24 * mu), 0.0}, mu, 40.0},
            {"cancellation perihelion alpha=+1e-5", {0.35, 0.0, 0.0}, {0.0, std::sqrt(vEsc035 * vEsc035 - 1e-5 * mu), 0.0}, mu, 35.0},
            {"cancellation perihelion alpha=-1e-5", {0.35, 0.0, 0.0}, {0.0, std::sqrt(vEsc035 * vEsc035 + 1e-5 * mu), 0.0}, mu, 35.0},
        };
        const int np = static_cast<int>(sizeof(pcases) / sizeof(pcases[0]));
        std::vector<float> el(std::size_t(np) * render::kGrainStride, 0.f);
        std::vector<double> t0(std::size_t(np), 0.0);
        for (int i = 0; i < np; i++) {
            const ParCase& p = pcases[i];
            float* e = &el[std::size_t(i) * render::kGrainStride];
            e[0] = static_cast<float>(p.r0.x); e[1] = static_cast<float>(p.r0.y); e[2] = static_cast<float>(p.r0.z);
            e[3] = static_cast<float>(p.v0.x); e[4] = static_cast<float>(p.v0.y); e[5] = static_cast<float>(p.v0.z);
            e[6] = static_cast<float>(p.mu);
            e[7] = static_cast<float>(2.0 / orbit::length(p.r0) - orbit::dot(p.v0, p.v0) / p.mu);
            t0[std::size_t(i)] = 100.0 - p.dt;
        }
        bool fresh = false;
        const int slot = rc->grainSlot(9991015ULL, np, fresh);
        check("0.101.5 Bug #10 grains: parabolic test slot allocated", slot >= 0 && rc->grainWrite(slot, 0, np, el.data(), t0.data()));
        if (slot >= 0) {
            render::RockFrame rf{};
            rf.t = 100.0; rf.ca = 1; rf.cb = 1; rf.px = 300.0 / units::kAU; rf.sx = 500; rf.sy = 400;
            std::vector<float> gpu;
            const bool ran = rc->grainDispatch(slot, rf) && rc->readPositions(slot, gpu) && int(gpu.size()) == 2 * np;
            check("0.101.5 Bug #10 grains: parabolic test dispatched and read back", ran);
            if (ran) {
                for (int i = 0; i < np; i++) {
                    const ParCase& p = pcases[i];
                    orbit::Vec3 cr, cv;
                    orbit::tail::propagate(p.r0, p.v0, p.mu, p.dt, cr, cv);
                    const double cx = rf.sx + cr.x * units::kAU * rf.px, cy = rf.sy - cr.y * units::kAU * rf.px;
                    const float gx = gpu[std::size_t(2 * i)], gy = gpu[std::size_t(2 * i + 1)];
                    const bool fin = std::isfinite(gx) && std::isfinite(gy);
                    const double err = fin ? std::hypot(double(gx) - cx, double(gy) - cy) : 1e9;
                    std::printf("  0.101.5 parabolic grain [%s]: gpu (%.4f, %.4f) cpu (%.4f, %.4f) err %.4g px\n", p.tag, gx, gy, cx, cy, err);
                    check(std::string("0.101.5 Bug #10 grains [") + p.tag + "]: finite and within 0.01 px of CPU double (err " + std::to_string(err) + ")", fin && err <= kGrainPx);
                }
            }
            rc->keepOnlyGrains({});
        }
    }
}
