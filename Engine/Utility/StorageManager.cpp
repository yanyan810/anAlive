#include "StorageManager.h"
#include "AssetCache.h"
#include "StorageLease.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <nlohmann/json.hpp>

namespace YanEngine {

namespace storage {
namespace {
namespace fileSystem = std::filesystem;
using Json = nlohmann::json;
constexpr uint64_t day = 864000000000ull;
constexpr uint64_t MB = 1000000;
constexpr uint64_t GiB = 1024ull * 1024 * 1024;
constexpr auto settingsPath = L"generated/storage-settings.json";
constexpr std::array keys{"logs", "errors", "debugAI", "verification", "cache"};
constexpr Limits legacyLimits{1, 0, 0, false};

// Exact names from the old build and verification commands. The old build
// captures under generated/ are eligible only while empty.
constexpr std::array legacyLogs{
    L"build-Debug.log", L"build-Development.log", L"build-Release.log",
    L"build-Debug-game.log", L"build-Release-game.log", L"build-Release-check.log",
    L"build-explosion-check.log", L"build-fade-alpha-Debug.log", L"build-fade-alpha-Release.log",
    L"build-noise-Debug-console.log", L"build-noise-Release-console.log",
    L"build-placement-Debug-console.log", L"build-placement-Debug-elevated.log",
    L"build-placement-Debug-final.log", L"build-placement-Release-console.log",
    L"build-placement-Release-final.log", L"build-spawn-groups-Debug-output.log",
    L"build-title-explosion-Debug-console.log", L"build-title-explosion-Release-console.log",
    L"build-title-flicker-Debug-console.log", L"build-title-flicker-Release-console.log",
    L"build-title-instruction-Debug-console.log", L"build-title-instruction-Release-console.log",
    L"build-title-unalive-Debug-console.log", L"build-title-unalive-Release-console.log",
    L"build-transition-Debug-console.log", L"build-transition-Debug.log", L"build-transition-Release.log",
    L"build-transition-fixes-Debug.log", L"build-transition-fixes-Release.log",
    L"test-noise-Debug-console.log", L"test-noise-Release-console.log",
    L"test-title-explosion-console.log", L"test-title-flicker-console.log",
    L"test-title-instruction-console.log", L"test-title-unalive-console.log",
    L"generated/build-doorway-Debug-console.log", L"generated/build-doorway-Release-console.log",
    L"generated/camera-build-debug-console.log", L"generated/camera-build-release-console.log",
    L"generated/camera-editor-build-debug-console.log", L"generated/camera-editor-build-release-console.log",
    L"generated/camera-path-build-debug.log", L"generated/camera-path-build-release.log",
    L"generated/camera-path-visible-build-debug.log", L"generated/camera-path-visible-build-release.log",
    L"generated/hotel-architecture-build-Debug.log", L"generated/hotel-architecture-build-Release.log",
    L"generated/hotel-build-Debug.log", L"generated/hotel-build-Release.log",
    L"generated/hotel-interior-build-Debug.log", L"generated/hotel-interior-build-Release.log",
    L"generated/player-visual-build-debug-console.log", L"generated/player-visual-build-release-console.log",
    L"generated/weapon-editor-build.log", L"generated/weapon-workspace-build.log",
};

Settings Defaults() {
    Settings settings;
    settings.limits = {{{7, 100 * MB}, {30, 100 * MB}, {7, 100 * MB}, {14, 200 * MB}, {0, 2 * GiB, 4096}}};
    return settings;
}

fileSystem::path Absolute(const fileSystem::path& path) {
    return fileSystem::absolute(path).lexically_normal();
}

uint64_t TimeValue(FILETIME time) {
    return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

bool Exists(const fileSystem::path& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::optional<std::string> GitLegacyStatus(const fileSystem::path& root, const std::vector<File>& files) {
    // Always use this checkout's index and worktree, including linked worktrees.
    if (GetEnvironmentVariableW(L"GIT_INDEX_FILE", nullptr, 0) ||
        GetEnvironmentVariableW(L"GIT_COMMON_DIR", nullptr, 0)) return std::nullopt;
    const auto pathSize = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    if (!pathSize) return std::nullopt;
    std::wstring searchPath(pathSize, L'\0');
    const auto size = GetEnvironmentVariableW(L"PATH", searchPath.data(), pathSize);
    if (!size || size >= pathSize) return std::nullopt;
    wchar_t executable[32768];
    const auto length = SearchPathW(searchPath.c_str(), L"git.exe", nullptr, std::size(executable), executable, nullptr);
    if (!length || length >= std::size(executable) || !fileSystem::path(executable).is_absolute()) return std::nullopt;

    std::wstring command = L"\"" + std::wstring(executable) + L"\" --no-optional-locks --git-dir=.git --work-tree=. "
        L"-c core.fsmonitor=false -c core.ignoreCase=true status --porcelain=v1 -z --ignored=traditional "
        L"--untracked-files=all --no-renames --";
    for (const auto& file : files) {
        command += L" :(icase,literal)" + file.path.lexically_relative(root).generic_wstring();
    }

    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &inheritable, 65536)) return std::nullopt;
    const Handle reader(read, CloseHandle);
    Handle writer(write, CloseHandle);
    if (!SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0)) return std::nullopt;
    const auto nullDevice = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr);
    if (nullDevice == INVALID_HANDLE_VALUE) return std::nullopt;
    const Handle quiet(nullDevice, CloseHandle);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = startup.hStdError = nullDevice;
    startup.hStdOutput = write;
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
        nullptr, root.c_str(), &startup, &child)) return std::nullopt;
    const Handle process(child.hProcess, CloseHandle);
    CloseHandle(child.hThread);
    writer.reset();

    // The command requests only known paths. Fail closed on error or oversized output.
    if (WaitForSingleObject(process.get(), 3000) != WAIT_OBJECT_0) {
        TerminateProcess(process.get(), 1);
        return std::nullopt;
    }
    DWORD exitCode = 0, available = 0, bytes = 0;
    if (!GetExitCodeProcess(process.get(), &exitCode) || exitCode) return std::nullopt;
    if (!PeekNamedPipe(read, nullptr, 0, nullptr, &available, nullptr)) {
        if (GetLastError() == ERROR_BROKEN_PIPE) return std::string{};
        return std::nullopt;
    }
    if (available > 8192) return std::nullopt;
    std::string status(available, '\0');
    if (available && (!::ReadFile(read, status.data(), available, &bytes, nullptr) || bytes != available)) {
        return std::nullopt;
    }
    return status;
}

