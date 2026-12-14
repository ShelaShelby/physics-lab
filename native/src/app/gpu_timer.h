// The GPU timer of the benchmark, without any graphics calls in it, so it can be tested.
//  - QueryRing: a few query slots used in turn; results are collected oldest first, when they are ready.
//  - judgeGpuTimer: compares what the timer says for a known load with a clock, and says whether the timer can be trusted.
//  - the check of one scene's numbers.
#pragma once

#include <deque>
#include <string>
#include <vector>

namespace app {

// 0.124.0: the difference of two GPU timestamps with the counter's valid bits (VkQueueFamilyProperties::timestampValidBits): (b - a) & mask, so a counter
// that wrapped between them still gives the right count (0.63.0-0.123.0 threw such a pair away: "rb >= ra"). validBits 0 or 64: the whole 64 bits.
inline unsigned long long benchTimestampDelta(unsigned long long a, unsigned long long b, unsigned validBits) {
    const unsigned long long mask = (validBits == 0 || validBits >= 64) ? ~0ULL : ((1ULL << validBits) - 1ULL);
    return (b - a) & mask;
}

class QueryRing {
public:
    explicit QueryRing(int slots) : busy_(slots, false) {}
    int slots() const { return int(busy_.size()); }
    // A slot for this frame's queries, or -1 when every slot still waits for its result (the frame is then not measured).
    int acquire() {
        for (int k = 0; k < slots(); k++) {
            const int s = (next_ + k) % slots();
            if (!busy_[s]) { next_ = (s + 1) % slots(); return s; }
        }
        return -1;
    }
    // The frame's queries were issued.
    void submitted(int slot) { busy_[slot] = true; order_.push_back(slot); }
    // Collects the finished results oldest first; stops at the first one that is not ready yet (the GPU finishes in order).
    // ready(slot) -> bool; read(slot) -> a result; each result is added to `out`.
    template <class Ready, class Read, class T>
    void collect(Ready ready, Read read, std::vector<T>& out) {
        while (!order_.empty() && ready(order_.front())) {
            const int s = order_.front();
            order_.pop_front();
            busy_[s] = false;
            out.push_back(read(s));
        }
    }
    int waiting() const { return int(order_.size()); }
    void reset() { std::fill(busy_.begin(), busy_.end(), false); order_.clear(); next_ = 0; }

private:
    std::vector<bool> busy_;
    std::deque<int> order_;
    int next_ = 0;
};

// The self-check: one known load (many big see-through rectangles) is drawn a few times; `queryMs` is what GL_TIME_ELAPSED says for it
// and `wallMs` is what a clock says from the start of the drawing until glFinish() returned (the GPU has really finished).
struct GpuVerdict {
    bool reliable = false;
    std::string why;             // for the result text: why the timer cannot be trusted, or how well it agreed
};
constexpr double kGpuCheckMinWallMs = 0.5;      // a load shorter than this tells nothing
// 0.124.0: 75 % to 115 % (0.63.0-0.123.0: 60 % to 130 %): the new load is a plain buffer fill of at least 4 ms, so the clock adds little to it
constexpr double kGpuCheckLow = 0.75, kGpuCheckHigh = 1.15;   // the timer must say 75 % to 115 % of the clock's time
GpuVerdict judgeGpuTimer(double queryMs, double wallMs);

// One scene's GPU numbers: how many of its frames got a result, and whether the average is believable next to the frame time.
// (The span, first to last GPU command, can never be shorter than the busy time inside it.)
// Returns "" when the numbers are fine, else the reason why they are not reliable.
std::string gpuSceneProblem(int framesCounted, int gpuSamples, double gpuAvgMs, double gpuSpanAvgMs, double frameAvgMs);

}  // namespace app
