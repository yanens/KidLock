#pragma once
#include "../../common/platform/pipe.h"
#include "../../input-host/input/core.h"
#include <filesystem>
#include <memory>

namespace kidlock {
enum class ParentState { Connecting, Ready, Preparing, Armed, Closing, Closed };
class HostSession final {
    Session session_=RandomSession();
    Handle rawPipe_, connectEvent_, child_, job_;
    OVERLAPPED connect_{};
    std::unique_ptr<Pipe> pipe_;
    Queue<Packet,16> controls_;
    ParentState state_=ParentState::Connecting;
    bool pending_=false, requestArm_=false, prepareSent_=false, armSent_=false;
    uint64_t start_=Now(), received_=start_, beat_=start_, prepared_=0, armed_=0, closing_=0;
    Mode mode_; SessionPolicy policy_=SessionPolicy::Supervised; uint32_t armDurationMs_=0;
    bool jobAssigned_=false;
    Reason reason_=Reason::None;
    DWORD childId_=0;
    unsigned events_=0;
    void (*sink_)(void*,const Input&) noexcept=nullptr; void* context_=nullptr;
    bool sawReady_=false, sawArmed_=false,keepIdle_=false;
    void Queue(Kind kind) {
        if (!controls_.Push(Message(session_,kind,1))) Stop(Reason::IpcLost);
    }
    bool Connect() {
        if (pending_) {
            DWORD bytes=0;
            if (!GetOverlappedResult(rawPipe_.get(),&connect_,&bytes,FALSE)) {
                if (GetLastError()==ERROR_IO_INCOMPLETE) return false;
                Stop(Reason::IpcLost); return false;
            }
            pending_=false;
        }
        ULONG client=0;
        if (!GetNamedPipeClientProcessId(rawPipe_.get(),&client) || client!=childId_)
            throw std::runtime_error("InputHost peer identity mismatch.");
        wchar_t image[32768]{}; DWORD size=32768;
        wchar_t own[32768]{};
        if (!QueryFullProcessImageNameW(child_.get(),0,image,&size) ||
            !GetModuleFileNameW(nullptr,own,32768))
            throw std::runtime_error("InputHost image identity unavailable.");
        const auto expected=std::filesystem::path(own).parent_path()/L"KidLock.InputHost.exe";
        if (_wcsicmp(image,expected.c_str())!=0)
            throw std::runtime_error("Unexpected InputHost image.");
        HANDLE copy{};
        if (!DuplicateHandle(GetCurrentProcess(),rawPipe_.get(),GetCurrentProcess(),
            &copy,0,FALSE,DUPLICATE_SAME_ACCESS)) throw std::runtime_error("Pipe ownership failed.");
        pipe_=std::make_unique<Pipe>(copy,session_);
        rawPipe_.reset();
        Queue(Kind::Hello);
        return true;
    }
    void Finish() noexcept {
        if (child_.valid() && WaitForSingleObject(child_.get(),0)==WAIT_TIMEOUT) {
            // Only the retained handle returned from our own CreateProcess.
            if (!TerminateProcess(child_.get(),4) ||
                WaitForSingleObject(child_.get(),100)!=WAIT_OBJECT_0) reason_=Reason::IpcLost;
        }
        if (pending_) {
            CancelIoEx(rawPipe_.get(),&connect_);
            DWORD ignored=0;
            GetOverlappedResult(rawPipe_.get(),&connect_,&ignored,TRUE);
            pending_=false;
        }
        pipe_.reset();
        rawPipe_.reset();
        state_=ParentState::Closed;
    }
public:
    // boundedMs is the host safety deadline for SessionPolicy::Bounded (see BoundedSafetyMs).
    HostSession(Mode mode,bool requestArm,void (*sink)(void*,const Input&) noexcept=nullptr,
        void* context=nullptr,bool keepIdle=false,SessionPolicy policy=SessionPolicy::Supervised,
        uint32_t boundedMs=0):requestArm_(requestArm),mode_(mode),sink_(sink),context_(context),keepIdle_(keepIdle) {
        policy_=policy;
        armDurationMs_=ArmDurationMs(policy,boundedMs);
        if (requestArm && !ValidArmPolicy(static_cast<uint32_t>(policy),armDurationMs_))
            throw std::invalid_argument("Invalid session policy.");
        try {
            // Kill-on-close job: if this process dies for any reason, Windows terminates the
            // host with it, independent of the host's own parent watchdog.
            job_.reset(CreateJobObjectW(nullptr,nullptr));
            if (!job_.valid()) job_.reset();
            else {
                JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
                limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|
                    JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
                if (!SetInformationJobObject(job_.get(),JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
                    job_.reset();
            }
            rawPipe_.reset(CreateUserPipe(session_));
            connectEvent_.reset(CreateEventW(nullptr,TRUE,FALSE,nullptr));
            if (!rawPipe_.valid() || !connectEvent_.valid())
                throw std::runtime_error("InputHost channel unavailable.");
            connect_.hEvent=connectEvent_.get();
            if (!ConnectNamedPipe(rawPipe_.get(),&connect_)) {
                const auto error=GetLastError();
                if (error==ERROR_IO_PENDING) pending_=true;
                else if (error!=ERROR_PIPE_CONNECTED) throw std::runtime_error("Pipe listen failed.");
            }
            wchar_t own[32768]{};
            if (!GetModuleFileNameW(nullptr,own,32768)) throw std::runtime_error("App path unavailable.");
            const auto exe=std::filesystem::path(own).parent_path()/L"KidLock.InputHost.exe";
            std::wstring command=L"\"" + exe.wstring() + L"\" --session " + Hex(session_) +
                L" --parent " + std::to_wstring(GetCurrentProcessId()) +
                L" --parent-created " + std::to_wstring(CreationTime(GetCurrentProcess()));
            STARTUPINFOW startup{}; startup.cb=sizeof(startup);
            PROCESS_INFORMATION info{};
            if (!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,
                CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,exe.parent_path().c_str(),&startup,&info))
                throw std::runtime_error("KidLock.InputHost.exe could not be started.");
            child_.reset(info.hProcess); childId_=info.dwProcessId;
            Handle thread(info.hThread);
            // A failed assignment leaves the host's own parent watchdog as the guard.
            jobAssigned_=job_.valid() && AssignProcessToJobObject(job_.get(),child_.get());
            if (ResumeThread(thread.get())==static_cast<DWORD>(-1))
                throw std::runtime_error("KidLock.InputHost.exe could not be resumed.");
        } catch (...) { Finish(); throw; }
    }
    HostSession(const HostSession&)=delete;
    HostSession& operator=(const HostSession&)=delete;
    ~HostSession() {
        Stop(Reason::Shutdown);
        const auto until=Now()+300;
        while (state_!=ParentState::Closed && Now()<until) {
            try { Tick(false); } catch (...) { break; }
            Sleep(5);
        }
        Finish();
    }
    ParentState state() const noexcept { return state_; }
    Reason reason() const noexcept { return reason_; }
    bool readySeen() const noexcept { return sawReady_; }
    bool armedSeen() const noexcept { return sawArmed_; }
    unsigned events() const noexcept { return events_; }
    SessionPolicy policy() const noexcept { return policy_; }
    uint32_t armDurationMs() const noexcept { return armDurationMs_; }
    bool jobAssigned() const noexcept { return jobAssigned_; }
    // Non-owning; for diagnostics and the isolated recovery tests only.
    HANDLE child() const noexcept { return child_.get(); }
    void Stop(Reason reason=Reason::Requested) noexcept {
        if (state_==ParentState::Closed || state_==ParentState::Closing) return;
        reason_=reason;
        state_=ParentState::Closing; closing_=Now();
        controls_.Clear();
        controls_.Push(Message(session_,Kind::Disarm,1));
    }
    void Tick(bool coverage) {
        if (state_==ParentState::Closed) return;
        const auto now=Now();
        if (state_==ParentState::Closing && now-closing_>=300) { Finish(); return; }
        if (WaitForSingleObject(child_.get(),0)==WAIT_OBJECT_0 && !pipe_) {
            if (reason_==Reason::None) reason_=Reason::IpcLost;
            Finish(); return;
        }
        if (state_!=ParentState::Closing &&
            (now-received_>=timing::heartbeatTimeoutMs ||
             (!sawReady_ && now-start_>=timing::readyTimeoutMs))) Stop(Reason::HeartbeatLost);
        // Parent-side backstop for the host safety deadline (never for Continuous sessions).
        if (state_!=ParentState::Closing && armed_ && armDurationMs_ &&
            now-armed_>=uint64_t(armDurationMs_)+timing::parentBackstopMarginMs) Stop(Reason::Deadline);
        if (!pipe_) {
            if (state_==ParentState::Closing) return;
            if (!Connect()) return;
        }
        if (!pipe_->Flush()) { Stop(Reason::IpcLost); return; }
        for (int i=0;i<32;++i) {
            Packet packet{}; bool available=false;
            if (!pipe_->Poll(packet,available)) { Stop(Reason::IpcLost); break; }
            if (!available) break;
            received_=now;
            if (state_==ParentState::Closing && packet.kind!=Kind::Disarmed && packet.kind!=Kind::Fault)
                continue;
            if (packet.kind==Kind::Ready && !sawReady_) {
                sawReady_=true; state_=ParentState::Ready;
                if (!requestArm_ && !keepIdle_) Stop(Reason::Requested);
            } else if (packet.kind==Kind::Prepared && prepareSent_ && packet.activation==1) {
                if (prepared_) { Stop(Reason::Protocol); break; }
                prepared_=now;
            } else if (packet.kind==Kind::Armed && armSent_ && packet.activation==1) {
                if (sawArmed_) { Stop(Reason::Protocol); break; }
                state_=ParentState::Armed; sawArmed_=true; armed_=now;
            } else if (packet.kind==Kind::Fault || packet.kind==Kind::Disarmed) {
                if (state_!=ParentState::Closing) {
                    reason_=packet.reason; state_=ParentState::Closing; closing_=now;
                    controls_.Clear();
                }
            } else if (packet.kind==Kind::InputEvent) {
                ++events_; if (sink_ && state_==ParentState::Armed) sink_(context_,packet.input);
            }
            else if (packet.kind!=Kind::Heartbeat) { Stop(Reason::Protocol); break; }
        }
        if (WaitForSingleObject(child_.get(),0)==WAIT_OBJECT_0) {
            if (state_!=ParentState::Closing) reason_=Reason::IpcLost;
            Finish(); return;
        }
        if (state_!=ParentState::Closing && requestArm_ && !coverage) Stop(Reason::Requested);
        if (state_==ParentState::Ready && requestArm_ && coverage && !prepareSent_) {
            auto packet=Message(session_,Kind::Prepare,1);
            packet.mode=static_cast<uint32_t>(mode_);
            if (!controls_.Push(packet)) Stop(Reason::IpcLost);
            else { prepareSent_=true; state_=ParentState::Preparing; }
        }
        if (state_==ParentState::Preparing && coverage && prepared_ && !armSent_ &&
            now-prepared_>=timing::armDelayMs) {
            auto packet=Message(session_,Kind::Arm,1);
            packet.mode=static_cast<uint32_t>(policy_);
            packet.durationMs=armDurationMs_;
            if (!controls_.Push(packet)) Stop(Reason::IpcLost);
            else armSent_=true;
        }
        if (state_!=ParentState::Closing && now-beat_>=timing::heartbeatIntervalMs) { Queue(Kind::Heartbeat); beat_=now; }
        if (!pipe_->busy()) {
            Packet packet{};
            if (controls_.Pop(packet) && !pipe_->Send(packet)) Stop(Reason::IpcLost);
        }
    }
};
}