#include "../../src/app/ipc/host_session.h"
#include <atomic>
#include <iostream>

namespace {
using namespace kidlock;
std::atomic<bool> cancel{false};
BOOL WINAPI Control(DWORD code) {
    if (code==CTRL_C_EVENT || code==CTRL_BREAK_EVENT || code==CTRL_CLOSE_EVENT) {
        cancel.store(true); return TRUE;
    }
    return FALSE;
}
int Run(int argc,wchar_t** argv) {
    if (argc!=2) {
        std::wcout<<L"InputHost test controller: --connect-only | --keyboard-test | --mouse-test\n"
            L"No arguments: no child, no hooks. Combined interception is not enabled.\n";
        return argc==1?0:1;
    }
    bool connectOnly=false;
    Mode mode=Mode::Keyboard;
    const std::wstring arg=argv[1];
    if (arg==L"--connect-only") connectOnly=true;
    else if (arg==L"--keyboard-test") mode=Mode::Keyboard;
    else if (arg==L"--mouse-test") mode=Mode::Mouse;
    else throw std::runtime_error("Unknown mode.");
    if (!connectOnly) {
        std::wcout<<L"SUPERVISED 15-second InputHost test. Close old KidLock and release keys/buttons.\n"
            L"Only the selected device is suppressed. No overlays in this diagnostic controller.\n"
            L"Emergency: hold Ctrl + Shift + F12 for 2 seconds. Automatic timeout: 15 seconds.\n"
            L"Type ARM KEYBOARD or ARM MOUSE to approve the selected single session: ";
        std::wstring answer;
        std::getline(std::wcin,answer);
        if (answer!=(mode==Mode::Keyboard?L"ARM KEYBOARD":L"ARM MOUSE")) {
            std::wcout<<L"Cancelled unarmed.\n"; return 0;
        }
    }
    if (!SetConsoleCtrlHandler(Control,TRUE)) throw std::runtime_error("Cancellation handler failed.");
    struct Handler { ~Handler() { SetConsoleCtrlHandler(Control,FALSE); } } handler;
    HostSession session(mode,!connectOnly);
    const auto start=Now();
    while (session.state()!=ParentState::Closed && Now()-start<20000) {
        if (cancel.load()) session.Stop();
        session.Tick(true);
        Sleep(5);
    }
    if (session.state()!=ParentState::Closed) session.Stop();
    const auto reason=session.reason();
    const bool expected=IsExpectedEnd(reason);
    std::wcout<<L"InputHost test ended; ready="<<session.readySeen()
        <<L" armed="<<session.armedSeen()<<L" reason="<<static_cast<unsigned>(reason)
        <<L" events_received="<<session.events()
        <<L" exited="<<(session.state()==ParentState::Closed)<<L"\n";
    return expected && session.readySeen() && (!connectOnly || !session.armedSeen()) &&
        session.state()==ParentState::Closed?0:2;
}
}
int wmain(int argc,wchar_t** argv) {
    try { return Run(argc,argv); }
    catch (const std::exception& error) {
        std::cerr<<"Controller error: "<<error.what()<<"\n"; return 1;
    }
}