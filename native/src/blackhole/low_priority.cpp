#include "blackhole/low_priority.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace blackhole {

namespace {
thread_local bool tLow = false;
}

void lowerThisThread() {
    if (tLow) return;
    tLow = true;
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 5);    // (Linux: the nice value belongs to the thread)
#endif
}

bool thisThreadLow() { return tLow; }

// 0.125.0: the threads are kept. Until 0.124.0 each call started and joined its own (the stars' images at every new view: kerr_all_light's lag).
// Two pools, one per priority (a lowered caller gets lowered helpers, as before). A call is a task: its caller works on it too, and the pool's idle
// threads join it. The caller takes the task off the list when its own loop ends, then waits only for the helpers that joined. So a job may call
// parallelFor itself (its caller works through the inner task alone if every helper is busy) and nothing waits for a thread that never comes.
namespace {
struct PoolTask {
    int n = 0, maxHelpers = 0, helpers = 0, chunk = 1;
    const std::function<void(int)>* job = nullptr;
    std::atomic<int> next{0};
};
class Pool {
public:
    explicit Pool(bool low) : low_(low) {}
    ~Pool() {
        {   std::lock_guard<std::mutex> g(mx_);
            stop_ = true; }
        cv_.notify_all();
        for (std::thread& t : threads_) if (t.joinable()) t.join();
    }
    void run(int n, const std::function<void(int)>& job, int helpers) {
        PoolTask task;
        task.n = n; task.job = &job; task.maxHelpers = helpers;
        task.chunk = std::max(1, n / (4 * (helpers + 1)));                // 0.126.0: about four pieces a thread (see work)
        {   std::lock_guard<std::mutex> g(mx_);
            while (static_cast<int>(threads_.size()) < helpers) threads_.emplace_back([this] { loop(); });
            tasks_.push_back(&task); }
        cv_.notify_all();
        work(task);
        std::unique_lock<std::mutex> g(mx_);
        tasks_.erase(std::find(tasks_.begin(), tasks_.end(), &task));    // (no helper joins it from here on)
        doneCv_.wait(g, [&task] { return task.helpers == 0; });
    }
private:
    // 0.126.0: a thread takes the next chunk of indices at a time (until 0.125.0 one index: every step of a fast job contended for the shared counter's
    // cache line, worst on a loaded 4-CPU build machine). Each index is still run exactly once. Chunks of n / (4 threads) keep the load balanced.
    static void work(PoolTask& t) {
        for (int k0 = t.next.fetch_add(t.chunk); k0 < t.n; k0 = t.next.fetch_add(t.chunk)) {
            const int k1 = std::min(t.n, k0 + t.chunk);
            for (int k = k0; k < k1; k++) (*t.job)(k);
        }
    }
    void loop() {
        if (low_) lowerThisThread();
        std::unique_lock<std::mutex> g(mx_);
        for (;;) {
            PoolTask* t = nullptr;
            cv_.wait(g, [&] {
                if (stop_) return true;
                for (PoolTask* q : tasks_) if (q->helpers < q->maxHelpers && q->next.load() < q->n) { t = q; return true; }
                return false;
            });
            if (stop_) return;
            t->helpers++;
            g.unlock();
            work(*t);
            g.lock();
            t->helpers--;
            if (t->helpers == 0) doneCv_.notify_all();
        }
    }
    const bool low_;
    std::mutex mx_;
    std::condition_variable cv_, doneCv_;
    std::vector<PoolTask*> tasks_;
    std::vector<std::thread> threads_;
    bool stop_ = false;
};
}  // namespace

void parallelFor(int n, const std::function<void(int)>& job, int threads) {
    if (n <= 0) return;
    const int hw = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    const int nth = std::min(n, threads > 0 ? threads : std::min(tLow ? std::max(1, hw - 1) : hw, 16));   // (below normal: one core left for the frame)
    if (nth <= 1) { for (int k = 0; k < n; k++) job(k); return; }
    static Pool normal(false), low(true);                                  // (made on first use; joined at exit)
    (tLow ? low : normal).run(n, job, nth - 1);
}

}  // namespace blackhole
