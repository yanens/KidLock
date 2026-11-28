#pragma once
#include "../application/settings.h"
#include "../application/manual_results.h"
#include "../application/diagnostic_summary.h"
#include <psapi.h>
#include "kidlock_version.h"
#include "messages.h"
#include "safety_text.h"
#include "display_choice.h"
#include "pin_dialog.h"
#include "scene_preview.h"
#include "../audio/audio.h"
#include <commctrl.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <vector>
#include "snapshot.h"

namespace kidlock {
constexpr uint32_t durationChoices[]={180,300,600,900,0};
inline int DurationIndex(uint32_t seconds) noexcept {
    for (int i=0;i<5;++i) if (durationChoices[i]==seconds) return i;
    return 1;
}
// Fills a duration combo. Unlimited is listed but marked as locked while the recovery gate
// is closed; selecting it then falls back to the previous timed duration.
inline void FillDuration(HWND combo,uint32_t seconds,bool gateOpen,Language language) {
    SendMessageW(combo,CB_RESETCONTENT,0,0);
    for (const auto key:{Text::Minutes3,Text::Minutes5,Text::Minutes10,Text::Minutes15})
        SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(key,language)));
    SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(gateOpen?Text::Unlimited:Text::UnlimitedLocked,language)));
    SendMessageW(combo,CB_SETCURSEL,static_cast<WPARAM>(DurationIndex(seconds==0 && !gateOpen?300:seconds)),0);
}
class SettingsWindow final {
    HWND window_=nullptr,parent_=nullptr,tabs_=nullptr;
    HWND language_=nullptr,appearance_=nullptr,close_=nullptr,scene_=nullptr,intensity_=nullptr,display_=nullptr,duration_=nullptr;
    HWND sensitivity_=nullptr,sensitivityValue_=nullptr,pointer_=nullptr,keyboard_=nullptr,mouse_=nullptr;
    HWND pinStatus_=nullptr,pinSet_=nullptr,pinChange_=nullptr,pinDisable_=nullptr,pinReset_=nullptr;
    HWND age_=nullptr,prompts_=nullptr,pointerStyle_=nullptr,pointerSize_=nullptr;
    HWND sound_=nullptr,volume_=nullptr,volumeValue_=nullptr,mute_=nullptr;
    std::unique_ptr<audio::AudioEngine> testSound_;   // created only by "Play test sound"
    HFONT font_=nullptr,heading_=nullptr;
    SettingsStore& store_;
    Theme theme_;
    std::vector<Monitor> monitors_;
    GateStatus gate_;
    static constexpr int pageCount=6;
    std::array<std::vector<HWND>,pageCount> pages_;
    std::array<int,pageCount> heights_{};
    UINT dpi_=96;
    Language language() const noexcept { return store_.get().language; }
    int Scale(int v) const noexcept { return MulDiv(v,static_cast<int>(dpi_),96); }
    HWND Add(int page,const wchar_t* cls,const wchar_t* text,DWORD style,
        int x,int y,int width,int height,int id=0) {
        const bool button=_wcsicmp(cls,L"BUTTON")==0;
        if (button && ((style&BS_TYPEMASK)==BS_PUSHBUTTON || (style&BS_TYPEMASK)==BS_DEFPUSHBUTTON))
            style=(style&~DWORD(BS_TYPEMASK))|BS_OWNERDRAW;
        if (_wcsicmp(cls,L"COMBOBOX")==0) style|=CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;
        HWND result=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,
            Scale(x),Scale(y),Scale(width),Scale(height),window_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        if (!result) throw std::runtime_error("Settings control unavailable.");
        SendMessageW(result,WM_SETFONT,reinterpret_cast<WPARAM>(font_),TRUE);
        if (button && (style&BS_TYPEMASK)==BS_AUTOCHECKBOX) SetWindowTheme(result,L"",L"");
        if (button && (style&BS_TYPEMASK)==BS_OWNERDRAW) SetWindowSubclass(result,ButtonHover,1,0);
        if (page>=0) {
            pages_[static_cast<size_t>(page)].push_back(result);
            // A combo box's height includes its closed drop-down list; only the field counts.
            const int visible=_wcsicmp(cls,L"COMBOBOX")==0?std::min(height,36):height;
            heights_[static_cast<size_t>(page)]=std::max(heights_[static_cast<size_t>(page)],y+visible);
        }
        return result;
    }
    HWND Heading(int page,Text text,int y) {
        HWND control=Add(page,L"STATIC",Tr(text,language()),SS_LEFT,24,y,440,26);
        SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(heading_),TRUE);
        return control;
    }
    HWND Combo(int page,Text label,std::initializer_list<Text> items,int y,int selected) {
        Add(page,L"STATIC",Tr(label,language()),SS_LEFT,24,y,440,22);
        HWND control=Add(page,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,24,y+28,440,240);
        for (auto item:items) SendMessageW(control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(item,language())));
        SendMessageW(control,CB_SETCURSEL,static_cast<WPARAM>(selected),0);
        return control;
    }
    void SelectPage() noexcept {
        const int selected=std::max(0,TabCtrl_GetCurSel(tabs_));
        const int height=std::max(300,heights_[static_cast<size_t>(selected)]+86);
        RECT bounds{0,0,Scale(488),Scale(height)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,0,dpi_);
        SetWindowPos(window_,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        MoveWindow(GetDlgItem(window_,1),Scale(234),Scale(height-58),Scale(110),Scale(38),TRUE);
        MoveWindow(GetDlgItem(window_,2),Scale(354),Scale(height-58),Scale(110),Scale(38),TRUE);
        for (size_t page=0;page<pages_.size();++page)
            for (auto control:pages_[page]) ShowWindow(control,static_cast<int>(page)==selected?SW_SHOW:SW_HIDE);
    }
    void RefreshPin() noexcept {
        const bool on=store_.get().pinEnabled;
        SetWindowTextW(pinStatus_,Tr(on?Text::PinOn:Text::PinOff,language()));
        EnableWindow(pinSet_,!on); EnableWindow(pinChange_,on); EnableWindow(pinDisable_,on); EnableWindow(pinReset_,on);
    }
    void Create() {
        dpi_=GetDpiForWindow(window_);
        font_=CreateFontW(-Scale(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        heading_=CreateFontW(-Scale(17),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        theme_.Reset(store_.get().theme); theme_.Chrome(window_);
        monitors_=MonitorsOrEmpty();
        gate_=LoadGate(DataDirectory());
        tabs_=Add(-1,WC_TABCONTROLW,L"",WS_TABSTOP,16,16,456,36);
        for (const auto label:{Text::General,Text::ChildTab,Text::Input,Text::SoundTab,Text::SafetyTab,Text::Advanced}) {
            TCITEMW item{}; item.mask=TCIF_TEXT; item.pszText=const_cast<LPWSTR>(Tr(label,language()));
            TabCtrl_InsertItem(tabs_,TabCtrl_GetItemCount(tabs_),&item);
        }
        const auto& settings=store_.get();
        // General
        language_=Combo(0,Text::Language,{Text::System,Text::English,Text::Chinese,Text::Japanese},76,static_cast<int>(settings.language));
        appearance_=Combo(0,Text::Theme,{Text::System,Text::Light,Text::Dark},160,static_cast<int>(settings.theme));
        close_=Combo(0,Text::CloseBehavior,{Text::ExitOnClose,Text::TrayOnClose},244,settings.closeToTray?1:0);
        // Child Mode: what the child sees, how it responds, and for how long.
        scene_=Combo(1,Text::Scene,{Text::SceneBalloon,Text::SceneForest,Text::SceneOcean},76,static_cast<int>(ClampScene(settings.scene)));
        age_=Combo(1,Text::AgeProfile,{Text::AgeBaby,Text::AgeToddler,Text::AgeExplorer},160,static_cast<int>(ClampAgeProfile(settings.ageProfile)));
        Add(1,L"STATIC",Tr(Text::AgeReminder,language()),SS_LEFT,24,218,440,40);
        prompts_=Add(1,L"BUTTON",Tr(Text::Prompts,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,260,440,30);
        SendMessageW(prompts_,BM_SETCHECK,settings.prompts?BST_CHECKED:BST_UNCHECKED,0);
        intensity_=Combo(1,Text::Intensity,{Text::Gentle,Text::Normal,Text::Lively},304,static_cast<int>(ClampIntensity(settings.intensity)));
        Add(1,L"STATIC",Tr(Text::Display,language()),SS_LEFT,24,388,440,22);
        display_=Add(1,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,24,416,440,240);
        FillDisplayChoice(display_,monitors_,settings,language());
        Add(1,L"STATIC",Tr(Text::Duration,language()),SS_LEFT,24,472,440,22);
        duration_=Add(1,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,24,500,440,220,20);
        FillDuration(duration_,settings.durationSeconds,gate_.open(),language());
        Add(1,L"STATIC",Tr(Text::ContinuousHint,language()),SS_LEFT,24,550,440,48);
        // Input: the virtual pointer never moves the real cursor.
        pointer_=Add(2,L"BUTTON",Tr(Text::Visible,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,76,440,30);
        SendMessageW(pointer_,BM_SETCHECK,settings.pointer?BST_CHECKED:BST_UNCHECKED,0);
        pointerStyle_=Combo(2,Text::PointerStyle,{Text::PointerSoft,Text::PointerStar,Text::PointerPaw},118,
            static_cast<int>(std::min(2u,settings.pointerStyle)));
        pointerSize_=Combo(2,Text::PointerSize,{Text::SizeSmall,Text::SizeMedium,Text::SizeLarge},202,
            static_cast<int>(std::min(2u,settings.pointerSize)));
        Add(2,L"STATIC",Tr(Text::Sensitivity,language()),SS_LEFT,24,286,440,22);
        sensitivity_=Add(2,TRACKBAR_CLASSW,Tr(Text::Sensitivity,language()),TBS_AUTOTICKS|WS_TABSTOP,
            24,316,368,40,16);
        SendMessageW(sensitivity_,TBM_SETRANGE,TRUE,MAKELPARAM(2,30));
        SendMessageW(sensitivity_,TBM_SETTICFREQ,4,0);
        SendMessageW(sensitivity_,TBM_SETPOS,TRUE,static_cast<LPARAM>(std::lround(settings.sensitivity*10)));
        wchar_t sensitivityText[32]{}; swprintf_s(sensitivityText,L"%.1fx",settings.sensitivity);
        sensitivityValue_=Add(2,L"STATIC",sensitivityText,SS_LEFT,408,324,56,24);
        keyboard_=Add(2,L"BUTTON",Tr(Text::KeyboardEffects,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,380,440,30);
        mouse_=Add(2,L"BUTTON",Tr(Text::MouseEffects,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,420,440,30);
        SendMessageW(keyboard_,BM_SETCHECK,settings.keyboardEffects?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(mouse_,BM_SETCHECK,settings.mouseEffects?BST_CHECKED:BST_UNCHECKED,0);
        // Sound: optional, off by default, never on any safety path.
        sound_=Add(3,L"BUTTON",Tr(Text::SoundEnable,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,76,440,30);
        SendMessageW(sound_,BM_SETCHECK,settings.sound?BST_CHECKED:BST_UNCHECKED,0);
        Add(3,L"STATIC",Tr(Text::Volume,language()),SS_LEFT,24,120,440,22);
        volume_=Add(3,TRACKBAR_CLASSW,Tr(Text::Volume,language()),TBS_AUTOTICKS|WS_TABSTOP,24,150,368,40,41);
        SendMessageW(volume_,TBM_SETRANGE,TRUE,MAKELPARAM(0,10));
        SendMessageW(volume_,TBM_SETTICFREQ,1,0);
        SendMessageW(volume_,TBM_SETPOS,TRUE,static_cast<LPARAM>((std::min(100u,settings.volume)+5)/10));
        wchar_t volumeText[16]{}; swprintf_s(volumeText,L"%u%%",std::min(100u,settings.volume));
        volumeValue_=Add(3,L"STATIC",volumeText,SS_LEFT,408,158,56,24);
        mute_=Add(3,L"BUTTON",Tr(Text::Mute,language()),BS_AUTOCHECKBOX|WS_TABSTOP,24,206,440,30);
        SendMessageW(mute_,BM_SETCHECK,settings.mute?BST_CHECKED:BST_UNCHECKED,0);
        Add(3,L"BUTTON",Tr(Text::TestSound,language()),BS_PUSHBUTTON|WS_TABSTOP,24,250,210,38,40);
        Add(3,L"STATIC",Tr(Text::SoundNote,language()),SS_LEFT,24,306,440,96);
        // Safety
        Add(4,L"STATIC",EmergencyText(language()).c_str(),SS_LEFT,24,72,440,72);
        Add(4,L"STATIC",GateText(gate_,language()).c_str(),SS_LEFT,24,150,440,72);
        Add(4,L"BUTTON",Tr(Text::Safety,language()),BS_PUSHBUTTON|WS_TABSTOP,24,228,210,38,10);
        Add(4,L"BUTTON",Tr(Text::Results,language()),BS_PUSHBUTTON|WS_TABSTOP,250,228,214,38,11);
        Heading(4,Text::PinSection,286);
        pinStatus_=Add(4,L"STATIC",L"",SS_LEFT,24,316,440,22);
        Add(4,L"STATIC",Tr(Text::PinExplain,language()),SS_LEFT,24,342,440,44);
        pinSet_=Add(4,L"BUTTON",Tr(Text::PinEnable,language()),BS_PUSHBUTTON|WS_TABSTOP,24,392,210,36,30);
        pinChange_=Add(4,L"BUTTON",Tr(Text::PinChange,language()),BS_PUSHBUTTON|WS_TABSTOP,250,392,214,36,31);
        pinDisable_=Add(4,L"BUTTON",Tr(Text::PinDisable,language()),BS_PUSHBUTTON|WS_TABSTOP,24,436,210,36,32);
        pinReset_=Add(4,L"BUTTON",Tr(Text::PinReset,language()),BS_PUSHBUTTON|WS_TABSTOP,250,436,214,36,33);
        RefreshPin();
        // Advanced
        Add(5,L"BUTTON",Tr(Text::OpenLogs,language()),BS_PUSHBUTTON|WS_TABSTOP,24,76,440,38,12);
        Add(5,L"BUTTON",Tr(Text::CopySummary,language()),BS_PUSHBUTTON|WS_TABSTOP,24,132,440,38,13);
        Add(5,L"BUTTON",Tr(Text::RestoreDefaults,language()),BS_PUSHBUTTON|WS_TABSTOP,24,188,440,38,14);
        Add(5,L"BUTTON",Tr(Text::About,language()),BS_PUSHBUTTON|WS_TABSTOP,24,244,440,38,15);
        Add(-1,L"BUTTON",Tr(Text::Save,language()),BS_DEFPUSHBUTTON|WS_TABSTOP,234,560,110,38,1);
        Add(-1,L"BUTTON",Tr(Text::Cancel,language()),BS_PUSHBUTTON|WS_TABSTOP,354,560,110,38,2);
        SelectPage();
    }
    void Save() {
        Settings settings=store_.get();
        settings.language=static_cast<Language>(SendMessageW(language_,CB_GETCURSEL,0,0));
        settings.theme=static_cast<ThemeChoice>(SendMessageW(appearance_,CB_GETCURSEL,0,0));
        settings.closeToTray=SendMessageW(close_,CB_GETCURSEL,0,0)==1;
        settings.scene=static_cast<unsigned>(ClampScene(static_cast<unsigned>(SendMessageW(scene_,CB_GETCURSEL,0,0))));
        settings.intensity=static_cast<unsigned>(ClampIntensity(static_cast<unsigned>(SendMessageW(intensity_,CB_GETCURSEL,0,0))));
        settings.ageProfile=static_cast<unsigned>(ClampAgeProfile(static_cast<unsigned>(SendMessageW(age_,CB_GETCURSEL,0,0))));
        settings.prompts=SendMessageW(prompts_,BM_GETCHECK,0,0)==BST_CHECKED;
        settings.pointerStyle=std::min(2u,static_cast<unsigned>(SendMessageW(pointerStyle_,CB_GETCURSEL,0,0)));
        settings.pointerSize=std::min(2u,static_cast<unsigned>(SendMessageW(pointerSize_,CB_GETCURSEL,0,0)));
        const bool soundWasOff=!settings.sound;
        settings.sound=SendMessageW(sound_,BM_GETCHECK,0,0)==BST_CHECKED;
        settings.mute=SendMessageW(mute_,BM_GETCHECK,0,0)==BST_CHECKED;
        settings.volume=VolumeControl();
        // First enable starts from the conservative default rather than a stale zero.
        if (settings.sound && soundWasOff && settings.volume==0) settings.volume=audio::defaultVolume;
        ReadDisplayChoice(SendMessageW(display_,CB_GETCURSEL,0,0),monitors_,settings);
        const auto duration=SendMessageW(duration_,CB_GETCURSEL,0,0);
        if (duration<0 || duration>=5) throw std::runtime_error("Invalid session duration.");
        if (durationChoices[duration]!=0 || gate_.open()) settings.durationSeconds=durationChoices[duration];
        settings.pointer=SendMessageW(pointer_,BM_GETCHECK,0,0)==BST_CHECKED;
        settings.keyboardEffects=SendMessageW(keyboard_,BM_GETCHECK,0,0)==BST_CHECKED;
        settings.mouseEffects=SendMessageW(mouse_,BM_GETCHECK,0,0)==BST_CHECKED;
        const auto selected=SendMessageW(sensitivity_,TBM_GETPOS,0,0);
        if (selected<2 || selected>30) throw std::runtime_error("Sensitivity outside range.");
        settings.sensitivity=static_cast<float>(selected)/10.0f;
        store_.Save(settings);
        PostMessageW(parent_,settingsChangedMessage,0,0);
        DestroyWindow(window_);
    }
    unsigned VolumeControl() const noexcept {
        const auto position=SendMessageW(volume_,TBM_GETPOS,0,0);
        return static_cast<unsigned>(std::clamp<LRESULT>(position,0,10))*10;
    }
    // Plays one chime at the chosen (unsaved) volume. Only on an explicit parent click.
    void TestSound() {
        if (SendMessageW(mute_,BM_GETCHECK,0,0)==BST_CHECKED) return;
        audio::AudioSettings test{true,VolumeControl(),false};
        if (!test.Audible()) return;
        testSound_.reset();
        testSound_=std::make_unique<audio::AudioEngine>(test);
        testSound_->Request(SoundId::Chime,Now());
        testSound_->Pump();
    }
    void SavePinFlag(bool enabled) {
        Settings settings=store_.get(); settings.pinEnabled=enabled; store_.Save(settings);
        RefreshPin();
        PostMessageW(parent_,settingsChangedMessage,0,0);
    }
    void PinAction(int id) {
        PinStore pins;
        PinRecord existing{};
        const bool present=pins.Load(existing)==PinState::Present;
        if (id==33) {
            if (MessageBoxW(window_,Tr(Text::PinResetConfirm,language()),Tr(Text::PinDialogTitle,language()),
                MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) return;
            pins.Remove(); SavePinFlag(false);
            MessageBoxW(window_,Tr(Text::PinRemoved,language()),Tr(Text::PinDialogTitle,language()),MB_OK|MB_ICONINFORMATION);
            return;
        }
        const auto kind=id==30?PinDialog::Kind::Set:(id==31?PinDialog::Kind::Change:PinDialog::Kind::Disable);
        if (kind!=PinDialog::Kind::Set && !present) {
            // Unreadable or missing PIN file: protection is already off; offer a fresh PIN.
            pins.Remove(); SavePinFlag(false);
            MessageBoxW(window_,Tr(Text::PinStorageWarning,language()),Tr(Text::PinDialogTitle,language()),MB_OK|MB_ICONWARNING);
            return;
        }
        PinDialog dialog(kind,present?&existing:nullptr,language());
        if (!dialog.Run(window_)) return;
        if (kind==PinDialog::Kind::Disable) {
            pins.Remove(); SavePinFlag(false);
            MessageBoxW(window_,Tr(Text::PinRemoved,language()),Tr(Text::PinDialogTitle,language()),MB_OK|MB_ICONINFORMATION);
        } else {
            pins.Save(dialog.result()); SavePinFlag(true);
            MessageBoxW(window_,Tr(Text::PinSaved,language()),Tr(Text::PinDialogTitle,language()),MB_OK|MB_ICONINFORMATION);
        }
    }
    // Windows build from the registry (read only), e.g. "26100.2605 (24H2)".
    static std::wstring WindowsBuild() {
        wchar_t build[32]{},display[32]{}; DWORD ubr=0;
        DWORD size=sizeof(build);
        constexpr const wchar_t* key=L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
        if (RegGetValueW(HKEY_LOCAL_MACHINE,key,L"CurrentBuildNumber",RRF_RT_REG_SZ,nullptr,build,&size)!=ERROR_SUCCESS) return L"unknown";
        size=sizeof(ubr); RegGetValueW(HKEY_LOCAL_MACHINE,key,L"UBR",RRF_RT_REG_DWORD,nullptr,&ubr,&size);
        size=sizeof(display); RegGetValueW(HKEY_LOCAL_MACHINE,key,L"DisplayVersion",RRF_RT_REG_SZ,nullptr,display,&size);
        std::wstring text=std::wstring(L"build ")+build+L"."+std::to_wstring(ubr);
        if (*display) text+=std::wstring(L" (")+display+L")";
        return text;
    }
    void CopySummary() {
        DiagnosticInfo info;
        info.version=KIDLOCK_WIDEN(KIDLOCK_DISPLAY_VERSION); info.classification=KIDLOCK_WIDEN(KIDLOCK_CLASSIFICATION);
        info.windows=WindowsBuild(); info.monitors=static_cast<unsigned>(monitors_.size());
        wchar_t module[MAX_PATH]{};
        info.buildId=L"development build (no BUILD_INFO.txt)";
        if (GetModuleFileNameW(nullptr,module,MAX_PATH)) {
            try { info.buildId=BuildIdentifier(ReadBoundedText(std::filesystem::path(module).parent_path()/L"BUILD_INFO.txt")); } catch (...) {}
        }
        try { info.lastEnd=LastSessionEnd(ReadBoundedText(DiagnosticsDirectory()/L"timings.csv",128*1024)); }
        catch (...) { info.lastEnd=L"no armed session recorded"; }
        PROCESS_MEMORY_COUNTERS memory{};
        if (K32GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory)))
            info.workingSetMiB=static_cast<double>(memory.WorkingSetSize)/(1024.0*1024.0);
        const auto summary=DiagnosticSummary(info,store_.get(),gate_);
        if (!OpenClipboard(window_)) return;
        struct ClipboardClose { ~ClipboardClose() { CloseClipboard(); } } close;
        const size_t bytes=(summary.size()+1)*sizeof(wchar_t);
        HGLOBAL global=GlobalAlloc(GMEM_MOVEABLE,bytes);
        if (!global) return;
        void* data=GlobalLock(global);
        if (!data) { GlobalFree(global); return; }
        memcpy(data,summary.c_str(),bytes); GlobalUnlock(global);
        if (!EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT,global)) GlobalFree(global);
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<SettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window_=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,message,w,l);
        try {
            switch (message) {
            case WM_CREATE: self->Create(); return 0;
            case WM_NOTIFY:
                if (reinterpret_cast<NMHDR*>(l)->hwndFrom==self->tabs_ &&
                    reinterpret_cast<NMHDR*>(l)->code==TCN_SELCHANGE) self->SelectPage();
                return 0;
            case WM_HSCROLL:
                if (reinterpret_cast<HWND>(l)==self->sensitivity_) {
                    wchar_t text[32]{};
                    swprintf_s(text,L"%.1fx",static_cast<double>(SendMessageW(self->sensitivity_,TBM_GETPOS,0,0))/10.0);
                    SetWindowTextW(self->sensitivityValue_,text);
                } else if (reinterpret_cast<HWND>(l)==self->volume_) {
                    wchar_t text[16]{}; swprintf_s(text,L"%u%%",self->VolumeControl());
                    SetWindowTextW(self->volumeValue_,text);
                }
                return 0;
            case WM_COMMAND:
                switch (LOWORD(w)) {
                case 1: self->Save(); break;
                case 2: DestroyWindow(window); break;
                case 10: PostMessageW(self->parent_,safetyCheckMessage,0,0); DestroyWindow(window); break;
                case 11: PostMessageW(self->parent_,showResultsMessage,0,0); DestroyWindow(window); break;
                case 12: {
                    const auto path=DiagnosticsDirectory();
                    std::filesystem::create_directories(path);
                    ShellExecuteW(window,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL); break;
                }
                case 13: self->CopySummary(); break;
                case 14:
                    if (MessageBoxW(window,Tr(Text::ResetConfirm,self->language()),L"KidLock",
                        MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
                        Settings defaults;
                        defaults.pinEnabled=self->store_.get().pinEnabled; // The PIN is kept.
                        self->store_.Save(defaults);
                        PostMessageW(self->parent_,settingsChangedMessage,0,0); DestroyWindow(window);
                    }
                    break;
                case 15: {
                    wchar_t body[512]{};
                    swprintf_s(body,Tr(Text::AboutBody,self->language()),KIDLOCK_WIDEN(KIDLOCK_DISPLAY_VERSION));
                    MessageBoxW(window,body,Tr(Text::About,self->language()),MB_OK|MB_ICONINFORMATION); break;
                }
                case 20:
                    if (HIWORD(w)==CBN_SELCHANGE && !self->gate_.open() &&
                        SendMessageW(self->duration_,CB_GETCURSEL,0,0)==4) {
                        SendMessageW(self->duration_,CB_SETCURSEL,static_cast<WPARAM>(DurationIndex(
                            self->store_.get().durationSeconds?self->store_.get().durationSeconds:300)),0);
                        MessageBoxW(window,GateText(self->gate_,self->language()).c_str(),L"KidLock",MB_OK|MB_ICONINFORMATION);
                    }
                    break;
                case 30: case 31: case 32: case 33: self->PinAction(LOWORD(w)); break;
                case 40: self->TestSound(); break;
                default: break;
                } return 0;
            case WM_MEASUREITEM:
                if (reinterpret_cast<MEASUREITEMSTRUCT*>(l)->CtlType==ODT_COMBOBOX) {
                    reinterpret_cast<MEASUREITEMSTRUCT*>(l)->itemHeight=static_cast<UINT>(self->Scale(24)); return TRUE;
                } break;
            case WM_DRAWITEM:
                if (reinterpret_cast<DRAWITEMSTRUCT*>(l)->CtlType==ODT_COMBOBOX) {
                    DrawCombo(*reinterpret_cast<DRAWITEMSTRUCT*>(l),self->theme_.palette()); return TRUE;
                }
                if (reinterpret_cast<DRAWITEMSTRUCT*>(l)->CtlType==ODT_BUTTON) {
                    DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l),self->theme_.palette(),
                        reinterpret_cast<DRAWITEMSTRUCT*>(l)->CtlID==1); return TRUE;
                }
                break;
            case WM_CTLCOLORBTN:
            case WM_CTLCOLORSTATIC:
                SetBkMode(reinterpret_cast<HDC>(w),TRANSPARENT);
                SetTextColor(reinterpret_cast<HDC>(w),self->theme_.palette().text);
                return reinterpret_cast<LRESULT>(self->theme_.background());
            case WM_ERASEBKGND: {
                RECT client{}; GetClientRect(window,&client); FillRect(reinterpret_cast<HDC>(w),&client,self->theme_.background()); return 1;
            }
            case WM_PRINTCLIENT: {
                RECT client{}; GetClientRect(window,&client); FillRect(reinterpret_cast<HDC>(w),&client,self->theme_.background()); return 0;
            }
            case WM_DPICHANGED: DestroyWindow(window); return 0;
            case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_DESTROY:
                self->testSound_.reset();
                for (auto& page:self->pages_) page.clear();
                self->heights_.fill(0);
                if (self->font_) { DeleteObject(self->font_); self->font_=nullptr; }
                if (self->heading_) { DeleteObject(self->heading_); self->heading_=nullptr; }
                self->window_=nullptr; return 0;
            default: break;
            }
        } catch (...) {
            if (message==WM_CREATE) return -1;
            MessageBoxW(window,Tr(Text::SettingsFailed,self->language()),L"KidLock",MB_OK|MB_ICONERROR);
        }
        return DefWindowProcW(window,message,w,l);
    }
public:
    explicit SettingsWindow(SettingsStore& store):store_(store) {}
    SettingsWindow(const SettingsWindow&)=delete;
    SettingsWindow& operator=(const SettingsWindow&)=delete;
    ~SettingsWindow() {
        if (window_) DestroyWindow(window_);
        if (font_) DeleteObject(font_);
        if (heading_) DeleteObject(heading_);
    }
    HWND window() const noexcept { return window_; }
    void SnapshotPages(HWND parent,const std::filesystem::path& directory) {
        Open(parent,false);
        for (int page=0;page<pageCount;++page) {
            TabCtrl_SetCurSel(tabs_,page); SelectPage();
            SnapshotWindow(window_,directory/(L"settings-"+std::to_wstring(page)+L".png"));
        }
    }
    void Open(HWND parent,bool visible=true) {
        parent_=parent;
        if (window_) { if (visible) SetForegroundWindow(window_); return; }
        WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls); cls.lpfnWndProc=Procedure;
        cls.hInstance=GetModuleHandleW(nullptr); cls.lpszClassName=L"KidLock.Settings";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Settings window unavailable.");
        const UINT dpi=GetDpiForWindow(parent);
        RECT bounds{0,0,MulDiv(488,static_cast<int>(dpi),96),MulDiv(620,static_cast<int>(dpi),96)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,0,dpi);
        if (!CreateWindowExW(0,cls.lpszClassName,Tr(Text::Settings,language()),WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
            CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,bounds.bottom-bounds.top,parent,nullptr,cls.hInstance,this))
            throw std::runtime_error("Settings window creation failed.");
        SelectPage();
        if (visible) { ShowWindow(window_,SW_SHOW); UpdateWindow(window_); }
    }
};
}
