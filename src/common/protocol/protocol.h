#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
#include <type_traits>

namespace kidlock {
// IPC protocol version. Independent of the product version in kidlock_version.h.
// v4: Bounded policy, mouse emergency gesture and device-change recovery reasons.
constexpr uint32_t protocolVersion = 4;
using Session = std::array<unsigned char, 16>;
enum class Kind : uint32_t {
    Hello = 1, Ready, Prepare, Prepared, Arm, Armed, Disarm, Disarmed,
    Heartbeat, InputEvent, Fault, Shutdown
};
// Three timers are deliberately separate:
//  * interaction duration: display-thread PlaySession, ends play and enters Rest Mode;
//  * safety deadline: InputHost restores input on its own at this time (policy below);
//  * watchdog timeout: heartbeat loss in either direction ends the session.
namespace timing {
inline constexpr uint32_t heartbeatIntervalMs = 100;
inline constexpr uint32_t heartbeatTimeoutMs = 1000;
inline constexpr uint32_t readyTimeoutMs = 2000;
inline constexpr uint32_t prepareWindowMs = 3000;
inline constexpr uint32_t armDelayMs = 300;
inline constexpr uint32_t supervisedDurationMs = 15000;   // Safety Check
inline constexpr uint32_t supervisedMinimumMs = 1000, supervisedMaximumMs = 30000;
inline constexpr uint32_t restAllowanceMs = 5 * 60 * 1000;  // Rest Mode time before automatic restore
inline constexpr uint32_t boundedMinimumMs = 60 * 1000, boundedMaximumMs = 30 * 60 * 1000;
inline constexpr uint32_t parentBackstopMarginMs = 500;
inline constexpr uint32_t keyboardEmergencyHoldMs = 2000;  // Ctrl + Shift + F12
inline constexpr uint32_t mouseEmergencyHoldMs = 5000;     // left + right buttons
}
// Supervised: Safety Check, 1..30 s. Bounded: timed Child Mode while the physical
// acceptance gate is incomplete. Continuous: no host deadline (gate passed only).
enum class SessionPolicy : uint32_t { Supervised = 0, Continuous = 1, Bounded = 2 };
inline bool ValidArmPolicy(uint32_t policy,uint32_t durationMs) noexcept {
    switch (static_cast<SessionPolicy>(policy)) {
    case SessionPolicy::Supervised:
        return durationMs>=timing::supervisedMinimumMs && durationMs<=timing::supervisedMaximumMs;
    case SessionPolicy::Continuous: return durationMs==0;
    case SessionPolicy::Bounded:
        return durationMs>=timing::boundedMinimumMs && durationMs<=timing::boundedMaximumMs;
    default: return false;
    }
}
inline uint64_t SafetyDeadline(uint64_t now,SessionPolicy policy,uint32_t durationMs) noexcept {
    return policy==SessionPolicy::Continuous?UINT64_MAX:now+durationMs;
}
// Host safety deadline for a timed session under the Bounded policy.
inline uint32_t BoundedSafetyMs(uint32_t interactionSeconds) noexcept {
    const uint64_t value=uint64_t(interactionSeconds)*1000+timing::restAllowanceMs;
    return static_cast<uint32_t>(value>timing::boundedMaximumMs?timing::boundedMaximumMs:
        (value<timing::boundedMinimumMs?timing::boundedMinimumMs:value));
}
inline uint32_t ArmDurationMs(SessionPolicy policy,uint32_t boundedMs) noexcept {
    return policy==SessionPolicy::Supervised?timing::supervisedDurationMs:
        (policy==SessionPolicy::Bounded?boundedMs:0);
}
enum class Mode : uint32_t { Keyboard = 1, Mouse = 2, Combined = 3 };
inline bool HasKeyboard(uint32_t mode) noexcept { return (mode&static_cast<uint32_t>(Mode::Keyboard))!=0; }
inline bool HasMouse(uint32_t mode) noexcept { return (mode&static_cast<uint32_t>(Mode::Mouse))!=0; }
enum class Reason : uint32_t {
    None, Requested, Deadline, Emergency, ParentLost, HeartbeatLost,
    IpcLost, Protocol, HookFailure, HeldInput, Shutdown, EmergencyMouse, DeviceChange
};
inline bool IsEmergency(Reason reason) noexcept {
    return reason==Reason::Emergency || reason==Reason::EmergencyMouse;
}
// Reasons that end a session the way the parent or the safety design intended.
inline bool IsExpectedEnd(Reason reason) noexcept {
    return reason==Reason::Requested || reason==Reason::Deadline || IsEmergency(reason);
}
enum class InputType : uint32_t { Key, Move, Button, Wheel };
struct Input {
    InputType type{};
    uint32_t message{}, vk{}, scan{}, flags{}, modifiers{}, repeat{};
    int32_t x{}, y{}, wheel{};
    uint32_t button{}, coordinateMode{}; // 0 screen pixels, 1 relative counts
    uint64_t timeMs{};
};
struct Packet {
    uint32_t version = protocolVersion;
    uint32_t size = sizeof(Packet);
    Session session{};
    Kind kind = Kind::Hello;
    uint32_t mode = 0;
    uint64_t activation = 0;
    uint32_t durationMs = 0;
    Reason reason = Reason::None;
    Input input{};
};
static_assert(std::is_trivially_copyable_v<Packet>);
static_assert(sizeof(Input) == 56);
static_assert(sizeof(Packet) == 104);
inline bool Valid(const Packet& packet, const Session& session) noexcept {
    return packet.version == protocolVersion && packet.size == sizeof(Packet) &&
        packet.session == session &&
        packet.kind >= Kind::Hello && packet.kind <= Kind::Shutdown;
}
inline uint64_t Now() noexcept { return GetTickCount64(); }
}
