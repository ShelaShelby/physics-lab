// 0.13 stage 1: the pictures of the old and the new phase-colour path, drawn by the REAL renderer (src/render/renderer2d.cpp and its shaders), and compared
// pixel by pixel, on Vulkan (Mesa's software Vulkan, lavapipe, no window: the app's renderer2d_vk.cpp and vk_draw2d.cpp with the
// same shaders as SPIR-V, one sample), and the card programs as the renderer makes them on Vulkan.
// Built with -DPL_VK_TESTS=ON in a build that has the app (the Vulkan headers, volk and the SPIR-V come with it).
//
// What is compared: the dots layer of the cloud (the dots of the benchmark's scenes 8, 9 and 10, built by the very functions the app uses: cloud_dots.h), drawn
// (a) the 0.12 way, every dot carrying its colour (GPU colours Off), and (b) the 0.13 way, every dot carrying its colour index and the vertex shader picking the colour
// (GPU colours On). Also: the 24 wheel colours and the two Sign colours as flat squares, and soft (Glow) dots, on a dark and a light page; the card
// programs (groups, outline, rocks, the chart's mesh) against the processor's references, and a renderer without card programs (the processor's paths).
// What is NOT in these pictures: the axes, the legend ring, the outline and the text (they are drawn the same way in both paths).
// Not a speed test: lavapipe is the CPU pretending to be a graphics card. The validation layers are on whenever installed: any error fails the run.
//
// Usage: vk_compare_tests [output folder]   (writes cpu_*.png, gpu_*.png, diff_*.png, side_*.png there). Exit 0 if every comparison is within its limit.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <thread>
#include <chrono>
#include <string>
#include <vector>

#include "atom/atom_presets.h"
#include "atom_preset_ids.h"
#include "atom/chart_draw.h"
#include "atom/cloud_dots.h"
#include "atom/cloud_light.h"
#include "atom/outline.h"
#include "render/group_compute.h"
#include "render/vk_card.h"
#include "render/vk_draw2d.h"
#include "render/outline_compute.h"
#include "render/renderer2d.h"
#include "render/shaders.h"
#include "orbit/belt_layer.h"
#include "orbit/tail_layer.h"
#include "orbit/solar_data.h"
#include "orbit/porkchop_gpu.h"
#include "collider/discovery_gpu.h"
#include "render/shading.h"
#include "orbit/ring_check.h"
#include "atom/classic_check.h"
#include "atom/nucdens_check.h"
#include "orbit/lines_check.h"
#include "orbit/sky.h"
#include "orbit/star_light.h"
#include "orbit/alphacen_limb.h"   // 0.120.0
#include "atom/atom_card.h"
#include "atom/dirac_cloud.h"   // 0.91.0
#include "render/lines_card.h"
#include "molecule/surface_check.h"
#include "render/surface_card.h"
#include "app/gpu_guard.h"
#include "orbit/solar_system.h"

#include "vk_ctx.inc"   // 0.69.0: the Vulkan device (vkt::Ctx)

using namespace atom;
using render::Color;
using Blob = render::Renderer2D::Blob;

static int g_checks = 0, g_failed = 0;
static void check(const std::string& what, bool ok) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL: %s\n", what.c_str()); }
    std::fflush(stdout);                                               // 0.85.2: every check's line is out before the next one runs (a crash shows where)
}

// ---- a PNG writer (stored deflate blocks: big, but no zlib needed) ----
static std::uint32_t crc32(const unsigned char* p, std::size_t n, std::uint32_t c = 0) {
    static std::uint32_t table[256];
    static bool done = false;
    if (!done) { for (std::uint32_t i = 0; i < 256; i++) { std::uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; table[i] = v; } done = true; }
    c = ~c;
    for (std::size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void put32(std::vector<unsigned char>& v, std::uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back((unsigned char)(x >> (8 * i))); }
static void chunk(std::vector<unsigned char>& out, const char* type, const std::vector<unsigned char>& data) {
    put32(out, std::uint32_t(data.size()));
    std::vector<unsigned char> t(type, type + 4); t.insert(t.end(), data.begin(), data.end());
    out.insert(out.end(), t.begin(), t.end());
    put32(out, crc32(t.data(), t.size()));
}
static void writePng(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba) {   // rgba: top row first
    std::vector<unsigned char> raw;
    for (int y = 0; y < h; y++) { raw.push_back(0); for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) raw.push_back(rgba[std::size_t(y) * w * 4 + std::size_t(x) * 4 + c]); }
    std::vector<unsigned char> z = {0x78, 0x01};
    std::uint32_t a = 1, b = 0;
    for (unsigned char ch : raw) { a = (a + ch) % 65521; b = (b + a) % 65521; }
    for (std::size_t i = 0; i < raw.size(); i += 65535) {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - i);
        z.push_back(i + n >= raw.size() ? 1 : 0); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + long(i), raw.begin() + long(i + n));
    }
    put32(z, (b << 16) | a);
    std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', 13, 10, 26, 10}, ihdr;
    put32(ihdr, w); put32(ihdr, h); ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(png, "IHDR", ihdr); chunk(png, "IDAT", z); chunk(png, "IEND", {});
    if (FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(png.data(), 1, png.size(), f); std::fclose(f); }
}

// ---- an offscreen picture ----
struct Picture {
    int w, h;
    std::vector<unsigned char> px;      // RGBA, top row first
};
// 0.69.0: the picture drawn by Vulkan (the app's Renderer2D::endVulkan, one sample, as the window's frame) and copied out as the window gets it
// (VkDraw2D::copyTo: its rows turned over), then read back: RGBA, top row first
static vkt::Ctx g_vk;
static render::VkDraw2D* g_d2 = nullptr;
static Picture readOut(render::Renderer2D& R, int w, int h);
static Picture draw1(render::Renderer2D& R, int w, int h, Color bg, const std::function<void()>& draw) {
    R.begin(w, h);
    R.rect(0, 0, w, h, bg);
    draw();
    return readOut(R, w, h);
}
// (0.110.0: the drawing of what R has recorded, apart, for blackhole::testShot)
static Picture readOut(render::Renderer2D& R, int w, int h) {
    Picture s{w, h, std::vector<unsigned char>(std::size_t(w) * h * 4, 0)};
    if (!g_d2) { check("a Vulkan picture can be drawn", false); return s; }
    const VkDevice dev = g_vk.dev;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = {std::uint32_t(w), std::uint32_t(h), 1};
    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE, hmem = VK_NULL_HANDLE;
    VkBuffer buf = VK_NULL_HANDLE;
    const auto type = [&](std::uint32_t bits, VkMemoryPropertyFlags f) { for (std::uint32_t k = 0; k < g_vk.c.mem.memoryTypeCount; k++) if ((bits >> k & 1u) && (g_vk.c.mem.memoryTypes[k].propertyFlags & f) == f) return k; return ~0u; };
    bool ok = vkCreateImage(dev, &ii, nullptr, &img) == VK_SUCCESS;
    if (ok) {
        VkMemoryRequirements r{}; vkGetImageMemoryRequirements(dev, img, &r);
        VkMemoryAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; ai.allocationSize = r.size; ai.memoryTypeIndex = type(r.memoryTypeBits, 0);
        ok = vkAllocateMemory(dev, &ai, nullptr, &mem) == VK_SUCCESS && vkBindImageMemory(dev, img, mem, 0) == VK_SUCCESS;
    }
    if (ok) {
        VkBufferCreateInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; bi.size = VkDeviceSize(w) * VkDeviceSize(h) * 4; bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        ok = vkCreateBuffer(dev, &bi, nullptr, &buf) == VK_SUCCESS;
        VkMemoryRequirements r{}; if (ok) vkGetBufferMemoryRequirements(dev, buf, &r);
        VkMemoryAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; ai.allocationSize = r.size;
        ai.memoryTypeIndex = type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        ok = ok && vkAllocateMemory(dev, &ai, nullptr, &hmem) == VK_SUCCESS && vkBindBufferMemory(dev, buf, hmem, 0) == VK_SUCCESS;
    }
    if (ok) ok = g_vk.c.once([&](VkCommandBuffer cmd) {
        const float clear[4] = {0, 0, 0, 0};
        g_d2->beginFrame(0, 1, cmd);
        R.endVulkan(w, h, clear, false);
        const VkClearColorValue cv{{0.0f, 0.0f, 0.0f, 0.0f}};
        g_d2->copyTo(cmd, img, cv, 0, 0, w, h);
        render::vkImageBarrier2(cmd, img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy cp{};
        cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        cp.imageExtent = {std::uint32_t(w), std::uint32_t(h), 1};
        vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &cp);
        render::vkMemoryBarrier2(cmd, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    });
    void* p = nullptr;
    if (ok && !g_d2->failed() && vkMapMemory(dev, hmem, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS) { std::memcpy(s.px.data(), p, s.px.size()); vkUnmapMemory(dev, hmem); }
    else check("a Vulkan picture is drawn and read back", false);
    if (buf) vkDestroyBuffer(dev, buf, nullptr);
    if (hmem) vkFreeMemory(dev, hmem, nullptr);
    if (img) vkDestroyImage(dev, img, nullptr);
    if (mem) vkFreeMemory(dev, mem, nullptr);
    return s;
}

struct Diff { int maxLevel = 0; long differing = 0, total = 0; double meanAbs = 0; };
static Diff compare(const Picture& a, const Picture& b) {
    Diff d; double sum = 0;
    for (std::size_t i = 0; i < a.px.size(); i += 4) {
        int m = 0;
        for (int c = 0; c < 3; c++) m = std::max(m, std::abs(int(a.px[i + c]) - int(b.px[i + c])));
        d.maxLevel = std::max(d.maxLevel, m); d.differing += m > 0; sum += m; d.total++;
    }
    d.meanAbs = sum / double(d.total);
    return d;
}
static void save(const std::string& dir, const std::string& name, const Picture& cpu, const Picture& gpu) {
    if (dir.empty()) return;
    writePng(dir + "/cpu_" + name + ".png", cpu.w, cpu.h, cpu.px);
    writePng(dir + "/gpu_" + name + ".png", gpu.w, gpu.h, gpu.px);
    std::vector<unsigned char> df(cpu.px.size()), both(std::size_t(cpu.w) * 2 * cpu.h * 4);     // diff: 64 times the difference, so one level shows; side: CPU path left, GPU path right
    for (std::size_t i = 0; i < cpu.px.size(); i += 4) { for (int c = 0; c < 3; c++) df[i + c] = (unsigned char)std::min(255, 64 * std::abs(int(cpu.px[i + c]) - int(gpu.px[i + c]))); df[i + 3] = 255; }
    for (int y = 0; y < cpu.h; y++) {
        std::memcpy(&both[std::size_t(y) * cpu.w * 8], &cpu.px[std::size_t(y) * cpu.w * 4], std::size_t(cpu.w) * 4);
        std::memcpy(&both[std::size_t(y) * cpu.w * 8 + std::size_t(cpu.w) * 4], &gpu.px[std::size_t(y) * cpu.w * 4], std::size_t(cpu.w) * 4);
    }
    writePng(dir + "/diff_" + name + ".png", cpu.w, cpu.h, df);
    writePng(dir + "/side_" + name + ".png", cpu.w * 2, cpu.h, both);
}
static void report(const std::string& dir, const std::string& name, const Picture& cpu, const Picture& gpu, int limit) {
    const Diff d = compare(cpu, gpu);
    std::printf("%-46s largest channel difference %d of 255, %ld of %ld pixels differ (%.4f %%), mean %.5f levels\n", name.c_str(), d.maxLevel, d.differing, d.total, 100.0 * double(d.differing) / double(d.total), d.meanAbs);
    check(name + ": the two pictures differ by at most " + std::to_string(limit) + " level(s) in any channel", d.maxLevel <= limit);
    save(dir, name, cpu, gpu);
}

// ---- the pictures ----
static const Color kPlus = render::hexColor("#6c9cff"), kMinus = render::hexColor("#f08a3c");           // the dark theme's accent and the Sign − colour, as the app

static void drawSwatches(render::Renderer2D& R, const DotColours& dc) {                                      // each group's colour as a big flat square (dot kind, alpha 1)
    std::vector<Blob> B;
    for (int g = 0; g < dc.n; g++) B.push_back(squareDot(dc, 20 + 40.0 * (g % 12), 20 + 40.0 * (g / 12), 18, g, 1.0));
    R.blobsPalette(B.data(), int(B.size()), false, dc.palette());
}

static void swatches(render::Renderer2D& R, const std::string& dir) {
    for (bool light : {false, true})
        for (bool wheel : {true, false}) {
            const Color bg = light ? Color{1, 1, 1, 1} : render::hexColor("#1e1e21");
            const DotColours cpu = makeDotColours(false, wheel, light, kPlus, kMinus), gpu = makeDotColours(true, wheel, light, kPlus, kMinus);
            const Picture a = draw1(R, 500, 80, bg, [&] { drawSwatches(R, cpu); }), b = draw1(R, 500, 80, bg, [&] { drawSwatches(R, gpu); });
            // 8-bit rounding: the colour is the same number to about 1e-6 (float against double); where it falls on x.5 of a level the two can round apart by one level
            report(dir, std::string("swatches ") + (wheel ? "Wheel" : "Sign") + (light ? " light page" : " dark page"), a, b, 1);
            if (!wheel) continue;                                             // 0.114.0: the Wheel with the Rabi mode's grey group 24 (atom::neutralRgb against the shaders' neutralRgb)
            const DotColours cn = makeDotColours(false, true, light, kPlus, kMinus, true), gn = makeDotColours(true, true, light, kPlus, kMinus, true);
            check(std::string("swatches Wheel + grey: 25 groups, the 25th grey (r = g = b within 0.01)") + (light ? " light page" : " dark page"), cn.n == 25 && gn.n == 25 && std::fabs(cn.c[24].r - cn.c[24].g) < 0.01 && std::fabs(cn.c[24].g - cn.c[24].b) < 0.01);
            const Picture an = draw1(R, 500, 80, bg, [&] { drawSwatches(R, cn); }), bn = draw1(R, 500, 80, bg, [&] { drawSwatches(R, gn); });
            report(dir, std::string("swatches Wheel + grey") + (light ? " light page" : " dark page"), an, bn, 1);
        }
}

// the scene's cloud, the way atom_view builds it, in the benchmark's own camera
struct SceneCloud { AtomLab L; std::vector<unsigned char> grp; std::vector<float> PX, PY, PD; CloudCamera cam; double w = 1040, h = 713; long cnt = 0; };
static void setupScene(SceneCloud& S, int which, const char* fAx = nullptr) {
    testPresetSetup(S.L, atomPresetOld(which), S.w, S.h);
    if (fAx) { S.L.setParam("fAx", std::string(fAx)); S.L.resetView(); for (int i = 0; i < 40000 && S.L.s.k < S.L.cloudCap(); i++) S.L.step(1.0 / 240); }   // a complex 4f: the phase takes every value, so all 24 colours show
    S.cnt = std::min<long>(S.L.s.k, S.L.cloudCap());
    S.grp.resize(std::size_t(S.cnt));
    plainGroups(S.L.usesWheel(), S.L.s.ph.data(), S.L.s.sg.data(), S.cnt, S.grp.data());
    const double m = std::min(S.w, S.h), pxm = S.L.pxPerM(m, S.L.s.szCur) * std::pow(10, S.L.p.zoom), ext = kExt[S.L.sizeN()] / S.L.p.Z * kA0;
    S.cam = {S.w / 2, S.h / 2, pxm, std::cos(S.L.s.yaw), std::sin(S.L.s.yaw), std::cos(S.L.s.pitch), std::sin(S.L.s.pitch), ext};
    projectCloud(S.L.s.pts.data(), S.cnt, S.cam, S.w, S.h, S.PX, S.PY, S.PD);
}
static void drawScene3D(render::Renderer2D& R, SceneCloud& S, const DotColours& dc) {
    std::vector<Blob> B;
    buildClassic3D(S.PX.data(), S.PY.data(), S.PD.data(), S.grp.data(), S.cnt, dc, cloudDotWeight(S.L.cloudCap()), B);
    R.blobsPalette(B.data(), int(B.size()), false, dc.palette());
}
static void drawScene2D(render::Renderer2D& R, SceneCloud& S, const DotColours& dc) {
    std::vector<SideDot> side;
    sideDots(S.L.s.pts.data(), S.cnt, S.grp.data(), dc.n, S.cam.cx, S.cam.cy, S.cam.pxm, S.w, S.h, dc.gpu, side);
    std::vector<Blob> B;
    for (const SideDot& d : side) B.push_back(squareDot(dc, d.x, d.y, 1, d.g, 0.3 * cloudDotWeight(S.L.cloudCap())));
    R.blobsPalette(B.data(), int(B.size()), false, dc.palette());
}

static void scenes(render::Renderer2D& R, const std::string& dir) {
    struct Sc { int which; const char* name; bool d3; const char* fAx; };
    const Sc list[] = {{5, "scene 8 Cloud 3D Wheel", true, nullptr}, {6, "scene 9 Cloud 3D Sign", true, nullptr}, {7, "scene 10 Cloud 2D Wheel", false, nullptr},
                      {5, "complex 4f m+3 Cloud 3D Wheel", true, "m+3"}, {7, "complex 4f m+3 Cloud 2D Wheel", false, "m+3"}};
    for (const Sc& sc : list)
        for (bool light : {false, true}) {
            static SceneCloud S;                       // (big: kept)
            setupScene(S, sc.which, sc.fAx);
            const bool wheel = S.L.usesWheel();
            check(std::string(sc.name) + ": the scene has 48,000 dots", S.cnt == 48000);
            if (sc.fAx) { int u[kPhaseBins] = {}; for (unsigned char g : S.grp) u[std::min<int>(g, kPhaseBins - 1)]++; int k = 0; for (int x : u) k += x > 0; check(std::string(sc.name) + ": uses at least 20 of the 24 colours", k >= 20); }
            const Color bg = light ? Color{1, 1, 1, 1} : render::hexColor("#1e1e21");
            const DotColours cpu = makeDotColours(false, wheel, light, light ? render::hexColor("#2f6fed") : kPlus, kMinus), gpu = makeDotColours(true, wheel, light, light ? render::hexColor("#2f6fed") : kPlus, kMinus);
            const Picture a = draw1(R, 1040, 713, bg, [&] { if (sc.d3) drawScene3D(R, S, cpu); else drawScene2D(R, S, cpu); });
            const Picture b = draw1(R, 1040, 713, bg, [&] { if (sc.d3) drawScene3D(R, S, gpu); else drawScene2D(R, S, gpu); });
            report(dir, std::string(sc.name) + (light ? " light page" : " dark page"), a, b, 1);
            // the picture is not empty, and uses many colours (the wheel)
            long lit = 0; for (std::size_t i = 0; i < a.px.size(); i += 4) lit += a.px[i] != a.px[0] || a.px[i + 1] != a.px[1] || a.px[i + 2] != a.px[2];
            check(std::string(sc.name) + (light ? " light page" : " dark page") + ": the picture shows the cloud (more than 5,000 pixels differ from the page)", lit > 5000);
        }
}

// 0.13 stage 4 part C: the renderer takes a finished list of blobs without copying it; the pictures of scenes 8 and 10 made the new way (sideBlobs, a kept vector, blobsPaletteTake) equal the old way's
static bool sameBlobs(const std::vector<Blob>& a, const std::vector<Blob>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); i++)
        if (std::memcmp(&a[i], &b[i], sizeof(Blob)) != 0) return false;       // (no padding in a Blob: 4 + 4 + 4 floats and 3 Colors)
    return true;
}
static void cloudBuffers(render::Renderer2D& R, const std::string& dir) {
    const DotColours dc = makeDotColours(true, true, false, kPlus, kMinus);
    std::vector<Blob> list;
    for (int i = 0; i < 1000; i++) list.push_back(squareDot(dc, i * 0.5, i * 0.25, 1, i % dc.n, 0.3));
    const std::vector<Blob> keep = list;
    render::Renderer2D A, B2;                                              // (nothing is drawn with these two: only what they hold is compared)
    A.begin(1040, 713); B2.begin(1040, 713);
    A.blobsPalette(list.data(), int(list.size()), false, dc.palette());
    const Blob* before = list.data();
    B2.blobsPaletteTake(list, false, dc.palette());
    check("blobsPaletteTake: the renderer holds the same blobs and draw calls as with blobsPalette", sameBlobs(A.pendingBlobs(), B2.pendingBlobs()) && A.pendingSegments() == B2.pendingSegments());
    check("blobsPaletteTake: the first list is taken over without a copy (the renderer's buffer is the caller's old one) and the caller's vector is left empty", B2.pendingBlobs().data() == before && list.empty());
    std::vector<Blob> second(keep.begin(), keep.begin() + 300);
    A.blobsPalette(second.data(), int(second.size()), true, dc.palette());
    B2.blobsPaletteTake(second, true, dc.palette());
    check("blobsPaletteTake: a second list in the same frame is appended in order, as with the copy", A.pendingBlobs().size() == 1300 && sameBlobs(A.pendingBlobs(), B2.pendingBlobs()) && second.empty() && A.pendingSegments() == B2.pendingSegments());
    B2.begin(1040, 713);
    check("after begin() the renderer holds nothing", B2.pendingBlobs().empty());
    list.clear();
    B2.blobsPaletteTake(list, false, dc.palette());
    check("blobsPaletteTake of an empty list adds nothing", B2.pendingBlobs().empty() && B2.pendingSegments() == 0);

    // the pictures: scene 10 (side view) and scene 8 (Cloud 3D), the old copy way against the new way, the new way on a kept vector over three frames
    for (const int which : {7, 5}) {
        static SceneCloud S;
        setupScene(S, which);
        for (bool gpuColours : {true, false}) {
            const DotColours c = makeDotColours(gpuColours, true, false, kPlus, kMinus);
            const Picture oldWay = draw1(R, 1040, 713, render::hexColor("#1e1e21"), [&] { if (which == 5) drawScene3D(R, S, c); else drawScene2D(R, S, c); });
            std::vector<Blob> kept, held;
            std::vector<SideDot> side;
            Picture last{};
            long newAllocs = 0;
            for (int frame = 0; frame < 3; frame++) {
                const Blob* p0 = kept.data();
                last = draw1(R, 1040, 713, render::hexColor("#1e1e21"), [&] {
                    if (which == 5) buildClassic3D(S.PX.data(), S.PY.data(), S.PD.data(), S.grp.data(), S.cnt, c, cloudDotWeight(S.L.cloudCap()), kept);
                    else { sideDots(S.L.s.pts.data(), S.cnt, S.grp.data(), c.n, S.cam.cx, S.cam.cy, S.cam.pxm, S.w, S.h, c.gpu, side); sideBlobs(side, c, 0.3 * cloudDotWeight(S.L.cloudCap()), kept); }
                    R.blobsPaletteTake(kept, false, c.palette());
                });
                (void)p0; newAllocs += frame > 0 && kept.capacity() < 40000;
            }
            report(dir, std::string(which == 5 ? "scene 8" : "scene 10") + (gpuColours ? " GPU colours On" : " GPU colours Off") + ", blobs taken by the renderer (frame 3)", oldWay, last, 0);
            check(std::string(which == 5 ? "scene 8" : "scene 10") + ": the vector the caller keeps stays big after the swaps (no regrowing from empty)", newAllocs == 0);
        }
    }
}

