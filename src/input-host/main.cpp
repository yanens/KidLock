#include "../common/platform/pipe.h"
#include "input/core.h"
#include "../common/utilities/log.h"
#include <sstream>
#include <atomic>
#include <thread>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <algorithm>

namespace {
using namespace kidlock;
constexpr UINT recoveryMessage = WM_APP+7;
struct Host {
    Lifecycle lifecycle;
    PhysicalKeys keys;
    PhysicalButtons buttons;
    Queue<Input,128> events;
    Queue<Packet,16> controls;
    Input pointer{};
    bool pointerPending=false;
    Session session{};
    HHOOK keyboard=nullptr, mouse=nullptr;
    HWND rawWindow=nullptr; bool rawRegistered=false;
    std::atomic<bool> active{false}, stopping{false};
    std::atomic<uint64_t> heartbeat{0}, deadline{0}, emergencyDue{0}, mouseEmergencyDue{0};
    std::atomic<Reason> recovery{Reason::None};
    DWORD thread=0;
    uint32_t mode=0; SessionPolicy policy=SessionPolicy::Supervised;
    unsigned dropped=0,rawMoves=0,emergencyStarts=0,emergencyReleases=0; bool rawEver=false;
    unsigned mouseEmergencyStarts=0,mouseEmergencyReleases=0,deviceArrivals=0,deviceRemovals=0;
    std::atomic<bool> emergencyFired{false}, mouseEmergencyFired{false};
    bool hello=false, exit=false;
    uint64_t idleSince=Now(), lastBeat=0, recoveryAt=0;
    HANDLE parent=nullptr;
    // State-only diagnostic ring, never raw input.
    struct Note { uint64_t time; State state; Reason reason; DWORD error; };
    std::array<Note,128> notes{};
    size_t noteCount=0;
    void NoteState(Reason reason=Reason::None,DWORD error=0) noexcept {
        if (noteCount<notes.size()) notes[noteCount++]={Now(),lifecycle.state(),reason,error};
    }
    void RequestRecovery(Reason reason) noexcept {
        active.store(false);
        Reason expected=Reason::None;
        recovery.compare_exchange_strong(expected,reason);
        PostThreadMessageW(thread,recoveryMessage,0,0);
    }
    void ResetPhysicalState() noexcept {
        keys.Reset(); buttons.Reset();
        emergencyDue.store(0); mouseEmergencyDue.store(0);
    }
    HookState Hooks(uint64_t now) const noexcept {
        return {active.load(),mode,recovery.load()!=Reason::None,now,deadline.load()};
    }
    void RemoveRaw() noexcept {
        if (rawRegistered) {
            RAWINPUTDEVICE devices[2]{{0x01,0x06,RIDEV_REMOVE,nullptr},{0x01,0x02,RIDEV_REMOVE,nullptr}};
            const UINT count=HasMouse(mode)?2u:1u;
            if (!RegisterRawInputDevices(devices,count,sizeof(RAWINPUTDEVICE)))
                NoteState(Reason::HookFailure,GetLastError());
            rawRegistered=false;
        }
        if (rawWindow) { DestroyWindow(rawWindow); rawWindow=nullptr; }
    }
    // Keyboard/mouse arrival or removal while prepared or armed.
    void DeviceChanged(bool removal) noexcept {
        if (removal) ++deviceRemovals; else ++deviceArrivals;
        DeviceCounts counts{};
        UINT total=0;
        if (GetRawInputDeviceList(nullptr,&total,sizeof(RAWINPUTDEVICELIST))==0 && total<=256) {
            std::array<RAWINPUTDEVICELIST,256> list{};
            UINT capacity=total;
            const UINT copied=total?GetRawInputDeviceList(list.data(),&capacity,sizeof(RAWINPUTDEVICELIST)):0;
            if (copied!=static_cast<UINT>(-1)) {
                counts.valid=true;
                for (UINT i=0;i<copied;++i) {
                    if (list[i].dwType==RIM_TYPEKEYBOARD) ++counts.keyboards;
                    if (list[i].dwType==RIM_TYPEMOUSE) ++counts.mice;
                }
            }
        }
        switch (ClassifyDevices(counts,removal,mode)) {
        case DeviceAction::Continue: break;
        case DeviceAction::ResetState: ResetPhysicalState(); break;
        case DeviceAction::Recover: RequestRecovery(Reason::DeviceChange); break;
        }
    }
    bool RemoveHooks() noexcept {
        bool success=true;
        if (keyboard) {
            if (UnhookWindowsHookEx(keyboard)) keyboard=nullptr;
            else { success=false; NoteState(Reason::HookFailure,GetLastError()); }
        }
        if (mouse) {
            if (UnhookWindowsHookEx(mouse)) mouse=nullptr;
            else { success=false; NoteState(Reason::HookFailure,GetLastError()); }
        }
        return success;
    }
    void Disarm(Reason reason) noexcept {
        active.store(false);
        RemoveRaw();
        lifecycle.BeginDisarm(); NoteState(reason);
        if (!RemoveHooks()) { lifecycle.Fault(); NoteState(Reason::HookFailure); }
        ResetPhysicalState();
        events.Clear(); pointerPending=false;
        lifecycle.Reset(); NoteState(reason);
    }
    void QueueControl(Kind kind,Reason reason=Reason::None) noexcept {
        auto packet=Message(session,kind,lifecycle.activation());
        packet.reason=reason;
        if (!controls.Push(packet)) RequestRecovery(Reason::IpcLost);
    }
    ~Host() { active.store(false); RemoveRaw(); RemoveHooks(); }
};
Host* host=nullptr; // Hook-thread-owned context; lifetime includes both hooks.
LRESULT CALLBACK Keyboard(int code,WPARAM message,LPARAM data) noexcept {
    if (code<0 || code!=HC_ACTION || !data) return CallNextHookEx(nullptr,code,message,data);
    auto& h=*host;
    const auto& key=*reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
    if (!KeyMessage(message)) return CallNextHookEx(nullptr,code,message,data);
    const bool down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
    const bool repeat=h.keys.Update(key.vkCode,key.scanCode,key.flags,down);
    const uint64_t now=Now();
    const auto previousEmergency=h.emergencyDue.load();
    const auto nextEmergency=h.keys.HoldDeadline(now);
    if (!previousEmergency && nextEmergency) ++h.emergencyStarts;
    if (previousEmergency && !nextEmergency) ++h.emergencyReleases;
    h.emergencyDue.store(nextEmergency);
    if (KeyboardDecision(code,message,h.Hooks(now))) {
        Input event{};
        event.type=InputType::Key; event.message=static_cast<uint32_t>(message);
        event.vk=NormalizeKey(key.vkCode,key.scanCode,key.flags);
        event.scan=key.scanCode; event.flags=key.flags; event.repeat=repeat;
        event.modifiers=h.keys.Modifiers(); event.timeMs=now;
        if (ForwardKey(down,repeat) && !h.events.Push(event)) ++h.dropped;
        return 1; // Native decision is independent of event delivery.
    }
    return CallNextHookEx(nullptr,code,message,data);
}
LRESULT CALLBACK Mouse(int code,WPARAM message,LPARAM data) noexcept {
    if (code<0 || code!=HC_ACTION || !data) return CallNextHookEx(nullptr,code,message,data);
    auto& h=*host;
    const uint64_t now=Now();
    const auto& mouse=*reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
    // The emergency gesture is tracked from Prepare onward, independent of suppression.
    if (h.buttons.Update(message,mouse.flags)) {
        const auto previous=h.mouseEmergencyDue.load();
        const auto next=h.buttons.HoldDeadline(now);
        if (!previous && next) ++h.mouseEmergencyStarts;
        if (previous && !next) ++h.mouseEmergencyReleases;
        h.mouseEmergencyDue.store(next);
    }
    if (!MouseDecision(code,message,h.Hooks(now))) return CallNextHookEx(nullptr,code,message,data);
    Input event{};
    event.type=message==WM_MOUSEMOVE ? InputType::Move :
        ((message==WM_MOUSEWHEEL || message==WM_MOUSEHWHEEL) ? InputType::Wheel : InputType::Button);
    event.message=static_cast<uint32_t>(message); event.flags=mouse.flags;
    event.x=mouse.pt.x; event.y=mouse.pt.y; event.timeMs=now;
    if (message==WM_MOUSEWHEEL || message==WM_MOUSEHWHEEL)
        event.wheel=static_cast<short>(HIWORD(mouse.mouseData));
    if (message==WM_LBUTTONDOWN || message==WM_LBUTTONUP) event.button=1;
    if (message==WM_RBUTTONDOWN || message==WM_RBUTTONUP) event.button=2;
    if (message==WM_MBUTTONDOWN || message==WM_MBUTTONUP) event.button=3;
    if (message==WM_XBUTTONDOWN || message==WM_XBUTTONUP)
        event.button=HIWORD(mouse.mouseData)==XBUTTON1?4u:5u;
    if (message==WM_MOUSEMOVE) { /* Movement is delivered only by registered Raw Input. */ }
    else if (!h.events.Push(event)) ++h.dropped;
    return 1;
}
LRESULT CALLBACK RawMouse(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
    if (message==WM_INPUT_DEVICE_CHANGE && host && host->rawRegistered) {
        host->DeviceChanged(w==GIDC_REMOVAL);
        return 0;
    }
    if (message==WM_INPUT && host && host->rawRegistered && host->Hooks(Now()).Armed()) {
        RAWINPUT raw{};
        UINT bytes=sizeof(raw);
        const UINT copied=GetRawInputData(reinterpret_cast<HRAWINPUT>(l),RID_INPUT,&raw,
            &bytes,sizeof(RAWINPUTHEADER));
        if (copied==static_cast<UINT>(-1) || copied<sizeof(RAWINPUTHEADER)) {
            host->RequestRecovery(Reason::HookFailure);
        } else if (raw.header.dwType==RIM_TYPEMOUSE && copied>=sizeof(RAWINPUT) && HasMouse(host->mode)) {
            const auto& mouse=raw.data.mouse;
            Input event{};
            event.type=InputType::Move; event.message=WM_INPUT;
            event.flags=mouse.usFlags; event.timeMs=Now();
            if (mouse.usFlags&MOUSE_MOVE_ABSOLUTE) {
                const bool virtualDesktop=(mouse.usFlags&MOUSE_VIRTUAL_DESKTOP)!=0;
                RECT desktop{};
                if (virtualDesktop) {
                    desktop.left=GetSystemMetrics(SM_XVIRTUALSCREEN); desktop.top=GetSystemMetrics(SM_YVIRTUALSCREEN);
                    desktop.right=desktop.left+GetSystemMetrics(SM_CXVIRTUALSCREEN);
                    desktop.bottom=desktop.top+GetSystemMetrics(SM_CYVIRTUALSCREEN);
                } else desktop={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
                const POINT point=MapAbsolute(mouse.lLastX,mouse.lLastY,desktop);
                event.x=point.x; event.y=point.y;
            } else {
                event.coordinateMode=1;
                event.x=mouse.lLastX; event.y=mouse.lLastY;
            }
            if (event.coordinateMode==0 || event.x || event.y) {
                ++host->rawMoves; CoalesceMove(host->pointer,host->pointerPending,event);
            }
        }
    }
    // Required raw-input cleanup; keyboard raw data and raw buttons/wheel are ignored.
    return DefWindowProcW(window,message,w,l);
}
// Keyboard (usage 6) is registered only for device-change notifications; mouse (usage 2)
// also supplies relative movement for the virtual pointer.
bool StartRaw(Host& h) noexcept {
    WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls); cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=RawMouse; cls.lpszClassName=L"KidLock.RawInput";
    if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return false;
    h.rawWindow=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,
        nullptr,cls.hInstance,nullptr);
    if (!h.rawWindow) return false;
    RAWINPUTDEVICE devices[2]{{0x01,0x06,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,h.rawWindow},
        {0x01,0x02,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,h.rawWindow}};
    const UINT count=HasMouse(h.mode)?2u:1u;
    h.rawRegistered=RegisterRawInputDevices(devices,count,sizeof(RAWINPUTDEVICE))!=FALSE;
    h.rawEver=h.rawRegistered; return h.rawRegistered;
}
bool HeldInput() noexcept {
    // High-order physical state only for a finite allowlist of real keys/buttons.
    // Never enumerate logical/IME/toggle virtual-key states.
    const auto down=[](int key) { return (GetAsyncKeyState(key)&0x8000)!=0; };
    for (int key='0'; key<='9'; ++key) if (down(key)) return true;
    for (int key='A'; key<='Z'; ++key) if (down(key)) return true;
    for (int key=VK_F1; key<=VK_F24; ++key) if (down(key)) return true;
    for (int key=VK_NUMPAD0; key<=VK_DIVIDE; ++key) if (down(key)) return true;
    constexpr int keys[]={VK_LCONTROL,VK_RCONTROL,VK_LSHIFT,VK_RSHIFT,VK_LMENU,VK_RMENU,
        VK_LWIN,VK_RWIN,VK_APPS,VK_ESCAPE,VK_RETURN,VK_TAB,VK_SPACE,VK_BACK,
        VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN,VK_INSERT,VK_DELETE,VK_HOME,VK_END,VK_PRIOR,VK_NEXT,
        VK_OEM_1,VK_OEM_PLUS,VK_OEM_COMMA,VK_OEM_MINUS,VK_OEM_PERIOD,VK_OEM_2,VK_OEM_3,
        VK_OEM_4,VK_OEM_5,VK_OEM_6,VK_OEM_7,VK_OEM_102,
        VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2};
    for (const int key:keys) if (down(key)) return true;
    return false;
}
void WriteDiagnostics(const Host& h) noexcept {
    try {
        std::ostringstream out;
        out<<"session ";
        for (auto byte:h.session) out<<std::hex<<static_cast<unsigned>(byte)<<' ';
        out<<std::dec<<" dropped_animation_events="<<h.dropped<<" policy="<<static_cast<unsigned>(h.policy)<<" mode="<<h.mode<<" raw_registered="<<h.rawEver<<" raw_moves="<<h.rawMoves<<" emergency_holds="<<h.emergencyStarts
            <<" emergency_releases="<<h.emergencyReleases<<" emergency_fired="<<h.emergencyFired.load()
            <<" mouse_emergency_holds="<<h.mouseEmergencyStarts<<" mouse_emergency_releases="<<h.mouseEmergencyReleases
            <<" mouse_emergency_fired="<<h.mouseEmergencyFired.load()<<" device_arrivals="<<h.deviceArrivals
            <<" device_removals="<<h.deviceRemovals<<"\n";
        for (size_t i=0;i<h.noteCount;++i) {
            const auto& n=h.notes[i];
            out<<n.time<<" state="<<static_cast<int>(n.state)
               <<" reason="<<static_cast<unsigned>(n.reason)<<" error="<<n.error<<"\n";
        }
        AppendBoundedLog(DiagnosticsDirectory(),L"input-host.log",out.str());
    } catch (...) { /* Diagnostics cannot prevent recovery. */ }
}
void Command(Host& h,const Packet& packet) noexcept {
    h.heartbeat.store(Now());
    if (packet.kind==Kind::Disarm || packet.kind==Kind::Shutdown) {
        h.Disarm(packet.kind==Kind::Shutdown?Reason::Shutdown:Reason::Requested);
        h.controls.Clear();
        h.QueueControl(Kind::Disarmed,Reason::Requested);
        h.exit=true;
        return;
    }
    if (h.recovery.load()!=Reason::None) return;
    if (!h.hello) {
        if (packet.kind!=Kind::Hello) { h.RequestRecovery(Reason::Protocol); return; }
        h.hello=true; h.QueueControl(Kind::Ready); return;
    }
    switch (packet.kind) {
    case Kind::Heartbeat: break;
    case Kind::Prepare:
        if ((packet.mode!=static_cast<uint32_t>(Mode::Keyboard) &&
             packet.mode!=static_cast<uint32_t>(Mode::Mouse) &&
             packet.mode!=static_cast<uint32_t>(Mode::Combined)) ||
            !h.lifecycle.Prepare(packet.activation)) {
            h.RequestRecovery(Reason::Protocol); return;
        }
        h.NoteState();
        h.mode=packet.mode;
        h.deadline.store(Now()+timing::prepareWindowMs);
        h.ResetPhysicalState();
        // Keyboard is installed in mouse-only mode for emergency recognition, forwards all keys.
        h.keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,Keyboard,GetModuleHandleW(nullptr),0);
        if (h.keyboard && (h.mode & static_cast<uint32_t>(Mode::Mouse))!=0)
            h.mouse=SetWindowsHookExW(WH_MOUSE_LL,Mouse,GetModuleHandleW(nullptr),0);
        if (!h.keyboard || ((h.mode & static_cast<uint32_t>(Mode::Mouse))!=0 && !h.mouse)) {
            h.NoteState(Reason::HookFailure,GetLastError());
            h.RequestRecovery(Reason::HookFailure); return;
        }
        h.QueueControl(Kind::Prepared); break;
    case Kind::Arm:
        if (!ValidArmPolicy(packet.mode,packet.durationMs) ||
            h.lifecycle.state()!=State::Preparing ||
            packet.activation!=h.lifecycle.activation()) {
            h.RequestRecovery(Reason::Protocol); return;
        }
        if (HeldInput()) { h.RequestRecovery(Reason::HeldInput); return; }
        h.policy=static_cast<SessionPolicy>(packet.mode);
        h.deadline.store(SafetyDeadline(Now(),h.policy,packet.durationMs));
        if (!h.lifecycle.Arm(packet.activation)) { h.RequestRecovery(Reason::Protocol); return; }
        if (!StartRaw(h)) {
            h.NoteState(Reason::HookFailure,GetLastError());
            h.RequestRecovery(Reason::HookFailure); return;
        }
        h.active.store(true);
        h.QueueControl(Kind::Armed);
        // State ring is in-memory only; no synchronous active-session disk output.
        h.NoteState(); break;
    default: h.RequestRecovery(Reason::Protocol); break;
    }
}
int Run(int argc,wchar_t** argv) {
    // The manifest declares per-monitor-v2 awareness so absolute Raw Input mapping uses
    // physical virtual-desktop pixels. A missing manifest is a build defect.
    const bool perMonitor=AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)!=FALSE;
    if (argc==1 || (argc==2 && std::wstring(argv[1])==L"--smoke-test")) {
        std::wcout<<L"KidLock.InputHost Idle. No hooks installed. Parent/session required.\n"
            <<L"dpi_awareness="<<(perMonitor?L"per-monitor-v2":L"other")<<L"\n";
        return perMonitor?0:3;
    }
    if (!perMonitor) throw std::runtime_error("Per-monitor DPI awareness unavailable.");
    if (argc!=7 || std::wstring(argv[1])!=L"--session" ||
        std::wstring(argv[3])!=L"--parent" || std::wstring(argv[5])!=L"--parent-created")
        throw std::runtime_error("Expected --session HEX --parent PID --parent-created FILETIME.");
    Host h;
    h.session=ParseSession(argv[2]);
    size_t end=0;
    const auto parentNumber=std::stoul(argv[4],&end);
    if (end!=std::wstring(argv[4]).size() || !parentNumber)
        throw std::runtime_error("Invalid parent PID.");
    const uint64_t parentCreated=std::stoull(argv[6],&end);
    if (end!=std::wstring(argv[6]).size()) throw std::runtime_error("Invalid parent creation time.");
    Handle parent(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,parentNumber));
    if (!parent.valid() || CreationTime(parent.get())!=parentCreated)
        throw std::runtime_error("Parent identity mismatch.");
    h.parent=parent.get();
    const HANDLE raw=CreateFileW(PipeName(h.session).c_str(),GENERIC_READ|GENERIC_WRITE,
        0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
    Pipe pipe(raw,h.session);
    DWORD server=0;
    if (!GetNamedPipeServerProcessId(pipe.get(),&server) || server!=parentNumber)
        throw std::runtime_error("Pipe server identity mismatch.");
    DWORD mode=PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe.get(),&mode,nullptr,nullptr))
        throw std::runtime_error("Message mode unavailable.");
    h.thread=GetCurrentThreadId();
    MSG message{};
    PeekMessageW(&message,nullptr,0,0,PM_NOREMOVE);
    host=&h;
    h.heartbeat.store(Now()); h.NoteState();
    const UINT_PTR timer=SetTimer(nullptr,0,10,nullptr);
    if (!timer) throw std::runtime_error("Safety pump timer failed.");
    struct TimerCleanup { UINT_PTR id; ~TimerCleanup() { KillTimer(nullptr,id); } } timerCleanup{timer};
    std::thread watchdog([&h] {
        while (!h.stopping.load()) {
            const auto now=Now();
            const auto due=h.emergencyDue.load(),mouseDue=h.mouseEmergencyDue.load();
            const auto deadline=h.deadline.load();
            const auto reason=Recovery(now,deadline?deadline:UINT64_MAX,h.heartbeat.load(),
                WaitForSingleObject(h.parent,0)==WAIT_TIMEOUT,due && now>=due,mouseDue && now>=mouseDue);
            if (reason!=Reason::None) {
                if (reason==Reason::Emergency) h.emergencyFired.store(true);
                if (reason==Reason::EmergencyMouse) h.mouseEmergencyFired.store(true);
                h.RequestRecovery(reason); break;
            }
            Sleep(5);
        }
    });
    // Guard also covers C++ exceptions after watchdog startup.
    struct WatchCleanup {
        Host& h; std::thread& thread;
        ~WatchCleanup() {
            h.active.store(false); h.stopping.store(true);
            thread.join(); h.Disarm(Reason::Shutdown);
        }
    } cleanup{h,watchdog};
    bool running=true;
    while (running) {
        const BOOL status=GetMessageW(&message,nullptr,0,0);
        if (status<=0) { h.RequestRecovery(Reason::Shutdown); running=false; }
        if (message.message!=WM_TIMER && message.message!=recoveryMessage && running) {
            TranslateMessage(&message); DispatchMessageW(&message); continue;
        }
        const auto reason=h.recovery.load();
        if (reason!=Reason::None && !h.recoveryAt) {
            h.lifecycle.Fault(); h.NoteState(reason);
            h.Disarm(reason); h.controls.Clear(); h.QueueControl(Kind::Fault,reason);
            h.exit=true; h.recoveryAt=Now();
        }
        if (!pipe.Flush()) { h.RequestRecovery(Reason::IpcLost); running=false; continue; }
        // Read at most 16 controls per tick, never let input events starve commands.
        for (int i=0;i<16 && !h.exit;++i) {
            Packet packet{}; bool available=false;
            if (!pipe.Poll(packet,available)) { h.RequestRecovery(Reason::IpcLost); break; }
            if (!available) break;
            Command(h,packet);
        }
        if (!h.exit && Now()-h.lastBeat>=100) { h.QueueControl(Kind::Heartbeat); h.lastBeat=Now(); }
        // Up to packetsPerTick writes while the pipe completes them synchronously: controls
        // first, then the coalesced pointer, then queued events, so neither starves the other.
        bool pointerSent=false;
        for (int sent=0;sent<packetsPerTick && !pipe.busy();++sent) {
            Packet packet{};
            if (h.controls.Pop(packet)) {
                if (!pipe.Send(packet)) { h.RequestRecovery(Reason::IpcLost); break; }
                continue;
            }
            if (h.exit || !h.active.load()) break;
            Input event{};
            if (h.pointerPending && !pointerSent) {
                event=h.pointer; h.pointerPending=false; pointerSent=true;
            } else if (!h.events.Pop(event)) break;
            packet=Message(h.session,Kind::InputEvent,h.lifecycle.activation()); packet.input=event;
            if (!pipe.Send(packet)) { h.RequestRecovery(Reason::IpcLost); break; }
        }
        if (h.exit && ((!pipe.busy() && h.controls.size()==0) ||
                      (h.recoveryAt && Now()-h.recoveryAt>=300))) running=false;
    }
    h.Disarm(h.recovery.load());
    WriteDiagnostics(h);
    return h.recovery.load()==Reason::None ? 0 : 2;
}
}
int wmain(int argc,wchar_t** argv) {
    try { return Run(argc,argv); }
    catch (const std::exception& error) {
        std::cerr<<"InputHost error: "<<error.what()<<"\n"; return 1;
    }
}
