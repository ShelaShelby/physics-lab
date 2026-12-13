// 0.114.0: the laser-driven two-level atom (atom/rabi.h) and the Atom Lab's "Laser pulse (Rabi)" mode. Included by test_atom.cpp. Written before rabi.cpp.
// REFERENCES (independent of the lab's code):
//   - undamped Rabi flopping from the ground level (Gamma = 0): rho_22(t) = (Omega^2 / W^2) sin^2(W t / 2), W = sqrt(Omega^2 + Delta^2) (the textbook Rabi formula; Foot, Atomic Physics, ch. 7);
//     on resonance a pulse of area Omega t = pi, pi / 2, 2 pi leaves rho_22 = 1, 1/2, 0.
//   - pure decay (Omega = 0): rho_22(t) = rho_22(0) e^(-Gamma t), |rho_12(t)| = |rho_12(0)| e^(-Gamma t / 2) (Steck eq. 46 with Omega = 0, gamma = Gamma / 2).
//   - the steady state: Steck, "Rubidium 87 D Line Data" rev. 2.3.4, eq. (47): rho_22 = (Omega/Gamma)^2 / (1 + 4 (Delta/Gamma)^2 + 2 (Omega/Gamma)^2)
//     (native/data/fields/steck_rubidium87_obe.extract.txt), typed here again.
//   - positivity: a 2 x 2 density matrix is positive exactly when u^2 + v^2 + w^2 <= 1.
//   - the density of a density matrix rho at a point: n = rho_11 |A|^2 + rho_22 |B|^2 + 2 Re(rho_12 A B*) (= <x|rho|x> for rho in the basis A, B).
//   - hydrogen's 2p decay rate: NIST ASD's A of 1s - 2p 3/2, 6.2647e8 /s (AAA), typed in testLifetime too (data/asd/asd_lines.tsv).

