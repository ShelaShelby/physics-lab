#include "app/bench_json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace app {

Json& Json::set(const std::string& key, Json v) {
    type = Object;
    for (auto& kv : o) if (kv.first == key) { kv.second = std::move(v); return kv.second; }
    o.emplace_back(key, std::move(v));
    return o.back().second;
}
const Json* Json::get(const std::string& key) const {
    if (type != Object) return nullptr;
    for (const auto& kv : o) if (kv.first == key) return &kv.second;
    return nullptr;
}
double Json::num(const std::string& key, double fallback) const { const Json* j = get(key); return j && j->type == Number ? j->n : fallback; }
std::string Json::str(const std::string& key, const std::string& fallback) const { const Json* j = get(key); return j && j->type == String ? j->s : fallback; }
bool Json::flag(const std::string& key, bool fallback) const { const Json* j = get(key); return j && j->type == Bool ? j->b : fallback; }

namespace {
void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", unsigned(c)); out += b; }
                else out += char(c);   // UTF-8 bytes as they are
        }
    }
    out += '"';
}
std::string numberText(double v) {
    if (!std::isfinite(v)) return "null";
    char b[40];
    std::snprintf(b, sizeof b, "%.15g", v);              // the shortest of %.15g and %.17g that reads back as the same double
    if (std::strtod(b, nullptr) != v) std::snprintf(b, sizeof b, "%.17g", v);
    return b;
}
void write(std::string& out, const Json& j, int indent, int depth) {
    const std::string nl = indent > 0 ? "\n" : "", in = indent > 0 ? std::string(std::size_t(indent * (depth + 1)), ' ') : "", in0 = indent > 0 ? std::string(std::size_t(indent * depth), ' ') : "";
    switch (j.type) {
        case Json::Null: out += "null"; break;
        case Json::Bool: out += j.b ? "true" : "false"; break;
        case Json::Number: out += numberText(j.n); break;
        case Json::String: writeString(out, j.s); break;
        case Json::Array:
            if (j.a.empty()) { out += "[]"; break; }
            out += "[" + nl;
            for (std::size_t i = 0; i < j.a.size(); i++) { out += in; write(out, j.a[i], indent, depth + 1); out += (i + 1 < j.a.size() ? "," : "") + nl; }
            out += in0 + "]";
            break;
        case Json::Object:
            if (j.o.empty()) { out += "{}"; break; }
            out += "{" + nl;
            for (std::size_t i = 0; i < j.o.size(); i++) {
                out += in; writeString(out, j.o[i].first); out += indent > 0 ? ": " : ":";
                write(out, j.o[i].second, indent, depth + 1);
                out += (i + 1 < j.o.size() ? "," : "") + nl;
            }
            out += in0 + "}";
            break;
    }
}

