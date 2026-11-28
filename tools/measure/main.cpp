#include "../../src/common/platform/pipe.h"
#include <psapi.h>
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
using namespace kidlock;
uint64_t Value(FILETIME time) noexcept {
    return (uint64_t(time.dwHighDateTime)<<32)|time.dwLowDateTime;
}
struct Row {
    uint64_t elapsed=0,cpu=0,working=0,privateBytes=0;
    DWORD pid=0,threads=0,handles=0,gdi=0,user=0;
    const char* role=nullptr;
};
int Run(int argc,wchar_t** argv) {
    if (argc!=5 || std::wstring(argv[1])!=L"--seconds" || std::wstring(argv[3])!=L"--output")
        throw std::runtime_error("Usage: KidLock.Measure --seconds 1..60 --output CSV_PATH");
    size_t consumed=0;
    const int seconds=std::stoi(argv[2],&consumed);
    if (consumed!=std::wstring(argv[2]).size() || seconds<1 || seconds>60)
        throw std::runtime_error("Measurement duration must be 1..60 seconds.");
    const auto output=std::filesystem::path(argv[4]);
    if (std::filesystem::exists(output)) throw std::runtime_error("Refusing to overwrite measurements.");
    std::filesystem::create_directories(output.parent_path());
    wchar_t module[32768]{};
    if (!GetModuleFileNameW(nullptr,module,32768)) throw std::runtime_error("Tool path unavailable.");
    const auto expected=std::filesystem::path(module).parent_path();
    SYSTEM_INFO system{}; GetNativeSystemInfo(&system);
    MEMORYSTATUSEX memory{}; memory.dwLength=sizeof(memory);
    if (!GlobalMemoryStatusEx(&memory)) throw std::runtime_error("Memory metadata unavailable.");
    wchar_t cpu[256]{}; DWORD cpuBytes=sizeof(cpu);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"ProcessorNameString",
        RRF_RT_REG_SZ,nullptr,cpu,&cpuBytes)!=ERROR_SUCCESS) wcscpy_s(cpu,L"unavailable");
    std::ofstream metadata(output.parent_path()/L"HARDWARE.txt");
    metadata<<"architecture=x64\nlogical_processors="<<system.dwNumberOfProcessors
        <<"\nphysical_memory_bytes="<<memory.ullTotalPhys<<"\nprocessor=";
    for (const wchar_t* ch=cpu;*ch;++ch) metadata<<(*ch<128?static_cast<char>(*ch):'?');
    metadata<<"\nmonitor_count="<<GetSystemMetrics(SM_CMONITORS)
        <<"\nprimary_pixels="<<GetSystemMetrics(SM_CXSCREEN)<<'x'<<GetSystemMetrics(SM_CYSCREEN)
        <<"\ninterval_ms=500\ncpu_100ns=cumulative kernel+user process time\n"
        <<"cpu_machine_percent=delta(cpu_100ns)/delta(elapsed_ms)/10000/logical_processors*100\n"
        <<"working_set_is_not_trimmed=1\n";
    unsigned named=0,opened=0,matched=0; DWORD lastError=0;
    std::vector<Row> rows; rows.reserve(static_cast<size_t>(seconds*4+8));
    const auto start=Now();
    do {
        Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
        if (!snapshot.valid()) throw std::runtime_error("Process snapshot failed.");
        PROCESSENTRY32W process{}; process.dwSize=sizeof(process);
        if (Process32FirstW(snapshot.get(),&process)) do {
            const bool parent=_wcsicmp(process.szExeFile,L"KidLock.exe")==0;
            const bool host=_wcsicmp(process.szExeFile,L"KidLock.InputHost.exe")==0;
            if (!parent && !host) continue;
            ++named;
            Handle handle(OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,process.th32ProcessID));
            if (!handle.valid()) { lastError=GetLastError(); continue; }
            ++opened;
            wchar_t image[32768]{}; DWORD length=32768;
            if (!QueryFullProcessImageNameW(handle.get(),0,image,&length)) continue;
            const auto path=expected/(parent?L"KidLock.exe":L"KidLock.InputHost.exe");
            const auto normalized=std::filesystem::path(image).lexically_normal().make_preferred();
            const auto expectedPath=path.lexically_normal().make_preferred();
            if (_wcsicmp(normalized.c_str(),expectedPath.c_str())!=0) continue;
            ++matched; // Never mix old repository processes.
            PROCESS_MEMORY_COUNTERS_EX counters{}; counters.cb=sizeof(counters);
            FILETIME created{},exited{},kernel{},user{};
            DWORD handles=0;
            if (!GetProcessMemoryInfo(handle.get(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                sizeof(counters)) || !GetProcessTimes(handle.get(),&created,&exited,&kernel,&user) ||
                !GetProcessHandleCount(handle.get(),&handles)) { lastError=GetLastError(); continue; }
            rows.push_back({Now()-start,Value(kernel)+Value(user),counters.WorkingSetSize,counters.PrivateUsage,
                process.th32ProcessID,process.cntThreads,handles,GetGuiResources(handle.get(),GR_GDIOBJECTS),
                GetGuiResources(handle.get(),GR_USEROBJECTS),parent?"app":"host"});
        } while (Process32NextW(snapshot.get(),&process));
        if (Now()-start>=static_cast<uint64_t>(seconds)*1000) break;
        Sleep(500);
    } while (true);
    std::ofstream csv(output);
    if (!csv) throw std::runtime_error("Cannot write metrics.");
    csv<<"elapsed_ms,role,pid,working_set_bytes,private_bytes,cpu_100ns,threads,handles,gdi,user\n";
    for (const auto& row:rows)
        csv<<row.elapsed<<','<<row.role<<','<<row.pid<<','<<row.working<<','<<row.privateBytes
           <<','<<row.cpu<<','<<row.threads<<','<<row.handles<<','<<row.gdi<<','<<row.user<<'\n';
    csv.flush();
    if (!csv || !metadata) throw std::runtime_error("Metric output failed.");
    std::wcout<<L"Read-only resource sampling complete: "<<output.wstring()
        <<L"\nRows: "<<rows.size()<<L". No hook or physical test was started.\n";
    std::cout<<"named="<<named<<" opened="<<opened<<" matched="<<matched<<" native_error="<<lastError<<"\n";
    return rows.empty()?2:0;
}
}
int wmain(int argc,wchar_t** argv) {
    try { return Run(argc,argv); }
    catch (const std::exception& error) { std::cerr<<error.what()<<"\n"; return 1; }
}