static void glowDots(render::Renderer2D& R, const std::string& dir) {                                         // soft dots (Glow style): additive on a dark page, alpha-blended on a light one
    for (bool light : {false, true}) {
        std::vector<float> xy; std::vector<unsigned char> g;
        std::uint32_t s = 12345;
        auto rnd = [&] { s = s * 1664525u + 1013904223u; return double(s >> 8) / 16777216.0; };
        for (int i = 0; i < 6000; i++) { xy.push_back(float(60 + 380 * rnd())); xy.push_back(float(60 + 280 * rnd())); g.push_back((unsigned char)(rnd() * kPhaseBins)); }
        const Color bg = light ? Color{1, 1, 1, 1} : render::hexColor("#1e1e21");
        Picture shots[2];
        for (int gpu = 0; gpu < 2; gpu++) {
            const DotColours dc = makeDotColours(gpu == 1, true, light, kPlus, kMinus);
            shots[gpu] = draw1(R, 500, 400, bg, [&] {
                std::vector<Blob> B;
                for (std::size_t i = 0; i < g.size(); i++) B.push_back(softDot(dc, xy[2 * i], xy[2 * i + 1], 4.6, g[i], light ? 0.5 : 0.12));
                R.blobsPalette(B.data(), int(B.size()), !light, dc.palette());
            });
        }
        report(dir, std::string("Glow soft dots Wheel ") + (light ? "light page" : "dark page (additive)"), shots[0], shots[1], 1);
    }
}


// ================= 0.13 stage 2: the superposition and the jump on the GPU (compute shaders; 0.69.0: Vulkan's) =================
// The CPU functions (AtomLab::superGroup, AtomLab::jumpGroups) are the reference. Every dot's shown / hidden decision and its colour group come from the GPU in 32-bit floats; they may
// differ from the 64-bit CPU numbers ONLY for a dot that is within float rounding of a threshold (its thinning odds against its fixed random number, or a colour-bin edge). Each differing
// dot is checked against a bound worked out here from the dot's own numbers; any other difference is a failure.
static const double kEps = 5.9604645e-8;      // kEps = 2^-24, the rounding of one 32-bit float operation (relative)
static double splitUniform(std::uint64_t z) {                             // the lab's splitmix64 finish as a double in [0, 1) (atom_sim.cpp: jumpUniform and superShown)
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL; z ^= z >> 31;
    return double(z >> 11) * (1.0 / 9007199254740992.0);
}
static double binEdgeDistance(double arg) {                               // radians from a phase to the nearest edge between two of the 24 bins (the edges are at (k + 1/2) 2 pi / 24)
    const double w = 2 * kPi / kPhaseBins;
    double t = std::fmod(arg - 0.5 * w, w); if (t < 0) t += w;
    return std::min(t, w - t);
}
struct GroupDiff { long dots = 0, shownDiff = 0, binDiff = 0, bad = 0; double worstRatio = 0; };
static void addDiff(GroupDiff& d, const GroupDiff& o) { d.dots += o.dots; d.shownDiff += o.shownDiff; d.binDiff += o.binDiff; d.bad += o.bad; d.worstRatio = std::max(d.worstRatio, o.worstRatio); }

// one superposition frame: the GPU groups against lab.superGroup, every difference accounted for
static GroupDiff compareSuper(AtomLab& L, render::IGroupCompute& gc, double theta, const std::string& what) {
    GroupDiff d;
    const long cnt = std::min<long>(L.s.k, L.cloudCap());
    std::vector<unsigned char> gpu(static_cast<std::size_t>(cnt));
    const bool ok = L.superGroupsGpu(gc, cnt, theta, gpu.data());
    check(what + ": the GPU kernel ran", ok);
    if (!ok) return d;
    const Superposition su = L.superState();
    const double a = su.a, b = su.b;
    const bool overlap = overlapAB(su.idA, su.idB) != 0.0;
    d.dots = cnt;
    for (long i = 0; i < cnt; i++) {
        const int cpu = L.superGroup(i, theta), g = gpu[std::size_t(i)];
        if (cpu == g) continue;
        const std::complex<double> A(L.s.sa[std::size_t(4 * i)], L.s.sa[std::size_t(4 * i + 1)]), B(L.s.sa[std::size_t(4 * i + 2)], L.s.sa[std::size_t(4 * i + 3)]);
        const std::complex<double> c = a * A + b * B * std::exp(std::complex<double>(0, -theta));
        const double S = a * std::abs(A) + b * std::abs(B), cm = std::max(std::abs(c), 1e-300);
        if ((cpu == 255) != (g == 255)) {                                  // shown on one side only: the dot's odds are within rounding of its random number
            d.shownDiff++;
            double w, u;
            if (overlap) { w = std::norm(a * A + b * B); u = 0; }
            else { const double q = 0.5 * (std::norm(A) + std::norm(B)); w = std::norm(c) / q; u = splitUniform(std::uint64_t(i) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL); }
            const double thr = overlap ? 0.0 : w / 2, tol = overlap ? 1e-30 : thr * 1.5e-6 * (S / cm + 1) + 3.1e-8;
            const double ratio = std::fabs(u - thr) / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  dot %ld: CPU %d GPU %d, u %.9g, w/2 %.9g, tolerance %.3g\n", i, cpu, g, u, thr, tol); }
        } else {                                                           // shown in both, in different colour bins: the phase is within rounding of a bin edge
            d.binDiff++;
            const double ph = std::arg(c), tol = 4 * 3 * kEps * S / cm + 2e-6, ratio = binEdgeDistance(ph) / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  dot %ld: CPU bin %d GPU bin %d, phase %.9g, distance to a bin edge %.3g, tolerance %.3g\n", i, cpu, g, ph, binEdgeDistance(ph), tol); }
        }
    }
    return d;
}

// one jump frame: the same for the two populations of dots of a cloud jump
static GroupDiff compareJump(AtomLab& L, render::IGroupCompute& gc, const std::string& what) {
    GroupDiff d;
    const long jn = L.jumpDots();
    std::vector<unsigned char> gpu(static_cast<std::size_t>(2 * jn)), cpu(static_cast<std::size_t>(2 * jn));
    L.jumpGroups(cpu.data());
    const bool ok = L.jumpGroupsGpu(gc, gpu.data());
    check(what + ": the GPU kernel ran", ok);
    if (!ok) return d;
    d.dots = 2 * jn;
    const double sh = L.jumpShareTo();                                   // 0.49.3: each population is shown with its level's share; a dot's colour is its own level's phase
    const bool wheel = L.p.phase == "Wheel";
    for (long k = 0; k < 2 * jn; k++) {
        const int cg = cpu[std::size_t(k)], gg = gpu[std::size_t(k)];
        if (cg == gg) continue;
        const int pop = k >= jn ? 1 : 0; const long i = k - pop * jn;
        const std::vector<float>& arr = pop ? L.s.jB : L.s.jA;
        const std::complex<double> own = pop ? std::complex<double>(arr[std::size_t(4 * i + 2)], arr[std::size_t(4 * i + 3)]) : std::complex<double>(arr[std::size_t(4 * i)], arr[std::size_t(4 * i + 1)]);
        if ((cg == 255) != (gg == 255)) {
            d.shownDiff++;
            const double f = pop ? sh : 1 - sh, uu = splitUniform((std::uint64_t(i) + (std::uint64_t(pop) << 40)) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL);
            const double tol = 2e-7;       // the share is sent as a float (rounding 6e-8 of 1)
            const double ratio = std::fabs(uu - f) / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  jump dot pop %d i %ld: CPU %d GPU %d, u %.9g, share %.9g\n", pop, i, cg, gg, uu, f); }
        } else {
            d.binDiff++;
            const double ph = std::arg(own), tol = 4 * 3 * kEps + 2e-6;
            const double dist = wheel ? binEdgeDistance(ph) : std::fabs(std::fabs(ph) - kPi / 2);      // Sign: the two colours meet where Re = 0, at phase +- pi/2
            const double ratio = dist / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  jump dot pop %d i %ld: CPU bin %d GPU bin %d, phase %.9g, distance %.3g\n", pop, i, cg, gg, ph, dist); }
        }
    }
    return d;
}

// a Classic Cloud 3D picture from given colour groups (the pipeline of atom_view.cpp: projection, depth bands, draw order, one palette draw)
static Picture groupPicture(render::Renderer2D& R, AtomLab& L, const std::vector<unsigned char>& grp, bool jump, bool light = false) {
    const double w = 1040, h = 713;
    std::vector<float> all;
    const float* PTS = L.s.pts.data();
    long cnt = long(grp.size());
    if (jump) { const long jn = L.jumpDots(); all.assign(L.s.pts.begin(), L.s.pts.begin() + 3 * jn); all.insert(all.end(), L.s.jp.begin(), L.s.jp.begin() + 3 * jn); PTS = all.data(); }
    const double pxm = L.pxPerM(std::min(w, h), L.s.szCur) * std::pow(10, L.p.zoom), ext = kExt[L.sizeN()] / L.p.Z * kA0;
    std::vector<float> PX, PY, PD;
    projectCloud(PTS, cnt, CloudCamera{w / 2, h / 2, pxm, std::cos(L.s.yaw), std::sin(L.s.yaw), std::cos(L.s.pitch), std::sin(L.s.pitch), ext}, w, h, PX, PY, PD);
    const DotColours dc = makeDotColours(true, L.usesWheel(), light, kPlus, kMinus, L.usesWheel() && L.rabiOn());   // (0.114.0: the Rabi mode's grey group)
    std::vector<Blob> B;
    buildClassic3D(PX.data(), PY.data(), PD.data(), grp.data(), cnt, dc, cloudDotWeight(L.cloudCap()), B);
    return draw1(R, 1040, 713, light ? Color{1, 1, 1, 1} : render::hexColor("#1e1e21"), [&] { R.blobsPalette(B.data(), int(B.size()), false, dc.palette()); });
}

static Picture g_cpuSuper14;                                               // scene 14 at beat 0 drawn from CPU groups by the card renderer, for the fallback test

static void gpuSuperScenes(render::Renderer2D& R, const std::string& dir) {
    render::IGroupCompute* gc = R.compute();
    check("Vulkan: the renderer made a compute object", gc != nullptr && gc->ok());
    if (!gc) return;
    struct Sc { int which; const char* name; };
    const Sc list[] = {{10, "scene 13 2p z + 2p x"}, {11, "scene 14 2p x + 2p m+1 (overlap)"}, {12, "scene 15 2p z + 3d z2 (beats)"}};
    for (const Sc& sc : list) {
        AtomLab L;
        testPresetSetup(L, atomPresetOld(sc.which), 1040, 713);
        check(std::string(sc.name) + ": the scene's superposition is on and has the 48,000 dots", L.superOn() && L.s.k >= 48000);
        GroupDiff total;
        for (const double beat : {0.0, 1.0, 2.0, 0.37, 3.1}) {              // t = 0, a quarter beat, half a beat (one beat is 4 s of the lab's beat clock), and two other times
            L.s.beatT = beat;
            const double theta = L.beatTheta();
            addDiff(total, compareSuper(L, *gc, theta, std::string(sc.name) + " at beat clock " + std::to_string(beat).substr(0, 4)));
        }
        std::printf("%-34s %ld dot-frames: %ld shown/hidden differences, %ld colour-bin differences (each within %.3g of its tolerance, worst)\n", sc.name, total.dots, total.shownDiff, total.binDiff, total.worstRatio);
        check(std::string(sc.name) + ": every dot's GPU decision equals the CPU one, except dots within float rounding of a threshold (none outside the tolerance)", total.bad == 0);
        check(std::string(sc.name) + ": differing dots are rare (under 0.05 % of the dot-frames)", double(total.shownDiff + total.binDiff) < 5e-4 * double(total.dots));
        // pictures: CPU groups against GPU groups, at beat 0, a quarter beat and half a beat
        for (const double beat : {0.0, 1.0, 2.0}) {
            L.s.beatT = beat;
            const double theta = L.beatTheta();
            const long cnt = std::min<long>(L.s.k, L.cloudCap());
            std::vector<unsigned char> cpu(static_cast<std::size_t>(cnt)), gpu(static_cast<std::size_t>(cnt));
            for (long i = 0; i < cnt; i++) cpu[std::size_t(i)] = (unsigned char)L.superGroup(i, theta);
            L.superGroupsGpu(*gc, cnt, theta, gpu.data());
            const Picture a = groupPicture(R, L, cpu, false), b = groupPicture(R, L, gpu, false);
            report(dir, std::string(sc.name) + " beat " + (beat == 0 ? "0" : beat == 1 ? "quarter" : "half"), a, b, 40);
            if (sc.which == 11 && beat == 0) g_cpuSuper14 = a;
        }
    }
}