struct Parser {
    const std::string& t;
    std::size_t p = 0;
    std::string err;
    explicit Parser(const std::string& s) : t(s) {}
    void ws() { while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t')) p++; }
    bool fail(const char* what) { if (err.empty()) err = std::string(what) + " at byte " + std::to_string(p); return false; }
    bool lit(const char* w) { const std::size_t n = std::strlen(w); if (t.compare(p, n, w) != 0) return false; p += n; return true; }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
        else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    }
    bool hex4(unsigned& v) {
        if (p + 4 > t.size()) return fail("a short \\u escape");
        v = 0;
        for (int k = 0; k < 4; k++) {
            const char c = t[p++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0'); else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10); else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else return fail("a bad \\u escape");
        }
        return true;
    }
    bool str(std::string& o) {
        if (p >= t.size() || t[p] != '"') return fail("a string expected");
        p++;
        while (p < t.size()) {
            const char c = t[p++];
            if (c == '"') return true;
            if (c != '\\') { if (static_cast<unsigned char>(c) < 0x20) return fail("a control character in a string"); o += c; continue; }
            if (p >= t.size()) break;
            const char e = t[p++];
            switch (e) {
                case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break; case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'u': {
                    unsigned cp = 0;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {
                        p += 2;
                        unsigned lo = 0;
                        if (!hex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp);
                    break;
                }
                default: return fail("a bad escape");
            }
        }
        return fail("an unclosed string");
    }
    bool value(Json& j, int depth) {
        if (depth > 64) return fail("too deep");
        ws();
        if (p >= t.size()) return fail("a value expected");
        const char c = t[p];
        if (c == '{') {
            p++; j = Json::object(); ws();
            if (p < t.size() && t[p] == '}') { p++; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!str(k)) return false;
                ws();
                if (p >= t.size() || t[p] != ':') return fail("':' expected");
                p++;
                Json v;
                if (!value(v, depth + 1)) return false;
                j.o.emplace_back(std::move(k), std::move(v));
                ws();
                if (p < t.size() && t[p] == ',') { p++; continue; }
                if (p < t.size() && t[p] == '}') { p++; return true; }
                return fail("',' or '}' expected");
            }
        }
        if (c == '[') {
            p++; j = Json::array(); ws();
            if (p < t.size() && t[p] == ']') { p++; return true; }
            for (;;) {
                Json v;
                if (!value(v, depth + 1)) return false;
                j.a.push_back(std::move(v));
                ws();
                if (p < t.size() && t[p] == ',') { p++; continue; }
                if (p < t.size() && t[p] == ']') { p++; return true; }
                return fail("',' or ']' expected");
            }
        }
        if (c == '"') { j = Json::string(""); return str(j.s); }
        if (lit("true")) { j = Json::boolean(true); return true; }
        if (lit("false")) { j = Json::boolean(false); return true; }
        if (lit("null")) { j = Json(); return true; }
        const std::size_t s0 = p;
        if (p < t.size() && t[p] == '-') p++;
        while (p < t.size() && (std::isdigit(static_cast<unsigned char>(t[p])) || t[p] == '.' || t[p] == 'e' || t[p] == 'E' || t[p] == '+' || t[p] == '-')) p++;
        if (p == s0) return fail("a value expected");
        const std::string num = t.substr(s0, p - s0);
        char* end = nullptr;
        const double v = std::strtod(num.c_str(), &end);
        if (!end || *end != '\0') return fail("a bad number");
        j = Json::number(v);
        return true;
    }
};

Json statsJson(const BenchStats& s) {
    Json j = Json::object();
    j.set("frames", Json::number(s.frames)); j.set("total_s", Json::number(s.totalS));
    j.set("avg_ms", Json::number(s.avgMs)); j.set("avg_fps", Json::number(s.avgFps));
    j.set("p50_ms", Json::number(s.p50Ms)); j.set("p95_ms", Json::number(s.p95Ms)); j.set("p99_ms", Json::number(s.p99Ms)); j.set("p99_9_ms", Json::number(s.p99_9Ms));
    j.set("worst_ms", Json::number(s.worstMs)); j.set("low1_fps", Json::number(s.low1Fps)); j.set("low01_fps", Json::number(s.low01Fps));
    j.set("jitter_mad_ms", Json::number(s.jitterMadMs)); j.set("drift_pct", Json::number(s.driftPct));
    j.set("missed_refresh_count", Json::number(s.missedRefreshCount)); j.set("missed_refresh_pct", Json::number(s.missedRefreshPct));
    j.set("severe_hitch_count", Json::number(s.severeHitchCount));
    return j;
}
BenchStats statsFrom(const Json& j) {
    BenchStats s;
    s.frames = int(j.num("frames", 0)); s.totalS = j.num("total_s", 0); s.avgMs = j.num("avg_ms", 0); s.avgFps = j.num("avg_fps", 0);
    s.p50Ms = j.num("p50_ms", 0); s.p95Ms = j.num("p95_ms", 0); s.p99Ms = j.num("p99_ms", 0); s.p99_9Ms = j.num("p99_9_ms", 0); s.worstMs = j.num("worst_ms", 0);
    s.low1Fps = j.num("low1_fps", 0); s.low01Fps = j.num("low01_fps", 0); s.jitterMadMs = j.num("jitter_mad_ms", 0); s.driftPct = j.num("drift_pct", 0);
    s.missedRefreshCount = int(j.num("missed_refresh_count", 0)); s.missedRefreshPct = j.num("missed_refresh_pct", 0); s.severeHitchCount = int(j.num("severe_hitch_count", 0));
    return s;
}
Json frameJson(const FrameRecord& r) {
    Json j = Json::object();
    j.set("frame_id", Json::number(double(r.frameId))); j.set("total_ms", Json::number(r.totalMs)); j.set("cpu_work_ms", Json::number(r.cpuWorkMs));
    j.set("card_wait_ms", Json::number(r.cardWaitMs)); j.set("acquire_ms", Json::number(r.acquireMs)); j.set("present_ms", Json::number(r.presentMs));
    j.set("readback_ms", Json::number(r.readbackMs)); j.set("pipeline_ms", Json::number(r.pipelineMs)); j.set("swapchain_ms", Json::number(r.swapchainMs));
    j.set("before_ms", Json::number(r.beforeMs)); j.set("events_ms", Json::number(r.eventsMs)); j.set("book_ms", Json::number(r.bookMs)); j.set("settings_ms", Json::number(r.settingsMs));
    j.set("gpu_total_ms", Json::number(r.gpuMs[kPassTotal]));
    return j;
}
FrameRecord frameFrom(const Json& j) {
    FrameRecord r;
    r.frameId = static_cast<long long>(j.num("frame_id", 0)); r.totalMs = j.num("total_ms", 0); r.cpuWorkMs = j.num("cpu_work_ms", 0);
    r.cardWaitMs = j.num("card_wait_ms", 0); r.acquireMs = j.num("acquire_ms", 0); r.presentMs = j.num("present_ms", 0); r.readbackMs = j.num("readback_ms", 0);
    r.pipelineMs = j.num("pipeline_ms", 0); r.swapchainMs = j.num("swapchain_ms", 0); r.beforeMs = j.num("before_ms", 0); r.eventsMs = j.num("events_ms", 0);
    r.bookMs = j.num("book_ms", 0); r.settingsMs = j.num("settings_ms", 0); r.gpuMs[kPassTotal] = j.num("gpu_total_ms", -1);
    return r;
}
Json strings(const std::vector<std::string>& v) { Json a = Json::array(); for (const std::string& s : v) a.push(Json::string(s)); return a; }
Json numbers(const std::vector<double>& v) { Json a = Json::array(); for (double d : v) a.push(Json::number(d)); return a; }
std::vector<std::string> stringsFrom(const Json* j) { std::vector<std::string> v; if (j && j->type == Json::Array) for (const Json& e : j->a) if (e.type == Json::String) v.push_back(e.s); return v; }
std::vector<double> numbersFrom(const Json* j) { std::vector<double> v; if (j && j->type == Json::Array) for (const Json& e : j->a) if (e.type == Json::Number) v.push_back(e.n); return v; }
}  // namespace