std::string GitPathKey(const std::string_view& name) {
    std::string key(name);
    for (auto& c : key) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return key;
}

bool IsKept(const fileSystem::path& root, const fileSystem::path& path) {
    auto marker = path;
    marker += L".keep";
    if (Exists(marker)) return true;
    for (auto dir = path.parent_path(); dir != root && dir.has_relative_path(); dir = dir.parent_path()) {
        if (Exists(dir / L".keep")) return true;
    }
    return false;
}

std::optional<std::vector<File>> LegacyFiles(const fileSystem::path& root) {
    std::vector<File> files;
    const bool keepRoot = Exists(root / L".keep");
    for (const auto name : legacyLogs) {
        const auto path = root / name;
        const bool inGenerated = path.parent_path() != root;
        File file{};
        if (!PlainDirectories(root, path.parent_path()) || !ReadFile(path, file) ||
            (inGenerated && file.bytes != 0)) continue;
        file.protectedFile |= keepRoot || IsKept(root, path);
        files.push_back(std::move(file));
    }
    if (files.empty()) return files;
    const auto status = GitLegacyStatus(root, files);
    if (!status) return std::nullopt;

    std::unordered_set<std::string> ignored, changed;
    const std::string_view records(*status);
    for (size_t i = 0; i < records.size();) {
        const auto end = records.find('\0', i);
        if (end == std::string_view::npos || end - i <= 3 || records[i + 2] != ' ') return std::nullopt;
        auto key = GitPathKey(records.substr(i + 3, end - i - 3));
        // A staged deletion with a recreated ignored copy emits both records.
        (records.substr(i, 2) == "!!" ? ignored : changed).insert(std::move(key));
        i = end + 1;
    }
    for (auto& file : files) {
        const auto key = GitPathKey(file.path.lexically_relative(root).generic_string());
        file.protectedFile |= !ignored.contains(key) || changed.contains(key);
    }
    return files;
}

