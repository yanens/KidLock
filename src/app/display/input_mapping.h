#pragma once
#include "../../common/protocol/protocol.h"
#include "../scenes/interaction.h"
#include <optional>

namespace kidlock {
// Converts bounded InputHost records into scene interactions on the display thread.
// Emergency handling never depends on this: it already happened inside InputHost before a
// record was forwarded. Everything here is cosmetic and may drop events freely.
namespace input_mapping {
// Key, click and wheel feedback older than this is stale and dropped; pointer positions are
// still applied because only the latest position matters.
constexpr uint64_t staleMs=250;

// Ctrl + Shift + F11 opens the parent menu. Checked before any queueing.
constexpr bool IsParentChord(const Input& event) noexcept {
    return event.type==InputType::Key && event.vk==VK_F11 &&
        (event.message==WM_KEYDOWN || event.message==WM_SYSKEYDOWN) && !event.repeat &&
        (event.modifiers&3)==3;
}
// Ctrl + Shift + Up / Down change KidLock's own volume by one step (+1 / -1); 0 otherwise.
// Only first presses count, so a held key changes the volume once.
constexpr int VolumeStep(const Input& event) noexcept {
    if (event.type!=InputType::Key || (event.message!=WM_KEYDOWN && event.message!=WM_SYSKEYDOWN) ||
        event.repeat || (event.modifiers&3)!=3) return 0;
    return event.vk==VK_UP?1:(event.vk==VK_DOWN?-1:0);
}
constexpr bool Stale(const Input& event,uint64_t now) noexcept {
    return event.timeMs!=0 && now>event.timeMs && now-event.timeMs>staleMs;
}
// Key press, primary/secondary click and wheel. Pointer moves are handled by the caller
// because they need monitor geometry. Auto-repeat, key-up and non-ordinary keys map to
// nothing, so holding a key never floods the scene.
inline std::optional<Interaction> ToInteraction(const Input& event,uint64_t now) noexcept {
    if (Stale(event,now)) return std::nullopt;
    switch (event.type) {
    case InputType::Key:
        if ((event.message==WM_KEYDOWN || event.message==WM_SYSKEYDOWN) && !event.repeat && OrdinaryKey(event.vk))
            return Interaction{InteractionKind::KeyPress};
        return std::nullopt;
    case InputType::Button:
        if (event.message==WM_LBUTTONDOWN) return Interaction{InteractionKind::PrimaryClick};
        if (event.message==WM_RBUTTONDOWN) return Interaction{InteractionKind::SecondaryClick};
        return std::nullopt;
    case InputType::Wheel:
        if (event.wheel) { Interaction wheel{InteractionKind::Wheel}; wheel.delta=event.wheel; return wheel; }
        return std::nullopt;
    default: return std::nullopt;
    }
}
}
}
