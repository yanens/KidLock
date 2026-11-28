#pragma once
#include "../../common/platform/pipe.h"
#include <chrono>
#include <algorithm>
#include <cstdint>

namespace kidlock {
inline int64_t RenderNanoseconds() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
// Rendering targets: about 30 FPS while something moves, a low ambient rate for slow
// background motion, and static frames (redraw on change only) in Rest Mode and menus.
enum class FrameRate { Active, Ambient, Static };
inline FrameRate ChooseFrameRate(bool playing,bool busy) noexcept {
    if (!playing) return FrameRate::Static;
    return busy?FrameRate::Active:FrameRate::Ambient;
}
class FramePacer {
    int64_t next_=0;
    int64_t interval_=activeInterval;
public:
    static constexpr int64_t activeInterval=1000000000LL/30;
    static constexpr int64_t ambientInterval=1000000000LL/8;
    static constexpr int64_t idleWait=100000000LL;
    static constexpr int64_t interval=activeInterval;
    void Rate(FrameRate rate) noexcept {
        const int64_t wanted=rate==FrameRate::Ambient?ambientInterval:activeInterval;
        if (wanted!=interval_) { interval_=wanted; next_=0; }
    }
    int64_t current() const noexcept { return interval_; }
    bool Due(int64_t now) const noexcept { return now>=next_; }
    void Presented(int64_t now) noexcept {
        if (!next_) { next_=now+interval_; return; }
        next_+=interval_;
        if (next_<=now) next_=now+interval_; // Skip missed slots; never burst to catch up.
    }
    int64_t WaitNanoseconds(int64_t now,bool active) const noexcept {
        return active?std::max<int64_t>(1000,next_-now):idleWait;
    }
};
class FrameTimer {
    Handle timer_{CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_MODIFY_STATE|SYNCHRONIZE)};
public:
    FrameTimer() {
        if (!timer_.valid()) throw std::runtime_error("High-resolution frame timer unavailable.");
    }
    HANDLE get() const noexcept { return timer_.get(); }
    void Schedule(int64_t remainingNanoseconds) {
        LARGE_INTEGER due{};
        due.QuadPart=-std::max<int64_t>(1,(remainingNanoseconds+99)/100);
        if (!SetWaitableTimerEx(timer_.get(),&due,0,nullptr,nullptr,nullptr,0))
            throw std::runtime_error("Frame timer scheduling failed.");
    }
    ~FrameTimer() { CancelWaitableTimer(timer_.get()); }
};
}
