#include "../../src/app/application/settings.h"
#include "../../src/app/application/instance.h"
#include "../../src/app/application/diagnostic_summary.h"
#include "../../src/app/ui/summary.h"
#include <iostream>
#include <source_location>
#include "../../src/common/utilities/log.h"
using namespace kidlock;
int main() {
    int failures=0;
    auto check=[&](bool value,std::source_location where=std::source_location::current()) {
        if (!value) { ++failures; std::cerr<<"failed: line "<<where.line()<<"\n"; }
    };
    auto reject=[&](const std::string& text) {
        try { Settings::Parse(text); ++failures; } catch (const std::exception&) {}
    };
    Settings defaults;
    check(defaults.Valid() && defaults.durationSeconds==300 && defaults.intensity==0 && !defaults.closeToTray);
    check(Settings::Parse(defaults.Serialize())==defaults);
    auto migrated=Settings::Parse("KidLockSettings 0\nlanguage 3\ntheme 2\n");
    check(migrated.language==Language::Japanese && migrated.theme==ThemeChoice::Dark &&
        migrated.durationSeconds==300 && migrated.pointer);
    reject("KidLockSettings 999\n");
    reject("KidLockSettings 1\nlanguage 4\n");
    reject("KidLockSettings 1\nlanguage 1\nlanguage 2\n");
    reject("KidLockSettings 1\nsensitivity nan\n");
    reject("KidLockSettings 1\nsensitivity 0.1\n");
    reject("KidLockSettings 1\nduration 17\n");
    reject("KidLockSettings 1\nclose_to_tray 2\n");
    reject("KidLockSettings 1\nunknown 1\n");
    const auto directory=DataDirectory()/
        (L"settings-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(Now()));
    SettingsStore store(directory); store.Load(true);
    check(std::filesystem::exists(directory/L"settings.ini"));
    auto changed=defaults; changed.language=Language::Chinese; changed.closeToTray=true;
    changed.sensitivity=1.4f; changed.pointer=false;
    store.Save(changed);
    SettingsStore reread(directory); reread.Load();
    check(reread.get()==changed);
    auto invalid=changed; invalid.sensitivity=20;
    try { store.Save(invalid); ++failures; } catch (const std::exception&) {}
    reread.Load(); check(reread.get()==changed);
    AtomicWriteText(directory/L"settings.ini","KidLockSettings 0\nlanguage 3\ntheme 2\n");
    reread.Load(true); check(reread.get().language==Language::Japanese);
    check(ReadBoundedText(directory/L"settings.ini").starts_with("KidLockSettings 3"));
    check(reread.loadedSchema()==0 && reread.migrated()==false);
    // Schema 2: monitor id round-trips through hex encoding; placement and PIN flag persist.
    auto v2=defaults; v2.display=1; v2.monitor=L"\\\\?\\DISPLAY#ABC 1#{guid}"; v2.pinEnabled=true;
    v2.placement={-1200,40,640,700}; v2.scene=2; v2.intensity=1;
    check(Settings::Parse(v2.Serialize())==v2);
    store.Save(v2); reread.Load(); check(reread.get()==v2 && !reread.migrated());
    reject("KidLockSettings 1\nmonitor 0041\n");
    reject("KidLockSettings 1\npin_enabled 1\n");
    reject("KidLockSettings 2\nmonitor 004\n");
    reject("KidLockSettings 2\nmonitor zzzz\n");
    reject("KidLockSettings 2\npin_enabled 2\n");
    reject("KidLockSettings 2\nwindow_width 40000\n");
    reject("KidLockSettings 2\nscene 3\n");
    check(Settings::Parse("KidLockSettings 2\nmonitor -\n").monitor.empty());
    // Schema 3: age profile, prompts, sound, volume, mute and pointer style/size.
    check(defaults.ageProfile==0 && defaults.prompts && !defaults.sound && defaults.volume==20 &&
        !defaults.mute && defaults.pointerStyle==0 && defaults.pointerSize==1);
    auto v3=v2; v3.ageProfile=2; v3.prompts=false; v3.sound=true; v3.volume=60; v3.mute=true;
    v3.pointerStyle=2; v3.pointerSize=0;
    check(Settings::Parse(v3.Serialize())==v3);
    check(v3.Serialize().starts_with("KidLockSettings 3\n"));
    // Schema 2 files migrate: new keys take their defaults, old keys are kept.
    const auto from2=Settings::Parse("KidLockSettings 2\nscene 1\npin_enabled 1\n");
    check(from2.scene==1 && from2.pinEnabled && from2.ageProfile==0 && !from2.sound && from2.volume==20);
    AtomicWriteText(directory/L"settings.ini","KidLockSettings 2\nscene 2\n");
    reread.Load(true);
    check(reread.loadedSchema()==2 && reread.get().scene==2 && !reread.readError());
    check(ReadBoundedText(directory/L"settings.ini").starts_with("KidLockSettings 3"));
    reject("KidLockSettings 2\nage_profile 1\n");      // schema 3 keys are unknown to schema 2
    reject("KidLockSettings 2\nsound 1\n");
    reject("KidLockSettings 3\nage_profile 3\n");
    reject("KidLockSettings 3\nvolume 101\n");
    reject("KidLockSettings 3\npointer_style 3\n");
    reject("KidLockSettings 3\npointer_size 3\n");
    reject("KidLockSettings 3\nsound 2\n");
    reject("KidLockSettings 4\n");
    // Nothing that identifies the child, records input or measures behaviour is persisted.
    for (const char* forbidden:{"name","birth","\nage ","history","keys","text","score","usage"})
        check(v3.Serialize().find(forbidden)==std::string::npos);
    // The PIN itself is never part of the settings file.
    check(v2.Serialize().find("pin ")==std::string::npos);
    AtomicWriteText(directory/L"settings.ini","corrupted settings");
    reread.Load(); check(reread.readError() && reread.get()==defaults);
    for (size_t i=0;i<static_cast<size_t>(Text::Count);++i)
        for (auto language:{Language::English,Language::Chinese,Language::Japanese})
            check(Tr(static_cast<Text>(i),language)[0]!=0);
    // Every translation uses the same printf placeholders in the same order.
    auto placeholders=[](const wchar_t* text) {
        std::wstring result;
        for (const wchar_t* p=text;*p;++p) if (*p==L'%' && p[1]) { result+=p[1]; ++p; }
        return result;
    };
    for (size_t i=0;i<static_cast<size_t>(Text::Count);++i) {
        const auto key=static_cast<Text>(i);
        const auto english=placeholders(Tr(key,Language::English));
        check(english==placeholders(Tr(key,Language::Chinese)) && english==placeholders(Tr(key,Language::Japanese)));
    }
    for (size_t item=0;item<24;++item) check(AcceptanceName(item,Language::Japanese)[0]!=0);
    check(wcscmp(Tr(Text::Ready,static_cast<Language>(99)),Tr(Text::Ready,Language::English))==0);
    const auto name=UserInstanceName()+L".Test."+std::to_wstring(GetCurrentProcessId());
    {
        SingleInstance first(name); SingleInstance second(name);
        check(first.first() && !second.first());
    }
    SingleInstance reacquired(name); check(reacquired.first());
    check(AppendBoundedLog(directory,L"bounded.log",std::string(700,'a'),"header\n",1024));
    check(AppendBoundedLog(directory,L"bounded.log",std::string(700,'b'),"header\n",1024));
    check(std::filesystem::file_size(directory/L"bounded.log")<=1024);
    check(std::filesystem::file_size(directory/L"bounded.previous.log")<=1024);
    check(ReadBoundedText(directory/L"bounded.log").starts_with("header\n"));
    check(!AppendBoundedLog(directory,L"../outside.log","invalid"));
    // P3 main-window summary: intensity and sound always, display mode only with several displays.
    {
        Settings shown;
        const auto quiet=SessionSummary(shown,1,Language::English);
        check(quiet.find(L"Gentle")!=std::wstring::npos && quiet.find(L"Sound off")!=std::wstring::npos &&
            quiet.find(L"display")==std::wstring::npos);
        shown.sound=true; shown.volume=35; shown.display=2;
        const auto loud=SessionSummary(shown,2,Language::English);
        check(loud.find(L"35%")!=std::wstring::npos && loud.find(L"All displays")!=std::wstring::npos);
        shown.mute=true; check(SessionSummary(shown,1,Language::English).find(L"muted")!=std::wstring::npos);
        for (auto language:{Language::Chinese,Language::Japanese}) check(!SessionSummary(shown,2,language).empty());
    }
    // P3 diagnostic summary: technical states only, never the PIN or input.
    {
        check(LastSessionEnd("pid,mode,reason\n12,3,3,1,2,3,4,5,6\n13,3,11,1,2,3,4,5,6\n")==L"legacy mouse emergency");
        check(LastSessionEnd("pid,mode,reason\n13,3,12,1,2,3,4,5,6\n")==L"device change");
        check(LastSessionEnd("")==L"no armed session recorded" && LastSessionEnd("1,3,x9\n")==L"unknown");
        check(BuildIdentifier("Product: KidLock\r\nBuild identifier: abc123\r\n")==L"abc123");
        check(BuildIdentifier("Build identifier: ../../evil\n")==L"unknown" && BuildIdentifier("")==L"development build (no BUILD_INFO.txt)");
        check(std::wstring(ReasonName(99))==L"unknown" && std::wstring(ReasonName(3))==L"keyboard emergency");
        check(std::wstring(ReasonName(11))==L"legacy mouse emergency" && std::wstring(ReasonName(12))==L"device change");
        Settings secret; secret.pinEnabled=true;
        DiagnosticInfo info; info.version=L"1.3.0"; info.classification=L"rc"; info.buildId=L"abc"; info.windows=L"build 1";
        info.lastEnd=L"none"; info.monitors=2;
        const auto text=DiagnosticSummary(info,secret,GateStatus{});
        check(text.find(L"Safety revision: 3")!=std::wstring::npos && text.find(L"PIN enabled: yes")!=std::wstring::npos &&
            text.find(L"0 of 9")!=std::wstring::npos && text.size()<2048);
        check(text.find(L"Emergency: Ctrl+Shift+F12 held 2 s\r\n")!=std::wstring::npos &&
            text.find(L"mouse buttons")==std::wstring::npos);
    }
    if (failures) std::cerr<<failures<<" foundation behavior checks failed\n";
    return failures?1:0;
}