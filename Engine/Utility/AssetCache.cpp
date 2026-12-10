#include "AssetCache.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace YanEngine {

namespace assetLoading {
namespace {
namespace fileSystem = std::filesystem;

bool IsPlainDirectory(const fileSystem::path& path) {
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool IsCacheName(const std::wstring_view& name, const std::wstring_view& extension) {
    return name.size() == 16 + extension.size() && name.ends_with(extension) &&
        name.substr(0, 16).find_first_not_of(L"0123456789abcdef") == std::wstring_view::npos;
}

bool IsCacheTemporary(const std::wstring_view& name, const std::wstring_view& extension) {
    const size_t stemLength = 16 + extension.size();
    if (name.size() <= stemLength + 4 || !name.ends_with(L".tmp") ||
        !IsCacheName(name.substr(0, stemLength), extension)) return false;
    const auto suffix = name.substr(stemLength, name.size() - stemLength - 4);
    if (!suffix.starts_with(L'.')) return false;
    const auto separator = suffix.find(L'.', 1);
    return separator != std::wstring_view::npos && separator > 1 && separator + 1 < suffix.size() &&
        suffix.substr(1, separator - 1).find_first_not_of(L"0123456789") == std::wstring_view::npos &&
        suffix.substr(separator + 1).find_first_not_of(L"0123456789") == std::wstring_view::npos;
}

void InspectCacheDirectory(const fileSystem::path& directory, const std::wstring_view& extension,
    std::vector<storage::File>& entries) {
    if (!IsPlainDirectory(directory)) return;

    std::error_code error;
    for (fileSystem::directory_iterator item(directory, error), end; !error && item != end; item.increment(error)) {
        const auto& path = item->path();
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        const auto name = path.filename().wstring();
        if (!IsCacheName(name, extension) && !IsCacheTemporary(name, extension)) continue;

        storage::File file{};
        if (storage::ReadFile(path, file)) {
            file.temporary = name.ends_with(L".tmp");
            entries.push_back(std::move(file));
        }
    }
}

void MaintainCache(uintmax_t newBytes) {
    constexpr uintmax_t writeInterval = 128ull * 1024 * 1024;
    static std::mutex mutex;
    static uintmax_t written = 0;
    static size_t writes = 0;
    const std::lock_guard lock(mutex);
    written += newBytes;
    if (newBytes && ++writes < 32 && written < writeInterval) return;
    written = 0;
    writes = 0;
    const auto root = storage::ProjectRoot();
    const auto settings = storage::LoadSettings(root);
    const auto& limit = settings[storage::Group::Cache];
    if (settings.valid && limit.automatic) {
        storage::Apply(root, storage::Group::Cache, storage::Scan(root, storage::Group::Cache, limit));
    }
}
}

std::vector<storage::File> ListCache(const fileSystem::path& root) {
    std::vector<storage::File> entries;
    try {
        if (!IsPlainDirectory(root)) return entries;
        InspectCacheDirectory(root / L"models", L".ymodel", entries);
        InspectCacheDirectory(root / L"textures", L".ytex", entries);

        std::error_code error;
        for (fileSystem::directory_iterator item(root, error), end; !error && item != end; item.increment(error)) {
            const auto name = item->path().filename().wstring();
            if (!IsPlainDirectory(item->path()) ||
                name.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::wstring::npos)
                continue;
            InspectCacheDirectory(item->path() / L"models", L".ymodel", entries);
            InspectCacheDirectory(item->path() / L"textures", L".ytex", entries);
        }
    } catch (const std::exception&) {
        // Disk maintenance is optional even when the cache is enabled.
    }
    return entries;
}

void PruneCache(const fileSystem::path& root, uintmax_t byteLimit, size_t fileLimit) {
    const auto preview = storage::Plan(ListCache(root), {0, byteLimit, fileLimit});
    storage::DeleteFiles(root, preview.candidates);
}

bool CacheEnabled() {
    if (!Option("YAN_ASSET_CACHE")) return false;
    static std::once_flag initialMaintenance;
    std::call_once(initialMaintenance, [] { MaintainCache(0); });
    return true;
}

void WriteCacheFile(const fileSystem::path& target, const std::span<const uint64_t>& header,
    const std::span<const uint8_t>& data) {
    const auto bytes = header.size_bytes() + data.size_bytes();
    if (bytes > 512ull * 1024 * 1024) return;
    fileSystem::path temp;
    try {
        fileSystem::create_directories(target.parent_path());
        temp = Temporary(target);
        std::ofstream file(temp, std::ios::binary);
        file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size_bytes()));
        file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size_bytes()));
        file.close();
        if (file && MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            MaintainCache(bytes);
            return;
        }
    } catch (const std::exception&) {
        // Readers fall back to the source asset if the cache cannot be saved.
    }
    std::error_code error;
    if (!temp.empty()) fileSystem::remove(temp, error);
}
}

} // namespace YanEngine
