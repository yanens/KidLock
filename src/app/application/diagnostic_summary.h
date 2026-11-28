#pragma once
#include "settings.h"
#include "manual_results.h"
#include "../../common/protocol/protocol.h"
#include <string>
#include <sstream>
#include <vector>

namespace kidlock {
// Compact, copyable technical summary for problem reports. English only (diagnostic text).
// It contains configuration and recovery states, never typed input, pointer paths, play
// behaviour, the PIN or any personal data.
inline const wchar_t* ReasonName(uint32_t reason) noexcept {
    static constexpr const wchar_t* names[]={L"none",L"parent request",L"safety deadline",
        L"keyboard emergency",L"parent process lost",L"heartbeat lost",L"IPC lost",L"protocol error",
        L"hook failure",L"held input at start",L"shutdown",L"mouse emergency",L"device change"};
    return reason<std::size(names)?names[reason]:L"unknown";
}
// Last session end from the bounded timings.csv text (reason is the third column).
inline std::wstring LastSessionEnd(const std::string& timings) {
    std::istringstream input(timings);
    std::string line,last;
    while (std::getline(input,line)) if (!line.empty() && line[0]>='0' && line[0]<='9') last=line;
    if (last.empty()) return L"no armed session recorded";
    std::vector<std::string> fields; std::stringstream row(last); std::string field;
    while (std::getline(row,field,',')) fields.push_back(field);
    if (fields.size()<3 || fields[2].empty() || fields[2].size()>3) return L"unknown";
    for (const char c:fields[2]) if (c<'0' || c>'9') return L"unknown";
    return ReasonName(static_cast<uint32_t>(std::stoul(fields[2])));
}
// Build identifier line from a packaged BUILD_INFO.txt, if one exists.
inline std::wstring BuildIdentifier(const std::string& buildInfo) {
    constexpr std::string_view key="Build identifier: ";
    const auto at=buildInfo.find(key);
    if (at==std::string::npos) return L"development build (no BUILD_INFO.txt)";
    std::wstring value;
    for (size_t i=at+key.size();i<buildInfo.size() && buildInfo[i]!='\r' && buildInfo[i]!='\n' && value.size()<64;++i) {
        const char c=buildInfo[i];
        if ((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F')) value+=static_cast<wchar_t>(c);
        else return L"unknown";
    }
    return value.empty()?L"unknown":value;
}
struct DiagnosticInfo {
    std::wstring version,classification,buildId,windows,lastEnd;
    unsigned monitors=0;
    double workingSetMiB=0;
};
inline std::wstring DiagnosticSummary(const DiagnosticInfo& info,const Settings& settings,const GateStatus& gate) {
    static constexpr const wchar_t* scenes[]={L"Balloon Garden",L"Animal Forest",L"Ocean World"};
    static constexpr const wchar_t* intensities[]={L"Gentle",L"Normal",L"Lively"};
    static constexpr const wchar_t* ages[]={L"Baby",L"Toddler",L"Explorer"};
    static constexpr const wchar_t* displays[]={L"primary",L"selected",L"all"};
    std::wostringstream out;
    out<<L"KidLock "<<info.version<<L" - "<<info.classification<<L"\r\n"
       <<L"Build: "<<info.buildId<<L"\r\n"
       <<L"Safety revision: "<<safetyRevision<<L"; IPC protocol: "<<protocolVersion<<L"\r\n"
       <<L"Windows: "<<info.windows<<L"\r\n"
       <<L"Critical recovery checks recorded as passed: "<<gate.passed<<L" of "<<gate.required<<L"\r\n"
       <<L"Last session end: "<<info.lastEnd<<L"\r\n"
       <<L"Scene: "<<scenes[std::min(settings.scene,2u)]<<L"; intensity: "<<intensities[std::min(settings.intensity,2u)]
       <<L"; age profile: "<<ages[std::min(settings.ageProfile,2u)]<<L"; duration: "<<settings.durationSeconds<<L" s\r\n"
       <<L"Displays: "<<info.monitors<<L" ("<<displays[std::min(settings.display,2u)]<<L" mode)\r\n"
       <<L"Pointer: "<<(settings.pointer?L"visible":L"hidden")<<L", style "<<settings.pointerStyle<<L", size "<<settings.pointerSize<<L"\r\n"
       <<L"Sound: "<<(settings.sound?L"on":L"off")<<L", volume "<<std::min(settings.volume,100u)<<L"%"<<(settings.mute?L", muted":L"")<<L"\r\n"
       <<L"PIN enabled: "<<(settings.pinEnabled?L"yes":L"no")<<L"\r\n";
    out.setf(std::ios::fixed); out.precision(1);
    out<<L"App working set: "<<info.workingSetMiB<<L" MiB\r\n"
       <<L"Emergency: Ctrl+Shift+F12 held 2 s; left+right mouse buttons held 5 s\r\n"
       <<L"No typed input, pointer movement, play history or PIN data is included.";
    return out.str();
}
}
