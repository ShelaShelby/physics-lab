// The Black Hole Lab's GPU programs on Vulkan (render/vk_blackhole.h has the how).
#include "app/frame_cost.h"
#include "render/vk_blackhole.h"

#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <shared_mutex>

#include "app/gpu_guard.h"
#include "app/gpu_helper.h"
#include "render/vk_helper.h"
#include "shaders.h"

#include "r2d_cmp_vert.h"
#include "r2d_cmp_frag.h"
#include "r2d_lens_frag.h"
#include "r2d_kerr_frag.h"
#include "r2d_skytiny_frag.h"
#include "r2d_skymath_frag.h"
#include "r2d_sky_frag.h"
#include "r2d_skystop1.h"
#include "r2d_skystop2.h"
#include "r2d_skystop3.h"
#include "r2d_skystop4.h"
#include "r2d_skystop5.h"
#include "r2d_sky1loop.h"
#include "r2d_maxdown_frag.h"
#include "r2d_expsum_frag.h"
#include "r2d_glaredown_frag.h"
#include "r2d_glareadd_frag.h"
#include "r2d_glarefine_frag.h"
#include "r2d_glaregeo_frag.h"
#include "r2d_glarelevel_frag.h"
#include "r2d_glaresum_frag.h"
#include "r2d_kerrtable_comp.h"
#include "r2d_skypop_frag.h"
#include "r2d_skypop1loop.h"
#include "r2d_skyshade_frag.h"

namespace render {

namespace {
double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Code { const std::uint32_t* w; std::size_t bytes; };
// 0.100.0: on a processor's software Vulkan (lavapipe, VK_PHYSICAL_DEVICE_TYPE_CPU) the sky pass keeps its one loop over the 20 sets (r2d_sky1loop).
// The five loops (cmake/extract_glsl.cmake) cut a graphics card's registers (the owner's RX 9060 XT: 256 to 183, a third faster), but they are a 400 KB
// shader that LLVM compiles at every fresh start, and the GitHub runners' software Vulkan has no registers to save. The same sets in the same order
std::atomic<bool> g_cpuDevice{false};
Code codeOf(int p) {
    switch (p) {
    case VkBlackHole::pLens: return {k_r2d_lens_frag, sizeof k_r2d_lens_frag};
    case VkBlackHole::pKerr: return {k_r2d_kerr_frag, sizeof k_r2d_kerr_frag};
    case VkBlackHole::pSkyTiny: return {k_r2d_skytiny_frag, sizeof k_r2d_skytiny_frag};
    case VkBlackHole::pSkyMath: return {k_r2d_skymath_frag, sizeof k_r2d_skymath_frag};
    case VkBlackHole::pSky: {                                          // 0.95.0: PL_BH_SKYSTOP 1..5, the split's cut-down shaders (tests only)
        static const char* stop = std::getenv("PL_BH_SKYSTOP");
        const int k = stop ? std::atoi(stop) : 0;
        if (k == 1) return {k_r2d_skystop1, sizeof k_r2d_skystop1};
        if (k == 2) return {k_r2d_skystop2, sizeof k_r2d_skystop2};
        if (k == 3) return {k_r2d_skystop3, sizeof k_r2d_skystop3};
        if (k == 4) return {k_r2d_skystop4, sizeof k_r2d_skystop4};
        if (k == 5) return {k_r2d_skystop5, sizeof k_r2d_skystop5};
        static const bool oneLoop = std::getenv("PL_BH_SKY1LOOP") != nullptr;   // 0.100.3: the processor's one-loop shader on a graphics card (tests only)
        if (g_cpuDevice.load() || oneLoop) return {k_r2d_sky1loop, sizeof k_r2d_sky1loop};
        return {k_r2d_sky_frag, sizeof k_r2d_sky_frag}; }
    case VkBlackHole::pMaxDown: return {k_r2d_maxdown_frag, sizeof k_r2d_maxdown_frag};
    case VkBlackHole::pExpSum: return {k_r2d_expsum_frag, sizeof k_r2d_expsum_frag};
    case VkBlackHole::pGlareDown: return {k_r2d_glaredown_frag, sizeof k_r2d_glaredown_frag};
    case VkBlackHole::pGlareAdd: return {k_r2d_glareadd_frag, sizeof k_r2d_glareadd_frag};
    case VkBlackHole::pGlareLevel: return {k_r2d_glarelevel_frag, sizeof k_r2d_glarelevel_frag};
    case VkBlackHole::pGlareSum: return {k_r2d_glaresum_frag, sizeof k_r2d_glaresum_frag};
    case VkBlackHole::pGlareFine: return {k_r2d_glarefine_frag, sizeof k_r2d_glarefine_frag};
    case VkBlackHole::pGlareGeo: return {k_r2d_glaregeo_frag, sizeof k_r2d_glaregeo_frag};
    case VkBlackHole::pSkyPop: {                                       // 0.127.0: as pSky: the one loop on a processor's software Vulkan (the same ray as its sky pass)
        static const bool oneLoop = std::getenv("PL_BH_SKY1LOOP") != nullptr;
        if (g_cpuDevice.load() || oneLoop) return {k_r2d_skypop1loop, sizeof k_r2d_skypop1loop};
        return {k_r2d_skypop_frag, sizeof k_r2d_skypop_frag}; }
    case VkBlackHole::pSkyShade: return {k_r2d_skyshade_frag, sizeof k_r2d_skyshade_frag};
    default: return {k_r2d_cmp_frag, sizeof k_r2d_cmp_frag};
    }
}
constexpr VkFormat kRgba8 = VK_FORMAT_R8G8B8A8_UNORM, kF32 = VK_FORMAT_R32G32B32A32_SFLOAT, kR8 = VK_FORMAT_R8_UNORM, kR32 = VK_FORMAT_R32_SFLOAT, kRg32 = VK_FORMAT_R32G32_SFLOAT;
constexpr VkFormat kU32 = VK_FORMAT_R32G32B32A32_UINT;                // 0.127.0: the sky cache's packed targets (integers: no float rounding of their bits)
// 0.127.0: the sky cache's 8 targets (shaders.h kKerrSkyCachePopPart has the layout)
constexpr VkFormat kCacheFmt[VkBlackHole::kCacheTargets] = {kF32, kF32, kU32, kF32, kU32, kF32, kF32, kU32};
// each program's targets: variant 0 its own set, 1 one RGBA32F target (not the lens and the sky since 0.110.3: beginFloat), 2 one R8 target (the mask's stretch); UNDEFINED: not made
struct Variants { VkFormat v[3][VkBlackHole::kCacheTargets]; int n[3]; };
Variants variantsOf(int p) {
    Variants o{};
    const auto set = [&](int k, std::initializer_list<VkFormat> f) { int i = 0; for (VkFormat x : f) o.v[k][i++] = x; o.n[k] = i; };
    switch (p) {
    case VkBlackHole::pLens: set(0, {kRgba8, kF32, kF32}); break;   // (0.110.3: its float outputs too: beginFloat)
    case VkBlackHole::pKerr: set(0, {kRgba8, kF32, kF32}); if (std::getenv("PL_BH_COMPARE")) set(1, {kF32}); break;   // (1: the tests' float outputs only)
    case VkBlackHole::pSky: set(0, {kRgba8, kF32, kF32, kR8}); break;   // (0.110.3: its float outputs too: beginFloat)
    case VkBlackHole::pSkyShade: set(0, {kRgba8, kF32, kF32, kR8}); break;   // 0.127.0: the sky pass's four outputs
    case VkBlackHole::pSkyPop: for (int k = 0; k < VkBlackHole::kCacheTargets; k++) o.v[0][k] = kCacheFmt[k]; o.n[0] = VkBlackHole::kCacheTargets; break;
    case VkBlackHole::pSkyTiny: case VkBlackHole::pSkyMath: case VkBlackHole::pMaxDown: case VkBlackHole::pExpSum:
    case VkBlackHole::pGlareDown: case VkBlackHole::pGlareSum: case VkBlackHole::pGlareFine: set(1, {kF32}); break;
    case VkBlackHole::pGlareLevel: set(0, {kF32, kF32, kF32, kRg32}); break;   // 0.100.2: E, D, M1, M2 in one pass
    case VkBlackHole::pGlareGeo: set(0, {kF32, kRg32}); break;                 // 0.111.0: the finest level's D and near-table place
    case VkBlackHole::pGlareAdd: set(0, {kRgba8}); break;
    default: set(0, {kRgba8}); set(1, {kF32}); set(2, {kR8}); break;               // pCopy: the low layers stretched over the picture's own
    }
    return o;
}
// a guard's steps (the sky's stages are told to KerrSky's caller's steps; the lens programs to their own guard)
struct GuardSteps : KerrSteps {
    app::GpuGuard* g;
    explicit GuardSteps(app::GpuGuard* x) : g(x) {}
    void begin(const std::string& s) override { g->begin(s); }
    void end(const std::string& s, const std::string& r) override { g->end(s, r); }
};
}  // namespace

const char* VkBlackHole::progName(int p) {
    static const char* const n[pProgCount] = {"lens (kLensFS)", "spinning hole's table pass (kKerrFS)", "the tiny shader (kKerrSkyTinyFS)", "the elliptic functions alone",
                                              "the whole sky shader (kKerrSkyFS)", "exposure (kMaxDownFS)",
                                              "glare down (kGlareDownFS)", "glare add (kGlareAddFS)", "copy (kCompositeFS)",
                                              "the log-average (kExpSumFS)", "glare levels (kGlareLevelFS)", "glare veil (kGlareSumFS)",
                                              "glare geometry (kGlareGeoPart)", "glare veil, finest level (kGlareSumPart)",
                                              "the sky cache's fill (kKerrSkyCachePopFS)", "the sky cache's picture (kKerrSkyCacheShadeFS)"};
    return p >= 0 && p < pProgCount ? n[p] : "?";
}
std::size_t VkBlackHole::spirvBytes(int p) { return codeOf(p).bytes; }

bool VkBlackHole::forced(const char* name) {
    const char* e = std::getenv("PL_VK_CARDFAIL");
    if (!e) return false;
    const std::string list = std::string(",") + e + ",";
    return list.find(std::string(",") + name + ",") != std::string::npos;
}

VkBlackHole::~VkBlackHole() { destroy(); }

// =====================================================================================================================================================
// the engine
// =====================================================================================================================================================
bool VkBlackHole::init(VkCards& c, const std::string& cacheDir, std::string& why) {
    c_ = &c;
    dev_ = c.ctx().device;
    const VkDevCtx& x = c.ctx();
    // ---- the formats, as queried ----
    const auto has = [&](VkFormat f, VkFormatFeatureFlags need) { VkFormatProperties fp{}; vkGetPhysicalDeviceFormatProperties(x.phys, f, &fp); return (fp.optimalTilingFeatures & need) == need; };
    const VkFormatFeatureFlags target = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    if (!has(kRgba8, target)) { why = "R8G8B8A8_UNORM cannot be drawn into and sampled here"; return false; }
    if (!has(kF32, target | VK_FORMAT_FEATURE_TRANSFER_DST_BIT)) { why = "R32G32B32A32_SFLOAT cannot be drawn into, sampled, copied here (the disc's light, the exposure)"; return false; }
    if (!has(kR8, target | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) { why = "R8_UNORM cannot be drawn into and sampled here (the open-sky mask)"; return false; }
    if (!has(kR32, VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT)) { why = "R32_SFLOAT cannot be sampled here (the tables)"; return false; }
    linearFloat_ = has(kF32, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);   // (the lower resolution while moving stretches float layers)
    // ---- the timestamps (the sky pass's time on the card) ----
    {
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(x.phys, &p);
        std::uint32_t nq = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(x.phys, &nq, nullptr);
        std::vector<VkQueueFamilyProperties> qf(nq);
        vkGetPhysicalDeviceQueueFamilyProperties(x.phys, &nq, qf.data());
        const std::uint32_t bits = x.family < nq ? qf[x.family].timestampValidBits : 0;
        tsPeriodNs_ = p.limits.timestampPeriod;
        timestamps_ = bits > 0 && tsPeriodNs_ > 0;
        tsMask_ = bits >= 64 ? ~std::uint64_t(0) : (std::uint64_t(1) << bits) - 1;
        if (timestamps_) {
            VkQueryPoolCreateInfo qi{};
            qi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qi.queryCount = 8;
            if (!x.check(vkCreateQueryPool(dev_, &qi, nullptr, &queries_), "vkCreateQueryPool (the sky's times)")) { queries_ = VK_NULL_HANDLE; timestamps_ = false; }
            if (const char* e = std::getenv("PL_BH_PASSTIME")) passEvery_ = std::max(1, std::atoi(e));   // 0.100.2: the per-pass breakdown (vk_blackhole.h passQ_)
            {   // 0.124.0: made always (the benchmark's bh_sky and bh_glare, setPassTiming); used only with PL_BH_PASSTIME or the benchmark on
                qi.queryCount = 4 * kPassN;
                if (!x.check(vkCreateQueryPool(dev_, &qi, nullptr, &passQ_), "vkCreateQueryPool (the passes' times)")) { passQ_ = VK_NULL_HANDLE; passEvery_ = 0; }
            }
        }
        char b[200];
        std::snprintf(b, sizeof b, "the sky pass's time on the card: %s (timestampValidBits %u, timestampPeriod %.3g ns)", timestamps_ ? "timestamp queries" : "none, this queue has no timestamps",
                      bits, static_cast<double>(p.limits.timestampPeriod));
        cacheText_ = b;
    }
    // ---- the samplers (nearest: the tables; linear: the low layers), the corners, the white texture, the shared vertex shader ----
    VkSamplerCreateInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    s.magFilter = s.minFilter = VK_FILTER_NEAREST;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    s.maxLod = 0.0f;
    if (!x.check(vkCreateSampler(dev_, &s, nullptr, &nearest_), "vkCreateSampler (black hole)")) { nearest_ = VK_NULL_HANDLE; why = "a sampler could not be made"; return false; }
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    if (!x.check(vkCreateSampler(dev_, &s, nullptr, &linear_), "vkCreateSampler (black hole)")) { linear_ = VK_NULL_HANDLE; why = "a sampler could not be made"; return false; }
    const float corners[12] = {-0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f};   // (Renderer2D::init's square)
    if (!c.makeBuffer(sizeof corners, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, corners_, "the black hole's corners")) { why = "a buffer could not be made"; return false; }
    std::memcpy(corners_.map, corners, sizeof corners);
    VkShaderModuleCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    si.codeSize = sizeof k_r2d_cmp_vert;
    si.pCode = k_r2d_cmp_vert;
    if (!x.check(vkCreateShaderModule(dev_, &si, nullptr, &vs_), "vkCreateShaderModule (kCompositeVS)")) { vs_ = VK_NULL_HANDLE; why = "vkCreateShaderModule failed"; return false; }
    ok_ = true;
    {   VkCommandBuffer cb = c.cmd();
        const float one[4] = {1, 1, 1, 1};
        upload(cb, white_, 1, 1, kRgba8, one, 4, "the white texture");
        if (!white_.img) { ok_ = false; why = "the white texture could not be made"; return false; } }
    if (helperCache_) { cache_ = helperCache_; cachePath_.clear(); }   // 0.110.2: the helper process: its pipelines into the helpers' cache file
    else {
        readCache(cacheDir);
        if (!cacheDir.empty()) mergeCache(app::gpuHelperCacheFile(cacheDir), true, "at the start");   // 0.67.0: what helpers made in earlier starts
    }
    // ---- the small programs now (each a few kilobytes); the lens and the table pass on the worker thread (their guard) ----
    for (int p : {pMaxDown, pExpSum, pGlareDown, pGlareAdd, pCopy}) {
        std::string w;
        if (!prepare(p, w) || !makePipelines(p, w)) { ok_ = false; why = std::string(progName(p)) + ": " + w; return false; }
        prog_[p].state = 2;
    }
    // 0.127.0: the sky cache's picture pass (a small program): a failure, or a device without 8 targets of these formats, leaves the cache off
    {
        std::string w;
        if (forced("skycache")) { prog_[pSkyShade].state = -1; prog_[pSkyShade].why = "PL_VK_CARDFAIL=skycache"; }
        else if (!prepare(pSkyShade, w) || !makePipelines(pSkyShade, w)) { prog_[pSkyShade].state = -1; prog_[pSkyShade].why = w; }
        else prog_[pSkyShade].state = 2;
        const VkFormatFeatureFlags cf = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        cacheCaps_ = prog_[pSkyShade].state == 2 && x.limits.maxColorAttachments >= static_cast<std::uint32_t>(kCacheTargets) && has(kU32, cf) && has(kF32, cf);
        cacheWhy_ = cacheCaps_ ? "" : prog_[pSkyShade].state != 2 ? "its picture pass was not made: " + prog_[pSkyShade].why
                                    : x.limits.maxColorAttachments < static_cast<std::uint32_t>(kCacheTargets) ? "the device draws into fewer than 8 targets at once"
                                    : "R32G32B32A32_UINT cannot be drawn into and sampled here";
        if (!cacheCaps_) { std::printf("PLVKBH skycache off: %s\n", cacheWhy_.c_str()); std::fflush(stdout); }
    }
    // 0.85.5: the glare's veil on the card: made here as well (small programs), but a failure keeps only the processor's veil
    for (int p : {pGlareGeo, pGlareLevel, pGlareSum, pGlareFine}) {
        std::string w;
        if (forced("glare") || !prepare(p, w) || !makePipelines(p, w)) { prog_[p].state = -1; prog_[p].why = forced("glare") ? "PL_VK_CARDFAIL=glare" : w; continue; }
        prog_[p].state = 2;
    }
    app::GpuGuard& G = app::gpuVkLensGuard();
    if (G.started() && !G.allowed()) { why = G.offText().empty() ? "switched off by its guard" : G.offText(); prog_[pLens].state = -1; prog_[pKerr].state = -1; return true; }
    if (!lensWorkers_) return true;                                  // 0.110.2: the sky's helper (the lens's helper makes these two)
    static GuardSteps steps(&app::gpuVkLensGuard());
    startWorker(pLens, &steps, "the lens pass's pipeline");
    startWorker(pKerr, &steps, "the spinning hole's table pass's pipeline");
    return true;
}

void VkBlackHole::destroy() {
    quitting_ = true;
    for (std::thread& t : workers_) if (t.joinable()) t.join();
    workers_.clear();
    stopGlareThread();
    if (!dev_) return;
    vkDeviceWaitIdle(dev_);
    writeCache();
    releaseCache();                                                    // 0.127.0
    for (Tex* t : {&lensTex_, &layer_[0], &layer_[1], &mask_, &out_, &low_[0], &low_[1], &low_[2], &low_[3], &glareSrc_, &glareVeil_, &glareNear_, &glareCorr_, &probe_,
                   &spare_[0], &spare_[1], &spare_[2], &debug_, &args_, &mathOut_, &table_, &discU_, &discP_, &discC_, &discTt_, &streak_, &hgt_, &ret_, &kA_, &kB_, &kC_, &kE_, &kT_, &kF_, &white_, &cpuTex_}) dropTex(*t);
    cpuVer_ = 0;   // 0.104.0: cpuTex_ is freed above (the 0.103.1 ui_smoke validation error)
    for (Tex& t : exp_) dropTex(t);
    exp_.clear();
    for (GlareLevel& g : gL_) for (Tex* t : {&g.E, &g.D, &g.M1, &g.M2, &g.S}) dropTex(*t);
    gL_.clear();
    for (Tex& t : sum_) dropTex(t);
    sum_.clear();
    for (HostBuf* h : {&whiteBuf_, &probeBuf_, &glareBuf_, &debugBuf_}) { c_->dropBuffer(h->b); h->busy = false; }
    c_->dropBuffer(corners_);
    for (Program& p : prog_) {
        const VkDevice d = dev_;
        const VkPipeline a = p.pipe[0], b = p.pipe[1], e = p.pipe[2];
        const VkPipelineLayout pl = p.pl;
        const VkDescriptorSetLayout dsl = p.dsl;
        const VkShaderModule fs = p.fs;
        c_->later([d, a, b, e, pl, dsl, fs] {
            for (VkPipeline q : {a, b, e}) if (q) vkDestroyPipeline(d, q, nullptr);
            if (pl) vkDestroyPipelineLayout(d, pl, nullptr);
            if (dsl) vkDestroyDescriptorSetLayout(d, dsl, nullptr);
            if (fs) vkDestroyShaderModule(d, fs, nullptr);
        });
        p.pipe[0] = p.pipe[1] = p.pipe[2] = VK_NULL_HANDLE; p.pl = VK_NULL_HANDLE; p.dsl = VK_NULL_HANDLE; p.fs = VK_NULL_HANDLE; p.state = 0;
    }
    if (vs_) vkDestroyShaderModule(dev_, vs_, nullptr);
    for (VkSampler q : {nearest_, linear_}) if (q) vkDestroySampler(dev_, q, nullptr);
    if (queries_) vkDestroyQueryPool(dev_, queries_, nullptr);
    if (passQ_) vkDestroyQueryPool(dev_, passQ_, nullptr);
    passQ_ = VK_NULL_HANDLE;
    if (cache_ && cache_ != helperCache_) vkDestroyPipelineCache(dev_, cache_, nullptr);   // (0.110.2: the helper's cache is its owner's)
    vs_ = VK_NULL_HANDLE; nearest_ = linear_ = VK_NULL_HANDLE; queries_ = VK_NULL_HANDLE; cache_ = VK_NULL_HANDLE;
    c_->collect();
    dev_ = VK_NULL_HANDLE;
    ok_ = false;
}

// 0.111.0: an image made again (a new window size) keeps the memory it had when the new one fits in it, so a picture's memory stays at the largest size the window
// had. The image itself is made anew at exactly w x h in that memory: no pass and no shader sees a size other than the window's. Allocating was the cost
// (about 20 ms a new size for the six full-window images on the owner's PC, ui.resize_blackhole). The batches before may still read the old image, so
// the new one's first barrier (use()) waits for everything before it on this queue.
bool VkBlackHole::makeTex(Tex& t, int w, int h, VkFormat f, VkImageUsageFlags usage, const char* what) {
    Tex kept;
    if (t.img && t.mem) {
        kept.mem = t.mem; kept.cap = t.cap; kept.memType = t.memType;
        t.mem = VK_NULL_HANDLE;                                       // (dropTex lets go of the image and its view alone)
    }
    dropTex(t);
    const VkDevCtx& x = c_->ctx();
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = f;
    ii.extent = {static_cast<std::uint32_t>(std::max(w, 1)), static_cast<std::uint32_t>(std::max(h, 1)), 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!x.check(vkCreateImage(dev_, &ii, nullptr, &t.img), what)) { t.img = VK_NULL_HANDLE; dropTex(kept); return false; }
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(dev_, t.img, &req);
    const bool reuse = kept.mem && req.size <= kept.cap && (req.memoryTypeBits & (1u << kept.memType));
    const bool grows = !reuse && kept.mem;
    if (reuse) { t.mem = kept.mem; t.cap = kept.cap; t.memType = kept.memType; }
    else dropTex(kept);
    std::uint32_t type = UINT32_MAX;
    for (const VkMemoryPropertyFlags want : {VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), VkMemoryPropertyFlags(0)})
        for (std::uint32_t i = 0; i < x.mem.memoryTypeCount && type == UINT32_MAX; i++)
            if ((req.memoryTypeBits & (1u << i)) && (x.mem.memoryTypes[i].propertyFlags & want) == want) type = i;
    VkMemoryAllocateInfo mi{};
    mi.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mi.allocationSize = grows ? req.size + req.size / 4 : req.size;   // (a quarter to spare once a size has grown: a window dragged larger grows by a few pixels a step)
    mi.memoryTypeIndex = type;
    if (!reuse) {
        if (type == UINT32_MAX || !x.check(vkAllocateMemory(dev_, &mi, nullptr, &t.mem), what)) { t.mem = VK_NULL_HANDLE; dropTex(t); return false; }
        t.cap = mi.allocationSize; t.memType = type;
        if (req.size >= (1u << 20)) texAllocs_++;
    }
    if (!x.check(vkBindImageMemory(dev_, t.img, t.mem, 0), what)) { dropTex(t); return false; }
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = t.img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = f;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (!x.check(vkCreateImageView(dev_, &vi, nullptr, &t.view), what)) { t.view = VK_NULL_HANDLE; dropTex(t); return false; }
    t.fmt = f; t.w = w; t.h = h;
    t.layout = VK_IMAGE_LAYOUT_UNDEFINED; t.stage = VK_PIPELINE_STAGE_2_NONE; t.access = VK_ACCESS_2_NONE;
    if (reuse) { t.stage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; t.access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT; }   // (what the memory's last image did)
    return true;
}

void VkBlackHole::dropTex(Tex& t) {
    if (!t.img && !t.mem && !t.view) { t = Tex(); return; }
    const VkDevice d = dev_;
    const VkImage img = t.img;
    const VkImageView view = t.view;
    const VkDeviceMemory mem = t.mem;
    c_->later([d, img, view, mem] { if (view) vkDestroyImageView(d, view, nullptr); if (img) vkDestroyImage(d, img, nullptr); if (mem) vkFreeMemory(d, mem, nullptr); });
    t = Tex();
}

// synchronization2: the image from its last use (stage, access, layout) to the next; none between two reads in the same layout
void VkBlackHole::use(VkCommandBuffer cb, Tex& t, VkImageLayout layout, VkPipelineStageFlags2 stage, VkAccessFlags2 access) {
    if (!t.img) return;
    const VkAccessFlags2 writes = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    if (t.layout == layout && !(t.access & writes) && !(access & writes)) { t.stage |= stage; t.access |= access; return; }
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = t.stage;
    b.srcAccessMask = t.access & writes;                     // (only writes need making available; a read before a write needs the execution order alone)
    b.dstStageMask = stage;
    b.dstAccessMask = access;
    b.oldLayout = t.layout;
    b.newLayout = layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = t.img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo di{};
    di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &di);
    t.layout = layout; t.stage = stage; t.access = access;
}

