// 0.103.0: a value made on a thread of its own for a key, asked for by the frame's thread each frame without waiting.
// get() returns the value once it has been made for that key. Until then it returns null and, if no job is running, starts one for that key.
// A job for an older key runs to its end (it is not cancelled) and its value is kept until the next job starts.
// First use: the glare's tables on the GPU path (render/vk_blackhole.cpp glareOnCard). Making them took 40 to 67 ms on the frame's thread on the
// owner's PC each time the view's scale changed (blackhole.extreme at the 360 degree view, every new size in ui.resize_blackhole; REPORT 0.103.0).
#pragma once

#include <atomic>
#include <functional>
#include <thread>
#include <utility>

namespace render {

template <class Key, class Value>
class AsyncKeyed {
public:
    using Make = std::function<void(const Key&, Value&)>;
    AsyncKeyed() = default;
    AsyncKeyed(const AsyncKeyed&) = delete;
    AsyncKeyed& operator=(const AsyncKeyed&) = delete;
    ~AsyncKeyed() { join(); }
    // never waits (except to join a thread that has already finished)
    const Value* get(const Key& k, const Make& make) {
        poll();
        if (have_ && haveKey_ == k) return &val_;
        if (!busy_) {
            jobKey_ = k;
            have_ = false;
            done_ = false;
            busy_ = true;
            starts_++;
            th_ = std::thread([this, make] {
                Value v;
                make(jobKey_, v);
                val_ = std::move(v);
                done_.store(true);
            });
        }
        return nullptr;
    }
    bool busy() { poll(); return busy_; }
    long starts() const { return starts_; }                // jobs started (tests)
    void join() {                                          // waits for a running job (the owner's end)
        if (th_.joinable()) th_.join();
        if (busy_) { busy_ = false; have_ = true; haveKey_ = jobKey_; }
    }
private:
    void poll() { if (busy_ && done_.load()) join(); }
    std::thread th_;
    std::atomic<bool> done_{false};
    bool busy_ = false, have_ = false;
    long starts_ = 0;
    Key jobKey_{}, haveKey_{};
    Value val_{};
};

}  // namespace render
