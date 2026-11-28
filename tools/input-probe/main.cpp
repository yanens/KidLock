#include <windows.h>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include "policy.h"

namespace {
using Clock = std::chrono::steady_clock;
struct Event {
    unsigned long long sequence;
    DWORD vk, scan;
    WPARAM message;
    int code;
    DWORD flags;
    bool suppress, calledNext;
    LRESULT result;
    long long relativeUs, durationNs;
};
// Callback and output run on the hook-owning thread, never concurrently.
struct Session {
    std::array<Event, 2048> events{};
    size_t count = 0;
    unsigned long long total = 0;
    bool suppress = false;
    bool armed = false;
    Clock::time_point start{};
    Clock::time_point deadline{};
};
Session session;
std::atomic<DWORD> ownerThread{0};
constexpr UINT cancelMessage = WM_APP + 1;

LRESULT CALLBACK KeyboardProc(int code, WPARAM message, LPARAM data) {
    if (code < 0) return CallNextHookEx(nullptr, code, message, data);
    if (code != HC_ACTION || !data)
        return CallNextHookEx(nullptr, code, message, data);
    const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
    // Escape is observed solely for cancellation; it is neither stored nor suppressed.
    if (key.vkCode == VK_ESCAPE && message == WM_KEYDOWN) {
        session.armed = false;
        PostThreadMessageW(ownerThread.load(), cancelMessage, 0, 0);
    }
    if (!probe::IsWindowsKey(key.vkCode))
        return CallNextHookEx(nullptr, code, message, data);
    const auto begin = Clock::now();
    // Fail open even if the timer message is delayed.
    const bool suppress = probe::ShouldSuppress(code, message, key.vkCode,
        session.armed && begin < session.deadline, session.suppress);
    const LRESULT result = suppress ? 1 : CallNextHookEx(nullptr, code, message, data);
    const auto sequence = ++session.total;
    if (session.count < session.events.size()) {
        session.events[session.count++] = {sequence, key.vkCode, key.scanCode,
            message, code, key.flags, suppress, !suppress, result,
            std::chrono::duration_cast<std::chrono::microseconds>(begin - session.start).count(),
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - begin).count()};
    }
    return result;
}