std::string jsonWrite(const Json& j, int indent) { std::string s; write(s, j, indent, 0); if (indent > 0) s += "\n"; return s; }

bool jsonParse(const std::string& text, Json& out, std::string* error) {
    Parser p(text);
    Json j;
    bool ok = p.value(j, 0);
    if (ok) { p.ws(); if (p.p != text.size()) ok = p.fail("text after the value"); }
    if (!ok) { if (error) *error = p.err; return false; }
    out = std::move(j);
    return true;
}

Json benchToJson(const BenchReport& r) {
    const BenchEnv& e = r.env;
    Json root = Json::object();
    root.set("schema", Json::number(kBenchSchema));
    root.set("app", Json::string("Physics Lab"));
    Json env = Json::object();
    env.set("version", Json::string(e.version)); env.set("when", Json::string(e.when));
    env.set("profile", Json::string(benchProfileName(e.profile))); env.set("lab_filter", Json::string(e.labFilter)); env.set("repeats", Json::number(e.repeats));
    env.set("gpu", Json::string(e.gpu)); env.set("vulkan", Json::string(e.glVersion)); env.set("driver", Json::string(e.vendor));
    env.set("cpu", Json::string(e.cpu)); env.set("cores", Json::number(e.cores)); env.set("threads", Json::number(e.threads));
    env.set("memory_mb", Json::number(e.memoryMB)); env.set("peak_ram_mb", Json::number(e.peakMB));
    env.set("vram_budget_mb", e.vramBudgetMB > 0 ? Json::number(e.vramBudgetMB) : Json::string("not available"));
    env.set("window_w", Json::number(e.windowW)); env.set("window_h", Json::number(e.windowH)); env.set("picture_w", Json::number(e.pictureW)); env.set("picture_h", Json::number(e.pictureH));
    env.set("refresh_hz", Json::number(e.refreshHz)); env.set("fullscreen", Json::boolean(e.fullscreen));
    env.set("text_size", Json::string(e.textSize)); env.set("theme", Json::string(e.theme)); env.set("power", Json::string(e.power));
    env.set("gpu_timer", Json::boolean(e.gpuTimer)); env.set("gpu_reliable", Json::boolean(e.gpuReliable)); env.set("gpu_check", Json::string(e.gpuCheck));
    env.set("warmup_s", Json::number(e.warmupS)); env.set("measure_s", Json::number(e.measureS)); env.set("cancelled", Json::boolean(e.cancelled));
    env.set("startup_ms", Json::number(e.startupMs));
    env.set("compute_path", Json::string(e.computePath)); env.set("outline_path", Json::string(e.outlinePath)); env.set("rocks_path", Json::string(e.rocksPath));
    root.set("env", std::move(env));
    Json scenes = Json::array();
    for (const BenchScene& s : r.scenes) {
        Json j = Json::object();
        j.set("id", Json::string(s.id)); j.set("name", Json::string(s.name)); j.set("lab", Json::string(s.lab)); j.set("repeat", Json::number(s.repeat));
        j.set("what", Json::string(s.what)); j.set("line", Json::string(s.line)); j.set("path", Json::string(s.path));
        j.set("frames", statsJson(s.frames));
        j.set("cpu_avg_ms", Json::number(s.cpuAvgMs)); j.set("cpu_p95_ms", Json::number(s.cpuP95Ms));
        j.set("wait_avg_ms", Json::number(s.waitAvgMs)); j.set("present_wait_avg_ms", Json::number(s.presentWaitAvgMs));
        Json passes = Json::object();
        for (int p = 0; p < kBenchPasses; p++) {
            Json q = Json::object();
            q.set("samples", Json::number(s.gpu[p].samples)); q.set("avg_ms", Json::number(s.gpu[p].avgMs));
            q.set("p50_ms", Json::number(s.gpu[p].p50Ms)); q.set("p95_ms", Json::number(s.gpu[p].p95Ms)); q.set("p99_ms", Json::number(s.gpu[p].p99Ms));
            passes.set(benchPassName(p), std::move(q));
        }
        j.set("gpu_passes", std::move(passes));
        j.set("gpu_problem", Json::string(s.gpuProblem));
        j.set("pictures", Json::number(double(s.pictures))); j.set("pictures_s", Json::number(s.picturesS)); j.set("pictures_by", Json::string(s.picturesBy));
        j.set("pictures_per_s", Json::number(s.picturesPerS()));
        j.set("lag_ms", Json::number(s.lagMs));
        j.set("reaches", Json::number(benchSceneReaches(s, e.refreshHz)));
        j.set("bottleneck", Json::string(s.bottleneck));
        j.set("os_external_spikes", Json::number(s.osExternalSpikes));
        j.set("window_inactive", Json::boolean(s.windowInactive));
        j.set("ram_mb", Json::number(s.ramMB));
        j.set("vram_used_mb", s.vramMB >= 0 ? Json::number(s.vramMB) : Json::number(-1));
        j.set("swapchains", Json::number(s.swapchains)); j.set("swapchain_ms", Json::number(s.swapchainMs)); j.set("swapchain_max_ms", Json::number(s.swapchainMaxMs));
        Json worst = Json::array();
        for (const FrameRecord& w : s.worst) worst.push(frameJson(w));
        j.set("worst_frames", std::move(worst));
        j.set("notes", strings(s.notes));
        scenes.push(std::move(j));
    }
    root.set("scenes", std::move(scenes));
    Json waits = Json::array();
    for (const BenchResponse& w : r.waits) {
        Json j = Json::object();
        j.set("id", Json::string(w.id)); j.set("name", Json::string(w.name)); j.set("what", Json::string(w.what));
        j.set("tries_ms", numbers(w.ms)); j.set("worst_frame_ms", numbers(w.worstFrameMs)); j.set("capped", Json::number(w.capped));
        j.set("middle_ms", Json::number(benchMiddle(w.ms))); j.set("worst_ms", Json::number(benchWorst(w.ms)));
        waits.push(std::move(j));
    }
    root.set("waits", std::move(waits));
    Json idle = Json::array();
    for (const BenchIdle& i : r.idle) {
        Json j = Json::object();
        j.set("id", Json::string(i.id)); j.set("name", Json::string(i.name)); j.set("animated", Json::boolean(i.animated));
        j.set("cpu_share", Json::number(i.cpuShare)); j.set("threads", Json::number(i.threads)); j.set("gpu_ms", Json::number(i.gpuMs)); j.set("frames", Json::number(i.frames));
        j.set("keeps_picture", Json::boolean(i.keepsPicture)); j.set("redraws", Json::number(double(i.redraws))); j.set("worker_busy", Json::boolean(i.workerBusy));
        j.set("why", Json::string(i.why)); j.set("settled", Json::boolean(i.settled));
        j.set("verdict", Json::string(benchIdleBusy(i) ? "busy" : "quiet"));
        idle.push(std::move(j));
    }
    root.set("idle", std::move(idle));
    return root;
}

