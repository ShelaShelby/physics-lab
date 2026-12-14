// 0.124.0: the benchmark's machine-readable result (schema v2): a small JSON writer and reader of its own (no outside library), the result to and from
// JSON, and the comparison of two results (the Done window's Compare tab; tools/bench_diff.py uses the same rules).
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "app/bench.h"

namespace app {

constexpr int kBenchSchema = 2;

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o;   // in the order written

    static Json number(double v) { Json j; j.type = Number; j.n = v; return j; }
    static Json boolean(bool v) { Json j; j.type = Bool; j.b = v; return j; }
    static Json string(const std::string& v) { Json j; j.type = String; j.s = v; return j; }
    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }
    Json& set(const std::string& key, Json v);            // an object's member, added or replaced
    Json& push(Json v) { a.push_back(std::move(v)); return a.back(); }
    const Json* get(const std::string& key) const;        // nullptr: not an object or no such member
    double num(const std::string& key, double fallback) const;
    std::string str(const std::string& key, const std::string& fallback = std::string()) const;
    bool flag(const std::string& key, bool fallback = false) const;
};

std::string jsonWrite(const Json& j, int indent = 2);   // indent 0: one line. A number that is not finite is written as null.
bool jsonParse(const std::string& text, Json& out, std::string* error = nullptr);

// A whole result
struct BenchReport {
    int schema = kBenchSchema;
    BenchEnv env;
    std::vector<BenchScene> scenes;
    std::vector<BenchResponse> waits;
    std::vector<BenchIdle> idle;
};
Json benchToJson(const BenchReport& r);
bool benchFromJson(const Json& j, BenchReport& r, std::string* error = nullptr);   // false: not a v2 result

// The comparison of a later run with an earlier one. For each scene (by id and repeat) its p50 fps, 1 % low and each GPU pass's p50; for each wait its
// middle; pct is the change in % of the earlier value, with the sign that makes "+" better (more fps, less ms).
//   REGRESS: worse by kBenchRegressPct or more; WARN: worse by kBenchWarnPct or more; else PASS (better, or within the noise).
constexpr double kBenchWarnPct = 3.0, kBenchRegressPct = 10.0;
enum class BenchVerdict : int { Pass = 0, Warn = 1, Regress = 2 };
const char* benchVerdictName(BenchVerdict v);   // "PASS", "WARN", "REGRESS"
struct BenchDelta {
    std::string kind;          // "scene", "pass", "wait"
    std::string id, metric;    // "orbit.solar_real_max", "low1_fps"
    double before = 0, after = 0, betterPct = 0;
    BenchVerdict verdict = BenchVerdict::Pass;
};
BenchVerdict benchVerdict(double betterPct);
std::vector<BenchDelta> benchCompare(const BenchReport& before, const BenchReport& after);

}  // namespace app