// ================= 0.114.0: the Laser pulse (Rabi) mode's density matrix on the GPU (kGroupsCS uMode 2) =================
// The CPU reference is AtomLab::rabiGroups (atom::rabiGroupOf). A dot may differ only where its fixed random number is within float rounding of one of its two thresholds
// (the mixed part's odds inc, or inc + r |c|^2 / (|A|^2 + |B|^2)), or where both show it in neighbouring phase bins within rounding of a bin edge. Any other difference fails.
static GroupDiff compareRabi(AtomLab& L, render::IGroupCompute& gc, const std::string& what) {
    GroupDiff d;
    const long cnt = std::min<long>(L.s.k, L.cloudCap());
    std::vector<unsigned char> gpu(static_cast<std::size_t>(cnt)), cpu(static_cast<std::size_t>(cnt));
    L.rabiGroups(cnt, cpu.data());
    const bool ok = L.rabiGroupsGpu(gc, cnt, gpu.data());
    check(what + ": the GPU kernel ran", ok);
    if (!ok) return d;
    const RabiDraw rd = rabiDraw(L.s.bloch);
    d.dots = cnt;
    for (long i = 0; i < cnt; i++) {
        const int c0 = cpu[std::size_t(i)], g = gpu[std::size_t(i)];
        if (c0 == g) continue;
        const std::complex<double> A(L.s.sa[std::size_t(4 * i)], L.s.sa[std::size_t(4 * i + 1)]), B(L.s.sa[std::size_t(4 * i + 2)], L.s.sa[std::size_t(4 * i + 3)]);
        const std::complex<double> c = rd.a * A + rd.b * B * std::complex<double>(rd.emRe, rd.emIm);
        const double S = rd.a * std::abs(A) + rd.b * std::abs(B), cm = std::max(std::abs(c), 1e-300);
        const bool binPair = c0 < 24 && g < 24;
        if (!binPair) {                                                    // shown / hidden / grey differ: the dot's number is within rounding of a threshold
            d.shownDiff++;
            const double q = 0.5 * (std::norm(A) + std::norm(B)), w = std::norm(c) / q, u = splitUniform(std::uint64_t(i) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL);
            const double t1 = rd.inc, t2 = rd.inc + rd.r * (w / 2);
            const double tol = t2 * 1.5e-6 * (S / cm + 1) + 3.1e-8, ratio = std::min(std::fabs(u - t1), std::fabs(u - t2)) / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  rabi dot %ld: CPU %d GPU %d, u %.9g, thresholds %.9g %.9g, tolerance %.3g\n", i, c0, g, u, t1, t2, tol); }
        } else {
            d.binDiff++;
            const double ph = std::arg(c), tol = 4 * 3 * kEps * S / cm + 2e-6, ratio = binEdgeDistance(ph) / tol;
            d.worstRatio = std::max(d.worstRatio, ratio);
            if (!(ratio <= 1)) { d.bad++; if (d.bad < 4) std::printf("  rabi dot %ld: CPU bin %d GPU bin %d, phase %.9g\n", i, c0, g, ph); }
        }
    }
    return d;
}
static void gpuRabiScenes(render::Renderer2D& R, const std::string& dir) {
    render::IGroupCompute* gc = R.compute();
    check("Vulkan (Rabi): the renderer made a compute object", gc != nullptr && gc->ok());
    if (!gc) return;
    AtomLab L;
    testPresetSetup(L, "h_rabi_pulse", 1040, 713);
    check("atom.rabi_pulse: the Rabi mode is on with 48,000 dots", L.rabiOn() && L.s.k >= 48000);
    // pure (the ground level, after a pi/2 pulse, a detuned pure state), partly mixed (decay), the steady state, and fully mixed (r = 0, every shown dot grey)
    const double pi = 3.14159265358979323846;
    const Bloch half = blochStep(Bloch{}, BlochRates{4, 0, 0}, pi / 2 / 4);
    struct St { Bloch b; const char* name; };
    const St states[] = {{Bloch{}, "pure 1s"}, {half, "pure, after a pi/2 pulse"}, {blochStep(Bloch{}, BlochRates{3, 1.7, 0}, 0.9), "pure, detuned"},
                         {blochStep(half, BlochRates{0, 0.8, 1}, 0.7), "partly mixed (decay)"}, {blochStep(Bloch{}, BlochRates{5, 0, 1}, 40), "steady state, Omega 5 Gamma"},
                         {Bloch{0.1, -0.2, 0.15}, "mostly mixed"}, {Bloch{0, 0, 0}, "fully mixed"}};
    GroupDiff total;
    for (const St& st : states) {
        L.s.bloch = st.b;
        addDiff(total, compareRabi(L, *gc, std::string("atom.rabi_pulse, ") + st.name));
    }
    std::printf("%-34s %ld dot-frames: %ld shown/hidden/grey differences, %ld colour-bin differences (each within %.3g of its tolerance, worst)\n", "atom.rabi_pulse (7 states)", total.dots, total.shownDiff, total.binDiff, total.worstRatio);
    check("atom.rabi_pulse: every dot's GPU group equals the CPU one, except dots within float rounding of a threshold (none outside the tolerance)", total.bad == 0);
    check("atom.rabi_pulse: differing dots are rare (under 0.05 % of the dot-frames)", double(total.shownDiff + total.binDiff) < 5e-4 * double(total.dots));
    {   // the fully mixed state: every dot shown is grey, half of them shown
        L.s.bloch = Bloch{0, 0, 0};
        const long cnt = std::min<long>(L.s.k, L.cloudCap());
        std::vector<unsigned char> g(static_cast<std::size_t>(cnt));
        long grey = 0, shown = 0;
        if (L.rabiGroupsGpu(*gc, cnt, g.data())) for (unsigned char v : g) { grey += v == kNeutralGroup; shown += v != 255; }
        check("atom.rabi_pulse, fully mixed: on the GPU every shown dot is grey and about half are shown (" + std::to_string(grey) + " of " + std::to_string(shown) + " of " + std::to_string(cnt) + ")",
              grey == shown && std::fabs(double(shown) / double(cnt) - 0.5) < 0.01);
    }
    // pictures: CPU groups against GPU groups through the card renderer (the grey group too): at most 1 % of the pixels over 8 levels
    for (const St& st : {states[1], states[3], states[6]}) {
        L.s.bloch = st.b;
        const long cnt = std::min<long>(L.s.k, L.cloudCap());
        std::vector<unsigned char> cpu(static_cast<std::size_t>(cnt)), gpu(static_cast<std::size_t>(cnt));
        L.rabiGroups(cnt, cpu.data());
        L.rabiGroupsGpu(*gc, cnt, gpu.data());
        const Picture a = groupPicture(R, L, cpu, false), b = groupPicture(R, L, gpu, false);
        const Diff df = compare(a, b);
        long over = 0;
        for (std::size_t i = 0; i < a.px.size(); i += 4) { int m = 0; for (int c = 0; c < 3; c++) m = std::max(m, std::abs(int(a.px[i + c]) - int(b.px[i + c]))); over += m > 8; }
        std::printf("%-46s %ld of %ld pixels over 8 levels (largest %d)\n", (std::string("atom.rabi_pulse picture, ") + st.name).c_str(), over, df.total, df.maxLevel);
        check(std::string("atom.rabi_pulse picture, ") + st.name + ": CPU groups against GPU groups, at most 1 % of the pixels over 8 levels", double(over) <= 0.01 * double(df.total));
        save(dir, std::string("rabi ") + st.name, a, b);
    }
}


// Directed edge cases: dots PUT on a colour-bin edge and on a thinning threshold (the real scenes have almost none), so that the CPU and the GPU really do disagree for some, and every
// disagreement is within the stated tolerance. This also tests the incremental upload: the dots are changed in place and only their range is marked dirty, as walkSuper does.
static void gpuEdgeCases(render::Renderer2D& R) {
    render::IGroupCompute* gc = R.compute();
    if (!gc) return;
    {   // 1. colour-bin edges: B = 0, so the phase is arg(A); A at the phase of a bin edge plus a small step
        AtomLab L; testPresetSetup(L, "u238_super_beats", 1040, 713);                               // 2p z + 3d z2, it beats
        const double theta0 = L.beatTheta();
        std::vector<unsigned char> warm(static_cast<std::size_t>(std::min<long>(L.s.k, L.cloudCap())));
        L.superGroupsGpu(*gc, long(warm.size()), theta0, warm.data());                     // a first full upload, as a frame does
        const double steps[] = {-2e-6, -5e-7, -1e-7, -3e-8, 0.0, 3e-8, 1e-7, 5e-7, 2e-6};
        long n = 0;
        const double w = 2 * 3.14159265358979323846 / kPhaseBins;
        for (long i = 0; i < 4000 && n < 4000; i++) {
            const double u = splitUniform(std::uint64_t(i) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL);
            if (u > 0.4) continue;                                             // B = 0: the dot is shown when u < a^2 * 2 / 2 = 0.5, so u < 0.4 is shown with room to spare
            const int k = int(n % kPhaseBins); const double phi = (k + 0.5) * w + steps[(n / kPhaseBins) % 9];
            L.s.sa[std::size_t(4 * i)] = float(std::cos(phi)); L.s.sa[std::size_t(4 * i + 1)] = float(std::sin(phi)); L.s.sa[std::size_t(4 * i + 2)] = 0.f; L.s.sa[std::size_t(4 * i + 3)] = 0.f;
            n++;
        }
        L.s.saDirtyLo = 0; L.s.saDirtyHi = 4000;                               // only these dots changed: the GPU must take just them
        const GroupDiff d = compareSuper(L, *gc, theta0, "edge dots on bin edges");
        std::printf("dots put on bin edges: %ld; differing: %ld shown/hidden, %ld colour bin (worst %.3g of its tolerance)\n", n, d.shownDiff, d.binDiff, d.worstRatio);
        check("edge dots: some dots on a bin edge really come out in a different bin on the GPU (the test is not vacuous)", d.binDiff > 0);
        check("edge dots: every one of them is within the tolerance of a bin edge", d.bad == 0);
        check("edge dots: the incremental upload took the changed dots (all other dots equal)", d.shownDiff + d.binDiff < n / 2);
    }
    {   // 2. thinning thresholds: A = 1, B = beta (real), theta = 0 (2p z + 2p x: one energy), so |c|^2 / q is a known function of beta; beta is chosen so that w / 2 = u + step for the dot's own u
        AtomLab L; testPresetSetup(L, "u238_super_orthogonal", 1040, 713);
        const Superposition su = L.superState();
        const double a = su.a, b = su.b;
        const double steps[] = {-3e-6, -1e-6, -3e-7, -1e-7, 0.0, 1e-7, 3e-7, 1e-6, 3e-6};
        long n = 0;
        for (long i = 0; i < 20000 && n < 2000; i++) {
            const double u = splitUniform(std::uint64_t(i) * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL), target = u + steps[n % 9];
            if (target < 0.52 || target > 0.97) continue;                      // w / 2 = (a + b beta)^2 / (1 + beta^2) is between 1/2 (beta = 0 gives a^2 = 1/2... up to 1) for beta in (0, 1)
            double lo = 0, hi = 1;
            for (int it = 0; it < 80; it++) { const double m = 0.5 * (lo + hi), f = (a + b * m) * (a + b * m) / (1 + m * m); if (f < target) lo = m; else hi = m; }
            const double beta = 0.5 * (lo + hi);
            L.s.sa[std::size_t(4 * i)] = 1.f; L.s.sa[std::size_t(4 * i + 1)] = 0.f; L.s.sa[std::size_t(4 * i + 2)] = float(beta); L.s.sa[std::size_t(4 * i + 3)] = 0.f;
            n++;
        }
        L.s.saDirtyLo = 0; L.s.saDirtyHi = 20000;
        const GroupDiff d = compareSuper(L, *gc, L.beatTheta(), "edge dots on thinning thresholds");
        std::printf("dots put on a thinning threshold: %ld; differing: %ld shown/hidden, %ld colour bin (worst %.3g of its tolerance)\n", n, d.shownDiff, d.binDiff, d.worstRatio);
        check("edge dots: some dots on a thinning threshold really come out differently on the GPU (the test is not vacuous)", d.shownDiff > 0);
        check("edge dots: every one of them is within the tolerance of its threshold", d.bad == 0);
    }
    {   // 2b. the real thing: frames in which the lab keeps sampling new dots (walkSuper writes 64 amplitudes a frame and marks them), the GPU copy following by dirty ranges only
        AtomLab L; testPresetSetup(L, "u238_super_beats", 1040, 713);
        GroupDiff total;
        for (int frame = 0; frame < 40; frame++) {
            L.tick(1.0 / 240); L.step(1.0 / 240);
            addDiff(total, compareSuper(L, *gc, L.beatTheta(), "frame " + std::to_string(frame) + " of a running superposition"));
        }
        std::printf("40 running frames of scene 15: %ld dot-frames, %ld differences (worst %.3g of its tolerance)\n", total.dots, total.shownDiff + total.binDiff, total.worstRatio);
        check("running frames: the GPU copy kept up by dirty ranges (every frame equal to the CPU, except edge dots)", total.bad == 0 && total.shownDiff + total.binDiff < 5e-4 * double(total.dots));
    }
    {   // 3. a new epoch (the lab restarted) is a full upload: after a restart the GPU must not keep the old dots
        AtomLab L; testPresetSetup(L, "u238_super_overlap", 1040, 713);
        std::vector<unsigned char> g(static_cast<std::size_t>(std::min<long>(L.s.k, L.cloudCap())));
        L.superGroupsGpu(*gc, long(g.size()), 0, g.data());
        const std::uint64_t e0 = L.s.saEpoch;
        L.restart();
        check("restart: the amplitude array gets a new epoch", L.s.saEpoch != e0);
        for (int i = 0; i < 40000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);
        const GroupDiff d = compareSuper(L, *gc, 0, "after a restart");
        check("restart: the GPU copy follows the new dots", d.bad == 0 && d.shownDiff + d.binDiff < 50);
    }
}

