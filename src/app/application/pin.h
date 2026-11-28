#pragma once
#include "../../common/platform/files.h"
#include <bcrypt.h>
#include <dpapi.h>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <sstream>

namespace kidlock {
// Optional parent PIN (4-8 digits, off by default). The PIN only guards Restart and End
// in the parent menu; both emergency gestures always bypass it. The PIN is never stored
// in plaintext and never logged: pin.dat holds a PBKDF2-HMAC-SHA256 hash and salt, and
// the whole record is additionally protected with DPAPI for the current Windows user.
constexpr uint32_t pinIterations=120000;
constexpr size_t pinMinimum=4,pinMaximum=8;
using PinHash=std::array<unsigned char,32>;
using PinSalt=std::array<unsigned char,16>;
struct PinRecord { uint32_t iterations=pinIterations; PinSalt salt{}; PinHash hash{}; };

inline bool ValidPin(std::wstring_view pin) noexcept {
    if (pin.size()<pinMinimum || pin.size()>pinMaximum) return false;
    for (const wchar_t ch:pin) if (ch<L'0' || ch>L'9') return false;
    return true;
}
inline bool ConstantTimeEqual(const PinHash& a,const PinHash& b) noexcept {
    unsigned char difference=0;
    for (size_t i=0;i<a.size();++i) difference|=static_cast<unsigned char>(a[i]^b[i]);
    return difference==0;
}
inline PinHash DerivePin(std::wstring_view pin,const PinSalt& salt,uint32_t iterations) {
    if (!ValidPin(pin) || iterations<10000) throw std::invalid_argument("Invalid PIN derivation input.");
    std::array<unsigned char,pinMaximum> secret{};
    for (size_t i=0;i<pin.size();++i) secret[i]=static_cast<unsigned char>(pin[i]);
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    PinHash hash{};
    NTSTATUS status=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (status>=0) {
        status=BCryptDeriveKeyPBKDF2(algorithm,secret.data(),static_cast<ULONG>(pin.size()),
            const_cast<unsigned char*>(salt.data()),static_cast<ULONG>(salt.size()),iterations,
            hash.data(),static_cast<ULONG>(hash.size()),0);
        BCryptCloseAlgorithmProvider(algorithm,0);
    }
    SecureZeroMemory(secret.data(),secret.size());
    if (status<0) throw std::runtime_error("PIN derivation unavailable.");
    return hash;
}
inline PinRecord CreatePin(std::wstring_view pin) {
    PinRecord record;
    if (BCryptGenRandom(nullptr,record.salt.data(),static_cast<ULONG>(record.salt.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
        throw std::runtime_error("PIN salt unavailable.");
    record.hash=DerivePin(pin,record.salt,record.iterations);
    return record;
}
inline bool VerifyPin(const PinRecord& record,std::wstring_view pin) noexcept {
    try { return ValidPin(pin) && ConstantTimeEqual(DerivePin(pin,record.salt,record.iterations),record.hash); }
    catch (...) { return false; }
}
// Bounded throttling: after three wrong attempts each further one waits 5 s, doubling up
// to 60 s. There is no permanent lockout, and emergency unlock is never throttled.
class PinThrottle final {
    unsigned failures_=0;
    uint64_t blockedUntil_=0;
public:
    static constexpr unsigned freeAttempts=3;
    static constexpr uint64_t baseDelayMs=5000,maximumDelayMs=60000;
    uint32_t WaitSeconds(uint64_t now) const noexcept {
        return now>=blockedUntil_?0u:static_cast<uint32_t>((blockedUntil_-now+999)/1000);
    }
    void Failure(uint64_t now) noexcept {
        ++failures_;
        if (failures_<freeAttempts) return;
        const unsigned exponent=std::min(failures_-freeAttempts,4u);
        blockedUntil_=now+std::min(maximumDelayMs,baseDelayMs<<exponent);
    }
    void Success() noexcept { failures_=0; blockedUntil_=0; }
    unsigned failures() const noexcept { return failures_; }
};
// Fixed-size digit buffer for PIN entry; wiped on every clear and on destruction.
class PinBuffer final {
    std::array<wchar_t,pinMaximum+1> digits_{};
    size_t count_=0;
public:
    PinBuffer()=default;
    PinBuffer(const PinBuffer&)=delete;
    PinBuffer& operator=(const PinBuffer&)=delete;
    ~PinBuffer() { Clear(); }
    bool Add(wchar_t digit) noexcept {
        if (digit<L'0' || digit>L'9' || count_>=pinMaximum) return false;
        digits_[count_++]=digit; return true;
    }
    void Back() noexcept { if (count_) digits_[--count_]=0; }
    void Clear() noexcept { SecureZeroMemory(digits_.data(),sizeof(digits_)); count_=0; }
    size_t size() const noexcept { return count_; }
    std::wstring_view view() const noexcept { return {digits_.data(),count_}; }
};
inline wchar_t DigitFromKey(uint32_t vk) noexcept {
    if (vk>='0' && vk<='9') return static_cast<wchar_t>(vk);
    if (vk>=VK_NUMPAD0 && vk<=VK_NUMPAD9) return static_cast<wchar_t>(L'0'+(vk-VK_NUMPAD0));
    return 0;
}
namespace pin_detail {
inline std::string Hex(const unsigned char* data,size_t size) {
    static constexpr char digits[]="0123456789abcdef";
    std::string text;
    for (size_t i=0;i<size;++i) { text+=digits[data[i]>>4]; text+=digits[data[i]&15]; }
    return text;
}
template<size_t N> bool Unhex(const std::string& text,std::array<unsigned char,N>& out) noexcept {
    if (text.size()!=N*2) return false;
    auto value=[](char c) -> int {
        if (c>='0' && c<='9') return c-'0';
        if (c>='a' && c<='f') return c-'a'+10;
        return -1;
    };
    for (size_t i=0;i<N;++i) {
        const int high=value(text[2*i]),low=value(text[2*i+1]);
        if (high<0 || low<0) return false;
        out[i]=static_cast<unsigned char>(high*16+low);
    }
    return true;
}
inline DATA_BLOB Entropy() noexcept {
    static const char entropy[]="KidLock.v2.ParentPin";
    return {static_cast<DWORD>(sizeof(entropy)-1),reinterpret_cast<BYTE*>(const_cast<char*>(entropy))};
}
}
enum class PinState { Absent, Present, Unreadable };
class PinStore final {
    std::filesystem::path path_;
public:
    explicit PinStore(std::filesystem::path directory=DataDirectory()):path_(directory/L"pin.dat") {}
    const std::filesystem::path& path() const noexcept { return path_; }
    PinState Load(PinRecord& record) const noexcept {
        try {
            if (!std::filesystem::exists(path_)) return PinState::Absent;
            const auto bytes=ReadBoundedText(path_,4096);
            DATA_BLOB input{static_cast<DWORD>(bytes.size()),reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()))};
            DATA_BLOB output{};
            auto entropy=pin_detail::Entropy();
            if (!CryptUnprotectData(&input,nullptr,&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))
                return PinState::Unreadable;
            std::string text(reinterpret_cast<const char*>(output.pbData),output.cbData);
            SecureZeroMemory(output.pbData,output.cbData); LocalFree(output.pbData);
            std::istringstream stream(text);
            std::string header,version,iterations,salt,hash;
            if (!(stream>>header>>version>>iterations>>salt>>hash) || header!="KidLockPin" || version!="1")
                return PinState::Unreadable;
            PinRecord parsed;
            parsed.iterations=static_cast<uint32_t>(std::stoul(iterations));
            if (parsed.iterations<10000 || parsed.iterations>10000000 ||
                !pin_detail::Unhex(salt,parsed.salt) || !pin_detail::Unhex(hash,parsed.hash))
                return PinState::Unreadable;
            record=parsed; return PinState::Present;
        } catch (...) { return PinState::Unreadable; }
    }
    void Save(const PinRecord& record) const {
        const std::string text="KidLockPin 1 "+std::to_string(record.iterations)+" "+
            pin_detail::Hex(record.salt.data(),record.salt.size())+" "+pin_detail::Hex(record.hash.data(),record.hash.size())+"\n";
        DATA_BLOB input{static_cast<DWORD>(text.size()),reinterpret_cast<BYTE*>(const_cast<char*>(text.data()))};
        DATA_BLOB output{};
        auto entropy=pin_detail::Entropy();
        if (!CryptProtectData(&input,L"KidLock parent PIN",&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))
            throw std::runtime_error("PIN protection unavailable.");
        struct Free { DATA_BLOB& blob; ~Free() { LocalFree(blob.pbData); } } release{output};
        AtomicWrite(path_,output.pbData,output.cbData);
    }
    void Remove() const {
        std::error_code error;
        std::filesystem::remove(path_,error);
        if (error) throw std::runtime_error("PIN could not be removed.");
    }
};
}
