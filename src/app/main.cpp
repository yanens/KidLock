#include <windows.h>
#include <wtsapi32.h>
#include <shellapi.h>
#include "ipc/host_session.h"
#include "display/overlays.h"
#include "ui/scene_preview.h"
#include "ui/acceptance_window.h"
#include "ui/settings_window.h"
#include "ui/safety_window.h"
#include "ui/tray.h"
#include "application/instance.h"
#include "application/desktop.h"
#include "application/system_events.h"
#include "application/manual_results.h"
#include "ui/snapshot.h"
#include "ui/summary.h"
#include "../common/utilities/log.h"
#include "kidlock_version.h"
#include <memory>
#include <string>
#include <fstream>

namespace {
using namespace kidlock;
constexpr int safetyId=101,startId=102,exitId=103,previewId=104,settingsId=106,previousId=107,nextId=108,durationId=109,displayId=110,ageId=111;
// Main window size in DIPs. The layout is a single column with fixed vertical rhythm.
constexpr int windowWidth=600,windowHeight=700;
HICON ProductIcon(int size) {
    HICON icon=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),IMAGE_ICON,size,size,0));
    if (!icon) throw std::runtime_error("Application icon resource unavailable.");
    return icon;
}
struct App {
    HWND window{},title{},status{},classification{},preview{},footer{},gateInfo{},version{},start{},safety{};
    HWND settingsButton{},previous{},next{},sceneName{},description{},displayLabel{},displayChoice{},durationLabel{},durationChoice{},tooltip{};
    HWND ageLabel{},ageChoice{},ageNote{};
    HFONT font{},heading{},footnote{};
    HICON icon{},smallIcon{};
    SettingsStore settingsStore; Theme theme; TrayIcon tray;
    std::unique_ptr<SingleInstance> instance; std::unique_ptr<SettingsWindow> settingsWindow;
    std::unique_ptr<SafetyWindow> safetyWindow;
    UINT dpi=96;
    std::wstring statusText;
    std::unique_ptr<HostSession> session;
    std::unique_ptr<Overlays> overlays;
    std::unique_ptr<AcceptanceWindow> acceptanceWindow;
    std::unique_ptr<ScenePreview> scenePreview; Mode requestedMode=Mode::Keyboard;
    // Static main-window preview: created lazily, released when the window is hidden.
    std::unique_ptr<GraphicsResources> graphics;
    std::unique_ptr<DcSurface> previewSurface;
    std::unique_ptr<Scene> previewScene;
    std::vector<Monitor> monitors;
    GateStatus gate;
    bool smoke=false,ipcSmoke=false,sceneSmoke=false,renderBenchmark=false,acceptanceSmoke=false,settingsSmoke=false,
        safetySmoke=false,uiGallery=false,offscreenBenchmark=false,measureIdle=false,measureHost=false,measureTray=false,endurance=false,exitRequested=false,fatal=false,normal=false;
    bool supervisedSession=true,timerRunning=false;
    SessionPolicy sessionPolicy=SessionPolicy::Supervised; uint32_t boundedMs=0;
    int result=0;
    struct Note { uint64_t time; const wchar_t* text; };
    std::array<Note,64> notes{}; size_t noteCount=0;
    // Formatted diagnostic notes (counts and states only, never input or PIN data).
    std::array<std::array<wchar_t,160>,16> noteText{}; size_t noteTextCount=0;
    template<class... A> void NoteF(const wchar_t* format,A... values) noexcept {
        if (noteTextCount>=noteText.size() || noteCount>=notes.size()) return;
        auto& buffer=noteText[noteTextCount++];
        swprintf_s(buffer.data(),buffer.size(),format,values...);
        notes[noteCount++]={Now(),buffer.data()};
    }
    void NoteDiagnostics(const OverlayDiagnostics& d) noexcept {
        NoteF(L"scene session: input_dropped=%llu stale_dropped=%llu cues_dropped=%llu render_targets_recreated=%llu",
            static_cast<unsigned long long>(d.inputDropped),static_cast<unsigned long long>(d.staleDropped),
            static_cast<unsigned long long>(d.cuesDropped),static_cast<unsigned long long>(d.targetsRecreated));
        if (d.audioRequested)
            NoteF(L"audio: started=%d init_failed=%d device_lost=%d played=%llu rate_limited=%llu dropped=%llu cancelled=%llu",
                d.audio.started?1:0,d.audio.initFailed?1:0,d.audio.deviceLost?1:0,
                static_cast<unsigned long long>(d.audio.played),static_cast<unsigned long long>(d.audio.rateLimited),
                static_cast<unsigned long long>(d.audio.dropped),static_cast<unsigned long long>(d.audio.cancelled));
        else NoteF(L"audio: disabled");
    }
    // Ends the display thread (animation and audio stop with it) and records its counters.
    void CloseOverlays() noexcept {
        if (!overlays) return;
        const auto diagnostics=overlays->Finish();
        overlays.reset();
        NoteDiagnostics(diagnostics);
        // Volume chosen with Ctrl + Shift + Up / Down in Child Mode becomes the saved setting.
        if (!supervisedSession && diagnostics.audioChanged) {
            try {
                auto settings=settingsStore.get();
                settings.sound=diagnostics.finalAudio.enabled;
                settings.volume=audio::ClampVolume(diagnostics.finalAudio.volume);
                settings.mute=diagnostics.finalAudio.muted;
                if (settings.Valid()) settingsStore.Save(settings);
                ApplySummary();
            } catch (...) {}
        }
    }
    uint64_t overlayStarted=0,programStarted=Now(),windowReadyMs=0,activationStarted=0,armedAt=0,closingAt=0,framesAtArm=0,framesAtClose=0;
    ~App() {
        RecoverNow();
        tray.Remove();
        try {
            std::ostringstream output;
            output<<"startup/shutdown "<<KIDLOCK_DISPLAY_VERSION<<" smoke="<<smoke<<" ipc_smoke="<<ipcSmoke<<"\n";
            for (size_t i=0;i<noteCount;++i) {
                output<<notes[i].time<<" ";
                for (const wchar_t* ch=notes[i].text;*ch;++ch)
                    output<<(*ch<128?static_cast<char>(*ch):'?');
                output<<"\n";
            }
            output<<Now()<<" shutdown result="<<result<<"\n";
            AppendBoundedLog(DiagnosticsDirectory(),L"app.log",output.str());
        } catch (...) {}
        for (HFONT value:{font,heading,footnote}) if (value) DeleteObject(value);
        if (icon) DestroyIcon(icon);
        if (smallIcon) DestroyIcon(smallIcon);
    }
    void WriteTiming(Reason reason,uint64_t frameEnd) noexcept {
        if (!armedAt) return;
        try {
            std::ostringstream output;
            const auto now=Now();
            const auto elapsed=(closingAt?closingAt:now)-armedAt;
            output<<GetCurrentProcessId()<<','<<static_cast<unsigned>(requestedMode)<<','
                <<static_cast<unsigned>(reason)<<','<<windowReadyMs<<','
                <<armedAt-activationStarted<<','<<elapsed<<','
                <<(closingAt?static_cast<int64_t>(now-closingAt):-1)<<','
                <<frameEnd-framesAtArm<<','
                <<(elapsed?static_cast<double>(frameEnd-framesAtArm)*1000.0/static_cast<double>(elapsed):0)<<'\n';
            AppendBoundedLog(DiagnosticsDirectory(),L"timings.csv",output.str(),
                "pid,mode,reason,window_construct_ms,activation_to_ack_ms,armed_to_closing_ms,closing_to_ready_ms,primary_frames,average_session_fps\n");
        } catch (...) {}
        armedAt=closingAt=framesAtArm=framesAtClose=0;
    }
    int Scale(int value) const noexcept { return MulDiv(value,static_cast<int>(dpi),96); }
    Language language() const noexcept { return settingsStore.get().language; }
    void Status(Text key) { Status(Tr(key,language()),Tr(key,Language::English)); }
    // The diagnostic note is always the English text, never user input.
    void Status(const wchar_t* text,const wchar_t* technical) {
        if (statusText==text) return;
        statusText=text; SetWindowTextW(status,text);
        if (noteCount<notes.size()) notes[noteCount++]={Now(),technical};
    }
    void Pump(bool needed) {
        // The application timer only runs while a session, smoke check or measurement needs it.
        if (needed && !timerRunning) {
            if (!SetTimer(window,1,ipcSmoke || measureHost?20u:250u,nullptr)) throw std::runtime_error("Application timer unavailable.");
            timerRunning=true;
        } else if (!needed && timerRunning) { KillTimer(window,1); timerRunning=false; }
    }
    HFONT MakeFont(int size,int weight) const noexcept {
        return CreateFontW(-Scale(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    }
    void Fonts() {
        for (HFONT value:{font,heading,footnote}) if (value) DeleteObject(value);
        font=MakeFont(Design::bodySize,FW_NORMAL);
        heading=MakeFont(Design::titleSize,FW_SEMIBOLD);
        footnote=MakeFont(13,FW_NORMAL);
        for (HWND control:{status,classification,start,safety,settingsButton,previous,next,description,
            displayLabel,displayChoice,durationLabel,durationChoice,ageLabel,ageChoice})
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        SendMessageW(title,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
        SendMessageW(sceneName,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
        for (HWND control:{footer,gateInfo,version,ageNote})
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(footnote),TRUE);
        for (HWND control:{displayChoice,durationChoice,ageChoice}) {
            SendMessageW(control,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),Scale(24));
            SendMessageW(control,CB_SETITEMHEIGHT,0,Scale(24));
        }
    }
    void DrawChrome(HDC dc) noexcept {
        RECT client{}; GetClientRect(window,&client);
        FillRect(dc,&client,theme.background());
        if (icon) DrawIconEx(dc,Scale(24),Scale(20),icon,Scale(32),Scale(32),0,nullptr,DI_NORMAL);
        // Hairline separating the footer (emergency + gate) from the controls.
        HPEN pen=CreatePen(PS_SOLID,1,theme.palette().border);
        auto old=SelectObject(dc,pen);
        MoveToEx(dc,Scale(24),Scale(520),nullptr); LineTo(dc,client.right-Scale(24),Scale(520));
        SelectObject(dc,old); DeleteObject(pen);
    }
    void Layout() {
        RECT client{}; GetClientRect(window,&client);
        const int margin=Scale(24),width=client.right-2*margin;
        auto place=[&](HWND control,int x,int y,int w,int h) {
            MoveWindow(control,x,Scale(y),std::max(1,w),Scale(h),TRUE);
        };
        place(title,margin+Scale(44),18,width-Scale(170),36);
        place(settingsButton,margin+width-Scale(112),20,Scale(112),36);
        place(status,margin,64,width,22);
        place(classification,margin,88,width,20);
        place(preview,margin,118,width,170);
        place(sceneName,margin,298,width-Scale(100),34);
        place(previous,margin+width-Scale(84),298,Scale(36),36);
        place(next,margin+width-Scale(36),298,Scale(36),36);
        place(description,margin,336,width,24);
        // Display selection appears only when there is more than one monitor to choose from.
        const bool showDisplay=monitors.size()>1;
        const int columns=showDisplay?3:2,gap=Scale(16);
        const int column=(width-gap*(columns-1))/columns;
        int x=margin;
        ShowWindow(displayLabel,showDisplay?SW_SHOW:SW_HIDE); ShowWindow(displayChoice,showDisplay?SW_SHOW:SW_HIDE);
        if (showDisplay) {
            place(displayLabel,x,372,column,20); place(displayChoice,x,396,column,240); x+=column+gap;
        }
        place(ageLabel,x,372,column,20); place(ageChoice,x,396,column,200); x+=column+gap;
        place(durationLabel,x,372,column,20); place(durationChoice,x,396,column,220);
        place(ageNote,margin,428,width,22);
        place(start,margin,458,width-Scale(160),44);
        place(safety,margin+width-Scale(148),458,Scale(148),44);
        place(footer,margin,530,width,54);
        place(gateInfo,margin,588,width,70);
        place(version,margin,664,width,20);
        previewScene.reset();
        InvalidateRect(preview,nullptr,FALSE);
    }
    void Tip(HWND control,const wchar_t* text) {
        TOOLINFOW tool{}; tool.cbSize=sizeof(tool); tool.hwnd=window;
        tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS; tool.uId=reinterpret_cast<UINT_PTR>(control);
        tool.lpszText=const_cast<LPWSTR>(text);
        if (!SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool)))
            SendMessageW(tooltip,TTM_UPDATETIPTEXTW,0,reinterpret_cast<LPARAM>(&tool));
    }
    SceneId CurrentScene() const noexcept { return ClampScene(settingsStore.get().scene); }
    void ApplyScene() {
        SetWindowTextW(sceneName,Tr(SceneTitleText(CurrentScene()),language()));
        SetWindowTextW(description,Tr(SceneDescriptionText(CurrentScene()),language()));
        previewScene.reset();
        InvalidateRect(preview,nullptr,FALSE);
    }
    void ApplyGate() {
        gate=LoadGate(DataDirectory());
        SetWindowTextW(gateInfo,GateText(gate,language()).c_str());
        FillDuration(durationChoice,settingsStore.get().durationSeconds,gate.open(),language());
    }
    // Compact configuration summary in place of a separate settings block.
    void ApplySummary() { SetWindowTextW(classification,SessionSummary(settingsStore.get(),monitors.size(),language()).c_str()); }
    void ApplyDisplays() {
        monitors=MonitorsOrEmpty();
        FillDisplayChoice(displayChoice,monitors,settingsStore.get(),language());
        if (window && title) Layout();
    }
    void ApplySettings() {
        theme.Reset(settingsStore.get().theme); theme.Chrome(window);
        SetWindowTextW(settingsButton,Tr(Text::Settings,language()));
        SetWindowTextW(displayLabel,Tr(Text::Display,language()));
        SetWindowTextW(durationLabel,Tr(Text::Duration,language()));
        SetWindowTextW(ageLabel,Tr(Text::AgeProfile,language()));
        SetWindowTextW(ageNote,Tr(Text::AgeReminder,language()));
        SendMessageW(ageChoice,CB_RESETCONTENT,0,0);
        for (const auto key:{Text::AgeBaby,Text::AgeToddler,Text::AgeExplorer})
            SendMessageW(ageChoice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(key,language())));
        SendMessageW(ageChoice,CB_SETCURSEL,static_cast<WPARAM>(ClampAgeProfile(settingsStore.get().ageProfile)),0);
        SetWindowTextW(start,Tr(Text::Start,language()));
        SetWindowTextW(safety,Tr(Text::Safety,language()));
        SetWindowTextW(footer,EmergencyText(language()).c_str());
        wchar_t text[128]{}; swprintf_s(text,Tr(Text::Version,language()),displayVersion);
        SetWindowTextW(version,text);
        ApplyScene(); ApplyDisplays(); ApplyGate(); ApplySummary();
        if (!session && !overlays) Status(Text::Ready);
        Tip(previous,Tr(Text::Previous,language())); Tip(next,Tr(Text::Next,language()));
        Tip(durationChoice,Tr(Text::ContinuousHint,language()));
        Tip(ageChoice,Tr(Text::AgeReminder,language()));
        Tip(preview,Tr(Text::PreviewHint,language()));
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_ERASE);
    }
    void SaveSettings(const Settings& settings) {
        try { settingsStore.Save(settings); }
        catch (...) {
            ApplySettings();
            MessageBoxW(window,Tr(Text::SettingsFailed,language()),L"KidLock",MB_OK|MB_ICONERROR);
        }
    }
    void StepScene(int step) {
        if (session || overlays) return;
        auto settings=settingsStore.get();
        const int count=static_cast<int>(sceneCount);
        settings.scene=static_cast<unsigned>((static_cast<int>(ClampScene(settings.scene))+step+count)%count);
        SaveSettings(settings);
        if (scenePreview) scenePreview->Close();
        ApplyScene();
    }
    bool Idle() const noexcept { return !session && !overlays; }
    void CloseSecondary() noexcept {
        scenePreview.reset(); acceptanceWindow.reset(); settingsWindow.reset(); safetyWindow.reset();
    }
    void ReleasePreviewResources() noexcept {
        previewSurface.reset(); previewScene.reset(); graphics.reset();
    }
    // Hidden to the tray: close secondary windows and release preview graphics. No timer
    // runs while idle in the tray; the working set is not trimmed artificially.
    void EnterTray() noexcept {
        CloseSecondary(); ReleasePreviewResources();
        ShowWindow(window,SW_HIDE);
    }
    void SavePlacement() noexcept {
        if (!normal) return;
        WINDOWPLACEMENT placement{}; placement.length=sizeof(placement);
        if (!GetWindowPlacement(window,&placement)) return;
        const auto& r=placement.rcNormalPosition;
        auto settings=settingsStore.get();
        settings.placement={r.left,r.top,r.right-r.left,r.bottom-r.top};
        try { if (settings.Valid()) settingsStore.Save(settings); } catch (...) {}
    }
    void RestorePlacement() noexcept {
        const auto& saved=settingsStore.get().placement;
        if (!saved.saved()) return;
        RECT rect{saved.x,saved.y,saved.x+saved.width,saved.y+saved.height};
        // Only restore onto a monitor that still exists; otherwise keep the default position.
        HMONITOR monitor=MonitorFromRect(&rect,MONITOR_DEFAULTTONULL);
        if (!monitor) return;
        MONITORINFO info{}; info.cbSize=sizeof(info);
        if (!GetMonitorInfoW(monitor,&info)) return;
        RECT visible{};
        if (!IntersectRect(&visible,&rect,&info.rcWork) || visible.right-visible.left<Scale(120) ||
            visible.bottom-visible.top<Scale(80)) return;
        SetWindowPos(window,nullptr,rect.left,rect.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    void OpenSettings() {
        if (!Idle()) return;
        if (!settingsWindow) settingsWindow=std::make_unique<SettingsWindow>(settingsStore);
        settingsWindow->Open(window);
    }
    void OpenResults() {
        if (!Idle()) return;
        if (!acceptanceWindow || !acceptanceWindow->window()) acceptanceWindow=std::make_unique<AcceptanceWindow>(language());
        acceptanceWindow->Open(window);
    }
    void OpenSafety() {
        if (!Idle()) return;
        if (!safetyWindow || !safetyWindow->window()) safetyWindow=std::make_unique<SafetyWindow>(language());
        safetyWindow->Open(window);
    }
    void ShowParent() noexcept {
        if (!Idle()) return;
        ShowWindow(window,IsIconic(window)?SW_RESTORE:SW_SHOW); SetForegroundWindow(window);
    }
    void TrayMenu() noexcept {
        HMENU menu=CreatePopupMenu();
        if (!menu) return;
        const UINT busy=Idle()?0:MF_GRAYED;
        AppendMenuW(menu,MF_STRING|busy,1,Tr(Text::Open,language()));
        AppendMenuW(menu,MF_STRING|busy,2,Tr(Text::Start,language()));
        AppendMenuW(menu,MF_STRING|busy,3,Tr(Text::Settings,language()));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr); AppendMenuW(menu,MF_STRING,4,Tr(Text::Exit,language()));
        POINT point{}; GetCursorPos(&point); SetForegroundWindow(window);
        const auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,window,nullptr);
        DestroyMenu(menu); PostMessageW(window,WM_NULL,0,0);
        if (choice==1) ShowParent();
        else if (choice==2) { ShowParent(); PostMessageW(window,WM_COMMAND,startId,0); }
        else if (choice==3) { ShowParent(); PostMessageW(window,WM_COMMAND,settingsId,0); }
        else if (choice==4) { exitRequested=true; PostMessageW(window,WM_CLOSE,0,0); }
    }
    HWND Control(const wchar_t* cls,const wchar_t* text,DWORD style,int id=0) {
        if (_wcsicmp(cls,L"COMBOBOX")==0) style|=CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;
        if (_wcsicmp(cls,L"BUTTON")==0) style=(style&~DWORD(BS_TYPEMASK))|BS_OWNERDRAW;
        HWND control=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,
            window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        if (!control) throw std::runtime_error("Native control creation failed.");
        if (_wcsicmp(cls,L"BUTTON")==0) SetWindowSubclass(control,ButtonHover,1,0);
        return control;
    }
    void CreateControls() {
        title=Control(L"STATIC",L"KidLock",SS_LEFT);
        status=Control(L"STATIC",L"",SS_LEFT); classification=Control(L"STATIC",L"",SS_LEFT);
        settingsButton=Control(L"BUTTON",L"",BS_PUSHBUTTON|WS_TABSTOP,settingsId);
        preview=Control(L"STATIC",L"",SS_OWNERDRAW|SS_NOTIFY,previewId);
        sceneName=Control(L"STATIC",L"",SS_LEFT); description=Control(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS);
        previous=Control(L"BUTTON",L"<",BS_PUSHBUTTON|WS_TABSTOP,previousId);
        next=Control(L"BUTTON",L">",BS_PUSHBUTTON|WS_TABSTOP,nextId);
        displayLabel=Control(L"STATIC",L"",SS_LEFT); durationLabel=Control(L"STATIC",L"",SS_LEFT);
        displayChoice=Control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,displayId);
        durationChoice=Control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,durationId);
        ageLabel=Control(L"STATIC",L"",SS_LEFT);
        ageChoice=Control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,ageId);
        ageNote=Control(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS);
        start=Control(L"BUTTON",L"",BS_PUSHBUTTON|WS_TABSTOP,startId);
        safety=Control(L"BUTTON",L"",BS_PUSHBUTTON|WS_TABSTOP,safetyId);
        footer=Control(L"STATIC",L"",SS_LEFT); gateInfo=Control(L"STATIC",L"",SS_LEFT);
        version=Control(L"STATIC",L"",SS_LEFT);
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,
            CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!tooltip) throw std::runtime_error("Tooltip window unavailable.");
        dpi=GetDpiForWindow(window);
        icon=ProductIcon(GetSystemMetricsForDpi(SM_CXICON,dpi));
        smallIcon=ProductIcon(GetSystemMetricsForDpi(SM_CXSMICON,dpi));
        SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));
        SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(smallIcon));
        Fonts(); ApplySettings(); Layout();
        if (instance) tray.Add(window,smallIcon,trayMessage);
    }
    static void SceneInput(void* context,const Input& event) noexcept {
        auto* app=static_cast<App*>(context);
        if (app->overlays) app->overlays->Feed(event);
    }
    SceneConfig CurrentConfig() const noexcept {
        const auto& settings=settingsStore.get();
        return {ClampIntensity(settings.intensity),ClampAgeProfile(settings.ageProfile),settings.prompts};
    }
    audio::AudioSettings CurrentAudio() const noexcept {
        const auto& settings=settingsStore.get();
        return {settings.sound,audio::ClampVolume(settings.volume),settings.mute};
    }
    void OpenPreview() {
        if (!Idle()) return;
        const auto& settings=settingsStore.get();
        if (!scenePreview) scenePreview=std::make_unique<ScenePreview>(PreviewOptions{settings.pointer,settings.keyboardEffects,
            settings.mouseEffects,ClampPointerStyle(settings.pointerStyle),std::min(2u,settings.pointerSize),CurrentAudio()});
        scenePreview->Open(window,CurrentScene(),CurrentConfig(),settings.language);
    }
    void EnableStart(bool value) noexcept {
        for (HWND control:{start,safety,previous,next,displayChoice,durationChoice,ageChoice,settingsButton}) EnableWindow(control,value);
    }
    std::optional<PinRecord> LoadPin() {
        auto settings=settingsStore.get();
        if (!settings.pinEnabled) return std::nullopt;
        PinRecord record{};
        if (PinStore().Load(record)==PinState::Present) return record;
        // An unreadable PIN never blocks a session or recovery; protection is turned off and
        // the parent is told before anything starts.
        settings.pinEnabled=false;
        try { settingsStore.Save(settings); } catch (...) {}
        MessageBoxW(window,Tr(Text::PinStorageWarning,language()),Tr(Text::PinDialogTitle,language()),MB_OK|MB_ICONWARNING);
        return std::nullopt;
    }
    void Begin(bool supervised) {
        if (!Idle()) return;
        const auto& options=settingsStore.get();
        // Unlimited and Continuous sessions require the recorded physical recovery gate.
        gate=LoadGate(DataDirectory());
        const uint32_t duration=(!gate.open() && options.durationSeconds==0)?300u:options.durationSeconds;
        std::wstring explanation;
        if (supervised) explanation=Tr(Text::SafetyConfirm,language());
        else if (gate.open()) explanation=Tr(Text::StartConfirm,language());
        else {
            wchar_t text[1024]{};
            const unsigned minutes=duration/60;
            swprintf_s(text,Tr(Text::StartConfirmBounded,language()),minutes,minutes,minutes+5);
            explanation=text;
        }
        monitors=MonitorsOrEmpty();
        if (!supervised && SelectedMonitorMissing(monitors,options))
            explanation=std::wstring(Tr(Text::StatusMonitorFallback,language()))+L"\n\n"+explanation;
        std::optional<PinRecord> pin=supervised?std::nullopt:LoadPin();
        if (MessageBoxW(window,explanation.c_str(),supervised?Tr(Text::SafetyTitle,language()):L"KidLock",
            MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2)!=IDYES) return;
        if (!DefaultDesktop()) { Status(Text::StatusDesktopRequired); return; }
        CloseSecondary(); requestedMode=Mode::Combined; supervisedSession=supervised;
        activationStarted=Now(); armedAt=closingAt=framesAtArm=framesAtClose=0;
        EnableStart(false);
        Status(Text::Preparing);
        sessionPolicy=supervised?SessionPolicy::Supervised:(gate.open()?SessionPolicy::Continuous:SessionPolicy::Bounded);
        boundedMs=BoundedSafetyMs(duration);
        OverlayOptions overlay;
        overlay.mode=requestedMode; overlay.sensitivity=options.sensitivity;
        overlay.pointer=options.pointer; overlay.keyboardEffects=options.keyboardEffects; overlay.mouseEffects=options.mouseEffects;
        overlay.supervised=supervised; overlay.durationSeconds=supervised?0:duration;
        overlay.language=options.language; overlay.restartAllowed=sessionPolicy!=SessionPolicy::Bounded;
        overlay.scene=CurrentScene(); overlay.intensity=ClampIntensity(options.intensity);
        overlay.age=ClampAgeProfile(options.ageProfile); overlay.prompts=options.prompts;
        overlay.pointerStyle=ClampPointerStyle(options.pointerStyle); overlay.pointerSize=std::min(2u,options.pointerSize);
        // The Safety Check never plays sound; Child Mode only when the parent enabled it.
        if (!supervised) overlay.audio=CurrentAudio();
        overlay.display=supervised?DisplayMode::All:ClampDisplayMode(options.display);
        overlay.monitor=options.monitor; overlay.pin=pin;
        if (pin) SecureZeroMemory(&*pin,sizeof(*pin));
        overlays=std::make_unique<Overlays>(std::move(overlay));
        Pump(false); timerRunning=false;
        if (!SetTimer(window,1,20,nullptr)) throw std::runtime_error("Activation pump unavailable.");
        timerRunning=true;
        overlayStarted=Now();
    }
    void Finished(Text key) {
        EnableStart(true); Status(key); Pump(measureIdle || measureHost || measureTray);
    }
    void RecoverNow() noexcept {
        if (armedAt && !closingAt) { closingAt=Now(); framesAtClose=overlays?overlays->frames():framesAtArm; }
        if (session) { session->Stop(Reason::Shutdown); session.reset(); }
        CloseOverlays();
        WriteTiming(Reason::Shutdown,framesAtClose);
    }
    void Tick() {
        if ((measureIdle || measureHost || measureTray) && Now()-programStarted>=15000) { DestroyWindow(window); return; }
        // Tray baseline: the visible window paints its preview once, then goes to the tray.
        if (measureTray && IsWindowVisible(window) && Now()-programStarted>=1500) EnterTray();
        if (overlays) overlays->Pulse(); // Actual UI pump health, no separate heartbeat thread.
        if (overlays && !session) {
            if (overlays->failed() || overlays->cancelled() || Now()-overlayStarted>1500) {
                CloseOverlays(); Finished(Text::StatusCancelledEarly); return;
            }
            if (overlays->initialized() && overlays->covered()) {
                if (!DefaultDesktop()) throw std::runtime_error("Desktop changed before activation.");
                session=std::make_unique<HostSession>(requestedMode,true,SceneInput,this,false,
                    sessionPolicy,boundedMs);
            }
        }
        if (!session) return;
        const bool coverage=ipcSmoke || measureHost || (overlays && overlays->covered() &&
            (session->state()==ParentState::Armed || DefaultDesktop()));
        if (!coverage) session->Stop(Reason::Requested);
        session->Tick(coverage);
        if (overlays) overlays->Interactive(session->state()==ParentState::Armed);
        switch (session->state()) {
        case ParentState::Connecting: case ParentState::Ready: case ParentState::Preparing:
            Status(Text::Preparing); break;
        case ParentState::Armed:
            if (!armedAt) { armedAt=Now(); framesAtArm=overlays?overlays->frames():0; }
            Status(Text::Locked); break;
        case ParentState::Closing:
            if (armedAt && !closingAt) { closingAt=Now(); framesAtClose=overlays?overlays->frames():framesAtArm; }
            Status(Text::Unlocking); break;
        case ParentState::Closed: {
            const auto reason=session->reason();
            const bool expected=IsExpectedEnd(reason);
            if (ipcSmoke) result=session->readySeen() && !session->armedSeen() && expected?0:2;
            if (armedAt && !closingAt) { closingAt=Now(); framesAtClose=overlays?overlays->frames():framesAtArm; }
            session.reset(); CloseOverlays(); WriteTiming(reason,framesAtClose);
            Finished(expected?Text::StatusRestored:Text::StatusHostUnavailable);
            if (!ipcSmoke && !exitRequested) { ShowWindow(window,SW_SHOW); SetForegroundWindow(window); }
            if (ipcSmoke || exitRequested) DestroyWindow(window);
            break;
        }
        }
    }
    void Cancel(Text key) noexcept {
        const bool active=!Idle();
        RecoverNow();
        if (active) { try { Finished(key); } catch (...) {} }
    }
    void Fail() noexcept {
        if (fatal) return;
        fatal=true; result=1; RecoverNow();
        SetWindowTextW(status,Tr(Text::StatusError,language()));
        EnableStart(true);
        if (ipcSmoke || smoke || sceneSmoke || acceptanceSmoke || safetySmoke) DestroyWindow(window);
        fatal=false;
    }
    // Static scene preview drawn with the same renderer as Child Mode (one still frame).
    void Preview(const DRAWITEMSTRUCT& item) noexcept {
        try {
            if (!graphics) graphics=std::make_unique<GraphicsResources>();
            if (!previewSurface) previewSurface=std::make_unique<DcSurface>(*graphics);
            const auto& rect=item.rcItem;
            const UINT current=GetDpiForWindow(window);
            if (!previewScene) {
                previewScene=CreateScene(CurrentScene(),CurrentConfig());
                previewScene->Resize(DipExtent(rect.right-rect.left,current),DipExtent(rect.bottom-rect.top,current));
                previewScene->Seed();
                for (int i=0;i<6;++i) previewScene->Key('A'+static_cast<uint32_t>(i),true,false);
                previewScene->Update(0.8);
            }
            FrameView view; view.language=language();
            view.caption=Tr(Text::PreviewHint,language()); view.captionBottom=true;
            if (previewSurface->Render(item.hDC,rect,current,*previewScene,view)) return;
        } catch (...) {}
        FillRect(item.hDC,&item.rcItem,theme.surface());
    }
    void Gallery() {
        const auto directory=DiagnosticsDirectory()/(L"ui-gallery-"+std::to_wstring(GetCurrentProcessId()));
        std::filesystem::create_directories(directory);
        for (auto selectedLanguage:{Language::English,Language::Chinese,Language::Japanese})
            for (auto selectedTheme:{ThemeChoice::Light,ThemeChoice::Dark}) {
                Settings settings;
                settings.language=selectedLanguage; settings.theme=selectedTheme;
                settingsStore.Preview(settings);
                ApplySettings();
                const auto prefix=L"language-"+std::to_wstring(static_cast<unsigned>(selectedLanguage))+
                    L"-theme-"+std::to_wstring(static_cast<unsigned>(selectedTheme));
                for (const UINT scale:{96u,120u,144u,192u}) {
                    dpi=scale; Fonts();
                    RECT bounds{0,0,Scale(windowWidth),Scale(windowHeight)};
                    AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPEDWINDOW,FALSE,0,dpi);
                    SetWindowPos(window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,
                        SWP_NOACTIVATE|SWP_NOZORDER);
                    Layout();
                    SnapshotWindow(window,directory/(prefix+L"-layout-dpi-"+std::to_wstring(dpi)+L".png"));
                }
                dpi=GetDpiForWindow(window); Fonts(); Layout();
                SettingsWindow gallerySettings(settingsStore);
                gallerySettings.SnapshotPages(window,directory/prefix);
                SafetyWindow gallerySafety(selectedLanguage);
                gallerySafety.Open(window,false);
                SnapshotWindow(gallerySafety.window(),directory/(prefix+L"-safety.png"));
                AcceptanceWindow galleryResults(selectedLanguage);
                galleryResults.Open(window,false);
                SnapshotWindow(galleryResults.window(),directory/(prefix+L"-results.png"));
            }
        // Offscreen scene frames (software WIC target): every scene, language and panel state.
        const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        struct ComScope { HRESULT result; ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); } } scope{com};
        GraphicsResources resources;
        for (unsigned s=0;s<sceneCount;++s)
            for (auto selectedLanguage:{Language::English,Language::Chinese,Language::Japanese})
                for (const float sceneDpi:{96.0f,144.0f}) {
                    auto scene=CreateScene(static_cast<SceneId>(s),Intensity::Normal);
                    scene->Resize(960,600); scene->Seed();
                    for (uint32_t key=0;key<12;++key) scene->Key('A'+key,true,false);
                    scene->Pointer(480,300); scene->Click(1); scene->Update(0.6);
                    const UINT width=static_cast<UINT>(960*sceneDpi/96),height=static_cast<UINT>(600*sceneDpi/96);
                    const auto base=L"scene-"+std::to_wstring(s)+L"-language-"+std::to_wstring(static_cast<unsigned>(selectedLanguage))+
                        L"-dpi-"+std::to_wstring(static_cast<unsigned>(sceneDpi));
                    FrameView view; view.language=selectedLanguage; view.pointer=true;
                    view.caption=Tr(Text::SessionHint,selectedLanguage);
                    RenderScenePng(resources,*scene,view,width,height,sceneDpi,directory/(base+L"-play.png"));
                    PlaySession play(300,s!=1); play.Activate(1); play.ToggleMenu();
                    view.session=&play;
                    RenderScenePng(resources,*scene,view,width,height,sceneDpi,directory/(base+L"-menu.png"));
                    PinPrompt pin{true,true,3,0}; view.pin=&pin;
                    RenderScenePng(resources,*scene,view,width,height,sceneDpi,directory/(base+L"-pin.png"));
                    PlaySession rest(1,s!=1); rest.Activate(1); rest.Update(5000);
                    view.pin=nullptr; view.session=&rest;
                    RenderScenePng(resources,*scene,view,width,height,sceneDpi,directory/(base+L"-rest.png"));
                    view.session=nullptr; view.objects=false; view.caption=Tr(Text::SecondaryCaption,selectedLanguage);
                    RenderScenePng(resources,*scene,view,width,height,sceneDpi,directory/(base+L"-secondary.png"));
                }
        // Aspect ratios (ultrawide, portrait, 16:10), age profiles and pointer styles.
        struct Shape { UINT width,height; float dpi; const wchar_t* name; };
        const Shape shapes[]={{2560,1080,96,L"ultrawide"},{1080,1920,96,L"portrait"},{2560,1600,192,L"wide-192dpi"}};
        for (unsigned s=0;s<sceneCount;++s)
            for (unsigned age=0;age<static_cast<unsigned>(AgeProfile::Count);++age)
                for (const auto& shape:shapes) {
                    auto scene=CreateScene(static_cast<SceneId>(s),SceneConfig{Intensity::Normal,static_cast<AgeProfile>(age)});
                    const float w=static_cast<float>(shape.width)*96/shape.dpi,h=static_cast<float>(shape.height)*96/shape.dpi;
                    scene->Resize(w,h); scene->Seed();
                    for (uint32_t key=0;key<8;++key) { scene->Key('A'+key,true,false); scene->Update(0.5); }
                    scene->Pointer(w*0.5f,h*0.55f); scene->Click(1); scene->Update(0.15);
                    FrameView view; view.language=Language::English; view.pointer=true; view.captionBottom=true;
                    view.pointerStyle=static_cast<PointerStyle>(age%3); view.pointerScale=PointerScale(age);
                    view.caption=Tr(Text::SessionHint,Language::English);
                    RenderScenePng(resources,*scene,view,shape.width,shape.height,shape.dpi,
                        directory/(L"scene-"+std::to_wstring(s)+L"-age-"+std::to_wstring(age)+L"-"+shape.name+L".png"));
                }
        std::ofstream note(directory/L"METHOD.txt");
        note<<"source=WM_PRINT client rendering of the application's own hidden windows; scene frames rendered offscreen with a software WIC target\n"
            <<"language=English, Simplified Chinese, Japanese\ntheme=light,dark\n"
            <<"main_layout_dpi=96,120,144,192 (layout/font emulation, not a physical mixed-DPI test)\n"
            <<"scene_dpi=96,144\naspect_ratios=16:10 (960x600), ultrawide 2560x1080, portrait 1080x1920, 2560x1600 at 192 DPI\n"
            <<"age_profiles=Baby,Toddler,Explorer\npointer_styles=soft circle,star,paw\naudio=not initialized\nsettings_dpi=actual window DPI\nhooks_installed=0\nraw_input_registered=0\n"
            <<"user_configuration_saved=0\nsystem_settings_changed=0\n";
    }
};
LRESULT CALLBACK WindowProc(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
    auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if (message==WM_NCCREATE) {
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->window=window;
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    if (!app) return DefWindowProcW(window,message,w,l);
    try {
        if (message==SingleInstance::ShowMessage()) { app->ShowParent(); return 0; }
        if (message==TrayIcon::ExplorerCreated()) { if (app->instance) app->tray.Add(window,app->smallIcon,trayMessage); return 0; }
        switch (message) {
        case WM_CREATE:
            app->CreateControls();
            if (!WTSRegisterSessionNotification(window,NOTIFY_FOR_THIS_SESSION))
                throw std::runtime_error("Session notifications unavailable.");
            app->Pump(app->ipcSmoke || app->measureHost || app->measureIdle || app->measureTray);
            return 0;
        case settingsChangedMessage:
            if (app->scenePreview) app->scenePreview->Close();
            app->ApplySettings(); return 0;
        case showResultsMessage: app->OpenResults(); return 0;
        case resultsChangedMessage:
            app->ApplyGate();
            if (app->safetyWindow) app->safetyWindow->Refresh(true);
            return 0;
        case safetyCheckMessage: app->OpenSafety(); return 0;
        case runSafetyTestMessage: app->Begin(true); return 0;
        case trayMessage:
            if (LOWORD(l)==WM_CONTEXTMENU || LOWORD(l)==WM_RBUTTONUP) app->TrayMenu();
            else if (LOWORD(l)==WM_LBUTTONUP || LOWORD(l)==WM_LBUTTONDBLCLK || LOWORD(l)==NIN_SELECT || LOWORD(l)==NIN_KEYSELECT) app->ShowParent();
            return 0;
        case WM_COMMAND:
            if (LOWORD(w)==durationId && HIWORD(w)==CBN_SELCHANGE && app->Idle()) {
                const auto selected=SendMessageW(app->durationChoice,CB_GETCURSEL,0,0);
                if (selected>=0 && selected<5) {
                    if (durationChoices[selected]==0 && !app->gate.open()) {
                        app->ApplyGate();
                        MessageBoxW(window,GateText(app->gate,app->language()).c_str(),L"KidLock",MB_OK|MB_ICONINFORMATION);
                    } else {
                        auto settings=app->settingsStore.get(); settings.durationSeconds=durationChoices[selected];
                        app->SaveSettings(settings);
                    }
                }
            }
            else if (LOWORD(w)==ageId && HIWORD(w)==CBN_SELCHANGE && app->Idle()) {
                const auto selected=SendMessageW(app->ageChoice,CB_GETCURSEL,0,0);
                if (selected>=0 && selected<3) {
                    auto settings=app->settingsStore.get(); settings.ageProfile=static_cast<unsigned>(selected);
                    app->SaveSettings(settings);
                    if (app->scenePreview) app->scenePreview->Close();
                    app->previewScene.reset(); InvalidateRect(app->preview,nullptr,FALSE);
                }
            }
            else if (LOWORD(w)==displayId && HIWORD(w)==CBN_SELCHANGE && app->Idle()) {
                auto settings=app->settingsStore.get();
                ReadDisplayChoice(SendMessageW(app->displayChoice,CB_GETCURSEL,0,0),app->monitors,settings);
                app->SaveSettings(settings); app->ApplySummary();
            }
            else if (LOWORD(w)==safetyId) app->OpenSafety();
            else if (LOWORD(w)==startId) app->Begin(false);
            else if (LOWORD(w)==previewId && HIWORD(w)==STN_CLICKED) app->OpenPreview();
            else if (LOWORD(w)==previousId) app->StepScene(-1);
            else if (LOWORD(w)==nextId) app->StepScene(1);
            else if (LOWORD(w)==settingsId) app->OpenSettings();
            else if (LOWORD(w)==exitId) { app->exitRequested=true; SendMessageW(window,WM_CLOSE,0,0); }
            return 0;
        case WM_TIMER: app->Tick(); return 0;
        case WM_CTLCOLORSTATIC: {
            const HWND control=reinterpret_cast<HWND>(l);
            SetBkMode(reinterpret_cast<HDC>(w),TRANSPARENT);
            const bool secondary=control==app->classification || control==app->description ||
                control==app->gateInfo || control==app->version || control==app->ageNote;
            SetTextColor(reinterpret_cast<HDC>(w),secondary?app->theme.palette().secondary:app->theme.palette().text);
            return reinterpret_cast<LRESULT>(app->theme.background());
        }
        case WM_MEASUREITEM:
            if (reinterpret_cast<MEASUREITEMSTRUCT*>(l)->CtlType==ODT_COMBOBOX) {
                reinterpret_cast<MEASUREITEMSTRUCT*>(l)->itemHeight=static_cast<UINT>(app->Scale(24)); return TRUE;
            } break;
        case WM_DRAWITEM:
            if (reinterpret_cast<DRAWITEMSTRUCT*>(l)->CtlType==ODT_COMBOBOX) {
                DrawCombo(*reinterpret_cast<DRAWITEMSTRUCT*>(l),app->theme.palette()); return TRUE;
            }
            if (w==previewId) { app->Preview(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE; }
            if (reinterpret_cast<DRAWITEMSTRUCT*>(l)->CtlType==ODT_BUTTON) {
                DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l),app->theme.palette(),
                    reinterpret_cast<DRAWITEMSTRUCT*>(l)->hwndItem==app->start); return TRUE;
            }
            break;
        case WM_ERASEBKGND: {
            RECT client{}; GetClientRect(window,&client);
            FillRect(reinterpret_cast<HDC>(w),&client,app->theme.background()); return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{}; HDC dc=BeginPaint(window,&paint);
            app->DrawChrome(dc); EndPaint(window,&paint); return 0;
        }
        case WM_PRINTCLIENT: app->DrawChrome(reinterpret_cast<HDC>(w)); return 0;
        case WM_THEMECHANGED: case WM_SETTINGCHANGE:
            if (app->Idle()) app->ApplySettings(); return 0;
        case WM_SIZE:
            if (w==SIZE_MINIMIZED) app->ReleasePreviewResources(); else app->Layout();
            return 0;
        case WM_DPICHANGED: {
            app->Cancel(Text::StatusScaleChange);
            app->dpi=HIWORD(w); app->Fonts();
            const auto& rect=*reinterpret_cast<RECT*>(l);
            SetWindowPos(window,nullptr,rect.left,rect.top,rect.right-rect.left,
                rect.bottom-rect.top,SWP_NOZORDER|SWP_NOACTIVATE); app->Layout(); return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* limits=reinterpret_cast<MINMAXINFO*>(l);
            RECT minimum{0,0,app->Scale(windowWidth),app->Scale(windowHeight)};
            AdjustWindowRectExForDpi(&minimum,WS_OVERLAPPEDWINDOW,FALSE,0,app->dpi);
            limits->ptMinTrackSize={minimum.right-minimum.left,minimum.bottom-minimum.top}; return 0;
        }
        case WM_DISPLAYCHANGE:
            app->Cancel(Text::StatusSystemChange);
            if (app->Idle()) app->ApplyDisplays();
            return 0;
        case WM_DEVICECHANGE: case WM_WTSSESSION_CHANGE: {
            const auto action=message==WM_DEVICECHANGE?ClassifyDeviceChange(w):ClassifySession(w);
            if (action==SystemAction::Recover) app->Cancel(Text::StatusSystemChange);
            return message==WM_DEVICECHANGE?TRUE:0;
        }
        case WM_POWERBROADCAST:
            if (ClassifyPower(w)==SystemAction::Recover) app->Cancel(Text::StatusPowerChange);
            return TRUE;
        case WM_QUERYENDSESSION: app->RecoverNow(); return TRUE;
        case WM_ENDSESSION:
            if (w) { app->RecoverNow(); app->SavePlacement(); DestroyWindow(window); } return 0;
        case WM_CLOSE:
            app->SavePlacement();
            if (!app->exitRequested && app->settingsStore.get().closeToTray && app->tray.available()) {
                app->Cancel(Text::StatusSystemChange); app->EnterTray(); return 0;
            }
            app->exitRequested=true; app->RecoverNow(); DestroyWindow(window); return 0;
        case WM_DESTROY:
            app->Pump(false); WTSUnRegisterSessionNotification(window); app->tray.Remove();
            app->RecoverNow(); app->CloseSecondary(); PostQuitMessage(app->result); return 0;
        default: break;
        }
    } catch (...) { app->Fail(); }
    return DefWindowProcW(window,message,w,l);
}
// Hidden Safety Check window: waits for its unarmed IPC handshake, then reports.
int SafetySmoke(App& app) {
    SafetyWindow safety(Language::English);
    safety.Open(app.window,false);
    const uint64_t started=Now();
    MSG message{};
    while (safety.checking() && Now()-started<8000) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,50,QS_ALLINPUT);
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    return safety.compatible() && !safety.checking()?0:2;
}
int Run(PWSTR,int show) {
    App app;
    int argumentCount=0;
    LPWSTR* arguments=CommandLineToArgvW(GetCommandLineW(),&argumentCount);
    if (!arguments) return 2;
    const std::wstring argument=argumentCount==2?arguments[1]:L"";
    LocalFree(arguments);
    if (argumentCount<1 || argumentCount>2) return 2;
    app.smoke=argument==L"--smoke-test";
    app.ipcSmoke=argument==L"--ipc-smoke-test";
    app.sceneSmoke=argument==L"--scene-smoke-test";
    app.renderBenchmark=argument==L"--render-benchmark";
    app.acceptanceSmoke=argument==L"--acceptance-smoke-test";
    app.settingsSmoke=argument==L"--settings-smoke-test";
    app.safetySmoke=argument==L"--safety-check-smoke-test";
    app.uiGallery=argument==L"--ui-gallery";
    app.offscreenBenchmark=argument==L"--offscreen-benchmark";
    app.measureIdle=argument==L"--measure-idle";
    app.measureHost=argument==L"--measure-idle-host";
    app.measureTray=argument==L"--measure-tray";
    app.endurance=argument==L"--endurance-smoke-test";
    if (!argument.empty() && !app.smoke && !app.ipcSmoke && !app.sceneSmoke && !app.renderBenchmark &&
        !app.acceptanceSmoke && !app.settingsSmoke && !app.safetySmoke && !app.uiGallery && !app.offscreenBenchmark &&
        !app.measureIdle && !app.measureHost && !app.measureTray && !app.endurance) return 2;
    app.normal=argument.empty();
    if (app.measureTray) {
        // Same single-instance and tray icon as a normal start, never a second real instance.
        app.instance=std::make_unique<SingleInstance>();
        if (!app.instance->first()) return 2;
    }
    if (app.normal) {
        app.instance=std::make_unique<SingleInstance>();
        if (!app.instance->first()) { SingleInstance::ShowExisting(); return 0; }
        app.settingsStore.Load(true);
        if (app.settingsStore.readError()) app.NoteF(L"settings: unreadable file replaced by defaults in memory");
        else if (app.settingsStore.loadedSchema()!=settingsSchema)
            app.NoteF(L"settings: migrated from schema %u to schema %u",app.settingsStore.loadedSchema(),settingsSchema);
    }
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES};
    if (!InitCommonControlsEx(&common)) return 3;
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        return 3;
    WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls);
    cls.hInstance=GetModuleHandleW(nullptr); cls.lpfnWndProc=WindowProc;
    cls.lpszClassName=L"KidLock.Parent"; cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.hbrBackground=nullptr;
    if (!RegisterClassExW(&cls)) return 4;
    const UINT dpi=GetDpiForSystem();
    RECT bounds{0,0,MulDiv(windowWidth,static_cast<int>(dpi),96),MulDiv(windowHeight,static_cast<int>(dpi),96)};
    AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPEDWINDOW,FALSE,0,dpi);
    HWND window=CreateWindowExW(0,cls.lpszClassName,L"KidLock",
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,
        bounds.bottom-bounds.top,nullptr,nullptr,cls.hInstance,&app);
    if (!window || app.result) return 5;
    app.windowReadyMs=Now()-app.programStarted;
    if (app.uiGallery) {
        try { app.Gallery(); } catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.settingsSmoke) {
        try { SettingsWindow settings(app.settingsStore); settings.Open(window,false); }
        catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.safetySmoke) {
        try { app.result=SafetySmoke(app); } catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.offscreenBenchmark) {
        try {
            const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            struct ComScope { HRESULT result; ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); } } scope{com};
            const auto directory=DiagnosticsDirectory();
            std::filesystem::create_directories(directory);
            ScenePreview::OffscreenBenchmark(directory/(L"offscreen-benchmark-"+std::to_wstring(GetCurrentProcessId())+L".csv"));
        } catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.endurance) {
        try {
            const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            struct ComScope { HRESULT result; ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); } } scope{com};
            const auto directory=DiagnosticsDirectory();
            std::filesystem::create_directories(directory);
            app.result=ScenePreview::Endurance(directory/(L"endurance-"+std::to_wstring(GetCurrentProcessId())+L".csv"))?0:2;
        } catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.renderBenchmark) {
        try { ScenePreview preview; preview.Benchmark(window); }
        catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.acceptanceSmoke) {
        try { AcceptanceWindow results; results.Open(window,false); }
        catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.sceneSmoke) {
        try { ScenePreview preview; app.result=preview.GraphicsSmoke(window)?0:2; }
        catch (...) { app.result=2; }
        DestroyWindow(window);
    } else if (app.smoke) DestroyWindow(window);
    else if (app.ipcSmoke) { app.session=std::make_unique<HostSession>(Mode::Keyboard,false); app.Pump(true); }
    else if (app.measureHost) { app.session=std::make_unique<HostSession>(Mode::Keyboard,false,nullptr,nullptr,true); app.Pump(true); }
    else if (app.measureIdle) { /* Hidden, unarmed idle baseline exits on its own deadline. */ }
    else if (app.measureTray) { ShowWindow(window,SW_SHOWNOACTIVATE); UpdateWindow(window); }
    else { app.RestorePlacement(); ShowWindow(window,show); UpdateWindow(window); }
    MSG message{};
    BOOL status=0;
    while ((status=GetMessageW(&message,nullptr,0,0))>0) {
        if (!IsDialogMessageW(window,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    return status<0?6:app.result;
}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR command,int show) {
    try { return Run(command,show); }
    catch (...) {
        if (wcsstr(command,L"--")!=nullptr) return 1;
        MessageBoxW(nullptr,kidlock::Tr(kidlock::Text::StatusStartFailed),
            L"KidLock",MB_OK|MB_ICONERROR); return 1;
    }
}
