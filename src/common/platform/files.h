#pragma once
#include "pipe.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>

namespace kidlock {
// Development and test override. CTest sets it to a build-local folder so automated
// runs never read or write the user's real settings, acceptance records, PIN or logs.
// The value must be an absolute path; anything else is rejected rather than guessed.
constexpr const wchar_t* dataDirectoryOverride=L"KIDLOCK_DATA_DIRECTORY";
inline std::filesystem::path DefaultDataDirectory() {
    wchar_t local[32768]{};
    const DWORD length=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
    if (!length || length>=32768) throw std::runtime_error("Local data path unavailable.");
    return std::filesystem::path(local)/L"KidLock-v2";
}
inline std::filesystem::path DataDirectory() {
    wchar_t custom[32768]{};
    const DWORD length=GetEnvironmentVariableW(dataDirectoryOverride,custom,32768);
    if (length>=32768) throw std::runtime_error("Data directory override is too long.");
    if (length) {
        std::filesystem::path path(custom);
        if (!path.is_absolute()) throw std::runtime_error("Data directory override must be absolute.");
        return path.lexically_normal().make_preferred();
    }
    return DefaultDataDirectory();
}
inline std::filesystem::path DiagnosticsDirectory() { return DataDirectory()/L"diagnostics"; }
inline bool DataDirectoryOverridden() noexcept {
    return GetEnvironmentVariableW(dataDirectoryOverride,nullptr,0)!=0;
}
inline std::string ReadBoundedText(const std::filesystem::path& path,size_t limit=4096) {
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read local data.");
    std::vector<char> buffer(limit+1);
    input.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));
    const auto read=input.gcount();
    if (read<0 || static_cast<size_t>(read)>limit) throw std::runtime_error("Local data exceeds its size bound.");
    return {buffer.data(),static_cast<size_t>(read)};
}
inline void AtomicWrite(const std::filesystem::path& target,const void* bytes,size_t size) {
    if (size>65536) throw std::runtime_error("Local transaction exceeds its size bound.");
    std::filesystem::create_directories(target.parent_path());
    const auto temporary=target.parent_path()/(target.filename().wstring()+L"-"+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(Now())+L".tmp");
    bool complete=false;
    {
        Handle file(CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if (!file.valid()) throw std::runtime_error("Cannot create local transaction.");
        DWORD written=0;
        complete=WriteFile(file.get(),bytes,static_cast<DWORD>(size),&written,nullptr) &&
            written==size && FlushFileBuffers(file.get());
    }
    if (!complete || !MoveFileExW(temporary.c_str(),target.c_str(),
        MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        throw std::runtime_error("Local save failed; previous data was preserved.");
    }
}
inline void AtomicWriteText(const std::filesystem::path& target,const std::string& text) {
    AtomicWrite(target,text.data(),text.size());
}
}