// 0.105.0: who runs Collider Lab Discovery Mode bursts and energy scans.
// The graphics card (render/collider_card.h) once its start-up check against the double-precision CPU reference
// (collider/discovery.h) has passed, under its own guard (app/gpu_guard.h gpuVkColliderGuard); otherwise (no Vulkan
// compute, PL_NO_COMPUTE, the guard, or while the check is under way) the CPU reference on a worker thread so the
// frame never blocks.
#pragma once

#include <cstdint>
#include <future>
#include <string>

#include "collider/discovery.h"
#include "render/renderer2d.h"

namespace ui {

void colliderSetRenderer(render::Renderer2D* r);

class ColliderRunner {
public:
    void startBurst(const collider::BurstInput& in, bool accumulate);
    void startScan(const collider::ScanInput& in);
    void clearBurst();
    void clearScan();
    void poll(bool labOpen);                             // called once per frame; 0.111.0: its program is made once its lab is open (0.4 s after an update)

    bool busy() const { return gpuJob_ != 0 || cpuBurst_.valid() || cpuScan_.valid(); }
    bool stepping() const { return state_ == 2; }
    bool lastWasGpu() const { return lastGpu_; }
    int state() const { return state_ == 1 ? 1 : state_ == -1 ? -1 : 0; }
    std::string pathText(bool computeOk) const;

    bool hasBurst() const { return hasBurst_; }
    bool scanning() const { return queued_ || cpuScan_.valid() || (gpuJob_ && gpuJobMode_==1); }
    bool hasScan() const { return hasScan_; }
    const collider::BurstResult& burst() const { return burst_; }
    const collider::ScanResult& scan() const { return scan_; }
    std::uint64_t dataGen() const { return dataGen_; }
    std::uint64_t nextSeed() { return ++seedCounter_; }

private:
    void advance();
    void off(const std::string& why);
    void finishBurst(collider::BurstResult&& res);
    void finishScan(collider::ScanResult&& res);

    int state_ = 0;                                      // 0 waiting, 2 start-up check, 1 ready, -1 off
    int step_ = 0, gen_ = -1;
    double stepAt_ = 0.0;
    bool firstUse_ = false, firstDone_ = false;
    int checkJobs_[2] = {0, 0}, doneJobs_ = 0;
    bool allOk_ = true;
    std::string why_, check_;
    collider::ScanInput checkScanIn_;
    collider::ScanResult checkScanRef_;
    double checkScanLumi_ = 1.0;
    collider::BurstInput checkBurstIn_;
    collider::BurstResult checkBurstRef_;

    bool queued_=false;
    collider::ScanInput queuedScan_;
    int gpuJob_ = 0;
    int gpuJobMode_ = 0;                                 // 0 burst, 1 scan
    bool gpuAccum_ = true;
    collider::BurstInput gpuBurstIn_;
    collider::ScanInput gpuScanIn_;
    double gpuScanLumi_ = 1.0;

    std::future<collider::BurstResult> cpuBurst_;
    bool cpuAccum_ = true;
    std::future<collider::ScanResult> cpuScan_;

    collider::BurstResult burst_;
    collider::ScanResult scan_;
    bool hasBurst_ = false, hasScan_ = false;
    bool lastGpu_ = false;
    std::uint64_t dataGen_ = 0;
    std::uint64_t seedCounter_ = 100;
};

ColliderRunner& colliderRunner();

}  // namespace ui
