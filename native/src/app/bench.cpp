#include "app/bench.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <numeric>

namespace app {

const char* benchPassName(int pass) {
    static const char* const n[kBenchPasses] = {"compute", "picture", "copy_ui", "total", "bh_sky", "bh_glare"};
    return pass >= 0 && pass < kBenchPasses ? n[pass] : "";
}

double benchPercentile(std::vector<double> v, double pct) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    // nearest rank: rank = ceil(pct / 100 * n), at least 1. The product is rounded first: 99.9 / 100 * 1000 is 999.0000000000001 in doubles, and its
    // ceiling would take rank 1000 instead of 999.
    const double x = std::max(0.0, std::min(100.0, pct)) / 100.0 * double(v.size());
    const double r = std::ceil(x - 1e-9 * std::max(1.0, x));
    const std::size_t k = std::size_t(std::max(1.0, r)) - 1;
    return v[std::min(k, v.size() - 1)];
}

BenchStats benchStats(const std::vector<double>& frameMs, double refreshHz) {
    BenchStats s;
    s.frames = int(frameMs.size());
    if (frameMs.empty()) return s;
    const double sum = std::accumulate(frameMs.begin(), frameMs.end(), 0.0);
    s.totalS = sum / 1000;
    s.avgMs = sum / double(frameMs.size());
    s.avgFps = s.avgMs > 0 ? 1000 / s.avgMs : 0;
    std::vector<double> sorted = frameMs;
    std::sort(sorted.begin(), sorted.end());
    s.p50Ms = benchPercentile(sorted, 50);
    s.p95Ms = benchPercentile(sorted, 95);
    s.p99Ms = benchPercentile(sorted, 99);
    s.p99_9Ms = benchPercentile(sorted, 99.9);
    s.worstMs = sorted.back();
    s.low1Fps = s.p99Ms > 0 ? 1000 / s.p99Ms : 0;
    s.low01Fps = s.p99_9Ms > 0 ? 1000 / s.p99_9Ms : 0;
    std::vector<double> dev(frameMs.size());
    for (std::size_t i = 0; i < frameMs.size(); i++) dev[i] = std::fabs(frameMs[i] - s.p50Ms);
    s.jitterMadMs = benchPercentile(dev, 50);
    const std::size_t h = frameMs.size() / 2;
    if (h > 0) {
        const double a = std::accumulate(frameMs.begin(), frameMs.begin() + std::ptrdiff_t(h), 0.0) / double(h);
        const double b = std::accumulate(frameMs.begin() + std::ptrdiff_t(h), frameMs.end(), 0.0) / double(frameMs.size() - h);
        s.driftPct = a > 0 ? 100.0 * (b - a) / a : 0;
    }
    if (refreshHz > 0) {
        const double period = 1000.0 / refreshHz;
        s.missedRefreshCount = int(std::count_if(frameMs.begin(), frameMs.end(), [&](double ms) { return ms > 1.5 * period; }));
        s.missedRefreshPct = 100.0 * s.missedRefreshCount / double(frameMs.size());
    }
    s.severeHitchCount = int(std::count_if(frameMs.begin(), frameMs.end(), [&](double ms) { return ms > kBenchSevereHitchMs && ms > 3 * s.p50Ms; }));
    return s;
}

bool benchOsSpike(const FrameRecord& r, double p50Ms, double refreshHz) {
    const double period = refreshHz > 0 ? 1000.0 / refreshHz : 0;
    return r.totalMs > 3.0 * p50Ms && r.totalMs > period && r.accountedMs() < 0.5 * r.totalMs;
}

BenchPassStats benchPassStats(const std::vector<double>& ms) {
    BenchPassStats p;
    p.samples = int(ms.size());
    if (ms.empty()) return p;
    p.avgMs = std::accumulate(ms.begin(), ms.end(), 0.0) / double(ms.size());
    p.p50Ms = benchPercentile(ms, 50);
    p.p95Ms = benchPercentile(ms, 95);
    p.p99Ms = benchPercentile(ms, 99);
    return p;
}

std::string benchBottleneck(double frameMs, double cpuMs, double gpuMs, double presentWaitMs, bool offFrame) {
    if (offFrame) return "Off-frame";
    if (frameMs <= 0) return "Balanced";
    const bool gpu = gpuMs >= 0;
    if (gpu && gpuMs >= 1.5 * cpuMs && gpuMs >= 0.5 * frameMs) return "GPU";
    if ((!gpu || cpuMs >= 1.5 * gpuMs) && cpuMs >= 0.5 * frameMs) return "CPU";
    if (presentWaitMs >= 0.5 * frameMs) return "Swapchain/Present";
    return "Balanced";
}