bool GetIdentity(HANDLE handle, File& file) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    file.bytes = (static_cast<uint64_t>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    file.modified = TimeValue(info.ftLastWriteTime);
    file.identity = (static_cast<uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
    file.volume = info.dwVolumeSerialNumber;
    file.protectedFile = info.nNumberOfLinks != 1 || (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY);
    return true;
}

bool CanDelete(const File& file, bool remove) {
    const auto handle = CreateFileW(file.path.c_str(), DELETE | FILE_READ_ATTRIBUTES, 0, nullptr,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    File current{};
    bool ok = GetIdentity(handle, current) && !current.protectedFile &&
        current.volume == file.volume && current.identity == file.identity &&
        current.bytes == file.bytes && current.modified == file.modified;
    if (ok && remove) {
        FILE_DISPOSITION_INFO disposition{TRUE};
        ok = SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition)) != FALSE;
    }
    CloseHandle(handle);
    return ok;
}

template<class Visitor>
void List(const fileSystem::path& root, const fileSystem::path& dir, Visitor&& visit) {
    if (!PlainDirectories(root, dir)) return;
    std::error_code error;
    for (fileSystem::directory_iterator it(dir, error), end; it != end && !error; it.increment(error)) visit(*it);
}

void MatchFiles(const fileSystem::path& root, const fileSystem::path& dir, const std::wregex& pattern, std::vector<File>& files) {
    List(root, dir, [&](const fileSystem::directory_entry& item) {
        const auto name = item.path().filename().wstring();
        if (!std::regex_match(name, pattern)) return;
        File file{};
        if (ReadFile(item.path(), file)) {
            file.protectedFile |= IsKept(root, file.path);
            files.push_back(std::move(file));
        }
    });
}

