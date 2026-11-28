#pragma once
#include "../../common/protocol/protocol.h"
#include <array>
#include <algorithm>

namespace kidlock {
inline void CoalesceMove(Input& target,bool& pending,const Input& incoming) noexcept {
    Input event=incoming;
    if (pending && event.coordinateMode==1 && target.coordinateMode==1) {
        event.x=static_cast<int32_t>(std::clamp(int64_t(event.x)+target.x,
            int64_t(-1000000),int64_t(1000000)));
        event.y=static_cast<int32_t>(std::clamp(int64_t(event.y)+target.y,
            int64_t(-1000000),int64_t(1000000)));
    }
    target=event; pending=true;
}
enum class State { Idle, Preparing, Armed, Disarming, Faulted };
class Lifecycle {
    State state_ = State::Idle;
    uint64_t last_ = 0, current_ = 0;
public:
    State state() const noexcept { return state_; }
    uint64_t activation() const noexcept { return current_; }
    bool Prepare(uint64_t id) noexcept {
        if (state_ != State::Idle || id == 0 || id <= last_) return false;
        state_ = State::Preparing;
        current_ = last_ = id;
        return true;
    }
    bool Arm(uint64_t id) noexcept {
        if (state_ != State::Preparing || id != current_) return false;
        state_ = State::Armed;
        return true;
    }
    void BeginDisarm() noexcept {
        if (state_ != State::Idle) state_ = State::Disarming;
    }
    void Fault() noexcept { state_ = State::Faulted; }
    void Reset() noexcept { state_ = State::Idle; current_ = 0; }
};
inline bool KeyMessage(WPARAM message) noexcept {
    return message == WM_KEYDOWN || message == WM_KEYUP ||
           message == WM_SYSKEYDOWN || message == WM_SYSKEYUP;
}
inline DWORD NormalizeKey(DWORD vk, DWORD scan, DWORD flags) noexcept {
    if (vk == VK_CONTROL) return flags & LLKHF_EXTENDED ? VK_RCONTROL : VK_LCONTROL;
    if (vk == VK_MENU) return flags & LLKHF_EXTENDED ? VK_RMENU : VK_LMENU;
    if (vk == VK_SHIFT) return scan == 0x36 ? VK_RSHIFT : VK_LSHIFT;
    return vk;
}
inline bool SuppressKey(int code, WPARAM message, bool armed) noexcept {
    return code == HC_ACTION && armed && KeyMessage(message);
}
inline bool MouseMessage(WPARAM message) noexcept {
    switch (message) {
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_MBUTTONDOWN: case WM_MBUTTONUP:
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        return true;
    default: return false;
    }
}
class PhysicalKeys {
    // Only physical scan-code events update state; logical toggles are not queried.
    std::array<bool, 256> down_{};
    uint64_t holdStart_ = 0;
    bool holding_ = false;
public:
    bool Update(DWORD vk, DWORD scan, DWORD flags, bool down) noexcept {
        if (!scan || flags & (LLKHF_INJECTED | LLKHF_LOWER_IL_INJECTED)) return false;
        vk = NormalizeKey(vk, scan, flags);
        if (vk >= down_.size()) return false;
        const bool repeat = down && down_[vk];
        down_[vk] = down;
        if (!Chord()) holding_ = false;
        return repeat;
    }
    bool Chord() const noexcept {
        return (down_[VK_LCONTROL] || down_[VK_RCONTROL]) &&
               (down_[VK_LSHIFT] || down_[VK_RSHIFT]) && down_[VK_F12];
    }
    uint32_t Modifiers() const noexcept {
        return ((down_[VK_LCONTROL] || down_[VK_RCONTROL]) ? 1u : 0u) |
               ((down_[VK_LSHIFT] || down_[VK_RSHIFT]) ? 2u : 0u) |
               ((down_[VK_LMENU] || down_[VK_RMENU]) ? 4u : 0u);
    }
    uint64_t HoldDeadline(uint64_t now) noexcept {
        if (!Chord()) { holding_ = false; return 0; }
        if (!holding_) { holdStart_ = now; holding_ = true; }
        return holdStart_ + timing::keyboardEmergencyHoldMs;
    }
    bool Emergency(uint64_t now) noexcept {
        const auto due = HoldDeadline(now); return due != 0 && now >= due;
    }
    void Reset() noexcept { down_.fill(false); holding_ = false; }
};
// Mouse emergency gesture: physical left AND right buttons held together for five
// seconds. Injected input never changes the state. Releasing either button cancels.
class PhysicalButtons {
    bool left_ = false, right_ = false, holding_ = false;
    uint64_t holdStart_ = 0;
public:
    static bool Injected(DWORD flags) noexcept {
        return (flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) != 0;
    }
    // Returns true when the message is a left/right button transition that was applied.
    bool Update(WPARAM message, DWORD flags) noexcept {
        if (Injected(flags)) return false;
        switch (message) {
        case WM_LBUTTONDOWN: left_ = true; break;
        case WM_LBUTTONUP: left_ = false; break;
        case WM_RBUTTONDOWN: right_ = true; break;
        case WM_RBUTTONUP: right_ = false; break;
        default: return false;
        }
        if (!Both()) holding_ = false;
        return true;
    }
    bool Both() const noexcept { return left_ && right_; }
    uint64_t HoldDeadline(uint64_t now) noexcept {
        if (!Both()) { holding_ = false; return 0; }
        if (!holding_) { holdStart_ = now; holding_ = true; }
        return holdStart_ + timing::mouseEmergencyHoldMs;
    }
    bool Emergency(uint64_t now) noexcept {
        const auto due = HoldDeadline(now); return due != 0 && now >= due;
    }
    void Reset() noexcept { left_ = right_ = holding_ = false; holdStart_ = 0; }
};
// Complete native decisions of the two hook callbacks. Default deny: while armed, every
// keyboard message (Windows logo keys, Alt, Menu, function and media keys included) is
// suppressed; nothing is suppressed before arming, after recovery or past the deadline.
struct HookState {
    bool active = false;
    uint32_t mode = 0;
    bool recoveryPending = false;
    uint64_t now = 0, deadline = 0;
    bool Armed() const noexcept { return active && !recoveryPending && now < deadline; }
};
inline bool KeyboardDecision(int code, WPARAM message, const HookState& state) noexcept {
    return SuppressKey(code, message, state.Armed() && HasKeyboard(state.mode));
}
// Cosmetic forwarding: only first key presses reach the scene. Key-ups and auto-repeat are
// still suppressed (the native decision above is unchanged) but are not queued, so held
// keys cannot fill the bounded event queue or delay later feedback.
constexpr bool ForwardKey(bool down, bool repeat) noexcept { return down && !repeat; }
// Packets sent per 10 ms pump tick while the pipe accepts writes synchronously. Controls
// always go first; this only bounds how much cosmetic input one tick may deliver.
inline constexpr int packetsPerTick = 8;
inline bool MouseDecision(int code, WPARAM message, const HookState& state) noexcept {
    return code == HC_ACTION && state.Armed() && HasMouse(state.mode) && MouseMessage(message);
}
// Absolute Raw Input (tablets, remote sessions) arrives as 0..65535 normalized to the
// primary monitor or the whole virtual desktop. The host is per-monitor-v2 aware so the
// rectangle is in physical pixels; negative origins are normal for left/upper monitors.
inline POINT MapAbsolute(LONG x, LONG y, const RECT& desktop) noexcept {
    const auto map = [](LONG value, LONG origin, LONG extent) {
        const int64_t span = std::max<int64_t>(0, int64_t(extent) - 1);
        return static_cast<LONG>(origin + int64_t(std::clamp(value, 0L, 65535L)) * span / 65535);
    };
    return { map(x, desktop.left, desktop.right - desktop.left),
             map(y, desktop.top, desktop.bottom - desktop.top) };
}
// Device-change handling. Removal resets stale held-key/button state. If the device
// inventory cannot be read, or no device remains that can perform an emergency gesture
// in this mode, input is restored.
struct DeviceCounts { unsigned keyboards = 0, mice = 0; bool valid = false; };
enum class DeviceAction { Continue, ResetState, Recover };
inline DeviceAction ClassifyDevices(const DeviceCounts& counts, bool removal, uint32_t mode) noexcept {
    if (!counts.valid) return DeviceAction::Recover;
    const bool keyboardEmergency = counts.keyboards > 0;
    const bool mouseEmergency = HasMouse(mode) && counts.mice > 0;
    if (!keyboardEmergency && !mouseEmergency) return DeviceAction::Recover;
    return removal ? DeviceAction::ResetState : DeviceAction::Continue;
}
inline Reason Recovery(uint64_t now, uint64_t deadline, uint64_t heartbeat,
                       bool parentAlive, bool emergency, bool mouseEmergency = false) noexcept {
    if (!parentAlive) return Reason::ParentLost;
    if (now >= deadline) return Reason::Deadline;
    if (now - heartbeat >= timing::heartbeatTimeoutMs) return Reason::HeartbeatLost;
    if (emergency) return Reason::Emergency;
    if (mouseEmergency) return Reason::EmergencyMouse;
    return Reason::None;
}
template<class T, size_t N> class Queue {
    std::array<T,N> data_{};
    size_t first_ = 0, count_ = 0;
public:
    bool Push(const T& value) noexcept {
        if (count_ == N) return false;
        data_[(first_ + count_) % N] = value;
        ++count_;
        return true;
    }
    bool Pop(T& value) noexcept {
        if (!count_) return false;
        value = data_[first_];
        first_ = (first_ + 1) % N;
        --count_;
        return true;
    }
    void Clear() noexcept { first_ = count_ = 0; }
    size_t size() const noexcept { return count_; }
};
}