// ================= 0.13 stage 3: the 90 % outline on the GPU (compute shaders; 0.69.0: Vulkan's) =================
// The CPU functions (outlineGridCpu, outlineLevelCpu, outlinePlaneCpu, outlineFromGrid) are the reference. The GPU's density grid may differ from the CPU's only within float rounding; the 90 % level it
// finds must be the right level FOR ITS OWN GRID (the enclosed probability of the cells at or above it is 0.9 to the float sum's accuracy, and the next higher cell value encloses less), and must agree
// with the CPU's level to 1e-4 relative; the Slice's plane likewise. Jobs are polled the way the app does it (never blocking); here the test just keeps asking, with a short sleep.
static bool waitGrid(render::IOutlineCompute& oc, int job, std::vector<float>& g, float& lv) {
    for (int i = 0; i < 5000; i++) { const render::JobState st = oc.pollGrid(job, g, lv); if (st == render::JobState::Done) return true; if (st == render::JobState::Failed) return false; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return false;
}
static bool waitPlane(render::IOutlineCompute& oc, int job, std::vector<float>& v) {
    for (int i = 0; i < 5000; i++) { const render::JobState st = oc.pollPlane(job, v); if (st == render::JobState::Done) return true; if (st == render::JobState::Failed) return false; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return false;
}
// largest relative difference between two density grids, where the CPU cell is at least 1e-3 of the grid's maximum; and (for the rest) the largest absolute difference as a share of the maximum.
// The bounds: 32-bit floats carry 6e-8; the radial Laguerre polynomial and the angular polynomials are sums with signs, so near a node the result is smaller than its terms and the relative error
// is amplified by terms / result: measured up to 4.3e-5 relative (3d z2 plane), so the bound is 2e-4 for cells above 0.1 % of the maximum, and 2e-6 of the maximum for all the others.
struct ValDiff { double rel = 0, small = 0, gmax = 0; long over = 0; };
static ValDiff compareValues(const std::vector<float>& gpu, const std::vector<float>& cpu) {
    ValDiff d;
    for (float v : cpu) d.gmax = std::max(d.gmax, double(v));
    for (std::size_t i = 0; i < cpu.size(); i++) {
        const double c = cpu[i], g = gpu[i], diff = std::fabs(g - c);
        if (c >= 1e-3 * d.gmax) { d.rel = std::max(d.rel, diff / c); if (diff > 2e-4 * c) d.over++; }
        else { d.small = std::max(d.small, diff / d.gmax); if (diff > 2e-6 * d.gmax) d.over++; }
    }
    return d;
}


// A Classic Cloud 3D picture with the outline's wireframe (slice == nullptr), or a Slice picture with the cut's contour: the drawing of atom_view.cpp, line for line
static Picture outlinePicture(render::Renderer2D& R, AtomLab& L, const Outline& O, const std::vector<OutSeg2>* slice, bool light) {
    const double w = 1040, h = 713;
    const long cnt = std::min<long>(L.s.k, L.cloudCap());
    std::vector<unsigned char> grp(static_cast<std::size_t>(cnt));
    plainGroups(L.usesWheel(), L.s.ph.data(), L.s.sg.data(), cnt, grp.data());
    const double pxm = L.pxPerM(std::min(w, h), L.s.szCur) * std::pow(10, L.p.zoom), ext = kExt[L.sizeN()] / L.p.Z * kA0, cx = w / 2, cy = h / 2;
    const double ca = std::cos(L.s.yaw), sa = std::sin(L.s.yaw), cb = std::cos(L.s.pitch), sb = std::sin(L.s.pitch);
    const Color fg = light ? render::hexColor("#1c1c1a") : render::hexColor("#eeeeee"), accent = light ? render::hexColor("#2f6fed") : kPlus;
    const DotColours dc = makeDotColours(true, L.usesWheel(), light, accent, kMinus);
    const double olUnit = kA0 / L.p.Z * pxm;
    return draw1(R, 1040, 713, light ? Color{1, 1, 1, 1} : render::hexColor("#1e1e21"), [&] {
        std::vector<Blob> B;
        if (!slice) {
            std::vector<float> PX, PY, PD;
            projectCloud(L.s.pts.data(), cnt, CloudCamera{cx, cy, pxm, ca, sa, cb, sb, ext}, w, h, PX, PY, PD);
            buildClassic3D(PX.data(), PY.data(), PD.data(), grp.data(), cnt, dc, cloudDotWeight(L.cloudCap()), B);
            R.blobsPalette(B.data(), int(B.size()), false, dc.palette());
            const double um = kA0 / L.p.Z;
            const auto pr = [&](double x, double y, double z, double& X, double& Y, double& t) {
                x *= um; y *= um; z *= um;
                const double x1 = x * ca - y * sa, y1 = x * sa + y * ca, dep = y1 * cb - z * sb, up = y1 * sb + z * cb, f = 1 / (1 + dep / (4 * ext));
                X = cx + x1 * pxm * f; Y = cy - up * pxm * f; t = std::max(-1.0, std::min(1.0, dep / ext));
            };
            for (const OutSeg3& g : O.wire) {
                double X0, Y0, t0, X1, Y1, t1;
                pr(g.x0, g.y0, g.z0, X0, Y0, t0); pr(g.x1, g.y1, g.z1, X1, Y1, t1);
                Color c = fg; c.a = float(std::max(0.0, std::min(1.0, 0.42 - 0.22 * 0.5 * (t0 + t1 + 2) / 2)));
                R.line(X0, Y0, X1, Y1, 0.9, c);
            }
        } else {
            const double size = kExt[L.sizeN()] / L.p.Z * kA0, off = L.cutOffsetM(), th = 0.07 * size;
            for (long i = 0; i < cnt; i++) {
                const double dist = std::fabs(L.s.pts[std::size_t(3 * i + 1)] - off);
                if (dist > th || grp[std::size_t(i)] == kHiddenGroup) continue;
                const double X = cx + L.s.pts[std::size_t(3 * i)] * pxm, Y = cy - L.s.pts[std::size_t(3 * i + 2)] * pxm;
                if (X < -2 || X > w || Y < -2 || Y > h) continue;
                B.push_back(squareDot(dc, X - 1 + 1.25, Y - 1 + 1.25, 1.25, grp[std::size_t(i)], 0.6 * (1 - 0.6 * dist / th) * cloudDotWeight(L.cloudCap())));
            }
            R.blobsPalette(B.data(), int(B.size()), false, dc.palette());
            Color c = fg; c.a = 0.6f;
            for (const OutSeg2& g : *slice) R.line(cx + g.x0 * olUnit, cy - g.y0 * olUnit, cx + g.x1 * olUnit, cy - g.y1 * olUnit, 1.1, c);
        }
    });
}

static AtomLab* outlineLab(AtomLab& L, const char* shell, const char* axKey, const char* ax, const char* view) {
    seedRandom(20260101);
    L.p = AtomParams::appDefaults(); L.p.elec = "Hydrogen-like"; L.p.super = "Off"; L.p.outline = "On"; L.viewW = 1040; L.viewH = 713;   // (0.46: one electron)
    L.setParam("Z", 92.0); L.setParam("N", 146.0); L.restart(); L.s.nucSeed = 1; L.s.spin = false;
    L.p.cstyle = "Classic"; L.p.cdens = "Normal";
    L.setParam("view", std::string(view)); L.setParam("orb", std::string(shell)); L.setParam(axKey, std::string(ax)); L.setParam("zoom", 0.0); L.resetView();
    L.p.outline = "On";
    for (int i = 0; i < 40000 && L.s.k < L.cloudCap(); i++) L.step(1.0 / 240);
    return &L;
}

static Picture g_cpuOutline2p;                                              // 2p z, Cloud 3D, the CPU outline, by the card renderer: for the fallback test

static void gpuOutlinePictures(render::Renderer2D& R, const std::string& dir) {
    render::IOutlineCompute* oc = R.outlineCompute();
    if (!oc) return;
    struct Sc { const char* shell; const char* axKey; const char* ax; const char* name; };
    const Sc list[] = {{"4f", "fAx", "z3", "4f z3"}, {"2p", "pAx", "z", "2p z"}, {"3d", "dAx", "z2", "3d z2"}};
    for (const Sc& sc : list)
        for (const char* view : {"Cloud 3D", "Slice"}) {
            AtomLab L;
            outlineLab(L, sc.shell, sc.axKey, sc.ax, view);
            const int fo = L.outlineStateId();
            const bool slice = std::string(view) == "Slice";
            clearOutlineCache(); setOutlineCompute(nullptr);
            const Outline cpuO = outlineOf(fo);
            const double off0 = L.p.cut * 0.5 * kExt[orbitals()[stateOrbital(fo)].n];
            const std::vector<OutSeg2> cpuSlice = slice ? outlineSlice(fo, false, off0) : std::vector<OutSeg2>();
            clearOutlineCache(); setOutlineCompute(oc);
            const Outline* g = nullptr;
            outlineReady(fo, true);
            for (int i = 0; i < 5000 && !g; i++) { g = outlineReady(fo, true); if (!g) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
            check(std::string(sc.name) + " " + view + ": the GPU outline arrives", g != nullptr);
            if (!g) continue;
            std::vector<OutSeg2> gpuSlice;
            if (slice) {
                const int job = oc->beginPlane(outlineDensityOf(fo), 200, float(g->half), false, float(off0));
                std::vector<float> v; const bool ok = job > 0 && waitPlane(*oc, job, v);
                check(std::string(sc.name) + " Slice: the GPU plane arrives", ok);
                if (ok) gpuSlice = outlineSliceFromValues(*g, v);
            }
            for (const bool light : {false, true}) {
                const Picture a = outlinePicture(R, L, cpuO, slice ? &cpuSlice : nullptr, light), b = outlinePicture(R, L, *g, slice ? &gpuSlice : nullptr, light);
                const Diff d = compare(a, b);
                std::printf("outline %-8s %-8s %s: largest difference %d of 255, %ld of %ld pixels differ (%.4f %%)\n", sc.name, view, light ? "light" : "dark", d.maxLevel, d.differing, d.total, 100.0 * double(d.differing) / double(d.total));
                check(std::string("outline picture ") + sc.name + " " + view + (light ? " light" : " dark") + ": the CPU and GPU outlines draw the same picture (under 0.05 % of the pixels differ: lines move only where a cell is within rounding of the level)", double(d.differing) < 5e-4 * double(d.total));
                save(dir, std::string("outline ") + sc.name + " " + view + (light ? " light" : " dark"), a, b);
                if (!light && !slice && std::string(sc.name) == "2p z") g_cpuOutline2p = a;
            }
            clearOutlineCache(); setOutlineCompute(nullptr);
        }
}

static void gpuOutlineGrids(render::Renderer2D& R) {
    render::IOutlineCompute* oc = R.outlineCompute();
    check("Vulkan: the renderer made an outline compute object", oc != nullptr && oc->ok());
    if (!oc) return;
    const int orbs[] = {orbIndex("4f|z3"), orbIndex("2p|z"), orbIndex("3d|z2"), complexState(orbIndex("4f"), 3), orbIndex("3s"), orbIndex("1s"), orbIndex("2p|x"),
                        orbIndex("5s"), orbIndex("6s"), orbIndex("6p|z")};   // (0.99.4: 5s, 6s, 6p need the 5th and 6th Laguerre coefficients)
    for (const int orb : orbs) {
        const std::string tag = "outline " + stateText(orb) + ": ";
        const Orbital& o = orbitals()[stateOrbital(orb)];
        const double half = 1.15 * kExt[o.n], h = 2 * half / kOutlineGrid, dV = h * h * h, norm = orbitalNorm(orb), scale = dV / norm;
        const std::vector<float> cpuGrid = outlineGridCpu(orb);
        const float cpuLevel = outlineLevelCpu(cpuGrid, dV, norm);
        const int job = oc->beginGrid(outlineDensityOf(orb), kOutlineGrid, float(half), float(scale), float(kOutlineProb));
        check(tag + "the grid job starts", job > 0);
        std::vector<float> g; float lv = 0;
        const bool done = job > 0 && waitGrid(*oc, job, g, lv);
        check(tag + "the grid job finishes", done && g.size() == cpuGrid.size());
        if (!done || g.size() != cpuGrid.size()) continue;
        const ValDiff d = compareValues(g, cpuGrid);
        // the level, on the GPU's own grid: the cells at or above it hold 0.9 (to the float sum), the next higher cell value holds less
        double above = 0; float next = 3.4e38f;
        for (float v : g) { if (v >= lv) above += double(v) * scale; if (v > lv && v < next) next = v; }
        double aboveNext = 0; for (float v : g) if (v >= next) aboveNext += double(v) * scale;
        const double ratio = double(lv) / double(cpuLevel);
        std::printf("%-12s grid: worst relative difference %.2e (cells over the bound: %ld), level GPU/CPU %.8f, enclosed probability at the GPU level %.7f, at the next cell value %.7f\n", stateText(orb).c_str(), d.rel, d.over, ratio, above, aboveNext);
        check(tag + "the GPU density grid equals the CPU's within float rounding (2e-4 relative where the cell is above 0.1 % of the maximum, 2e-6 of the maximum elsewhere: near a node the polynomial cancels)", d.over == 0);
        check(tag + "the GPU's 90 % level encloses 0.9 on its own grid (>= 0.9 - 1e-6) and the next higher cell value encloses less (< 0.9 + 1e-6)", above >= 0.9 - 1e-6 && aboveNext < 0.9 + 1e-6);
        check(tag + "the GPU's 90 % level agrees with the CPU's to 1e-4 relative", std::fabs(ratio - 1) < 1e-4);
    }
}

static void gpuOutlinePipeline(render::Renderer2D& R) {
    render::IOutlineCompute* oc = R.outlineCompute();
    if (!oc) return;
    setOutlineCompute(oc);
    for (const int orb : {orbIndex("4f|z3"), orbIndex("2p|z"), orbIndex("3d|z2"), complexState(orbIndex("4f"), 3)}) {
        const std::string tag = "outline pipeline " + stateText(orb) + ": ";
        clearOutlineCache();
        const Outline cpu = outlineOf(orb);
        clearOutlineCache();
        const Outline* first = outlineReady(orb, true);
        check(tag + "the first request returns nothing (the GPU job runs, nothing waits)", first == nullptr);
        const Outline* got = nullptr;
        for (int i = 0; i < 5000 && !got; i++) { got = outlineReady(orb, true); if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        check(tag + "the outline arrives", got != nullptr);
        if (!got) continue;
        const double dc = std::fabs(got->c / cpu.c - 1);
        std::printf("%-12s outline: level GPU/CPU %.8f, mass %.5f (CPU %.5f), reach %.4f (CPU %.4f), side %zu (CPU %zu), wire %zu (CPU %zu)\n", stateText(orb).c_str(), got->c / cpu.c, got->mass, cpu.mass, got->rmax, cpu.rmax, got->side.size(), cpu.side.size(), got->wire.size(), cpu.wire.size());
        check(tag + "level within 1e-4 of the CPU's, the same grid geometry, the enclosed probability 0.9 to the width of the cells at the level (0.01, as the CPU's own)", dc < 1e-4 && got->half == cpu.half && got->norm == cpu.norm && std::fabs(got->mass - 0.9) < 0.01 && std::fabs(got->mass - cpu.mass) < 5e-3);
        check(tag + "the reach and the line counts agree with the CPU's (the lines differ only where a cell is within rounding of the level)", std::fabs(got->rmax - cpu.rmax) <= 2 * cpu.half / kOutlineGrid &&
              std::abs(long(got->side.size()) - long(cpu.side.size())) <= 4 + long(cpu.side.size()) / 50 && std::abs(long(got->wire.size()) - long(cpu.wire.size())) <= 8 + long(cpu.wire.size()) / 50);
    }
    clearOutlineCache();
    setOutlineCompute(nullptr);
}

static void gpuOutlineSlice(render::Renderer2D& R) {
    render::IOutlineCompute* oc = R.outlineCompute();
    if (!oc) return;
    for (const int orb : {orbIndex("4f|z3"), orbIndex("2p|z"), orbIndex("3d|z2"), complexState(orbIndex("4f"), 3), orbIndex("5s"), orbIndex("6s"), orbIndex("6p|z")}) {   // (0.99.4: 5s, 6s, 6p)
        clearOutlineCache();
        const Outline& O = outlineOf(orb);
        const Orbital& o = orbitals()[stateOrbital(orb)];
        const std::string tag = "Slice " + stateText(orb) + ": ";
        ValDiff total; long segDiff = 0, planes = 0; bool allOk = true;
        for (const bool hz : {false, true})
            for (const double off : {-1.4, 0.0, 0.37, 1.9}) {
                const std::vector<float> cpu = outlinePlaneCpu(orb, O.half, hz, off, 200);
                const int job = oc->beginPlane(outlineDensityOf(orb), 200, float(O.half), hz, float(off));
                std::vector<float> gv;
                const bool ok = job > 0 && waitPlane(*oc, job, gv) && gv.size() == cpu.size();
                allOk = allOk && ok;
                if (!ok) continue;
                const ValDiff d = compareValues(gv, cpu);
                total.rel = std::max(total.rel, d.rel); total.small = std::max(total.small, d.small); total.over += d.over;
                const std::vector<OutSeg2> a = outlineSlice(orb, hz, off), b = outlineSliceFromValues(O, gv);
                segDiff = std::max<long>(segDiff, std::abs(long(a.size()) - long(b.size()))); planes++;
            }
        (void)o;
        std::printf("%-12s Slice: %ld planes, worst relative difference %.2e, cells over the tolerance %ld, largest difference in the number of contour segments %ld\n", stateText(orb).c_str(), planes, total.rel, total.over, segDiff);
        check(tag + "all eight plane jobs ran", allOk && planes == 8);
        check(tag + "the GPU plane equals the CPU's within float rounding (2e-4 relative above 0.1 % of the maximum, 2e-6 of the maximum elsewhere)", total.over == 0);
        check(tag + "the contour from the GPU's plane has the CPU's number of segments, to 2 (a cell within rounding of the level)", segDiff <= 2);
    }
    // the Slice contour object as the app drives it: one update a frame, the cut moving, the real GPU; each time it has caught up it equals the CPU's contour for that cut (within the 2 segments of a cell at rounding)
    {
        const int orb = orbIndex("4f|z3");
        clearOutlineCache(); setOutlineCompute(nullptr);
        const Outline O = outlineOf(orb);
        clearOutlineCache(); setOutlineCompute(oc);
        SliceContour sc;
        long worst = 0; bool caughtUp = true; int framesBehind = 0, maxBehind = 0;
        for (const double off : {0.0, 0.37, -0.8, 1.9}) {
            framesBehind = 0;
            for (int f = 0; f < 5000; f++) {
                sc.update(O, orb, false, off, true);
                if (sc.shows(orb, false) && !sc.jobInFlight() && std::abs(long(sc.segments().size()) - long(outlineSlice(orb, false, off).size())) <= 2) break;
                framesBehind++; std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (f == 4999) caughtUp = false;
            }
            maxBehind = std::max(maxBehind, framesBehind);
            worst = std::max<long>(worst, std::abs(long(sc.segments().size()) - long(outlineSlice(orb, false, off).size())));
        }
        std::printf("SliceContour on the GPU, four cuts: largest difference in segments %ld, updates needed to catch up at most %d (each one a frame of the app, with the app's frame time in between)\n", worst, maxBehind);
        check("Slice contour on the GPU: it catches up with every cut and equals the CPU's contour (to 2 segments)", caughtUp && worst <= 2);
        setOutlineCompute(nullptr); clearOutlineCache();
    }
    clearOutlineCache();
}

static void gpuJumpScenes(render::Renderer2D& R, const std::string& dir) {
    render::IGroupCompute* gc = R.compute();
    if (!gc) return;
    for (const int which : {8, 9}) {
        for (const char* phase : {"Sign", "Wheel"}) {
            AtomLab L;
            testPresetSetup(L, atomPresetOld(which), 1040, 713);
            L.p.phase = phase;
            const std::string name = std::string("scene ") + (which == 8 ? "11 jump held" : "12 jumps") + ", phase " + phase;
            for (int f = 0; f < 700 && !(L.s.trans && L.jumpDrawn()); f++) { testPresetFrame(L, atomPresetOld(which), f, f - 200); L.tick(1.0 / 240); L.step(1.0 / 240); }
            check(name + ": a jump is in flight and built", L.s.trans && L.jumpDrawn());
            if (!(L.s.trans && L.jumpDrawn())) continue;
            GroupDiff total;
            for (const double t : {0.0, 0.3, 0.6, 0.9, 1.15}) {              // the jump's clock: the start, and four times along it (it lasts 1.2 s)
                L.s.trans->t = t;
                addDiff(total, compareJump(L, *gc, name + " at jump time " + std::to_string(t).substr(0, 4)));
            }
            std::printf("%-34s %ld dot-frames: %ld shown/hidden differences, %ld colour differences (worst %.3g of its tolerance)\n", name.c_str(), total.dots, total.shownDiff, total.binDiff, total.worstRatio);
            check(name + ": every dot's GPU decision equals the CPU one, except dots within float rounding of a threshold", total.bad == 0);
            check(name + ": differing dots are rare (under 0.05 % of the dot-frames)", double(total.shownDiff + total.binDiff) < 5e-4 * double(total.dots));
            if (which == 8) {                                                // a picture of the jump in flight (the middle of it), CPU groups against GPU groups
                L.s.trans->t = 0.6;
                std::vector<unsigned char> cpu(static_cast<std::size_t>(2 * L.jumpDots())), gpu(cpu.size());
                L.jumpGroups(cpu.data()); L.jumpGroupsGpu(*gc, gpu.data());
                report(dir, std::string("jump in flight, phase ") + phase, groupPicture(R, L, cpu, true), groupPicture(R, L, gpu, true), 40);
            }
        }
    }
}

namespace rk {
using namespace orbit;
#include "rock_reference.h"
}
#include "vk_rocks.inc"   // 0.13 stage 4 part A: the Orbit Lab's rocks on the GPU
#include "vk_tails.inc"   // 0.78.0: the comets' dust grains on the GPU
#include "vk_chart.inc"   // 0.13 stage 4 part B: the chart of nuclides from the retained mesh
#include "vk_cards.inc"   // 0.61.0: the card programs on Vulkan (lavapipe) against the processor

// A renderer on Vulkan without the card programs (a start whose card
// programs could not be made, or PL_NO_COMPUTE): every card path is the processor's, the pictures the same as the card renderer's processor-path pictures
static void fallback33(const std::string& dir) {
    render::Renderer2D R33;
    std::string why;
    R33.useVulkan(g_d2);
    check("no card programs: the renderer starts on Vulkan and has its maps (" + why + ")", g_d2 && R33.loadMapsVulkan(why));
    check("no card programs: there is no compute object, so the CPU path is used", R33.compute() == nullptr);
    AtomLab L;
    testPresetSetup(L, "u238_super_overlap", 1040, 713);
    L.s.beatT = 0;
    const long cnt = std::min<long>(L.s.k, L.cloudCap());
    std::vector<unsigned char> viaFill(static_cast<std::size_t>(cnt)), cpu(static_cast<std::size_t>(cnt));
    const GroupsBy used = fillGroups(L, R33.compute(), cnt, viaFill.data());
    const double theta = L.beatTheta();
    for (long i = 0; i < cnt; i++) cpu[std::size_t(i)] = (unsigned char)L.superGroup(i, theta);
    check("no card programs: fillGroups used the CPU path", used == GroupsBy::Cpu);
    check("no card programs: its groups are exactly the CPU reference's", viaFill == cpu);
    const Picture p33 = groupPicture(R33, L, viaFill, false);
    if (g_cpuSuper14.px.empty()) check("scene 14 picture from the card renderer was kept", false);
    else report(dir, "no card programs: scene 14 beat 0 against the card renderer's CPU-groups picture", g_cpuSuper14, p33, 0);
    gpuRocksFallback33(R33, dir);
    chartFallback33(R33, dir);
    // the switch: with the card programs and gpuCompute off the CPU is used too (tested with a stand-in object that must not be called)
    struct Never : render::IGroupCompute { bool ok() const override { return true; } bool superGroups(const float*, long, std::uint64_t, long, long, const render::SuperGroupParams&, unsigned char*) override { called = true; return false; }
                                           bool jumpGroups(const float*, const float*, long, std::uint64_t, const render::JumpGroupParams&, unsigned char*) override { called = true; return false; } bool called = false; } never;
    L.gpuCompute = false;
    check("GPU superposition switch Off: the CPU path is used and the compute object is not called", fillGroups(L, &never, cnt, viaFill.data()) == GroupsBy::Cpu && !never.called && viaFill == cpu);
    L.gpuCompute = true;
    check("a compute object that fails (returns false) falls back to the CPU result", fillGroups(L, &never, cnt, viaFill.data()) == GroupsBy::Cpu && never.called && viaFill == cpu);
    // 0.13 stage 3: the outline without the card programs: no compute object, the CPU path at once (a picture with an outline on the first frame), the same outline and the same picture
    check("no card programs: there is no outline compute object either", R33.outlineCompute() == nullptr);
    setOutlineCompute(R33.outlineCompute());
    {
        AtomLab Lo;
        outlineLab(Lo, "2p", "pAx", "z", "Cloud 3D");
        const int fo = Lo.outlineStateId();
        clearOutlineCache();
        const Outline* o = outlineReady(fo, true);
        check("no card programs: outlineReady returns the CPU outline at once (never blank)", o != nullptr);
        // 0.85.3: a copy. o points into the outline cache, which clearOutlineCache empties: o was read after it was freed. That failed the check on
        // the owner's Radeon and then crashed the program (native/docs/hardware/pc_0.85.2.md C2, PART fallback33).
        const bool have = o != nullptr;
        const Outline got = have ? *o : Outline{};
        clearOutlineCache();
        const Outline ref = outlineOf(fo);
        check("no card programs: it is the CPU's outline", have && got.c == ref.c && got.mass == ref.mass && got.rmax == ref.rmax && got.wire.size() == ref.wire.size());
        if (have && !g_cpuOutline2p.px.empty()) report(dir, "no card programs: outline 2p z Cloud 3D against the card renderer's CPU-outline picture", g_cpuOutline2p, outlinePicture(R33, Lo, got, nullptr, false), 0);
        clearOutlineCache();
    }
    setOutlineCompute(nullptr);
    R33.useVulkan(nullptr);
}

// 0.86.0: the Orbit Lab's stars on the camera's exposure (orbit/star_light.h skyStarDot, as orbit_view.cpp drawSky draws them with Lighting: True sunlight):
// the catalogue through the 3D camera's pinhole (F = 900 points, 960 x 600, two directions), the exposure set for Neptune (30.07 au), each shown star a disc of its
// radius and opacity in its colour bucket's colour over black, drawn by the real renderer on Vulkan. The CPU reference: each pixel's centre through the shader's
// own edge (kFragmentShader mode 1: 1 - smoothstep(1 - w, 1 + w, d), d = distance / radius, w = |dd/dx| + |dd/dy|), blended over black as the stars are laid in
// order, then 8 bits. Counted: pixels over 8 levels in any channel (at most 1 % of the pixels any dot touches, the rule of DECISIONS.md "Tests and precision"),
// and every drawn star's middle pixel lit on the GPU wherever the reference lights it.
static void starDots(render::Renderer2D& R, const std::string& dir) {
    const orbit::Sky& S = orbit::skyData();
    const int W = 960, H = 600;
    const double F = 900, ppx = W / 2.0, ppy = H / 2.0, white = orbit::sunlitWhite(30.07);
    for (int view = 0; view < 2; view++) {
        const double yaw = view ? 2.1 : 0.4, pitch = view ? -0.5 : 0.3, ca = std::cos(yaw), sa = std::sin(yaw), cb = std::cos(pitch), sb = std::sin(pitch);
        orbit::SkyLens L; L.pinhole = true; L.ppx = ppx; L.ppy = ppy; L.F = F;
        struct Dot { double x, y, r, a; float c[3]; };
        std::vector<Dot> dots;
        for (const auto& st : S.stars) {
            double X, Y;
            if (st.mag > 30 || !orbit::skyScreenLens(st.dir, W, H, ca, sa, cb, sb, L, X, Y) || X < 4 || X > W - 4 || Y < 4 || Y > H - 4) continue;
            const orbit::SkyDot d = orbit::skyStarDot(st.mag, 1, white, orbit::pinholePointSr(F, ppx, ppy, X, Y));
            if (!d.drawn) continue;
            const auto& c = S.linearColours[st.bucket];
            dots.push_back({X, Y, d.radius, d.alpha, {c[0], c[1], c[2]}});
        }
        const Picture gpu = draw1(R, W, H, Color{0, 0, 0, 1}, [&] {
            R.beginLinearLight();
            for (const Dot& d : dots) R.disc(d.x, d.y, d.r, Color{d.c[0], d.c[1], d.c[2], float(d.a)});
            R.endLinearLight();
        });
        Picture cpu{W, H, std::vector<unsigned char>(std::size_t(W) * H * 4, 0)};
        std::vector<double> acc(std::size_t(W) * H * 3, 0.0);
        std::vector<char> touched(std::size_t(W) * H, 0);
        const auto enc = [](double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; };
        for (const Dot& d : dots) {
            const double half = d.r + 1.5;
            for (int j = std::max(0, int(d.y - half)); j <= std::min(H - 1, int(d.y + half)); j++)
                for (int i = std::max(0, int(d.x - half)); i <= std::min(W - 1, int(d.x + half)); i++) {
                    const double px = i + 0.5 - d.x, py = j + 0.5 - d.y, dist = std::hypot(px, py), dd = dist / d.r;
                    const double w = dist > 0 ? std::max((std::fabs(px) + std::fabs(py)) / (dist * d.r), 1e-4) : 1e-4;
                    const double t = std::clamp((dd - (1 - w)) / (2 * w), 0.0, 1.0), edge = 1 - t * t * (3 - 2 * t);
                    const double a = d.a * edge;
                    if (a <= 0) continue;
                    const std::size_t q = std::size_t(j) * W + std::size_t(i);
                    touched[q] = 1;
                    double e[3] = {d.c[0] * a, d.c[1] * a, d.c[2] * a};
                    const double mx = std::max({e[0], e[1], e[2]});
                    if (mx > 1.0) {
                        const double y = 0.2126 * e[0] + 0.7152 * e[1] + 0.0722 * e[2];
                        if (y >= 1.0) e[0] = e[1] = e[2] = 1.0;
                        else { const double s = (1.0 - y) / (mx - y); for (int k = 0; k < 3; k++) e[k] = y + s * (e[k] - y); }
                    }
                    for (int k = 0; k < 3; k++) acc[q * 3 + std::size_t(k)] = std::min(1.0, acc[q * 3 + std::size_t(k)] + e[k]);
                }
        }
        long over = 0, n = 0;
        int worst = 0;
        for (std::size_t q = 0; q < touched.size(); q++) {
            for (std::size_t k = 0; k < 3; k++) cpu.px[q * 4 + k] = static_cast<unsigned char>(std::lround(255 * enc(acc[q * 3 + k])));
            cpu.px[q * 4 + 3] = 255;
            if (!touched[q]) continue;
            n++;
            int m = 0;
            for (std::size_t k = 0; k < 3; k++) m = std::max(m, std::abs(int(cpu.px[q * 4 + k]) - int(gpu.px[q * 4 + k])));
            worst = std::max(worst, m);
            if (m > 8) over++;
        }
        int lit = 0;
        for (const Dot& d : dots) {
            const std::size_t q = std::size_t(int(d.y)) * W + std::size_t(int(d.x));
            const bool refLit = cpu.px[q * 4] + cpu.px[q * 4 + 1] + cpu.px[q * 4 + 2] > 0, gpuLit = gpu.px[q * 4] + gpu.px[q * 4 + 1] + gpu.px[q * 4 + 2] > 0;
            if (gpuLit == refLit) lit++;
        }
        std::printf("stars on Neptune's exposure, view %d: %zu dots, %ld pixels touched, %ld over 8 levels (largest %d), %d of the dots' middles as the reference\n", view, dots.size(), n, over, worst, lit);
        check("stars on the exposure (view " + std::to_string(view) + "): the GPU dots against the CPU reference, at most 1 % of the touched pixels over 8 levels, every middle lit alike",
              dots.size() >= 50 && n > 0 && over * 100 <= n && lit == int(dots.size()));   // (the floor of 50 dots set after the first run: 198 and 93)
        save(dir, "stars_exposure_" + std::to_string(view), cpu, gpu);
    }
}

// 0.85.2: each part's name printed (and flushed) before it runs, so a crash on a driver names the part it died in (stdout is unbuffered too)
static void part(const char* name) { std::printf("PART %s\n", name); std::fflush(stdout); }
// 0.90.0 (development): PL_VK_PART=<name>[,<name>] runs only those parts (a part of vulkanTwins by its name there: PL_VK_PART=vulkanTwins:surface)
static bool want(const char* name) {
    const char* e = std::getenv("PL_VK_PART");
    if (!e || !*e) return true;
    const std::string list = std::string(",") + e + ",";
    return list.find(std::string(",") + name + ",") != std::string::npos || list.find(std::string(",") + name + ":") != std::string::npos;
}

// 0.92.0: the porkchop grid on the card (kPorkchopCS) against the processor's double-precision solver (orbit/lambert.h): the same cells, each C3 and v_inf within the bound
static void gpuPorkchop(render::Renderer2D& R) {
    // 0.106.3 (fails on 0.106.2): the shader keeps a cell only where its steps met the time of flight to 1e-3 T, as lambert.cpp keeps one only at 1e-10 T.
    // No cell of the check grids misses it on llvmpipe (REPORT 0.106.3), so the rule itself is checked in the program's text; the grids below check the cells.
    check("porkchop 0.106.3: the shader rejects a cell whose time of flight is not met (|T(x) - T| <= 1e-3 T)",
          std::string(render::kPorkchopCS).find("if (!(abs(tofT(lam, x) - T) <= 1.0e-3 * T)) return;") != std::string::npos);
    render::PorkchopCard& C = R.porkchopCard();
    std::string why;
    check("porkchop: the program is made (" + why + ")", C.build(nullptr, why));
    struct Case { int dep, arr; double dep0, depStep, arr0, arrStep; int n; };
    const Case cases[] = {{2, 3, 2461200.5, 4, 2461300.5, 5, 96}, {2, 1, 2461300.5, 2, 2461380.5, 2, 80}, {2, 4, 2461000.5, 10, 2461400.5, 12, 64}, {3, 2, 2461400.5, 6, 2461550.5, 6, 64}};
    for (const Case& k : cases) {
        orbit::lambert::PorkchopSetup s;
        s.dep = k.dep; s.arr = k.arr; s.depJD0 = k.dep0; s.depStep = k.depStep; s.arrJD0 = k.arr0; s.arrStep = k.arrStep; s.nDep = s.nArr = k.n;
        const orbit::lambert::PorkchopInput in = orbit::lambert::porkchopInput(s);
        const orbit::lambert::PorkchopGrid ref = orbit::lambert::porkchopCpu(in);
        const int id = C.begin(orbit::lambert::gpuJobOf(in));
        check("porkchop: a batch starts", id > 0);
        std::vector<float> res;
        render::JobState st = render::JobState::Pending;
        for (int t = 0; t < 4000 && st == render::JobState::Pending; t++) { st = C.poll(id, res); if (st == render::JobState::Pending) std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        check("porkchop: the batch finishes", st == render::JobState::Done);
        if (st != render::JobState::Done) continue;
        const orbit::lambert::PorkchopGrid g = orbit::lambert::gridOfCard(in, res);
        const orbit::lambert::GridCompare cmp = orbit::lambert::compareGrids(in, ref, g);
        std::printf("porkchop %s->%s %d x %d: %ld cells, %ld solved by both, %ld flips, worst C3 miss %.3e of its bound (%.3e km2/s2 at %.2f), worst v_inf miss %.3e km/s (%.3e of its bound), worst conditioning T/|dT| %.3g, %ld over the bound\n",
                    orbit::kPlanets[k.dep].name, orbit::kPlanets[k.arr].name, k.n, k.n, cmp.cells, cmp.both, cmp.flips, cmp.worstC3OfBound, cmp.worstC3, cmp.worstC3At, cmp.worstVinf, cmp.worstVinfOfBound, cmp.worstKappa, cmp.over);
        check("porkchop: every cell both solved is within the derived single-precision bound", cmp.over == 0);
        check("porkchop: cells solved by one side only are under 0.1 % of the grid and have no small C3", cmp.flips * 1000 <= cmp.cells && cmp.flipLow == 0);
        // the plot: the pixels (one a cell) of the card's grid against the processor's, 8-bit colours over the same value range; at most 1 % of the pixels differ by more than 8 levels
        const long pix = orbit::lambert::plotPixelsOver(ref, g, 8);
        std::printf("porkchop plot: %ld of %ld pixels differ by more than 8 levels\n", pix, cmp.cells);
        check("porkchop: the plot has at most 1 % of its pixels over 8 levels", pix * 100 <= cmp.cells);
    }
}

// 0.105.0: Collider Lab Discovery Mode on the card (kColliderCS) against the double-precision CPU reference (collider/discovery.h):
// all 4 resonance energy scans (shifted-energy BW < 1e-4 rel err even on J/psi and Upsilon(1S)), plus ideal & measured bursts.
static void gpuCollider(render::Renderer2D& R) {
    render::ColliderCard& C = R.colliderCard();
    std::string why;
    check("collider: the program is made (" + why + ")", C.build(nullptr, why));
    const auto runJob = [&](const render::ColliderJob& j, render::ColliderOut& out) {
        const int id = C.begin(j);
        if (id <= 0) return false;
        render::JobState st = render::JobState::Pending;
        for (int t = 0; t < 30000 && st == render::JobState::Pending; t++) {   // (0.118.0: 60 s: the first batch also waits for the software driver to compile the larger program)
            st = C.poll(id, out);
            if (st == render::JobState::Pending) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return st == render::JobState::Done;
    };
    // 1. Energy scans across all 4 PDG 2025 resonances, Born and (0.106.0) with initial-state radiation. 0.129.0: and the W pair threshold (ScanWindow::WW)
    //    0.118.0, WRITTEN BEFORE the code: the same 4 with the beams' energy spread (discovery.h spreadConvolve; job mode 3), and J/psi with spread and ISR
    const int nW = static_cast<int>(collider::ScanWindow::Count);
    for (int k = 0; k < 3 * nW + 1; k++) {
        const int wi = k < 3 * nW ? k % nW : static_cast<int>(collider::ScanWindow::Jpsi);
        const bool isr = (k >= nW && k < 2 * nW) || k == 3 * nW;
        const bool spread = k >= 2 * nW;
        collider::ScanInput in;
        in.isr = isr;
        // the spreads: of the order of the real machines' (a lab choice, not a measured value): VEPP-2000 at the phi, BEPC at J/psi, CESR at the Upsilon, LEP at the Z
        if (spread) in.beamSpread = wi == 0 ? 0.0004 : (wi == 1 ? 0.0009 : (wi == 2 ? 0.004 : 0.04));
        in.window = static_cast<collider::ScanWindow>(wi);
        in.process = collider::Process::Natural;
        in.nPoints = 41;
        in.targetPeakCounts = 1000;
        in.seed = 101 + static_cast<std::uint64_t>(wi);
        const collider::ScanResult ref = collider::runScanCpu(in);
        double lumi = 1.0;
        render::ColliderOut o;
        const bool ok = runJob(collider::gpuScanJobOf(in, lumi), o);
        check(std::string("collider scan ") + collider::scanWindowName(in.window) + ": batch finishes", ok);
        if (!ok) continue;
        const collider::ScanResult g = collider::scanOfCard(in, lumi, o);
        double worstRel = 0.0;
        double expSum = 0.0;
        for (std::size_t i = 0; i < g.points.size() && i < ref.points.size(); i++) {
            const double rV = ref.points[i].sigmaTheoryNb, gV = g.points[i].sigmaTheoryNb;
            const double err = rV > 0.0 ? std::fabs(gV - rV) / rV : std::fabs(gV);
            worstRel = std::max(worstRel, err);
            expSum += rV * lumi;
        }
        const std::string what = std::string("collider scan ") + collider::scanWindowName(in.window) + (isr ? " with ISR" : "") + (spread ? " with beam spread" : "");
        std::printf("%s: worst rel err %.3e, GPU total=%u (expected %.1f)\n", what.c_str(), worstRel, g.totalCounts, expSum);
        check(what + ": GPU theory matches CPU double (< 1e-4)", worstRel < 1e-4);
        check(what + ": GPU Poisson total within 5 sigma of theory",
              std::fabs(static_cast<double>(g.totalCounts) - expSum) <= 5.0 * std::sqrt(std::max(1.0, expSum)));
    }
    // 2. Ideal Z0 -> mu+mu- burst: 100% in the bin containing sqrt(s)
    {
        collider::BurstInput in;
        in.process = collider::Process::MuMu;
        in.sqrtS = collider::mass(collider::kZ);
        in.count = 2000;
        in.resolution = collider::Resolution::Ideal;
        in.nBins = 61;   // 0.106.1: odd, so sqrt(s) is a bin's centre (with 60 it is the edge between bins 29 and 30, which the card's single-precision pair mass may fall either side of)
        in.seed = 202;
        render::ColliderOut o;
        const bool ok = runJob(collider::gpuBurstJobOf(in), o);
        check("collider ideal burst: batch finishes", ok);
        if (ok) {
            const collider::BurstResult g = collider::burstOfCard(in, o);
            std::uint32_t sumBins = g.underflow + g.overflow;
            for (std::uint32_t c : g.bins) sumBins += c;
            const int expectBin = static_cast<int>((in.sqrtS - g.massMin) / (g.massMax - g.massMin) * g.nBins);
            // 0.106.1 (REPORT, References changed on purpose): a muon now decays in flight as on the CPU (beta gamma c tau = 284 km at 45.6 GeV, so about
            // 2e-5 of the muons decay inside the 5.5 m detector); such an event's pair is the electron and the other muon, below sqrt(s). Every other event is at sqrt(s).
            // 0.106.0 asked for all 2,000 in the sqrt(s) bin because the card never decayed a muon.
            long atS = 0, below = 0, other = 0;
            for (std::size_t i = 0; i < o.f32.size() && i < 2000; i++) {
                const double m = o.f32[i];
                if (std::fabs(m - in.sqrtS) < 1e-5 * in.sqrtS) atS++;
                else if (m < in.sqrtS) below++;
                else other++;
            }
            std::printf("collider ideal burst: %ld at sqrt(s) (bin %d holds %u), %ld below (a muon decayed in flight), %ld other\n", atS, expectBin, expectBin >= 0 && expectBin < g.nBins ? g.bins[std::size_t(expectBin)] : 0u, below, other);
            check("collider ideal burst: total == N, every event at sqrt(s) within 1e-5 and in its bin, but for at most 3 with a muon decayed in flight",
                  g.total == 2000u && sumBins == 2000u && expectBin >= 0 && expectBin < g.nBins && other == 0 && below <= 3 && atS + below == 2000 &&
                  g.bins[static_cast<std::size_t>(expectBin)] == static_cast<std::uint32_t>(atS));
        }
    }
    // 3. Measured resolution burst: std dev matches configured Gaussian sigma
    {
        collider::BurstInput in;
        in.process = collider::Process::MuMu;
        in.sqrtS = collider::mass(collider::kZ);
        in.count = 4000;
        in.resolution = collider::Resolution::Measured;
        in.resParams.trackA = 0.0;
        in.resParams.trackB = 0.02;
        in.nBins = 60;
        in.seed = 303;
        render::ColliderOut o;
        const bool ok = runJob(collider::gpuBurstJobOf(in), o);
        check("collider measured burst: batch finishes", ok);
        if (ok) {
            const collider::BurstResult g = collider::burstOfCard(in, o);
            const double wantSigma = in.sqrtS * 0.02 / std::sqrt(2.0);
            std::printf("collider measured burst: GPU mean=%.4f std=%.4f (expected std=%.4f)\n", g.meanMass, g.stdMass, wantSigma);
            check("collider measured burst: total == N and Gaussian std dev matches CPU reference",
                  g.total == 4000u && std::fabs(g.stdMass - wantSigma) <= 0.06 * wantSigma);
        }
    }
    // 4. 0.106.1, WRITTEN BEFORE the code (fails on 0.106.0): tau pairs and phi -> kaons on the card against the CPU reference event by event in law
    //    (collider/ee_sim.cpp generate, discovery.cpp pairMassEvent: the exact decays of pdg.cpp, flat Dalitz plots, the massive V-A matrix element, the
    //    flight against the barrel and end caps). Statistics: the means and the standard deviations within 5 standard errors (the CPU sample's own moments),
    //    and the two histograms by the two-sample chi^2 (Press et al., Numerical Recipes, 14.3.2) under dof + 5 sqrt(2 dof).
    //    0.106.0 made up the tau's visible energy and decayed every K0S to pi+ pi- and no K+-.
    //    0.118.0, WRITTEN BEFORE the code: the natural mix at the Z0 (hadrons, invisible neutrinos, Bhabha), q qbar jets (ee_sim.cpp fragment), Bhabha, and
    //    the measured resolution at half the field (discovery.cpp smearParticle: the tracker's terms scale as B_ref / B); also the 13 channels' counts.
    struct BC { collider::Process pr; double sqrtS; collider::Resolution res; const char* what; double B = 2.0; };
    for (const BC& bc : {BC{collider::Process::TauTau, collider::mass(collider::kZ), collider::Resolution::Ideal, "tau pairs at the Z0"},
                         BC{collider::Process::TauTau, 10.0, collider::Resolution::Ideal, "tau pairs at 10 GeV"},
                         BC{collider::Process::TauTau, 10.0, collider::Resolution::Measured, "tau pairs at 10 GeV, measured resolution"},
                         BC{collider::Process::PhiKaons, collider::mass(collider::kPhi), collider::Resolution::Ideal, "phi(1020) -> kaons"},
                         BC{collider::Process::PhiKaons, collider::mass(collider::kPhi), collider::Resolution::Measured, "phi(1020) -> kaons, measured resolution"},
                         BC{collider::Process::Natural, collider::mass(collider::kZ), collider::Resolution::Ideal, "natural mix at the Z0"},
                         BC{collider::Process::Hadrons, 10.0, collider::Resolution::Ideal, "q qbar jets at 10 GeV"},
                         BC{collider::Process::Hadrons, collider::mass(collider::kZ), collider::Resolution::Measured, "q qbar jets at the Z0, measured, B = 1 T", 1.0},
                         BC{collider::Process::Bhabha, 10.0, collider::Resolution::Measured, "Bhabha at 10 GeV, measured"},
                         BC{collider::Process::Bhabha, 189.0, collider::Resolution::Measured, "Bhabha at 189 GeV, measured (0.129.0: the Z in the s and t channels)"},
                         BC{collider::Process::Hadrons, 189.0, collider::Resolution::Ideal, "q qbar jets at 189 GeV (0.129.0: the running alpha_s)"},
                         BC{collider::Process::MuMu, collider::mass(collider::kZ), collider::Resolution::Measured, "mu pairs at the Z0, measured, B = 1 T", 1.0}}) {
        collider::BurstInput in;
        in.B = bc.B;
        in.process = bc.pr;
        in.sqrtS = bc.sqrtS;
        in.count = 40000;
        in.resolution = bc.res;
        in.nBins = 61;   // (odd: sqrt(s) at a bin's centre, see 2.)
        in.seed = 4040;
        const collider::BurstResult ref = collider::runBurstCpu(in);
        double m1 = 0;
        long n = 0;
        for (int i = 0; i < in.count; i++) {            // (runBurstCpu's own loop, keeping the masses for the higher moments)
            const std::uint64_t evSeed = in.seed + static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ull + 1ull;
            const collider::Event ev = collider::generate(in.process, in.sqrtS, evSeed);
            if (!ev.ok) continue;
            collider::Rng smearRng(evSeed ^ 0xD1B54A32D192ED03ull);
            const double m = collider::pairMassEvent(ev, in.resolution, in.resParams, smearRng, in.B);
            m1 += m; n++;
        }
        const double mean = n ? m1 / double(n) : 0;
        double c2 = 0, c4 = 0;
        for (int i = 0; i < in.count; i++) {
            const std::uint64_t evSeed = in.seed + static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ull + 1ull;
            const collider::Event ev = collider::generate(in.process, in.sqrtS, evSeed);
            if (!ev.ok) continue;
            collider::Rng smearRng(evSeed ^ 0xD1B54A32D192ED03ull);
            const double d = collider::pairMassEvent(ev, in.resolution, in.resParams, smearRng, in.B) - mean;
            c2 += d * d; c4 += d * d * d * d;
        }
        const double var = n ? c2 / double(n) : 0, mu4 = n ? c4 / double(n) : 0, sd = std::sqrt(var);
        const double seMean = std::sqrt(2 * var / double(std::max(1L, n))), seSd = sd > 0 ? std::sqrt(2 * std::max(0.0, mu4 - var * var) / double(std::max(1L, n))) / (2 * sd) : 0;
        render::ColliderOut o;
        const bool ok = runJob(collider::gpuBurstJobOf(in), o);
        check(std::string("collider ") + bc.what + ": batch finishes", ok);
        if (!ok) continue;
        const collider::BurstResult g = collider::burstOfCard(in, o);
        std::vector<double> a, b;
        for (int k = 0; k < g.nBins; k++) { a.push_back(double(ref.bins[std::size_t(k)])); b.push_back(double(g.bins[std::size_t(k)])); }
        a.push_back(double(ref.underflow)); b.push_back(double(g.underflow)); a.push_back(double(ref.overflow)); b.push_back(double(g.overflow));
        double sa = 0, sb = 0, chi2 = 0;
        int dof = -1;
        for (std::size_t k = 0; k < a.size(); k++) { sa += a[k]; sb += b[k]; }
        for (std::size_t k = 0; k < a.size(); k++) {
            if (a[k] + b[k] <= 0) continue;
            const double d = std::sqrt(sb / sa) * a[k] - std::sqrt(sa / sb) * b[k];
            chi2 += d * d / (a[k] + b[k]); dof++;
        }
        std::printf("collider %s: CPU mean %.5f std %.5f (n %ld, se %.2e %.2e), GPU mean %.5f std %.5f (n %u); chi2 %.1f for %d dof\n", bc.what, mean, sd, n, seMean, seSd, g.meanMass, g.stdMass, g.total, chi2, dof);
        check(std::string("collider ") + bc.what + ": every event made on both (" + std::to_string(g.total) + " / " + std::to_string(ref.total) + ")", g.total == ref.total && long(ref.total) == n);
        check(std::string("collider ") + bc.what + ": the GPU's mean pair mass = the CPU's within 5 standard errors", std::fabs(g.meanMass - mean) <= 5 * seMean);
        check(std::string("collider ") + bc.what + ": the GPU's std = the CPU's within 5 standard errors", std::fabs(g.stdMass - sd) <= 5 * seSd);
        check(std::string("collider ") + bc.what + ": the two histograms agree (chi^2 " + std::to_string(chi2) + " for " + std::to_string(dof) + " dof)", dof > 0 && chi2 <= dof + 5 * std::sqrt(2.0 * dof));
        {   // 0.118.0: the channels' counts, the same two-sample chi^2
            double ca = 0, cb = 0, cchi = 0;
            int cdof = -1;
            for (int c = 0; c < static_cast<int>(collider::Channel::Count); c++) { ca += double(ref.channelCounts[c]); cb += double(g.channelCounts[c]); }
            for (int c = 0; c < static_cast<int>(collider::Channel::Count) && ca > 0 && cb > 0; c++) {
                const double x = double(ref.channelCounts[c]), y = double(g.channelCounts[c]);
                if (x + y <= 0) continue;
                const double d = std::sqrt(cb / ca) * x - std::sqrt(ca / cb) * y;
                cchi += d * d / (x + y); cdof++;
            }
            std::printf("collider %s: channels chi2 %.1f for %d dof\n", bc.what, cchi, cdof);
            check(std::string("collider ") + bc.what + ": the channels' counts agree (chi^2 " + std::to_string(cchi) + " for " + std::to_string(cdof) + " dof)",
                  ca == cb && (cdof <= 0 || cchi <= cdof + 5 * std::sqrt(2.0 * cdof)));
        }
        // 0.107.1, WRITTEN BEFORE the code (fails on 0.107.0, where 98 % of the phi -> kaons events fell below 0.85 sqrt(s) and the test had 1 dof):
        // the kaons' decay spectrum lies inside the histogram, so the chi^2 compares at least 10 bins.
        if (bc.pr == collider::Process::PhiKaons)
            check(std::string("collider ") + bc.what + ": the chi^2 has at least 10 dof (" + std::to_string(dof) + ")", dof >= 10);
    }
    // 5. 0.106.1, WRITTEN BEFORE the code: the polar angle of mu+ mu- and tau+ tau- from dsigma/dcos (ee_sim.cpp bornMassive: the photon and the Z with the
    //    forward-backward asymmetry, and the threshold term (1 - beta^2) sin^2 theta). The card's angle (job mode 2: cos theta of the first fermion per event)
    //    against the CPU's generate(): <cos theta> and <cos^2 theta> within 5 standard errors. 0.106.0 drew 1 + cos^2 theta for all of them.
    struct AC { collider::Process pr; double sqrtS; const char* what; };
    for (const AC& ac : {AC{collider::Process::MuMu, collider::mass(collider::kZ), "mu pairs at the Z0"}, AC{collider::Process::TauTau, collider::mass(collider::kZ), "tau pairs at the Z0"},
                         AC{collider::Process::TauTau, 4.0, "tau pairs at 4 GeV"}, AC{collider::Process::MuMu, 60.0, "mu pairs at 60 GeV"},
                         AC{collider::Process::Bhabha, 10.0, "Bhabha at 10 GeV"}, AC{collider::Process::MuMu, collider::mass(collider::kJpsi) - 0.002, "mu pairs 2 MeV below J/psi"}}) {   // 0.118.0
        collider::BurstInput in;
        in.process = ac.pr; in.sqrtS = ac.sqrtS; in.count = 400000; in.seed = 5151;
        double s1 = 0, s2 = 0, s4 = 0;
        const int nC = 400000;
        for (int i = 0; i < nC; i++) {
            const collider::Event ev = collider::generate(ac.pr, ac.sqrtS, 77 + static_cast<std::uint64_t>(i));
            const double c = ev.parts[0].p.pz / ev.parts[0].p.p();
            s1 += c; s2 += c * c; s4 += c * c * c * c;
        }
        const double c1 = s1 / nC, cc = s2 / nC, se1 = std::sqrt((cc - c1 * c1) / nC), se2 = std::sqrt((s4 / nC - cc * cc) / nC);
        render::ColliderJob j = collider::gpuBurstJobOf(in);
        j.mode = 2;
        render::ColliderOut o;
        const bool ok = runJob(j, o);
        check(std::string("collider angle, ") + ac.what + ": batch finishes", ok);
        if (!ok) continue;
        double g1 = 0, g2 = 0;
        long ng = 0;
        for (std::size_t i = 0; i < o.f32.size(); i++) { const double c = o.f32[i]; if (!(c >= -1.0 && c <= 1.0)) continue; g1 += c; g2 += c * c; ng++; }
        g1 /= double(std::max(1L, ng)); g2 /= double(std::max(1L, ng));
        std::printf("collider angle, %s: CPU <cos> %.5f <cos^2> %.5f (se %.1e %.1e), GPU <cos> %.5f <cos^2> %.5f (n %ld)\n", ac.what, c1, cc, se1, se2, g1, g2, ng);
        check(std::string("collider angle, ") + ac.what + ": every event's angle made", ng == in.count);
        check(std::string("collider angle, ") + ac.what + ": <cos theta> (the forward-backward asymmetry) on the GPU = the CPU's within 5 standard errors", std::fabs(g1 - c1) <= 5 * std::sqrt(2.0) * se1);
        check(std::string("collider angle, ") + ac.what + ": <cos^2 theta> on the GPU = the CPU's within 5 standard errors", std::fabs(g2 - cc) <= 5 * std::sqrt(2.0) * se2);
    }
}

// 0.102.0 (Bugs #16, #17, #18, #19), WRITTEN BEFORE the code: linear-light star photometry, 4x MSAA linear resolve,
// sRGB Gaia sky map blending, and volumetric cloud linear accumulation + sRGB OETF. Fails on 0.101.5.
static void testVisual102(render::Renderer2D& R) {
    const auto enc = [](double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; };
    const auto dec = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    // Bug #17: 4x MSAA resolve of a 50%-covered white edge on black yields linear 0.5 (sRGB ~188), not UNORM 0.5 (128)
    {
        render::VkDraw2D d4;
        std::string why;
        if (d4.init(g_vk.c, VK_FORMAT_R8G8B8A8_UNORM, 4, why) && d4.samples() == 4) {
            render::Renderer2D R4;
            R4.useVulkan(&d4);
            render::VkDraw2D* saved = g_d2;
            g_d2 = &d4;
            const Picture p = draw1(R4, 32, 32, Color{0, 0, 0, 1}, [&] { R4.rect(0, 0, 16.5, 32, Color{1, 1, 1, 1}); });
            g_d2 = saved;
            R4.useVulkan(nullptr);
            vkDeviceWaitIdle(g_vk.dev);
            d4.destroy();
            const int v = p.px[(16 * 32 + 16) * 4];
            const int want = static_cast<int>(std::lround(255.0 * enc(0.5)));
            std::printf("MSAA 4x linear resolve 0.102: 50%% white edge pixel = %d (want %d, UNORM bug = 128)\n", v, want);
            check("Bug #17 (MSAA 4x linear resolve): 50% white edge yields sRGB ~188 (linear 0.5)", std::abs(v - want) <= 8);
        }
    }
    // Bug #16: faint star drawn in linear light (L = 0.05) yields sRGB ~64, not raw UNORM ~13
    {
        const Picture p = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] {
            R.beginLinearLight();
            R.disc(16.5, 16.5, 4.0, Color{1.0f, 1.0f, 1.0f, 0.05f});
            R.endLinearLight();
        });
        const int v = p.px[(16 * 32 + 16) * 4];
        const int want = static_cast<int>(std::lround(255.0 * enc(0.05)));
        std::printf("Star linear light 0.102: L=0.05 pixel = %d (want %d)\n", v, want);
        check("Bug #16 (linear star): L = 0.05 dot yields sRGB ~64", std::abs(v - want) <= 4);
    }
    // Bug #19: volumetric cloud float layer accumulates in linear light and applies sRGB OETF on composite
    {
        Blob b1{};
        b1.x = 16.5f; b1.y = 16.5f; b1.r = 6.0f; b1.kind = 4; b1.c0 = Color{1, 1, 1, 0.05f};
        const Picture p1 = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] {
            R.beginCloudLayer();
            R.blobs(&b1, 1, true);
            R.endCloudLayer(true);
        });
        Blob b2[2] = {b1, b1};
        const Picture p2 = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] {
            R.beginCloudLayer();
            R.blobs(b2, 2, true);
            R.endCloudLayer(true);
        });
        const int v1 = p1.px[(16 * 32 + 16) * 4], v2 = p2.px[(16 * 32 + 16) * 4];
        const int want1 = static_cast<int>(std::lround(255.0 * enc(0.05)));
        const int want2 = static_cast<int>(std::lround(255.0 * enc(0.10)));
        const double ratio = dec(v1 / 255.0) > 0 ? dec(v2 / 255.0) / dec(v1 / 255.0) : 0.0;
        std::printf("Cloud linear 0.102: 1 dot=%d (want %d), 2 dots=%d (want %d), linear ratio=%.3f\n", v1, want1, v2, want2, ratio);
        check("Bug #19 (cloud linear): 0.05 dot yields sRGB ~64, 2 dots ~89, linear luminance ratio ~2.0",
              std::abs(v1 - want1) <= 4 && std::abs(v2 - want2) <= 4 && std::fabs(ratio - 2.0) < 0.15);
    }
    // Bug #18: Gaia sky map uploaded as sRGB and blended in linear light (alpha 0.5 -> linear 0.5 * c_lin, not 0.5 * c_srgb)
    {
        const float M[9] = {0, 0, -1, 1, 0, 0, 0, 1, 0};   // centre pixel looks at galactic (l=0, b=0), brightest Milky Way
        const Picture pFull = draw1(R, 64, 64, Color{0, 0, 0, 1}, [&] { R.skyMap(64, 64, 30.0, M, 1.0); });
        const Picture pHalf = draw1(R, 64, 64, Color{0, 0, 0, 1}, [&] { R.skyMap(64, 64, 30.0, M, 0.5); });
        double sumFull = 0, sumHalf = 0;
        for (int y = 24; y < 40; y++)
            for (int x = 24; x < 40; x++) {
                const std::size_t q = (std::size_t(y) * 64 + std::size_t(x)) * 4;
                for (int c = 0; c < 3; c++) { sumFull += dec(pFull.px[q + c] / 255.0); sumHalf += dec(pHalf.px[q + c] / 255.0); }
            }
        const double ratio = sumFull > 0 ? sumHalf / sumFull : 0.0;
        std::printf("Sky map sRGB 0.102: linear luminance ratio (alpha=0.5 / alpha=1.0) = %.4f (want 0.50, UNORM bug ~0.22)\n", ratio);
        check("Bug #18 (sRGB sky map): alpha=0.5 linear luminance is 0.50 of alpha=1.0 (within 0.03)", std::fabs(ratio - 0.5) < 0.03);
    }
}

