#pragma once
#include "../../common/platform/files.h"
#include <filesystem>
#include <sstream>
#include <fstream>
#include <array>
#include <charconv>

namespace kidlock {
// Bump whenever emergency, timeout, watchdog, power/session/device or process-recovery
// behavior changes. Results recorded under an older revision remain visible but no
// longer count toward the acceptance gate, so they must be repeated.
// Revision 1: P0-P1.3. Revision 2: P1 (mouse gesture, Bounded policy, event classification).
// Revision 3: mouse emergency gesture removed; keyboard-only emergency and device rule.
constexpr uint32_t safetyRevision=3;
// Index order is persistent; new items are only appended.
constexpr std::array<const wchar_t*,24> acceptanceItems{
    L"Left Windows key",L"Right Windows key",L"Standalone Alt",L"Menu key",
    L"Ordinary keyboard",L"Ordinary mouse",L"Windows shortcuts",L"Virtual pointer",
    L"Emergency unlock",L"Automatic timeout",L"Normal input restoration",
    L"Repeated activation",L"Parent termination",L"InputHost termination",
    L"Parent unresponsive",L"InputHost unresponsive",L"Multiple monitors",
    L"Mixed DPI",L"Session lock",L"Suspend / resume",L"Display disconnection",
    L"Absolute pointing device",L"Additional buttons / horizontal wheel",
    L"Mouse emergency gesture (retired)"
};
// Critical physical recovery items. Unlimited Child Mode stays unavailable until each of
// these is recorded as Passed by the user under the current safety revision.
// Item 23 (the retired mouse emergency gesture) stays in the list but is never required.
constexpr std::array<size_t,9> criticalItems{8,9,10,12,13,14,15,18,19};
enum class ManualStatus : unsigned { Pending,Passed,Failed,Unavailable };
struct ManualResult { ManualStatus status=ManualStatus::Pending; uint64_t utc=0; uint32_t revision=0; };
struct GateStatus {
    size_t passed=0,required=criticalItems.size();
    bool open() const noexcept { return passed==required; }
};
class ManualResults {
    std::array<ManualResult,acceptanceItems.size()> results_{};
public:
    const ManualResult& at(size_t item) const { return results_.at(item); }
    bool Current(size_t item) const noexcept {
        return item<results_.size() && results_[item].revision==safetyRevision;
    }
    bool Record(size_t item,ManualStatus status,bool userConfirmed,uint64_t utc) noexcept {
        if (!userConfirmed || item>=results_.size() || status>ManualStatus::Unavailable ||
            (status!=ManualStatus::Pending && !utc)) return false;
        results_[item]=status==ManualStatus::Pending?ManualResult{}:ManualResult{status,utc,safetyRevision};
        return true;
    }
    GateStatus Gate() const noexcept {
        GateStatus gate;
        for (const auto item:criticalItems)
            if (results_[item].status==ManualStatus::Passed && Current(item)) ++gate.passed;
        return gate;
    }
    std::string Serialize() const {
        std::ostringstream output;
        output<<"KidLockAcceptance 2\n";
        for (size_t i=0;i<results_.size();++i)
            output<<i<<' '<<static_cast<unsigned>(results_[i].status)<<' '<<results_[i].utc
                  <<' '<<results_[i].revision<<'\n';
        return output.str();
    }
    // Schema 1 (23 items, no revision) migrates with revision 1: still visible, never
    // counted by the gate. The appended item starts pending.
    static ManualResults Parse(const std::string& text) {
        if (text.size()>4096) throw std::runtime_error("Acceptance file too large.");
        std::istringstream input(text);
        std::string header;
        if (!std::getline(input,header)) throw std::runtime_error("Missing acceptance version.");
        if (!header.empty() && header.back()=='\r') header.pop_back();
        const bool legacy=header=="KidLockAcceptance 1";
        if (!legacy && header!="KidLockAcceptance 2") throw std::runtime_error("Invalid acceptance version.");
        const auto number=[](const std::string& value) -> uint64_t {
            if (value.empty() || value[0]<'0' || value[0]>'9') throw std::runtime_error("Invalid number.");
            uint64_t parsed=0;
            const auto result=std::from_chars(value.data(),value.data()+value.size(),parsed);
            if (result.ec!=std::errc{} || result.ptr!=value.data()+value.size())
                throw std::runtime_error("Invalid number.");
            return parsed;
        };
        ManualResults result;
        const size_t count=legacy?23:acceptanceItems.size();
        std::array<bool,acceptanceItems.size()> seen{};
        for (size_t i=0;i<count;++i) {
            std::string indexText,statusText,utcText,revisionText;
            if (!(input>>indexText>>statusText>>utcText)) throw std::runtime_error("Incomplete result.");
            if (!legacy && !(input>>revisionText)) throw std::runtime_error("Incomplete result.");
            const auto index=number(indexText),status=number(statusText),utc=number(utcText);
            const uint64_t revision=legacy?(status?1:0):number(revisionText);
            if (index>=count || seen[index] || status>3 || ((status==0)!=(utc==0)) ||
                ((status==0)!=(revision==0)) || revision>safetyRevision)
                throw std::runtime_error("Invalid acceptance result.");
            seen[index]=true;
            result.results_[index]={static_cast<ManualStatus>(status),utc,static_cast<uint32_t>(revision)};
        }
        input>>std::ws;
        if (!input.eof()) throw std::runtime_error("Trailing acceptance data.");
        return result;
    }
};
inline ManualResults LoadResults(const std::filesystem::path& directory) {
    const auto path=directory/L"acceptance.txt";
    if (!std::filesystem::exists(path)) return {};
    return ManualResults::Parse(ReadBoundedText(path));
}
inline void SaveResults(const std::filesystem::path& directory,const ManualResults& results) {
    AtomicWriteText(directory/L"acceptance.txt",results.Serialize());
}
// Conservative gate: any read error keeps unlimited mode unavailable.
inline GateStatus LoadGate(const std::filesystem::path& directory) noexcept {
    try { return LoadResults(directory).Gate(); } catch (...) { return {}; }
}
}
