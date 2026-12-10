#pragma once
#include "AssetLoadProfile.h"
#include "StorageManager.h"
#include "StringUtility.h"
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <span>
#include <Windows.h>

namespace yanEngine {

namespace assetLoading {
inline const std::filesystem::path kCacheRoot=L"generated/asset-cache";

inline uint64_t Hash(const std::span<const uint8_t>& bytes) {
    uint64_t result=14695981039346656037ull;
    const auto* data=bytes.data();
    for(size_t i=0;i<bytes.size();++i) { result^=data[i]; result*=1099511628211ull; }
    return result;
}
inline std::string Key(const std::string& text) {
    std::ostringstream s;
    s<<std::hex<<std::setw(16)<<std::setfill('0')<<Hash({reinterpret_cast<const uint8_t*>(text.data()),text.size()});
    return s.str();
}
inline std::filesystem::path Path(const std::string& utf8) { return std::filesystem::path(stringUtility::ConvertString(utf8)); }
inline std::string Canonical(const std::string& path) {
    return stringUtility::ConvertString(std::filesystem::weakly_canonical(Path(path)).wstring());
}
inline std::string FileStamp(const std::string& path) {
    const auto p=Path(path);
    if(!std::filesystem::is_regular_file(p)) return Canonical(path)+":missing";
    return Canonical(path)+":"+std::to_string(std::filesystem::file_size(p))+":"+
        std::to_string(std::filesystem::last_write_time(p).time_since_epoch().count());
}
inline std::filesystem::path CachePath(const std::string& kind,const std::string& key,const std::string& ext) {
    auto root=kCacheRoot;
    char space[128]{}; const auto length=GetEnvironmentVariableA("YAN_ASSET_CACHE_NAMESPACE",space,sizeof(space));
    const std::string name(space);
    if(length && length<sizeof(space) && name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos)
        root/=name;
    return root/kind/(Key(key)+ext);
}
inline std::filesystem::path Temporary(const std::filesystem::path& target) {
    return target.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetCurrentThreadId())+L".tmp";
}
bool CacheEnabled();
std::vector<storage::File> ListCache(const std::filesystem::path& root);
void PruneCache(const std::filesystem::path& root, uintmax_t byteLimit, size_t fileLimit);
void WriteCacheFile(const std::filesystem::path& target, const std::span<const uint64_t>& header,
    const std::span<const uint8_t>& data);

inline bool LoadBlob(const std::filesystem::path& target,uint64_t sourceSignature,std::vector<uint8_t>& data) {
    try {
        std::ifstream file(target,std::ios::binary|std::ios::ate); if(!file) return false;
        const auto size=file.tellg(); if(size<24 || size>512*1024*1024) return false;
        file.seekg(0); uint64_t header[3]{}; file.read(reinterpret_cast<char*>(header),sizeof(header));
        if(!file || header[0]!=0x59414e4444533032ull || header[1]!=sourceSignature) return false;
        data.resize(static_cast<size_t>(size)-sizeof(header)); file.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size()));
        return file && Hash(data)==header[2];
    } catch(const std::exception&) { return false; }
}
inline void SaveBlob(const std::filesystem::path& target,uint64_t sourceSignature,const std::span<const uint8_t>& data) {
    const uint64_t header[]{0x59414e4444533032ull,sourceSignature,Hash(data)};
    WriteCacheFile(target,header,data);
}
}

} // namespace yanEngine