// These are producer-owned paths and filenames. Never sweep generated/ recursively.
std::vector<File> ManagedFiles(const fileSystem::path& root, Group group) {
    std::vector<File> files;
    if (group == Group::Logs) {
        static const std::wregex logs(LR"(build-(Debug|Release|Development)(\.[0-9]{8}T[0-9]{13}Z-[0-9]+)?\.log)");
        MatchFiles(root, root / Folder(group), logs, files);
    } else if (group == Group::Errors) {
        static const std::wregex errors(LR"([0-9]{4}-[0-9]{4}-[0-9]{4}\.dmp|d3d12-device-removed-[0-9]+-[0-9]+\.log)");
        static const std::wregex transport(LR"(transport_error\.log(\.1)?)");
        MatchFiles(root, root / Folder(group), errors, files);
        MatchFiles(root, root / Folder(Group::DebugAI), transport, files);
    } else if (group == Group::DebugAI) {
        static const std::wregex diagnostics(LR"(debug_ai_(frames|issues|events)\.jsonl(\.[0-9]+-[0-9]+\.old)?|debug_ai_report\.txt|issue_replay_[0-9]+_frame_[0-9]+\.jsonl)");
        static const std::wregex session(LR"(Debug_[0-9]+)");
        const auto base = root / Folder(group);
        MatchFiles(root, base, diagnostics, files);
        for (auto type : {L"ai", L"player"}) {
            List(root, base / type, [&](const fileSystem::directory_entry& item) {
                if (std::regex_match(item.path().filename().wstring(), session)) {
                    MatchFiles(root, item.path(), diagnostics, files);
                }
            });
        }
    } else if (group == Group::Verification) {
        static const std::wregex registered(LR"([a-zA-Z0-9._-]+\.result\.(txt|json|csv|html|png))");
        static const std::wregex reports(LR"((result|scene-result)(-(Debug|Release|Development))?\.txt|runtime-failure\.txt|stage0[1-4]-smoke(-(Debug|Release|Development))?\.txt|trace\.txt|[a-z][a-z0-9-]*-trace\.csv|gpu\.csv|fade-in-frames(-(Debug|Release|Development))?\.csv)");
        static const std::wregex loadingReports(LR"((result|formats|cache-namespace|(baseline|cold|warm)-result)\.txt|((baseline|cold|warm)-)?(models|stages)\.csv|comparison\.csv)");
        static const std::wregex captures(LR"((preview-[0-9][0-9a-z-]*|[0-9]{2}-[a-z0-9-]+|disappear-(visible-three-with-debris|empty-reference|hidden-three-with-debris|restored-three-with-debris))\.png)");
        const auto generated = root / L"generated";
        MatchFiles(root, root / Folder(group), registered, files);
        MatchFiles(root, generated / L"debug_ai/scenarios/results", registered, files);
        static const std::wregex viewerReport(LR"(report_[0-9]+\.(json|html))");
        MatchFiles(root, generated / L"debug_ai/reports", viewerReport, files);
        static const std::wregex runId(LR"([a-f0-9]{32})");
        static const std::wregex runReport(LR"((result|observations|server-error)\.txt|(benchmark-results|gpu)\.json)");
        static const std::wregex runLog(LR"(live-ai-[a-f0-9]{32}-server-error\.log)");
        MatchFiles(root, generated / L"logs/verification", runLog, files);
        const auto liveRuns = generated / L"live-ai-tests";
        List(root, liveRuns, [&](const fileSystem::directory_entry& item) {
            if (std::regex_match(item.path().filename().wstring(), runId)) MatchFiles(root, item.path(), runReport, files);
        });
        static const std::wregex benchmarkId(LR"([0-9]{8}-[0-9]{6}-[0-9]{3})");
        static const std::wregex benchmarkReport(LR"(report\.(md|json))");
        List(root, generated / L"project-research-benchmark", [&](const fileSystem::directory_entry& item) {
            if (std::regex_match(item.path().filename().wstring(), benchmarkId)) MatchFiles(root, item.path(), benchmarkReport, files);
        });
        static const std::wregex transitionImages(LR"((title|game|clear|game-over)\.png)");
        MatchFiles(root, generated / L"scene-transition-check", transitionImages, files);
        for (auto name : {L"enemy-ai-tests", L"enemy-pool-tests", L"transition-tests", L"scene-transition-check",
            L"upper-hotel-tests", L"enemy-stairs-tests", L"hotel-tests", L"hotel-combat-tests", L"placement-tests",
            L"stage-lighting-tests", L"title-tests", L"title-demo-tests", L"muzzle-light-tests", L"throwable-tests"}) {
            const auto dir = generated / name;
            MatchFiles(root, dir, reports, files);
            for (auto config : {L"Debug", L"Release", L"Development"}) MatchFiles(root, dir / config, reports, files);
        }
        for (auto name : {L"gameover-tests", L"camera-tests"}) {
            const auto dir = generated / name;
            MatchFiles(root, dir, reports, files);
            for (auto stage : {L"stage01", L"stage02", L"stage03", L"stage04"}) {
                MatchFiles(root, dir / stage, reports, files);
                MatchFiles(root, dir / stage, captures, files);
                for (auto config : {L"Debug", L"Release", L"Development"}) {
                    MatchFiles(root, dir / stage / config, reports, files);
                    MatchFiles(root, dir / stage / config, captures, files);
                }
            }
        }
        const auto loading = generated / L"loading-tests";
        MatchFiles(root, loading, loadingReports, files);
        for (auto config : {L"Debug", L"Release", L"Development"}) MatchFiles(root, loading / config, loadingReports, files);
    } else if (group == Group::Cache) {
        const auto cache = root / Folder(group);
        if (PlainDirectories(root, cache)) files = assetLoading::ListCache(cache);
        for (auto& file : files) file.protectedFile |= IsKept(root, file.path);
    }
    return files;
}

}

