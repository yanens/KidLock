#pragma once
#include "../application/manual_results.h"
#include "strings.h"
#include "messages.h"
#include "safety_text.h"
#include <commctrl.h>
#include <algorithm>
#include <string>

namespace kidlock {
// Manual results window. Every result is the parent's own observation, recorded only after
// an explicit confirmation. Results from an earlier safety revision are shown as stale and
// never count toward the unlimited-session gate.
class AcceptanceWindow final {
    HWND window_=nullptr,parent_=nullptr,list_=nullptr,status_=nullptr,current_=nullptr,info_=nullptr,gate_=nullptr;
    ManualResults results_;
    HFONT font_=nullptr;
    Language language_=Language::System;
    std::wstring Describe(size_t item) const {
        std::wstring text=std::wstring(AcceptanceName(item,language_))+L": "+ResultText(results_,item,language_);
        if (CriticalItem(item)) text+=std::wstring(L"\n")+Tr(Text::ChecklistCritical,language_);
        return text;
    }
    int Selected() const noexcept {
        return static_cast<int>(SendMessageW(list_,LVM_GETNEXTITEM,static_cast<WPARAM>(-1),LVNI_SELECTED));
    }
    std::wstring RecordedDate(size_t item) const {
        const auto& value=results_.at(item);
        if (value.status==ManualStatus::Pending || !value.utc) return L"";
        FILETIME utc{static_cast<DWORD>(value.utc),static_cast<DWORD>(value.utc>>32)};
        SYSTEMTIME universal{},local{};
        if (!FileTimeToSystemTime(&utc,&universal) || !SystemTimeToTzSpecificLocalTime(nullptr,&universal,&local)) return L"";
        wchar_t date[64]{};
        if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&local,nullptr,date,64,nullptr)) return L"";
        return date;
    }
    void Fill() {
        SendMessageW(list_,LVM_DELETEALLITEMS,0,0);
        for (size_t i=0;i<acceptanceItems.size();++i) {
            LVITEMW row{}; row.mask=LVIF_TEXT; row.iItem=static_cast<int>(i);
            row.pszText=const_cast<LPWSTR>(AcceptanceName(i,language_));
            SendMessageW(list_,LVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&row));
            const std::wstring cells[3]={CriticalItem(i)?Tr(Text::RequiredMark,language_):L"",ResultText(results_,i,language_),RecordedDate(i)};
            for (int column=0;column<3;++column) {
                LVITEMW cell{}; cell.iSubItem=column+1; cell.pszText=const_cast<LPWSTR>(cells[column].c_str());
                SendMessageW(list_,LVM_SETITEMTEXTW,i,reinterpret_cast<LPARAM>(&cell));
            }
        }
        SetWindowTextW(gate_,GateDetail(results_,language_).c_str());
    }
    void Select(size_t item) {
        LVITEMW state{}; state.stateMask=LVIS_SELECTED|LVIS_FOCUSED; state.state=LVIS_SELECTED|LVIS_FOCUSED;
        SendMessageW(list_,LVM_SETITEMSTATE,item,reinterpret_cast<LPARAM>(&state));
        SendMessageW(list_,LVM_ENSUREVISIBLE,item,FALSE);
    }
    void Refresh() {
        const auto selection=Selected();
        if (selection<0 || static_cast<size_t>(selection)>=acceptanceItems.size()) return;
        const auto item=static_cast<size_t>(selection);
        const auto& value=results_.at(item);
        SendMessageW(status_,CB_SETCURSEL,results_.Current(item)?static_cast<WPARAM>(value.status):0,0);
        SetWindowTextW(current_,Describe(item).c_str());
    }
    void Record() {
        const auto item=Selected();
        const auto status=SendMessageW(status_,CB_GETCURSEL,0,0);
        if (item<0 || static_cast<size_t>(item)>=acceptanceItems.size() || status<0 || status>3) return;
        wchar_t prompt[1024]{};
        swprintf_s(prompt,Tr(Text::ChecklistConfirm,language_),AcceptanceName(static_cast<size_t>(item),language_),
            Tr(ManualStatusText(static_cast<ManualStatus>(status)),language_));
        if (MessageBoxW(window_,prompt,Tr(Text::ChecklistTitle,language_),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) return;
        FILETIME now{}; GetSystemTimeAsFileTime(&now);
        const uint64_t utc=(uint64_t(now.dwHighDateTime)<<32)|now.dwLowDateTime;
        ManualResults updated=results_;
        if (!updated.Record(static_cast<size_t>(item),static_cast<ManualStatus>(status),true,utc))
            throw std::runtime_error("Invalid result.");
        SaveResults(DataDirectory(),updated);
        results_=updated;
        SetWindowTextW(info_,Tr(Text::ChecklistSaved,language_));
        Fill(); Select(static_cast<size_t>(item)); Refresh();
        if (parent_) PostMessageW(parent_,resultsChangedMessage,0,0);
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<AcceptanceWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<AcceptanceWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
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
                auto control=[&](const wchar_t* cls,const wchar_t* text,DWORD style,
                    int x,int y,int width,int height,int id) {
                    HWND result=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,
                        scale(x),scale(y),scale(width),scale(height),window,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
                    if (!result) throw std::runtime_error("Checklist control failed.");
                    SendMessageW(result,WM_SETFONT,reinterpret_cast<WPARAM>(self->font_),TRUE);
                    return result;
                };
                const auto language=self->language_;
                // Layout (DIPs): gate summary, every check with its result, then the editor for
                // the selected check. Nothing here can record a result without confirmation.
                self->gate_=control(L"STATIC",L"",SS_LEFT,20,12,640,104,0);
                self->list_=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_BORDER|WS_TABSTOP,20,122,640,262,1);
                SendMessageW(self->list_,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
                const struct { Text title; int width; } columns[]={{Text::ColumnCheck,300},{Text::ColumnRequired,80},
                    {Text::ColumnStatus,150},{Text::ColumnRecorded,90}};
                for (int i=0;i<4;++i) {
                    LVCOLUMNW column{}; column.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;
                    column.pszText=const_cast<LPWSTR>(Tr(columns[i].title,language)); column.cx=scale(columns[i].width); column.iSubItem=i;
                    SendMessageW(self->list_,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&column));
                }
                control(L"STATIC",Tr(Text::ChecklistSelect,language),SS_LEFT,20,394,640,22,0);
                self->current_=control(L"STATIC",L"",SS_LEFT,20,416,640,44,0);
                self->status_=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,20,462,320,180,2);
                for (auto status:{ManualStatus::Pending,ManualStatus::Passed,ManualStatus::Failed,ManualStatus::Unavailable})
                    SendMessageW(self->status_,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(ManualStatusText(status),language)));
                control(L"BUTTON",Tr(Text::Record,language),BS_PUSHBUTTON|WS_TABSTOP,360,461,180,32,3);
                self->info_=control(L"STATIC",Tr(Text::ChecklistInfo,language),SS_LEFT,20,504,640,76,0);
                control(L"BUTTON",Tr(Text::Close,language),BS_PUSHBUTTON|WS_TABSTOP,520,590,140,32,4);
                bool corrupted=false;
                try { self->results_=LoadResults(DataDirectory()); }
                catch (...) { self->results_=ManualResults{}; corrupted=true; }
                self->Fill(); self->Select(0); self->Refresh();
                if (corrupted) SetWindowTextW(self->info_,Tr(Text::ChecklistCorrupt,language));
                return 0;
            }
            case WM_NOTIFY: {
                const auto* header=reinterpret_cast<NMHDR*>(l);
                if (header->hwndFrom==self->list_ && header->code==LVN_ITEMCHANGED &&
                    (reinterpret_cast<const NMLISTVIEW*>(l)->uNewState&LVIS_SELECTED)) self->Refresh();
                return 0;
            }
            case WM_COMMAND:
                if (LOWORD(w)==3) self->Record();
                else if (LOWORD(w)==4) DestroyWindow(window);
                return 0;
            case WM_CTLCOLORSTATIC:
                SetBkColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOW));
                SetTextColor(reinterpret_cast<HDC>(w),GetSysColor(COLOR_WINDOWTEXT));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            case WM_DPICHANGED: DestroyWindow(window); return 0; // Reopen at the new scale.
            case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_DESTROY:
                if (self->font_) { DeleteObject(self->font_); self->font_=nullptr; }
                self->window_=nullptr; return 0;
            default: break;
            }
        } catch (...) {
            if (message==WM_CREATE) return -1;
            MessageBoxW(window,Tr(Text::ChecklistSaveFailed,self->language_),Tr(Text::ChecklistTitle,self->language_),MB_OK|MB_ICONERROR);
        }
        return DefWindowProcW(window,message,w,l);
    }
