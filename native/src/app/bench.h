// The automatic benchmark: the numbers, the run's timing, and the result text. No graphics in here, so it can be tested.
// What the app does with them (the scenes, the window, the restoring of the settings) is in ui/benchmark.cpp.
#pragma once

#include <string>
#include <vector>

#include "app/gpu_timer.h"
#include "app/shot.h"

namespace app {

// 0.124.0: the benchmark v2 (the owner, 14 Dec 2026: every old scene replaced). Each scene: kBenchWarmupS of wall-clock warm-up (not counted; held
// longer while a card program's start-up check is undecided, at most kBenchHoldMaxS), then kBenchMeasureS counted, at least kBenchMinFrames frames and at most
// kBenchMeasureCapS (a slow GPU). PL_BENCH_WARMUP, PL_BENCH_MEASURE and PL_BENCH_REPEATS override them (ui/benchmark.cpp).
constexpr double kBenchWarmupS = 2.0;      // not counted
constexpr double kBenchMeasureS = 5.0;     // counted
constexpr int kBenchMinFrames = 60;        // the counted part goes on until this many frames ...
constexpr double kBenchMeasureCapS = 10.0; // ... at most this long
// 0.92.0: the warm-up goes on, at most this long, while the Molecule Lab's Density cloud or surface program has not passed or failed its start-up check (0.111.0: or the Black Hole Lab's exact sky). The two texts are the
// undecided wording of molecule/molecule_card_paths.cpp and molecule/surface_check.cpp pathText.
constexpr double kBenchHoldMaxS = 30.0;
constexpr const char* kPathUndecidedCloud = "(made when the Density style's cloud is first shown)";
constexpr const char* kPathUndecidedSurface = "(made when the surface is first shown)";

// The GPU passes timed in each frame (render/vk_backend.cpp, vk_blackhole.cpp). 0.124.0: four frame passes and two Black Hole Lab sub-passes.
enum BenchPass : int { kPassCompute = 0, kPassPicture, kPassCopyUi, kPassTotal, kPassBhSky, kPassBhGlare, kBenchPasses };
const char* benchPassName(int pass);       // "compute", "picture", "copy_ui", "total", "bh_sky", "bh_glare"

// 0.124.0: one frame, recorded once after its present (main.cpp), all its parts from the same frame (0.63.1-0.123.0 paired a frame's time with the frame
// before's costs). totalMs runs from the frame's start to the end of its present. GPU times come in a few frames later (benchGpuSample by frameId).
struct FrameRecord {
    long long frameId = 0;
    double totalMs = 0;                          // the frame's start to the end of its present
    double cpuWorkMs = 0;                        // the frame thread's work (its waits for the card taken out)
    double cardWaitMs = 0, acquireMs = 0, presentMs = 0;   // the fence of the swapchain image's last frame; its next image; the present
    double readbackMs = 0, pipelineMs = 0, swapchainMs = 0, workerWaitMs = 0;
    int readbacks = 0, pipelines = 0, swapchains = 0, workerWaits = 0, deferred = 0;
    double beforeMs = 0, eventsMs = 0, bookMs = 0, settingsMs = 0;   // the benchmark's own step; the window's events; its numbers; the settings file saved
    double gpuMs[kBenchPasses] = {-1, -1, -1, -1, -1, -1};          // each pass's GPU time (ms); < 0 no result (yet)
    // the parts named above together (the frame's time that is accounted for); totalMs - accountedMs() is time outside the app (the OS scheduler)
    double accountedMs() const { return cpuWorkMs + cardWaitMs + acquireMs + presentMs + readbackMs + beforeMs + eventsMs + bookMs + settingsMs; }
};
std::string benchFrameText(const FrameRecord& r);   // "969.2 ms: frame thread 3.1 ms, waited for the card 0.2 ms, ..."

// What the frame times of one scene come to. Percentiles are of the frame times by nearest rank (p50 the median); the "1 % low" and "0.1 % low" are
// 1000 / the 99th and 99.9th percentile frame time (fps).
struct BenchStats {
    int frames = 0;
    double totalS = 0;           // the time the frames took together
    double avgMs = 0, avgFps = 0;
    double p50Ms = 0, p95Ms = 0, p99Ms = 0, p99_9Ms = 0, worstMs = 0;
    double low1Fps = 0, low01Fps = 0;   // 1000 / p99Ms, 1000 / p99_9Ms
    double jitterMadMs = 0;      // the median of |frame - median frame| (median absolute deviation)
    double driftPct = 0;         // the second half's average frame time against the first half's, in % (+: it got slower)
    int missedRefreshCount = 0;  // frames longer than 1.5 refresh periods (each missed at least one refresh of the display); 0 when the rate is not known
    double missedRefreshPct = 0;
    int severeHitchCount = 0;    // frames longer than kBenchSevereHitchMs and 3 times the median
};
constexpr double kBenchSevereHitchMs = 50.0;
double benchPercentile(std::vector<double> v, double pct);   // nearest rank: the smallest value with at least pct % of the values at or under it; 0 for none
BenchStats benchStats(const std::vector<double>& frameMs, double refreshHz = 0);

// A spike from outside the app: the frame took over 3 times the median and over one refresh period, yet the app's own parts account for under half of
// it (the OS scheduler took the app off the processor). Counted apart; the raw 1 % low stays the scene's pass mark.
bool benchOsSpike(const FrameRecord& r, double p50Ms, double refreshHz);

// Statistics of one GPU pass over a scene's frames that gave it.
struct BenchPassStats { int samples = 0; double avgMs = -1, p50Ms = -1, p95Ms = -1, p99Ms = -1; };
BenchPassStats benchPassStats(const std::vector<double>& ms);

// The bottleneck of a scene (benchBottleneck): one of five words.
//   Off-frame          the new pictures a second are under 90 % of the frames a second (the pictures are made off the frame)
//   GPU                reliable GPU time g >= 1.5 x the CPU work c and g >= 50 % of the frame
//   CPU                c >= 1.5 x g (or no reliable GPU time) and c >= 50 % of the frame
//   Swapchain/Present  the acquire and present waits are 50 % of the frame or more
//   Balanced           none of these
std::string benchBottleneck(double frameMs, double cpuMs, double gpuMs, double presentWaitMs, bool offFrame);

enum class BenchGroup : int { Core = 0, Extended = 1 };
enum class BenchProfile : int { Quick = 0, Standard = 1, Full = 2 };
const char* benchProfileName(BenchProfile p);         // "quick", "standard", "full"
bool benchProfileFromName(const std::string& s, BenchProfile& p);

struct BenchScene {
    std::string id;              // the stable short id ("orbit.solar_real_max"), the same in every version from 0.124.0
    std::string name;            // "Orbit Lab, Saturn close up"
    std::string what;            // what the scene tests, in two or three lines
    std::string lab;             // "orbit", "atom", "molecule", "blackhole", "collider", "ui"
    int repeat = 0;              // 0.124.0: which repeat of the run (0 first)
    std::string line;            // one short line of its own (an Atom Lab scene: the settings it really ran with)
    std::string path;            // which path ran (graphics card or processor) and why; "" where the scene has one path only
    long pictures = -1;          // new pictures while counted (a picture made off the frame); -1: every frame draws a new picture
    double picturesS = -1;       // the counted seconds whose frames needed a new picture (the view changed); < 0: all of the counted time
    std::string picturesBy;      //   what makes those pictures: "processor" or "graphics card"
    BenchStats frames;
    double cpuAvgMs = 0, cpuP95Ms = 0;          // the frame thread's work a frame (its waits for the card taken out)
    double waitAvgMs = 0;                       // the frame thread's waits for the card a frame (fence, acquire, batches read back)
    double presentWaitAvgMs = 0;                // the acquire and present a frame
    BenchPassStats gpu[kBenchPasses];           // each GPU pass
    std::string gpuProblem;      // "" if the GPU numbers look right; else why they are not reliable
    bool windowInactive = false; // the window lost focus or was minimised at some time during this scene
    int osExternalSpikes = 0;    // frames benchOsSpike calls a spike from outside the app
    std::string bottleneck;      // benchBottleneck
    double ramMB = -1, vramMB = -1;   // the app's working set and the device memory in use, at the scene's end (-1 not available)
    std::vector<std::string> notes;   // lines of the scene's own (the Black Hole Lab's: benchBlackHoleLines), printed after its numbers
    int swapchains = 0;          // the swapchain made again in the counted frames, their total and longest time (ms)
    double swapchainMs = 0, swapchainMaxMs = 0;
    std::vector<FrameRecord> worst;   // the three worst counted frames, worst first, with where their time went
    double lagMs = -1;           // a Black Hole Lab scene: the worst time the shown picture was behind the settings while counted (ms); < 0 not such a scene
    double picturesPerS() const { const double t = picturesS > 0 ? picturesS : frames.totalS; return pictures < 0 ? frames.avgFps : t > 0 ? pictures / t : 0; }
    bool offFrame() const { return pictures >= 0 && frames.avgFps > 0 && picturesPerS() < 0.9 * frames.avgFps; }
};

// The pass mark of a scene: "reaches" the display's rate when the 1 % low and the new pictures a second are both at least the refresh rate and, for a
// Black Hole Lab scene, the lag is at most kBenchLagFrames frames (the owner, 24 Nov 2026). -1: the rate is not known.
constexpr double kBenchLagFrames = 2;
int benchReaches(double low1Fps, double picsPerS, double refreshHz, double lagMs = -1);
int benchSceneReaches(const BenchScene& s, double refreshHz);
// the scenes slowest first (by the lower of the 1 % low and the new pictures a second)
std::vector<const BenchScene*> benchSlowestFirst(const std::vector<BenchScene>& scenes);

// 0.56.1, Part 2: how long the user waits. Each action is done kBenchResponseRepeats times by the benchmark, VSync on as the user has it; the time is from
// the action to the end of the frame that draws the first finished picture (not the first frame), with the worst single frame during the wait.
constexpr int kBenchResponseRepeats = 3;
constexpr double kBenchResponseCapS = 15.0;     // a wait longer than this is stopped and reported as "more than 15 s"
struct BenchResponse {
    std::string id, name, what;
    int repeats = kBenchResponseRepeats;        // 0.124.0: how many tries the wait has (3, or 1 for a slow one)
    std::vector<double> ms;                     // each try (ms); a try that hit the cap is kBenchResponseCapS * 1000
    std::vector<double> worstFrameMs;           // the worst frame during each try
    int capped = 0;                             // tries that hit the cap
};
double benchMiddle(std::vector<double> v);      // the middle value (the median: the mean of the two middle ones for an even count); 0 for none
double benchWorst(const std::vector<double>& v);

// 0.56.1, Part 3: each lab left alone for kBenchIdleS after its picture is finished (VSync on, as the user has it).
// Rule: "busy" when a worker thread was busy at any time, or the kept picture was drawn anew (a lab that keeps its picture), or the app used more than
// kBenchIdleBusyThread of one processor thread (all its threads together); else "quiet".
constexpr double kBenchIdleS = 3.0;
constexpr double kBenchIdleSettleCapS = 4.0;    // waiting for the finished picture before the 3 s: at most this long
constexpr double kBenchIdleBusyThread = 0.25;
struct BenchIdle {
    std::string id, name;
    bool animated = false;                      // 0.124.0: an animated rest (idle.bh_live_gas_budget): the moving gas draws anew by design; only the processor and the worker count
    double cpuShare = -1;                       // the app's share of the whole processor (all threads, 0..1); -1 not available
    int threads = 0;                            // the processor's threads (to say the share as a part of one thread)
    double gpuMs = -1;                          // the graphics card's busy time a frame; -1 not available
    int frames = 0;
    bool keepsPicture = false;                  // the lab keeps a finished picture (Orbit, Black Hole and Collider Labs); the others draw every frame
    long redraws = 0;                           // ... how many times it was drawn anew while left alone
    bool workerBusy = false;
    std::string why;                            // 0.75.1: the Orbit Lab's picture drawn anew at rest: which parts of its key changed (main.cpp orbitFrameKey)
    bool settled = true;                        // the picture was finished before the 3 s (else the waiting hit kBenchIdleSettleCapS)
};
bool benchIdleBusy(const BenchIdle& i);

// 0.55.5: the Black Hole Lab's own numbers in its scene: the frame thread's time in the lab and each worker stage's time, per movement (turning, tilting,
// changing distance), how long the picture was behind the settings, and the stages made only at rest (the glare's veil, the fine spin table).
struct BenchStage {
    int n = 0;
    double sum = 0, worst = 0;
    void add(double v) { n++; sum += v; if (v > worst) worst = v; }
};
struct BenchBhMove {
    int frames = 0, behindFrames = 0;
    int pictures = 0;                                       // 0.55.6: new pictures while moving, over seconds of moving
    double seconds = 0;
    double frameSum = 0, frameWorst = 0, behindWorst = 0;   // the frame thread's time in the lab (ms); the longest time the picture was behind (ms)
    BenchStage coarse, bins, stars, look;                   // the worker's: the coarse table, the star bins, the stars' images, the exposure (ms each)
    double sharpMs = -1;                                    // 0.55.8: at spin, the first frame at rest showing the fine table, after the stop (ms; -1 none)
    double restS = 0;                                       // 0.55.8: the slot's time at rest (s)
    int skyPictures = 0;                                    // 0.56.0: new pictures of sky and disc drawn by the card while moving
    double scaleMin = 1;                                    //   the lowest resolution's scale while moving (of the picture's width)
    int fullPictures = 0;                                   //   0.56.2: of those, drawn at every pixel
    BenchStage disc;                                        //   the worker's disc table (spin 0)
};
struct BenchBlackHole {
    BenchBhMove move[6];                                    // turning round the axis, tilting, changing distance; at spin 0.9, then at spin 0 (0.55.6)
    BenchStage glare, fine;                                 // at rest: the glare's veil (its own thread), the fine spin table (its own threads)
    BenchStage card;                                        // 0.55.6: the graphics card's fills of the spin table (from its start to the frame that found it done)
    std::string path;                                       // 0.55.6: which path filled the spin table and why (the start-up check)
    double glareWaitWorst = 0;                              // the longest wait from a picture to its glare (ms)
    double fineStartMs = 0;                                 // 0.55.8: the fine spin table made at the scene's start (all cores, normal priority)
    std::string skyPath, lookPath;                          // 0.56.0: which path drew the sky and disc and why; the exposure's path
    BenchStage skyGpu;                                      //   the card's pass for the whole picture (its own timer)
};
std::vector<std::string> benchBlackHoleLines(const BenchBlackHole& b);

// While the benchmark runs nothing may change the labs or the app except its Cancel button and Esc, so a run cannot be faked:
// the picture's wheel, drag, clicks and the keyboard shortcuts (Space, F11) ask this first; the panels are blocked by a modal box (ui/benchmark.cpp).
inline bool labInputAllowed(bool benchRunning) { return !benchRunning; }

// The sentence the Performance card and the benchmark report use for the Atom Lab's superposition and jumps. computeOk: the renderer has Vulkan compute.
// switchOn: the "GPU superposition and jumps" switch (AtomLab::gpuCompute).
inline std::string computePathText(bool computeOk, bool switchOn) {
    const std::string v = "Vulkan";
    if (!computeOk) return v + ": CPU path";
    return v + (switchOn ? ": GPU superposition on" : ": GPU superposition off (switched off, CPU path)");
}

// The same for the 90 % outline (0.13 stage 3).
inline std::string outlinePathText(bool computeOk, bool switchOn) {
    const std::string v = "Vulkan";
    if (!computeOk) return v + ": CPU path";
    return v + (switchOn ? ": GPU outline on" : ": GPU outline off (switched off, CPU path)");
}

// The same for the Orbit Lab's rocks. rocksOk: the renderer has the rock compute program (it needs double precision in shaders).
// why: why the GPU does not place them. The precision rule keeps the rocks' time in double.
inline std::string rocksPathText(bool rocksOk, bool switchOn, const std::string& why = std::string()) {
    const std::string v = "Vulkan";
    if (!rocksOk) return v + ": CPU path" + (why.empty() ? std::string() : " (" + why + ")");
    return v + (switchOn ? ": GPU rocks on" : ": GPU rocks off (switched off, CPU path)");
}

struct BenchEnv {
    std::string version, when;                   // the app version; the local date and time
    std::string gpu, glVersion, vendor;          // the device, its Vulkan version and present mode, the driver
    std::string api;                             // "Vulkan" (the only drawing system)
    std::string outlinePath, rocksPath, computePath;
    int windowW = 0, windowH = 0;                // the window, in pixels
    int pictureW = 0, pictureH = 0;              // the picture area, in pixels
    double refreshHz = 0;                        // the display's refresh rate (0: unknown)
    std::string textSize, theme;
    bool fullscreen = false, gpuTimer = false;   // gpuTimer: the driver gave GPU times
    bool gpuReliable = false;                    // ... and the self-check with a known load agreed with a clock
    std::string gpuCheck;                        // the self-check in words (how well it agreed, or why it did not)
    double warmupS = kBenchWarmupS, measureS = kBenchMeasureS;
    bool cancelled = false;                      // stopped before the end: only the scenes done are listed
    std::string power;                           // app::powerNote() (Windows power throttling asked off or not)
    BenchProfile profile = BenchProfile::Standard;   // 0.124.0: the run's list
    std::string labFilter;                       // 0.124.0: "" every lab, else the one lab ("orbit", "atom", ...)
    int repeats = 1;                             // 0.124.0: the run done this many times (1 to 3)
    std::string cpu;                             // the processor's name ("" not available)
    int cores = 0, threads = 0;                  // 0: not available
    double memoryMB = -1, peakMB = -1;           // installed memory; the app's largest working set sampled at the scenes' ends (-1 not available)
    double vramBudgetMB = -1;                    // VK_EXT_memory_budget: the device-local heaps' budget (-1 not available)
    double startupMs = -1;                       // from the start of main() to the first finished picture (-1 not measured)
    std::string startParts;                      // the benchmark's own start, part by part ("" not measured)
};

// The plain text of a result (the file and the clipboard).
std::string benchResultText(const BenchEnv& env, const std::vector<BenchScene>& scenes, const std::vector<BenchResponse>& responses = {},
                            const std::vector<BenchIdle>& idle = {});
std::string benchSummaryText(const BenchEnv& env, const std::vector<BenchScene>& scenes, const std::vector<BenchResponse>& responses = {},
                             const std::vector<BenchIdle>& idle = {});   // the short form for Copy Summary
std::string benchFileName(const ShotTime& t);   // physics-lab-benchmark-2026-10-01-153045.txt (the .json has the same name)

// Steps a run: warm-up, then measuring, scene after scene. The caller sets a scene up whenever sceneToSetUp() is >= 0 (and says setUpDone()), then calls
// frame() once per frame with that frame's record, after its present. GPU times come later by frame id (gpuSample).
class BenchRun {
public:
    BenchRun(int sceneCount, double warmupS = kBenchWarmupS, double measureS = kBenchMeasureS, int minFrames = kBenchMinFrames, double capS = kBenchMeasureCapS);
    int sceneToSetUp() const { return setup_; }
    void setUpDone() { setup_ = -1; }
    // One finished frame. hold: the warm-up goes on past its time (a card program not decided yet; the caller caps it). The scene's clock is the wall clock
    // (the records' totals). No frame is left out of the count.
    void frame(const FrameRecord& r, bool hold = false);
    // the window's state, once per frame before frame(): a scene during which the window was not focused or was minimised is flagged
    void noteWindow(bool focused, bool minimised);
    // a GPU result of frame frameId (a few frames late): the passes' times (ms; < 0 no result). Kept only for a counted frame of the scene being measured
    // or just measured.
    void gpuSample(long long frameId, const double (&passMs)[kBenchPasses]);
    // a Black Hole Lab picture's two sub-passes (ms; < 0 none), by picture, not by frame: kept for the scene being measured
    void bhPassSample(double skyMs, double glareMs);
    void setRefreshHz(double hz) { hz_ = hz; }
    bool finished() const { return finished_; }
    int scene() const { return scene_; }
    int sceneCount() const { return count_; }
    bool measuring() const { return measuring_; }
    double warmupS() const { return warm_; }
    double measureS() const { return measure_; }
    double sceneElapsedS() const { return elapsed_; }          // into the warm-up or the measuring part
    double totalS() const { return count_ * (warm_ + measure_); }
    double doneS() const;                                      // how much of totalS has passed (planned times)
    BenchScene result(int i) const;                            // the numbers of scene i (names are filled in by the caller)
    int doneScenes() const { return finished_ ? count_ : scene_; }
    const std::vector<FrameRecord>& records(int i) const { return rec_[std::size_t(i)]; }
    double liveP50Ms() const;                                  // the scene being measured so far: the median frame (0 none)
    double liveCpuMs() const;                                  // ... its average CPU work (-1 none)
    double liveGpuMs() const;                                  // ... its average GPU total (-1 none)

private:
    int count_, scene_ = 0, setup_ = 0, minFrames_;
    double warm_, measure_, cap_, elapsed_ = 0, hz_ = 0;
    bool measuring_ = false, finished_ = false;
    std::vector<std::vector<FrameRecord>> rec_;
    std::vector<std::vector<double>> bhSky_, bhGlare_;
    std::vector<char> inactive_;
};

}  // namespace app
