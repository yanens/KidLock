#pragma once
#include "../application/pin.h"
#include "strings.h"
#include "design.h"

namespace kidlock {
// Small modal dialog used only from Settings on the unlocked desktop. Edit controls use
// ES_PASSWORD; their text is read into fixed buffers that are wiped immediately.
class PinDialog final {
public:
    enum class Kind { Set, Change, Disable };
private:
    HWND window_=nullptr,current_=nullptr,first_=nullptr,second_=nullptr,message_=nullptr;
    HFONT font_=nullptr;
    Kind kind_;
    Language language_;
    const PinRecord* existing_;
    PinRecord result_{};
    bool done_=false,accepted_=false;
    static PinThrottle& Throttle() noexcept { static PinThrottle throttle; return throttle; }
    struct Secret {
        wchar_t text[pinMaximum+2]{};
        int length=0;
        explicit Secret(HWND edit) noexcept {
            length=edit?GetWindowTextW(edit,text,static_cast<int>(std::size(text))):0;
            if (edit) SetWindowTextW(edit,L"");
        }
        ~Secret() { SecureZeroMemory(text,sizeof(text)); }
        std::wstring_view view() const noexcept { return {text,static_cast<size_t>(length)}; }
    };
    void Show(Text text) noexcept { SetWindowTextW(message_,Tr(text,language_)); }
    void Submit() {
        Secret current(current_),first(first_),second(second_);
        if (kind_!=Kind::Set) {
            const uint64_t now=Now();
            if (const auto wait=Throttle().WaitSeconds(now)) {
                wchar_t text[160]{}; swprintf_s(text,Tr(Text::PinWait,language_),wait);
                SetWindowTextW(message_,text); return;
            }
            if (!existing_ || !VerifyPin(*existing_,current.view())) {
                Throttle().Failure(now); Show(Text::PinIncorrect); SetFocus(current_); return;
            }
            Throttle().Success();
        }
        if (kind_!=Kind::Disable) {
            if (!ValidPin(first.view())) { Show(Text::PinInvalid); SetFocus(first_); return; }
            if (first.view()!=second.view()) { Show(Text::PinMismatch); SetFocus(first_); return; }
            result_=CreatePin(first.view());
        }
        accepted_=true; done_=true;
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<PinDialog*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<PinDialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window_=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,message,w,l);
        try {
            switch (message) {
            case WM_CREATE: self->Create(); return 0;
            case WM_COMMAND:
                if (LOWORD(w)==IDOK) self->Submit();
                else if (LOWORD(w)==IDCANCEL) self->done_=true;
                return 0;
            case WM_CLOSE: self->done_=true; return 0;
            case WM_DESTROY:
                if (self->font_) { DeleteObject(self->font_); self->font_=nullptr; }
                self->window_=nullptr; return 0;
            default: break;
            }
        } catch (...) {
            if (message==WM_CREATE) return -1;
            self->Show(Text::SettingsFailed);
        }
        return DefWindowProcW(window,message,w,l);
    }
    void Create() {
        const UINT dpi=GetDpiForWindow(window_);
        const auto scale=[&](int value) { return MulDiv(value,static_cast<int>(dpi),96); };
        font_=CreateFontW(-scale(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        int y=16;
        auto add=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int x,int width,int height,int id=0) {
            HWND control=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,scale(x),scale(y),scale(width),scale(height),
                window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if (!control) throw std::runtime_error("PIN dialog control unavailable.");
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(font_),TRUE);
            return control;
        };
        auto field=[&](Text label) {
            add(L"STATIC",Tr(label,language_),SS_LEFT,20,320,22); y+=26;
            HWND edit=add(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_PASSWORD|ES_NUMBER|ES_AUTOHSCROLL,20,320,30);
            SendMessageW(edit,EM_LIMITTEXT,pinMaximum,0); y+=42;
            return edit;
        };
        if (kind_!=Kind::Set) current_=field(Text::PinCurrent);
        if (kind_!=Kind::Disable) { first_=field(Text::PinNew); second_=field(Text::PinConfirm); }
        message_=add(L"STATIC",Tr(Text::PinExplain,language_),SS_LEFT,20,320,58); y+=66;
        add(L"BUTTON",Tr(kind_==Kind::Disable?Text::PinDisable:Text::Save,language_),BS_DEFPUSHBUTTON|WS_TABSTOP,96,118,34,IDOK);
        add(L"BUTTON",Tr(Text::Cancel,language_),BS_PUSHBUTTON|WS_TABSTOP,222,118,34,IDCANCEL);
        y+=50;
        RECT bounds{0,0,scale(360),scale(y)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_DLGMODALFRAME,dpi);
        SetWindowPos(window_,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER);
        SetFocus(current_?current_:first_);
    }
public:
    PinDialog(Kind kind,const PinRecord* existing,Language language):kind_(kind),language_(language),existing_(existing) {}
    PinDialog(const PinDialog&)=delete;
    PinDialog& operator=(const PinDialog&)=delete;
    ~PinDialog() { if (window_) DestroyWindow(window_); SecureZeroMemory(&result_,sizeof(result_)); }
    const PinRecord& result() const noexcept { return result_; }
    // Runs a local modal loop. Returns true when the user confirmed a valid change.
    bool Run(HWND owner) {
        WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls); cls.lpfnWndProc=Procedure;
        cls.hInstance=GetModuleHandleW(nullptr); cls.lpszClassName=L"KidLock.PinDialog";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW); cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("PIN dialog unavailable.");
        if (!CreateWindowExW(WS_EX_DLGMODALFRAME,cls.lpszClassName,Tr(Text::PinDialogTitle,language_),
            WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,400,300,owner,nullptr,cls.hInstance,this))
            throw std::runtime_error("PIN dialog unavailable.");
        EnableWindow(owner,FALSE);
        ShowWindow(window_,SW_SHOW);
        MSG message{};
        bool quit=false;
        while (!done_) {
            const BOOL status=GetMessageW(&message,nullptr,0,0);
            if (status<=0) { quit=status==0; break; }
            if (message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE) { done_=true; continue; }
            if (!IsDialogMessageW(window_,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
        EnableWindow(owner,TRUE);
        DestroyWindow(window_);
        SetForegroundWindow(owner);
        if (quit) PostQuitMessage(static_cast<int>(message.wParam));
        return accepted_;
    }
};
}
