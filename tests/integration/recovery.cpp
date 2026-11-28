// Process-recovery integration tests. Every scenario uses an UNARMED InputHost child that
// this test started itself (HostSession keep-idle mode: no Prepare, no hooks, no Raw
// Input). Only processes created here are suspended or terminated.
#include "../../src/app/ipc/host_session.h"
#include "../../src/common/platform/files.h"
#include <tlhelp32.h>
#include <fstream>
#include <iostream>
#include <string>

namespace {
using namespace kidlock;
bool TickUntil(HostSession& session,ParentState target,uint64_t limitMs) {
    const auto until=Now()+limitMs;
    while (Now()<until) {
        session.Tick(false);
        if (session.state()==target) return true;
        Sleep(5);
    }
    return session.state()==target;
}
bool Ready(HostSession& session) { return TickUntil(session,ParentState::Ready,3000); }
bool Exited(HANDLE process,DWORD limitMs) { return WaitForSingleObject(process,limitMs)==WAIT_OBJECT_0; }
int Fail(const char* scenario,const char* what) {
    std::cerr<<scenario<<": "<<what<<"\n"; return 1;
}
// InputHost crashes or is killed: the parent notices and closes without a wait loop.
int HostKilled() {
    HostSession session(Mode::Combined,false,nullptr,nullptr,true);
    if (!Ready(session)) return Fail("host-killed","host never became ready");
    if (!TerminateProcess(session.child(),9)) return Fail("host-killed","cannot terminate own child");
    const auto start=Now();
    if (!TickUntil(session,ParentState::Closed,1500)) return Fail("host-killed","parent did not close");
    if (IsExpectedEnd(session.reason())) return Fail("host-killed","loss reported as an expected end");
    std::cout<<"host-killed: closed in "<<Now()-start<<" ms, reason="<<static_cast<unsigned>(session.reason())
             <<", job="<<session.jobAssigned()<<"\n";
    return 0;
}
// InputHost freezes: all of its threads are suspended. The parent stops after the
// heartbeat timeout and terminates the child it owns.
int HostFrozen() {
    HostSession session(Mode::Combined,false,nullptr,nullptr,true);
    if (!Ready(session)) return Fail("host-frozen","host never became ready");
    const DWORD pid=GetProcessId(session.child());
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
    if (!snapshot.valid()) return Fail("host-frozen","thread snapshot failed");
    THREADENTRY32 entry{}; entry.dwSize=sizeof(entry);
    unsigned suspended=0;
    if (Thread32First(snapshot.get(),&entry)) do {
        if (entry.th32OwnerProcessID!=pid) continue;
        Handle thread(OpenThread(THREAD_SUSPEND_RESUME,FALSE,entry.th32ThreadID));
        if (thread.valid() && SuspendThread(thread.get())!=static_cast<DWORD>(-1)) ++suspended;
    } while (Thread32Next(snapshot.get(),&entry));
    if (!suspended) return Fail("host-frozen","no host thread suspended");
    const auto start=Now();
    if (!TickUntil(session,ParentState::Closed,timing::heartbeatTimeoutMs+1500))
        return Fail("host-frozen","parent did not close");
    if (!Exited(session.child(),0)) return Fail("host-frozen","frozen host still running");
    if (session.reason()!=Reason::HeartbeatLost) return Fail("host-frozen","unexpected reason");
    std::cout<<"host-frozen: closed in "<<Now()-start<<" ms with "<<suspended<<" suspended threads\n";
    return 0;
}
// Parent UI freezes: no heartbeats arrive. The host's own watchdog exits (code 2).
int ParentStalled() {
    HostSession session(Mode::Combined,false,nullptr,nullptr,true);
    if (!Ready(session)) return Fail("parent-stalled","host never became ready");
    const auto start=Now();
    if (!Exited(session.child(),timing::heartbeatTimeoutMs+1500))
        return Fail("parent-stalled","host kept running without heartbeats");
    const auto elapsed=Now()-start;
    DWORD code=0; GetExitCodeProcess(session.child(),&code);
    if (code!=2) return Fail("parent-stalled","host did not report a recovery exit");
    if (elapsed+50<timing::heartbeatTimeoutMs) return Fail("parent-stalled","host exited before the timeout");
    TickUntil(session,ParentState::Closed,1000);
    std::cout<<"parent-stalled: host exited after "<<elapsed<<" ms, code "<<code<<"\n";
    return 0;
}
// Role used by parent-exit: start a host, report its PID, then die abruptly.
int AsParent(const wchar_t* report) {
    HostSession session(Mode::Combined,false,nullptr,nullptr,true);
    if (!Ready(session)) return 3;
    {
        std::ofstream output(report);
        output<<GetProcessId(session.child())<<"\n";
        if (!output) return 4;
    }
    TerminateProcess(GetCurrentProcess(),7); // no destructors, no Disarm message
    return 5;
}
// Parent process dies: the kill-on-close job and the host's parent watchdog end the host.
int ParentExited() {
    wchar_t self[32768]{};
    if (!GetModuleFileNameW(nullptr,self,32768)) return Fail("parent-exit","own path unavailable");
    const auto report=DataDirectory()/(L"parent-exit-"+std::to_wstring(GetCurrentProcessId())+L".txt");
    std::filesystem::create_directories(report.parent_path());
    std::filesystem::remove(report);
    std::wstring command=L"\""+std::wstring(self)+L"\" --as-parent \""+report.wstring()+L"\"";
    STARTUPINFOW startup{}; startup.cb=sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(self,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info))
        return Fail("parent-exit","cannot start parent role");
    Handle parent(info.hProcess); CloseHandle(info.hThread);
    if (!Exited(parent.get(),8000)) { TerminateProcess(parent.get(),1); return Fail("parent-exit","parent role hung"); }
    DWORD code=0; GetExitCodeProcess(parent.get(),&code);
    if (code!=7) return Fail("parent-exit","parent role failed before exiting");
    const auto start=Now();
    std::ifstream input(report);
    DWORD pid=0; input>>pid;
    if (!pid) return Fail("parent-exit","host PID not reported");
    Handle host(OpenProcess(SYNCHRONIZE,FALSE,pid));
    if (host.valid() && !Exited(host.get(),timing::heartbeatTimeoutMs+1000))
        return Fail("parent-exit","orphaned host still running");
    std::cout<<"parent-exit: host gone within "<<Now()-start<<" ms after parent death\n";
    return 0;
}
int Run(int argc,wchar_t** argv) {
    if (argc==3 && std::wstring(argv[1])==L"--as-parent") return AsParent(argv[2]);
    if (argc!=2) { std::cerr<<"usage: KidLock.RecoveryTests host-killed|host-frozen|parent-stalled|parent-exit\n"; return 2; }
    const std::wstring scenario=argv[1];
    if (scenario==L"host-killed") return HostKilled();
    if (scenario==L"host-frozen") return HostFrozen();
    if (scenario==L"parent-stalled") return ParentStalled();
    if (scenario==L"parent-exit") return ParentExited();
    return 2;
}
}
int wmain(int argc,wchar_t** argv) {
    try { return Run(argc,argv); }
    catch (const std::exception& error) { std::cerr<<"recovery test error: "<<error.what()<<"\n"; return 1; }
}