BOOL WINAPI ConsoleControl(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT ||
        type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) {
        const DWORD thread = ownerThread.load();
        return thread && PostThreadMessageW(thread, cancelMessage, 0, 0);
    }
    return FALSE;
}
class Hook final {
    HHOOK value_ = nullptr;
public:
    Hook() = default;
    Hook(const Hook&) = delete;
    Hook& operator=(const Hook&) = delete;
    bool Install() {
        value_ = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, GetModuleHandleW(nullptr), 0);
        return value_ != nullptr;
    }
    bool Remove() {
        if (!value_) return true;
        if (!UnhookWindowsHookEx(value_)) return false;
        value_ = nullptr;
        return true;
    }
    ~Hook() { Remove(); }
};
class Timer final {
public:
    UINT_PTR id = 0;
    ~Timer() { if (id) KillTimer(nullptr, id); }
};
std::filesystem::path DefaultLogs() {
    std::array<wchar_t, 32768> buffer{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer.data(),
                                                static_cast<DWORD>(buffer.size()));
    if (!length || length >= buffer.size())
        throw std::runtime_error("LOCALAPPDATA unavailable; specify --log-dir.");
    return std::filesystem::path(buffer.data()) / L"KidLock-v2" / L"diagnostics" / L"input-probe";
}
std::wstring SessionId() {
    SYSTEMTIME now{};
    GetSystemTime(&now);
    wchar_t text[96]{};
    swprintf_s(text, L"%04u%02u%02uT%02u%02u%02u%03uZ-%lu-%llu",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
        now.wMilliseconds, GetCurrentProcessId(), GetTickCount64());
    return text;
}
void Usage() {
    std::wcout << L"KidLock.InputProbe (starts unarmed)\n"
        L"  --smoke-test : exit without installing any hook\n"
        L"  --observe | --suppress [--seconds 1..30] [--log-dir PATH]\n"
        L"Default duration: 15 seconds. Escape / Ctrl+C cancels. No automatic rearm.\n";
}
int Run(int argc, wchar_t** argv) {
    Usage();
    bool mode = false, smoke = false;
    int seconds = 15;
    std::filesystem::path logDirectory;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--smoke-test") smoke = true;
        else if (arg == L"--observe" || arg == L"--suppress") {
            if (mode) throw std::runtime_error("Specify exactly one mode.");
            mode = true;
            session.suppress = arg == L"--suppress";
        } else if (arg == L"--seconds" && i + 1 < argc) {
            const std::wstring value = argv[++i];
            size_t end = 0;
            seconds = std::stoi(value, &end);
            if (end != value.size() || seconds < 1 || seconds > 30)
                throw std::runtime_error("Duration must be 1..30 seconds.");
        } else if (arg == L"--log-dir" && i + 1 < argc) logDirectory = argv[++i];
        else throw std::runtime_error("Unknown or incomplete argument.");
    }
    if (smoke && mode) throw std::runtime_error("Smoke test cannot be combined with a hook mode.");
    if (smoke || !mode) {
        std::wcout << L"UNARMED: no hook installed. Exiting.\n";
        return 0;
    }
    std::wcout << (session.suppress
        ? L"Suppress ONLY left/right Windows logo keys. Other keyboard and mouse input stays available.\n"
        : L"Observe ONLY Windows logo key diagnostics. All input is forwarded.\n");
    std::wcout << L"Close old KidLock instances; ensure no old hook is armed. Close Start.\n"
        L"Release Windows keys. Do not type sensitive information during diagnostics.\n"
        L"Escape or Ctrl+C cancels. Automatic removal after " << seconds << L" seconds.\n"
        L"Type ARM to confirm these conditions and explicitly approve this single session: ";
    std::wstring confirmation;
    if (!std::getline(std::wcin, confirmation) || confirmation != L"ARM") {
        std::wcout << L"Cancelled unarmed.\n";
        return 0;
    }
    if (logDirectory.empty()) logDirectory = DefaultLogs();
    std::filesystem::create_directories(logDirectory);
    const auto id = SessionId();
    const auto path = logDirectory / (id + L".csv");
    // Open before arming, write only after removal.
    std::ofstream output(path, std::ios::out | std::ios::trunc);
    if (!output) throw std::runtime_error("Cannot open diagnostic file.");
    MSG message{};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    ownerThread.store(GetCurrentThreadId());
    if (!SetConsoleCtrlHandler(ConsoleControl, TRUE))
        throw std::runtime_error("Cannot install cancellation handler.");
    struct ControlCleanup {
        ~ControlCleanup() { SetConsoleCtrlHandler(ConsoleControl, FALSE); ownerThread.store(0); }
    } controlCleanup;
    Timer timer;
    timer.id = SetTimer(nullptr, 0, static_cast<UINT>(seconds * 1000), nullptr);
    if (!timer.id) throw std::runtime_error("Cannot establish deadline timer.");
    Hook hook;
    session.start = Clock::now();
    session.deadline = session.start + std::chrono::seconds(seconds);
    if (!hook.Install()) {
        std::cerr << "SetWindowsHookExW failed: " << GetLastError() << "\n";
        return 2;
    }
    session.armed = true;
    // No console output or disk I/O while the hook is armed.
    const char* reason = "deadline";
    bool messageFailure = false;
    while (Clock::now() < session.deadline) {
        const BOOL status = GetMessageW(&message, nullptr, 0, 0);
        if (status <= 0) {
            reason = status == -1 ? "message-error" : "quit";
            messageFailure = status == -1;
            break;
        }
        if (message.message == cancelMessage) { reason = "cancel"; break; }
        if (message.message == WM_TIMER && message.wParam == timer.id) break;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    session.armed = false;
    const bool removed = hook.Remove();
    std::string asciiId;
    for (const wchar_t ch : id) asciiId.push_back(static_cast<char>(ch));
    output << "# session=" << asciiId
        << " mode=" << (session.suppress ? "suppress" : "observe")
        << " seconds=" << seconds << " reason=" << reason
        << " hook_removed=" << removed << " dropped=" << session.total - session.count << "\n";
    output << "sequence,vk,scan,message,hook_code,flags,down,extended,injected,lower_integrity_injected,suppress,called_next,return,relative_us,callback_ns\n";
    for (size_t i = 0; i < session.count; ++i) {
        const auto& e = session.events[i];
        output << e.sequence << ',' << e.vk << ',' << e.scan << ',' << e.message << ','
            << e.code << ',' << e.flags << ','
            << (e.message == WM_KEYDOWN || e.message == WM_SYSKEYDOWN) << ','
            << ((e.flags & LLKHF_EXTENDED) != 0) << ','
            << ((e.flags & LLKHF_INJECTED) != 0) << ','
            << ((e.flags & LLKHF_LOWER_IL_INJECTED) != 0) << ','
            << e.suppress << ',' << e.calledNext << ',' << e.result << ','
            << e.relativeUs << ',' << e.durationNs << '\n';
    }
    output.flush();
    std::wcout << L"UNARMED. Hook removed: " << (removed ? L"yes" : L"NO")
        << L". Diagnostic session: " << id << L"\nLog: " << path.wstring() << L"\n";
    if (!output) throw std::runtime_error("Diagnostic write failed.");
    return removed && !messageFailure ? 0 : 3;
}
}
int wmain(int argc, wchar_t** argv) {
    try { return Run(argc, argv); }
    catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
}