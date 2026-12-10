#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace yanEngine {

namespace storage {
enum class Group { Logs, Errors, DebugAI, Verification, Cache, LegacyLogs, Count };
constexpr size_t GroupCount = static_cast<size_t>(Group::Count);

struct Limits {
    unsigned days = 0;
    uint64_t maxBytes = 0;
    size_t maxFiles = 0;
    bool automatic = true;
};

struct Settings {
    std::array<Limits, GroupCount> limits;
    bool valid = true;
    Limits& operator[](Group group) { return limits[static_cast<size_t>(group)]; }
    const Limits& operator[](Group group) const { return limits[static_cast<size_t>(group)]; }
};

struct File {
    std::filesystem::path path;
    uint64_t bytes;
    uint64_t modified;
    uint64_t identity;
    uint32_t volume;
    bool protectedFile;
    bool temporary = false;
};

struct Preview {
    uint64_t bytes = 0;
    size_t count = 0;
    uint64_t protectedBytes = 0;
    size_t protectedCount = 0;
    std::vector<File> candidates;
    bool available = true;
};

struct CleanupResult {
    size_t removed = 0;
    size_t skipped = 0;
    uint64_t bytes = 0;
};

Settings LoadSettings(const std::filesystem::path& root);
bool SaveSettings(const std::filesystem::path& root, const Settings& settings);
const char* Label(Group group);
std::filesystem::path Folder(Group group);
std::filesystem::path ProjectRoot();

// All paths through the supplied parent must be real local directories.
bool PlainDirectories(const std::filesystem::path& parent, const std::filesystem::path& directory);
bool ReadFile(const std::filesystem::path& path, File& result);
Preview Plan(std::vector<File> files, const Limits& limits);
Preview Scan(const std::filesystem::path& root, Group group, const Limits& limits);
CleanupResult Apply(const std::filesystem::path& root, Group group, const Preview& preview);
CleanupResult DeleteFiles(const std::filesystem::path& root, const std::vector<File>& candidates);
void RunAutomatic(const std::filesystem::path& root);

}

} // namespace yanEngine