const char* benchProfileName(BenchProfile p) { return p == BenchProfile::Quick ? "quick" : p == BenchProfile::Full ? "full" : "standard"; }
bool benchProfileFromName(const std::string& s, BenchProfile& p) {
    if (s == "quick") { p = BenchProfile::Quick; return true; }
    if (s == "standard") { p = BenchProfile::Standard; return true; }
    if (s == "full") { p = BenchProfile::Full; return true; }
    return false;
}

namespace {
std::string f(const char* fmt, double a) { char b[64]; std::snprintf(b, sizeof b, fmt, a); return b; }
std::string pad(std::string s, std::size_t w) { std::size_t n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; while (n < w) { s += ' '; n++; } return s; }   // (UTF-8: counted in characters)
std::string fps(double v) { return v >= 1000 ? f("%.0f", v) : v >= 10 ? f("%.1f", v) : f("%.2f", v); }
std::string msOr(double v) { return v < 0 ? std::string("-") : f("%.2f", v); }
}

int benchReaches(double low1, double pics, double hz, double lagMs) {
    if (!(hz > 0)) return -1;
    if (lagMs >= 0 && lagMs > kBenchLagFrames * 1000 / hz) return 0;   // 0.83.0: the picture fell behind by more than 2 frames
    return low1 >= hz && pics >= hz ? 1 : 0;
}
int benchSceneReaches(const BenchScene& s, double hz) { return benchReaches(s.frames.low1Fps, s.picturesPerS(), hz, s.lagMs); }

std::vector<const BenchScene*> benchSlowestFirst(const std::vector<BenchScene>& scenes) {
    std::vector<const BenchScene*> v;
    for (const BenchScene& s : scenes) v.push_back(&s);
    std::stable_sort(v.begin(), v.end(), [](const BenchScene* a, const BenchScene* b) {
        return std::min(a->frames.low1Fps, a->picturesPerS()) < std::min(b->frames.low1Fps, b->picturesPerS());
    });
    return v;
}

double benchMiddle(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
double benchWorst(const std::vector<double>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); }

bool benchIdleBusy(const BenchIdle& i) {
    if (i.workerBusy) return true;
    if (!i.animated && i.keepsPicture && i.redraws > 0) return true;
    return i.cpuShare >= 0 && i.threads > 0 && i.cpuShare * i.threads > kBenchIdleBusyThread;
}

std::string benchFrameText(const FrameRecord& c) {
    std::string t = f("%.1f", c.totalMs) + " ms: frame thread " + f("%.1f", c.cpuWorkMs) + " ms, waited for the card " + f("%.1f", c.cardWaitMs) + " ms, acquire " +
                    f("%.1f", c.acquireMs) + " ms, present " + f("%.1f", c.presentMs) + " ms";
    if (c.pipelines) t += ", " + std::to_string(c.pipelines) + " pipeline(s) made " + f("%.1f", c.pipelineMs) + " ms";
    if (c.readbacks) t += ", " + std::to_string(c.readbacks) + " batch(es) waited for " + f("%.1f", c.readbackMs) + " ms";
    if (c.beforeMs > 0.05) t += ", the benchmark's own step " + f("%.1f", c.beforeMs) + " ms";
    if (c.eventsMs > 0.05) t += ", events " + f("%.1f", c.eventsMs) + " ms";
    if (c.bookMs > 0.05) t += ", the benchmark's numbers " + f("%.1f", c.bookMs) + " ms";
    if (c.settingsMs > 0.05) t += ", the settings file saved " + f("%.1f", c.settingsMs) + " ms";
    if (c.swapchains) t += ", the swapchain made again " + f("%.1f", c.swapchainMs) + " ms";
    if (c.workerWaits) t += ", waited for a worker " + std::to_string(c.workerWaits) + "x " + f("%.1f", c.workerWaitMs) + " ms";
    if (c.deferred) t += ", " + std::to_string(c.deferred) + " guarded step(s) deferred";
    const double rest = c.totalMs - c.accountedMs();
    if (rest > 0.05) t += ", outside the app's parts " + f("%.1f", rest) + " ms";
    if (c.gpuMs[kPassTotal] >= 0) t += "; GPU " + f("%.2f", c.gpuMs[kPassTotal]) + " ms";
    return t;
}