bool VkBlackHole::prepare(int p, std::string& why) {
    Program& P = prog_[p];
    if (P.fs) return true;
    {
        VkPhysicalDeviceProperties dp{};
        vkGetPhysicalDeviceProperties(c_->ctx().phys, &dp);
        g_cpuDevice.store(dp.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU);
    }
    const Code code = codeOf(p);
    VkDraw2D::Shader sh;
    if (!reflectSpirv(code.w, code.bytes / 4, sh, why)) return false;
    if (!sh.block.m.empty() && sh.blockBinding != 1) { why = "its uniform block is not at binding 1"; return false; }
    P.u.blk = sh.block;
    P.blockBinding = sh.block.m.empty() ? -1 : 1;
    P.samplers = sh.samplers;
    P.outputs = static_cast<int>(sh.out.size());
    std::vector<VkDescriptorSetLayoutBinding> b;
    if (P.blockBinding >= 0) b.push_back({1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    for (const auto& [name, at] : P.samplers) {
        if (at < 0 || at == 1) { why = "its texture " + name + " has no binding of its own"; return false; }
        for (const VkDescriptorSetLayoutBinding& o : b) if (o.binding == static_cast<std::uint32_t>(at)) { why = "its texture " + name + " shares another one's binding (never read by the shader)"; return false; }   // (0.111.0)
        b.push_back({static_cast<std::uint32_t>(at), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    }
    const VkDevCtx& x = c_->ctx();
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<std::uint32_t>(b.size());
    li.pBindings = b.data();
    if (!x.check(vkCreateDescriptorSetLayout(dev_, &li, nullptr, &P.dsl), "vkCreateDescriptorSetLayout (black hole)")) { P.dsl = VK_NULL_HANDLE; why = "vkCreateDescriptorSetLayout failed"; return false; }
    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &P.dsl;
    if (!x.check(vkCreatePipelineLayout(dev_, &pli, nullptr, &P.pl), "vkCreatePipelineLayout (black hole)")) { P.pl = VK_NULL_HANDLE; why = "vkCreatePipelineLayout failed"; return false; }
    VkShaderModuleCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    si.codeSize = code.bytes;
    si.pCode = code.w;
    if (!x.check(vkCreateShaderModule(dev_, &si, nullptr, &P.fs), "vkCreateShaderModule (black hole)")) { P.fs = VK_NULL_HANDLE; why = "vkCreateShaderModule failed"; return false; }
    return true;
}

bool VkBlackHole::makePipelines(int p, std::string& why) {
    Program& P = prog_[p];
    const Variants V = variantsOf(p);
    const double t0 = nowMs();
    for (int k = 0; k < 3; k++) {
        if (V.n[k] == 0) continue;
        if ((p == pSky && forced("sky")) || (p == pLens && forced("lens"))) { why = std::string("made to fail on purpose (PL_VK_CARDFAIL=") + (p == pSky ? "sky" : "lens") + ")"; return false; }
        VkPipelineRenderingCreateInfo ri{};
        ri.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        ri.colorAttachmentCount = static_cast<std::uint32_t>(V.n[k]);
        ri.pColorAttachmentFormats = V.v[k];
        VkPipelineShaderStageCreateInfo st[2]{};
        st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = vs_; st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = P.fs; st[1].pName = "main";
        const VkVertexInputBindingDescription vb{0, 2 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription va{0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vb;
        vi.vertexAttributeDescriptionCount = 1;
        vi.pVertexAttributeDescriptions = &va;
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState ba[kCacheTargets]{};
        for (VkPipelineColorBlendAttachmentState& a : ba) a.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};                     // (the passes are opaque: no blending)
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = static_cast<std::uint32_t>(V.n[k]);
        cb.pAttachments = ba;
        const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo gi{};
        gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gi.pNext = &ri;
        gi.stageCount = 2;
        gi.pStages = st;
        gi.pVertexInputState = &vi;
        gi.pInputAssemblyState = &ia;
        gi.pViewportState = &vp;
        gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms;
        gi.pColorBlendState = &cb;
        gi.pDynamicState = &ds;
        gi.layout = P.pl;
        VkPipeline pipe = VK_NULL_HANDLE;
        app::FrameCostSpan made(app::FrameCostKind::Pipeline);   // (0.63.1: the benchmark's worst frames)
        VkResult made2 = VK_SUCCESS;
        {   std::shared_lock<std::shared_mutex> lk(cacheMx_);          // 0.110.2: no merge into the cache meanwhile (cacheMx)
            made2 = vkCreateGraphicsPipelines(dev_, cache_, 1, &gi, nullptr, &pipe); }
        if (!c_->ctx().check(made2, "vkCreateGraphicsPipelines (black hole)")) { why = "vkCreateGraphicsPipelines failed"; return false; }
        P.pipe[k] = pipe;
    }
    P.ms = nowMs() - t0;
    return true;
}

// the pipeline of program p on a thread of its own, its step told to steps before and after (from that thread: the guard's marker is written first)
void VkBlackHole::startWorker(int p, KerrSteps* steps, const std::string& step) {
    Program& P = prog_[p];
    if (P.state != 0) return;
    std::string why;
    if (!prepare(p, why)) {
        if (steps) { steps->begin(step); steps->end(step, "FAILED: " + why); }
        std::printf("PLVKBH pipeline %s FAILED before the worker: %s\n", progName(p), why.c_str());   // (0.127.0: said in the log)
        std::fflush(stdout);
        P.why = why; P.state = -1; return;
    }
    P.state = 1;
    workers_.emplace_back([this, p, steps, step] {
        Program& Q = prog_[p];
        const double t0 = nowMs();
        if (steps) steps->begin(step);
        std::string w;
        const bool ok = makePipelines(p, w);
        char b[300];
        // (beside the sizes known to link on the owner's card, plain / inlined: kKerrSkyFS 103.5 / 64.7 KB, kKerrFS 28.4 / 20.1 KB, measured in 0.55.9)
        const char* known = p == pSky ? "; kKerrSkyFS linked at 103.5 / 64.7 KB plain / inlined on the owner's card (0.55.9)" : p == pKerr ? "; kKerrFS linked at 28.4 / 20.1 KB plain / inlined on the owner's card (0.55.9)" : "";
        std::snprintf(b, sizeof b, "%s in %.0f ms (SPIR-V %zu bytes%s%s)", ok ? "made" : "FAILED", Q.ms, codeOf(p).bytes, cache_ ? ", with the pipeline cache" : "", known);
        if (steps) steps->end(step, ok ? std::string(b) : std::string(b) + ": " + w);
        int pipes = 0;
        for (const VkPipeline q : Q.pipe) pipes += q ? 1 : 0;
        std::printf("PLVKBH pipeline %s %s ms=%.1f spirv=%zu pipes=%d\n", progName(p), ok ? "made" : "FAILED", Q.ms, codeOf(p).bytes, pipes);
        std::fflush(stdout);
        if (ok) writeCache();
        // 0.103.1 (tests: PL_VK_LENS_HOLD_MS=<ms>): the lens pass's pipeline counts as made only that long after it was begun, as on a cold driver cache
        if (const char* hold = p == pLens ? std::getenv("PL_VK_LENS_HOLD_MS") : nullptr)
            while (!quitting_ && nowMs() - t0 < std::atof(hold)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        Q.why = w;
        Q.state = ok ? 2 : -1;
    });
}

double VkBlackHole::pipelineMs(int p) const { return p >= 0 && p < pProgCount ? prog_[p].ms : 0; }

std::string VkBlackHole::pipelineText() const {
    std::string t;
    for (int p = 0; p < pProgCount; p++) {
        if (prog_[p].state != 2) continue;
        char b[160];
        std::snprintf(b, sizeof b, "%s%s %.0f ms, %zu bytes", t.empty() ? "" : "; ", progName(p), prog_[p].ms, codeOf(p).bytes);
        t += b;
    }
    return t;
}

int VkBlackHole::buildSky(int stage, KerrSteps* steps, std::string& why) {
    if (stage < 0 || stage > 2) return -1;
    const int p = stage == 0 ? pSkyTiny : stage == 1 ? pSkyMath : pSky;
    Program& P = prog_[p];
    if (P.state == 0) {
        static const char* const step[3] = {"the tiny shader's pipeline", "the elliptic functions' pipeline", "the whole sky shader's pipeline"};
        startWorker(p, steps, step[stage]);
    }
    if (P.state == 1) return 0;
    if (P.state == 2) return 1;
    why = std::string("Vulkan did not make ") + progName(p) + (P.why.empty() ? std::string() : ": " + P.why);
    return -1;
}

bool VkBlackHole::skyReady() const { return prog_[pSky].state == 2; }

void VkBlackHole::begin(VkCommandBuffer cb, std::initializer_list<Tex*> targets, int vx, int vy, int vw, int vh, bool clear) {
    VkRenderingAttachmentInfo at[kCacheTargets]{};
    int n = 0, w = 0, h = 0;
    for (Tex* t : targets) {
        if (n >= kCacheTargets) break;
        use(cb, *t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            clear ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);   // (a load reads it)
        at[n].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        at[n].imageView = t->view;
        at[n].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        at[n].loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;   // (a pass keeps what it does not cover)
        at[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        passFmt_[n] = t->fmt;
        if (n == 0) { w = t->w; h = t->h; }
        w = std::min(w, t->w); h = std::min(h, t->h);                 // (0.110.3: the area every target has: beginFloat's spare targets may be larger)
        n++;
    }
    passN_ = n;
    VkRenderingInfo ri{};
    ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)};
    ri.layerCount = 1;
    ri.colorAttachmentCount = static_cast<std::uint32_t>(n);
    ri.pColorAttachments = at;
    vkCmdBeginRendering(cb, &ri);
    (void)vx; (void)vy; (void)vw; (void)vh;
}

void VkBlackHole::end(VkCommandBuffer cb) { vkCmdEndRendering(cb); passN_ = 0; }

// 0.110.3: a pass of program p into one float picture t (the exposure's samples, the probe, the tests). The lens and sky shaders draw it with the picture's own
// pipeline: t stands in the place of discOut (uOut1: the shader writes its output there) and small spare targets take the others. Until 0.110.2 they had a second
// pipeline with one target, and the driver compiled the whole shader once more for it: half of a cold start (native/docs/hardware/pc_0.110.3.md)
bool VkBlackHole::beginFloat(VkCommandBuffer cb, int p, Tex& t, bool clear) {
    if (p != pLens && p != pSky) { begin(cb, {&t}, 0, 0, t.w, t.h, clear); return true; }
    const VkFormat fmt[3] = {kRgba8, kF32, kR8};
    if (!spare_[0].img || !spare_[1].img || !spare_[2].img || spare_[0].w < t.w || spare_[0].h < t.h) {
        const int w = std::max(t.w, spare_[0].w), h = std::max(t.h, spare_[0].h);
        for (int k = 0; k < 3; k++)
            if (!makeTex(spare_[k], w, h, fmt[k], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "the float pictures' spare targets")) return false;
    }
    if (p == pSky) begin(cb, {&spare_[0], &t, &spare_[1], &spare_[2]}, 0, 0, t.w, t.h, clear);
    else begin(cb, {&spare_[0], &t, &spare_[1]}, 0, 0, t.w, t.h, clear);
    return true;
}

void VkBlackHole::draw(VkCommandBuffer cb, int p, int variant, std::initializer_list<Bind> tex, int vx, int vy, int vw, int vh) {
    Program& P = prog_[p];
    if (variant == 1 && (p == pLens || p == pSky)) variant = 0;        // (0.110.3: beginFloat)
    const VkPipeline pipe = P.state == 2 && variant >= 0 && variant < 3 ? P.pipe[variant] : VK_NULL_HANDLE;
    if (!pipe || vw <= 0 || vh <= 0) return;
    const VkDescriptorSet set = c_->descriptorSet(P.dsl);
    if (!set) return;
    VkDescriptorBufferInfo ub{};
    std::vector<VkDescriptorImageInfo> ii;
    std::vector<VkWriteDescriptorSet> wr;
    ii.reserve(P.samplers.size());
    if (P.blockBinding >= 0) {
        if (!c_->uniformBlock(P.u, ub)) return;
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 1;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w.pBufferInfo = &ub;
        wr.push_back(w);
    }
    for (const auto& [name, at] : P.samplers) {
        VkDescriptorImageInfo d{nearest_, white_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        for (const Bind& b : tex)
            if (name == b.name && b.view) { d.imageView = b.view; d.sampler = b.sampler ? b.sampler : nearest_; }
        ii.push_back(d);
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = static_cast<std::uint32_t>(at);
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii.back();
        wr.push_back(w);
    }
    vkUpdateDescriptorSets(dev_, static_cast<std::uint32_t>(wr.size()), wr.data(), 0, nullptr);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, P.pl, 0, 1, &set, 0, nullptr);
    const VkViewport v{static_cast<float>(vx), static_cast<float>(vy), static_cast<float>(vw), static_cast<float>(vh), 0.0f, 1.0f};   // bottom-up rows (as vk_draw2d)
    const VkRect2D sc{{vx, vy}, {static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh)}};
    vkCmdSetViewport(cb, 0, 1, &v);
    vkCmdSetScissor(cb, 0, 1, &sc);
    const VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cb, 0, 1, &corners_.b, &off);
    vkCmdDraw(cb, 6, 1, 0, 0);
}

// a table or picture from the processor: (re)made at its size, staged and copied, then ready to be sampled (RGB tables get alpha 1)
void VkBlackHole::upload(VkCommandBuffer cb, Tex& t, int w, int h, VkFormat f, const float* data, int comps, const char* what) {
    if (w <= 0 || h <= 0 || !cb) return;
    if (!t.img || t.w != w || t.h != h || t.fmt != f)
        if (!makeTex(t, w, h, f, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, what)) return;
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::size_t bytes = 0;
    VkDeviceSize at = 0;
    if (f == kRgba8) {
        std::vector<std::uint8_t> px(n * 4, 255);
        for (std::size_t i = 0; i < n; i++)
            for (int k = 0; k < comps && k < 4; k++)
                px[4 * i + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(std::lround(std::clamp(data[static_cast<std::size_t>(comps) * i + static_cast<std::size_t>(k)], 0.0f, 1.0f) * 255.0f));
        bytes = px.size();
        at = c_->stage(px.data(), bytes);
    } else if (f == kR32) {
        bytes = n * 4;
        at = c_->stage(data, bytes);
    } else {
        std::vector<float> px(n * 4, 1.0f);
        for (std::size_t i = 0; i < n; i++) for (int k = 0; k < comps && k < 4; k++) px[4 * i + static_cast<std::size_t>(k)] = data[static_cast<std::size_t>(comps) * i + static_cast<std::size_t>(k)];
        bytes = px.size() * 4;
        at = c_->stage(px.data(), bytes);
    }
    const VkBuffer sb = c_->stageBuffer();
    if (!sb) return;
    use(cb, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cp{};
    cp.bufferOffset = at;
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    cp.imageExtent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cb, sb, t.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    use(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

// a rectangle of t (RGBA32F) into a host-visible buffer, its batch's ticket kept: read once that batch is done (never waited for in a frame)
void VkBlackHole::readBack(VkCommandBuffer cb, Tex& t, int x, int y, int w, int h, HostBuf& hb) {
    const VkDeviceSize bytes = VkDeviceSize(w) * VkDeviceSize(h) * 16u;
    if (hb.busy || !hb.b.b || hb.b.size < bytes) {                  // (one still being read back, or too small: a new one; the old one goes once its batch is done)
        c_->dropBuffer(hb.b);
        if (!c_->makeBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, hb.b, "a black hole read-back")) return;
    }
    use(cb, t, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    cp.imageOffset = {x, y, 0};
    cp.imageExtent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1};
    vkCmdCopyImageToBuffer(cb, t.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, hb.b.b, 1, &cp);
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo di{};
    di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cb, &di);
    hb.ticket = c_->pending();
    hb.busy = true;
}

void VkBlackHole::setMat3T(int p, const char* name, const float K[9]) {
    VkDraw2D::Block& b = prog_[p].u.blk;
    const auto it = b.m.find(name);
    if (it == b.m.end()) return;
    const std::uint32_t stride = it->second.matrixStride ? it->second.matrixStride : 16u;
    for (int col = 0; col < 3; col++) {                              // column c of the matrix whose rows are K's rows (glUniformMatrix3fv with GL_TRUE)
        const float v[3] = {K[col], K[3 + col], K[6 + col]};
        const std::size_t at = it->second.offset + static_cast<std::size_t>(col) * stride;
        if (at + 12u <= b.data.size()) std::memcpy(b.data.data() + at, v, 12u);
    }
}

// ---- the pipeline cache: our header (magic, size, FNV-1a of the data), then the driver's data, whose own header must name this card ----
void VkBlackHole::readCache(const std::string& dir) {
    const VkDevCtx& x = c_->ctx();
    cachePath_ = dir.empty() ? std::string() : dir + "vulkan-pipeline-cache.bin";
    std::vector<char> data;
    std::string note = "none yet";
    if (!cachePath_.empty()) {
        if (std::getenv("PL_VK_CACHE_CORRUPT")) {                    // (tests: the file's bytes damaged before it is read)
            std::fstream f(cachePath_, std::ios::in | std::ios::out | std::ios::binary);
            if (f) { f.seekp(40); const char junk[16] = {'b', 'r', 'o', 'k', 'e', 'n', '!', 0, 1, 2, 3, 4, 5, 6, 7, 8}; f.write(junk, sizeof junk); }
        }
        std::ifstream in(cachePath_, std::ios::binary);
        std::vector<char> all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!all.empty()) {
            std::uint64_t size = 0, hash = 0;
            const char magic[8] = {'P', 'L', 'V', 'K', 'P', 'C', '1', 0};
            if (all.size() >= 24) { std::memcpy(&size, all.data() + 8, 8); std::memcpy(&hash, all.data() + 16, 8); }
            std::uint64_t h = 1469598103934665603ULL;
            if (all.size() >= 24 && size == all.size() - 24) for (std::size_t i = 24; i < all.size(); i++) { h ^= static_cast<unsigned char>(all[i]); h *= 1099511628211ULL; }
            VkPhysicalDeviceProperties p{};
            vkGetPhysicalDeviceProperties(x.phys, &p);
            VkPipelineCacheHeaderVersionOne hd{};
            if (all.size() >= 24 + sizeof hd) std::memcpy(&hd, all.data() + 24, sizeof hd);
            if (all.size() < 24 + sizeof hd || std::memcmp(all.data(), magic, 8) != 0 || size != all.size() - 24 || h != hash) note = "ignored: the file is damaged (its size or hash does not match)";
            else if (hd.headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || hd.vendorID != p.vendorID || hd.deviceID != p.deviceID ||
                     std::memcmp(hd.pipelineCacheUUID, p.pipelineCacheUUID, VK_UUID_SIZE) != 0) note = "ignored: made by another card or driver";
            else { data.assign(all.begin() + 24, all.end()); note = "read, " + std::to_string(data.size()) + " bytes"; }
        }
    }
    VkPipelineCacheCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    ci.initialDataSize = data.size();
    ci.pInitialData = data.empty() ? nullptr : data.data();
    if (!x.check(vkCreatePipelineCache(dev_, &ci, nullptr, &cache_), "vkCreatePipelineCache")) {
        cache_ = VK_NULL_HANDLE;
        ci.initialDataSize = 0; ci.pInitialData = nullptr;              // (a driver that refuses the data: an empty cache)
        if (!x.check(vkCreatePipelineCache(dev_, &ci, nullptr, &cache_), "vkCreatePipelineCache")) cache_ = VK_NULL_HANDLE;
        note += ", refused by the driver";
    }
    const std::string line = "[cache] " + (cachePath_.empty() ? std::string("no settings folder: not kept") : cachePath_ + ": " + note);
    app::gpuVulkanGuard().log(line);
    std::printf("PLVKCACHE %s\n", note.c_str());
}

bool VkBlackHole::mergeCache(const std::string& path, bool wait, const std::string& when) {
    if (!cache_ || cache_ == helperCache_) return true;
    std::vector<char> data;
    std::string note;
    const std::string at = when.empty() ? std::string() : " " + when;
    if (!vkReadCacheFile(path, c_->ctx().phys, data, note)) { app::gpuVulkanGuard().log("[cache] the helper's " + path + at + ": " + note); return true; }
    // 0.110.2: alone with the cache (vkMergePipelineCaches: dstCache externally synchronized); after a helper finishes the frame does not wait for a
    // pipeline being made on a worker: it asks again next frame
    std::unique_lock<std::shared_mutex> lk(cacheMx_, std::defer_lock);
    if (wait) lk.lock();
    else if (!lk.try_lock()) return false;
    VkPipelineCacheCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    ci.initialDataSize = data.size(); ci.pInitialData = data.data();
    VkPipelineCache tmp = VK_NULL_HANDLE;
    if (vkCreatePipelineCache(dev_, &ci, nullptr, &tmp) != VK_SUCCESS) { app::gpuVulkanGuard().log("[cache] the helper's " + path + at + ": the driver refused its data"); return true; }
    const double t0 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const bool ok = vkMergePipelineCaches(dev_, cache_, 1, &tmp) == VK_SUCCESS;
    vkDestroyPipelineCache(dev_, tmp, nullptr);
    lk.unlock();
    char ms[48];
    std::snprintf(ms, sizeof ms, " in %.1f ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - t0);
    app::gpuVulkanGuard().log("[cache] the helper's " + path + at + " (" + note + ")" + (ok ? " merged" + std::string(ms) : ": the driver would not merge it"));
    std::printf("PLVKCACHE helper merged%s ok=%d (%s)\n", at.c_str(), ok ? 1 : 0, note.c_str());
    std::fflush(stdout);
    return true;
}

void VkBlackHole::writeCache() {
    std::shared_lock<std::shared_mutex> lk(cacheMx_);               // 0.110.2: no merge meanwhile (cacheMx)
    std::lock_guard<std::mutex> g(workMx_);
    if (!cache_ || cachePath_.empty()) return;
    std::size_t n = 0;
    if (vkGetPipelineCacheData(dev_, cache_, &n, nullptr) != VK_SUCCESS || n == 0) return;
    std::vector<char> data(n);
    if (vkGetPipelineCacheData(dev_, cache_, &n, data.data()) < 0) return;
    data.resize(n);
    std::uint64_t h = 1469598103934665603ULL;
    for (char ch : data) { h ^= static_cast<unsigned char>(ch); h *= 1099511628211ULL; }
    const std::uint64_t size = data.size();
    const char magic[8] = {'P', 'L', 'V', 'K', 'P', 'C', '1', 0};
    const std::string tmp = cachePath_ + ".new";
    {   std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o) return;
        o.write(magic, 8);
        o.write(reinterpret_cast<const char*>(&size), 8);
        o.write(reinterpret_cast<const char*>(&h), 8);
        o.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!o) return; }
    std::remove(cachePath_.c_str());
    std::rename(tmp.c_str(), cachePath_.c_str());
}

// =====================================================================================================================================================
// the passes (renderer2d.cpp's drawLens, skyPass, skyExposure, skyTimes, skyPicture, skyProbe, makeGlare, glarePump)
// =====================================================================================================================================================
void VkBlackHole::lensPass(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH, int ox, int oy, bool disc, bool bend, bool exp, bool raw, int variant) {
    const int p = pLens;
    VkUniforms& u = prog_[p].u;
    const double ppp = fbW / ptW_;                                   // pixels per point
    const double cxPx = std::round(L.cx * ppp), cyPx = std::round(L.cy * ppp), Kpx = L.kRad * ppp;
    const double e = L.alphaSh * Kpx, e2 = e * e;
    const float e2hi = static_cast<float>(e2), e2lo = static_cast<float>(e2 - static_cast<double>(e2hi));
    const auto f1 = [&](const char* n, double v) { const float x = static_cast<float>(v); u.f(n, &x, 1); };
    const auto i1 = [&](const char* n, int v) { u.i(n, &v, 1); };
    setMat3T(p, "uK", L.M);
    const float centre[2] = {static_cast<float>(ox + cxPx), static_cast<float>(oy + fbH - cyPx)};
    u.f("uCentre", centre, 2);
    f1("uKpx", Kpx);
    const float edge[3] = {static_cast<float>(e), e2hi, e2lo};
    u.f("uEdge", edge, 3);
    const float tt[2] = {static_cast<float>(std::log(Kpx) + L.s0), static_cast<float>(L.ds)};
    u.f("uT", tt, 2);
    i1("uN", lensN_);
    i1("uBend", bend ? 1 : 0);
    i1("uDebug", L.debugGas ? 3 : L.debugDisc ? 2 : L.debug ? 1 : 0);
    i1("uSky", L.eqPaper ? 2 : (L.sky ? 1 : 0));
    i1("uDisc", disc ? 1 : 0);
    i1("uRaw", raw ? 1 : 0);
    i1("uOut1", variant == 1 ? 1 : 0);
    gasUniforms(u, L);
    if (L.eqPaper) paperUniforms(p, L, Kpx, 0, 0);
    const float hr[4] = {L.hgtR[0], L.hgtR[1], L.hgtR[2], hgt_.img && L.hgt ? L.hgtR[3] : 0.0f};   // 0.79.0: the surface (no table on the card: the plane)
    u.f("uHgtR", hr, 4);
    u.f("uHgtC", &L.hgtC, 1);                                              // 0.99.7
    const float rr[4] = {static_cast<float>(L.retLog0), static_cast<float>(L.retDl), static_cast<float>(L.retN), ret_.img && L.retF ? 1.0f : 0.0f};   // 0.87.0
    u.f("uRetR", rr, 4);
    i1("uGasFoot", L.gasNoFoot ? 0 : 1);
    const double st = L.expStep * ppp;                               // 0.56.0: the card's exposure (spin 0)
    const bool cw = L.whiteMode == 1 && disc && !sum_.empty() && !exp;
    i1("uExp", exp ? 1 : 0);
    const float samp[4] = {static_cast<float>(ox + 0.5 * st), static_cast<float>(st), static_cast<float>(oy + fbH - 0.5 * st), static_cast<float>(st)};
    u.f("uSamp", samp, 4);
    i1("uWhiteMode", cw ? 1 : 0);
    if (disc) {
        const int dn[3] = {L.discS, L.discT, L.discC};
        u.i("uDN", dn, 3);
        const float ds[4] = {static_cast<float>(L.discS0), static_cast<float>(L.discDs0), static_cast<float>(L.discDs1), static_cast<float>(L.discXc)};
        u.f("uDS", ds, 4);
        u.f("uDA", L.discAxis, 3);
        const float dr[4] = {static_cast<float>(L.rO), static_cast<float>(L.rO / std::sqrt(1 - 2 / L.rO)), static_cast<float>(L.rIn), static_cast<float>(L.rOut)};
        u.f("uDR", dr, 4);
        const float dt[4] = {static_cast<float>(L.tScale), static_cast<float>(1 / L.white), static_cast<float>(L.colLog0), static_cast<float>(L.colDlog)};
        u.f("uDT", dt, 4);
        f1("uAll", L.allInvTsun);
        u.f("uDL", L.discLight, 4); u.f("uLimb", L.limb, 4, 11);                                  // 0.87.0
    }
    toneUniforms(u, L);
    f1("uBright", std::clamp(L.bright, 0.0, 1.0));
    const float tw = static_cast<float>(std::max(skyTexW_, 1));
    f1("uLod", std::max(0.0f, std::log2(tw / 6.2831853f / std::max(static_cast<float>(L.kRad), 1.0f))));
    VkDraw2D* d2 = c_->draw2d();
    const VkImageView sky = d2 ? d2->mapView(L.eqPaper ? Renderer2D::kEqPaperSlot : static_cast<int>(Map::Sky)) : VK_NULL_HANDLE;
    const VkSampler skyS = d2 ? d2->mapSampler() : VK_NULL_HANDLE;
    const int vw = exp ? (exp_.empty() ? 0 : exp_[0].w) : fbW, vh = exp ? (exp_.empty() ? 0 : exp_[0].h) : fbH;
    draw(cb, p, variant, {{"uTex", sky, skyS}, {"uTable", table_.view, nearest_}, {"uDU", discU_.view, nearest_}, {"uDP", discP_.view, nearest_},
                          {"uDC", discC_.view, nearest_}, {"uWhite", cw ? sum_.back().view : white_.view, nearest_},
                          {"uDTt", discTt_.img ? discTt_.view : discU_.view, nearest_}, {"uStreak", streak_.img ? streak_.view : white_.view, nearest_},
                          {"uHgt", hgt_.img ? hgt_.view : white_.view, nearest_}, {"uRet", ret_.img ? ret_.view : white_.view, nearest_}}, 0, 0, vw, vh);
}

void VkBlackHole::kerrPass(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH, bool kdisc, bool raw, int variant) {
    const int p = pKerr;
    VkUniforms& u = prog_[p].u;
    const double ppp = fbW / ptW_;
    const double cxPx = std::round(L.cx * ppp), cyPx = std::round(L.cy * ppp), Kpx = L.kRad * ppp;
    const auto f1 = [&](const char* n, double v) { const float x = static_cast<float>(v); u.f(n, &x, 1); };
    const auto i1 = [&](const char* n, int v) { u.i(n, &v, 1); };
    setMat3T(p, "uKs", L.kM);
    const float centre[2] = {static_cast<float>(cxPx), static_cast<float>(fbH - cyPx)};
    u.f("uCentre", centre, 2);
    f1("uKpx", Kpx);
    const int kn[3] = {L.kChi, L.kS, L.kEdgeN};
    u.i("uKN", kn, 3);
    const float ks[4] = {static_cast<float>(L.kSLo), static_cast<float>(L.kXc), static_cast<float>(L.kXlo), static_cast<float>(L.spin)};
    u.f("uKS", ks, 4);
    u.f("uDiscSgn", &L.discSgn, 1);                                  // 0.109.0
    u.f("uKO", L.kO, 4);
    i1("uDebug", L.debugDisc ? 2 : L.debug ? 1 : 0);
    i1("uSky", L.eqPaper ? 2 : (L.sky ? 1 : 0));
    i1("uDisc", kdisc ? 1 : 0);
    if (L.eqPaper) paperUniforms(p, L, Kpx, 0, 0);
    f1("uBright", std::clamp(L.bright, 0.0, 1.0));
    const float dr[4] = {static_cast<float>(L.rIn), static_cast<float>(L.rOut), static_cast<float>(L.discFLog0), static_cast<float>(L.discFDl)};
    u.f("uDR", dr, 4);
    const float dt[4] = {static_cast<float>(L.tScale), static_cast<float>(1 / L.white), static_cast<float>(L.colLog0), static_cast<float>(L.colDlog)};
    u.f("uDT", dt, 4);
    f1("uAll", L.allInvTsun);
    toneUniforms(u, L);
    const int dn[3] = {L.discFN, L.discC, 0};
    u.i("uDN", dn, 3);
    u.f("uFido", L.fido, 2);                                         // 0.84.0
    u.f("uDL", L.discLight, 4); u.f("uLimb", L.limb, 4, 11);                                      // 0.87.0: the disc's real light; the camera for each ray's Carter constant (R10)
    u.f("uCam", L.skyCam, 4);
    u.f("uMet", L.skyMet, 4);
    i1("uRaw", raw ? 1 : 0);
    const float hr[4] = {L.hgtR[0], L.hgtR[1], L.hgtR[2], hgt_.img && L.hgt && kC_.img && L.kC ? L.hgtR[3] : 0.0f};   // 0.95.0: the surface (none on the card: the plane)
    u.f("uHgtR", hr, 4);
    u.f("uHgtC", &L.hgtC, 1);                                              // 0.99.7
    VkDraw2D* d2 = c_->draw2d();
    const VkImageView sky = d2 ? d2->mapView(L.eqPaper ? Renderer2D::kEqPaperSlot : static_cast<int>(Map::Sky)) : VK_NULL_HANDLE;
    draw(cb, p, variant, {{"uTex", sky, d2 ? d2->mapSampler() : VK_NULL_HANDLE}, {"uKA", kA_.view, nearest_}, {"uKB", kB_.view, nearest_}, {"uKE", kE_.view, nearest_},
                    {"uKT", kT_.view, nearest_}, {"uDC", discC_.view, nearest_}, {"uDF", kF_.view, nearest_}, {"uKC", kC_.img ? kC_.view : white_.view, nearest_},
                    {"uHgt", hgt_.img ? hgt_.view : white_.view, nearest_}}, 0, 0, fbW, fbH);
}

// 0.56.0's skyPass: one pass of the spinning hole per pixel; (vx, vy, vw, vh): the viewport in the bound targets' pixels
void VkBlackHole::skyPass(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH, int ox, int oy, double scale, int mode, bool raw, int variant, int vx, int vy, int vw, int vh) {
    const int p = pSky;
    VkUniforms& u = prog_[p].u;
    const double ppp = fbW / ptW_;
    const double cxPx = std::round(L.cx * ppp), cyPx = std::round(L.cy * ppp), Kpx = L.kRad * ppp;
    const bool disc = L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    const auto f1 = [&](const char* n, double v) { const float x = static_cast<float>(v); u.f(n, &x, 1); };
    const auto i1 = [&](const char* n, int v) { u.i(n, &v, 1); };
    u.f("uCam", L.skyCam, 4);
    u.f("uDiscSgn", &L.discSgn, 1);                                  // 0.109.0
    u.f("uFido", L.fido, 2);                                         // 0.84.0
    u.f("uMet", L.skyMet, 4);
    u.f("uMet2", L.skyMet2, 4);
    setMat3T(p, "uKs", L.kM);
    const float centre[2] = {static_cast<float>((ox + cxPx) * scale), static_cast<float>((oy + fbH - cyPx) * scale)};
    u.f("uCentre", centre, 2);
    f1("uKpx", Kpx * scale);
    u.f("uKO", L.kO, 4);
    i1("uMode", mode);
    f1("uBright", std::clamp(L.bright, 0.0, 1.0));
    i1("uSky", L.eqPaper ? 2 : (L.sky ? 1 : 0));
    i1("uDisc", disc ? 1 : 0);
    const float dr[4] = {static_cast<float>(L.rIn), static_cast<float>(L.rOut), static_cast<float>(L.discFLog0), static_cast<float>(L.discFDl)};
    u.f("uDR", dr, 4);
    const float dt[4] = {static_cast<float>(L.tScale), static_cast<float>(1 / L.white), static_cast<float>(L.colLog0), static_cast<float>(L.colDlog)};
    u.f("uDT", dt, 4);
    f1("uAll", L.allInvTsun);
    u.f("uDL", L.discLight, 4); u.f("uLimb", L.limb, 4, 11);                                      // 0.87.0
    toneUniforms(u, L);
    u.f("uLP", L.lp, 4);
    const int dn[3] = {L.discFN, L.discC, 0};
    u.i("uDN", dn, 3);
    i1("uGasFoot", L.gasNoFoot ? 0 : 1);
    const bool cardWhite = L.whiteMode == 1 && disc && !sum_.empty() && mode == 0;
    i1("uWhiteMode", cardWhite ? 1 : 0);
    f1("uWhiteSet", L.white);
    const double st = L.expStep * ppp;
    const float samp[4] = {static_cast<float>(ox + 0.5 * st), static_cast<float>(st), static_cast<float>(oy + fbH - 0.5 * st), static_cast<float>(st)};
    u.f("uSamp", samp, 4);
    i1("uRaw", raw ? 1 : 0);
    i1("uOut1", variant == 1 ? 1 : 0);
    gasUniforms(u, L);
    if (L.eqPaper) paperUniforms(p, L, Kpx * scale, 0, 0);
    const float hr[4] = {L.hgtR[0], L.hgtR[1], L.hgtR[2], hgt_.img && L.hgt ? L.hgtR[3] : 0.0f};   // 0.95.0: the surface (none on the card: the plane)
    u.f("uHgtR", hr, 4);
    u.f("uHgtC", &L.hgtC, 1);                                              // 0.99.7
    VkDraw2D* d2 = c_->draw2d();
    const VkImageView sky = d2 ? d2->mapView(L.eqPaper ? Renderer2D::kEqPaperSlot : static_cast<int>(Map::Sky)) : VK_NULL_HANDLE;
    draw(cb, p, variant, {{"uTex", sky, d2 ? d2->mapSampler() : VK_NULL_HANDLE}, {"uDC", discC_.view, nearest_}, {"uDF", kF_.view, nearest_},
                          {"uWhite", cardWhite ? sum_.back().view : white_.view, nearest_}, {"uStreak", streak_.img ? streak_.view : white_.view, nearest_},
                          {"uHgt", hgt_.img ? hgt_.view : white_.view, nearest_}}, vx, vy, vw, vh);
}

// 0.56.0's skyExposure: the samples into the chain's first level, 4 x 4 blocks to their largest down to one texel, read back without waiting
bool VkBlackHole::exposure(VkCommandBuffer cb, int p, const LensSky& L, const std::function<void(int, int)>& sample) {
    if (prog_[pMaxDown].state != 2 || prog_[pExpSum].state != 2) return false;
    int nx = 0, ny = 0;
    for (double X = L.expStep / 2; X < ptW_; X += L.expStep) nx++;
    for (double Y = L.expStep / 2; Y < ptH_; Y += L.expStep) ny++;
    if (nx == 0 || ny == 0) return false;
    std::vector<int> w{nx}, h{ny};
    while (w.back() > 1 || h.back() > 1) { w.push_back((w.back() + 3) / 4); h.push_back((h.back() + 3) / 4); }   // (0.111.0: 16 x 16 blocks in fewer passes were slower: 0.72 ms, not 0.44)
    if (w != expW_ || h != expH_) {
        // (0.111.0: makeTex keeps each one's memory for the new size: dropping them all took about ten allocations at every step of a resize)
        const auto fit = [&](std::vector<Tex>& v, std::size_t n) { for (std::size_t k = n; k < v.size(); k++) dropTex(v[k]); v.resize(n); };
        fit(exp_, w.size());
        fit(sum_, std::max<std::size_t>(1, w.size() - 1));              // (0.70.0: the log-average's chain: the max chain's sizes after the first, at least one)
        for (std::size_t k = 0; k < w.size(); k++)
            if (!makeTex(exp_[k], w[k], h[k], kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the exposure's chain")) { fit(exp_, 0); fit(sum_, 0); expW_.clear(); return false; }
        for (std::size_t k = 0; k < sum_.size(); k++)
            if (!makeTex(sum_[k], w.size() > 1 ? w[k + 1] : 1, h.size() > 1 ? h[k + 1] : 1, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                         "the log-average's chain")) { fit(exp_, 0); fit(sum_, 0); expW_.clear(); return false; }
        expW_ = w; expH_ = h;
        expValid_ = false;                                                // (0.127.0: the new chain holds no exposure yet)
    }
    if (!beginFloat(cb, p, exp_[0], false)) return false;
    sample(nx, ny);
    end(cb);
    VkUniforms& u = prog_[pMaxDown].u;
    for (std::size_t k = 1; k < w.size(); k++) {
        use(cb, exp_[k - 1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        const int n[2] = {w[k - 1], h[k - 1]};
        u.i("uN", n, 2);
        begin(cb, {&exp_[k]}, 0, 0, w[k], h[k], false);
        draw(cb, pMaxDown, 1, {{"uTex", exp_[k - 1].view, nearest_}}, 0, 0, w[k], h[k]);
        end(cb);
    }
    // 0.70.0: the log-average (kExpSumFS): the samples (exp_[0]) with the brightest Y (exp_.back()) into ln(delta Ymax + Y), summed down to one texel
    use(cb, exp_[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    use(cb, exp_.back(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    VkUniforms& v = prog_[pExpSum].u;
    const float delta = static_cast<float>(L.toneDelta);
    v.f("uDelta", &delta, 1);
    for (std::size_t k = 0; k < sum_.size(); k++) {
        const Tex& from = k == 0 ? exp_[0] : sum_[k - 1];
        if (k > 0) use(cb, sum_[k - 1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        const int n[2] = {from.w, from.h}, first = k == 0 ? 1 : 0;
        v.i("uN", n, 2);
        v.i("uFirst", &first, 1);
        begin(cb, {&sum_[k]}, 0, 0, sum_[k].w, sum_[k].h, false);
        draw(cb, pExpSum, 1, {{"uTex", from.view, nearest_}, {"uMax", exp_.back().view, nearest_}}, 0, 0, sum_[k].w, sum_[k].h);
        end(cb);
    }
    skyStats_.expN = nx * ny;
    if (!whiteBuf_.busy) readBack(cb, sum_.back(), 0, 0, 1, 1, whiteBuf_);   // (one read-back at a time; a newer one waits for it)
    use(cb, sum_.back(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    return true;
}

// 0.72.0: the moving gas's uniforms (renderer2d.h LensSky::gas; render/shaders.h kGasPart); off: uGas 0 and no crossing timed
void VkBlackHole::gasUniforms(VkUniforms& u, const LensSky& L) {
    const int on = L.gas ? 1 : 0;
    u.i("uGas", &on, 1);
    u.f("uGasTau", &L.gasTau, 1);
    u.f("uGasCam", &L.gasCam, 1);
    const float none[2] = {0, 0};
    u.f("uTimeR", L.gas || L.eqPaper ? L.timeR : none, 2);   // 0.101.1: the Equations paper's ink needs each crossing's phi and t too
    u.f("uGasT", L.gasT, 4);
    u.f("uGasC", L.gasC, 4);
    u.f("uGasG", L.gasG, 4);
    u.f("uStrkV", L.strkV, 4, 8);
    u.f("uStrkW", L.strkW, 4, 2);
    u.f("uStrkB", L.strkB, 4, 17);
    u.f("uGasE1", L.gasE1, 3);
    u.f("uGasE2", L.gasE2, 3);
}

// 0.101.1: the Equations paper's numbers (renderer2d.h LensSky papA ..; render/shaders.h kDiscLightPart): its angles in the pass's pixels (kpx per radian)
void VkBlackHole::paperUniforms(int p, const LensSky& L, double kpx, double, double) {
    VkUniforms& u = prog_[p].u;
    const float a[4] = {L.papA[0], L.papA[1], static_cast<float>(L.papA[2] * kpx), L.papA[3]};   // (0.110.0: w the disc's signed spin)
    const float b[4] = {static_cast<float>(L.papC[0] * kpx), static_cast<float>(L.papC[1] * kpx), 0.0f, 0.0f};
    u.f("uPapA", a, 4);
    u.f("uPapB", b, 4);
    setMat3T(p, "uPapM", L.papM);
    u.f("uPapR", L.papR, 4, 4);
}

// 0.79.0: the streaks' field (once: it never changes) and the thickness table (when a new one comes)
void VkBlackHole::gasTextures(VkCommandBuffer cb, const LensSky& L) {
    if (L.gas && L.streak && !streak_.img && L.streakW > 0 && L.streakH > 0 && L.streak->size() == static_cast<std::size_t>(L.streakW) * L.streakH)
        upload(cb, streak_, L.streakW, L.streakH, kR32, L.streak->data(), 1, "the streaks' field");
    if (L.hgt && !L.hgt->empty() && L.hgtVersion != hgtVer_) {
        upload(cb, hgt_, static_cast<int>(L.hgt->size()), 1, kR32, L.hgt->data(), 1, "the disc's thickness");
        hgtVer_ = L.hgtVersion;
    }
    if (L.retF && !L.retF->empty() && L.retVersion != retVer_) {             // 0.87.0
        upload(cb, ret_, static_cast<int>(L.retF->size()), 1, kR32, L.retF->data(), 1, "the returning light");
        retVer_ = L.retVersion;
    }
}

// 0.70.0: the camera curve's uniforms (renderer2d.h LensSky::tone; render/shaders.h cardExposure, toneRGB)
void VkBlackHole::toneUniforms(VkUniforms& u, const LensSky& L) {
    const int tone = L.tone;
    const float ev = static_cast<float>(L.ev), key = static_cast<float>(L.toneKey), lw = static_cast<float>(L.toneLw);
    u.i("uTone", &tone, 1);
    u.f("uEV", &ev, 1);
    u.f("uKey", &key, 1);
    u.f("uLw", &lw, 1);
}

// 0.56.0's skyTimes: what has come back from the card without waiting: the pass's times and the exposure's texel
void VkBlackHole::times() {
    while (qTail_ < qHead_) {
        const int t = qTail_ % 4;
        if (!c_->done(qTicket_[t])) break;
        if (timestamps_) {
            std::uint64_t r[4] = {0, 0, 0, 0};                         // (value, available) twice
            const VkResult res = vkGetQueryPoolResults(dev_, queries_, static_cast<std::uint32_t>(2 * t), 2, sizeof r, r, 2 * sizeof(std::uint64_t),
                                                       VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
            if (res == VK_NOT_READY || !r[1] || !r[3]) break;
            const std::uint64_t a = r[0] & tsMask_, b = r[2] & tsMask_;
            const double ms = b > a ? static_cast<double>(b - a) * tsPeriodNs_ / 1e6 : 0, sc = qScale_[t];
            skyStats_.lastMs = ms;
            skyStats_.fullMs = ms / (sc * sc);
        }
        skyStats_.timed++;                                             // (no timestamps on this queue: counted, with no time: fullMs stays -1)
        qTail_++;
    }
    if (whiteBuf_.busy && c_->done(whiteBuf_.ticket)) {
        whiteBuf_.busy = false;
        const float* v = static_cast<const float*>(whiteBuf_.b.map);
        if (v) {
            skyStats_.white = v[0] > 0 ? v[0] : 0;                    // (0.70.0: 0 when the samples held no light, no longer 1: the view keeps its last good one)
            skyStats_.whiteY = v[1];
            skyStats_.logAvg = v[3] > 0.5 ? std::exp(static_cast<double>(v[2]) / static_cast<double>(v[3])) : 0;
            skyStats_.whiteReads++;
        }
    }
}

// 0.56.0's skyPicture: the mask, the exposure first (whiteMode 1), then the pass, timed; THE RESOLUTION RULE of 0.56.2 (renderer2d.cpp has it in full)
void VkBlackHole::skyPicture(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH, bool raw) {
    if (!mask_.img || mask_.w != fbW || mask_.h != fbH)
        if (!makeTex(mask_, fbW, fbH, kR8, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the open-sky mask")) return;
    const bool disc = L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    // 0.127.0: the keys of this picture's ray and exposure (vk_blackhole.h SkyKey). PL_VK_CARDFAIL=skycache: neither the cache nor the exposure kept.
    const bool killed = forced("skycache");
    const SkyKey tk = traceKey(L, fbW, fbH);
    if (L.whiteMode == 1 && disc) {
        const SkyKey ek = expKey(L, tk);
        if (!killed && expValid_ && !sum_.empty() && lastExpKey_ == ek) skyStats_.expSkips++;   // (no input of the samples changed: the same exposure, bit for bit)
        else {
            const auto e0 = std::chrono::steady_clock::now();
            expValid_ = exposure(cb, pSky, L, [&](int nx, int ny) { skyPass(cb, L, fbW, fbH, 0, 0, 1, 10, false, 1, 0, 0, nx, ny); });
            if (expValid_) { lastExpKey_ = ek; skyStats_.expRuns++; }
            skyStats_.expMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - e0).count();
        }
    }
    passStamp(cb, 1);
    // 0.127.0: the cache. A new ray key: the sky pass as before (nothing kept, nothing made). The same key as the last picture's (only the yaw, the gas's
    // clock or the look changed): the cache's fill pipeline is started on a worker (the sky pass meanwhile); once made, the cache is filled once for the
    // key (path 1) and then read alone (path 2) until the key changes. Always at full resolution: path 2 is a few texel reads a pixel.
    // 0.128.0: the cache is made and filled only once the key has stayed for Renderer2D::kSkyCacheSettleFrames pictures in a row (0.127.0: at the second).
    // While a window is resized the size changes every few frames: no 448 MB cache is made for a size that is gone a moment later. A cache already
    // filled for this key and size is read from the second picture, as before (nothing is made).
    int path = 0;
    const bool same = prevTraceKey_.set && tk == prevTraceKey_;
    traceSteady_ = same ? std::min(traceSteady_ + 1, 1 << 20) : 1;
    if (!killed && !L.eqPaper && same && cacheCaps_) {
        if (prog_[pSkyPop].state == 0) startWorker(pSkyPop, nullptr, "the sky cache's fill pipeline");
        if (cacheValid_ && cacheKey_ == tk && cacheW_ == fbW && cacheH_ == fbH) path = 2;
        else if (traceSteady_ >= Renderer2D::kSkyCacheSettleFrames && prog_[pSkyPop].state == 2 && cacheMake(fbW, fbH)) path = 1;
    }
    prevTraceKey_ = tk;
    skyStats_.cachePath = path;
    if (path != 0) {
        if (path == 1) {
            begin(cb, {&skyC_[0], &skyC_[1], &skyC_[2], &skyC_[3], &skyC_[4], &skyC_[5], &skyC_[6], &skyC_[7]}, 0, 0, fbW, fbH, true);
            cachePass(cb, L, fbW, fbH, true, raw);
            end(cb);
            cacheKey_ = tk; cacheValid_ = true;
            skyStats_.cachePops++;
        } else skyStats_.cacheShades++;
        for (Tex& t : skyC_) use(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        begin(cb, {&lensTex_, &layer_[0], &layer_[1], &mask_}, 0, 0, fbW, fbH, false);
        cachePass(cb, L, fbW, fbH, false, raw);
        end(cb);
        skyStats_.scale = 1;
        passStamp(cb, 2);
        skyStats_.draws++;                                             // (not timed: the sky pass's time stays the full trace's, for the resolution rule)
        return;
    }
    double scale = 1;
    if (L.moving && L.lowRes && linearFloat_) {                       // (a card that cannot filter float pictures: every pixel always)
        const double full = L.slowMs > 0 ? L.slowMs : skyStats_.fullMs;
        if (full > L.sharpMs && L.frameBudgetMs > 0 && full > L.frameBudgetMs) scale = std::clamp(std::floor(std::sqrt(L.frameBudgetMs / full) * 8) / 8, 0.25, 1.0);
    }
    skyStats_.scale = scale;
    const bool timed = qHead_ - qTail_ < 4;
    const int slot = qHead_ % 4;
    if (timed && timestamps_) {
        vkCmdResetQueryPool(cb, queries_, static_cast<std::uint32_t>(2 * slot), 2);
        vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries_, static_cast<std::uint32_t>(2 * slot));
    }
    if (scale >= 1) {
        begin(cb, {&lensTex_, &layer_[0], &layer_[1], &mask_}, 0, 0, fbW, fbH, false);
        skyPass(cb, L, fbW, fbH, 0, 0, 1, 0, raw, 0, 0, 0, fbW, fbH);
        end(cb);
    } else {
        const int w = std::max(1, static_cast<int>(std::ceil(fbW * scale))), h = std::max(1, static_cast<int>(std::ceil(fbH * scale)));
        if (low_[0].w != w || low_[0].h != h || !low_[0].img) {
            const VkFormat fmt[4] = {kRgba8, kF32, kF32, kR8};
            for (int k = 0; k < 4; k++) if (!makeTex(low_[k], w, h, fmt[k], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "a lower-resolution layer")) return;
        }
        begin(cb, {&low_[0], &low_[1], &low_[2], &low_[3]}, 0, 0, w, h, false);
        skyPass(cb, L, fbW, fbH, 0, 0, scale, 0, raw, 0, 0, 0, w, h);
        end(cb);
        Tex* full[4] = {&lensTex_, &layer_[0], &layer_[1], &mask_};      // stretched over the picture's own layers (bilinear)
        const int variant[4] = {0, 1, 1, 2};
        for (int k = 0; k < 4; k++) {
            use(cb, low_[k], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
            begin(cb, {full[k]}, 0, 0, fbW, fbH, false);
            draw(cb, pCopy, variant[k], {{"uTex", low_[k].view, linear_}}, 0, 0, fbW, fbH);
            end(cb);
        }
        skyStats_.lowDraws++;
    }
    passStamp(cb, 2);
    if (timed) {
        if (timestamps_) vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries_, static_cast<std::uint32_t>(2 * slot + 1));
        qScale_[slot] = scale;
        qTicket_[slot] = c_->pending();
        qHead_++;
    }
    skyStats_.draws++;
}

// =====================================================================================================================================================
// 0.127.0: the sky pass's cache (vk_blackhole.h SkyKey; shaders.h kKerrSkyCachePopPart has the layout and why it holds)
// =====================================================================================================================================================
bool VkBlackHole::SkyKey::operator==(const SkyKey& o) const {
    if (!set || !o.set || v != o.v) return false;
    for (int k = 0; k < 4; k++) if (!(std::fabs(static_cast<double>(kO[k]) - static_cast<double>(o.kO[k])) <= 2.5e-7)) return false;
    return true;
}

// every input of kKerrSkyCachePopFS (the ray, its crossings, their coverage, shift, emission angle, footprint and tilt): the picture's size in pixels and
// points, the centre and scale, the camera, the metric, the disc's edges and surface, the disc's direction, the held camera's shift, the limb table, the
// radii whose crossings are timed (the moving gas), and that the sky is not the Equations paper
VkBlackHole::SkyKey VkBlackHole::traceKey(const LensSky& L, int fbW, int fbH) const {
    SkyKey k;
    k.set = true;
    const bool disc = L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    std::vector<double>& v = k.v;
    v.reserve(96);
    for (double x : {double(fbW), double(fbH), ptW_, ptH_, L.cx, L.cy, L.kRad, disc ? 1.0 : 0.0, L.rIn, L.rOut, double(L.hgtVersion), double(L.hgtC), double(L.discSgn),
                     L.eqPaper ? 1.0 : 0.0, hgt_.img && L.hgt ? double(L.hgtR[3]) : 0.0})
        v.push_back(x);
    for (int i = 0; i < 4; i++) { v.push_back(L.skyCam[i]); v.push_back(L.skyMet[i]); v.push_back(L.skyMet2[i]); }
    for (int i = 0; i < 3; i++) v.push_back(L.hgtR[i]);
    for (int i = 0; i < 2; i++) { v.push_back(L.fido[i]); v.push_back(L.gas ? L.timeR[i] : 0.0f); }
    for (float x : L.limb) v.push_back(x);
    std::copy(L.kO, L.kO + 4, k.kO);
    return k;
}

// the exposure's samples (kKerrSkyFS uMode 10: the first crossing's light before the white, no moving gas, no yaw): the ray's key and the disc's light
VkBlackHole::SkyKey VkBlackHole::expKey(const LensSky& L, const SkyKey& trace) const {
    SkyKey k = trace;
    for (double x : {double(L.discFVersion), L.discFLog0, L.discFDl, double(L.discFN), double(L.colVersion), L.colLog0, L.colDlog, double(L.discC), L.tScale,
                     L.allInvTsun, L.expStep, L.toneDelta, double(L.whiteMode)})
        k.v.push_back(x);
    for (float x : L.discLight) k.v.push_back(x);
    return k;
}

// the owner's rule: the cache only where VK_EXT_memory_budget reports at least 3 times its size free in a device-local heap
bool VkBlackHole::cacheAllowed(int fbW, int fbH, std::string& why) {
    const VkDevCtx& x = c_->ctx();
    const double bytes = double(fbW) * double(fbH) * kCacheBytesPerPixel;
    if (!x.memBudget || !vkGetPhysicalDeviceMemoryProperties2) { why = "VK_EXT_memory_budget is not on this device (its free memory is not known)"; return false; }
    VkPhysicalDeviceMemoryBudgetPropertiesEXT bp{};
    bp.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;
    VkPhysicalDeviceMemoryProperties2 mp{};
    mp.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
    mp.pNext = &bp;
    vkGetPhysicalDeviceMemoryProperties2(x.phys, &mp);
    double best = 0;
    for (std::uint32_t i = 0; i < mp.memoryProperties.memoryHeapCount && i < VK_MAX_MEMORY_HEAPS; i++)
        if (mp.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
            best = std::max(best, bp.heapBudget[i] > bp.heapUsage[i] ? double(bp.heapBudget[i] - bp.heapUsage[i]) : 0.0);
    if (best < 3 * bytes) {
        char b[200];
        std::snprintf(b, sizeof b, "%.0f MB free in video memory, under 3 times the cache's %.0f MB", best / 1e6, bytes / 1e6);
        why = b;
        return false;
    }
    return true;
}

bool VkBlackHole::cacheMake(int fbW, int fbH) {
    if (skyC_[0].img && cacheW_ == fbW && cacheH_ == fbH) return true;
    if (cacheDenied_) return false;                                    // (asked again only after a new size or a release)
    releaseCache();
    std::string why;
    bool ok = cacheAllowed(fbW, fbH, why);
    for (int k = 0; ok && k < kCacheTargets; k++)
        ok = makeTex(skyC_[k], fbW, fbH, kCacheFmt[k], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the sky cache");
    if (!ok) {
        releaseCache();
        cacheDenied_ = true;
        cacheWhy_ = why.empty() ? "its images could not be made" : why;
        std::printf("PLVKBH skycache off at %dx%d: %s\n", fbW, fbH, cacheWhy_.c_str());
        std::fflush(stdout);
        return false;
    }
    cacheW_ = fbW; cacheH_ = fbH;
    cacheWhy_.clear();
    skyStats_.cacheMB = double(fbW) * double(fbH) * kCacheBytesPerPixel / 1e6;   // (MB of 10^6 bytes: 448.6 at 2560 x 1369)
    std::printf("PLVKBH skycache made %dx%d %.1f MB\n", fbW, fbH, skyStats_.cacheMB);
    std::fflush(stdout);
    return true;
}

void VkBlackHole::releaseCache() {
    if (!dev_ || !c_) return;
    bool had = false;
    for (Tex& t : skyC_) { had = had || t.img || t.mem; dropTex(t); }
    cacheValid_ = false; cacheDenied_ = false;
    cacheW_ = cacheH_ = 0;
    cacheKey_ = SkyKey(); prevTraceKey_ = SkyKey();
    if (had) { skyStats_.cacheReleases++; skyStats_.cacheMB = 0; }
}

// the fill (pop: kKerrSkyCachePopFS into the 8 targets) or the picture (kKerrSkyCacheShadeFS into the sky pass's 4): skyPass's uniforms at scale 1, mode 0
void VkBlackHole::cachePass(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH, bool pop, bool raw) {
    const int p = pop ? pSkyPop : pSkyShade;
    VkUniforms& u = prog_[p].u;
    const double ppp = fbW / ptW_;
    const double cxPx = std::round(L.cx * ppp), cyPx = std::round(L.cy * ppp), Kpx = L.kRad * ppp;
    const bool disc = L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    const auto f1 = [&](const char* n, double v) { const float x = static_cast<float>(v); u.f(n, &x, 1); };
    const auto i1 = [&](const char* n, int v) { u.i(n, &v, 1); };
    const float dr[4] = {static_cast<float>(L.rIn), static_cast<float>(L.rOut), static_cast<float>(L.discFLog0), static_cast<float>(L.discFDl)};
    u.f("uDR", dr, 4);
    u.f("uLimb", L.limb, 4, 11);
    if (pop) {
        u.f("uCam", L.skyCam, 4);
        u.f("uMet", L.skyMet, 4);
        u.f("uMet2", L.skyMet2, 4);
        u.f("uDiscSgn", &L.discSgn, 1);
        u.f("uFido", L.fido, 2);
        const float centre[2] = {static_cast<float>(cxPx), static_cast<float>(fbH - cyPx)};
        u.f("uCentre", centre, 2);
        f1("uKpx", Kpx);
        u.f("uKO", L.kO, 4);
        const float none[2] = {0, 0};
        u.f("uTimeR", L.gas ? L.timeR : none, 2);
        const float hr[4] = {L.hgtR[0], L.hgtR[1], L.hgtR[2], hgt_.img && L.hgt ? L.hgtR[3] : 0.0f};
        u.f("uHgtR", hr, 4);
        u.f("uHgtC", &L.hgtC, 1);
        draw(cb, p, 0, {{"uHgt", hgt_.img ? hgt_.view : white_.view, nearest_}}, 0, 0, fbW, fbH);
        return;
    }
    setMat3T(p, "uKs", L.kM);
    f1("uBright", std::clamp(L.bright, 0.0, 1.0));
    i1("uSky", L.sky ? 1 : 0);
    i1("uDisc", disc ? 1 : 0);
    const float dt[4] = {static_cast<float>(L.tScale), static_cast<float>(1 / L.white), static_cast<float>(L.colLog0), static_cast<float>(L.colDlog)};
    u.f("uDT", dt, 4);
    f1("uAll", L.allInvTsun);
    u.f("uDL", L.discLight, 4);
    toneUniforms(u, L);
    const int dn[3] = {L.discFN, L.discC, 0};
    u.i("uDN", dn, 3);
    i1("uGasFoot", L.gasNoFoot ? 0 : 1);
    const bool cardWhite = L.whiteMode == 1 && disc && !sum_.empty();
    i1("uWhiteMode", cardWhite ? 1 : 0);
    i1("uRaw", raw ? 1 : 0);
    gasUniforms(u, L);
    VkDraw2D* d2 = c_->draw2d();
    const VkImageView sky = d2 ? d2->mapView(static_cast<int>(Map::Sky)) : VK_NULL_HANDLE;
    draw(cb, p, 0, {{"uTex", sky, d2 ? d2->mapSampler() : VK_NULL_HANDLE}, {"uDC", discC_.view, nearest_}, {"uDF", kF_.view, nearest_},
                    {"uWhite", cardWhite ? sum_.back().view : white_.view, nearest_}, {"uStreak", streak_.img ? streak_.view : white_.view, nearest_},
                    {"uCSky", skyC_[0].view, nearest_}, {"uC0a", skyC_[1].view, nearest_}, {"uC0b", skyC_[2].view, nearest_}, {"uC1a", skyC_[3].view, nearest_},
                    {"uC1b", skyC_[4].view, nearest_}, {"uC2a", skyC_[5].view, nearest_}, {"uC3a", skyC_[6].view, nearest_}, {"uC23b", skyC_[7].view, nearest_}},
         0, 0, fbW, fbH);
}

// the disc's light averaged over blocks of b pixels into glareSrc_ (nx x ny)
void VkBlackHole::glareDown(VkCommandBuffer cb, int fbW, int fbH, int b, int nx, int ny) {
    if (glareSrc_.w != nx || glareSrc_.h != ny || !glareSrc_.img)
        if (!makeTex(glareSrc_, nx, ny, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the glare's blocks")) return;
    glareB_ = b;
    VkUniforms& u = prog_[pGlareDown].u;
    const int sz[2] = {fbW, fbH};
    u.i("uSize", sz, 2);
    u.i("uB", &b, 1);
    const int pairs = linearFloat_ && b % 2 == 0 ? 1 : 0;
    u.i("uPairs", &pairs, 1);
    use(cb, layer_[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    begin(cb, {&glareSrc_}, 0, 0, nx, ny, false);
    draw(cb, pGlareDown, 1, {{"uTex", layer_[0].view, pairs ? linear_ : nearest_}}, 0, 0, nx, ny);
    end(cb);
}

void VkBlackHole::glareUpload(VkCommandBuffer cb, int nx, int ny, const std::vector<float>& veil) {
    upload(cb, glareVeil_, nx, ny, kF32, veil.data(), 3, "the glare's veil");
    glareNx_ = nx; glareNy_ = ny;
    veilCard_ = false;
}

// 0.103.0, 0.111.0 (split from glareOnCard): the card's tables for this job: on the card now; made on their own thread (null while they are)
VkBlackHole::GlareTabKey VkBlackHole::glareTabKey(const GlareJob& j) const {
    GlareTabKey key;
    key.b = j.b; key.fbW = j.fbW; key.fbH = j.fbH; key.K = j.K; key.cx = j.cx; key.cy = j.cy; key.tables = j.tables;
    return key;
}
bool VkBlackHole::glareTabsHere(const GlareJob& j) const { return j.b == glareTabB_ && j.K == glareTabK_ && glareNear_.img && glareCorr_.img; }
const VkBlackHole::GlareTabs* VkBlackHole::glareTabsAsk(const GlareJob& j) {
    return glareTabs_.get(glareTabKey(j), [](const GlareTabKey& k, GlareTabs& t) { k.tables(k.fbW, k.fbH, k.cx, k.cy, k.K, t.nearT, t.corr, t.eye); });
}

// 0.85.5: the veil on the card (light.cpp glareVeil's levels and pairs; render/shaders.h kGlareLevelFS, kGlareSumFS), recorded after glareDown in the same
// batch: no read-back, nothing on the processor but the tables (made again only when the finest block or the pixels per radian change)
// 0.125.0: src: the blocks' mean light (glareSrc_; or the picture's own disc light, layer_[0], when the block is one pixel: glareRecord).
// 0.126.0: the levels and sums by the fragment passes only (0.125.0's compute shaders were 5.6 times slower on an RX 9060 XT: ROADMAP.md).
bool VkBlackHole::glareOnCard(VkCommandBuffer cb, const GlareJob& j, Tex& src0) {
    if (!glareCard() || !j.tables || !src0.img || !cb || j.nx <= 0 || j.ny <= 0) return false;
    constexpr int kCW = 23;                                              // light.cpp: 2 kCorrR + 1 flat ratios each way
    if (!glareTabsHere(j)) {
        GlareTabs now;
        const GlareTabs* got = nullptr;
        if (glareTabsWait_) { const GlareTabKey k = glareTabKey(j); k.tables(k.fbW, k.fbH, k.cx, k.cy, k.K, now.nearT, now.corr, now.eye); got = &now; }
        else got = glareTabsAsk(j);                                     // 0.103.0: null while they are made (the processor's veil meanwhile)
        if (!got) return false;
        const std::vector<float>& nearT = got->nearT;
        const std::vector<float>& corr = got->corr;
        const double eye[2] = {got->eye[0], got->eye[1]};
        if (nearT.empty() || corr.size() != static_cast<std::size_t>(kCW * kCW) || nearT.size() > c_->limits().maxImageDimension2D) return false;
        upload(cb, glareNear_, static_cast<int>(nearT.size()), 1, kR32, nearT.data(), 1, "the glare's near weights");
        upload(cb, glareCorr_, kCW, kCW, kR32, corr.data(), 1, "the glare's flat ratios");
        if (!glareNear_.img || !glareCorr_.img) return false;
        glareTabB_ = j.b; glareTabK_ = j.K;
        glareEye_[0] = static_cast<float>(eye[0]); glareEye_[1] = static_cast<float>(eye[1]);
    }
    // the levels (light.cpp: each 4 x 4 blocks of the one below, up to a grid of at most 6 x 6)
    std::vector<std::array<int, 3>> dims;
    for (int nx = j.nx, ny = j.ny, f = 1;; nx = (nx + 3) / 4, ny = (ny + 3) / 4, f *= 4) {
        dims.push_back({nx, ny, f});
        if (nx <= 6 && ny <= 6) break;
    }
    for (std::size_t l = dims.size(); l < gL_.size(); l++) for (Tex* t : {&gL_[l].E, &gL_[l].D, &gL_[l].M1, &gL_[l].M2, &gL_[l].S}) dropTex(*t);
    gL_.resize(dims.size());
    const VkImageUsageFlags use2 = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;   // (0.126.0: no storage use: AMD keeps colour compression)
    for (std::size_t l = 0; l < dims.size(); l++) {
        GlareLevel& g = gL_[l];
        const int nx = dims[l][0], ny = dims[l][1], sx = l == 0 ? nx : 3 * nx, sy = l == 0 ? ny : 3 * ny;
        const bool fine = l == 0;                                       // 0.111.0: the finest has no light or spread of its own: glareSrc_ and D.w (kGlareGeoPart)
        if (g.nx != nx || g.ny != ny || (!fine && (!g.E.img || !g.M1.img)) || !g.D.img || !g.M2.img || !g.S.img || g.S.w != sx || g.S.h != sy) {
            g.nx = g.ny = 0;
            if (fine) glareGeoOk_ = false;
            if ((!fine && (!makeTex(g.E, nx, ny, kF32, use2, "the glare's levels") || !makeTex(g.M1, nx, ny, kF32, use2, "the glare's levels"))) ||
                !makeTex(g.D, nx, ny, kF32, use2, "the glare's levels") || !makeTex(g.M2, nx, ny, kRg32, use2, "the glare's levels") ||
                !makeTex(g.S, sx, sy, kF32, use2 | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the glare's veil on the card")) return false;
            g.nx = nx; g.ny = ny;
        }
        g.f = dims[l][2];
    }
    const auto common = [&](VkUniforms& u, const GlareLevel& g) {
        const int size[2] = {j.fbW, j.fbH}, n[2] = {g.nx, g.ny};
        const float c[2] = {static_cast<float>(j.cx), static_cast<float>(j.cy)}, k = static_cast<float>(j.K);
        u.i("uSize", size, 2); u.f("uC", c, 2); u.f("uK", &k, 1); u.i("uB", &j.b, 1); u.f("uEye", glareEye_, 2); u.i("uN", n, 2); u.i("uF", &g.f, 1);
    };
    const auto read = [&](Tex& t) { use(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT); };
    const int top = static_cast<int>(gL_.size()) - 1;
    const std::array<double, 7> geo = {double(j.fbW), double(j.fbH), j.cx, j.cy, j.K, double(j.b), double(top)};
    if (!glareGeoOk_ || geo != glareGeo_) {                             // 0.111.0: the finest level's geometry, once (kGlareGeoPart)
        GlareLevel& g = gL_[0];
        common(prog_[pGlareGeo].u, g);
        begin(cb, {&g.D, &g.M2}, 0, 0, g.nx, g.ny, false);
        draw(cb, pGlareGeo, 0, {}, 0, 0, g.nx, g.ny);
        end(cb);
        glareGeo_ = geo; glareGeoOk_ = true;
    }
    for (int l = 1; l <= top; l++) {                                    // each level's light, directions and spreads (0.111.0: above the finest)
        GlareLevel& g = gL_[static_cast<std::size_t>(l)];
        GlareLevel* c = l > 1 ? &gL_[static_cast<std::size_t>(l - 1)] : nullptr;   // (null: the finest level: glareSrc_ and its D)
        Tex& cD = gL_[static_cast<std::size_t>(l - 1)].D;
        VkUniforms& u = prog_[pGlareLevel].u;
        common(u, g);
        const int nc[2] = {gL_[static_cast<std::size_t>(l - 1)].nx, gL_[static_cast<std::size_t>(l - 1)].ny};
        u.i("uNc", nc, 2);
        Tex& src = c ? c->E : src0;                                    // 0.100.2: the four textures in one pass (kGlareLevelPart)
        read(src);
        read(cD);
        if (c) { read(c->M1); read(c->M2); }
        begin(cb, {&g.E, &g.D, &g.M1, &g.M2}, 0, 0, g.nx, g.ny, false);
        draw(cb, pGlareLevel, 0, {{"uSrc", src.view, nearest_}, {"uCD", cD.view, nearest_}, {"uCM1", c ? c->M1.view : VK_NULL_HANDLE, nearest_},
                                  {"uCM2", c ? c->M2.view : VK_NULL_HANDLE, nearest_}}, 0, 0, g.nx, g.ny);
        end(cb);
    }
    passStamp(cb, 4);
    for (int l = top; l >= 0; l--) {                                    // the veil, top level first
        if (l == 0) passStamp(cb, 5);
        GlareLevel& g = gL_[static_cast<std::size_t>(l)];
        GlareLevel* pa = l < top ? &gL_[static_cast<std::size_t>(l + 1)] : nullptr;
        const Prog sum = l == 0 ? pGlareFine : pGlareSum;
        VkUniforms& u = prog_[sum].u;
        common(u, g);
        const int isTop = l == top ? 1 : 0;
        u.i("uTop", &isTop, 1);
        Tex& E = l == 0 ? src0 : g.E;                                   // 0.111.0: the finest: the blocks' mean light
        for (Tex* t : {&E, &g.D, &g.M1, &g.M2, &glareNear_, &glareCorr_}) read(*t);
        if (pa) { read(pa->S); read(pa->E); }
        begin(cb, {&g.S}, 0, 0, g.S.w, g.S.h, false);
        draw(cb, sum, 1, {{"uE", E.view, nearest_}, {"uD", g.D.view, nearest_}, {"uM1", g.M1.img ? g.M1.view : VK_NULL_HANDLE, nearest_}, {"uM2", g.M2.view, nearest_},
                                {"uPS", pa ? pa->S.view : VK_NULL_HANDLE, nearest_}, {"uPE", pa ? pa->E.view : VK_NULL_HANDLE, nearest_},
                                {"uNear", glareNear_.view, nearest_}, {"uCorr", glareCorr_.view, nearest_}},
             0, 0, g.S.w, g.S.h);
        end(cb);
    }
    passStamp(cb, 6);
    glareNx_ = j.nx; glareNy_ = j.ny; glareB_ = j.b;
    veilCard_ = true;
    return true;
}

// 0.55.4's makeGlare, all in this frame (the automatic checks): the blocks drawn, read back (the batch waited for), the veil
void VkBlackHole::makeGlare(const LensSky& L, int fbW, int fbH) {
    const auto t0 = std::chrono::steady_clock::now();
    const double ppp = fbW / ptW_;
    const double cxPx = std::round(L.cx * ppp), cyGl = fbH - std::round(L.cy * ppp), Kpx = L.kRad * ppp;
    const int b = std::max(1, L.glareBlock(fbW, fbH, cxPx, cyGl, Kpx)), nx = (fbW + b - 1) / b, ny = (fbH + b - 1) / b;
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    glareDown(cb, fbW, fbH, b, nx, ny);
    readBack(cb, glareSrc_, 0, 0, nx, ny, glareBuf_);
    { app::FrameCostLabel l("the glare's blocks, read back in the frame"); c_->flush(true); }
    glareBuf_.busy = false;
    const float* rgba = static_cast<const float*>(glareBuf_.b.map);
    std::vector<float> src(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny) * 3), veil;
    if (rgba) for (std::size_t q = 0; q < src.size() / 3; q++) for (int k = 0; k < 3; k++) src[3 * q + static_cast<std::size_t>(k)] = rgba[4 * q + static_cast<std::size_t>(k)];
    const double readMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    double out[3] = {0, 0, 0};
    L.glareVeil(fbW, fbH, cxPx, cyGl, Kpx, src, veil, out);
    if (veil.size() != src.size()) veil.assign(src.size(), 0.0f);
    glareUpload(c_->cmd(), nx, ny, veil);
    glareStats_.b = b; glareStats_.nx = nx; glareStats_.ny = ny; glareStats_.readMs = readMs; glareStats_.veilMs = out[0];
    glareStats_.spread = out[1]; glareStats_.laid = out[2]; glareStats_.made++;
    glareStats_.waitMs = glareStats_.frameMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    glareValid_ = true;
    composed_ = false;
}

void VkBlackHole::glareWant(const LensSky& L, int fbW, int fbH) {
    const double ppp = fbW / ptW_;
    GlareJob j;
    j.fbW = fbW; j.fbH = fbH;
    j.cx = std::round(L.cx * ppp); j.cy = fbH - std::round(L.cy * ppp); j.K = L.kRad * ppp;
    j.b = std::max(1, L.glareBlock(fbW, fbH, j.cx, j.cy, j.K)); j.nx = (fbW + j.b - 1) / j.b; j.ny = (fbH + j.b - 1) / j.b;
    j.veil = L.glareVeil; j.lower = L.glareThread; j.tables = L.glareTables;
    j.gen = ++glareGen_;
    want_ = j;
}

// 0.55.5's glarePump, never waiting: the newest picture's blocks are drawn and copied back in the batch after the picture (stage 3: read back under way);
// once that batch is done the veil is made on its own thread (stage 2) and shown if its picture is still the newest
void VkBlackHole::glarePump() {
    const auto t0 = std::chrono::steady_clock::now();
    const auto since = [](std::chrono::steady_clock::time_point a) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); };
    if (glareStage_ == 2 && glareDone_.load()) {
        glareThread_.join();
        glareStage_ = 0;
        if (job_.gen == want_.gen || (job_.gasOnly && want_.gasOnly && job_.nx == want_.nx && job_.ny == want_.ny)) {
            if (glareVeilBuf_.size() != glareSrcBuf_.size()) glareVeilBuf_.assign(glareSrcBuf_.size(), 0.0f);
            glareUpload(c_->cmd(), job_.nx, job_.ny, glareVeilBuf_);
            glareStats_.b = job_.b; glareStats_.nx = job_.nx; glareStats_.ny = job_.ny; glareStats_.veilMs = glareOut_[0];
            glareStats_.spread = glareOut_[1]; glareStats_.laid = glareOut_[2]; glareStats_.made++;
            glareStats_.waitMs = since(glareT0_);
            glareValid_ = true;
            composed_ = false;
        }
    }
    if (glareStage_ == 3 && c_->done(glareBuf_.ticket)) {                // the blocks are back: the veil on its own thread
        glareStage_ = 0;
        glareBuf_.busy = false;
        if ((job_.gen == want_.gen || (job_.gasOnly && want_.gasOnly && job_.nx == want_.nx && job_.ny == want_.ny)) && glareBuf_.b.map) {
            const std::size_t n = static_cast<std::size_t>(job_.nx) * static_cast<std::size_t>(job_.ny);
            const float* rgba = static_cast<const float*>(glareBuf_.b.map);
            glareSrcBuf_.resize(n * 3);
            for (std::size_t q = 0; q < n; q++) for (int k = 0; k < 3; k++) glareSrcBuf_[3 * q + static_cast<std::size_t>(k)] = rgba[4 * q + static_cast<std::size_t>(k)];
            glareStats_.readMs = since(glareT0_);
            glareDone_ = false;
            const GlareJob j = job_;
            const std::vector<float>* src = &glareSrcBuf_;
            std::vector<float>* veil = &glareVeilBuf_;
            double* out = glareOut_;
            std::atomic<bool>* done = &glareDone_;
            glareThread_ = std::thread([j, src, veil, out, done] {
                if (j.lower) j.lower();
                j.veil(j.fbW, j.fbH, j.cx, j.cy, j.K, *src, *veil, out);
                done->store(true);
            });
            glareStage_ = 2;
        }
    }
    // (0.72.0: while only the gas moves, a new veil at most every 0.25 s: the shown one is a few frames old anyway. 0.99.9: only on the processor's path.
    // The card's veil (veilCard_) is made in the frame's own batch, so it is made every frame: held 0.25 s, the glow over the moving gas stepped four
    // times a second, the owner's "changes the picture a few times a second" at 255 Hz)
    const bool gasDue = want_.gasOnly && glareValid_ && (veilCard_ || std::chrono::duration<double>(t0 - glareLastStart_).count() >= 0.25);
    // 0.111.0: the card's tables for this view are still being made (about 50 ms, once per scale) and the processor's veil would take longer than they do: wait
    // for them, a few pictures without the veil. Until 0.110.3 the processor's veil was begun at once. At the widest view its blocks are single pixels
    // (3.5 million at 2560 x 1369): it held the glare for seconds, and blackhole.thick_spin and blackhole.everything ran to their end without any
    const bool tabsPending = glareStage_ == 0 && want_.gen != 0 && glareCard() && want_.tables && !glareTabsHere(want_) &&
                             static_cast<long>(want_.nx) * want_.ny > kGlareCpuBlocks && !glareTabsAsk(want_);
    if (!tabsPending && glareStage_ == 0 && want_.gen != 0 && (!glareValid_ || gasDue) && want_.gen != job_.gen && layer_[0].img) {   // the newest picture: its blocks, after it in the batch
        job_ = want_;
        glareLastStart_ = t0;
        glareT0_ = t0;
        VkCommandBuffer cb = c_->cmd();
        if (cb) {
            if (glareRecord(cb, job_)) {                                // 0.85.5: the veil on the card, in this batch
                glareStats_.b = job_.b; glareStats_.nx = job_.nx; glareStats_.ny = job_.ny; glareStats_.readMs = 0; glareStats_.veilMs = 0;
                glareStats_.spread = glareStats_.laid = 0; glareStats_.made++;
                glareStats_.waitMs = since(t0);
                glareValid_ = true;
                composed_ = false;
            } else {
                readBack(cb, glareSrc_, 0, 0, job_.nx, job_.ny, glareBuf_);
                glareStage_ = 3;
            }
        }
    }
    glareStats_.frameMs = since(t0);
}

// 0.125.0: a block of one pixel is the pixel itself (glareDown's mean of one, divided by 1): the card's veil reads the picture's disc light (layer_[0])
// directly, with no copy. glareDown runs when b > 1, or when the veil cannot be made on the card (the processor's veil reads glareSrc_ back).
// 0.126.0: split from glarePump so that veilTest runs the same choice. True: the veil is in gL_[0].S.
bool VkBlackHole::glareRecord(VkCommandBuffer cb, const GlareJob& j) {
    const bool direct = j.b == 1 && layer_[0].w == j.nx && layer_[0].h == j.ny && layer_[0].fmt == kF32;
    bool onCard = false;
    if (direct) { passStamp(cb, 3); onCard = glareOnCard(cb, j, layer_[0]); }
    if (!onCard) {
        glareDown(cb, j.fbW, j.fbH, j.b, j.nx, j.ny);
        passStamp(cb, 3);
    }
    glareDirect_ = direct && onCard;
    return onCard || (!direct && glareOnCard(cb, j, glareSrc_));
}

void VkBlackHole::stopGlareThread() {
    if (glareThread_.joinable()) glareThread_.join();
    glareTabs_.join();                                                  // 0.103.0
    glareDone_ = false;
    if (glareStage_ == 2) glareStage_ = 0;
}

// the finished picture: with the eye's glare (kGlareAddFS) into out_, else the kept picture itself (made once, when it changed). 0.86.0: the Film look's
// own glow (kGlowAddFS, 0.55.3) is gone (PLAN_REVIEW.md R6: Film shows only J15's choices)
void VkBlackHole::compose(VkCommandBuffer cb, const LensSky& L, int fbW, int fbH) {
    const bool glareOn = L.glareKeep > 0 && L.glareBlock && L.glareVeil && prog_[pGlareAdd].state == 2;
    composed_ = true;
    if (glareOn && glareValid_) {
        if (out_.w != fbW || out_.h != fbH || !out_.img)
            if (!makeTex(out_, fbW, fbH, kRgba8, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the finished picture")) { pictureView_ = lensTex_.view; return; }
        VkUniforms& u = prog_[pGlareAdd].u;
        const int n[2] = {glareNx_, glareNy_};
        u.i("uN", n, 2);
        u.i("uB", &glareB_, 1);
        u.f("uKeep", &L.glareKeep, 1);
        toneUniforms(u, L);                                                // 0.70.0: the curve over the disc's light and the veil (Real)
        const bool cw = L.whiteMode == 1 && !sum_.empty() && L.disc;
        const int wm = cw ? 1 : 0;
        u.i("uWhiteMode", &wm, 1);
        Tex& veil = veilCard_ && !gL_.empty() ? gL_[0].S : glareVeil_;   // 0.85.5: the card's veil or the processor's
        for (Tex* t : {&layer_[0], &layer_[1], &veil}) use(cb, *t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        begin(cb, {&out_}, 0, 0, fbW, fbH, false);
        draw(cb, pGlareAdd, 0, {{"uDisc", layer_[0].view, nearest_}, {"uSky", layer_[1].view, nearest_}, {"uVeil", veil.view, nearest_},
                                {"uWhite", cw ? sum_.back().view : white_.view, nearest_}}, 0, 0, fbW, fbH);
        end(cb);
        pictureView_ = out_.view;
    } else pictureView_ = lensTex_.view;
}

void VkBlackHole::lens(const LensSky& L, double ptW, double ptH, int skyTexW, int fbW, int fbH) {
    glareStats_.frameMs = 0;
    pictureView_ = VK_NULL_HANDLE;
    app::GpuGuard& G = app::gpuVkLensGuard();                          // its pipelines (made on the worker), then its first full picture
    if (guardState_ == 0 && (prog_[pLens].state == -1 || prog_[pKerr].state == -1)) {
        guardState_ = -1;
        const bool lensBad = prog_[pLens].state == -1;
        G.failed(lensBad ? "the lens pass's pipeline" : "the spinning hole's table pass's pipeline", prog_[lensBad ? pLens : pKerr].why);
    }
    if (guardState_ == 1 && c_->done(firstTicket_)) { G.end("the first full picture", "drawn"); G.finished(true); guardState_ = 2; }
    lensPath_ = 0;
    if (!ok_ || fbW <= 0 || fbH <= 0) return;
    // 0.103.1: the lens pass's pipeline is needed only for what it draws: the non-spinning picture, the card's exposure at spin 0, the sky per pixel's
    // first picture. A spinning view drawn by the table pass waits only for that pass's pipeline (726 ms against the lens pass's 2,928 ms on the owner's
    // RX 9060 XT with a cold driver cache, REPORT 0.103.1). Until 0.103.0 every view waited for the lens pass, and nothing was drawn meanwhile.
    const bool kerrAsked = L.kerr && L.bend && L.kA && L.kB && L.kEdge && L.kTau && L.kChi >= 4 && L.kS >= 4 && L.kEdgeN >= 4 && !(L.kerrSky && skyReady());
    const bool lensNeeded = !kerrAsked || (L.whiteMode == 1 && L.disc && L.discU);
    const bool ready = lensNeeded ? prog_[pLens].state == 2 : prog_[pKerr].state == 2;
    if (!ready) {                                                       // no pipeline for this view yet: the CPU's picture of it (when the view made one)
        if (!L.cpuPic || L.cpuW <= 0 || L.cpuH <= 0 || L.cpuPic->size() < static_cast<std::size_t>(L.cpuW) * L.cpuH * 4) return;
        VkCommandBuffer cb = c_->cmd();
        if (!cb) return;
        if (L.cpuVersion != cpuVer_ || !cpuTex_.img) { upload(cb, cpuTex_, L.cpuW, L.cpuH, kRgba8, L.cpuPic->data(), 4, "the CPU's picture"); cpuVer_ = L.cpuVersion; }
        if (!cpuTex_.img) return;
        use(cb, cpuTex_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        pictureView_ = cpuTex_.view;
        lensValid_ = false;                                            // (the passes draw anew once their pipeline is made)
        lensPath_ = 1;
        return;
    }
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    ptW_ = ptW; ptH_ = ptH; skyTexW_ = skyTexW;
    const int n = L.table ? static_cast<int>(L.table->size()) : 0;
    const bool bend = L.bend && n >= 4;
    if (bend && L.tableVersion != tableVer_) {                          // a new table: to the card once
        std::vector<float> f(L.table->begin(), L.table->end());
        upload(cb, table_, n, 1, kR32, f.data(), 1, "the lens table");
        tableVer_ = L.tableVersion; lensN_ = n;
    }
    const bool disc = bend && L.disc && L.discU && L.discP && L.discCol && L.discS >= 4 && L.discT >= 4 && L.discC >= 2;
    const bool glareOn = L.glareKeep > 0 && L.glareBlock && L.glareVeil && prog_[pGlareDown].state == 2 && prog_[pGlareAdd].state == 2;
    if (disc && L.discVersion != discVer_) {
        upload(cb, discU_, L.discT, 2 * L.discS, kR32, L.discU->data(), 1, "the disc's table");
        upload(cb, discP_, 2 * L.discS, 1, kR32, L.discP->data(), 1, "the disc's table");
        discVer_ = L.discVersion;
        discTtOk_ = false;
    }
    if (disc && (L.gas || L.eqPaper) && L.discTime && !discTtOk_ && L.discTime->size() == L.discU->size()) {   // 0.72.0: the travel times, when the moving gas asks (0.101.1: or the Equations paper)
        upload(cb, discTt_, L.discT, 2 * L.discS, kR32, L.discTime->data(), 1, "the disc's travel times");
        discTtOk_ = true;
    }
    if (disc && L.colVersion != colVer_) { upload(cb, discC_, L.discC, 1, kF32, L.discCol->data(), 4, "the colours"); colVer_ = L.colVersion; }
    const bool kerr = L.kerr && prog_[pKerr].state == 2 && L.bend && L.kA && L.kB && L.kEdge && L.kTau && L.kChi >= 4 && L.kS >= 4 && L.kEdgeN >= 4;
    const bool kdisc = kerr && L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    if (kerr && L.kVersion != kVer_) {
        upload(cb, kA_, L.kS, 2 * L.kChi, kF32, L.kA->data(), 4, "the spin table");
        upload(cb, kB_, L.kS, 2 * L.kChi, kF32, L.kB->data(), 4, "the spin table");
        if (L.kC && L.kC->size() == L.kB->size()) upload(cb, kC_, L.kS, 2 * L.kChi, kF32, L.kC->data(), 4, "the spin table");   // 0.95.0: the slopes
        upload(cb, kE_, L.kEdgeN, 1, kR32, L.kEdge->data(), 1, "the spin table");
        upload(cb, kT_, L.kEdgeN + 1, 1, kR32, L.kTau->data(), 1, "the spin table");
        kVer_ = L.kVersion;
    }
    const bool ksky = L.kerrSky && skyReady() && L.bend;
    const bool skdisc = ksky && L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    if ((kdisc || skdisc) && L.discFVersion != kFVer_) { upload(cb, kF_, L.discFN, 1, kR32, L.discF->data(), 1, "the disc's flux"); kFVer_ = L.discFVersion; }
    if ((kdisc || skdisc) && L.colVersion != colVer_) { upload(cb, discC_, L.discC, 1, kF32, L.discCol->data(), 4, "the colours"); colVer_ = L.colVersion; }
    gasTextures(cb, L);
    if (L.debug || L.debugDisc || (ksky && L.skyMode > 0)) return;     // (the tests' float outputs: debugPicture)
    times();
    if (fbW != lensTex_.w || fbH != lensTex_.h || !lensTex_.img) {
        lensValid_ = false;
        releaseCache();                                                // 0.127.0: a new size: the cache's 8 images go (made again at the new size when asked)
        if (!makeTex(lensTex_, fbW, fbH, kRgba8, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the bent sky") ||
            !makeTex(layer_[0], fbW, fbH, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the disc's light") ||
            !makeTex(layer_[1], fbW, fbH, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "the sky behind it")) return;
    }
    const bool same = lensValid_ && Renderer2D::lensSameView(last_, L, ksky, skyDrawn_, ptW, lastPtW_);
    // 0.72.0: a new picture only because the moving gas moved on: the glare's veil of a picture a few frames old is kept over it (the view is the same; the
    // gas changes the veil little) while the newest one's is made, and a veil that comes back is shown though newer pictures came meanwhile
    bool gasOnly = false;
    if (!same && lensValid_ && L.gas && last_.gas) { LensSky Lg = L; Lg.gasVer = last_.gasVer; gasOnly = Renderer2D::lensSameView(last_, Lg, ksky, skyDrawn_, ptW, lastPtW_); }
    passRead();
    if (!same && passQ_ && (passEvery_ > 0 || benchPass_) && passSlot_ < 0 && passHead_ - passTail_ < 4) {   // 0.100.2: this picture's passes timed
        passSlot_ = passHead_ % 4; passMark_ = 0;
        vkCmdResetQueryPool(cb, passQ_, static_cast<std::uint32_t>(kPassN * passSlot_), kPassN);
        passStamp(cb, 0);
    }
    if (!same) {
        if (ksky) skyPicture(cb, L, fbW, fbH, glareOn);
        else {
            if (L.whiteMode == 1 && disc) {
                exposure(cb, pLens, L, [&](int, int) { lensPass(cb, L, fbW, fbH, 0, 0, disc, bend, true, glareOn, 1); });
            }
            begin(cb, {&lensTex_, &layer_[0], &layer_[1]}, 0, 0, fbW, fbH, false);
            if (kerr) kerrPass(cb, L, fbW, fbH, kdisc, glareOn);
            else lensPass(cb, L, fbW, fbH, 0, 0, disc, bend, false, glareOn, 0);
            end(cb);
        }
        skyDrawn_ = ksky;
        maskValid_ = ksky;
        last_ = L; last_.table = nullptr; last_.discU = last_.discP = last_.discCol = last_.discTime = nullptr;
        last_.kA = last_.kB = last_.kEdge = last_.kTau = last_.discF = nullptr; lastPtW_ = ptW; lensValid_ = true; redraws_++;
        // 0.63.0: its step begins once it has the guards' turn (one guarded step at a time); the picture is drawn meanwhile all the same: the frame never
        // waits, and the step open then (the sky's first full picture, say) is this same drawing
        if (guardState_ == 0 && prog_[pKerr].state == 2 && G.hold()) { G.begin("the first full picture"); firstTicket_ = c_->pending(); guardState_ = 1; }
        if (!(gasOnly && L.glareAsync)) glareValid_ = false;
        composed_ = false;
        if (glareOn && !L.glareAsync) makeGlare(L, fbW, fbH);
        if (glareOn && L.glareAsync) { glareWant(L, fbW, fbH); want_.gasOnly = gasOnly; }
        else want_.gen = 0;
    }
    if (glareOn && L.glareAsync) glarePump();
    else if (glareStage_ != 0 || want_.gen != 0) { want_.gen = 0; glarePump(); }
    cb = c_->cmd();                                                    // (makeGlare submitted the batch it drew in: the rest goes into a new one)
    if (!cb) return;
    if (!composed_) compose(cb, L, fbW, fbH);
    else pictureView_ = out_.img && glareOn && glareValid_ ? out_.view : lensTex_.view;
    lensPath_ = kerr && !skyDrawn_ ? 2 : 3;                            // 0.103.1
    // the frame reads the picture and the mask in its fragment shaders
    Tex& pic = pictureView_ == out_.view && out_.img ? out_ : lensTex_;
    use(cb, pic, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    if (maskValid_) use(cb, mask_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    if (passSlot_ >= 0) {                                              // (0.100.2: the last mark after the glare's add)
        passStamp(cb, kPassN - 1);
        passTicket_[passSlot_] = c_->pending();
        passHead_++; passSlot_ = -1;
    }
}

// 0.100.2 (PL_BH_PASSTIME): marks passMark_..mark of the picture being timed. The marks: 0 start, 1 after the exposure, 2 after the sky pass, 3 after
// glareDown, 4 after the glare's levels, 5 after the coarse levels' sums, 6 after level 0's sum, 7 after the glare's add (and the rest of lens)
void VkBlackHole::passStamp(VkCommandBuffer cb, int mark) {
    if (passSlot_ < 0 || !cb) return;
    for (; passMark_ <= mark && passMark_ < kPassN; passMark_++)   // (0.124.0: the start at the top of the pipe: it waits for no work before it)
        vkCmdWriteTimestamp2(cb, passMark_ == 0 ? VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, passQ_, static_cast<std::uint32_t>(kPassN * passSlot_ + passMark_));
}

void VkBlackHole::passRead() {
    static const char* const name[kPassN - 1] = {"exposure", "sky", "glareDown", "glareLevel", "glareSumCoarse", "glareSum0", "glareAdd"};
    while (passTail_ < passHead_) {
        const int t = passTail_ % 4;
        if (!c_->done(passTicket_[t])) break;
        std::uint64_t r[2 * kPassN] = {};
        const VkResult res = vkGetQueryPoolResults(dev_, passQ_, static_cast<std::uint32_t>(kPassN * t), kPassN, sizeof r, r, 2 * sizeof(std::uint64_t),
                                                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        passTail_++;
        if (res != VK_SUCCESS) continue;
        bool all = true;
        for (int k = 0; k < kPassN; k++) all = all && r[2 * k + 1] != 0;
        if (!all) continue;
        for (int k = 1; k < kPassN; k++) {
            const std::uint64_t a = r[2 * k - 2] & tsMask_, b = r[2 * k] & tsMask_;
            passMs_[k - 1].push_back(static_cast<double>((b - a) & tsMask_) * tsPeriodNs_ / 1e6);   // (0.124.0: a wrapped counter counts right)
        }
        {   const std::uint64_t a = r[0] & tsMask_, b = r[2 * kPassN - 2] & tsMask_;
            passMs_[kPassN - 1].push_back(static_cast<double>((b - a) & tsMask_) * tsPeriodNs_ / 1e6); }
        if (benchPass_) {                                              // 0.124.0: the benchmark's bh_sky (mark 1 to 2) and bh_glare (marks 2 to 7)
            benchSky_.push_back(passMs_[1].back());
            double g = 0;
            for (int k = 2; k < kPassN - 1; k++) g += passMs_[k].back();
            benchGlare_.push_back(g);
        }
        if (passEvery_ <= 0) { for (std::vector<double>& v : passMs_) v.clear(); continue; }
        if (static_cast<int>(passMs_[0].size()) >= passEvery_) {
            std::string line = "PLBHPASS n=" + std::to_string(passMs_[0].size());
            for (int k = 0; k < kPassN; k++) {
                std::vector<double>& v = passMs_[k];
                std::sort(v.begin(), v.end());
                char b[64];
                std::snprintf(b, sizeof b, " %s=%.3f", k < kPassN - 1 ? name[k] : "lens", v[v.size() / 2]);
                line += b;
                v.clear();
            }
            std::printf("%s\n", line.c_str());
            std::fflush(stdout);
        }
    }
}

// 0.56.0's skyProbe (the start-up check, the tests): its uMode 1..4 outputs side by side, the light check (uMode 11) above them; the probe's own picture
// has one point per pixel
void VkBlackHole::probe(const LensSky& L, int w, int h, bool queue, std::vector<float>* out) {
    if (!ok_ || !skyReady() || w <= 0 || h <= 0) return;
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    if (probeW_ != w || probeH_ != h || !probe_.img) {
        if (!makeTex(probe_, 4 * w, 2 * h, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the probe")) return;
        probeW_ = w; probeH_ = h;
    }
    if (L.discCol && L.discC >= 2 && L.colVersion != colVer_) { upload(cb, discC_, L.discC, 1, kF32, L.discCol->data(), 4, "the colours"); colVer_ = L.colVersion; }
    gasTextures(cb, L);
    const double w0 = ptW_, h0 = ptH_;
    ptW_ = w; ptH_ = h;
    if (!beginFloat(cb, pSky, probe_, true)) { ptW_ = w0; ptH_ = h0; return; }
    for (int m = 1; m <= 4; m++) skyPass(cb, L, w, h, (m - 1) * w, 0, 1, m, false, 1, (m - 1) * w, 0, w, h);
    if (L.discCol && L.discC >= 2) {
        for (int m = 0; m < 2; m++) {
            LensSky Lm = L;
            Lm.allInvTsun = m == 0 ? 0 : L.allInvTsun;
            Lm.lp[0] = static_cast<float>(m * w); Lm.lp[1] = static_cast<float>(h); Lm.lp[2] = static_cast<float>(w); Lm.lp[3] = static_cast<float>(w * h);
            skyPass(cb, Lm, w, h, m * w, h, 1, 11, false, 1, m * w, h, w, h);
        }
    }
    {   LensSky Lt = L;                                                 // 0.70.0: the camera curve at L.toneLw (blackhole/sky_card.h skyToneCompare), beside the light
        Lt.lp[0] = static_cast<float>(2 * w); Lt.lp[1] = static_cast<float>(h); Lt.lp[2] = static_cast<float>(w);
        Lt.lp[3] = static_cast<float>(w * h * 7.0 / L.toneDecades);     // (0.107.2: 7 decades in the app; the tests reach past float's largest, the white)
        skyPass(cb, Lt, w, h, 2 * w, h, 1, 12, false, 1, 2 * w, h, w, h); }
    if (L.gas) skyPass(cb, L, w, h, 3 * w, h, 1, 5, false, 1, 3 * w, h, w, h);   // 0.72.0: the moving gas at the first disc image (uMode 5)
    end(cb);
    ptW_ = w0; ptH_ = h0;
    readBack(cb, probe_, 0, 0, 4 * w, 2 * h, probeBuf_);
    if (queue) { c_->flush(false); return; }                           // (submitted now: read in a later frame)
    { app::FrameCostLabel l("the sky's check pictures, read back"); c_->flush(true); }
    probeBuf_.busy = false;
    const std::size_t nf = static_cast<std::size_t>(4 * w) * static_cast<std::size_t>(2 * h) * 4;
    if (out && probeBuf_.b.map) { const float* v = static_cast<const float*>(probeBuf_.b.map); out->assign(v, v + nf); }
}

// the tests' float outputs: lens() sends the tables (it draws nothing for these outputs), then
// the pass of lens()'s choice draws into a float image of its own, variant 1 (one float target), and is read back, waited for
void VkBlackHole::debugPicture(const LensSky& L, double ptW, double ptH, int skyTexW, int fbW, int fbH, std::vector<float>& out) {
    out.clear();
    lens(L, ptW, ptH, skyTexW, fbW, fbH);
    if (!ok_ || prog_[pLens].state != 2 || fbW <= 0 || fbH <= 0) return;
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    if (debug_.w != fbW || debug_.h != fbH || !debug_.img) {
        if (debug_.img) dropTex(debug_);
        if (!makeTex(debug_, fbW, fbH, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the tests' float picture")) return;
    }
    const int n = L.table ? static_cast<int>(L.table->size()) : 0;
    const bool bend = L.bend && n >= 4;
    const bool disc = bend && L.disc && L.discU && L.discP && L.discCol && L.discS >= 4 && L.discT >= 4 && L.discC >= 2;
    const bool kerr = L.kerr && prog_[pKerr].state == 2 && prog_[pKerr].pipe[1] && L.bend && L.kA && L.kB && L.kEdge && L.kTau && L.kChi >= 4 && L.kS >= 4 && L.kEdgeN >= 4;
    const bool kdisc = kerr && L.disc && L.discF && L.discCol && L.discFN >= 2 && L.discC >= 2;
    const bool ksky = L.kerrSky && skyReady() && L.bend;
    if (!beginFloat(cb, ksky ? pSky : kerr ? pKerr : pLens, debug_, true)) return;
    if (ksky) skyPass(cb, L, fbW, fbH, 0, 0, 1, L.skyMode, false, 1, 0, 0, fbW, fbH);
    else if (kerr) kerrPass(cb, L, fbW, fbH, kdisc, false, 1);
    else if (!L.kerr) lensPass(cb, L, fbW, fbH, 0, 0, disc, bend, false, false, 1);
    end(cb);
    readBack(cb, debug_, 0, 0, fbW, fbH, debugBuf_);
    { app::FrameCostLabel l("the tests' float picture, read back"); c_->flush(true); }
    debugBuf_.busy = false;
    const std::size_t nf = static_cast<std::size_t>(fbW) * static_cast<std::size_t>(fbH) * 4;
    if (debugBuf_.b.map && !c_->failed()) { const float* v = static_cast<const float*>(debugBuf_.b.map); out.assign(v, v + nf); }
}

// 0.95.0: the sky pass alone, timed by GPU timestamps around it (queries 0 and 1; called only from the tests' hook, when no picture is in flight)
void VkBlackHole::skyTime(const LensSky& L, int fbW, int fbH, int skyTexW, int reps, std::vector<double>& ms) {
    ms.clear();
    lens(L, fbW, fbH, skyTexW, fbW, fbH);
    if (!ok_ || !timestamps_ || !queries_ || !(L.kerrSky && skyReady() && L.bend) || fbW <= 0 || fbH <= 0) return;
    if (debug_.w != fbW || debug_.h != fbH || !debug_.img) {
        if (debug_.img) dropTex(debug_);
        if (!makeTex(debug_, fbW, fbH, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the tests' float picture")) return;
    }
    for (int k = 0; k < reps; k++) {
        VkCommandBuffer cb = c_->cmd();
        if (!cb) return;
        vkCmdResetQueryPool(cb, queries_, 0, 2);
        vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries_, 0);
        if (!beginFloat(cb, pSky, debug_, true)) return;
        skyPass(cb, L, fbW, fbH, 0, 0, 1, 0, false, 0, 0, 0, fbW, fbH);   // (0.110.3: the picture itself into its four targets; until 0.110.2 one float target)
        end(cb);
        vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries_, 1);
        c_->flush(true);
        std::uint64_t r[4] = {0, 0, 0, 0};
        if (vkGetQueryPoolResults(dev_, queries_, 0, 2, sizeof r, r, 2 * sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT) != VK_SUCCESS || !r[1] || !r[3]) return;
        const std::uint64_t a = r[0] & tsMask_, b = r[2] & tsMask_;
        ms.push_back(b > a ? static_cast<double>(b - a) * tsPeriodNs_ / 1e6 : 0);
    }
}

// the elliptic functions alone (the arguments three texels a set in one row, the 8 results in two rows of n texels)
void VkBlackHole::math(const std::vector<float>& in, std::vector<float>& out) {
    const int n = static_cast<int>(in.size() / 12);
    out.assign(static_cast<std::size_t>(n) * 8, 0.0f);
    if (!ok_ || prog_[pSkyMath].state != 2 || n <= 0) return;
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    upload(cb, args_, 3 * n, 1, kF32, in.data(), 4, "the elliptic functions' arguments");
    if (mathOut_.w != n || mathOut_.h != 2 || !mathOut_.img) {
        if (mathOut_.img) dropTex(mathOut_);
        if (!makeTex(mathOut_, n, 2, kF32, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "the elliptic functions' results")) return;
    }
    use(cb, args_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    begin(cb, {&mathOut_}, 0, 0, n, 2, true);
    draw(cb, pSkyMath, 1, {{"uArgs", args_.view, nearest_}}, 0, 0, n, 2);
    end(cb);
    readBack(cb, mathOut_, 0, 0, n, 2, debugBuf_);
    c_->flush(true);
    debugBuf_.busy = false;
    const float* px = static_cast<const float*>(debugBuf_.b.map);
    if (!px || c_->failed()) return;
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 4; k++) {
            out[static_cast<std::size_t>(8 * i + k)] = px[static_cast<std::size_t>(4 * i + k)];
            out[static_cast<std::size_t>(8 * i + 4 + k)] = px[static_cast<std::size_t>(4 * (n + i) + k)];
        }
}

// 0.85.5 (the tests, PL_BH_COMPARE): the card's veil of the blocks src (nx x ny x 3, rows from the bottom) for a picture W x H, middle (cx, cy), K pixels
// per radian, finest block b, waited for; out: nx x ny x 3 (empty: the card's veil cannot be made). glareSrc_ is made again by the next picture.
void VkBlackHole::veilTest(int W, int H, double cx, double cy, double K, int b, const std::vector<float>& src, std::vector<float>& out,
                           void (*tables)(int, int, double, double, double, std::vector<float>&, std::vector<float>&, double[2]), bool viaPicture) {
    out.clear();
    glareDirect_ = false;
    GlareJob j;
    j.fbW = W; j.fbH = H; j.cx = cx; j.cy = cy; j.K = K; j.b = b; j.nx = (W + b - 1) / b; j.ny = (H + b - 1) / b; j.tables = tables;
    const std::size_t n = static_cast<std::size_t>(j.nx) * static_cast<std::size_t>(j.ny);
    if (!ok_ || !glareCard() || src.size() != 3 * n) return;
    VkCommandBuffer cb = c_->cmd();
    if (!cb) return;
    dropTex(glareSrc_);
    if (viaPicture) {                                                   // 0.126.0: the picture (layer_[0]) a frame would have drawn: each pixel its block's light
        std::vector<float> pic(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 3, 0.0f);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                for (std::size_t k = 0; k < 3; k++)
                    pic[3 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x)) + k] =
                        src[3 * (static_cast<std::size_t>(y / b) * static_cast<std::size_t>(j.nx) + static_cast<std::size_t>(x / b)) + k];
        dropTex(layer_[0]);
        upload(cb, layer_[0], W, H, kF32, pic.data(), 3, "the disc's light (the tests)");
    } else {
        upload(cb, glareSrc_, j.nx, j.ny, kF32, src.data(), 3, "the glare's blocks (the tests)");
    }
    glareTabB_ = 0;                                                     // (the tables made again for this grid)
    glareTabsWait_ = true;
    const bool made = viaPicture ? glareRecord(cb, j) : glareOnCard(cb, j, glareSrc_);
    glareTabsWait_ = false;
    if (made) readBack(cb, gL_[0].S, 0, 0, j.nx, j.ny, debugBuf_);
    c_->flush(true);
    debugBuf_.busy = false;
    dropTex(glareSrc_);
    if (viaPicture) { dropTex(layer_[0]); dropTex(lensTex_); lensValid_ = false; }   // (the next frame makes the picture's layers again)
    glareValid_ = false; veilCard_ = false; composed_ = false; glareTabB_ = 0;
    const float* px = static_cast<const float*>(debugBuf_.b.map);
    if (!made || !px || c_->failed()) return;
    out.resize(3 * n);
    for (std::size_t q = 0; q < n; q++) for (std::size_t k = 0; k < 3; k++) out[3 * q + k] = px[4 * q + k];
}

double VkBlackHole::whiteWait() {
    const long n = skyStats_.whiteReads;
    if (whiteBuf_.busy) {
        if (c_->pending() == whiteBuf_.ticket) c_->flush(true);
        else c_->waitFor(whiteBuf_.ticket, 10);
    }
    times();
    return skyStats_.whiteReads > n ? skyStats_.white : 0;
}

bool VkBlackHole::probeDone() {
    if (!probeBuf_.busy) return false;
    if (c_->pending() == probeBuf_.ticket) c_->flush(false);
    return c_->done(probeBuf_.ticket);
}

void VkBlackHole::probeRead(std::vector<float>& out) {
    out.clear();
    if (!probeBuf_.busy || !probeBuf_.b.map) return;
    probeBuf_.busy = false;
    const std::size_t nf = static_cast<std::size_t>(4 * probeW_) * static_cast<std::size_t>(2 * probeH_) * 4;
    const float* v = static_cast<const float*>(probeBuf_.b.map);
    out.assign(v, v + nf);
}

// =====================================================================================================================================================
// the light paths (kKerrTableCS) on Vulkan: render/kerr_compute.cpp's KerrCompute with the card programs' engine
// =====================================================================================================================================================
std::size_t vkKerrSpirvBytes() { return sizeof k_r2d_kerrtable_comp; }

namespace {
class VkKerr : public IKerrCompute {
public:
    VkKerr(VkCards& c, VkPipelineCache cache, std::shared_mutex* cacheMx) : own_(ownCards(c)), c_(own_ ? *own_ : c), cache_(cache), cacheMx_(cacheMx) {}
    ~VkKerr() override {
        if (th_.joinable()) th_.join();
        if (c_.ctx().device) vkDeviceWaitIdle(c_.ctx().device);
        for (VkCards::Buf& b : buf_) c_.dropBuffer(b);
        if (tq_) vkDestroyQueryPool(c_.ctx().device, tq_, nullptr);
        c_.dropKernel(k_);
        c_.collect();
        if (own_) own_->destroy();
    }
    bool ownQueue() const override { return own_ != nullptr; }
    void start(KerrSteps* steps) {
        hang_ = std::getenv("PL_BH_CARDHANG") != nullptr;
        state_ = 1;
        th_ = std::thread([this, steps] {
            const std::string step = "the light paths' pipeline";
            if (steps) steps->begin(step);
            const double t0 = nowMs();
            std::string w;
            bool ok = false;
            if (VkBlackHole::forced("lightpaths")) w = "made to fail on purpose (PL_VK_CARDFAIL=lightpaths)";
            else {
                std::shared_lock<std::shared_mutex> lk;                  // 0.110.2: no merge into the Black Hole Lab's cache meanwhile (VkBlackHole::cacheMx)
                if (cacheMx_ && cache_) lk = std::shared_lock<std::shared_mutex>(*cacheMx_);
                ok = c_.makeKernel(k_r2d_kerrtable_comp, sizeof k_r2d_kerrtable_comp, k_, w, cache_);
            }
            ms_ = nowMs() - t0;
            char b[160];
            std::snprintf(b, sizeof b, "%s in %.0f ms (SPIR-V %zu bytes); the fill on %s", ok ? "made" : "FAILED", ms_, sizeof k_r2d_kerrtable_comp,
                          own_ ? "a compute queue of its own" : "the frames' queue");
            if (steps) steps->end(step, ok ? std::string(b) : std::string(b) + ": " + w);
            std::printf("PLVKBH pipeline lightpaths %s ms=%.1f spirv=%zu queue=%s\n", ok ? "made" : "FAILED", ms_, sizeof k_r2d_kerrtable_comp, own_ ? "own" : "shared");
            std::fflush(stdout);
            why_ = w;
            state_ = ok ? 2 : -1;
        });
    }
    bool building() const override { return state_ == 1; }
    int state() const { return state_; }
    const std::string& why() const { return why_; }
    void join() { if (th_.joinable() && state_ != 1) th_.join(); }

    void passA(const std::vector<double>& par, const std::vector<double>& chi) override {
        nA_ = static_cast<int>(chi.size());
        put(kPar, par); put(kInA, chi);
        room(kEdgeA, VkDeviceSize(nA_) * 8, true); room(kOutA, VkDeviceSize(nA_) * 80, true);
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToCompute);
        run(0, nA_, 0, kPar, kInA, kEdgeA, kOutA);
        run(2, nA_, 0, kPar, kInA, kEdgeA, kOutA);
        fence();
    }
    bool rowsOnly(const std::vector<double>& par, const std::vector<double>& rowChi, int nS) {
        if (mapped_) return false;
        nChi_ = static_cast<int>(rowChi.size()); nS_ = nS;
        const int n = nodes_ = 2 * nChi_ * nS_;
        put(kPar, par); put(kInB, rowChi);
        room(kEdgeB, VkDeviceSize(nChi_) * 8, true); room(kOutB, VkDeviceSize(n) * 104, false); room(kHost, VkDeviceSize(n) * 104, true);   // (0.95.0: 13 numbers a node)
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToCompute);
        run(0, nChi_, 0, kPar, kInB, kEdgeB, kOutB);
        return true;
    }
    void passB(const std::vector<double>& par, const std::vector<double>& rowChi, int nS) override {
        if (!rowsOnly(par, rowChi, nS)) return;
        for (int first = 0; first < nodes_; first += kPiece) run(3, nodes_ - first < kPiece ? nodes_ - first : kPiece, first, kPar, kInB, kEdgeB, kOutB);
        copyOut();
        fence();
    }
    bool passBRows(const std::vector<double>& par, const std::vector<double>& rowChi, int nS) override { if (!rowsOnly(par, rowChi, nS)) return false; fence(); return true; }
    void passBPiece(int first, int n) override {
        const VkCommandBuffer cb = timer() ? c_.cmd() : VK_NULL_HANDLE;   // 0.103.0: the piece's time on the GPU (CardFill's early time check)
        if (cb) { vkCmdResetQueryPool(cb, tq_, 0, 2); vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, tq_, 0); }
        run(3, n, first, kPar, kInB, kEdgeB, kOutB);
        if (cb) vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, tq_, 1);
        timed_ = cb != VK_NULL_HANDLE;
        fence();
    }
    double pieceGpuMs() override {
        if (!timed_ || ticket_) return -1;                              // (not timed, or not finished)
        std::uint64_t r[4] = {0, 0, 0, 0};                              // (value, available) twice
        const VkResult res = vkGetQueryPoolResults(c_.ctx().device, tq_, 0, 2, sizeof r, r, 2 * sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        if (res != VK_SUCCESS || !r[1] || !r[3]) return -1;
        const std::uint64_t a = r[0] & tsMask_, b = r[2] & tsMask_;
        if (a == 0 || b < a) return -1;
        return static_cast<double>(b - a) * tsNs_ / 1e6;
    }
    void passBCopy() override { copyOut(); fence(); }
    bool done(bool wait) override {
        if (!ticket_) return true;
        const double t0 = nowMs();
        if (hang_) {                                                    // (PL_BH_CARDHANG, tests: as if the fence never signalled)
            if (!wait) return false;
            while (nowMs() - t0 < kWaitLimitMs) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            return false;
        }
        if (c_.done(ticket_)) { ticket_ = 0; if (own_) own_->collect(); return !c_.failed(); }
        if (!wait) return false;
        app::FrameCostLabel l("the light paths' fill");
        if (!c_.waitFor(ticket_, kWaitLimitMs / 1000)) return false;
        ticket_ = 0;
        return !c_.failed();
    }
    double queuedMs() const override { return ticket_ ? nowMs() - fenceAt_ : 0; }
    void queueRays(const std::vector<double>& par, const std::vector<double>& psiChi) override {
        const int n = nA_ = static_cast<int>(psiChi.size() / 2);
        put(kPar, par); put(kInA, psiChi);
        room(kEdgeA, 8, true); room(kOutA, VkDeviceSize(n) * 128, true);
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToCompute);
        run(1, n, 0, kPar, kInA, kEdgeA, kOutA);
        fence();
    }
    void readRays(std::vector<double>& out) override { out.assign(static_cast<std::size_t>(nA_) * 16, 0.0); copy(kOutA, out); }
    void queueEdges(const std::vector<double>& par, const std::vector<double>& chi) override {
        const int n = nA_ = static_cast<int>(chi.size());
        put(kPar, par); put(kInA, chi);
        room(kEdgeA, VkDeviceSize(n) * 8, true); room(kOutA, 8, true);
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToCompute);
        run(0, n, 0, kPar, kInA, kEdgeA, kOutA);
        fence();
    }
    void readEdges(std::vector<double>& out) override { out.assign(static_cast<std::size_t>(nA_), 0.0); copy(kEdgeA, out); }
    void queueMath(const std::vector<double>& par, const std::vector<double>& x) override {
        const int n = nA_ = static_cast<int>(x.size());
        put(kPar, par); put(kInA, x);
        room(kEdgeA, 8, true); room(kOutA, VkDeviceSize(n) * 64, true);
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToCompute);
        run(4, n, 0, kPar, kInA, kEdgeA, kOutA);
        fence();
    }
    void readMath(std::vector<double>& out) override { out.assign(static_cast<std::size_t>(nA_) * 8, 0.0); copy(kOutA, out); }
    void readA(std::vector<double>& edge, std::vector<double>& probe) override {
        edge.assign(static_cast<std::size_t>(nA_), 0.0); probe.assign(static_cast<std::size_t>(nA_) * 10, 0.0);
        copy(kEdgeA, edge); copy(kOutA, probe);
    }
    const double* mapB(std::vector<double>& rowEdge) override {
        rowEdge.assign(static_cast<std::size_t>(nChi_), 0.0);
        copy(kEdgeB, rowEdge);
        mapped_ = buf_[kHost].map != nullptr;
        return static_cast<const double*>(buf_[kHost].map);
    }
    void release() override { mapped_ = false; }
    bool mapped() const override { return mapped_; }
    void rays(const std::vector<double>& par, const std::vector<double>& psiChi, std::vector<double>& out) override {
        queueRays(par, psiChi);
        if (done(true)) readRays(out); else out.assign(psiChi.size() / 2 * 16, std::nan(""));
    }
    void edges(const std::vector<double>& par, const std::vector<double>& chi, std::vector<double>& out) override {
        queueEdges(par, chi);
        if (done(true)) readEdges(out); else out.assign(chi.size(), std::nan(""));
    }
    void math(const std::vector<double>& par, const std::vector<double>& x, std::vector<double>& out) override {
        queueMath(par, x);
        if (done(true)) readMath(out); else out.assign(x.size() * 8, std::nan(""));
    }
    double ms() const { return ms_; }

private:
    enum { kPar, kInA, kEdgeA, kOutA, kInB, kEdgeB, kOutB, kHost, kBufs };
    // 0.103.1: the batches on the light paths' own queue (VkDevCtx::lightQueue, a compute-only family) when the card has one, so a piece of the fill
    // runs beside the frames. On the owner's RX 9060 XT the first fill's pieces (30 to 61 ms each) shared the frames' queue and each held the frames'
    // acquire for that long (REPORT 0.103.1). Its buffers are its own and only the processor reads them (mapped memory after the fence): nothing
    // passes between the two queues. Without such a queue: the frames' batches (c), as before.
    static std::unique_ptr<VkCards> ownCards(VkCards& c) {
        VkDevCtx x = c.ctx();
        if (!x.lightQueue || !c.ok()) return nullptr;
        x.queue = x.lightQueue; x.family = x.lightFamily; x.compute = true;
        std::unique_ptr<VkCards> k(new VkCards());
        std::string w;
        if (!k->init(x, nullptr, c.float64(), w)) { std::printf("PLVKBH lightqueue failed: %s\n", w.c_str()); return nullptr; }
        return k;
    }
    std::unique_ptr<VkCards> own_;
    VkCards& c_;
    VkPipelineCache cache_;
    std::shared_mutex* cacheMx_ = nullptr;
    VkCards::Kernel k_;
    std::thread th_;
    std::atomic<int> state_{0};
    std::string why_;
    double ms_ = 0, fenceAt_ = 0;
    VkCards::Buf buf_[kBufs];
    std::uint64_t ticket_ = 0;
    int nA_ = 0, nChi_ = 0, nS_ = 0;
    bool mapped_ = false, hang_ = false;
    VkQueryPool tq_ = VK_NULL_HANDLE;                                    // 0.103.0: two timestamps round the last piece of a fill
    int tqState_ = 0;                                                    //   0 not tried, 1 made, -1 this queue has no timestamps
    bool timed_ = false;
    double tsNs_ = 0;
    std::uint64_t tsMask_ = ~std::uint64_t(0);
    bool timer() {
        if (tqState_ == 0) {
            tqState_ = -1;
            const VkDevCtx& x = c_.ctx();
            VkPhysicalDeviceProperties p{};
            vkGetPhysicalDeviceProperties(x.phys, &p);
            std::uint32_t nq = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(x.phys, &nq, nullptr);
            std::vector<VkQueueFamilyProperties> qf(nq);
            vkGetPhysicalDeviceQueueFamilyProperties(x.phys, &nq, qf.data());
            const std::uint32_t bits = x.family < nq ? qf[x.family].timestampValidBits : 0;
            if (bits > 0 && p.limits.timestampPeriod > 0) {
                tsNs_ = p.limits.timestampPeriod;
                tsMask_ = bits >= 64 ? ~std::uint64_t(0) : (std::uint64_t(1) << bits) - 1;
                VkQueryPoolCreateInfo qi{};
                qi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
                qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
                qi.queryCount = 2;
                if (vkCreateQueryPool(x.device, &qi, nullptr, &tq_) == VK_SUCCESS) tqState_ = 1; else tq_ = VK_NULL_HANDLE;
            }
        }
        return tqState_ == 1;
    }

    // the inputs on the card (copied in by the batch); the outputs the processor reads in memory it can see (kOutB on the card, copied to kHost)
    void room(int b, VkDeviceSize bytes, bool host) {
        bytes = std::max<VkDeviceSize>(bytes, 16);
        if (buf_[b].b && buf_[b].size >= bytes) return;
        c_.dropBuffer(buf_[b]);
        VkBufferUsageFlags use = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        c_.makeBuffer(bytes, use, host, buf_[b], "the light paths' buffer");
    }
    void put(int b, const std::vector<double>& v) {
        room(b, VkDeviceSize(v.size() * sizeof(double)), false);
        if (!v.empty()) c_.copyIn(v.data(), v.size() * sizeof(double), buf_[b], 0);
    }
    void run(int mode, int n, int first, int par, int in, int edge, int out) {
        if (!k_.pipe) return;
        k_.u.i("uMode", &mode, 1); k_.u.i("uN", &n, 1); k_.u.i("uFirst", &first, 1); k_.u.i("uNChi", &nChi_, 1); k_.u.i("uNS", &nS_, 1);
        c_.dispatch(k_, {&buf_[par], &buf_[in], &buf_[edge], &buf_[out]}, static_cast<std::uint32_t>(n > 0 ? (n + 63) / 64 : 0));
        c_.barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VkCards::kToCompute | VkCards::kToHost | VkCards::kToTransfer);   // (as glMemoryBarrier)
    }
    void copyOut() {
        const VkCommandBuffer cb = c_.cmd();
        if (!cb || !buf_[kOutB].b || !buf_[kHost].b) return;
        const VkBufferCopy cp{0, 0, VkDeviceSize(nodes_) * 104};
        if (nodes_ > 0) vkCmdCopyBuffer(cb, buf_[kOutB].b, buf_[kHost].b, 1, &cp);
        c_.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VkCards::kToHost);
    }
    void fence() { ticket_ = c_.flush(false); fenceAt_ = nowMs(); }
    void copy(int b, std::vector<double>& out) {
        if (!buf_[b].map || out.empty()) return;
        std::memcpy(out.data(), buf_[b].map, std::min<std::size_t>(out.size() * sizeof(double), static_cast<std::size_t>(buf_[b].size)));
    }
};
}  // namespace

IKerrCompute* makeVkKerrCompute(VkCards& c, VkPipelineCache cache, std::shared_mutex* cacheMx, KerrSteps* steps, std::string& why) {
    if (!c.float64()) { why = "this card has no double precision in its shaders (shaderFloat64)"; return nullptr; }
    VkKerr* k = new VkKerr(c, cache, cacheMx);
    k->start(steps);
    return k;
}
// the light paths' state on Vulkan: 1 its pipeline being made, 2 made, -1 failed (why)
int vkKerrState(IKerrCompute* k, std::string& why) {
    VkKerr* v = dynamic_cast<VkKerr*>(k);
    if (!v) return 2;
    if (v->state() == -1) { v->join(); why = "Vulkan did not make the light paths' pipeline: " + v->why(); }
    return v->state();
}

// 0.124.0: the benchmark's two sub-passes of each new picture (the sky pass, the glare's passes), read without waiting
void VkBlackHole::setPassTiming(bool on) {
    benchPass_ = on && passQ_ != VK_NULL_HANDLE;
    benchSky_.clear(); benchGlare_.clear();
}

void VkBlackHole::takePassTimes(std::vector<double>& skyMs, std::vector<double>& glareMs) {
    skyMs.clear(); glareMs.clear();
    if (!benchPass_) return;
    passRead();
    skyMs.swap(benchSky_); glareMs.swap(benchGlare_);
}

}  // namespace render
