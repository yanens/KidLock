#pragma once
#include <windows.h>
#include <shellapi.h>
namespace kidlock {
class TrayIcon final {
    NOTIFYICONDATAW data_{};
    bool added_=false;
public:
    ~TrayIcon() { Remove(); }
    bool available() const noexcept { return added_; }
    bool Add(HWND window,HICON icon,UINT callback) noexcept {
        Remove();
        data_={}; data_.cbSize=sizeof(data_); data_.hWnd=window; data_.uID=1;
        data_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;
        data_.uCallbackMessage=callback; data_.hIcon=icon; wcscpy_s(data_.szTip,L"KidLock");
        added_=Shell_NotifyIconW(NIM_ADD,&data_)!=FALSE;
        if (added_) { data_.uVersion=NOTIFYICON_VERSION_4; Shell_NotifyIconW(NIM_SETVERSION,&data_); }
        return added_;
    }
    void Remove() noexcept { if (added_) Shell_NotifyIconW(NIM_DELETE,&data_); added_=false; }
    static UINT ExplorerCreated() noexcept { return RegisterWindowMessageW(L"TaskbarCreated"); }
};
}