namespace {
std::string head(const BenchEnv& e) {
    std::string t;
    t += "Physics Lab benchmark (v2)\n";
    t += "Version: " + e.version + "\n";
    t += "Date: " + e.when + "\n";
    t += std::string("Profile: ") + benchProfileName(e.profile) + (e.labFilter.empty() ? std::string(", every lab") : ", " + e.labFilter + " only") + ", " +
         std::to_string(e.repeats) + "x\n";
    t += "Processor: " + (e.cpu.empty() ? std::string("not available") : e.cpu) + ", " + (e.cores > 0 ? std::to_string(e.cores) : std::string("not available")) + " cores, " +
         (e.threads > 0 ? std::to_string(e.threads) : std::string("not available")) + " threads\n";
    t += "Memory installed: " + (e.memoryMB > 0 ? f("%.1f", e.memoryMB / 1024) + " GB" : std::string("not available")) + "; the app's peak at the scenes' ends: " +
         (e.peakMB > 0 ? f("%.0f", e.peakMB) + " MB" : std::string("not available")) + "\n";
    t += "Device memory budget (VK_EXT_memory_budget): " + (e.vramBudgetMB > 0 ? f("%.0f", e.vramBudgetMB) + " MB" : std::string("not available")) + "\n";
    t += "Start-up: " + (e.startupMs >= 0 ? f("%.0f", e.startupMs) + " ms from the start of the app to its first finished picture" : std::string("not measured")) + "\n";
    if (!e.startParts.empty()) t += "The benchmark's own start: " + e.startParts + "\n";
    t += "GPU: " + (e.gpu.empty() ? "unknown" : e.gpu) + "\n";
    t += "Graphics: Vulkan " + (e.glVersion.empty() ? "unknown" : e.glVersion) + "\n";
    t += "Atom Lab superposition and jumps: " + (e.computePath.empty() ? "unknown" : e.computePath) + "\n";
    t += "Atom Lab 90 % outline: " + (e.outlinePath.empty() ? "unknown" : e.outlinePath) + "\n";
    t += "Orbit Lab rocks: " + (e.rocksPath.empty() ? "unknown" : e.rocksPath) + "\n";
    t += "Driver / vendor: " + (e.vendor.empty() ? "not available" : e.vendor) + "\n";
    t += "Window: " + std::to_string(e.windowW) + " x " + std::to_string(e.windowH) + " pixels" + (e.fullscreen ? ", full screen" : ", not full screen") + "\n";
    t += "Picture area: " + std::to_string(e.pictureW) + " x " + std::to_string(e.pictureH) + " pixels\n";
    t += "Display refresh rate: " + (e.refreshHz > 0 ? f("%.0f", e.refreshHz) + " Hz" : std::string("not available")) + "\n";
    t += "Text size: " + e.textSize + ", theme: " + e.theme + "\n";
    if (!e.power.empty()) t += e.power + "\n";
    t += "VSync: off during the scenes, on during the waits and at rest. Each scene: " + f("%.1f", e.warmupS) + " s warm-up (not counted; longer while a card program "
         "is undecided), then " + f("%.1f", e.measureS) + " s counted (at least " + std::to_string(kBenchMinFrames) + " frames, at most " + f("%.0f", kBenchMeasureCapS) + " s).\n";
    t += std::string("GPU timer (Vulkan timestamp queries): ") + (e.gpuTimer ? "available" : "not available") + "\n";
    if (e.gpuTimer) t += std::string("GPU timer check: ") + (e.gpuReliable ? "reliable, " : "NOT RELIABLE, ") + (e.gpuCheck.empty() ? "no check was made" : e.gpuCheck) + "\n";
    t += "Input during the test: blocked\n";
    if (e.cancelled) t += "THE TEST WAS CANCELLED: only the finished scenes are listed.\n";
    return t;
}
}  // namespace

