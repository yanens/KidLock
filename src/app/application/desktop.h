#pragma once
#include <windows.h>
#include <wtsapi32.h>
#include <string>
#include <new>

namespace kidlock {
// A protective session may only start on the active, unlocked standard desktop.
inline bool DefaultDesktop() noexcept {
    DWORD id=0;
    if (!ProcessIdToSessionId(GetCurrentProcessId(),&id)) return false;
    LPWSTR buffer=nullptr; DWORD bytes=0;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE,id,WTSConnectState,&buffer,&bytes))
        return false;
    const bool active=bytes>=sizeof(WTS_CONNECTSTATE_CLASS) &&
        *reinterpret_cast<WTS_CONNECTSTATE_CLASS*>(buffer)==WTSActive;
    WTSFreeMemory(buffer);
    if (!active) return false;
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if (!input) return false;
    wchar_t name[128]{}; DWORD needed=0;
    const bool allowed=GetUserObjectInformationW(input,UOI_NAME,name,sizeof(name),&needed) &&
        _wcsicmp(name,L"Default")==0;
    CloseDesktop(input);
    wchar_t threadName[128]{};
    return allowed &&
        GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,
                                  threadName,sizeof(threadName),&needed) &&
        _wcsicmp(threadName,L"Default")==0;
}
// File version of a module as "major.minor.patch", or empty when unavailable.
inline std::wstring FileVersion(const wchar_t* path) {
    DWORD ignored=0;
    const DWORD size=GetFileVersionInfoSizeW(path,&ignored);
    if (!size) return {};
    std::wstring result;
    auto* data=new (std::nothrow) unsigned char[size];
    if (!data) return {};
    VS_FIXEDFILEINFO* info=nullptr; UINT length=0;
    if (GetFileVersionInfoW(path,0,size,data) &&
        VerQueryValueW(data,L"\\",reinterpret_cast<void**>(&info),&length) && info && length>=sizeof(*info)) {
        result=std::to_wstring(HIWORD(info->dwFileVersionMS))+L"."+std::to_wstring(LOWORD(info->dwFileVersionMS))+L"."+
            std::to_wstring(HIWORD(info->dwFileVersionLS));
    }
    delete[] data;
    return result;
}
}
