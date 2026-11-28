#pragma once
#include <windows.h>

namespace kidlock {
// Private window messages posted to the parent window by secondary windows.
constexpr UINT settingsChangedMessage=WM_APP+42;
constexpr UINT showResultsMessage=WM_APP+43;
constexpr UINT safetyCheckMessage=WM_APP+44;   // Open the Safety Check window
constexpr UINT trayMessage=WM_APP+45;
constexpr UINT resultsChangedMessage=WM_APP+46;
constexpr UINT runSafetyTestMessage=WM_APP+47;  // Start the supervised 15-second test
}