std::string benchResultText(const BenchEnv& e, const std::vector<BenchScene>& scenes, const std::vector<BenchResponse>& responses, const std::vector<BenchIdle>& idle) {
    std::string t = head(e);
    {
        int inactive = 0;
        for (const BenchScene& s : scenes) if (s.windowInactive) inactive++;
        if (inactive) t += "WARNING: in " + std::to_string(inactive) + " scene(s) the window lost focus or was minimised; those numbers may be lower than this PC can do (they are marked below).\n";
        double w = 0; std::string at;
        for (const BenchScene& s : scenes) if (s.frames.worstMs > w) { w = s.frames.worstMs; at = s.id; }
        t += "Worst single frame: " + (at.empty() ? std::string("none") : f("%.1f", w) + " ms, in " + at) + "\n";
    }
    if (!scenes.empty()) {
        t += "\nSCENES, slowest first\n";
        std::size_t w = 10;
        for (const BenchScene& s : scenes) w = std::max(w, s.id.size());
        t += pad("id", w) + "  " + pad("avg fps", 8) + "  " + pad("p50 fps", 8) + "  " + pad("1 % low", 8) + "  " + pad("0.1 % low", 9) + "  " + pad("pictures/s", 10) + "  " +
             pad("lag", 9) + "  " + pad("reaches", 9) + "  " + pad("bottleneck", 17) + "  name\n";
        for (const BenchScene* s : benchSlowestFirst(scenes)) {
            const int r = benchSceneReaches(*s, e.refreshHz);
            t += pad(s->id, w) + "  " + pad(fps(s->frames.avgFps), 8) + "  " + pad(fps(s->frames.p50Ms > 0 ? 1000 / s->frames.p50Ms : 0), 8) + "  " + pad(fps(s->frames.low1Fps), 8) + "  " +
                 pad(fps(s->frames.low01Fps), 9) + "  " + pad(fps(s->picturesPerS()), 10) + "  " + pad(s->lagMs >= 0 ? f("%.1f", s->lagMs) + " ms" : std::string("-"), 9) + "  " +
                 pad(r > 0 ? "yes" : r == 0 ? "no" : "not known", 9) + "  " + pad(s->bottleneck, 17) + "  " + s->name + (s->repeat > 0 ? " (repeat " + std::to_string(s->repeat + 1) + ")" : "") + "\n";
        }
        t += "Rules: \"reaches\" is yes when the 1 % low (1000 / the 99th percentile frame time) and the new pictures a second are both at least the display's refresh rate (" +
             (e.refreshHz > 0 ? f("%.0f", e.refreshHz) + " Hz" : std::string("not known here")) + "), and, for a Black Hole Lab scene, its lag is at most 2 frames at that rate. "
             "The raw 1 % low is the pass mark: frames the OS took the app off the processor for are counted apart (OS spikes) and not left out. Bottleneck: "
             "Off-frame when the new pictures a second are under 90 % of the frames a second; GPU when the GPU time g >= 1.5 x the CPU work c and g >= half the frame; "
             "CPU when c >= 1.5 g (or no reliable GPU time) and c >= half the frame; Swapchain/Present when the acquire and present take half the frame or more; else Balanced.\n";
        t += "\nGPU PASSES (ms a frame: p50 / p95 / p99; - no samples)\n";
        t += "What they cover: picture, from the frame's first command (the top of the pipe) to the end of the lab's picture; copy_ui, from there to the end of the "
             "frame's command buffer (the copy to the screen, panels and text), up to just before the present; compute, the card programs' batches submitted for the "
             "frame, summed (a worker thread's batches, such as the light paths' fill, are not the frame's); total, the three together; bh_sky and bh_glare, the Black "
             "Hole Lab's sky pass and glare passes, for each new picture. A frame's timestamps are copied once its fence has signalled (no wait in the frame); "
             "the difference is taken modulo the timer's valid bits; a zero or impossible result is thrown away.\n";
        t += pad("id", w);
        for (int p = 0; p < kBenchPasses; p++) t += "  " + pad(benchPassName(p), 20);
        t += "\n";
        for (const BenchScene& s : scenes) {
            t += pad(s.id, w);
            for (int p = 0; p < kBenchPasses; p++)
                t += "  " + pad(s.gpu[p].samples > 0 ? msOr(s.gpu[p].p50Ms) + " / " + msOr(s.gpu[p].p95Ms) + " / " + msOr(s.gpu[p].p99Ms) : std::string("-"), 20);
            t += "\n";
        }
        if (!e.gpuReliable) t += "(the GPU timer is not reliable here: these times are raw)\n";
    }
    if (!responses.empty()) {
        t += "\nWAITS (the middle and the worst of the tries, until the finished picture)\n";
        std::size_t w = 10;
        for (const BenchResponse& r : responses) w = std::max(w, r.id.size());
        t += pad("id", w) + "  " + pad("tries", 5) + "  " + pad("middle", 10) + "  " + pad("worst", 10) + "  " + pad("worst frame", 11) + "  name\n";
        for (const BenchResponse& r : responses) {
            const double mid = benchMiddle(r.ms), wst = benchWorst(r.ms);
            t += pad(r.id, w) + "  " + pad(std::to_string(r.ms.size()), 5) + "  " + pad(r.ms.empty() ? "-" : f("%.0f", mid) + " ms", 10) + "  " +
                 pad(r.ms.empty() ? "-" : (r.capped ? "> " : "") + f("%.0f", wst) + " ms", 10) + "  " +
                 pad(r.worstFrameMs.empty() ? "-" : f("%.1f", benchWorst(r.worstFrameMs)) + " ms", 11) + "  " + r.name + "\n";
        }
        for (const BenchResponse& r : responses) if (!r.what.empty()) t += "  " + r.id + ": " + r.what + "\n";
    }
    if (!idle.empty()) {
        t += "\nAT REST (each lab left alone " + f("%.0f", kBenchIdleS) + " s after its picture is finished, VSync on)\n";
        std::size_t w = 10;
        for (const BenchIdle& i : idle) w = std::max(w, i.id.size());
        t += pad("id", w) + "  " + pad("verdict", 7) + "  " + pad("processor", 22) + "  " + pad("GPU a frame", 11) + "  " + pad("drawn anew", 22) + "  " + pad("worker", 6) + "  name\n";
        for (const BenchIdle& i : idle) {
            const std::string cpu = i.cpuShare < 0 ? std::string("not available") : f("%.1f", 100 * i.cpuShare) + " % (" + (i.threads > 0 ? f("%.0f", 100 * i.cpuShare * i.threads) + " % of a thread)" : std::string("?)"));
            const std::string anew = i.keepsPicture ? (i.redraws > 0 ? std::to_string(i.redraws) + " times" + (i.animated ? " (moving gas)" : "") : std::string("no")) : std::string("every frame (this lab)");
            t += pad(i.id, w) + "  " + pad(benchIdleBusy(i) ? "busy" : "quiet", 7) + "  " + pad(cpu, 22) + "  " + pad(i.gpuMs < 0 ? "not available" : f("%.2f", i.gpuMs) + " ms", 11) + "  " +
                 pad(anew, 22) + "  " + pad(i.workerBusy ? "busy" : "idle", 6) + "  " + i.name + (i.settled ? "" : " (the picture was not finished in " + f("%.0f", kBenchIdleSettleCapS) + " s)") +
                 (i.why.empty() ? "" : "\n    why drawn anew: " + i.why) + "\n";
        }
        t += "Rule: busy when a worker thread was busy, or a lab that keeps its picture drew it anew (not an animated rest, where the moving gas draws by design), or the "
             "app used more than " + f("%.0f", 100 * kBenchIdleBusyThread) + " % of one processor thread (all its threads together); else quiet. The processor share is of the "
             "whole processor (" + (idle[0].threads > 0 ? std::to_string(idle[0].threads) + " threads" : std::string("threads not known")) + ").\n";
    }
    t += "\nDETAILS\n";
    for (const BenchScene& s : scenes) {
        t += (s.id.empty() ? s.name : s.id + "  " + s.name) + (s.repeat > 0 ? " (repeat " + std::to_string(s.repeat + 1) + ")" : "") + "\n";
        if (s.windowInactive) t += "  WARNING: the window lost focus or was minimised during this scene.\n";
        t += "  What it tests: " + s.what + "\n";
        if (!s.line.empty()) t += "  " + s.line + "\n";
        if (!s.path.empty()) t += "  Path: " + s.path + "\n";
        const BenchStats& fs = s.frames;
        t += "  Frames counted: " + std::to_string(fs.frames) + " in " + f("%.2f", fs.totalS) + " s\n";
        t += "  Frame time: avg " + f("%.2f", fs.avgMs) + " ms (" + f("%.1f", fs.avgFps) + " fps), p50 " + f("%.2f", fs.p50Ms) + ", p95 " + f("%.2f", fs.p95Ms) + ", p99 " +
             f("%.2f", fs.p99Ms) + ", p99.9 " + f("%.2f", fs.p99_9Ms) + ", worst " + f("%.2f", fs.worstMs) + " ms\n";
        t += "  1 % low " + f("%.1f", fs.low1Fps) + " fps, 0.1 % low " + f("%.1f", fs.low01Fps) + " fps; jitter (median absolute deviation) " + f("%.2f", fs.jitterMadMs) +
             " ms; drift (second half against first) " + f("%+.1f", fs.driftPct) + " %\n";
        t += "  Missed refreshes: " + (e.refreshHz > 0 ? std::to_string(fs.missedRefreshCount) + " frames (" + f("%.1f", fs.missedRefreshPct) + " %) longer than 1.5 refresh periods" : std::string("not known (no refresh rate)")) +
             "; severe hitches (over " + f("%.0f", kBenchSevereHitchMs) + " ms and 3x the median): " + std::to_string(fs.severeHitchCount) + "; OS spikes: " + std::to_string(s.osExternalSpikes) + "\n";
        t += "  New pictures: " + (s.pictures < 0 ? std::string("every frame") : s.picturesS > 0 ? std::to_string(s.pictures) + " in the " + f("%.2f", s.picturesS) + " s the view moved (" +
             f("%.1f", s.picturesPerS()) + " a second)" : std::to_string(s.pictures) + " in " + f("%.1f", fs.totalS) + " s (" + f("%.1f", s.picturesPerS()) + " a second)") + "\n";
        t += "  CPU work per frame: avg " + f("%.2f", s.cpuAvgMs) + " ms, p95 " + f("%.2f", s.cpuP95Ms) + " ms (the waits for the card taken out); waited for the card " +
             f("%.2f", s.waitAvgMs) + " ms; acquire and present " + f("%.2f", s.presentWaitAvgMs) + " ms\n";
        t += "  Bottleneck: " + s.bottleneck + "\n";
        t += "  Memory: the app " + (s.ramMB >= 0 ? f("%.0f", s.ramMB) + " MB" : std::string("not available")) + ", device memory in use " +
             (s.vramMB >= 0 ? f("%.0f", s.vramMB) + " MB" : std::string("not available")) + " (at the scene's end)\n";
        if (s.swapchains > 0) t += "  Swapchain made again: " + std::to_string(s.swapchains) + " times in the counted frames, " + f("%.2f", s.swapchainMs / s.swapchains) +
                                   " ms on average, " + f("%.2f", s.swapchainMaxMs) + " ms the longest\n";
        for (std::size_t k = 0; k < s.worst.size(); k++) t += "  Worst frame " + std::to_string(k + 1) + ": " + benchFrameText(s.worst[k]) + "\n";
        const BenchPassStats& g = s.gpu[kPassTotal];
        if (g.samples <= 0) t += "  GPU time per frame: not available\n";
        else if (e.gpuReliable && s.gpuProblem.empty())
            t += "  GPU time per frame: avg " + f("%.2f", g.avgMs) + " ms, p50 " + f("%.2f", g.p50Ms) + ", p95 " + f("%.2f", g.p95Ms) + ", p99 " + f("%.2f", g.p99Ms) + " ms (" +
                 std::to_string(g.samples) + " of " + std::to_string(fs.frames) + " frames)\n";
        else
            t += "  GPU time per frame: not reliable (" + (!s.gpuProblem.empty() ? s.gpuProblem : std::string("the timer failed its self-check")) + "; raw avg " + f("%.2f", g.avgMs) + " ms)\n";
        for (const std::string& n : s.notes) t += "  " + n + "\n";
    }
    return t;
}