// 0.129.0, WRITTEN BEFORE the code: the glow's shoulder (shaders.h kCloudCompositeFS uTone 1, Renderer2D::endCloudLayer(additive, true)) against its C++ twin
// (render/shading.h glowShoulder): a known light in the float layer, from 1e-4 to 4, white and coloured. The pixel is the twin's value within 2 of 255;
// the coloured dot keeps its channel ratios (hue); the curve rises with the light and never reaches 255 (no clip); without the shoulder, as before.
static void vkShoulder0129(render::Renderer2D& R) {
    const auto enc = [](double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; };
    const auto dec = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    const double levels[] = {1e-4, 1e-3, 1e-2, 0.05, 0.2, 0.5, 1.0, 2.0, 4.0};
    const float tint[3] = {1.0f, 0.55f, 0.2f};
    int worst = 0, prevG = -1;
    bool rising = true, noClip = true, hue = true;
    for (const double L : levels) {
        const int n = int(std::ceil(L));                                   // (a blob's light is at most 1: stacked for more)
        std::vector<render::Renderer2D::Blob> b(static_cast<std::size_t>(n));
        for (auto& o : b) { o = {}; o.x = 16.5f; o.y = 16.5f; o.r = 6.0f; o.kind = 4; o.c0 = Color{tint[0], tint[1], tint[2], float(L / n)}; }
        const Picture p = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] { R.beginCloudLayer(); R.blobs(b.data(), n, true); R.endCloudLayer(true, true); });
        const std::size_t q = (16 * 32 + 16) * 4;
        double rgb[3] = {L * dec(tint[0]), L * dec(tint[1]), L * dec(tint[2])};   // (a blob's colour is sRGB-encoded: the layer holds its linear light)
        render::glowShoulder(rgb);
        for (int c = 0; c < 3; c++) worst = std::max(worst, std::abs(int(p.px[q + std::size_t(c)]) - int(std::lround(255.0 * enc(rgb[c])))));
        const int g = p.px[q];
        rising = rising && g > prevG;
        prevG = g;
        noClip = noClip && g < 255;
        // the ratios kept: the decoded green and blue over red as the tint's (where red is well above the 8-bit steps)
        if (p.px[q] > 60) hue = hue && std::fabs(dec(p.px[q + 1] / 255.0) / dec(p.px[q] / 255.0) - dec(tint[1])) < 0.03 && std::fabs(dec(p.px[q + 2] / 255.0) / dec(p.px[q] / 255.0) - dec(tint[2])) < 0.03;
        std::printf("glow shoulder 0.129: light %.0e -> pixel %d %d %d (twin %ld %ld %ld)\n", L, p.px[q], p.px[q + 1], p.px[q + 2], std::lround(255 * enc(rgb[0])), std::lround(255 * enc(rgb[1])), std::lround(255 * enc(rgb[2])));
    }
    check("glow shoulder 0.129: the GPU's pixel = the C++ twin's within 2 of 255 at 9 levels (worst " + std::to_string(worst) + ")", worst <= 2);
    check("glow shoulder 0.129: rises with the light and never clips (1e-4 to 4)", rising && noClip);
    check("glow shoulder 0.129: the colour's ratios kept (hue)", hue);
    // 1e-4 of the peak, as He 1s6p's outer shell beside the core: 0 of 255 without the shoulder, seen with it
    render::Renderer2D::Blob f{};
    f.x = 16.5f; f.y = 16.5f; f.r = 6.0f; f.kind = 4; f.c0 = Color{1, 1, 1, 1e-4f};
    const Picture off = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] { R.beginCloudLayer(); R.blobs(&f, 1, true); R.endCloudLayer(true); });
    const Picture on = draw1(R, 32, 32, Color{0, 0, 0, 1}, [&] { R.beginCloudLayer(); R.blobs(&f, 1, true); R.endCloudLayer(true, true); });
    const std::size_t q = (16 * 32 + 16) * 4;
    check("glow shoulder 0.129: light 1e-4 is 0 of 255 without the shoulder (" + std::to_string(off.px[q]) + ") and at least 40 with it (" + std::to_string(on.px[q]) + ")",
          off.px[q] == 0 && on.px[q] >= 40);
}

