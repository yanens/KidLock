#include "../../src/app/application/manual_results.h"
#include "../../src/app/ui/safety_text.h"
#include <iostream>
using namespace kidlock;
int main() {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    auto rejects=[&](const std::string& text,const char* what) {
        try { ManualResults::Parse(text); ++failures; std::cerr<<"accepted: "<<what<<"\n"; } catch (const std::exception&) {}
    };
    ManualResults results;
    check(results.at(0).status==ManualStatus::Pending,"default pending");
    check(!results.Record(0,ManualStatus::Passed,false,123),"confirmation required");
    check(results.at(0).status==ManualStatus::Pending,"unconfirmed not stored");
    check(!results.Record(0,ManualStatus::Passed,true,0),"timestamp required");
    check(results.Record(0,ManualStatus::Passed,true,123),"record pass");
    check(results.at(0).revision==safetyRevision,"current revision stamped");
    check(results.Record(1,ManualStatus::Unavailable,true,124),"record unavailable");
    auto parsed=ManualResults::Parse(results.Serialize());
    check(parsed.at(0).status==ManualStatus::Passed && parsed.at(0).utc==123,"round trip");
    check(parsed.at(1).status==ManualStatus::Unavailable && parsed.at(2).status==ManualStatus::Pending,"round trip states");
    rejects("KidLockAcceptance 9\n","unknown schema");
    rejects(results.Serialize()+"0 1 123 3\n","trailing data");
    auto corrupt=results.Serialize();
    corrupt.replace(corrupt.find("0 1 123"),7,"0 9 123"); rejects(corrupt,"invalid status");
    corrupt=results.Serialize(); corrupt.replace(corrupt.find("0 1 123"),7,"0 1 -1"); rejects(corrupt,"negative time");
    corrupt=results.Serialize(); corrupt.replace(corrupt.find("0 1 123 3"),9,"0 1 123 9"); rejects(corrupt,"future revision");
    corrupt=results.Serialize(); corrupt.replace(corrupt.find("0 1 123 3"),9,"0 1 123 0"); rejects(corrupt,"pass without revision");
    // Revision 3: keyboard-only emergency. Nine critical items; the retired mouse gesture
    // (item 23) stays listed but is never required.
    static_assert(safetyRevision==3 && criticalItems.size()==9 && acceptanceItems.size()==24);
    for (const auto item:criticalItems) check(item!=23 && item<acceptanceItems.size(),"critical item valid and not the retired gesture");
    check(!CriticalItem(23) && CriticalItem(8),"mouse gesture no longer critical");
    rejects(std::string(4097,'x'),"oversized");
    // Gate: unlimited mode needs every critical item passed under the current revision.
    ManualResults gate;
    check(!gate.Gate().open() && gate.Gate().passed==0 && gate.Gate().required==criticalItems.size(),"gate starts closed");
    for (size_t i=0;i+1<criticalItems.size();++i) gate.Record(criticalItems[i],ManualStatus::Passed,true,1000+i);
    check(!gate.Gate().open() && gate.Gate().passed==criticalItems.size()-1,"one missing keeps gate closed");
    gate.Record(criticalItems.back(),ManualStatus::Unavailable,true,2000);
    check(!gate.Gate().open(),"hardware unavailable is not a pass");
    gate.Record(criticalItems.back(),ManualStatus::Failed,true,2001);
    check(!gate.Gate().open(),"failed is not a pass");
    gate.Record(criticalItems.back(),ManualStatus::Passed,true,2002);
    check(gate.Gate().open(),"all critical passed opens gate");
    check(ManualResults::Parse(gate.Serialize()).Gate().open(),"gate survives storage");
    gate.Record(criticalItems[0],ManualStatus::Pending,true,0);
    check(!gate.Gate().open(),"reset item closes gate");
    // Schema 1 migration: results stay visible but belong to revision 1 and never count.
    std::string legacy="KidLockAcceptance 1\n";
    for (size_t i=0;i<23;++i) legacy+=std::to_string(i)+" 1 "+std::to_string(500+i)+"\n";
    const auto migrated=ManualResults::Parse(legacy);
    check(migrated.at(8).status==ManualStatus::Passed && migrated.at(8).revision==1,"legacy pass visible");
    check(!migrated.Current(8) && migrated.at(23).status==ManualStatus::Pending,"legacy pass stale, new item pending");
    check(!migrated.Gate().open() && migrated.Gate().passed==0,"legacy evidence does not open the gate");
    rejects("KidLockAcceptance 1\n0 1 5\n","truncated legacy");
    // Revision 2 records (the previous gate, which required the mouse gesture) are stale.
    std::string revision2="KidLockAcceptance 2\n";
    for (size_t i=0;i<24;++i) revision2+=std::to_string(i)+" 1 "+std::to_string(900+i)+" 2\n";
    const auto revision2Results=ManualResults::Parse(revision2);
    check(revision2Results.at(8).status==ManualStatus::Passed && revision2Results.at(8).revision==2 && !revision2Results.Current(8),"revision 2 pass visible but stale");
    check(!revision2Results.Gate().open() && revision2Results.Gate().passed==0,"revision 2 evidence never opens the gate");
    // Storage in the build-local test data directory only.
    const auto directory=DataDirectory()/
        (L"acceptance-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(Now()));
    check(!LoadGate(directory).open(),"missing file keeps gate closed");
    SaveResults(directory,results);
    check(LoadResults(directory).at(0).status==ManualStatus::Passed,"saved pass");
    results.Record(0,ManualStatus::Failed,true,125);
    SaveResults(directory,results);
    check(LoadResults(directory).at(0).status==ManualStatus::Failed,"saved fail");
    check(LoadResults(directory).at(1).status==ManualStatus::Unavailable,"saved unavailable");
    results.Record(0,ManualStatus::Pending,true,0);
    SaveResults(directory,results);
    check(LoadResults(directory).at(0).utc==0,"saved reset");
    AtomicWriteText(directory/L"acceptance.txt","corrupted");
    check(!LoadGate(directory).open(),"corrupted file keeps gate closed");
    // P3 acceptance presentation: earlier-revision results are labelled and never counted;
    // the gate detail names every missing critical item and nothing else.
    {
        ManualResults shown;
        check(shown.Record(criticalItems[0],ManualStatus::Passed,true,1),"record critical pass");
        const auto detail=GateDetail(shown,Language::English);
        check(detail.find(AcceptanceName(criticalItems[0],Language::English))==std::wstring::npos,"passed critical item not listed as missing");
        for (size_t i=1;i<criticalItems.size();++i)
            check(detail.find(AcceptanceName(criticalItems[i],Language::English))!=std::wstring::npos,"missing critical item listed");
        check(ResultText(shown,criticalItems[0],Language::English)==L"Passed","current pass shown as passed");
        const auto earlier=ManualResults::Parse("KidLockAcceptance 2\n"+[] {
            std::string rows;
            for (size_t i=0;i<acceptanceItems.size();++i) rows+=std::to_string(i)+(i==8?" 1 5 1\n":" 0 0 0\n");
            return rows; }());
        check(ResultText(earlier,8,Language::English).find(L"earlier version")!=std::wstring::npos,"earlier revision result labelled");
        check(!earlier.Gate().open() && earlier.Gate().passed==0,"earlier revision result never counts");
        ManualResults all;
        for (const auto item:criticalItems) all.Record(item,ManualStatus::Passed,true,2);
        check(all.Gate().open() && GateDetail(all,Language::English).find(L"All critical checks")!=std::wstring::npos,"complete gate explained");
        ManualResults unavailable;
        for (const auto item:criticalItems) unavailable.Record(item,ManualStatus::Unavailable,true,3);
        check(!unavailable.Gate().open(),"hardware unavailable never opens the gate");
        for (auto language:{Language::Chinese,Language::Japanese})
            check(!GateDetail(shown,language).empty() && CriticalItem(criticalItems[1]) && !CriticalItem(0),"localized gate detail");
    }
    if (failures) std::cerr<<failures<<" manual acceptance checks failed\n";
    return failures?1:0;
}