std::string benchSummaryText(const BenchEnv& e, const std::vector<BenchScene>& scenes, const std::vector<BenchResponse>& responses, const std::vector<BenchIdle>& idle) {
    std::string t = "Physics Lab benchmark " + e.version + ", " + benchProfileName(e.profile) + ", " + e.when + "\n";
    t += "GPU: " + e.gpu + "; display " + (e.refreshHz > 0 ? f("%.0f", e.refreshHz) + " Hz" : std::string("rate not known")) + "\n";
    int yes = 0, known = 0;
    for (const BenchScene& s : scenes) { const int r = benchSceneReaches(s, e.refreshHz); if (r >= 0) known++; if (r > 0) yes++; }
    t += "Scenes reaching the display's rate: " + (known ? std::to_string(yes) + " of " + std::to_string(known) : std::string("not known")) + "\n";
    for (const BenchScene* s : benchSlowestFirst(scenes))
        t += "  " + s->id + ": 1 % low " + fps(s->frames.low1Fps) + " fps, p50 " + fps(s->frames.p50Ms > 0 ? 1000 / s->frames.p50Ms : 0) + " fps, " + s->bottleneck + "\n";
    for (const BenchResponse& r : responses) t += "  " + r.id + ": " + (r.ms.empty() ? std::string("-") : f("%.0f", benchMiddle(r.ms)) + " ms") + "\n";
    for (const BenchIdle& i : idle) t += "  " + i.id + ": " + (benchIdleBusy(i) ? "busy" : "quiet") + "\n";
    return t;
}

