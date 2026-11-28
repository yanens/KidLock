#include "policy.h"
#include <iostream>
int main() {
    int failures = 0;
    const auto check = [&](bool value) { if (!value) ++failures; };
    for (const DWORD vk : {DWORD(VK_LWIN), DWORD(VK_RWIN)}) {
        for (const WPARAM message : {WPARAM(WM_KEYDOWN), WPARAM(WM_KEYUP),
                                    WPARAM(WM_SYSKEYDOWN), WPARAM(WM_SYSKEYUP)}) {
            check(probe::ShouldSuppress(HC_ACTION, message, vk, true, true));
            check(!probe::ShouldSuppress(-1, message, vk, true, true));
            check(!probe::ShouldSuppress(HC_ACTION, message, vk, false, true));
            check(!probe::ShouldSuppress(HC_ACTION, message, vk, true, false));
        }
    }
    check(!probe::ShouldSuppress(HC_ACTION, WM_KEYDOWN, 'A', true, true));
    check(!probe::ShouldSuppress(HC_ACTION, WM_KEYDOWN, VK_MENU, true, true));
    check(!probe::ShouldSuppress(HC_ACTION, WM_NULL, VK_LWIN, true, true));
    check(!probe::ShouldSuppress(HC_NOREMOVE, WM_KEYDOWN, VK_LWIN, true, true));
    if (failures) std::cerr << failures << " failed policy checks\n";
    return failures ? 1 : 0;
}