// 0.102.1, WRITTEN BEFORE the code: fuzzTable() trapezoidal quadrature (halved u=0 endpoint) matches x K_1(x) to < 1e-5.
// On 0.102.0, unhalved u=0 left-endpoint Riemann gives error ~0.01 x exp(-x) (~3e-3).
static void testFuzzTable01021() {
    auto K1ref = [](double x) {
        const double h = 0.002;
        double sum = 0.5 * std::exp(-x);
        for (int k = 1; k < 6000; k++) { const double u = k * h; sum += std::exp(-x * std::cosh(u)) * std::cosh(u); }
        return sum * h;
    };
    // 0.117.0 (REPORT, References changed on purpose): the table has 65 samples and its edge value v_end = x K1(x) at x = 1.9 sqrt(12) is taken off, the rest
    // scaled back to 1 at the centre: want = (x K1(x) - v_end) / (1 - v_end), at every interior sample
    const int n = render::Renderer2D::kFuzzN - 1;
    const double xe = 1.9 * std::sqrt(12.0), vEnd = xe * K1ref(xe);
    double worst = 0;
    for (int i = 1; i < n; i++) {
        const double x = double(i) / n * 1.9 * std::sqrt(12.0);
        const double want = (std::min(1.0, x * K1ref(x)) - vEnd) / (1 - vEnd);
        const double got = render::Renderer2D::fuzzAt(float(i) / float(n));
        worst = std::max(worst, std::fabs(got - want));
    }
    std::printf("fuzzTable 0.102.1: worst |fuzzAt - x K_1(x)| = %.3e (limit 1e-5)\n", worst);
    check("0.102.1 fuzzTable: O(h^2) trapezoidal matches x K_1(x) within 1e-5", worst < 1e-5);
}

