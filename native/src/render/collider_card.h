// 0.105.0: the Collider Lab's Discovery Mode on the graphics card (single precision with shifted-energy Breit-Wigner;
// Vulkan: render/vk_card.cpp): batch event generation + invariant-mass histogram binning and resonance energy scans
// by one compute shader (shaders.h kColliderCS). Made step by step under its own guard (app/gpu_guard.h gpuVkColliderGuard;
// ui/collider_runner.cpp): compile, link, a small run checked against the double-precision CPU reference
// (collider/discovery.h), then live bursts and scans. Nothing here waits for the card in a frame: begin starts a batch,
// poll asks later.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "kerr_compute.h"
#include "outline_compute.h"

namespace render {

struct ColliderJob {
    int mode = 0;                                // 0: burst histogram, 1: energy scan, 2 (0.106.1, tests only): the burst's first fermion cos theta per event in f32,
                                                 // 3 (0.118.0): energy scan with the beams' energy spread (one workgroup of kSpreadNodes threads per point)
    int count = 0;                               // events (mode 0) or energy points (modes 1, 3)
    int process = 0;                             // collider::Process
    int resMode = 0;                             // 0: Ideal, 1: Measured
    int nBins = 60;                              // histogram bins (mode 0)
    int scanRes = 3;                             // collider::ScanWindow (mode 1)
    std::uint32_t seedLo = 1u, seedHi = 0u;
    float sqrtS = 91.1880f;
    float deltaPhi = 0.0f, deltaJpsi = 0.0f, deltaUps = 0.0f, deltaZ = 0.0f;   // double(sqrtS - M_res) for float-safe narrow BW
    float massMin = 0.0f, massMax = 100.0f;
    float trackA = 0.0005f, trackB = 0.015f, calStoch = 0.05f, calConst = 0.01f;
    float lumiNbInv = 1.0f;                      // integrated luminosity per point, nb^-1 (mode 1)
    int isr = 0;                                 // 0.106.0: mode 1 with initial-state radiation (collider/discovery.h isrConvolve)
    float B = 2.0f, bRef = 2.0f;                 // 0.118.0: the field and the field the tracker terms are quoted at, T
    float hadStoch = 0.5f, hadConst = 0.03f;     // 0.118.0: HCAL terms (neutral hadrons)
    float sigTheta = 0.001f, sigPhi = 0.001f;    // 0.118.0: the measured direction's errors, rad
    float spread = 0.0f;                         // 0.118.0: mode 3: the beams' spread of sqrt(s), GeV
    float winM = 0.0f, winG = 1.0f;              // 0.118.0: mode 3: the window's resonance mass and width (collider/discovery.h spreadNode)
    float rhoMax = 1.0f;                         // 0.118.0: collider/ee_sim.h rhoShapeMax
    std::vector<float> deltas;                   // modes 1, 3: double(E_i - M_res) per energy point (0.129.0: then the W-pair table, from wwOff)
    float bhabhaMax = 0.0f;                      // 0.129.0: collider/ee_sim.h bhabhaBound at sqrtS (mode 0, 2)
    int wwOff = -1;                              // 0.129.0: where collider/ww.h wwTable starts in deltas; -1: none
};

struct ColliderOut {
    std::vector<std::uint32_t> u32;              // mode 0: [bins..., underflow, overflow, total, ch0..ch12]; modes 1, 3: [counts...]
    std::vector<float> f32;                      // mode 0: [per-event pair mass...]; modes 1, 3: [sigmaTheoryNb...]
};

std::string colliderShaderId();                  // "collider <hash>": what its guard keeps

class ColliderCard {
public:
    virtual ~ColliderCard() {}
    virtual bool build(KerrSteps* steps, std::string& why) = 0;
    virtual bool built() const = 0;
    virtual void reset() = 0;
    bool ready() const { return ready_ && built(); }
    void setReady(bool on) { ready_ = on; }
    virtual int begin(const ColliderJob& j) = 0;
    virtual JobState poll(int job, ColliderOut& out) = 0;
    virtual void cancel(int job) = 0;
protected:
    bool ready_ = false;
};

class ColliderCardNone : public ColliderCard {
public:
    bool build(KerrSteps*, std::string& why) override { why = "the graphics card's programs are not available on this start"; return false; }
    bool built() const override { return false; }
    void reset() override { ready_ = false; }
    int begin(const ColliderJob&) override { return 0; }
    JobState poll(int, ColliderOut&) override { return JobState::Failed; }
    void cancel(int) override {}
};

}  // namespace render
