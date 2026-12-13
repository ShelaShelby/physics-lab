#include "app/gpu_helper.h"

#include <cstdio>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "app/gpu_guard.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace app {

namespace {
#ifdef _WIN32
HANDLE g_proc = nullptr;
std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n > 0 ? n : 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    if (!w.empty() && w.back() == L'\0') w.pop_back();
    return w;
}
std::wstring quoted(const std::wstring& a) {          // one argument as CommandLineToArgvW reads it back
    std::wstring q = L"\"";
    int bs = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { bs++; continue; }
        if (c == L'"') { q.append(static_cast<std::size_t>(2 * bs + 1), L'\\'); q += L'"'; bs = 0; continue; }
        q.append(static_cast<std::size_t>(bs), L'\\'); bs = 0; q += c;
    }
    q.append(static_cast<std::size_t>(2 * bs), L'\\');
    return q + L"\"";
}
#else
pid_t g_pid = -1;
#endif
long long g_exit = -1;                                // the exit code as an unsigned value (0.68.1: Windows' crash codes such as 0xC0000005 are above INT_MAX)
// 0.68.1: a helper that never ends used to keep g_running true for the whole session (no other helper started, nothing logged). Each helper now has a time
// limit: 30 s, a design choice of about 100 x the slowest helper seen on the owner's PC (the lines: about 320 ms from start to result in his 0.68.0 log).
// PL_GPU_HELPER_LIMIT (seconds) sets another limit for the tests only.
// 0.110.3: the Black Hole Lab's lens and sky helpers get 180 s (gpuHelperLimitSeconds). Their shaders take seconds to compile on a cold driver cache even on the
// owner's PC (4.6 s and 1.7 s, native/docs/hardware/pc_0.110.3.md). The slowest cards the app has to run on (Intel UHD Graphics 600, GeForce GT 1030: DECISIONS.md)
// sit beside processors several times slower: at 30 s a compile still at work would count as hung, and the program would stay off on that PC
double helperLimitSeconds(const std::string& name) {
    if (const char* e = std::getenv("PL_GPU_HELPER_LIMIT")) { const double v = std::atof(e); if (v > 0) return v; }
    return gpuHelperLimitSeconds(name);
}
std::chrono::steady_clock::time_point g_started;
bool g_hung = false;                                  // the helper now being read was ended at the limit

struct Job { std::string name; GpuGuard* guard = nullptr; bool variant = false; };
std::deque<Job> g_queue;
bool g_running = false;
Job g_now;
std::string g_folder, g_device, g_driver;
long g_finished = 0;
std::map<std::string, bool> g_pending;                // a program's helper not finished yet
std::vector<std::string> g_release;                   // 0.110.2: finished programs still marked pending until the helpers' cache is merged
std::function<bool()> g_merge;                        // 0.110.2: gpuHelperOnFinished
HelperMergeGate g_gate;
std::vector<std::string> g_first;                     // 0.110.2: the shown lab's helpers (gpuHelperPreferList), kept at the front
std::mutex g_pendMx;                                  // 0.68.0: workers ask too (a guarded step on a worker waits for its helper)