const char* Label(Group group) {
    switch (group) {
    case Group::Logs: return "Build logs";
    case Group::Errors: return "Error logs";
    case Group::DebugAI: return "DebugAI logs";
    case Group::Verification: return "Verification results";
    case Group::Cache: return "Asset cache";
    case Group::LegacyLogs: return "Legacy build / verification logs";
    default: return "";
    }
}

fileSystem::path Folder(Group group) {
    switch (group) {
    case Group::Logs: return L"generated/logs/build";
    case Group::Errors: return L"Dumps";
    case Group::DebugAI: return L"generated/debug_ai";
    case Group::Verification: return L"generated/verification";
    case Group::Cache: return assetLoading::kCacheRoot;
    default: return {};
    }
}

fileSystem::path ProjectRoot() {
    return fileSystem::current_path();
}

bool PlainDirectories(const fileSystem::path& parent, const fileSystem::path& directory) {
    const auto root = Absolute(parent);
    auto dir = Absolute(directory);
    const auto relative = dir.lexically_relative(root);
    if (relative.empty() || *relative.begin() == L"..") return false;
    for (;;) {
        const auto attributes = GetFileAttributesW(dir.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if (dir == root) return true;
        dir = dir.parent_path();
    }
}

bool ReadFile(const fileSystem::path& path, File& result) {
    const auto handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    const bool ok = GetIdentity(handle, result);
    CloseHandle(handle);
    if (ok) result.path = path;
    return ok;
}

Settings LoadSettings(const fileSystem::path& root) {
    auto settings = Defaults();
    try {
        const auto path = root / settingsPath;
        if (!Exists(path)) return settings;
        File file{};
        if (!PlainDirectories(root, path.parent_path()) || !ReadFile(path, file) || file.protectedFile ||
            file.bytes > 65536) throw std::runtime_error("Invalid storage settings file");
        std::ifstream stream(path);
        Json data = Json::parse(stream);
        if (data.at("version") != 1 || !data.at("limits").is_object()) throw std::runtime_error("Invalid storage settings");
        const auto& groups = data.at("limits");
        for (size_t i = 0; i < keys.size(); ++i) {
            if (!groups.contains(keys[i])) continue;
            const auto& item = groups.at(keys[i]);
            auto read = [&item](const char* name, uint64_t fallback, uint64_t max) {
                if (!item.contains(name)) return fallback;
                const auto& value = item.at(name);
                if (!value.is_number_unsigned() || value.get<uint64_t>() > max)
                    throw std::runtime_error("Storage limit out of range");
                return value.get<uint64_t>();
            };
            auto& limit = settings.limits[i];
            limit.days = static_cast<unsigned>(read("days", limit.days, 36500));
            limit.maxBytes = read("maxBytes", limit.maxBytes, 1024ull * GiB);
            limit.maxFiles = static_cast<size_t>(read("maxFiles", limit.maxFiles, 10000000));
            limit.automatic = item.value("automatic", limit.automatic);
        }
    } catch (const std::exception&) {
        settings = Defaults();
        settings.valid = false;
    }
    return settings;
}

bool SaveSettings(const fileSystem::path& root, const Settings& settings) {
    const auto path = root / settingsPath;
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".tmp";
    bool created = false;
    try {
        fileSystem::create_directories(path.parent_path());
        File existing{};
        if (!PlainDirectories(root, path.parent_path()) || (Exists(path) &&
            (!ReadFile(path, existing) || existing.protectedFile))) return false;
        Json data = {{"version", 1}, {"limits", Json::object()}};
        for (size_t i = 0; i < keys.size(); ++i) {
            const auto& limit = settings.limits[i];
            data["limits"][keys[i]] = {{"days", limit.days}, {"maxBytes", limit.maxBytes},
                {"maxFiles", limit.maxFiles}, {"automatic", limit.automatic}};
        }
        const auto bytes = data.dump(2) + '\n';
        const auto temp = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
            FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (temp == INVALID_HANDLE_VALUE) return false;
        created = true;
        DWORD written = 0;
        const auto size = static_cast<DWORD>(bytes.size());
        const bool saved = WriteFile(temp, bytes.data(), size, &written, nullptr) && written == size;
        CloseHandle(temp);
        if (saved && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    } catch (const std::exception&) {}
    std::error_code error;
    if (created) fileSystem::remove(temporary, error);
    return false;
}

Preview Plan(std::vector<File> files, const Limits& limits) {
    Preview result;
    result.count = files.size();
    FILETIME current{};
    GetSystemTimeAsFileTime(&current);
    const auto now = TimeValue(current);
    uint64_t eligibleBytes = 0;
    size_t eligibleCount = 0;
    for (const auto& file : files) {
        result.bytes += file.bytes;
        if (file.temporary) continue;
        if (!file.protectedFile) {
            eligibleBytes += file.bytes;
            ++eligibleCount;
        }
    }
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) {
        return a.modified != b.modified ? a.modified < b.modified : a.path < b.path;
    });
    for (const auto& file : files) {
        const auto age = file.modified < now ? now - file.modified : 0;
        const bool expired = file.temporary ? age > day : limits.days && age > limits.days * day;
        const bool overLimit = !file.temporary && ((limits.maxBytes && eligibleBytes > limits.maxBytes) ||
            (limits.maxFiles && eligibleCount > limits.maxFiles));
        if (file.protectedFile || ((expired || overLimit) && !CanDelete(file, false))) {
            result.protectedBytes += file.bytes;
            ++result.protectedCount;
        } else if (expired || overLimit) {
            result.candidates.push_back(file);
        } else {
            continue;
        }
        if (!file.temporary && !file.protectedFile) {
            eligibleBytes -= file.bytes;
            --eligibleCount;
        }
    }
    return result;
}