public:
    explicit AcceptanceWindow(Language language=Language::System):language_(language) {}
    AcceptanceWindow(const AcceptanceWindow&)=delete;
    AcceptanceWindow& operator=(const AcceptanceWindow&)=delete;
    ~AcceptanceWindow() { if (window_) DestroyWindow(window_); if (font_) DeleteObject(font_); }
    HWND window() const noexcept { return window_; }
    void Open(HWND parent,bool visible=true) {
        parent_=parent;
        if (window_) { SetForegroundWindow(window_); return; }
        WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls); cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpfnWndProc=Procedure; cls.lpszClassName=L"KidLock.Acceptance";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW); cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Checklist class unavailable.");
        const auto dpi=GetDpiForWindow(parent);
        RECT rect{0,0,MulDiv(680,static_cast<int>(dpi),96),MulDiv(636,static_cast<int>(dpi),96)};
        AdjustWindowRectExForDpi(&rect,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,0,dpi);
        if (!CreateWindowExW(0,cls.lpszClassName,Tr(Text::ChecklistTitle,language_),
            WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,
            rect.right-rect.left,rect.bottom-rect.top,parent,nullptr,cls.hInstance,this))
            throw std::runtime_error("Checklist window unavailable.");
        if (visible) { ShowWindow(window_,SW_SHOW); UpdateWindow(window_); }
    }
};
}
