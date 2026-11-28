#pragma once
#include <windows.h>

// Probe-only classification, not a production input abstraction.
namespace probe {
constexpr bool IsWindowsKey(DWORD vk) noexcept {
    return vk == VK_LWIN || vk == VK_RWIN;
}
constexpr bool IsKeyMessage(WPARAM message) noexcept {
    return message == WM_KEYDOWN || message == WM_KEYUP ||
           message == WM_SYSKEYDOWN || message == WM_SYSKEYUP;
}
constexpr bool ShouldSuppress(int code, WPARAM message, DWORD vk,
                              bool armed, bool suppress) noexcept {
    return code == HC_ACTION && armed && suppress &&
           IsWindowsKey(vk) && IsKeyMessage(message);
}
}