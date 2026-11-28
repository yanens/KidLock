#pragma once
#include "../../common/platform/pipe.h"
#include <vector>
namespace kidlock {
inline std::wstring UserInstanceName() {
    HANDLE raw=nullptr;
    if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&raw)) throw std::runtime_error("User identity unavailable.");
    Handle token(raw);
    DWORD size=0; GetTokenInformation(token.get(),TokenUser,nullptr,0,&size);
    std::vector<unsigned char> data(size);
    if (!GetTokenInformation(token.get(),TokenUser,data.data(),size,&size)) throw std::runtime_error("User token unavailable.");
    LPWSTR sid=nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid,&sid)) throw std::runtime_error("SID unavailable.");
    const std::wstring name=L"Local\\KidLock.v2."+std::wstring(sid);
    LocalFree(sid);
    return name;
}
class SingleInstance final {
    Handle mutex_;
    bool first_=false;
public:
    explicit SingleInstance(const std::wstring& name=UserInstanceName()) {
        mutex_.reset(CreateMutexW(nullptr,FALSE,name.c_str()));
        const auto error=GetLastError();
        if (!mutex_.valid()) throw std::runtime_error("Single-instance lock unavailable.");
        first_=error!=ERROR_ALREADY_EXISTS;
    }
    bool first() const noexcept { return first_; }
    static UINT ShowMessage() noexcept { return RegisterWindowMessageW(L"KidLock.v2.ShowParent"); }
    static void ShowExisting() noexcept {
        for (int i=0;i<75;++i) {
            if (HWND window=FindWindowW(L"KidLock.Parent",nullptr)) {
                PostMessageW(window,ShowMessage(),0,0); return;
            }
            Sleep(10);
        }
    }
};
}