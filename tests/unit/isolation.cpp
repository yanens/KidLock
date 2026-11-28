// Regression test: automated runs must use the build-local data directory that CTest
// provides and must never write the user's real diagnostics, settings or records.
#include "../../src/common/platform/files.h"
#include <iostream>
#include <string>
using namespace kidlock;
namespace {
std::filesystem::file_time_type Stamp(const std::filesystem::path& path) {
    std::error_code error;
    const auto stamp=std::filesystem::last_write_time(path,error);
    return error?std::filesystem::file_time_type{}:stamp;
}
bool Under(const std::filesystem::path& child,const std::filesystem::path& parent) {
    const auto c=child.lexically_normal().wstring(),p=parent.lexically_normal().wstring();
    return c.size()>=p.size() && _wcsnicmp(c.c_str(),p.c_str(),p.size())==0;
}
}
int wmain(int argc,wchar_t** argv) {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    if (argc!=2) { std::cerr<<"usage: isolation-tests KIDLOCK_EXE\n"; return 2; }
    check(DataDirectoryOverridden(),"CTest provides the override");
    const auto isolated=DataDirectory();
    const auto real=DefaultDataDirectory();
    check(isolated.is_absolute(),"override is absolute");
    check(!Under(isolated,real),"override is outside the real data directory");
    check(DiagnosticsDirectory()==isolated/L"diagnostics","diagnostics follow the override");
    const auto realLog=real/L"diagnostics"/L"app.log";
    const auto before=Stamp(realLog);
    // A relative override is rejected instead of silently resolving against the cwd.
    wchar_t saved[32768]{};
    GetEnvironmentVariableW(dataDirectoryOverride,saved,32768);
    SetEnvironmentVariableW(dataDirectoryOverride,L"relative\\path");
    try { (void)DataDirectory(); check(false,"relative override rejected"); } catch (const std::exception&) {}
    SetEnvironmentVariableW(dataDirectoryOverride,nullptr);
    check(DataDirectory()==real,"no override selects the per-user default");
    SetEnvironmentVariableW(dataDirectoryOverride,saved);
    std::error_code ignored;
    std::filesystem::remove_all(isolated,ignored);
    std::wstring command=L"\""+std::wstring(argv[1])+L"\" --smoke-test";
    STARTUPINFOW startup{}; startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(argv[1],command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)) {
        std::cerr<<"cannot start KidLock --smoke-test\n"; return 1;
    }
    Handle child(process.hProcess); CloseHandle(process.hThread);
    DWORD code=1;
    check(WaitForSingleObject(child.get(),10000)==WAIT_OBJECT_0 && GetExitCodeProcess(child.get(),&code) && code==0,
        "unarmed smoke run exits cleanly");
    check(std::filesystem::exists(isolated/L"diagnostics"/L"app.log"),"app log written to the isolated directory");
    check(!std::filesystem::exists(isolated/L"settings.ini"),"smoke run does not create settings");
    check(Stamp(realLog)==before,"real app.log untouched");
    if (failures) std::cerr<<failures<<" isolation checks failed\n";
    return failures?1:0;
}
