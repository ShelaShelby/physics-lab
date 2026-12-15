// 0.105.0: Collider Lab Discovery Mode GPU job packing and unpacking (collider/discovery.h <-> render/collider_card.h).
// Header only: used by ui/collider_runner.cpp (start-up check and live runs) and tests/vk_compare.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "collider/discovery.h"
#include "collider/pdg.h"
#include "collider/ww.h"
#include "render/collider_card.h"

namespace collider {

inline render::ColliderJob gpuBurstJobOf(const BurstInput& in) {
    render::ColliderJob j;
    j.mode = 0;
    j.count = std::max(0, in.count);
    j.process = static_cast<int>(in.process);
    j.resMode = in.resolution == Resolution::Measured ? 1 : 0;
    j.nBins = std::max(4, std::min(512, in.nBins));
    j.seedLo = static_cast<std::uint32_t>(in.seed & 0xFFFFFFFFull);
    j.seedHi = static_cast<std::uint32_t>((in.seed >> 32) & 0xFFFFFFFFull);
    j.sqrtS = static_cast<float>(in.sqrtS);
    j.deltaPhi = static_cast<float>(in.sqrtS - mass(kPhi));
    j.deltaJpsi = static_cast<float>(in.sqrtS - mass(kJpsi));
    j.deltaUps = static_cast<float>(in.sqrtS - mass(kUpsilon));
    j.deltaZ = static_cast<float>(in.sqrtS - mass(kZ));
    double mMin = in.massMin, mMax = in.massMax;
    if (!(mMax > mMin)) defaultMassRange(in.process, in.sqrtS, mMin, mMax);
    j.massMin = static_cast<float>(mMin);
    j.massMax = static_cast<float>(mMax);
    j.trackA = static_cast<float>(in.resParams.trackA);
    j.trackB = static_cast<float>(in.resParams.trackB);
    j.calStoch = static_cast<float>(in.resParams.calStoch);
    j.calConst = static_cast<float>(in.resParams.calConst);
    j.B = static_cast<float>(in.B);                          // 0.118.0: the field, the HCAL and the direction's terms
    j.bRef = static_cast<float>(in.resParams.bRef);
    j.hadStoch = static_cast<float>(in.resParams.hadStoch);
    j.hadConst = static_cast<float>(in.resParams.hadConst);
    j.sigTheta = static_cast<float>(in.resParams.sigTheta);
    j.sigPhi = static_cast<float>(in.resParams.sigPhi);
    j.rhoMax = static_cast<float>(rhoShapeMax());
    j.bhabhaMax = static_cast<float>(bhabhaBound(in.sqrtS));   // 0.129.0
    return j;
}

inline BurstResult burstOfCard(const BurstInput& in, const render::ColliderOut& o) {
    BurstResult out;
    out.in = in;
    out.nBins = std::max(4, std::min(512, in.nBins));
    if (in.massMax > in.massMin) { out.massMin = in.massMin; out.massMax = in.massMax; }
    else defaultMassRange(in.process, in.sqrtS, out.massMin, out.massMax);
    out.bins.assign(static_cast<std::size_t>(out.nBins), 0u);
    const std::size_t needU = static_cast<std::size_t>(out.nBins) + 16u;   // 0.118.0: 13 channels
    if (o.u32.size() >= needU) {
        for (int i = 0; i < out.nBins; i++) out.bins[static_cast<std::size_t>(i)] = o.u32[static_cast<std::size_t>(i)];
        out.underflow = o.u32[static_cast<std::size_t>(out.nBins)];
        out.overflow = o.u32[static_cast<std::size_t>(out.nBins + 1)];
        out.total = o.u32[static_cast<std::size_t>(out.nBins + 2)];
        for (int c = 0; c < static_cast<int>(Channel::Count) && c < 13; c++)
            out.channelCounts[c] = o.u32[static_cast<std::size_t>(out.nBins + 3 + c)];
    }
    const std::size_t n = std::min(o.f32.size(), static_cast<std::size_t>(std::max(0, in.count)));
    std::uint32_t valid = 0;
    for (std::size_t i = 0; i < n; i++) {
        const float v = o.f32[i];
        if (v >= 0.0f && std::isfinite(v)) {
            const double m = static_cast<double>(v);
            valid++;
            const double delta = m - out.meanMass;
            out.meanMass += delta / static_cast<double>(valid);
            out.m2 += delta * (m - out.meanMass);
        }
    }
    if (valid > 0) {
        out.stdMass = std::sqrt(std::max(0.0, out.m2 / static_cast<double>(valid)));
    }
    out.usedGpu = true;
    return out;
}

inline render::ColliderJob gpuScanJobOf(const ScanInput& in, double& outLumiNbInv) {
    render::ColliderJob j;
    j.mode = 1;
    const int nPts = std::max(5, std::min(256, in.nPoints));
    j.count = nPts;
    j.process = static_cast<int>(in.process);
    j.resMode = in.resolution == Resolution::Measured ? 1 : 0;
    j.scanRes = static_cast<int>(in.window);
    j.seedLo = static_cast<std::uint32_t>(in.seed & 0xFFFFFFFFull);
    j.seedHi = static_cast<std::uint32_t>((in.seed >> 32) & 0xFFFFFFFFull);
    int pdgId = 0;
    double M = 0.0, G = 0.0, eMin = 0.0, eMax = 0.0;
    windowRange(in.window, pdgId, M, G, eMin, eMax);
    const double peakSig = sigmaProcessNb(in.process, M);
    const int target = std::max(10, in.targetPeakCounts);
    outLumiNbInv = peakSig > 0.0 ? static_cast<double>(target) / peakSig : 1.0;
    j.lumiNbInv = static_cast<float>(outLumiNbInv);
    j.isr = in.isr ? 1 : 0;
    j.sqrtS = static_cast<float>(M);
    j.rhoMax = static_cast<float>(rhoShapeMax());
    if (in.beamSpread > 0.0) {                               // 0.118.0: the beams' energy spread (discovery.h spreadConvolve): one workgroup per point
        j.mode = 3;
        j.spread = static_cast<float>(in.beamSpread);
        j.winM = static_cast<float>(M);
        j.winG = static_cast<float>(G);
    }
    j.deltas.resize(static_cast<std::size_t>(nPts));
    for (int i = 0; i < nPts; i++) {
        const double f = static_cast<double>(i) / static_cast<double>(nPts - 1);
        const double E = eMin + (eMax - eMin) * f;
        j.deltas[static_cast<std::size_t>(i)] = static_cast<float>(E - M);   // double subtraction before float cast: < 5e-7 rel error on Upsilon(1S)
    }
    j.wwOff = nPts;                                          // 0.129.0: the W-pair table after the energies (the GPU reads it as sigmaWW does)
    for (const double v : wwTable()) j.deltas.push_back(static_cast<float>(v));
    return j;
}

inline ScanResult scanOfCard(const ScanInput& in, double lumiNbInv, const render::ColliderOut& o) {
    ScanResult out;
    out.in = in;
    double eMin = 0.0, eMax = 0.0;
    windowRange(in.window, out.resonanceId, out.pdgMass, out.pdgWidth, eMin, eMax);
    out.lumiNbInv = lumiNbInv;
    const int nPts = std::max(5, std::min(256, in.nPoints));
    out.points.resize(static_cast<std::size_t>(nPts));
    for (int i = 0; i < nPts; i++) {
        const double f = static_cast<double>(i) / static_cast<double>(nPts - 1);
        ScanPoint pt;
        pt.sqrtS = eMin + (eMax - eMin) * f;
        pt.sigmaTheoryNb = static_cast<std::size_t>(i) < o.f32.size() ? static_cast<double>(o.f32[static_cast<std::size_t>(i)]) : 0.0;
        pt.counts = static_cast<std::size_t>(i) < o.u32.size() ? o.u32[static_cast<std::size_t>(i)] : 0u;
        pt.sigmaMeasNb = static_cast<double>(pt.counts) / lumiNbInv;
        pt.sigmaErrNb = std::sqrt(std::max(1.0, static_cast<double>(pt.counts))) / lumiNbInv;
        out.points[static_cast<std::size_t>(i)] = pt;
        out.totalCounts += pt.counts;
    }
    out.usedGpu = true;
    return out;
}

}  // namespace collider
