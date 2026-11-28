#pragma once
#include "../protocol/protocol.h"
#include <sddl.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>

namespace kidlock {
class Handle {
    HANDLE value_ = INVALID_HANDLE_VALUE;
public:
    Handle() = default;
    explicit Handle(HANDLE value) noexcept : value_(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { if (valid()) CloseHandle(value_); }
    bool valid() const noexcept { return value_ && value_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const noexcept { return value_; }
    void reset(HANDLE value = INVALID_HANDLE_VALUE) noexcept {
        if (valid()) CloseHandle(value_);
        value_ = value;
    }
};
inline Session RandomSession() {
    Session result{};
    if (BCryptGenRandom(nullptr, result.data(), static_cast<ULONG>(result.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        throw std::runtime_error("Session randomness unavailable.");
    return result;
}
inline std::wstring Hex(const Session& session) {
    std::wstring text;
    constexpr wchar_t digits[] = L"0123456789abcdef";
    for (const auto byte : session) { text += digits[byte >> 4]; text += digits[byte & 15]; }
    return text;
}
inline Session ParseSession(const std::wstring& text) {
    if (text.size() != 32) throw std::runtime_error("Invalid session.");
    Session result{};
    auto nibble = [](wchar_t ch) -> unsigned char {
        if (ch >= L'0' && ch <= L'9') return static_cast<unsigned char>(ch - L'0');
        if (ch >= L'a' && ch <= L'f') return static_cast<unsigned char>(ch - L'a' + 10);
        throw std::runtime_error("Invalid session.");
    };
    for (size_t i=0; i<result.size(); ++i)
        result[i] = static_cast<unsigned char>((nibble(text[i*2]) << 4) | nibble(text[i*2+1]));
    return result;
}
inline std::wstring PipeName(const Session& session) {
    return LR"(\\.\pipe\KidLock-v2-)" + Hex(session);
}
inline uint64_t CreationTime(HANDLE process) {
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(process, &created, &exited, &kernel, &user))
        throw std::runtime_error("Process identity unavailable.");
    return (uint64_t(created.dwHighDateTime) << 32) | created.dwLowDateTime;
}
inline HANDLE CreateUserPipe(const Session& session) {
    Handle token;
    HANDLE raw{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw))
        throw std::runtime_error("Current user token unavailable.");
    token.reset(raw);
    DWORD size=0;
    GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
    std::vector<unsigned char> buffer(size);
    if (!GetTokenInformation(token.get(), TokenUser, buffer.data(), size, &size))
        throw std::runtime_error("Current user SID unavailable.");
    LPWSTR sid=nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid))
        throw std::runtime_error("SID conversion failed.");
    const std::wstring sddl = L"D:P(A;;GA;;;" + std::wstring(sid) + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR descriptor=nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(),
        SDDL_REVISION_1, &descriptor, nullptr)) throw std::runtime_error("Pipe ACL failed.");
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
    HANDLE pipe = CreateNamedPipeW(PipeName(session).c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, sizeof(Packet)*16, sizeof(Packet)*16, 0, &attributes);
    LocalFree(descriptor);
    return pipe;
}
// Exactly one read and one write outstanding. Buffers stay alive until completion.
class Pipe {
    Handle handle_, readEvent_, writeEvent_;
    OVERLAPPED read_{}, write_{};
    Packet incoming_{}, outgoing_{};
    bool reading_=false, writing_=false;
    uint64_t writeStart_=0;
    Session session_;
    bool CheckRead(Packet& packet, bool& available) {
        DWORD bytes=0;
        if (!GetOverlappedResult(handle_.get(), &read_, &bytes, FALSE)) {
            if (GetLastError()==ERROR_IO_INCOMPLETE) return true;
            return false;
        }
        reading_=false;
        if (bytes!=sizeof(Packet) || !Valid(incoming_, session_)) return false;
        packet=incoming_;
        available=true;
        return true;
    }
public:
    Pipe(HANDLE handle, const Session& session)
        : handle_(handle), readEvent_(CreateEventW(nullptr,TRUE,FALSE,nullptr)),
          writeEvent_(CreateEventW(nullptr,TRUE,FALSE,nullptr)), session_(session) {
        if (!handle_.valid() || !readEvent_.valid() || !writeEvent_.valid())
            throw std::runtime_error("Pipe resources unavailable.");
        read_.hEvent=readEvent_.get();
        write_.hEvent=writeEvent_.get();
    }
    ~Pipe() {
        // Named-pipe cancellation is completed before OVERLAPPED storage is destroyed.
        CancelIoEx(handle_.get(), nullptr);
        DWORD ignored=0;
        if (reading_) GetOverlappedResult(handle_.get(), &read_, &ignored, TRUE);
        if (writing_) GetOverlappedResult(handle_.get(), &write_, &ignored, TRUE);
    }
    HANDLE get() const noexcept { return handle_.get(); }
    bool Poll(Packet& packet, bool& available) {
        available=false;
        if (!reading_) {
            ResetEvent(readEvent_.get());
            reading_=true;
            DWORD bytes=0;
            if (ReadFile(handle_.get(), &incoming_, sizeof(incoming_), &bytes, &read_)) {
                reading_=false;
                if (bytes!=sizeof(Packet) || !Valid(incoming_,session_)) return false;
                packet=incoming_; available=true; return true;
            }
            if (GetLastError()!=ERROR_IO_PENDING) { reading_=false; return false; }
        }
        return CheckRead(packet,available);
    }
    bool Flush() {
        if (!writing_) return true;
        DWORD bytes=0;
        if (!GetOverlappedResult(handle_.get(), &write_, &bytes, FALSE)) {
            if (GetLastError()!=ERROR_IO_INCOMPLETE) return false;
            return Now()-writeStart_ < 250;
        }
        writing_=false;
        return bytes==sizeof(Packet);
    }
    bool busy() const noexcept { return writing_; }
    bool Send(const Packet& packet) {
        if (writing_) return false;
        outgoing_=packet;
        ResetEvent(writeEvent_.get());
        writeStart_=Now();
        DWORD bytes=0;
        if (WriteFile(handle_.get(), &outgoing_, sizeof(outgoing_), &bytes, &write_))
            return bytes==sizeof(Packet);
        if (GetLastError()!=ERROR_IO_PENDING) return false;
        writing_=true;
        return true;
    }
};
inline Packet Message(const Session& session, Kind kind, uint64_t activation=0) noexcept {
    Packet packet{};
    packet.session=session; packet.kind=kind; packet.activation=activation;
    return packet;
}
}