bool benchFromJson(const Json& j, BenchReport& r, std::string* error) {
    if (j.type != Json::Object || int(j.num("schema", 0)) != kBenchSchema) { if (error) *error = "not a benchmark result of schema 2"; return false; }
    r = BenchReport();
    if (const Json* e = j.get("env")) {
        BenchEnv& v = r.env;
        v.version = e->str("version"); v.when = e->str("when");
        benchProfileFromName(e->str("profile", "standard"), v.profile);
        v.labFilter = e->str("lab_filter"); v.repeats = int(e->num("repeats", 1));
        v.gpu = e->str("gpu"); v.glVersion = e->str("vulkan"); v.vendor = e->str("driver"); v.cpu = e->str("cpu");
        v.cores = int(e->num("cores", 0)); v.threads = int(e->num("threads", 0)); v.memoryMB = e->num("memory_mb", -1); v.peakMB = e->num("peak_ram_mb", -1);
        v.vramBudgetMB = e->num("vram_budget_mb", -1);
        v.windowW = int(e->num("window_w", 0)); v.windowH = int(e->num("window_h", 0)); v.pictureW = int(e->num("picture_w", 0)); v.pictureH = int(e->num("picture_h", 0));
        v.refreshHz = e->num("refresh_hz", 0); v.fullscreen = e->flag("fullscreen"); v.textSize = e->str("text_size"); v.theme = e->str("theme"); v.power = e->str("power");
        v.gpuTimer = e->flag("gpu_timer"); v.gpuReliable = e->flag("gpu_reliable"); v.gpuCheck = e->str("gpu_check");
        v.warmupS = e->num("warmup_s", kBenchWarmupS); v.measureS = e->num("measure_s", kBenchMeasureS); v.cancelled = e->flag("cancelled"); v.startupMs = e->num("startup_ms", -1);
        v.computePath = e->str("compute_path"); v.outlinePath = e->str("outline_path"); v.rocksPath = e->str("rocks_path");
    }
    if (const Json* a = j.get("scenes")) if (a->type == Json::Array) for (const Json& s : a->a) {
        BenchScene b;
        b.id = s.str("id"); b.name = s.str("name"); b.lab = s.str("lab"); b.repeat = int(s.num("repeat", 0));
        b.what = s.str("what"); b.line = s.str("line"); b.path = s.str("path");
        if (const Json* f = s.get("frames")) b.frames = statsFrom(*f);
        b.cpuAvgMs = s.num("cpu_avg_ms", 0); b.cpuP95Ms = s.num("cpu_p95_ms", 0); b.waitAvgMs = s.num("wait_avg_ms", 0); b.presentWaitAvgMs = s.num("present_wait_avg_ms", 0);
        if (const Json* g = s.get("gpu_passes"))
            for (int p = 0; p < kBenchPasses; p++) if (const Json* q = g->get(benchPassName(p))) {
                b.gpu[p].samples = int(q->num("samples", 0)); b.gpu[p].avgMs = q->num("avg_ms", -1);
                b.gpu[p].p50Ms = q->num("p50_ms", -1); b.gpu[p].p95Ms = q->num("p95_ms", -1); b.gpu[p].p99Ms = q->num("p99_ms", -1);
            }
        b.gpuProblem = s.str("gpu_problem");
        b.pictures = static_cast<long>(s.num("pictures", -1)); b.picturesS = s.num("pictures_s", -1); b.picturesBy = s.str("pictures_by");
        b.lagMs = s.num("lag_ms", -1); b.bottleneck = s.str("bottleneck"); b.osExternalSpikes = int(s.num("os_external_spikes", 0));
        b.windowInactive = s.flag("window_inactive"); b.ramMB = s.num("ram_mb", -1); b.vramMB = s.num("vram_used_mb", -1);
        b.swapchains = int(s.num("swapchains", 0)); b.swapchainMs = s.num("swapchain_ms", 0); b.swapchainMaxMs = s.num("swapchain_max_ms", 0);
        if (const Json* w = s.get("worst_frames")) if (w->type == Json::Array) for (const Json& f : w->a) b.worst.push_back(frameFrom(f));
        b.notes = stringsFrom(s.get("notes"));
        r.scenes.push_back(std::move(b));
    }
    if (const Json* a = j.get("waits")) if (a->type == Json::Array) for (const Json& s : a->a) {
        BenchResponse w;
        w.id = s.str("id"); w.name = s.str("name"); w.what = s.str("what");
        w.ms = numbersFrom(s.get("tries_ms")); w.worstFrameMs = numbersFrom(s.get("worst_frame_ms")); w.capped = int(s.num("capped", 0));
        w.repeats = int(w.ms.size());
        r.waits.push_back(std::move(w));
    }
    if (const Json* a = j.get("idle")) if (a->type == Json::Array) for (const Json& s : a->a) {
        BenchIdle i;
        i.id = s.str("id"); i.name = s.str("name"); i.animated = s.flag("animated");
        i.cpuShare = s.num("cpu_share", -1); i.threads = int(s.num("threads", 0)); i.gpuMs = s.num("gpu_ms", -1); i.frames = int(s.num("frames", 0));
        i.keepsPicture = s.flag("keeps_picture"); i.redraws = static_cast<long>(s.num("redraws", 0)); i.workerBusy = s.flag("worker_busy");
        i.why = s.str("why"); i.settled = s.flag("settled", true);
        r.idle.push_back(std::move(i));
    }
    return true;
}

