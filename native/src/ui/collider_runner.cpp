// 0.105.0: see collider_runner.h.
#include "ui/collider_runner.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "app/gpu_guard.h"
#include "collider/discovery_gpu.h"
#include "collider/pdg.h"

namespace ui {

namespace {

render::Renderer2D* g_renderer = nullptr;
double nowS() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double limitS() {
    static const double s = [] { const char* e = std::getenv("PL_COLLIDER_CARDLIMIT"); const double v = e ? std::atof(e) : 0.0; return v > 0.0 ? v : 10.0; }();
    return s;
}
std::string msText(const char* what, double s) { char b[96]; std::snprintf(b, sizeof b, "%s after %.0f ms", what, 1000.0 * s); return b; }

struct GuardSteps : render::KerrSteps {
    void begin(const std::string& step) override { app::gpuVkColliderGuard().begin(step); }
    void end(const std::string& step, const std::string& result) override { app::gpuVkColliderGuard().end(step, result); }
};

}  // namespace

void colliderSetRenderer(render::Renderer2D* r) { g_renderer = r; }

ColliderRunner& colliderRunner() { static ColliderRunner r; return r; }

void ColliderRunner::off(const std::string& why) {
    state_ = -1;
    why_ = why;
    if (g_renderer) g_renderer->colliderCard().setReady(false);
    std::printf("PLCOLLIDERCARD state=-1 why=%s\n", why.c_str());
    std::fflush(stdout);
}

std::string ColliderRunner::pathText(bool computeOk) const {
    const std::string what = "Collider Discovery bursts & scans: ";
    if (!computeOk || !g_renderer) return what + "the processor (no Vulkan compute on this PC)";
    if (state_ == 1) return what + "the graphics card (start-up check passed: " + check_ + ")";
    if (state_ == -1) return what + "the processor, because " + why_;
    return what + "the graphics card once its start-up check has passed";
}

void ColliderRunner::advance() {
    if (!g_renderer) return;
    render::Renderer2D& R = *g_renderer;
    render::ColliderCard& C = R.colliderCard();
    app::GpuGuard& G = app::gpuVkColliderGuard();
    if (gen_ != G.generation()) {
        gen_ = G.generation();
        if (state_ == -1) { state_ = 0; step_ = 0; why_.clear(); firstUse_ = firstDone_ = false; }
    }
    const double now = nowS();
    if (state_ == 0) {
        if (!R.computeShaders()) { off(R.vulkan() ? "this Vulkan start has no compute programs on the card (or PL_NO_COMPUTE is set)" : "no Vulkan renderer"); return; }
        if (G.started() && !G.allowed()) { off(G.offText().empty() ? std::string("its guard switched it off") : G.offText()); return; }
        if (!G.hold()) return;
        state_ = 2; step_ = 0;
    }
    if (state_ == 1) {
        if (firstUse_ && !firstDone_ && now - stepAt_ > limitS()) {
            G.timedOut("the collider discovery shader's first full use");
            C.setReady(false);
            off("a step of the collider discovery shader did not finish in time (the first full use)");
        }
        return;
    }
    if (state_ != 2) return;
    const std::string small = "the collider discovery shader's first small run", checkName = "the collider discovery shader's check";
    if (step_ == 0) {
        static GuardSteps steps;
        std::string why;
        if (!C.build(&steps, why)) { G.finished(false, why); off(why); return; }
        step_ = 1;
        return;
    }
    if (step_ == 1) {
        G.begin(small);
        checkScanIn_ = collider::ScanInput{};
        checkScanIn_.window = collider::ScanWindow::Upsilon;
        checkScanIn_.process = collider::Process::Natural;
        checkScanIn_.nPoints = 21;
        checkScanIn_.targetPeakCounts = 200;
        checkScanIn_.seed = 7;
        checkScanRef_ = collider::runScanCpu(checkScanIn_);
        checkBurstIn_ = collider::BurstInput{};
        checkBurstIn_.process = collider::Process::MuMu;
        checkBurstIn_.sqrtS = collider::mass(collider::kZ);
        checkBurstIn_.count = 256;
        checkBurstIn_.resolution = collider::Resolution::Ideal;
        checkBurstIn_.seed = 7;
        checkBurstRef_ = collider::runBurstCpu(checkBurstIn_);
        checkJobs_[0] = C.begin(collider::gpuScanJobOf(checkScanIn_, checkScanLumi_));
        if (!checkJobs_[0]) { G.end(small, "could not be started"); G.finished(false, "the card's first small run could not be started"); off("the card's first small run could not be started"); return; }
        stepAt_ = now; step_ = 2;
        return;
    }
    if (step_ == 2) {
        render::ColliderOut o;
        const render::JobState st = C.poll(checkJobs_[0], o);
        if (st == render::JobState::Pending) {
            if (now - stepAt_ > limitS()) { G.timedOut(small); off("a step of the collider discovery shader did not finish in time (the first small run)"); }
            return;
        }
        if (st == render::JobState::Failed) { G.end(small, "FAILED (the card's fence)"); G.finished(false, "the card's first small run failed"); off("the card's first small run failed"); return; }
        G.end(small, msText("read back", now - stepAt_));
        G.begin(checkName);
        allOk_ = true; doneJobs_ = 0; check_.clear(); why_.clear();
        checkJobs_[0] = C.begin(collider::gpuScanJobOf(checkScanIn_, checkScanLumi_));
        checkJobs_[1] = C.begin(collider::gpuBurstJobOf(checkBurstIn_));
        if (!checkJobs_[0] || !checkJobs_[1]) {
            if (checkJobs_[0]) C.cancel(checkJobs_[0]);
            if (checkJobs_[1]) C.cancel(checkJobs_[1]);
            G.end(checkName, "could not be started"); G.finished(false, "the card's check could not be started"); off("the card's check could not be started"); return;
        }
        stepAt_ = now; step_ = 3;
        return;
    }
    if (step_ == 3) {
        static bool got[2];
        static double worstRel = 0.0;
        static std::uint32_t burstTotal = 0;
        if (doneJobs_ == 0) { got[0] = got[1] = false; worstRel = 0.0; burstTotal = 0; }
        for (int k = 0; k < 2; k++) {
            if (got[k]) continue;
            render::ColliderOut o;
            const render::JobState st = C.poll(checkJobs_[k], o);
            if (st == render::JobState::Pending) continue;
            got[k] = true; doneJobs_++;
            if (st == render::JobState::Failed) { allOk_ = false; why_ = "a batch failed on the card"; continue; }
            if (k == 0) {
                const collider::ScanResult g = collider::scanOfCard(checkScanIn_, checkScanLumi_, o);
                for (std::size_t i = 0; i < g.points.size() && i < checkScanRef_.points.size(); i++) {
                    const double ref = checkScanRef_.points[i].sigmaTheoryNb;
                    const double gotV = g.points[i].sigmaTheoryNb;
                    const double err = ref > 0.0 ? std::fabs(gotV - ref) / ref : std::fabs(gotV);
                    worstRel = std::max(worstRel, err);
                }
                if (!(worstRel < 1e-4)) { allOk_ = false; why_ = "Upsilon(1S) scan cross-section differed from CPU reference"; }
            } else {
                const collider::BurstResult g = collider::burstOfCard(checkBurstIn_, o);
                burstTotal = g.total;
                // 0.106.1: each event's pair at sqrt(s) within 1e-5; up to 3 of the 256 may lie below it (a muon decayed in flight, about 2e-5 of them, as on the CPU)
                int atS = 0;
                for (std::size_t i = 0; i < o.f32.size() && i < static_cast<std::size_t>(checkBurstIn_.count); i++)
                    if (std::fabs(static_cast<double>(o.f32[i]) - checkBurstIn_.sqrtS) < 1e-5 * checkBurstIn_.sqrtS) atS++;
                const bool ok = g.total == static_cast<std::uint32_t>(checkBurstIn_.count) && atS >= checkBurstIn_.count - 3;
                if (!ok) { allOk_ = false; why_ = "ideal Z0 burst mass differed from CPU reference"; }
            }
        }
        if (doneJobs_ < 2) {
            if (now - stepAt_ > limitS()) { G.timedOut(checkName); off("a step of the collider discovery shader did not finish in time (the check)"); }
            return;
        }
        char b[240];
        std::snprintf(b, sizeof b, "Upsilon(1S) scan worst rel err %.2e (< 1e-4), ideal Z0 burst %u/%d events", worstRel, burstTotal, checkBurstIn_.count);
        check_ = b;
        G.end(checkName, msText(allOk_ ? "passed" : "FAILED", now - stepAt_) + ": " + b);
        if (!allOk_) { G.finished(false, why_); off(why_); return; }
        state_ = 1;
        C.setReady(true);
        G.rest();
        std::printf("PLCOLLIDERCARD state=1 check=%s\n", b);
        std::fflush(stdout);
    }
}

void ColliderRunner::finishBurst(collider::BurstResult&& res) {
    lastGpu_ = res.usedGpu;
    if (gpuAccum_ && hasBurst_) collider::mergeBurst(burst_, res);
    else burst_ = std::move(res);
    hasBurst_ = true;
    dataGen_++;
}

void ColliderRunner::finishScan(collider::ScanResult&& res) {
    lastGpu_ = res.usedGpu;
    scan_ = std::move(res);
    hasScan_ = true;
    dataGen_++;
}

void ColliderRunner::startBurst(const collider::BurstInput& in, bool accumulate) {
    advance();
    if (gpuJob_ && g_renderer) { g_renderer->colliderCard().cancel(gpuJob_); gpuJob_ = 0; }
    if (g_renderer && state_ == 1 && g_renderer->colliderCard().ready() && app::gpuVkColliderGuard().hold()) {
        app::GpuGuard& G = app::gpuVkColliderGuard();
        if (!firstUse_) { G.begin("the collider discovery shader's first full use"); firstUse_ = true; stepAt_ = nowS(); }
        gpuJob_ = g_renderer->colliderCard().begin(collider::gpuBurstJobOf(in));
        if (gpuJob_) { gpuJobMode_ = 0; gpuAccum_ = accumulate; gpuBurstIn_ = in; return; }
    }
    if (cpuBurst_.valid() || cpuScan_.valid()) return;
    cpuAccum_ = accumulate;
    cpuBurst_ = std::async(std::launch::async, [in] { return collider::runBurstCpu(in); });
}

void ColliderRunner::startScan(const collider::ScanInput& in) {
    if (cpuScan_.valid() || cpuBurst_.valid()) { queuedScan_=in; queued_=true; return; }
    advance();
    if (gpuJob_ && g_renderer) { g_renderer->colliderCard().cancel(gpuJob_); gpuJob_ = 0; }
    if (g_renderer && state_ == 1 && g_renderer->colliderCard().ready() && app::gpuVkColliderGuard().hold()) {
        app::GpuGuard& G = app::gpuVkColliderGuard();
        if (!firstUse_) { G.begin("the collider discovery shader's first full use"); firstUse_ = true; stepAt_ = nowS(); }
        double lumi = 1.0;
        gpuJob_ = g_renderer->colliderCard().begin(collider::gpuScanJobOf(in, lumi));
        if (gpuJob_) { gpuJobMode_ = 1; gpuScanIn_ = in; gpuScanLumi_ = lumi; return; }
    }
    if (cpuBurst_.valid() || cpuScan_.valid()) return;
    cpuScan_ = std::async(std::launch::async, [in] { return collider::runScanCpu(in); });
}

void ColliderRunner::clearBurst() {
    burst_ = collider::BurstResult{};
    hasBurst_ = false;
    dataGen_++;
}

void ColliderRunner::clearScan() {
    queued_=false;
    scan_ = collider::ScanResult{};
    hasScan_ = false;
    dataGen_++;
}

void ColliderRunner::poll(bool labOpen) {
    if (labOpen || state_ != 0) advance();
    if (gpuJob_ && g_renderer) {
        render::ColliderOut o;
        const render::JobState st = g_renderer->colliderCard().poll(gpuJob_, o);
        if (st == render::JobState::Done) {
            gpuJob_ = 0;
            if (firstUse_ && !firstDone_) {
                firstDone_ = true;
                app::GpuGuard& G = app::gpuVkColliderGuard();
                G.end("the collider discovery shader's first full use", msText("done", nowS() - stepAt_));
                G.finished(true);
            }
            if (gpuJobMode_ == 0) finishBurst(collider::burstOfCard(gpuBurstIn_, o));
            else finishScan(collider::scanOfCard(gpuScanIn_, gpuScanLumi_, o));
        } else if (st == render::JobState::Failed) {
            gpuJob_ = 0;
            if (gpuJobMode_ == 0) {
                cpuAccum_ = gpuAccum_;
                cpuBurst_ = std::async(std::launch::async, [in = gpuBurstIn_] { return collider::runBurstCpu(in); });
            } else {
                cpuScan_ = std::async(std::launch::async, [in = gpuScanIn_] { return collider::runScanCpu(in); });
            }
        }
    }
    if (cpuBurst_.valid() && cpuBurst_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        gpuAccum_ = cpuAccum_;
        finishBurst(cpuBurst_.get());
    }
    if (cpuScan_.valid() && cpuScan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto result=cpuScan_.get();
        if (!queued_) finishScan(std::move(result));
    }
    if (queued_ && !cpuScan_.valid() && !cpuBurst_.valid()) {
        queued_=false;
        startScan(queuedScan_);
    }
}

}  // namespace ui
