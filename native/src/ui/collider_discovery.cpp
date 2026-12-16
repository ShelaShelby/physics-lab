// 0.105.0: see collider_discovery.h.
#include "ui/collider_discovery.h"

#include <algorithm>
#include <utility>
#include <chrono>
#include <future>
#include <cmath>
#include <cstdio>
#include <string>
#include <tuple>
#include <vector>

#include "collider/discovery.h"
#include "collider/pdg.h"
#include "imgui.h"
#include "orbit/format.h"
#include "ui/collider_runner.h"
#include "ui/data_panel.h"
#include "ui/orbit_panel.h"
#include "ui/shell_test.h"
#include "ui/shell_widgets.h"
#include "ui/style_draw.h"

namespace ui {

namespace {

using namespace sh;
using app::shell::Metrics;
using app::shell::Rect;
using app::shell::Type;

constexpr int kBatchSizes[3] = {500, 2000, 10000};
constexpr int kScanPeakCounts[3] = {100, 400, 2000};

struct DiscoveryUi {
    bool open = false;
    int mode = 0;                                        // 0: Histogram, 1: EnergyScan
    int batchIdx = 1;                                    // default 2,000 events
    int windowIdx = 3;                                   // default Z0
    int resIdx = 0;                                      // 0: Ideal, 1: Measured
    bool showTheory = true;
    bool isr = false;                                    // 0.106.0: energy scans with initial-state radiation (off: the Born curve)
    int spreadIdx = 0;                                   // 0.118.0: the beams' energy spread (kSpreads)
};
constexpr double kSpreads[4] = {0.0, 0.0005, 0.002, 0.010};   // 0.118.0: sigma of sqrt(s), GeV (the lab's choices of a control, not one machine's)
DiscoveryUi D;

std::string fmtNum(double v, int digits = 4) { return fmt::precision(v, digits); }

void chooseXsUnit(double maxNb, double& scale, const char*& unit) {
    if (maxNb >= 1.0) { scale = 1.0; unit = "nb"; }
    else if (maxNb >= 1e-3) { scale = 1e3; unit = "pb"; }
    else { scale = 1e6; unit = "fb"; }
}

collider::BurstInput makeBurstInput(const AppState& app, int count) {
    collider::BurstInput in;
    in.process = app.collider.process;
    in.sqrtS = app.collider.sqrtS;
    in.seed = colliderRunner().nextSeed();
    in.count = count;
    in.resolution = D.resIdx == 1 ? collider::Resolution::Measured : collider::Resolution::Ideal;
    in.B = app.collider.B;                               // 0.118.0: the tracker's resolution scales with the field
    in.nBins = 61;   // 0.106.1: odd, so sqrt(s) (the middle of the default 0.85 to 1.15 sqrt(s) range) is a bin's centre, not an edge that rounding splits
    return in;
}

collider::ScanInput makeScanInput(const AppState& app) {
    collider::ScanInput in;
    in.window = static_cast<collider::ScanWindow>(std::clamp(D.windowIdx, 0, static_cast<int>(collider::ScanWindow::Count) - 1));
    in.process = app.collider.process == collider::Process::PhiKaons && in.window != collider::ScanWindow::Phi ? collider::Process::Natural : app.collider.process;
    in.seed = colliderRunner().nextSeed();
    in.nPoints = 41;
    in.targetPeakCounts = kScanPeakCounts[std::clamp(D.batchIdx, 0, 2)];
    in.resolution = D.resIdx == 1 ? collider::Resolution::Measured : collider::Resolution::Ideal;
    in.isr = D.isr;
    in.beamSpread = kSpreads[std::clamp(D.spreadIdx, 0, 3)];
    return in;
}

// 0.106.0: the Born and ISR peak cross sections of a window (kept: the ISR sum is 2,048 Born evaluations)
// 0.123.0: worked out on a worker (the natural mix's ISR sum took 16 ms of the frame on the build machine, response.collider_isr_scan); false until it is ready
bool referencePair(collider::ScanWindow w, collider::Process pr, double& born, double& isr) {
    static int keyW = -1, keyP = -1;
    static double b = 0, i = 0;
    static std::future<std::pair<double, double>> job;
    static bool ready = false;
    if (keyW != static_cast<int>(w) || keyP != static_cast<int>(pr)) {
        if (job.valid() && job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        keyW = static_cast<int>(w); keyP = static_cast<int>(pr);
        ready = false;
        job = std::async(std::launch::async, [w, pr] {
            int id = 0;
            double M = 0, G = 0, e0 = 0, e1 = 0;
            collider::windowRange(w, id, M, G, e0, e1);
            return std::make_pair(collider::sigmaProcessNb(pr, M), collider::sigmaProcessIsrNb(pr, M));
        });
    }
    if (!ready && job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const std::pair<double, double> v = job.get();
        b = v.first; i = v.second; ready = true;
    }
    born = b; isr = i;
    return ready;
}

void drawPlotBox(ImDrawList* dl, ImVec2 p0, ImVec2 p1, const std::string& xLabel, const std::string& yLabel,
                 double xMin, double xMax, double yMin, double yMax, ImVec2& in0, ImVec2& in1) {
    // 0.106.1: the y-axis label sits in its own row above the top tick label (it overlapped it with padT = 10).
    const float padL = 54.0f, padR = 12.0f, padB = 34.0f;
    const float padT = std::max(10.0f, 1.5f * lineH(Type::Caption) + 6.0f);
    in0 = ImVec2(p0.x + padL, p0.y + padT);
    in1 = ImVec2(p1.x - padR, p1.y - padB);
    dl->AddRectFilled(p0, p1, cFace(0.35f), 6.0f);
    dl->AddRect(p0, p1, cEdge(), 6.0f);
    // grid lines & ticks
    const ImU32 gridC = cHair(), txtC = cMuted(), axisC = cText();
    for (int i = 0; i <= 4; i++) {
        const float f = static_cast<float>(i) / 4.0f;
        const float y = in1.y - f * (in1.y - in0.y);
        dl->AddLine(ImVec2(in0.x, y), ImVec2(in1.x, y), gridC, 1.0f);
        const double yv = yMin + (yMax - yMin) * static_cast<double>(f);
        const std::string yl = fmtNum(yv, 3);
        const float tw = width(Type::Caption, false, yl);
        text(dl, Type::Caption, false, ImVec2(in0.x - tw - 6.0f, y - lineH(Type::Caption) * 0.5f), txtC, yl);
    }
    // 0.107.1: as many decimals as the step needs (the J/psi window is 0.74 MeV wide: 4 significant figures printed "3.097" five times)
    const std::vector<std::string> xTicks = collider::axisTickLabels(xMin, xMax, 4);
    for (int i = 0; i <= 4; i++) {
        const float f = static_cast<float>(i) / 4.0f;
        const float x = in0.x + f * (in1.x - in0.x);
        dl->AddLine(ImVec2(x, in0.y), ImVec2(x, in1.y), gridC, 1.0f);
        const std::string& xl = xTicks[static_cast<std::size_t>(i)];
        const float tw = width(Type::Caption, false, xl);
        text(dl, Type::Caption, false, ImVec2(std::clamp(x - tw * 0.5f, p0.x + 2.0f, p1.x - tw - 2.0f), in1.y + 3.0f), txtC, xl);
    }
    dl->AddRect(in0, in1, cEdge());
    const float xlw = width(Type::Caption, false, xLabel);
    text(dl, Type::Caption, false, ImVec2((in0.x + in1.x - xlw) * 0.5f, p1.y - lineH(Type::Caption) - 2.0f), axisC, xLabel);
    text(dl, Type::Caption, false, ImVec2(p0.x + 6.0f, p0.y + 2.0f), axisC, yLabel);
}

void drawHistogramPlot(Panel& p, const collider::BurstResult& b, bool hasData) {
    const float plotH = 210.0f;
    const ImVec2 p0 = here(p);
    const ImVec2 p1(p0.x + p.w, p0.y + plotH);
    const double xMin = hasData ? b.massMin : 0.0;
    const double xMax = hasData ? b.massMax : 100.0;
    double yMax = 10.0;
    if (hasData) {
        for (std::uint32_t c : b.bins) {
            const double hi = static_cast<double>(c) + std::sqrt(static_cast<double>(c));
            yMax = std::max(yMax, hi * 1.12);
        }
    }
    ImVec2 in0, in1;
    drawPlotBox(p.dl, p0, p1, "Invariant mass M (GeV/c²)", "Counts", xMin, xMax, 0.0, yMax, in0, in1);
    if (hasData && b.nBins > 0 && xMax > xMin) {
        const float pw = in1.x - in0.x, ph = in1.y - in0.y;
        const float bw = pw / static_cast<float>(b.nBins);
        const ImU32 barFill = cAccent(0.35f), barEdge = cAccent(0.95f), errCol = cText(0.75f);
        for (int i = 0; i < b.nBins; i++) {
            const std::uint32_t cnt = b.bins[static_cast<std::size_t>(i)];
            if (cnt == 0u) continue;
            const float x0 = in0.x + static_cast<float>(i) * bw;
            const float x1 = x0 + bw;
            const float yc = in1.y - static_cast<float>(static_cast<double>(cnt) / yMax) * ph;
            p.dl->AddRectFilled(ImVec2(x0, yc), ImVec2(x1, in1.y), barFill);
            p.dl->AddRect(ImVec2(x0, yc), ImVec2(x1, in1.y), barEdge, 0.0f, 0, 1.0f);
            // Poisson error bar
            const double err = std::sqrt(static_cast<double>(cnt));
            const float yLo = in1.y - static_cast<float>(std::max(0.0, static_cast<double>(cnt) - err) / yMax) * ph;
            const float yHi = in1.y - static_cast<float>(std::min(yMax, static_cast<double>(cnt) + err) / yMax) * ph;
            const float xm = 0.5f * (x0 + x1);
            p.dl->AddLine(ImVec2(xm, yLo), ImVec2(xm, yHi), errCol, 1.2f);
        }
        if (D.showTheory && b.in.sqrtS >= xMin && b.in.sqrtS <= xMax) {
            const float xs = in0.x + static_cast<float>((b.in.sqrtS - xMin) / (xMax - xMin)) * pw;
            p.dl->AddLine(ImVec2(xs, in0.y), ImVec2(xs, in1.y), cAccent(0.9f), 1.6f);
        }
    } else {
        const std::string msg = "Press Run burst or Burst to collect events.";
        const float tw = width(Type::Caption, false, msg);
        text(p.dl, Type::Caption, false, ImVec2((in0.x + in1.x - tw) * 0.5f, (in0.y + in1.y) * 0.5f), cMuted(), msg);
    }
    p.y += plotH + 8.0f;
}

void drawScanPlot(Panel& p, const collider::ScanResult& s, bool hasData) {
    const float plotH = 210.0f;
    const ImVec2 p0 = here(p);
    const ImVec2 p1(p0.x + p.w, p0.y + plotH);
    double xMin = 80.0, xMax = 102.0, maxNb = 1.0;
    if (hasData && !s.points.empty()) {
        xMin = s.points.front().sqrtS;
        xMax = s.points.back().sqrtS;
        maxNb = 0.0;
        for (const collider::ScanPoint& pt : s.points)
            maxNb = std::max(maxNb, std::max(pt.sigmaTheoryNb, pt.sigmaMeasNb + pt.sigmaErrNb));
        if (!(maxNb > 0.0)) maxNb = 1.0;
    }
    double scale = 1.0;
    const char* unit = "nb";
    chooseXsUnit(maxNb, scale, unit);
    const double yMax = maxNb * scale * 1.12;
    ImVec2 in0, in1;
    drawPlotBox(p.dl, p0, p1, "Collision energy √s (GeV)", std::string("σ (") + unit + ")", xMin, xMax, 0.0, yMax, in0, in1);
    if (hasData && s.points.size() >= 2 && xMax > xMin) {
        const float pw = in1.x - in0.x, ph = in1.y - in0.y;
        const auto toX = [&](double e) { return in0.x + static_cast<float>((e - xMin) / (xMax - xMin)) * pw; };
        const auto toY = [&](double sigNb) { return in1.y - static_cast<float>(std::clamp(sigNb * scale / yMax, 0.0, 1.0)) * ph; };
        if (s.in.window==collider::ScanWindow::WW) {
            const float ref=toX(s.pdgMass);
            p.dl->AddLine({ref,in0.y},{ref,in1.y},cMuted(.75f));
            text(p.dl,Type::Caption,false,{ref+4,in0.y},cMuted(),"2 M_W");
        }
        if (D.showTheory) {
            const ImU32 thC = cAccent(0.95f);
            for (std::size_t i = 1; i < s.points.size(); i++) {
                p.dl->AddLine(ImVec2(toX(s.points[i - 1].sqrtS), toY(s.points[i - 1].sigmaTheoryNb)),
                              ImVec2(toX(s.points[i].sqrtS), toY(s.points[i].sigmaTheoryNb)), thC, 2.0f);
            }
        }
        const ImU32 ptC = cText(0.95f), errC = cText(0.70f);
        for (const collider::ScanPoint& pt : s.points) {
            const float x = toX(pt.sqrtS), y = toY(pt.sigmaMeasNb);
            const float yLo = toY(std::max(0.0, pt.sigmaMeasNb - pt.sigmaErrNb));
            const float yHi = toY(pt.sigmaMeasNb + pt.sigmaErrNb);
            p.dl->AddLine(ImVec2(x, yLo), ImVec2(x, yHi), errC, 1.2f);
            p.dl->AddCircleFilled(ImVec2(x, y), 2.8f, ptC);
        }
    } else {
        const std::string msg = "Press Run scan to sweep the energy window.";
        const float tw = width(Type::Caption, false, msg);
        text(p.dl, Type::Caption, false, ImVec2((in0.x + in1.x - tw) * 0.5f, (in0.y + in1.y) * 0.5f), cMuted(), msg);
    }
    p.y += plotH + 8.0f;
}

}  // namespace

bool colliderDiscoveryOpen() { return D.open; }
void colliderDiscoverySetOpen(bool on) { D.open = on; }
void colliderDiscoveryToggle() { D.open = !D.open; }

void colliderDiscoveryFireBurst(AppState& app) {
    D.open = true;
    D.mode = 0;
    if (app.collider.process==collider::Process::WW) return;
    colliderRunner().startBurst(makeBurstInput(app, kBatchSizes[std::clamp(D.batchIdx, 0, 2)]), true);
}

void colliderDiscoveryBenchStart(AppState& app) {
    D.open = true;
    D.mode = 0;
    D.batchIdx = 2;
    D.resIdx = 0;
    collider::BurstInput in = makeBurstInput(app, 10000);
    in.process = collider::Process::Natural;
    in.sqrtS = collider::mass(collider::kZ);
    colliderRunner().startBurst(in, false);
}

void colliderDiscoveryBenchScanIsr(AppState& app) {
    D.open = true;
    D.mode = 1;
    D.batchIdx = 1;
    D.windowIdx = static_cast<int>(collider::ScanWindow::Z);
    D.resIdx = 0;
    D.isr = true;
    D.spreadIdx = 0;                                                     // 0.118.0: no beam spread (response.collider_spread_scan has it)
    collider::ScanInput in = makeScanInput(app);
    in.process = collider::Process::Natural;
    colliderRunner().startScan(in);
}

// 0.118.0: the benchmark's wait: the same Z0 scan with ISR and the widest beam-energy spread the control reaches (each point a 64-node average on the card)
void colliderDiscoveryBenchScanSpread(AppState& app) {
    D.open = true;
    D.mode = 1;
    D.batchIdx = 1;
    D.windowIdx = static_cast<int>(collider::ScanWindow::Z);
    D.resIdx = 0;
    D.isr = true;
    D.spreadIdx = 3;
    collider::ScanInput in = makeScanInput(app);
    in.process = collider::Process::Natural;
    colliderRunner().startScan(in);
}

Rect colliderDiscoveryDraw(AppState& app, const app::shell::Frame& fr, const Metrics& m) {
    ColliderRunner& R = colliderRunner();
    const auto logAudit = [&] {
        char b[240];
        std::snprintf(b, sizeof b, "codisc open=%d mode=%d batch=%d win=%d res=%d theory=%d isr=%d scanisr=%d burst=%u scan=%u gpu=%d busy=%d spread=%d",
                      D.open ? 1 : 0, D.mode, D.mode ? kScanPeakCounts[D.batchIdx] : kBatchSizes[D.batchIdx], D.windowIdx, D.resIdx, D.showTheory ? 1 : 0, D.isr ? 1 : 0, R.hasScan() && R.scan().in.isr ? 1 : 0,
                      R.hasBurst() ? R.burst().total : 0u, R.hasScan() ? R.scan().totalCounts : 0u,
                      R.lastWasGpu() ? 1 : 0, R.busy() ? 1 : 0, D.spreadIdx);
        auditNote(b);
    };
    if (!D.open) { logAudit(); return Rect{0, 0, 0, 0}; }
    const double W = fr.window.w, H = fr.window.h;
    const double pw = std::min(430.0, std::max(320.0, W * 0.34));
    const double px = m.s12;
    const double py = fr.topBar.bottom() + m.s12;
    const double ph = std::max(260.0, H - py - m.toolbarH - m.s24);
    const Rect r{px, py, pw, ph};
    Panel p;
    if (beginPanel("##colliderDiscovery", r, p, Shape::Panel, true)) {
        // Title row + close icon
        const ImVec2 h0 = here(p);
        text(p.dl, Type::Title, true, h0, cText(), "Discovery Mode");
        const float cs = static_cast<float>(m.control);
        if (iconButton("collider.disc.close", ImVec2(p.origin.x + p.w - cs, h0.y - 2.0f), ImVec2(cs, cs), Icon::Close, "Close Discovery Mode")) D.open = false;
        p.y += std::max(lineH(Type::Title), cs) + static_cast<float>(m.s8);

        // Mode switch
        static const std::vector<std::string> modeLabels = {"Invariant-mass histogram", "Energy scan"};
        static const std::vector<std::string> modeNames = {"collider.disc.mode.hist", "collider.disc.mode.scan"};
        pSegmented(p, "collider.disc.mode", modeLabels, &D.mode, &modeNames);

        // Batch size
        pHeading(p, D.mode == 0 ? "Batch size (events)" : "Target events at the Born reference energy");
        static const std::vector<std::string> batchLabels = {"500", "2,000", "10,000"};
        static const std::vector<std::string> batchNames = {"collider.disc.batch.500", "collider.disc.batch.2000", "collider.disc.batch.10000"};
        static const std::vector<std::string> scanLabels = {"100", "400", "2,000"};
        pSegmented(p, "collider.disc.batch", D.mode ? scanLabels : batchLabels, &D.batchIdx, &batchNames);

        // Resonance window (Energy Scan mode)
        if (D.mode == 1) {
            pHeading(p, "Energy window");
            static const std::vector<std::string> winLabels = {"φ(1020)", "J/ψ", "Υ(1S)", "Z⁰", "W⁺W⁻"};
            static const std::vector<std::string> winNames = {"collider.disc.win.phi", "collider.disc.win.jpsi", "collider.disc.win.ups", "collider.disc.win.z", "collider.disc.win.ww"};
            pSegmented(p, "collider.disc.win", winLabels, &D.windowIdx, &winNames);
            const auto pr=app.collider.process==collider::Process::PhiKaons && D.windowIdx!=int(collider::ScanWindow::Phi) ? collider::Process::Natural : app.collider.process;
            pStat(p,"Next scan",collider::processName(pr));
            if (D.windowIdx == static_cast<int>(collider::ScanWindow::WW))   // 0.129.0
                pCaption(p, "150 to 250 GeV. The nominal W-pair threshold is twice the W mass. Each W has a finite decay width, so lighter pairs can be produced below threshold. Tree level without Coulomb or loop corrections.");
            if (pCheck(p, "collider.disc.isr", "Initial-state radiation (ISR)", &D.isr) && (R.hasScan() || R.scanning())) R.startScan(makeScanInput(app));   // live: the same scan again
            if (ImGui::IsItemHovered()) ui::SetTooltip("%s", "The beams' electrons and positrons may first shine off a photon, so they collide with less energy: the effect depends on the selected process and energy");
            // 0.118.0: the beams' energy spread: the cross section seen is the true one averaged over a Gaussian spread of sqrt(s)
            pHeading(p, "Beam energy spread σ(√s)");
            static const std::vector<std::string> spLabels = {"None", "0.5 MeV", "2 MeV", "10 MeV"};
            static const std::vector<std::string> spNames = {"collider.disc.spread.0", "collider.disc.spread.1", "collider.disc.spread.2", "collider.disc.spread.3"};
            const int before = D.spreadIdx;
            pSegmented(p, "collider.disc.spread", spLabels, &D.spreadIdx, &spNames);
            if (D.spreadIdx != before && (R.hasScan() || R.scanning())) R.startScan(makeScanInput(app));   // live: the same scan again
        }

        // Detector resolution toggle. 0.106.1: only for bursts. A scan is a cross section and has no detector in it.
        if (D.mode == 0) {
            pHeading(p, "Detector resolution");
            static const std::vector<std::string> resLabels = {"Ideal detector", "Measured resolution"};
            static const std::vector<std::string> resNames = {"collider.disc.res.ideal", "collider.disc.res.measured"};
            pSegmented(p, "collider.disc.res", resLabels, &D.resIdx, &resNames);
        }

        // Action buttons: Run burst / Run scan + Clear sample
        const float ch = static_cast<float>(m.control);
        const float gap = static_cast<float>(m.s8);
        const float halfW = (p.w - gap) * 0.5f;
        const ImVec2 bp = here(p);
        const char* runLabel = D.mode == 0 ? "Run burst" : "Run scan";
        const bool unavailable=D.mode==0 && app.collider.process==collider::Process::WW;
        ImGui::BeginDisabled(unavailable);
        if (button("collider.disc.run", bp, ImVec2(halfW, ch), runLabel, Face::Primary)) {
            if (D.mode == 0) R.startBurst(makeBurstInput(app, kBatchSizes[std::clamp(D.batchIdx, 0, 2)]), true);
            else R.startScan(makeScanInput(app));
        }
        ImGui::EndDisabled();
        if (button("collider.disc.clear", ImVec2(bp.x + halfW + gap, bp.y), ImVec2(halfW, ch), "Clear sample", Face::Quiet)) {
            if (D.mode == 0) R.clearBurst();
            else R.clearScan();
        }
        p.y += ch + gap;

        if (unavailable) pCaption(p,"Pair-mass bursts exclude W pairs. Use Energy scan for the W-pair threshold. Any sample below is from an earlier burst.");

        // Theory curve toggle + Open in Data panel
        pCheck(p, "collider.disc.theory", "Theory curve overlay", &D.showTheory);
        if (pButton(p, "collider.disc.data", "Open in Data panel", Face::Secondary)) {
            dataOpenTable(app, D.mode == 0 ? "collider_hist" : "collider_scan");
        }

        // Plot
        if (D.mode == 0) drawHistogramPlot(p, R.burst(), R.hasBurst());
        else if (R.scanning()) pCaption(p,D.isr ? "Calculating scan with ISR…" : "Calculating Born scan…");
        else drawScanPlot(p, R.scan(), R.hasScan());

        // Plain-English readout
        if (D.mode == 0) {
            if (R.hasBurst() && R.burst().total > 0) {
                const collider::BurstResult& b = R.burst();
                int peakI = 0;
                for (int i = 1; i < b.nBins; i++)
                    if (b.bins[static_cast<std::size_t>(i)] > b.bins[static_cast<std::size_t>(peakI)]) peakI = i;
                const double peakM = b.massMin + (static_cast<double>(peakI) + 0.5) / b.nBins * (b.massMax - b.massMin);
                pStat(p, "Events collected", std::to_string(b.total));
                pStat(p, "Peak bin", fmtNum(peakM, 4) + " GeV/c² (" + std::to_string(b.bins[static_cast<std::size_t>(peakI)]) + " events)");
                pStat(p, "Mean ± std", fmtNum(b.meanMass, 4) + " ± " + fmtNum(b.stdMass, 3) + " GeV/c²");
            } else {
                pStat(p, "Events collected", "0");
            }
        } else {
            if (R.scanning()) pStat(p,"Theory",D.isr ? "ISR enabled · pending" : "Born · pending");
            else if (R.hasScan() && !R.scan().points.empty()) {
                const collider::ScanResult& s = R.scan();
                std::size_t peakI = 0;
                for (std::size_t i = 1; i < s.points.size(); i++)
                    if (s.points[i].counts > s.points[peakI].counts) peakI = i;
                pStat(p, "Events collected", std::to_string(s.totalCounts) + " across " + std::to_string(s.points.size()) + " energies");
                const bool pair=s.in.window==collider::ScanWindow::WW;
                pStat(p,"Completed window",collider::scanWindowName(s.in.window));
                pStat(p,"Scanned process",collider::processName(s.in.process));
                pStat(p,collider::countLabel(s.in.window),std::to_string(s.points[peakI].counts)+" events at "+fmtNum(s.points[peakI].sqrtS,6)+" GeV");
                if (pair) {
                    pStat(p,"Nominal W-pair threshold",fmtNum(s.pdgMass,6)+" GeV");
                    pStat(p,"W mass",fmtNum(collider::mass(collider::kW),6)+" GeV/c²");
                    pStat(p,"W decay width",collider::energyText(s.pdgWidth));
                } else pStat(p,"PDG 2025","M = "+fmtNum(s.pdgMass,6)+" GeV/c², Γ = "+collider::energyText(s.pdgWidth));
                pStat(p,"Theory overlay",D.showTheory ? "Shown" : "Hidden");
                if (s.in.beamSpread>0) pStat(p,"Scan spread",collider::energyText(s.in.beamSpread));
                double born=0,isr=0;
                const auto state=collider::theoryState(s.in.isr,s.in.isr && referencePair(s.in.window,s.in.process,born,isr));
                pStat(p,"Theory",state==collider::Theory::Born ? "Born (no ISR)" : state==collider::Theory::Pending ? "ISR enabled · comparison pending…" : "With ISR");
                if (state==collider::Theory::ISR)
                    pStat(p,pair ? "ISR at W-pair threshold" : "ISR at resonance mass",
                          fmtNum(isr,4)+" nb with ISR, "+fmtNum(born,4)+" nb without (zero spread)");
            } else {
                pStat(p, "Events collected", "0");
            }
        }
        pStat(p, "Compute path", R.busy() ? std::string("Running…") : (R.lastWasGpu() ? std::string("GPU (Vulkan compute)") : std::string("CPU fallback")));

        // Honest limits
        pHeading(p, "Model limits");
        pCaption(p, "Lowest-order e⁺e⁻ physics with PDG 2025 masses and widths and the running of α (vacuum polarisation, PDG 2025 Review 10). "
                    "In μ⁺μ⁻ the J/ψ and Υ(1S) interfere with the photon (a dip just below each peak); the φ's kaon widths grow as p³ (P wave).");
        pCaption(p, "ISR (energy scans): the leading-log radiator to first order (Kuraev and Fadin 1985, as written by Benayoun et al. 1999), with the photon taking at most 75 % of one beam's energy (37.5 % of √s, so √s′ ≥ √s / 2). "
                    "No second-order terms and no pair emission. The histogram's events are made without ISR.");
        pCaption(p, "Beam energy spread (energy scans): the cross section averaged over a Gaussian spread of √s of the chosen width. The widths offered are the lab's choices, not one machine's. "
                    "A narrow peak is lowered and widened; its area stays the same.");
        pCaption(p, "The J/ψ and Υ(1S) → e⁺e⁻ peaks and φ(1020) → kaons are added to the background without their interference with it.");
        pCaption(p, "Natural mix: the lab's own processes, in proportion to their cross sections: μ, τ and γ pairs, Bhabha scattering (|cos θ| ≤ 0.95), quark jets (u d s c b), "
                    "invisible ν pairs at the Z, resonances and W pairs. Pair-mass histograms exclude W pairs. Higgs production is omitted. τ decays are unpolarised and τ⁺ and τ⁻ decay independently (no spin correlations).");
        pCaption(p, "Measured resolution is an illustrative model with the lab's own numbers, not measured data and not a Geant4 detector simulation: σ(p)/p = √((0.0005 pT)² + 0.015²) × (2 T / B), "
                    "photons σ(E)/E = √(0.05²/E + 0.01²), neutral hadrons √(0.5²/E + 0.03²), and the direction σ(θ) = σ(φ) = 1 mrad (pT and E in GeV). "
                    "Real detectors differ: PDG 2025 Review 35 lists each experiment's own resolution.");

        endPanel(p);
    }
    logAudit();
    return r;
}

}  // namespace ui