const char* benchVerdictName(BenchVerdict v) { return v == BenchVerdict::Regress ? "REGRESS" : v == BenchVerdict::Warn ? "WARN" : "PASS"; }
BenchVerdict benchVerdict(double betterPct) {
    if (betterPct <= -kBenchRegressPct) return BenchVerdict::Regress;
    if (betterPct <= -kBenchWarnPct) return BenchVerdict::Warn;
    return BenchVerdict::Pass;
}

std::vector<BenchDelta> benchCompare(const BenchReport& before, const BenchReport& after) {
    std::vector<BenchDelta> out;
    const auto add = [&](const char* kind, const std::string& id, const char* metric, double b, double a, bool higherBetter) {
        if (!(b > 0) || a < 0) return;
        BenchDelta d;
        d.kind = kind; d.id = id; d.metric = metric; d.before = b; d.after = a;
        d.betterPct = higherBetter ? 100.0 * (a - b) / b : 100.0 * (b - a) / b;
        d.verdict = benchVerdict(d.betterPct);
        out.push_back(d);
    };
    std::map<std::string, const BenchScene*> prev;
    for (const BenchScene& s : before.scenes) prev[s.id + "#" + std::to_string(s.repeat)] = &s;
    for (const BenchScene& s : after.scenes) {
        const auto it = prev.find(s.id + "#" + std::to_string(s.repeat));
        if (it == prev.end()) continue;
        const BenchScene& p = *it->second;
        const std::string id = s.repeat > 0 ? s.id + " (repeat " + std::to_string(s.repeat + 1) + ")" : s.id;
        add("scene", id, "p50_fps", p.frames.p50Ms > 0 ? 1000 / p.frames.p50Ms : 0, s.frames.p50Ms > 0 ? 1000 / s.frames.p50Ms : -1, true);
        add("scene", id, "low1_fps", p.frames.low1Fps, s.frames.low1Fps, true);
        for (int k = 0; k < kBenchPasses; k++)
            if (p.gpu[k].samples > 0 && s.gpu[k].samples > 0) add("pass", id, benchPassName(k), p.gpu[k].p50Ms, s.gpu[k].p50Ms, false);
    }
    std::map<std::string, const BenchResponse*> pw;
    for (const BenchResponse& w : before.waits) pw[w.id] = &w;
    for (const BenchResponse& w : after.waits) {
        const auto it = pw.find(w.id);
        if (it == pw.end() || it->second->ms.empty() || w.ms.empty()) continue;
        add("wait", w.id, "middle_ms", benchMiddle(it->second->ms), benchMiddle(w.ms), false);
    }
    return out;
}

}  // namespace app