unsigned long selfPid() {
#ifdef _WIN32
    return static_cast<unsigned long>(GetCurrentProcessId());
#else
    return static_cast<unsigned long>(getpid());
#endif
}
std::string resultFile() { return g_folder + "gpu-helper-result-" + std::to_string(selfPid()) + ".txt"; }
// 0.110.3: written as binary, like the read: in Windows' text mode its lines ended in CR LF, the driver's line never matched, and the five variants ran again at every start
std::string variantsFile() { return g_folder + "gpu-helper-variants.txt"; }
std::string readAll(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

void finish() {
    const std::string rf = resultFile();
    const std::string text = readAll(rf);
    std::remove(rf.c_str());
    std::vector<std::string> lines;
    { std::istringstream is(text); std::string l; while (std::getline(is, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); } }
    std::string open, failedStep, failedWhy, made;
    bool done = false, begun = false;
    for (const std::string& l : lines) {
        if (l.rfind("begin ", 0) == 0) { open = l.substr(6); begun = true; }
        else if (l.rfind("end ", 0) == 0) {
            const std::string r = l.substr(4);
            const std::size_t a = r.find('|'), b = a == std::string::npos ? a : r.find('|', a + 1);
            const std::string step = r.substr(0, a), how = a == std::string::npos ? std::string() : r.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1),
                              rest = b == std::string::npos ? std::string() : r.substr(b + 1);
            if (how == "ok") made += (made.empty() ? "" : "; ") + step + " (" + rest + " ms)";
            else if (failedStep.empty()) { failedStep = step; failedWhy = rest; }
            open.clear();
        } else if (l == "done") done = true;
    }
    char code[48];
    if (g_exit > 255) std::snprintf(code, sizeof code, "exit code 0x%llX", static_cast<unsigned long long>(g_exit));
    else std::snprintf(code, sizeof code, "exit code %lld", g_exit);
    const bool noResult = !done && !(g_exit == 2 && !begun);   // 0.68.1: ended without writing its result (code 2 with nothing begun is its own "could not start")
    GpuGuard* G = g_now.guard;
    if (g_hung) {                                         // 0.68.1: ended at the time limit: the step it was in (else the program's or variant's name) is recorded
        char lim[32];
        std::snprintf(lim, sizeof lim, "%g s", helperLimitSeconds(g_now.name));
        const std::string step = !open.empty() ? open : g_now.name;
        const std::string how = std::string("no answer after ") + lim;
        if (g_now.variant) {
            const std::string line = "variant " + g_now.name + ": hung making it (" + how + ")";
            std::ofstream(variantsFile(), std::ios::app | std::ios::binary) << line << "\n";
            if (G) { G->log("the helper hung making " + step + " (" + how + ")"); G->log("the helper's detective work, kKerrTableCS " + line); }
            std::printf("PLGPUHELPER %s\n", line.c_str());
        } else {
            if (G) G->helperDied(step, how, "hung");
            std::printf("PLGPUHELPER %s hung making %s (%s)\n", g_now.name.c_str(), step.c_str(), how.c_str());
            g_release.push_back(g_now.name);
        }
        g_hung = false;
        std::fflush(stdout);
        g_finished++;
        return;
    }
    if (g_now.variant) {                                  // the light paths' detective work: one variant a helper, its line kept and logged
        std::string line = "variant " + g_now.name + ": ";
        if (!failedStep.empty()) line += "the driver said no: " + failedWhy;
        else if (!open.empty()) line += std::string("the helper died making it (") + code + ")";
        else if (done && !made.empty()) line += "made: " + made;
        else if (noResult) line += std::string("ended without a result (") + code + ")";
        else line += std::string("not tried (the helper could not start its Vulkan device: ") + code + ")";
        std::ofstream(variantsFile(), std::ios::app | std::ios::binary) << line << "\n";
        if (G) G->log("the helper's detective work, kKerrTableCS " + line);
        std::printf("PLGPUHELPER %s\n", line.c_str());
    } else {
        if (!open.empty()) {
            if (G) G->helperDied(open, code);
            std::printf("PLGPUHELPER %s died making %s (%s)\n", g_now.name.c_str(), open.c_str(), code);
        } else if (!failedStep.empty()) {
            if (G) G->failed(failedStep, "the driver said no in the helper: " + failedWhy);
            std::printf("PLGPUHELPER %s failed at %s: %s\n", g_now.name.c_str(), failedStep.c_str(), failedWhy.c_str());
        } else if (done && begun) {
            if (G) G->log("the helper made it with this driver: " + made + "; the app makes it now, guarded as before");
            std::printf("PLGPUHELPER %s passed: %s\n", g_now.name.c_str(), made.c_str());
        } else if (noResult) {
            if (G) G->log(std::string("the helper ended without a result (") + code + "): the app makes it itself, guarded as before");
            std::printf("PLGPUHELPER %s ended without a result (%s)\n", g_now.name.c_str(), code);
        } else {
            if (G) G->log(std::string("the helper could not start its Vulkan device (") + code + "): the app makes it itself, guarded as before");
            std::printf("PLGPUHELPER %s not tried (%s)\n", g_now.name.c_str(), code);
        }
        g_release.push_back(g_now.name);                  // (0.110.2: pending until the helpers' cache is merged: gpuHelperPump)
    }
    std::fflush(stdout);
    g_finished++;
}

bool startNext() {
    while (!g_queue.empty()) {
        g_now = g_queue.front();
        g_queue.pop_front();
        const std::string rf = resultFile();
        std::remove(rf.c_str());
        std::vector<std::string> args = {"--gpu-helper", g_folder, g_device, g_now.variant ? "variant" : "program", g_now.name, rf};
        if (g_now.guard) g_now.guard->log(std::string(g_now.variant ? "the helper starts (kKerrTableCS variant " : "the helper starts (") + g_now.name + ")");
        if (gpuHelperSpawn(args)) { g_running = true; g_started = std::chrono::steady_clock::now(); return true; }
        if (g_now.guard) g_now.guard->log("the helper could not be started: the app makes it itself, guarded as before");
        if (!g_now.variant) { std::lock_guard<std::mutex> l(g_pendMx); g_pending[g_now.name] = false; }
    }
    return false;
}
}  // namespace