// 0.103.0: the first fill's early time check (blackhole/spin_card.h CardFill::setSlowLimit), against a stand-in for the card that runs at a set time per ray.
// The stand-in replays the owner's RX 9060 XT: the 22 pieces of its first fill of the fine table (147,456 rays, 1,995 ms in all), each piece's fence
// wait as its log gave it (pc_tests 0.102.2, native/docs/hardware/pc_0.102.2.md), times a scale. Until 0.102.2 the whole fill ran (pieces of 58 to
// 133 ms that the frames' acquire waited for) before the light paths went off. Fails on 0.102.2 (no early check: every ray is dispatched).
namespace {
struct TimedKerr : render::IKerrCompute {
    double scale = 1, busyUntil = 0, queuedAt = 0;
    long dispatched = 0;
    int piece = 0;
    static constexpr double kPieceMs[22] = {29.4, 16.4, 59.8, 76.7, 81.9, 59.1, 122.0, 127.8, 83.8, 61.1, 79.1, 116.7, 100.2, 88.5, 83.8, 129.8, 132.7, 92.7, 58.0, 85.4, 124.5, 75.1};
    std::vector<double> nodeData;
    static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void queue(double ms) { queuedAt = now(); busyUntil = queuedAt + ms; }
    int nEdge = 0, nRows = 0;
    void passA(const std::vector<double>&, const std::vector<double>& chi) override { nEdge = static_cast<int>(chi.size()); queue(1); }
    void passB(const std::vector<double>&, const std::vector<double>& rowChi, int nS) override { nRows = static_cast<int>(rowChi.size()); nodes_ = 2 * nRows * nS; dispatched += nodes_; queue(1995 * scale); }
    bool passBRows(const std::vector<double>&, const std::vector<double>& rowChi, int nS) override { nRows = static_cast<int>(rowChi.size()); nodes_ = 2 * nRows * nS; queue(1); return true; }
    double last = -1;
    void passBPiece(int, int n) override { dispatched += n; last = kPieceMs[std::min(piece++, 21)] * scale; queue(last); }
    double pieceGpuMs() override { return gpuTimes && now() >= busyUntil ? last : -1; }
    bool gpuTimes = true;
    void passBCopy() override { queue(1); }
    bool done(bool wait) override { if (wait) while (now() < busyUntil) std::this_thread::sleep_for(std::chrono::milliseconds(1)); return now() >= busyUntil; }
    double queuedMs() const override { return now() - queuedAt; }
    void queueRays(const std::vector<double>&, const std::vector<double>&) override {}
    void readRays(std::vector<double>& out) override { out.clear(); }
    void queueEdges(const std::vector<double>&, const std::vector<double>&) override {}
    void readEdges(std::vector<double>& out) override { out.clear(); }
    void queueMath(const std::vector<double>&, const std::vector<double>&) override {}
    void readMath(std::vector<double>& out) override { out.clear(); }
    void readA(std::vector<double>& edge, std::vector<double>& probe) override {   // a round shadow, its probes' far directions round the axis
        edge.assign(static_cast<std::size_t>(nEdge), 0.3);
        probe.assign(static_cast<std::size_t>(10 * nEdge), 0.0);
        for (int i = 0; i < nEdge; i++) {
            const double c = 2 * 3.14159265358979323846 * i / nEdge;
            probe[static_cast<std::size_t>(10 * i)] = std::cos(c); probe[static_cast<std::size_t>(10 * i + 1)] = std::sin(c); probe[static_cast<std::size_t>(10 * i + 2)] = 0.2;
            probe[static_cast<std::size_t>(10 * i + 8)] = 1;
        }
    }
    const double* mapB(std::vector<double>& rowEdge) override { rowEdge.assign(static_cast<std::size_t>(2 * nRows), 0.3); nodeData.assign(static_cast<std::size_t>(10) * nodes_, 0.0); return nodeData.data(); }
    void release() override { nodeData.clear(); }
    bool mapped() const override { return !nodeData.empty(); }
    void rays(const std::vector<double>&, const std::vector<double>&, std::vector<double>& out) override { out.clear(); }
    void edges(const std::vector<double>&, const std::vector<double>&, std::vector<double>& out) override { out.clear(); }
    void math(const std::vector<double>&, const std::vector<double>&, std::vector<double>& out) override { out.clear(); }
};
struct FillRun { bool finished = false; double projected = 0, ms = 0; long dispatched = 0; int nodes = 0; };
// one first fill of the fine table (the app's grid), the frame's thread pumping it every framePeriodMs, at most 6 s
FillRun runFill(double scale, double framePeriodMs, bool gpuTimes = true) {
    TimedKerr K;
    K.scale = scale;
    K.gpuTimes = gpuTimes;
    blackhole::CardFill F(K);
    F.setSlowLimit(blackhole::kCardFirstFillSlowMs);
    blackhole::Settings s;
    s.spin = 0.9; s.dist = 20; s.bend = true;
    const double t0 = TimedKerr::now();
    F.start(s, 2560, 1369, 1280, 684, blackhole::kSpinChiFine, blackhole::kSpinSFine, blackhole::kSpinEdge);
    FillRun r;
    while (TimedKerr::now() - t0 < 6000) {
        std::shared_ptr<blackhole::CardTableData> d = F.pump();
        if (d) { r.finished = true; d->used->store(true); break; }
        if (F.idle()) break;
        std::this_thread::sleep_for(std::chrono::microseconds(static_cast<long long>(framePeriodMs * 1000)));
    }
    r.ms = TimedKerr::now() - t0;
    r.projected = F.projectedSlowMs();
    r.dispatched = K.dispatched;
    r.nodes = K.nodes();
    return r;
}
}  // namespace

