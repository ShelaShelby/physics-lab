// 0.128.0: the off-picture cloud at Quarks zoom (atom_view.cpp). Written before the change (anyDotOnPicture did not exist in 0.127.0).
//  - anyDotOnPicture must answer exactly what projectCloud's picture says: some dot with PD not NaN. Checked on random clouds and cameras, with
//    dots inside, outside and on the picture's edges.
//  - hydrogen with a superposition, zoomed to one nucleon (zoomForNucleon, the Quarks layer): no dot of the full cloud lands on the 1280 x 800 picture,
//    so the Cloud 3D draws nothing of it there. At zoom 0 the same cloud is on the picture.
static void testOffView0128() {
    using namespace atom;
    std::mt19937 rng(1280);
    std::uniform_real_distribution<double> u(-1.0, 1.0);
    int cases = 0, onCount = 0, offCount = 0;
    bool agree = true;
    std::vector<float> P, PX, PY, PD;
    for (int t = 0; t < 4000; t++) {
        const long cnt = 1 + long(rng() % 40);
        const double s = std::pow(10.0, 3 * u(rng));
        P.resize(std::size_t(3 * cnt));
        for (float& v : P) v = float(s * u(rng));
        if (t % 4 == 0) { P[0] = float(s); P[1] = 0; P[2] = 0; }                 // (a dot that may land exactly on an edge)
        const double yaw = 3.2 * u(rng), pitch = 1.6 * u(rng);
        const CloudCamera cam{640 + 900 * u(rng), 400 + 600 * u(rng), (t % 2 ? 640.0 : 0.0) / s * std::pow(10.0, u(rng)) + (t % 2 ? 0.0 : 1.0),
                              std::cos(yaw), std::sin(yaw), std::cos(pitch), std::sin(pitch), s};
        projectCloud(P.data(), cnt, cam, 1280, 800, PX, PY, PD);
        bool ref = false;
        for (long i = 0; i < cnt; i++) if (!std::isnan(PD[std::size_t(i)])) ref = true;
        const bool got = anyDotOnPicture(P.data(), cnt, cam, 1280, 800);
        if (got != ref) agree = false;
        (ref ? onCount : offCount)++;
        cases++;
    }
    checkTrue("0.128.0: anyDotOnPicture answers as projectCloud's picture (" + std::to_string(cases) + " random clouds and cameras, " + std::to_string(onCount) + " with a dot on it, " +
              std::to_string(offCount) + " without)", agree && onCount > 100 && offCount > 100);

    AtomLab L; L.nowMs = [] { return 0.0; };
    L.viewW = 1280; L.viewH = 800;
    L.setParam("Z", 1.0); L.setParam("N", 0.0);
    L.setParam("elec", std::string("Hydrogen-like"));
    L.setParam("super", std::string("On"));
    L.setParam("view", std::string("Cloud 3D"));
    L.setParam("cdens", std::string("Ultra"));
    const long cap = L.cloudCap();
    for (int i = 0; i < 20000 && L.s.k < cap; i++) L.step(1.0 / 240);
    const long cnt = std::min<long>(L.s.k, std::min<long>(cap, long(L.s.sg.size())));
    const auto camAt = [&](double zoom) {
        L.setParam("zoom", zoom);
        const double pxm = L.pxPerM(L.fitSpan(), L.s.szCur) * std::pow(10, L.p.zoom);
        return CloudCamera{640, 400, pxm, std::cos(L.s.yaw), std::sin(L.s.yaw), std::cos(L.s.pitch), std::sin(L.s.pitch), L.cloudExtM()};
    };
    const CloudCamera far = camAt(0.0);
    const bool onAt0 = anyDotOnPicture(L.s.pts.data(), cnt, far, 1280, 800);
    const CloudCamera near = camAt(L.zoomForNucleon());
    const std::string layer = L.nucLook().layer;
    const bool onAtNucleon = anyDotOnPicture(L.s.pts.data(), cnt, near, 1280, 800);
    checkTrue("0.128.0: hydrogen with a superposition: the full cloud (" + std::to_string(cnt) + " of " + std::to_string(cap) + " dots) is on the picture at zoom 0, and at zoomForNucleon (layer " +
              layer + ") no dot of it is", cnt == cap && cap > 0 && onAt0 && layer == "Quarks" && !onAtNucleon);
}