bool gpuHelperSpawn(const std::vector<std::string>& args) {
    g_exit = -1;
#ifdef _WIN32
    wchar_t self[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, self, static_cast<DWORD>(sizeof self / sizeof self[0]));
    if (n == 0 || n >= sizeof self / sizeof self[0]) return false;
    std::wstring cmd = quoted(self);
    for (const std::string& a : args) cmd += L" " + quoted(widen(a));
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> line(cmd.begin(), cmd.end());
    line.push_back(L'\0');
    // no handles inherited, no window, no error boxes: a driver's crash ends the helper alone
    if (!CreateProcessW(self, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_DEFAULT_ERROR_MODE, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    g_proc = pi.hProcess;
    return true;
#else
    char self[4096];
    const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) return false;
    self[n] = 0;
    std::vector<std::string> keep = args;
    std::vector<char*> av;
    av.push_back(self);
    for (std::string& a : keep) av.push_back(&a[0]);
    av.push_back(nullptr);
    const pid_t p = fork();
    if (p < 0) return false;
    if (p == 0) {
        for (int fd = 3; fd < 1024; fd++) close(fd);   // (no handles inherited)
        execv(self, av.data());
        _exit(127);
    }
    g_pid = p;
    return true;
#endif
}

long long gpuHelperExitCode() {
#ifdef _WIN32
    if (!g_proc) return g_exit;
    if (WaitForSingleObject(g_proc, 0) != WAIT_OBJECT_0) return -1;
    DWORD c = 0;
    GetExitCodeProcess(g_proc, &c);
    CloseHandle(g_proc);
    g_proc = nullptr;
    g_exit = static_cast<long long>(c);   // (unsigned: a crash's 0xC0000005 is not negative, so it is not taken for "still running")
    return g_exit;
#else
    if (g_pid < 0) return g_exit;
    int st = 0;
    const pid_t r = waitpid(g_pid, &st, WNOHANG);
    if (r == 0) return -1;
    g_pid = -1;
    g_exit = r < 0 ? 255 : WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    return g_exit;
#endif
}

static void gpuHelperKill() {                                // ends the running helper (TerminateProcess / SIGKILL) and reaps it; g_exit is its code
#ifdef _WIN32
    if (!g_proc) return;
    TerminateProcess(g_proc, 1);
    WaitForSingleObject(g_proc, 5000);
    DWORD c = 1;
    GetExitCodeProcess(g_proc, &c);
    CloseHandle(g_proc);
    g_proc = nullptr;
    g_exit = static_cast<long long>(c);
#else
    if (g_pid < 0) return;
    kill(g_pid, SIGKILL);
    int st = 0;
    waitpid(g_pid, &st, 0);
    g_pid = -1;
    g_exit = 137;
#endif
}

void gpuHelperQueue(const std::vector<std::pair<std::string, GpuGuard*>>& programs, const std::string& folder, const std::string& device, const std::string& driver) {
    g_folder = folder; g_device = device; g_driver = driver;
    for (const auto& [name, g] : programs) {
        g_queue.push_back({name, g, false});
        { std::lock_guard<std::mutex> l(g_pendMx); g_pending[name] = true; }
        if (g) g->setHelper(name);
    }
}

void gpuHelperVariants(GpuGuard* lightpaths, const std::string& folder, const std::string& device, const std::string& driver) {
    g_folder = folder; g_device = device; g_driver = driver;
    const std::string head = "driver " + device + " / " + driver;
    const std::string kept = readAll(variantsFile());
    const bool same = kept.rfind(head + "\n", 0) == 0;
    std::vector<const char*> todo;                          // 0.68.1: done for a driver only when all five variants have a line (a file with the driver line and "math" alone tries the rest)
    for (const char* v : {"math", "step", "edge", "ray", "short"})
        if (!same || kept.find(std::string("\nvariant ") + v + ":") == std::string::npos) todo.push_back(v);
    if (todo.empty()) {                                      // tried with this driver already: its lines again in the log
        if (lightpaths) lightpaths->log("the helper's detective work was done with this driver already (" + variantsFile() + ")");
        return;
    }
    if (!same) std::ofstream(variantsFile(), std::ios::trunc | std::ios::binary) << head << "\n";
    for (const char* v : todo) g_queue.push_back({v, lightpaths, true});
}

// 0.119.0: the Collider's helper too. kColliderCS (0.118.0) is the largest compute shader: on the software driver (llvmpipe) its pipeline took 3.3 s and its first
// small run 14.9 s (the driver compiles the shader's machine code at the first dispatch, about 10 s); GitHub's runner passed 30 s and switched it off (0.118.0's
// check_shell.py gpuhelper_two). The same reason as the lens and the sky: a compile still at work on a slow PC is not a hung helper.
double gpuHelperLimitSeconds(const std::string& name) { return name == "lens" || name == "sky" || name == "collider" ? 180.0 : 30.0; }

bool HelperMergeGate::pump(long finished, const std::function<bool()>& merge) {
    if (finished == merged) return true;                 // (idle frames: nothing new to merge)
    if (merge && !merge()) return false;                 // the cache is busy: again at the next pump
    merged = finished;
    return true;
}

bool gpuHelperPump() {
    const long before = g_finished;
    if (g_running) {
        const long long c = gpuHelperExitCode();
        if (c >= 0) { g_running = false; finish(); }
        else if (std::chrono::duration<double>(std::chrono::steady_clock::now() - g_started).count() > helperLimitSeconds(g_now.name)) {
            gpuHelperKill();
            g_running = false; g_hung = true; finish();      // 0.68.1: the next helper starts below
        }
    }
    // 0.110.2: the helpers' cache merged before the finished program counts as finished (a worker waiting in its guard's begin then makes its pipeline
    // from the merged cache: native/docs/hardware/pc_0.110.0.md, the 16.8 s made twice); no new helper starts until then
    if (!g_gate.pump(g_finished, g_merge)) return g_finished != before;
    if (!g_release.empty()) {
        std::lock_guard<std::mutex> l(g_pendMx);
        for (const std::string& n : g_release) g_pending[n] = false;
        g_release.clear();
    }
    if (!g_running) startNext();
    return g_finished != before;
}

bool gpuHelperPending(const std::string& name) { std::lock_guard<std::mutex> l(g_pendMx); const auto it = g_pending.find(name); return it != g_pending.end() && it->second; }
bool gpuHelperBusy() { return g_running || !g_queue.empty(); }
void gpuHelperPrefer(const std::string& name) {   // 0.68.0: a program its lab asks for now goes first (its guard's hold() said no: it waits for it)
    // 0.110.2: behind the shown lab's own (gpuHelperPreferList), unless it is one of them: another lab's guard asking at the start (the Collider's) no
    // longer moves its helper ahead of the Black Hole Lab's lens and sky
    const bool pinned = std::find(g_first.begin(), g_first.end(), name) != g_first.end();
    for (std::size_t i = 0; i < g_queue.size(); i++)
        if (!g_queue[i].variant && g_queue[i].name == name) {
            const Job j = g_queue[i];
            g_queue.erase(g_queue.begin() + static_cast<std::ptrdiff_t>(i));
            std::size_t at = 0;
            if (!pinned) while (at < g_queue.size() && !g_queue[at].variant && std::find(g_first.begin(), g_first.end(), g_queue[at].name) != g_first.end()) at++;
            g_queue.insert(g_queue.begin() + static_cast<std::ptrdiff_t>(at), j);
            return;
        }
}
void gpuHelperStop() { g_queue.clear(); g_release.clear(); g_first.clear(); g_merge = nullptr; if (g_running) { gpuHelperKill(); g_running = false; } if (!g_folder.empty()) std::remove(resultFile().c_str());   // 0.68.1: no helper outlives the app
    std::lock_guard<std::mutex> l(g_pendMx); for (auto& [name, on] : g_pending) on = false; }
std::string gpuHelperCacheFile(const std::string& folder) { return folder + "vulkan-pipeline-cache-helper.bin"; }
long gpuHelperFinishedCount() { return g_finished; }
void gpuHelperPreferList(const std::vector<std::string>& names) {
    g_first = names;
    for (auto it = names.rbegin(); it != names.rend(); ++it) gpuHelperPrefer(*it);   // (the last first: the first name ends at the front)
}
std::vector<std::string> gpuHelperQueued() {
    std::vector<std::string> v;
    for (const Job& j : g_queue) v.push_back(j.name);
    return v;
}
void gpuHelperOnFinished(std::function<bool()> merge) { g_merge = std::move(merge); }
std::vector<std::string> gpuHelperBlackHolePipelines(const std::string& name) {
    if (name == "lens") return {"kLensFS", "kKerrFS"};
    if (name == "sky") return {"kKerrSkyTinyFS", "elliptic", "kKerrSkyFS"};
    return {};
}

}  // namespace app