std::vector<std::string> benchBlackHoleLines(const BenchBlackHole& b) {
    const auto stage = [](const BenchStage& s) {
        return s.n > 0 ? f("%.1f", s.sum / s.n) + " ms average, " + f("%.1f", s.worst) + " ms worst (" + std::to_string(s.n) + "x)" : std::string("not needed");
    };
    static const char* const names[6] = {"spin 0.9, turning round the axis", "spin 0.9, tilting", "spin 0.9, changing distance",
                                         "spin 0, turning round the axis", "spin 0, tilting", "spin 0, changing distance"};
    std::vector<std::string> v;
    v.push_back("Black Hole Lab: the frame's own thread draws the last finished picture; the tables, star bins, stars' images and exposure are worked out on a worker "
                "thread, the glare's veil and the fine spin table on threads of their own (below normal priority).");
    v.push_back("Black Hole Lab, the spinning hole's light paths: " + (b.path.empty() ? std::string("not decided yet") : b.path) + "; the card's fills " + stage(b.card));
    if (!b.skyPath.empty())
        v.push_back("Black Hole Lab, the spinning hole's sky and disc: " + b.skyPath + "; the pass on the card " + stage(b.skyGpu) + " for the whole picture; the exposure: " +
                    (b.lookPath.empty() ? std::string("not decided yet") : b.lookPath));
    for (int k = 0; k < 6; k++) {
        const BenchBhMove& m = b.move[k];
        if (m.frames == 0) { v.push_back(std::string("Black Hole Lab, ") + names[k] + ": no frames counted"); continue; }
        v.push_back(std::string("Black Hole Lab, ") + names[k] + ": frame thread " + f("%.2f", m.frameSum / m.frames) + " ms average, " + f("%.2f", m.frameWorst) +
                    " ms worst; picture behind the settings in " + std::to_string(m.behindFrames) + " of " + std::to_string(m.frames) + " frames, at most " + f("%.0f", m.behindWorst) + " ms; " +
                    std::to_string(m.pictures) + " new pictures in " + f("%.1f", m.seconds) + " s" + (m.seconds > 0 ? " (" + f("%.0f", m.pictures / m.seconds) + " a second)" : std::string()));
        v.push_back("  worker: coarse table " + stage(m.coarse) + "; star bins " + stage(m.bins) + "; stars' images " + stage(m.stars) + "; exposure " + stage(m.look) +
                    (m.disc.n > 0 ? "; disc table " + stage(m.disc) : std::string()));
        if (m.skyPictures > 0)
            v.push_back("  the card: sky and disc " + std::to_string(m.skyPictures) + " new pictures in " + f("%.1f", m.seconds) + " s" +
                        (m.seconds > 0 ? " (" + f("%.0f", m.skyPictures / m.seconds) + " a second)" : std::string()) + ", 100 % of the picture's width in " +
                        std::to_string(m.fullPictures) + " of " + std::to_string(m.skyPictures) + " moved frames" +
                        (m.scaleMin < 1 ? ", " + f("%.0f", 100 * m.scaleMin) + " % at the lowest" : std::string()) + "; the stars: " + std::to_string(m.pictures) + " new pictures" +
                        (m.seconds > 0 ? " (" + f("%.0f", m.pictures / m.seconds) + " a second)" : std::string()));
        if (k < 3) v.push_back(m.sharpMs >= 0 ? "  at rest: the sharp picture (the fine table) " + f("%.0f", m.sharpMs) + " ms after the stop"
                                              : "  at rest: no sharp picture within the " + f("%.1f", m.restS) + " s at rest");
    }
    v.push_back("Black Hole Lab, at rest: glare " + stage(b.glare) + (b.glare.n > 0 ? ", shown " + f("%.0f", b.glareWaitWorst) + " ms after its picture at most" : std::string()) +
                "; fine spin table " + stage(b.fine) + "; the fine spin table made at the scene's start (all cores) " + f("%.0f", b.fineStartMs) + " ms");
    return v;
}

