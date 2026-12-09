// 0.107.3 (3rd PhD audit M1, M2, M3 and the Atom minors). Written before the fix; on 0.107.2 they fail (or do not compile: radialGraphInA0).
static void testAtom01073() {
    auto lab = [](int Z, const char* view, const char* orb) {
        AtomLab L; L.nowMs = [] { return 0.0; }; L.p = AtomParams(); L.p.elec = "Hydrogen-like"; L.restart();
        L.setParam("view", std::string(view)); L.setParam("Z", double(Z)); L.setParam("orb", std::string(orb));
        L.setParam("outline", std::string("On"));                      // (the 90 % outline asked for: the readout line is about it)
        return L;
    };
    const auto joined = [](const std::vector<std::string>& v) { std::string s; for (const std::string& x : v) s += x + "\n"; return s; };
    const std::string kOutline = "thin line: the 90% outline";
    {   // the phase ring: hidden on a Dirac cloud (one colour), shown on the non-relativistic cloud
        AtomLab d = lab(92, "Cloud 3D", "2p"), n = lab(1, "Cloud 3D", "2p");
        d.setParam("phase", std::string("Wheel")); n.setParam("phase", std::string("Wheel"));
        checkTrue("0.107.3: the phase ring is hidden on a Dirac cloud and shown on the non-relativistic one", d.diracCloudOn() && d.phaseRingHidden() && !n.diracCloudOn() && !n.phaseRingHidden());
        checkTrue("0.107.3: no '90% outline' readout on a Dirac cloud (no outline is drawn there); it is there on the non-relativistic 2p", joined(d.info()).find(kOutline) == std::string::npos && joined(n.info()).find(kOutline) != std::string::npos);
    }
    {   // a parabolic state of n = 2 in the field: no outline line, no jumps (neither the field-free 2s nor 2p_z), and a reason
        for (const char* orb : {"2s", "2p"}) {
            AtomLab s = lab(1, "Cloud", orb);
            s.setParam("efield", 0.5 * s.starkTopVm());
            s.setParam("pstate", std::string("1 0 0"));
            s.emit();                                                  // (the Emit button: the reason is the message)
            checkTrue(std::string("0.107.3: the parabolic state (1, 0, 0) from ") + orb + " is on screen with no outline readout",
                      s.starkCloudOn() && joined(s.info()).find(kOutline) == std::string::npos);
            checkTrue(std::string("0.107.3: the parabolic state (1, 0, 0) from ") + orb + " has no jump down or up (it is neither 2s nor 2p_z), and says why",
                      s.targets(-1).empty() && s.targets(1).empty() && s.s.msg.find("parabolic state") != std::string::npos);
        }
        AtomLab z = lab(1, "Cloud", "2p");   // (the control: the field-free 2p_z still jumps to 1s)
        checkTrue("0.107.3: the field-free 2p_z still has its jump down to 1s", !z.starkCloudOn() && !z.targets(-1).empty());
    }
    {   // M3, absorption: 2p3/2 -> 3d goes to 3d5/2 and 3d3/2 by line strength alone, 9 : 1 (Einstein B; the textbook p-d multiplet)
        seedRandom(4242);
        int to52 = 0, tot = 0;
        for (int k = 0; k < 600; k++) {
            AtomLab L = lab(92, "Cloud", "2p"); L.setParam("hj", std::string("l + 1/2")); L.reducedMotion = true;
            L.startJump("absorb", orbIndex("3d"));
            if (L.s.photon) { tot++; if (L.pendingJ2_ == 5) to52++; }
        }
        const double share = tot ? double(to52) / tot : 0, se = std::sqrt(0.9 * 0.1 / std::max(tot, 1));
        std::printf("Dirac lab: 2p3/2 + photon -> 3d, %d jumps: %.3f to 3d5/2 (line strengths 9/10)\n", tot, share);
        checkTrue("0.107.3: an absorbed photon takes 2p3/2 to 3d5/2 with the line-strength odds 9/10 (no E^3), within 4 standard errors", tot == 600 && std::fabs(share - 0.9) < 4 * se);
    }
    {   // the radial graph in a0: r times a_mu / a0, P divided by it, so the area stays the same (it is 1 up to the graph's cover)
        AtomLab L = lab(1, "Cloud", "2p");
        const double ls = L.lenScale();
        const RadialGraph g = radialGraph(L.stateId(), 1), a = radialGraphInA0(g, ls), b = radialGraphInA0(g, 2.0);
        const auto area = [](const RadialGraph& q) { double s = 0; for (std::size_t i = 1; i < q.r.size(); i++) s += 0.5 * (q.P[i] + q.P[i - 1]) * (q.r[i] - q.r[i - 1]); return s; };
        const double A0 = area(g), A1 = area(a), A2 = area(b);
        std::printf("radial graph area: %.12f in a_mu, %.12f in a0 (a_mu / a0 = %.9f), %.12f at a scale of 2\n", A0, A1, ls, A2);
        checkTrue("0.107.3: hydrogen's a_mu / a0 is not 1 (the reduced mass)", ls > 1.0005 && ls < 1.0006);
        checkTrue("0.107.3: the radial graph turned into a0 keeps its area (P divided by a_mu / a0), and the area is the graph's cover", std::fabs(A1 - A0) < 1e-12 && std::fabs(A2 - A0) < 1e-12 && std::fabs(A0 - kRadialCover) < 2e-3);
        checkTrue("0.107.3: and its distances are times a_mu / a0", std::fabs(a.peak - g.peak * ls) < 1e-15 && std::fabs(a.r.back() - g.r.back() * ls) < 1e-12);
    }
    {   // the Learn page's picture text follows the cloud on screen
        AtomLab d = lab(92, "Cloud", "2p"), s = lab(1, "Cloud", "2s");
        s.setParam("efield", 0.5 * s.starkTopVm()); s.setParam("pstate", std::string("1 0 0"));
        const auto pic = [](const std::vector<LearnSection>& v) { for (const LearnSection& x : v) if (x.key == "pic") return x.html; return std::string(); };
        checkTrue("0.107.3: the Learn page names the Dirac cloud and the parabolic state when they are on screen",
                  pic(lookSections(d.p, "", d.diracCloudOn(), d.starkCloudOn())).find("Dirac equation") != std::string::npos &&
                  pic(lookSections(s.p, "", s.diracCloudOn(), s.starkCloudOn())).find("parabolic state") != std::string::npos &&
                  pic(lookSections(s.p, "")).find("parabolic state") == std::string::npos);
    }
}
