#pragma once
#include <windows.h>
#include <dbt.h>
#include <wtsapi32.h>

namespace kidlock {
// Classification of system notifications that reach the parent window during Child
// Mode. Recover ends the session and restores input; Ignore keeps it running. Unknown
// events always recover. Display topology is verified separately by the display thread,
// and keyboard/mouse arrival or removal is evaluated by InputHost.
enum class SystemAction { Ignore, Recover };

inline SystemAction ClassifyPower(WPARAM event) noexcept {
    switch (event) {
    case PBT_APMPOWERSTATUSCHANGE: // AC/battery or battery-level change
    case PBT_POWERSETTINGCHANGE:   // registered power-setting notifications
        return SystemAction::Ignore;
    case PBT_APMSUSPEND: case PBT_APMRESUMESUSPEND: case PBT_APMRESUMEAUTOMATIC:
    default:
        return SystemAction::Recover;
    }
}
// Every session notification (lock, unlock, logon/logoff, console or remote connect and
// disconnect, remote control, user switch) ends the session; none is ignored.
inline SystemAction ClassifySession(WPARAM) noexcept { return SystemAction::Recover; }

inline SystemAction ClassifyDeviceChange(WPARAM event) noexcept {
    switch (event) {
    case DBT_DEVNODES_CHANGED:      // generic device-tree change (USB storage, audio, ...)
    case DBT_DEVICEARRIVAL:
    case DBT_DEVICEREMOVEPENDING:
    case DBT_DEVICEREMOVECOMPLETE:
    case DBT_DEVICEQUERYREMOVE:
    case DBT_DEVICEQUERYREMOVEFAILED:
    case DBT_CUSTOMEVENT:
        return SystemAction::Ignore;
    case DBT_CONFIGCHANGED:         // docking or hardware-profile change
    case DBT_QUERYCHANGECONFIG:
    case DBT_CONFIGCHANGECANCELED:
    default:
        return SystemAction::Recover;
    }
}
}