std::string benchFileName(const ShotTime& t) {
    char b[80];
    std::snprintf(b, sizeof b, "physics-lab-benchmark-%04d-%02d-%02d-%02d%02d%02d.txt", t.year, t.month, t.day, t.hour, t.minute, t.second);
    return b;
}

BenchRun::BenchRun(int sceneCount, double warmupS, double measureS, int minFrames, double capS)
    : count_(sceneCount), minFrames_(minFrames), warm_(warmupS), measure_(measureS), cap_(std::max(capS, measureS)), rec_(std::size_t(std::max(0, sceneCount))),
      bhSky_(std::size_t(std::max(0, sceneCount))), bhGlare_(std::size_t(std::max(0, sceneCount))), inactive_(std::size_t(std::max(0, sceneCount)), 0) {
    if (count_ <= 0) { finished_ = true; setup_ = -1; }
    else rec_[0].reserve(8192);
}

void BenchRun::noteWindow(bool focused, bool minimised) {
    if (finished_ || setup_ >= 0) return;
    if (!focused || minimised) inactive_[std::size_t(scene_)] = 1;
}

void BenchRun::frame(const FrameRecord& r, bool hold) {
    if (finished_ || setup_ >= 0) return;
    elapsed_ += r.totalMs / 1000;
    if (!measuring_) {
        if (elapsed_ >= warm_ && !hold) { measuring_ = true; elapsed_ = 0; }
        return;
    }
    std::vector<FrameRecord>& v = rec_[std::size_t(scene_)];
    v.push_back(r);
    const bool enough = elapsed_ >= measure_ && int(v.size()) >= minFrames_;
    if (enough || elapsed_ >= cap_) {
        measuring_ = false; elapsed_ = 0;
        if (++scene_ >= count_) finished_ = true;
        else { setup_ = scene_; rec_[std::size_t(scene_)].reserve(8192); }
    }
}

void BenchRun::gpuSample(long long frameId, const double (&passMs)[kBenchPasses]) {
    // the scene being measured, or the one just before it (a result comes a few frames late)
    for (int k = std::min(scene_, count_ - 1); k >= 0 && k >= scene_ - 1; k--) {
        std::vector<FrameRecord>& v = rec_[std::size_t(k)];
        for (std::size_t i = v.size(); i-- > 0;) {
            if (v[i].frameId == frameId) { for (int p = 0; p < kBenchPasses; p++) v[i].gpuMs[p] = passMs[p]; return; }
            if (v[i].frameId < frameId) break;
        }
    }
}

