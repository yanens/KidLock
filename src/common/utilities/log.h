#pragma once
#include "../platform/files.h"
#include <string>
#include <fstream>

namespace kidlock {
inline bool AppendBoundedLog(const std::filesystem::path& directory,
    const std::wstring& name,std::string batch,const std::string& header="",
    uint64_t limit=65536) noexcept {
    try {
        const std::filesystem::path leaf(name);
        if (leaf.filename()!=leaf || name.empty() || limit<1024 || header.size()>=limit) return false;
        if (batch.size()>limit-header.size()) batch.erase(0,batch.size()-static_cast<size_t>(limit-header.size()));
        std::filesystem::create_directories(directory);
        const auto path=directory/leaf;
        bool fresh=!std::filesystem::exists(path);
        const uint64_t current=fresh?0:std::filesystem::file_size(path);
        if (!fresh && current+batch.size()>limit) {
            const auto previous=directory/(leaf.stem().wstring()+L".previous"+leaf.extension().wstring());
            std::filesystem::remove(previous);
            std::filesystem::rename(path,previous); fresh=true;
        }
        std::ofstream output(path,std::ios::binary|std::ios::app);
        if (fresh) output<<header;
        output<<batch;
        output.flush();
        return static_cast<bool>(output);
    } catch (...) { return false; }
}
}