static void testRabi01140() {
    const double pi = 3.14159265358979323846;
    // 1. on resonance, no decay: sin^2(Omega t / 2), and the three pulses
    {
        const BlochRates r{2.7, 0, 0};
        double worst = 0;
        for (int k = 0; k <= 400; k++) {
            const double t = 0.05 * k;
            const Bloch b = blochStep(Bloch{}, r, t);
            const double want = std::pow(std::sin(r.omega * t / 2), 2);
            worst = std::max(worst, std::fabs(blochRho22(b) - want));
        }
        checkTrue("rabi 1: on resonance, Gamma = 0: rho_22(t) = sin^2(Omega t / 2) at 401 times over 3 periods (1e-10; worst " + std::to_string(worst) + ")", worst < 1e-10);
        checkNum("rabi 1: a pi pulse (Omega t = pi) leaves rho_22 = 1", blochRho22(blochStep(Bloch{}, r, pi / r.omega)), 1.0, 0, 1e-12);
        checkNum("rabi 1: a pi/2 pulse leaves rho_22 = 1/2", blochRho22(blochStep(Bloch{}, r, pi / 2 / r.omega)), 0.5, 0, 1e-12);
        checkNum("rabi 1: a 2 pi pulse leaves rho_22 = 0", blochRho22(blochStep(Bloch{}, r, 2 * pi / r.omega)), 0.0, 0, 1e-12);
        // the same pi pulse cut into 97 uneven pieces (as frames cut it): the solver has no step error
        Bloch b; double left = pi / r.omega; int k = 0;
        while (left > 0) { const double h = std::min(left, 0.0011 * (1 + (k++ % 7))); b = blochStep(b, r, h); left -= h; }
        checkNum("rabi 1: a pi pulse in many uneven steps still gives rho_22 = 1 (1e-12)", blochRho22(b), 1.0, 0, 1e-12);
        const Bloch h = blochStep(Bloch{}, r, pi / 2 / r.omega);
        checkNum("rabi 1: after a pi/2 pulse the coherence is full: |rho_12| = 1/2", std::abs(blochRho12(h)), 0.5, 0, 1e-12);
        checkNum("rabi 1: ... and the state is pure (purity 1)", blochPurity(h), 1.0, 0, 1e-12);
    }
    // 2. detuned, no decay: the generalised Rabi frequency and the peak
    for (const double det : {1.5, -3.0}) {
        const BlochRates r{2.0, det, 0};
        const double W = std::sqrt(r.omega * r.omega + det * det), peak = r.omega * r.omega / (W * W);
        double worst = 0;
        for (int k = 0; k <= 300; k++) {
            const double t = 0.037 * k;
            worst = std::max(worst, std::fabs(blochRho22(blochStep(Bloch{}, r, t)) - peak * std::pow(std::sin(W * t / 2), 2)));
        }
        const std::string tag = "rabi 2: Delta = " + std::to_string(det).substr(0, 4) + " Omega = 2, Gamma = 0";
        checkTrue(tag + ": rho_22(t) = (Omega^2 / W^2) sin^2(W t / 2), W = sqrt(Omega^2 + Delta^2) (1e-10; worst " + std::to_string(worst) + ")", worst < 1e-10);
        checkNum(tag + ": the peak at t = pi / W is Omega^2 / (Omega^2 + Delta^2)", blochRho22(blochStep(Bloch{}, r, pi / W)), peak, 1e-11);
        checkNum(tag + ": back to the ground level at t = 2 pi / W (the period)", blochRho22(blochStep(Bloch{}, r, 2 * pi / W)), 0.0, 0, 1e-12);
    }
    // 3. pure decay: populations at Gamma, coherence at Gamma / 2 (with and without a detuning, which only turns the coherence)
    for (const double det : {0.0, 2.3}) {
        const Bloch b0{0.6, -0.3, 0.2};                                     // rho_22 = 0.6, |rho_12| = sqrt(0.09 + 0.0225)
        const BlochRates r{0, det, 1.7};
        bool ok = true;
        for (const double t : {0.1, 0.5, 1.0, 2.0, 4.0}) {
            const Bloch b = blochStep(b0, r, t);
            ok = ok && std::fabs(blochRho22(b) - 0.6 * std::exp(-r.gamma * t)) < 1e-12 && std::fabs(std::abs(blochRho12(b)) - std::abs(blochRho12(b0)) * std::exp(-r.gamma * t / 2)) < 1e-12;
        }
        checkTrue("rabi 3: Omega = 0, Delta = " + std::to_string(det).substr(0, 3) + ": rho_22 = rho_22(0) e^(-Gamma t), |rho_12| = |rho_12(0)| e^(-Gamma t / 2) at 5 times (1e-12)", ok);
    }
    // 4. the steady state (Steck eq. 47), below 1/2 always
    for (const auto& q : {std::array<double, 3>{1.0, 0.0, 1.0}, std::array<double, 3>{5.0, 0.0, 1.0}, std::array<double, 3>{3.0, 2.0, 1.0}, std::array<double, 3>{20.0, -7.5, 1.0}, std::array<double, 3>{0.3, 0.4, 1.0}}) {
        const BlochRates r{q[0], q[1], q[2]};
        const double x = r.omega / r.gamma, d = r.delta / r.gamma, want = x * x / (1 + 4 * d * d + 2 * x * x);
        const Bloch b = blochStep(Bloch{}, r, 200 / r.gamma);
        const std::string tag = "rabi 4: Omega/Gamma = " + std::to_string(x).substr(0, 4) + ", Delta/Gamma = " + std::to_string(d).substr(0, 4);
        checkNum(tag + ": rho_22 after 200 lifetimes = Steck eq. (47)", blochRho22(b), want, 1e-10);
        checkNum(tag + ": blochSteadyRho22 = Steck eq. (47)", blochSteadyRho22(r), want, 1e-14);
        checkTrue(tag + ": the steady state is below 1/2", blochRho22(b) < 0.5);
    }
    // 5. positivity and the trace over stiff and large sweeps
    {
        std::mt19937_64 rng(1140);
        std::uniform_real_distribution<double> U(0, 1);
        double worstLen = 0, worstUnitary = 0, worstTrace = 0;
        for (int run = 0; run < 60; run++) {
            const bool damped = run % 3 != 0;
            const BlochRates r{std::pow(10.0, -2 + 5 * U(rng)), (U(rng) - 0.5) * std::pow(10.0, -1 + 4 * U(rng)), damped ? std::pow(10.0, -2 + 4 * U(rng)) : 0.0};
            Bloch b{0, 0, run % 2 ? -1.0 : 1.0};
            for (int k = 0; k < 400; k++) {
                b = blochStep(b, r, std::pow(10.0, -4 + 5 * U(rng)));
                const double L = blochLength(b);
                worstLen = std::max(worstLen, L * L - 1);
                if (!damped) worstUnitary = std::max(worstUnitary, std::fabs(L - 1));
                worstTrace = std::max(worstTrace, std::fabs(blochRho11(b) + blochRho22(b) - 1));
            }
        }
        checkTrue("rabi 5: u^2 + v^2 + w^2 <= 1 + 1e-12 over 60 runs x 400 steps (Omega 0.01 to 1000, |Delta| to 500, Gamma 0 or 0.01 to 100, steps 1e-4 to 10; worst excess " + std::to_string(worstLen) + ")", worstLen <= 1e-12);
        checkTrue("rabi 5: with Gamma = 0 the state stays pure: |r| = 1 to 1e-12 (worst " + std::to_string(worstUnitary) + ")", worstUnitary <= 1e-12);
        checkTrue("rabi 5: rho_11 + rho_22 = 1", worstTrace <= 1e-15);
    }
    // 6. the cloud of a density matrix: the odds a dot is shown, and its colour group
    {
        const double pts[][4] = {{0.31, -0.02, -0.17, 0.0}, {0.05, 0.0, 0.12, 0.0}, {0.2, 0.1, -0.3, 0.25}, {0.0, 0.0, 0.4, -0.1}, {0.6, 0.0, 0.0, 0.0}};   // (A re, A im, B re, B im)
        const Bloch states[] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {0.6, -0.8, 0}, {0.3, 0.2, -0.5}, {0, 0, -0.4}, {0, 0, 0}, {-0.1, 0.05, 0.2}};
        double worst = 0;
        for (const Bloch& b : states)
            for (const auto& p : pts) {
                const std::complex<double> A(p[0], p[1]), B(p[2], p[3]), rho12 = blochRho12(b);
                const double n = blochRho11(b) * std::norm(A) + blochRho22(b) * std::norm(B) + 2 * (rho12 * A * std::conj(B)).real();
                worst = std::max(worst, std::fabs(rabiShownOdds(A, B, rabiDraw(b)) - n / (std::norm(A) + std::norm(B))));
            }
        checkTrue("rabi 6: a dot is shown with the odds (rho_11 |A|^2 + rho_22 |B|^2 + 2 Re(rho_12 A B*)) / (|A|^2 + |B|^2) for pure, partly mixed and fully mixed states (1e-14; worst " + std::to_string(worst) + ")", worst < 1e-14);
        // no coherence (rho_12 = 0): the two densities add with no interference; the odds are the same at (A, B) and (A, -B)
        const RabiDraw dm = rabiDraw(Bloch{0, 0, -0.4});
        checkNum("rabi 6: rho_12 = 0 (rho_22 = 0.3): odds at (A, B) = 0.7 |A|^2 + 0.3 |B|^2 over |A|^2 + |B|^2", rabiShownOdds({0.2, 0}, {0.3, 0}, dm), (0.7 * 0.04 + 0.3 * 0.09) / 0.13, 1e-14);
        checkNum("rabi 6: ... and the same at (A, -B): no interference", rabiShownOdds({0.2, 0}, {-0.3, 0}, dm), rabiShownOdds({0.2, 0}, {0.3, 0}, dm), 1e-15);
        checkNum("rabi 6: a pure state has no mixed part (its grey share is 0)", rabiDraw(Bloch{0.6, -0.8, 0}).inc, 0.0, 0, 1e-15);
        checkNum("rabi 6: the fully mixed state is all grey: share 1/2 of every dot, as n / (2 q) = 1/2", rabiDraw(Bloch{0, 0, 0}).inc, 0.5, 0, 1e-15);
        // the fully mixed state: every dot shown is grey; a pure state: no dot is grey
        {
            const float amp[4] = {0.3f, 0.f, -0.2f, 0.f};
            int grey = 0, shown = 0;
            for (long i = 0; i < 4000; i++) { const int g = rabiGroupOf(amp, i, rabiDraw(Bloch{0, 0, 0})); grey += g == kNeutralGroup; shown += g != 255; }
            checkTrue("rabi 6: fully mixed: every shown dot is the neutral grey (" + std::to_string(grey) + " of " + std::to_string(shown) + ")", grey == shown && shown > 1800 && shown < 2200);
            int greyP = 0;
            for (long i = 0; i < 4000; i++) greyP += rabiGroupOf(amp, i, rabiDraw(Bloch{0.6, -0.8, 0})) == kNeutralGroup;
            checkTrue("rabi 6: pure: no dot is grey", greyP == 0);
        }
        // a pure state's groups equal the superposition's (AtomLab::superGroup) dot for dot: a = sqrt(1 - mix), b = sqrt(mix), the beat phase theta <-> u + i v = 2 a b e^(i theta)
        for (const double mix : {50.0, 20.0}) {
            AtomLab lab;
            superSetup(lab, "1s", "2p", mix);
            for (int i = 0; i < 4000 && lab.s.k < 12000; i++) lab.step(1.0 / 240);
            const long cnt = std::min<long>(lab.s.k, lab.cloudCap());
            const double a = std::sqrt(1 - mix / 100), b = std::sqrt(mix / 100);
            for (const double theta : {0.0, 1.1, -2.5}) {
                const Bloch pb{2 * a * b * std::cos(theta), 2 * a * b * std::sin(theta), b * b - a * a};
                const RabiDraw d = rabiDraw(pb);
                long diff = 0;
                for (long i = 0; i < cnt; i++) diff += rabiGroupOf(&lab.s.sa[std::size_t(4 * i)], i, d) != lab.superGroup(i, theta);
                checkTrue("rabi 6: pure state, " + std::to_string(int(mix)) + " % 2p, phase " + std::to_string(theta).substr(0, 4) + ": rabiGroupOf = superGroup for all " + std::to_string(cnt) + " dots (" + std::to_string(diff) + " differ)", cnt > 10000 && diff == 0);
            }
        }
    }
    // 7. the lab's mode: hydrogen 1s <-> 2p0, Gamma from ASD, the pulses, the decay, the dots
    {
        AtomLab lab;
        lab.nowMs = [] { return 0.0; };
        lab.p = oneParams(); lab.paused = false; lab.restart();
        lab.setParam("view", std::string("Cloud 3D"));
        lab.setParam("rabi", std::string("On"));
        checkTrue("rabi 7: the mode is on: the superposition 1s + 2p z of hydrogen", lab.rabiOn() && lab.superOn() && lab.p.orb == "1s" && lab.p.orb2 == "2p" && lab.p.pAx2 == "z" && lab.p.Z == 1);
        checkNum("rabi 7: Gamma = ASD's A(2p 3/2 -> 1s) = 6.2647e8 /s", lab.rabiGammaS(), 6.2647e8, 1e-12);
        checkTrue("rabi 7: it starts in the ground level", lab.s.bloch.w == -1 && lab.s.bloch.u == 0 && lab.s.bloch.v == 0);
        lab.setParam("rabiDecay", std::string("Off")); lab.setParam("rabiOmega", 4.0); lab.setParam("rabiDelta", 0.0);
        lab.rabiPulse(pi);
        for (int i = 0; i < 2000; i++) lab.step(1.0 / 240);
        checkNum("rabi 7: Decay Off, on resonance: the pi pulse button leaves 2p full (rho_22 = 1)", blochRho22(lab.s.bloch), 1.0, 0, 1e-12);
        checkTrue("rabi 7: the pulse ended (the laser is off after it)", !lab.rabiLaserOn());
        lab.rabiPulse(pi / 2);
        for (int i = 0; i < 2000; i++) lab.step(1.0 / 240);
        checkNum("rabi 7: then a pi/2 pulse: rho_22 = 1/2", blochRho22(lab.s.bloch), 0.5, 0, 1e-12);
        lab.rabiReset();
        lab.rabiPulse(2 * pi);
        for (int i = 0; i < 2000; i++) lab.step(1.0 / 240);
        checkNum("rabi 7: from the ground level a 2 pi pulse ends back in 1s", blochRho22(lab.s.bloch), 0.0, 0, 1e-12);
        // decay on: a pi pulse then darkness: rho_22 falls as e^(-Gamma t), with t counted in the lab's own time of 1 / Gamma per kRabiScreenS seconds at speed 5
        lab.setParam("rabiDecay", std::string("On")); lab.setParam("rabiOmega", 10.0);
        lab.rabiReset(); lab.rabiPulse(pi);
        for (int i = 0; i < 2000 && lab.rabiLaserOn(); i++) lab.step(1.0 / 240);
        const double p0 = blochRho22(lab.s.bloch);
        checkTrue("rabi 7: Decay On: the pi pulse leaves rho_22 a little under 1 (" + std::to_string(p0) + ")", p0 < 1 && p0 > 0.6);
        const int frames = 240;
        for (int i = 0; i < frames; i++) lab.step(1.0 / 240);
        const double tG = 1.0 * lab.p.speed / 5.0 / AtomLab::kRabiScreenS;   // 1 s on screen in units of 1 / Gamma
        checkNum("rabi 7: then 1 s on screen in the dark: rho_22 = rho_22(0) e^(-Gamma t)", blochRho22(lab.s.bloch), p0 * std::exp(-tG), 1e-10);
        checkNum("rabi 7: the slowdown is (kRabiScreenS / speed * 5) / (1 / Gamma)", lab.rabiSlowdown(), AtomLab::kRabiScreenS * 5.0 / lab.p.speed * 6.2647e8, 1e-12);
        // the lab's groups are rabiGroupOf of each dot with the state now
        for (int i = 0; i < 4000 && lab.s.k < 12000; i++) lab.step(1.0 / 240);
        const long cnt = std::min<long>(lab.s.k, lab.cloudCap());
        long diff = 0, grey = 0;
        const RabiDraw d = rabiDraw(lab.s.bloch);
        for (long i = 0; i < cnt; i++) { const int g = lab.rabiGroup(i); diff += g != rabiGroupOf(&lab.s.sa[std::size_t(4 * i)], i, d); grey += g == kNeutralGroup; }
        checkTrue("rabi 7: lab.rabiGroup(i) = rabiGroupOf(dot i, rabiDraw(the state now)) for all " + std::to_string(cnt) + " dots", cnt > 10000 && diff == 0);
        checkTrue("rabi 7: the decayed state is mixed: some dots are grey (" + std::to_string(grey) + ")", grey > 0 && blochPurity(lab.s.bloch) < 1 - 1e-6);
        // the mode switches off with another orbital, and another element ends it
        lab.setParam("orb", std::string("2s"));
        checkTrue("rabi 7: another first orbital ends the mode", !lab.rabiOn() && lab.p.rabi == "Off");
    }
}
