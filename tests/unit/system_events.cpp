#include "../../src/app/application/system_events.h"
#include <iostream>
using namespace kidlock;
int main() {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    check(ClassifyPower(PBT_APMPOWERSTATUSCHANGE)==SystemAction::Ignore,"AC/battery change ignored");
    check(ClassifyPower(PBT_POWERSETTINGCHANGE)==SystemAction::Ignore,"power setting ignored");
    check(ClassifyPower(PBT_APMSUSPEND)==SystemAction::Recover,"suspend/hibernate recovers");
    check(ClassifyPower(PBT_APMRESUMESUSPEND)==SystemAction::Recover,"resume recovers");
    check(ClassifyPower(PBT_APMRESUMEAUTOMATIC)==SystemAction::Recover,"automatic resume recovers");
    check(ClassifyPower(0xBEEF)==SystemAction::Recover,"unknown power event recovers");
    for (const WPARAM event:{WPARAM(WTS_SESSION_LOCK),WPARAM(WTS_SESSION_UNLOCK),WPARAM(WTS_CONSOLE_DISCONNECT),
            WPARAM(WTS_REMOTE_DISCONNECT),WPARAM(WTS_SESSION_LOGOFF),WPARAM(WTS_CONSOLE_CONNECT),
            WPARAM(WTS_SESSION_REMOTE_CONTROL),WPARAM(0x7777)})
        check(ClassifySession(event)==SystemAction::Recover,"session notification recovers");
    check(ClassifyDeviceChange(DBT_DEVNODES_CHANGED)==SystemAction::Ignore,"generic device-tree change ignored");
    check(ClassifyDeviceChange(DBT_DEVICEARRIVAL)==SystemAction::Ignore,"device arrival ignored in the app");
    check(ClassifyDeviceChange(DBT_DEVICEREMOVECOMPLETE)==SystemAction::Ignore,"device removal ignored in the app");
    check(ClassifyDeviceChange(DBT_CONFIGCHANGED)==SystemAction::Recover,"docking change recovers");
    check(ClassifyDeviceChange(DBT_QUERYCHANGECONFIG)==SystemAction::Recover,"docking query recovers");
    check(ClassifyDeviceChange(0x4242)==SystemAction::Recover,"unknown device event recovers");
    if (failures) std::cerr<<failures<<" system event checks failed\n";
    return failures?1:0;
}