// 0.103.1: the first fill on the real card, as the app runs it (CardFill with the early time check), its pieces on the light paths' own queue. While a
// piece is on the card, a frame's batch (the graphics queue's VkCards, as Renderer2D's) is submitted and timed to its fence. On the owner's RX 9060 XT
// the pieces shared the frames' queue until 0.103.0, and the frames' acquire waited 51 to 55 ms for each (REPORT 0.103.1). The bound: two frames at
// the owner's 255 Hz (7.8 ms). Checked where the card has a compute-only queue family (with timestamps); PL_VK_ONE_QUEUE (the 0.103.0 path) fails it.
// 0.127.0: the sky pass's cache (render/vk_blackhole.cpp skyPicture, blackhole_view.cpp skyCacheCompare): the top spin, the thickest disc nearly edge on,
// the moving gas; the yaw and the gas's clock moved on. The cache's pictures against a fresh sky pass at the same yaw and clock: the Vulkan picture limit
// (at most 1 % of the pixels over 8 levels of 255), aimed at none. The exposure kept bit for bit, made again for a brighter disc. The cache freed when
// the lab is not drawn. PL_VK_CARDFAIL=skycache (the fresh pictures) turns it off cleanly. No validation error in the part.
static void vkSkyCache0127(render::Renderer2D& R) {
    blackhole::testShot() = [](render::Renderer2D& Rr, int w, int h, std::vector<unsigned char>& px) {
        const Picture p = readOut(Rr, w, h);
        px.assign(p.px.size(), 0);
        for (int j = 0; j < h; j++) std::memcpy(&px[static_cast<std::size_t>(j) * w * 4], &p.px[static_cast<std::size_t>(h - 1 - j) * w * 4], static_cast<std::size_t>(w) * 4);
        return true;
    };
    const int e0 = vkt::g_errors;
    const blackhole::SkyCacheCheck c = blackhole::skyCacheCompare(R);
    blackhole::testShot() = nullptr;
    std::printf("0.127.0 sky cache: made %d, gas %d, crossings on the disc: 3rd %ld px, 4th %ld px; paths new %d, wait %d, fill %d, read %d, fresh %d, brighter %d; "
                "fill pipeline %d, %.2f MB, %ld fills, %ld exposures kept\n", c.made ? 1 : 0, c.gas ? 1 : 0, c.third, c.fourth, c.pathNew, c.pathWait, c.pathFill,
                c.pathRead, c.pathFresh, c.pathBright, c.pipe, c.mb, c.pops, c.skips);
    std::printf("0.127.0 sky cache against the sky pass (%ld px): filled %ld over 8 levels, %ld differ, worst %d; read %ld over, %ld differ, worst %d; "
                "brighter %ld over, %ld differ, worst %d\n", c.px, c.overFill, c.anyFill, c.maxFill, c.overRead, c.anyRead, c.maxRead, c.overBright, c.anyBright, c.maxBright);
    std::printf("0.127.0 sky cache: exposure kept = fresh %d (fresh runs %ld), made again for a brighter disc %d, freed off the lab %d; validation errors in the part %d\n",
                c.expSame ? 1 : 0, c.expFreshRuns, c.expRerun ? 1 : 0, c.released ? 1 : 0, vkt::g_errors - e0);
    check("0.127.0: the sky cache's view has the moving gas and crossings 3 and 4 on the disc", c.made && c.gas && c.third > 0 && c.fourth > 0);
    std::printf("0.128.0 sky cache: %d settle frames before the fill, their worst path %d (settle at %d pictures)\n", c.settleFrames, c.pathSettle, render::Renderer2D::kSkyCacheSettleFrames);
    check("0.127.0: a new view: the sky pass; the same ray: the sky pass while the fill's pipeline is made, then filled, then read alone",
          c.pathNew == 0 && c.pathWait == 0 && c.pipe == 2 && c.pathFill == 1 && c.pathRead == 2 && c.pops == 1 && c.mb > 8.19 && c.mb < 8.20);
    check("0.128.0: the cache is not made before the ray has stayed for kSkyCacheSettleFrames pictures (the sky pass on those), and is filled at that picture",
          c.pathSettle == 0 && c.settleFrames == render::Renderer2D::kSkyCacheSettleFrames - 3 && c.pathFill == 1);
    check("0.127.0: PL_VK_CARDFAIL=skycache: the sky pass (no cache)", c.pathFresh == 0);
    check("0.127.0: the filled cache's picture = the sky pass's at the same yaw and gas clock (at most 1 % over 8 levels; aim none)", c.overFill >= 0 && c.overFill * 100 <= c.px);
    check("0.127.0: the cache read alone = the sky pass's at the same yaw and gas clock (at most 1 % over 8 levels; aim none)", c.overRead >= 0 && c.overRead * 100 <= c.px);
    check("0.127.0: a brighter disc: the cache read = the sky pass's (at most 1 % over 8 levels)", c.pathBright == 2 && c.overBright >= 0 && c.overBright * 100 <= c.px);
    check("0.127.0: the exposure kept on yaw and gas frames = the one made afresh, bit for bit; made again for a brighter disc", c.skips >= 3 && c.expSame && c.expFreshRuns >= 1 && c.expRerun);
    check("0.127.0: the cache freed when the lab is not drawn; the next picture the sky pass", c.released);
    check("0.127.0: no Vulkan validation error in the sky cache's part", vkt::g_errors == e0);
}

static void cardFillQueue() {
    if (!g_vk.f64) { std::printf("card fill queue: skipped (no double precision in shaders)\n"); return; }
    bool family = false;
    {   std::uint32_t nq = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys, &nq, nullptr);
        std::vector<VkQueueFamilyProperties> qf(nq);
        vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys, &nq, qf.data());
        for (std::uint32_t i = 0; i < nq; i++)
            if (i != g_vk.fam && (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && !(qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && qf[i].timestampValidBits > 0) family = true; }
    render::VkCards frame;
    std::string why;
    if (!frame.init(g_vk.c, nullptr, g_vk.f64, why)) { check("card fill queue: the frames' batches start (" + why + ")", false); return; }
    render::IKerrCompute* K = render::makeVkKerrCompute(frame, VK_NULL_HANDLE, nullptr, nullptr, why);
    if (!K) { check("card fill queue: the light paths start (" + why + ")", false); frame.destroy(); return; }
    while (K->building()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::string w;
    if (render::vkKerrState(K, w) != 2) { check("card fill queue: the light paths' pipeline is made (" + w + ")", false); delete K; frame.destroy(); return; }
    std::printf("card fill queue: a compute-only family %s; the fill on %s\n", family ? "exists" : "does not exist", K->ownQueue() ? "its own queue" : "the frames' queue");
    blackhole::CardFill F(*K);
    F.setSlowLimit(blackhole::kCardFirstFillSlowMs);
    blackhole::Settings s;
    s.spin = 0.9; s.dist = 20; s.bend = true;
    F.start(s, 2560, 1369, 1280, 684, blackhole::kSpinChiFine, blackhole::kSpinSFine, blackhole::kSpinEdge);
    const auto now = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    double worst = 0, sum = 0, worstGap = 0;          // 0.111.0: worstGap: in the slowest batch, the longest time this thread did not run between two looks at its fence
    int probes = 0;
    const double t0 = now();
    while (now() - t0 < 30000) {
        std::shared_ptr<blackhole::CardTableData> d = F.pump();
        if (d) { d->used->store(true); d.reset(); F.pump(); break; }
        if (F.idle()) break;
        if (K->done(false)) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }
        frame.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, render::VkCards::kToCompute);   // (a frame's batch: opened, one barrier, submitted)
        const std::uint64_t t = frame.flush(false);
        const double a = now();
        double gap = 0, last = a;
        while (t && !frame.done(t) && now() - a < 5000) { std::this_thread::yield(); const double n = now(); gap = std::max(gap, n - last); last = n; }   // (not a sleep: one on Windows lasts a 15.6 ms timer tick)
        const double ms = now() - a;
        gap = std::max(gap, now() - last);
        if (ms > worst) worstGap = gap;
        worst = std::max(worst, ms); sum += ms; probes++;                     // (each submitted while a piece was on the card)
    }
    std::printf("card fill queue: %d frame batches while a piece ran: worst %.2f ms, mean %.2f ms; fill %s after %.0f ms\n", probes, worst, probes ? sum / probes : 0.0,
                F.projectedSlowMs() > 0 ? "dropped by the early check" : "finished", now() - t0);
    std::printf("card fill queue: in the slowest batch this thread did not run for %.2f ms at a stretch\n", worstGap);
    if (family) check("0.103.1 card fill on its own queue: a frame's batch submitted while a piece runs finishes within two frames at 255 Hz (7.8 ms; worst " +
                      std::to_string(worst) + " ms over " + std::to_string(probes) + ")", probes > 0 && worst <= 7.8);
    else std::printf("card fill queue: the check skipped (this card has no compute-only queue family: the fill shares the frames' queue)\n");
    delete K;
    frame.collect();
    frame.destroy();
}

static void cardFillEarly() {
    // the owner's card at 255 Hz: dropped within its first pieces (at most 4 % of the rays, a sixth of the whole fill's 2 s)
    const FillRun slow = runFill(1.0, 1000.0 / 255);
    std::printf("card fill as the RX 9060 XT, 255 Hz: %s after %.0f ms, %ld of %d rays dispatched, bound %.0f ms\n", slow.finished ? "finished" : "dropped", slow.ms, slow.dispatched, slow.nodes, slow.projected);
    check("0.103.0 card fill early check: the RX 9060 XT's 1,995 ms fill is dropped (its bound over kCardFirstFillSlowMs)", !slow.finished && slow.projected > blackhole::kCardFirstFillSlowMs);
    check("0.103.0 card fill early check: dropped after at most 4 % of the rays and within 350 ms", slow.nodes > 0 && slow.dispatched <= 0.04 * slow.nodes && slow.ms < 350);
    // a card whose whole fill takes about 300 ms of GPU time, pumped at 60 Hz (the coarsest timing; a sleep on Windows can take 16 to 31 ms): never
    // dropped by the early check. (Near the end the bound is the time so far: a fill that ends past the limit is switched off by the old rule anyway.)
    const FillRun ok60 = runFill(0.15, 1000.0 / 60);
    std::printf("card fill at 0.15 of the RX 9060 XT's times, 60 Hz: %s after %.0f ms, bound %.0f ms\n", ok60.finished ? "finished" : "dropped", ok60.ms, ok60.projected);
    check("0.103.0 card fill early check: a 300 ms fill pumped at 60 Hz finishes (the bound stays under the real time)", ok60.finished && ok60.projected == 0);
    const FillRun ok255 = runFill(0.3, 1000.0 / 255);
    check("0.103.0 card fill early check: a 600 ms fill pumped at 255 Hz finishes", ok255.finished && ok255.projected == 0);
    check("0.103.1 card fill: a fill under the limit dispatches every ray (" + std::to_string(ok255.dispatched) + " of " + std::to_string(ok255.nodes) + ")",
          ok255.nodes > 0 && ok255.dispatched == ok255.nodes);
    // without GPU timestamps (the bound from the frames' pumps): never drops a fill under the limit
    const FillRun noTs = runFill(0.3, 1000.0 / 255, false);
    check("0.103.0 card fill early check, no GPU timestamps: a 600 ms fill pumped at 255 Hz finishes", noTs.finished && noTs.projected == 0);
}

// 0.120.0: the star discs (kFragmentShader mode 3, Renderer2D::sunDisc) of Alpha Centauri A, B and Proxima on Vulkan against the CPU law (orbit/alphacen_limb.h
// starLimb: Claret 2000 per channel): inside 0.97 of the radius, at most 1 % of the pixels more than 8 levels apart in a channel
static void starDiscs0120(render::Renderer2D& R) {
    const int W = 256, H = 256;
    const double cx = 128, cy = 128, rad = 100;
    const Color col{0.95f, 0.85f, 0.70f, 1.0f};
    const auto dec = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    const auto enc = [](double l) { l = std::clamp(l, 0.0, 1.0); return l <= 0.0031308 ? 12.92 * l : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055; };
    const char* names[3] = {"A", "B", "Proxima"};
    for (int s = 0; s < 3; s++) {
        const Picture gpu = draw1(R, W, H, Color{0, 0, 0, 1}, [&] { R.sunDisc(cx, cy, rad, col, s); });
        const double lin[3] = {dec(col.r), dec(col.g), dec(col.b)};
        int n = 0, over = 0, worst = 0;
        double redCentre = 0, redEdge = 0;
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                const double d = std::hypot(i + 0.5 - cx, j + 0.5 - cy) / rad;
                if (d > 0.97) continue;
                const double mu = std::sqrt(std::max(0.0, 1 - d * d));
                int far = 0;
                for (int c = 0; c < 3; c++) {
                    const int want = int(std::lround(255 * enc(lin[c] * orbit::acen::starLimb(s, c, mu))));
                    far = std::max(far, std::abs(int(gpu.px[(std::size_t(j) * W + i) * 4 + c]) - want));
                }
                n++; over += far > 8; worst = std::max(worst, far);
                const unsigned char* q = &gpu.px[(std::size_t(j) * W + i) * 4];
                if (d < 0.05) redCentre = double(q[0]) / std::max(1, int(q[2]));
                if (std::fabs(d - 0.95) < 0.004) redEdge = double(q[0]) / std::max(1, int(q[2]));
            }
        check(std::string("0.120.0 star disc ") + names[s] + ": Vulkan against Claret's law per channel, " + std::to_string(over) + " of " + std::to_string(n) +
              " pixels over 8 levels (worst " + std::to_string(worst) + "; limit 1 %)", n > 20000 && over <= n / 100);
        check(std::string("0.120.0 star disc ") + names[s] + ": on Vulkan the edge is redder than the middle (red / blue " + std::to_string(redEdge) + " at 0.95 R, " +
              std::to_string(redCentre) + " at the centre)", redEdge > redCentre && redCentre > 0);
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);                          // 0.85.2: unbuffered (the owner's Radeon crashed it with the last lines still in the buffer)
    const std::string dir = argc > 1 ? argv[1] : "";
    app::gpuGuardFrameThread();                                        // (the card programs' steps run on this thread, in turn)
    std::string why;
    const bool up = vkt::start(g_vk, why);
    check("Vulkan: a device (Mesa's lavapipe here) with a graphics and compute queue (" + why + ")", up);
    if (!up) { std::printf("%d Vulkan checks, %d failed\n", g_checks, g_failed); return 2; }
    render::VkDraw2D d2;
    render::VkCards cards;
    render::Renderer2D R;
    // the app's start (render/vk_backend.cpp initPicture, initCards), one sample
    check("Vulkan: the renderer's pipelines are made (" + why + ")", d2.init(g_vk.c, VK_FORMAT_R8G8B8A8_UNORM, 1, why));
    g_d2 = &d2;
    R.useVulkan(&d2);
    check("Vulkan: the renderer's maps are made (" + why + ")", R.loadMapsVulkan(why));
    check("Vulkan: the card programs' engine starts (" + why + ")", cards.init(g_vk.c, &d2, g_vk.f64, why));
    std::vector<std::string> cardsWhy;
    R.useVulkanCards(&cards, &cardsWhy);
    for (const std::string& w : cardsWhy) std::printf("card program not made: %s\n", w.c_str());
    std::printf("Vulkan renderer: %s, double precision in shaders: %s\n", d2.samplesText().c_str(), g_vk.f64 ? "yes" : "no");
    if (want("swatches")) { part("swatches"); swatches(R, dir); }
    if (want("scenes")) { part("scenes"); scenes(R, dir); }
    if (want("glowDots")) { part("glowDots"); glowDots(R, dir); }
    if (want("cloudBuffers")) { part("cloudBuffers"); cloudBuffers(R, dir); }
    if (want("gpuSuperScenes")) { part("gpuSuperScenes"); gpuSuperScenes(R, dir); }
    if (want("gpuJumpScenes")) { part("gpuJumpScenes"); gpuJumpScenes(R, dir); }
    if (want("gpuRabiScenes")) { part("gpuRabiScenes"); gpuRabiScenes(R, dir); }   // 0.114.0
    if (want("gpuEdgeCases")) { part("gpuEdgeCases"); gpuEdgeCases(R); }
    if (want("gpuOutlineGrids")) { part("gpuOutlineGrids"); gpuOutlineGrids(R); }
    if (want("gpuOutlinePipeline")) { part("gpuOutlinePipeline"); gpuOutlinePipeline(R); }
    if (want("gpuOutlineSlice")) { part("gpuOutlineSlice"); gpuOutlineSlice(R); }
    if (want("gpuOutlinePictures")) { part("gpuOutlinePictures"); gpuOutlinePictures(R, dir); }
    if (want("gpuRocks")) { part("gpuRocks"); gpuRocks(R, dir); }
    if (want("gpuRocksPictures")) { part("gpuRocksPictures"); gpuRocksPictures(R, dir); }
    if (want("gpuGrains")) { part("gpuGrains"); gpuGrains(R); }   // 0.78.0
    if (want("chartPictures")) { part("chartPictures"); chartPictures(R, dir); }
    if (want("chartShaderRules")) { part("chartShaderRules"); chartShaderRules(R); }
    if (want("starDots")) { part("starDots"); starDots(R, dir); }   // 0.86.0
    if (want("starDiscs0120")) { part("starDiscs0120"); starDiscs0120(R); }   // 0.120.0
    if (want("testVisual102")) { part("testVisual102"); testVisual102(R); }   // 0.102.0
    if (want("vkShoulder0129")) { part("vkShoulder0129"); vkShoulder0129(R); }   // 0.129.0
    if (want("testFuzzTable01021")) { part("testFuzzTable01021"); testFuzzTable01021(); }   // 0.102.1
    if (want("cardFillEarly")) { part("cardFillEarly"); cardFillEarly(); cardFillQueue(); }   // 0.103.0 (0.103.1: and on the card's queues)
    if (want("gpuPorkchop")) { part("gpuPorkchop"); gpuPorkchop(R); }   // 0.92.0
    if (want("gpuCollider")) { part("gpuCollider"); gpuCollider(R); }   // 0.105.0
    if (want("lensExposure")) {                                                                   // 0.110.0
        part("lensExposure");
        blackhole::testShot() = [](render::Renderer2D& Rr, int w, int h, std::vector<unsigned char>& px) {
            const Picture p = readOut(Rr, w, h);                                                         // (top row first; the shot's rows from the bottom)
            px.assign(p.px.size(), 0);
            for (int j = 0; j < h; j++) std::memcpy(&px[static_cast<std::size_t>(j) * w * 4], &p.px[static_cast<std::size_t>(h - 1 - j) * w * 4], static_cast<std::size_t>(w) * 4);
            return true;
        };
        vkLensExposure0110(R);
        blackhole::testShot() = nullptr;
    }
    if (want("vkSkyCache0127")) { part("vkSkyCache0127"); vkSkyCache0127(R); }   // 0.127.0
    if (want("fallback33")) { part("fallback33"); fallback33(dir); }
    vkDeviceWaitIdle(g_vk.dev);
    R.useVulkan(nullptr);                                              // (the card programs' objects deleted before the device)
    cards.collect();
    cards.destroy();
    d2.destroy();
    g_d2 = nullptr;
    vkt::stop(g_vk);
    if (want("vulkanTwins")) { part("vulkanTwins"); vulkanTwins(); }                                                     // the card programs made one by one on a device of their own, against the processor
    std::printf("Vulkan validation: %d errors in all\n", vkt::g_errors);
    check("Vulkan: zero validation errors in the whole run", vkt::g_errors == 0);
    std::printf("%d Vulkan checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
