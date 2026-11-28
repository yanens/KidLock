#pragma once
#include "../application/manual_results.h"
#include "strings.h"
#include <algorithm>
#include <string>

namespace kidlock {
// Shared wording for the unlimited-session gate and the two emergency methods.
inline std::wstring GateText(const GateStatus& gate,Language language) {
    wchar_t text[640]{};
    if (gate.open()) swprintf_s(text,Tr(Text::GateOpen,language),static_cast<unsigned>(gate.required));
    else swprintf_s(text,Tr(Text::GateClosed,language),static_cast<unsigned>(gate.passed),static_cast<unsigned>(gate.required));
    return text;
}
inline Text ManualStatusText(ManualStatus status) noexcept {
    switch (status) {
    case ManualStatus::Passed: return Text::StatusPassed;
    case ManualStatus::Failed: return Text::StatusFailed;
    case ManualStatus::Unavailable: return Text::StatusUnavailable;
    default: return Text::StatusPending;
    }
}
inline bool CriticalItem(size_t item) noexcept {
    return std::find(criticalItems.begin(),criticalItems.end(),item)!=criticalItems.end();
}
// Result text for one item: a result from an earlier safety revision is shown as such and
// never as a current pass.
inline std::wstring ResultText(const ManualResults& results,size_t item,Language language) {
    const auto& value=results.at(item);
    const wchar_t* status=Tr(ManualStatusText(value.status),language);
    if (value.status==ManualStatus::Pending || results.Current(item)) return status;
    wchar_t text[160]{};
    swprintf_s(text,Tr(Text::StatusEarlier,language),status);
    return text;
}
// Gate explanation plus the critical items still missing under the current revision.
inline std::wstring GateDetail(const ManualResults& results,Language language) {
    const auto gate=results.Gate();
    wchar_t head[256]{};
    swprintf_s(head,Tr(Text::ChecklistGateShort,language),static_cast<unsigned>(gate.passed),static_cast<unsigned>(gate.required));
    std::wstring text=head;
    std::wstring missing;
    for (const auto item:criticalItems)
        if (!(results.at(item).status==ManualStatus::Passed && results.Current(item))) {
            if (!missing.empty()) missing+=ResolveLanguage(language)==Language::English?L", ":L"、";
            missing+=AcceptanceName(item,language);
        }
    text+=L"\n";
    if (missing.empty()) text+=Tr(Text::ChecklistAllDone,language);
    else {
        wchar_t line[1024]{};
        swprintf_s(line,Tr(Text::ChecklistRemaining,language),missing.c_str());
        text+=line;
    }
    return text;
}
inline std::wstring EmergencyText(Language language) {
    return std::wstring(Tr(Text::EmergencyTitle,language))+L"\n"+Tr(Text::EmergencyKeyboard,language)+L"\n"+
        Tr(Text::EmergencyMouse,language);
}
}