Preview Scan(const fileSystem::path& root, Group group, const Limits& limits) {
    const auto base = Absolute(root);
    if (group == Group::LegacyLogs) {
        if (auto files = LegacyFiles(base)) return Plan(std::move(*files), legacyLimits);
        return {.available = false};
    }
    auto files = ManagedFiles(base, group);
    if (group == Group::Verification && !files.empty()) {
        const VerificationLease lease(base, true);
        if (!lease) {
            for (auto& file : files) file.protectedFile = true;
        }
    }
    return Plan(std::move(files), limits);
}

CleanupResult DeleteFiles(const fileSystem::path& root, const std::vector<File>& candidates) {
    CleanupResult result;
    const auto base = Absolute(root);
    for (const auto& file : candidates) {
        const auto path = Absolute(file.path);
        if (!file.protectedFile && PlainDirectories(base, path.parent_path()) && !IsKept(base, path) &&
            CanDelete(file, true)) {
            ++result.removed;
            result.bytes += file.bytes;
        } else {
            ++result.skipped;
        }
    }
    return result;
}

CleanupResult Apply(const fileSystem::path& root, Group group, const Preview& preview) {
    if (preview.candidates.empty()) return {};
    std::optional<VerificationLease> lease;
    if (group == Group::Verification) {
        lease.emplace(Absolute(root), true);
        if (!*lease) return {0, preview.candidates.size(), 0};
    }
    CleanupResult result;
    try {
        if (group == Group::LegacyLogs) {
            const auto current = Scan(root, group, {});
            auto checked = preview.candidates;
            for (auto& file : checked) {
                file.protectedFile |= std::none_of(current.candidates.begin(), current.candidates.end(),
                    [&file](const File& allowed) { return file.path == allowed.path; });
            }
            return DeleteFiles(root, checked);
        }
        result = DeleteFiles(root, preview.candidates);
    } catch (const std::exception&) {
        result.skipped = preview.candidates.size();
    }
    return result;
}

void RunAutomatic(const fileSystem::path& root) {
    try {
        const auto settings = LoadSettings(root);
        if (!settings.valid) return;
        for (auto group : {Group::Logs, Group::Errors, Group::DebugAI, Group::Verification}) {
            if (const auto& limit = settings[group]; limit.automatic) Apply(root, group, Scan(root, group, limit));
        }
    } catch (const std::exception&) {
        // Maintenance must never prevent the game or tests from starting.
    }
}

}

} // namespace YanEngine