void BenchRun::bhPassSample(double skyMs, double glareMs) {
    if (finished_ || setup_ >= 0 || !measuring_) return;
    if (skyMs >= 0) bhSky_[std::size_t(scene_)].push_back(skyMs);
    if (glareMs >= 0) bhGlare_[std::size_t(scene_)].push_back(glareMs);
}

double BenchRun::doneS() const {
    if (finished_) return totalS();
    return scene_ * (warm_ + measure_) + (measuring_ ? warm_ + std::min(elapsed_, measure_) : std::min(elapsed_, warm_));
}

double BenchRun::liveP50Ms() const {
    if (finished_ || scene_ >= count_) return 0;
    const std::vector<FrameRecord>& v = rec_[std::size_t(scene_)];
    std::vector<double> t;
    const std::size_t from = v.size() > 240 ? v.size() - 240 : 0;   // the last 240 frames (the HUD reads it every frame)
    for (std::size_t i = from; i < v.size(); i++) t.push_back(v[i].totalMs);
    return benchPercentile(t, 50);
}
double BenchRun::liveCpuMs() const {
    if (finished_ || scene_ >= count_ || rec_[std::size_t(scene_)].empty()) return -1;
    const std::vector<FrameRecord>& v = rec_[std::size_t(scene_)];
    double s = 0;
    for (const FrameRecord& r : v) s += r.cpuWorkMs;
    return s / double(v.size());
}
double BenchRun::liveGpuMs() const {
    if (finished_ || scene_ >= count_) return -1;
    double s = 0; int n = 0;
    for (const FrameRecord& r : rec_[std::size_t(scene_)]) if (r.gpuMs[kPassTotal] >= 0) { s += r.gpuMs[kPassTotal]; n++; }
    return n ? s / n : -1;
}

BenchScene BenchRun::result(int i) const {
    BenchScene s;
    const std::vector<FrameRecord>& v = rec_[std::size_t(i)];
    std::vector<double> total, cpu;
    total.reserve(v.size()); cpu.reserve(v.size());
    double wait = 0, pres = 0;
    for (const FrameRecord& r : v) {
        total.push_back(r.totalMs); cpu.push_back(r.cpuWorkMs);
        wait += r.cardWaitMs + r.acquireMs + r.readbackMs; pres += r.acquireMs + r.presentMs;
        if (r.swapchains > 0) { s.swapchains += r.swapchains; s.swapchainMs += r.swapchainMs; s.swapchainMaxMs = std::max(s.swapchainMaxMs, r.swapchainMs); }
    }
    s.frames = benchStats(total, hz_);
    const double n = v.empty() ? 1 : double(v.size());
    s.cpuAvgMs = std::accumulate(cpu.begin(), cpu.end(), 0.0) / n;
    s.cpuP95Ms = benchPercentile(cpu, 95);
    s.waitAvgMs = wait / n; s.presentWaitAvgMs = pres / n;
    for (int p = 0; p < kBenchPasses; p++) {
        std::vector<double> g;
        for (const FrameRecord& r : v) if (r.gpuMs[p] >= 0) g.push_back(r.gpuMs[p]);
        if (p == kPassBhSky && g.empty()) g = bhSky_[std::size_t(i)];        // (the Black Hole Lab's sub-passes come by picture)
        if (p == kPassBhGlare && g.empty()) g = bhGlare_[std::size_t(i)];
        s.gpu[p] = benchPassStats(g);
    }
    for (const FrameRecord& r : v) if (benchOsSpike(r, s.frames.p50Ms, hz_)) s.osExternalSpikes++;
    std::vector<FrameRecord> w = v;
    std::partial_sort(w.begin(), w.begin() + std::ptrdiff_t(std::min<std::size_t>(3, w.size())), w.end(), [](const FrameRecord& a, const FrameRecord& b) { return a.totalMs > b.totalMs; });
    w.resize(std::min<std::size_t>(3, w.size()));
    s.worst = w;
    s.windowInactive = inactive_[std::size_t(i)] != 0;
    const BenchPassStats& g = s.gpu[kPassTotal];
    s.gpuProblem = g.samples ? gpuSceneProblem(s.frames.frames, g.samples, g.avgMs, g.avgMs, s.frames.avgMs) : "";
    s.bottleneck = benchBottleneck(s.frames.avgMs, s.cpuAvgMs, g.samples && s.gpuProblem.empty() ? g.avgMs : -1, s.presentWaitAvgMs, false);
    return s;
}

}  // namespace app
