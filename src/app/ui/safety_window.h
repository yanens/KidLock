#pragma once
#include "../ipc/host_session.h"
#include "../application/desktop.h"
#include "../application/manual_results.h"
#include "kidlock_version.h"
#include "messages.h"
#include "safety_text.h"
#include "display_choice.h"
#include "acceptance_window.h"
#include <memory>
#include <string>

namespace kidlock {
// Readiness facts about this computer. No row uses a success colour: automated checks only
// describe availability and compatibility, never physical interception or recovery.
struct SafetyFacts {
    std::wstring version;
    bool hostPresent=false,hostVersionMatches=false;
    unsigned monitors=0;
    bool desktop=false;
    ManualStatus keyboard=ManualStatus::Pending,mouse=ManualStatus::Pending;
    bool keyboardCurrent=false,mouseCurrent=false;
    GateStatus gate;
};
inline SafetyFacts CollectSafetyFacts() {
    SafetyFacts facts;
    facts.version=displayVersion;
    wchar_t own[32768]{};
    if (GetModuleFileNameW(nullptr,own,32768)) {
        const auto host=std::filesystem::path(own).parent_path()/L"KidLock.InputHost.exe";
        facts.hostPresent=std::filesystem::exists(host);
        facts.hostVersionMatches=facts.hostPresent && FileVersion(host.c_str())==versionText;
    }
    facts.monitors=static_cast<unsigned>(MonitorsOrEmpty().size());
    facts.desktop=DefaultDesktop();
    ManualResults results;
    try { results=LoadResults(DataDirectory()); } catch (...) { results=ManualResults{}; }
    facts.keyboard=results.at(8).status; facts.keyboardCurrent=results.Current(8);
    facts.mouse=results.at(23).status; facts.mouseCurrent=results.Current(23);
    facts.gate=results.Gate();
    return facts;
}
class SafetyWindow final {
    enum class Ipc { Checking, Compatible, Failed };
    HWND window_=nullptr,parent_=nullptr,body_=nullptr,run_=nullptr;
    HFONT font_=nullptr,heading_=nullptr;
    Language language_;
    SafetyFacts facts_;
    Ipc ipc_=Ipc::Checking;
    std::unique_ptr<HostSession> probe_;
    uint64_t probeStarted_=0;
    std::wstring Physical(ManualStatus status,bool current) const {
        wchar_t text[256]{};
        std::wstring value=Tr(ManualStatusText(status),language_);
        if (status!=ManualStatus::Pending && !current) value+=std::wstring(L" - ")+Tr(Text::StatusStale,language_);
        swprintf_s(text,Tr(Text::SafetyPhysical,language_),value.c_str());
        return text;
    }
    std::wstring Body() const {
        std::wstring text=Tr(Text::SafetyIntro,language_);
        auto row=[&](Text label,const std::wstring& value) { text+=L"\n\n"+std::wstring(Tr(label,language_))+L": "+value; };
        row(Text::SafetyVersion,facts_.version);
        row(Text::SafetyHost,Tr(facts_.hostVersionMatches?Text::SafetyHostOk:Text::SafetyHostMissing,language_));
        wchar_t ipc[160]{};
        if (ipc_==Ipc::Compatible) swprintf_s(ipc,Tr(Text::SafetyIpcOk,language_),protocolVersion);
        else wcscpy_s(ipc,Tr(ipc_==Ipc::Checking?Text::SafetyChecking:Text::SafetyIpcFailed,language_));
        row(Text::SafetyIpc,ipc);
        wchar_t coverage[200]{};
        swprintf_s(coverage,Tr(Text::SafetyCoverageText,language_),facts_.monitors);
        row(Text::SafetyCoverage,std::wstring(coverage)+(facts_.desktop?L"":std::wstring(L"; ")+Tr(Text::SafetyDesktopNo,language_)));
        text+=L"\n\n"+std::wstring(Tr(Text::EmergencyTitle,language_));
        text+=L"\n"+std::wstring(Tr(Text::EmergencyKeyboard,language_))+L" - "+Physical(facts_.keyboard,facts_.keyboardCurrent);
        text+=L"\n"+std::wstring(Tr(Text::EmergencyMouse,language_))+L" - "+Physical(facts_.mouse,facts_.mouseCurrent);
        row(Text::SafetyGate,GateText(facts_.gate,language_));
        return text;
    }
    void Refresh() noexcept {
        try { SetWindowTextW(body_,Body().c_str()); } catch (...) {}
        EnableWindow(run_,facts_.hostVersionMatches && ipc_==Ipc::Compatible && facts_.desktop);
    }
    // Unarmed handshake with InputHost: no hooks, no raw input, no suppression.
    void StartProbe() noexcept {
        ipc_=Ipc::Checking;
        if (!facts_.hostVersionMatches) { ipc_=Ipc::Failed; return; }
        try { probe_=std::make_unique<HostSession>(Mode::Keyboard,false); probeStarted_=Now(); }
        catch (...) { probe_.reset(); ipc_=Ipc::Failed; }
    }
    void TickProbe() noexcept {
        if (!probe_) return;
        try {
            probe_->Tick(true);
            if (probe_->state()==ParentState::Closed) {
                ipc_=probe_->readySeen() && !probe_->armedSeen() && IsExpectedEnd(probe_->reason())?Ipc::Compatible:Ipc::Failed;
                probe_.reset(); KillTimer(window_,1); Refresh();
            } else if (Now()-probeStarted_>5000) {
                probe_->Stop(Reason::Requested); probe_.reset(); ipc_=Ipc::Failed; KillTimer(window_,1); Refresh();
            }
        } catch (...) { probe_.reset(); ipc_=Ipc::Failed; KillTimer(window_,1); Refresh(); }
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<SafetyWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<SafetyWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window_=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,message,w,l);
        try {
            switch (message) {
            case WM_CREATE: {
                const UINT dpi=GetDpiForWindow(window);
                const auto scale=[&](int value) { return MulDiv(value,static_cast<int>(dpi),96); };
                self->font_=CreateFontW(-scale(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
                self->heading_=CreateFontW(-scale(20),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
                auto control=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int width,int height,int id,HFONT font) {
                    HWND result=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,scale(x),scale(y),scale(width),scale(height),
                        window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
                    if (!result) throw std::runtime_error("Safety Check control failed.");
                    SendMessageW(result,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
                    return result;
                };
                control(L"STATIC",Tr(Text::SafetyTitle,self->language_),SS_LEFT,20,16,560,30,0,self->heading_);
                self->body_=control(L"STATIC",L"",SS_LEFT,20,56,560,400,0,self->font_);
                self->run_=control(L"BUTTON",Tr(Text::SafetyRun,self->language_),BS_PUSHBUTTON|WS_TABSTOP,20,470,200,34,1,self->font_);
                control(L"BUTTON",Tr(Text::Results,self->language_),BS_PUSHBUTTON|WS_TABSTOP,232,470,200,34,2,self->font_);
                control(L"BUTTON",Tr(Text::Close,self->language_),BS_PUSHBUTTON|WS_TABSTOP,444,470,136,34,3,self->font_);
                self->facts_=CollectSafetyFacts();
                self->StartProbe();
                if (self->probe_ && !SetTimer(window,1,20,nullptr)) { self->probe_.reset(); self->ipc_=Ipc::Failed; }
                self->Refresh();
                return 0;
            }
            case WM_TIMER: self->TickProbe(); return 0;
            case WM_COMMAND:
                if (LOWORD(w)==1) { PostMessageW(self->parent_,runSafetyTestMessage,0,0); DestroyWindow(window); }
                else if (LOWORD(w)==2) { PostMessageW(self->parent_,showResultsMessage,0,0); }
                else if (LOWORD(w)==3) DestroyWindow(window);
                return 0;
            case WM_CTLCOLORSTATIC:
                SetBkColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOW));
                SetTextColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOWTEXT));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            case WM_DPICHANGED: case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_DESTROY:
                KillTimer(window,1);
                if (self->probe_) { self->probe_->Stop(Reason::Requested); self->probe_.reset(); }
                if (self->font_) { DeleteObject(self->font_); self->font_=nullptr; }
                if (self->heading_) { DeleteObject(self->heading_); self->heading_=nullptr; }
                self->window_=nullptr; return 0;
            default: break;
            }
        } catch (...) { if (message==WM_CREATE) return -1; }
        return DefWindowProcW(window,message,w,l);
    }
