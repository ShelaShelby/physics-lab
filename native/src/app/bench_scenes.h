// The benchmark's lists as text (0.124.0, the benchmark v2): the scenes, the waits and the rests, their stable ids, what each tests, and the three
// profiles (Quick, Standard, Full). No graphics in here, so the lists can be tested. How a scene is set up and moved is in ui/benchmark.cpp, from the
// labs' named set-ups (ui/lab_presets.h).
//
// The owner, 14 Dec 2026: every scene of 0.56.1-0.123.0 replaced by this list (DECISIONS.md). Each id is stable from 0.124.0 and never reused for
// something else, so runs of different versions can be compared (tools/bench_diff.py).
#pragma once

#include <string>
#include <vector>

#include "app/bench.h"

namespace app {

struct BenchSceneText {
    std::string id;          // stable: "orbit.solar_real_max"
    std::string lab;         // "orbit", "atom", "molecule", "blackhole", "collider", "ui"
    std::string preset;      // the lab's set-up (ui/lab_presets.h)
    std::string name;        // "Orbit Lab, a fly-by of Saturn with Real physics at the fastest time"
    std::string what;        // what it tests, so a run can be repeated by hand
    BenchGroup group = BenchGroup::Core;
    bool quick = false;      // in the Quick profile (the heaviest scenes)
};
struct BenchWaitText {
    std::string id, name, what;
    int repeats = kBenchResponseRepeats;
    BenchGroup group = BenchGroup::Core;
};
struct BenchIdleText {
    std::string id, name;
    std::string lab;
    bool animated = false;   // the picture moves by design (idle.bh_live_gas_budget): only the processor and the worker count
};

constexpr int kBenchCoreScenes = 24, kBenchExtendedScenes = 7, kBenchQuickScenes = 8;   // (0.129.0: + collider.ww_4f_240, atom.nucleon_x_sweep; + 2 Extended)
constexpr int kBenchCoreWaits = 15, kBenchExtendedWaits = 3, kBenchIdleChecks = 6;     // (0.129.0: + wait.mol_deform_switch, Extended)

const std::vector<BenchSceneText>& benchSceneTexts();   // the Core scenes in the order they run, then the Extended ones
const std::vector<BenchWaitText>& benchWaitTexts();     // the Core waits, then the Extended ones
const std::vector<BenchIdleText>& benchIdleTexts();
int benchSceneIndex(const std::string& id);             // -1: no such scene
int benchWaitIndex(const std::string& id);
int benchIdleIndex(const std::string& id);

// What a profile runs (indices into the lists above), the lab filter applied ("" every lab; "ui" scenes count as their own lab).
// Quick: the kBenchQuickScenes heaviest scenes, no waits or rests. Standard: the Core scenes, the Core waits and the rests. Full: everything.
std::vector<int> benchProfileScenes(BenchProfile p, const std::string& labFilter = "");
std::vector<int> benchProfileWaits(BenchProfile p, const std::string& labFilter = "");
std::vector<int> benchProfileIdle(BenchProfile p, const std::string& labFilter = "");
// the labs a filter may name
const std::vector<std::string>& benchLabs();

// The planned length of a run (s): each scene kBenchWarmupS + kBenchMeasureS, each try of a wait kBenchResponsePlanS, each rest kBenchIdlePlanS, all
// times the repeats. A card program's start-up check or a slow wait makes the run longer (each is capped).
constexpr double kBenchResponsePlanS = 1.6;    // a try with the pause after it
constexpr double kBenchIdlePlanS = 4.0;        // the 3 s left alone and the picture finished before
double benchPlannedS(BenchProfile p, const std::string& labFilter = "", int repeats = 1);

}  // namespace app
