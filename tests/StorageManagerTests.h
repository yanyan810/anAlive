#pragma once

#include "Utility/AssetCache.h"
#include "Utility/StorageLease.h"
#include "DebugAI/DebugLogger.h"

inline int RunStorageManagerTests() {
    using namespace yanEngine::storage;
    namespace fs = std::filesystem;
    const auto project = ProjectRoot();
    const auto root = fs::temp_directory_path() /
        (L"yan-storage-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    if (!fs::create_directory(root)) return 1;
    std::vector<fs::path> files;
    const auto put = [&](const fs::path& path, const std::string& bytes, std::chrono::hours age) {
        const auto target = root / path;
        fs::create_directories(target.parent_path());
        files.push_back(target);
        std::ofstream(target, std::ios::binary) << bytes;
        fs::last_write_time(target, fs::file_time_type::clock::now() - age);
        return target;
    };
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    std::string result;
    int code = 0;
    try {
        const auto oldLog = put(Folder(Group::Logs) / "build-Release.log", "old", std::chrono::hours(8 * 24));
        const auto youngLog = put(Folder(Group::Logs) / "build-Debug.log", "new", std::chrono::hours(0));
        const auto activeLog = put(Folder(Group::Logs) / "build-Development.log", "used", std::chrono::hours(8 * 24));
        const auto error = put(Folder(Group::Errors) / "2026-1101-0102.dmp", "error", std::chrono::hours(31 * 24));
        const auto debug = put(Folder(Group::DebugAI) / "debug_ai_frames.jsonl.1-2.old", "frames", std::chrono::hours(8 * 24));
        const auto replay = put(Folder(Group::DebugAI) / "player/sessions/keep/manifest.json", "replay", std::chrono::hours(31 * 24));
        const auto source = put(Folder(Group::Logs) / "user.cpp", "source", std::chrono::hours(99 * 24));
        const auto oldReport = put(Folder(Group::Verification) / "old.result.txt", "old", std::chrono::hours(15 * 24));
        const auto keptReport = put(Folder(Group::Verification) / "kept.result.txt", "saved", std::chrono::hours(99 * 24));
        put(Folder(Group::Verification) / "kept.result.txt.keep", "", std::chrono::hours(0));
        const auto recentReport = put(Folder(Group::Verification) / "recent.result.txt", "new", std::chrono::hours(0));
        const auto cacheA = put(Folder(Group::Cache) / "textures/0123456789abcdef.ytex", "old", std::chrono::hours(2));
        const auto cacheB = put(Folder(Group::Cache) / "models/abcdef0123456789.ymodel", "new", std::chrono::hours(0));

        auto settings = LoadSettings(root);
        check(settings.valid && settings[Group::Logs].days == 7 && settings[Group::Errors].days == 30 &&
            settings[Group::DebugAI].maxBytes == 100000000 && settings[Group::Verification].maxBytes == 200000000 &&
            settings[Group::Cache].maxBytes == 2147483648ull && settings[Group::Cache].maxFiles == 4096,
            "Incorrect storage defaults");
        settings[Group::Cache] = {0, 5, 1, false};
        settings[Group::Errors].automatic = false;
        files.push_back(root / "generated/storage-settings.json");
        check(SaveSettings(root, settings), "Saving settings failed");
        const auto saved = LoadSettings(root);
        check(saved.valid && saved[Group::Cache].maxBytes == 5 && saved[Group::Cache].maxFiles == 1 &&
            !saved[Group::Cache].automatic && !saved[Group::Errors].automatic, "Settings did not round trip");

        const auto latestPreview = Scan(root, Group::Logs, saved[Group::Logs]);
        check(latestPreview.candidates.size() == 2 && fs::exists(oldLog), "Preview changed the files");
        {
            std::ifstream active(activeLog);
            check(active.is_open(), "Could not hold an active log");
            const auto removed = Apply(root, Group::Logs, latestPreview);
            check(removed.removed == 1 && removed.skipped == 1 && fs::exists(activeLog) &&
                !fs::exists(oldLog) && fs::exists(youngLog), "Manual cleanup did not preserve the active log");
            {
                const VerificationLease verification(root);
                check(static_cast<bool>(verification), "Could not acquire the verification lease");
                RunAutomatic(root);
                check(fs::exists(oldReport), "Cleanup affected an in-progress verification");
            }
        }
        // The fixture's lease file is removed only after every test handle closes.
        files.push_back(root / "generated/.storage-verification.lock");
        RunAutomatic(root);
        check(!fs::exists(debug) && !fs::exists(oldReport) && fs::exists(recentReport) &&
            !fs::exists(activeLog) && fs::exists(error) && fs::exists(keptReport) && fs::exists(source) &&
            fs::exists(replay), "Automatic age or protection policy failed");
        const auto cache = Scan(root, Group::Cache, saved[Group::Cache]);
        check(cache.count == 2 && cache.candidates.size() == 1 && cache.candidates[0].path == cacheA &&
            Apply(root, Group::Cache, cache).removed == 1 && fs::exists(cacheB), "Custom cache capacity/count did not apply");

        const auto stale = put(Folder(Group::Logs) / "build-Release.log", "earlier", std::chrono::hours(8 * 24));
        const auto stalePreview = Scan(root, Group::Logs, saved[Group::Logs]);
        std::ofstream(stale, std::ios::app) << "changed";
        check(Apply(root, Group::Logs, stalePreview).removed == 0 && fs::exists(stale),
            "A changed file was deleted using an earlier preview");

        const auto logDir = root / Folder(Group::DebugAI);
        yanEngine::DebugLogger logger;
        check(logger.Open(logDir.string()), "Debug logger initialization failed");
        const auto eventLog = logDir / "debug_ai_events.jsonl";
        check(!fs::exists(eventLog), "Idle DebugAI created an output");
        put(Folder(Group::DebugAI) / "debug_ai_events.jsonl", std::string(5000000, 'x'), std::chrono::hours(0));
        logger.LogEvent({}, "StorageTest", "event retained");
        logger.Close();
        bool rotated = false;
        for (const auto& item : fs::directory_iterator(logDir)) {
            if (!item.path().filename().wstring().starts_with(L"debug_ai_events.jsonl.") ||
                item.path().extension() != L".old") continue;
            files.push_back(item.path());
            rotated = item.file_size() == 5000000;
        }
        check(rotated && fs::file_size(eventLog) < 5000000, "DebugAI log rotation failed");
        result = "PASS: defaults, settings persistence, age/capacity/count, disabled automation, active/pinned/unmanaged files, stale preview, verification lease, idle logging and rotation.";
    } catch (const std::exception& error) {
        result = std::string("FAIL: ") + error.what();
        code = 1;
    }
    std::error_code error;
    for (const auto& file : files) fs::remove(file, error);
    for (const auto& file : files) {
        for (auto dir = file.parent_path(); dir != root; dir = dir.parent_path()) {
            fs::remove(dir, error);
        }
    }
    fs::remove(root, error);
    const auto reports = project / Folder(Group::Verification);
    fs::create_directories(reports);
    std::ofstream(reports / "storage-manager.result.txt") << result << '\n';
    return code;
}