public:
    explicit SafetyWindow(Language language=Language::System):language_(language) {}
    SafetyWindow(const SafetyWindow&)=delete;
    SafetyWindow& operator=(const SafetyWindow&)=delete;
    ~SafetyWindow() { if (window_) DestroyWindow(window_); }
    HWND window() const noexcept { return window_; }
    bool checking() const noexcept { return probe_!=nullptr; }
    bool compatible() const noexcept { return ipc_==Ipc::Compatible; }
    void Refresh(bool reloadFacts) noexcept {
        if (!window_) return;
        if (reloadFacts) { try { facts_=CollectSafetyFacts(); } catch (...) {} }
        Refresh();
    }
    void Open(HWND parent,bool visible=true) {
        parent_=parent;
        if (window_) { if (visible) SetForegroundWindow(window_); return; }
        WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls); cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpfnWndProc=Procedure; cls.lpszClassName=L"KidLock.SafetyCheck";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW); cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Safety Check class unavailable.");
        const auto dpi=GetDpiForWindow(parent);
        RECT rect{0,0,MulDiv(600,static_cast<int>(dpi),96),MulDiv(520,static_cast<int>(dpi),96)};
        AdjustWindowRectExForDpi(&rect,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,0,dpi);
        if (!CreateWindowExW(0,cls.lpszClassName,Tr(Text::SafetyTitle,language_),WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,parent,nullptr,cls.hInstance,this))
            throw std::runtime_error("Safety Check window unavailable.");
        if (visible) { ShowWindow(window_,SW_SHOW); UpdateWindow(window_); }
    }
};
}
