#include "DebugLogger.h"

#include <Windows.h>
#include <filesystem>
#include <sstream>

namespace YanEngine {

bool DebugLogger::Open(const std::string& directoryPath) {
    Close();
    directoryPath_ = std::filesystem::absolute(directoryPath).string();
    sessionDirectoryPath_ = directoryPath_;
    issues_.clear();
    return true;
}

void DebugLogger::Close() {
    if (frameLog_.is_open()) {
        frameLog_.close();
    }
    if (issueLog_.is_open()) {
        issueLog_.close();
    }
    if (eventLog_.is_open()) {
        eventLog_.close();
    }
    frameLogWriteCount_ = 0;
    frameRecords_ = issueRecords_ = eventRecords_ = 0;
}

bool DebugLogger::SetSessionDirectory(const std::string& sessionDirectoryPath) {
    if (sessionDirectoryPath.empty()) {
        return false;
    }

    const std::string absolutePath = std::filesystem::absolute(sessionDirectoryPath).string();
    if (sessionDirectoryPath_ == absolutePath) {
        return true;
    }

    Close();
    sessionDirectoryPath_ = absolutePath;
    return true;
}

bool DebugLogger::OpenLogFile_(std::ofstream& stream, unsigned int& records, const char* name) {
    if (sessionDirectoryPath_.empty()) return false;
    if (stream.is_open() && ++records < 64) return true;
    records = 0;

    const std::filesystem::path directory(sessionDirectoryPath_);
    const auto path = directory / name;
    std::error_code error;

    constexpr uintmax_t segmentBytes = 5 * 1000000;
    if (stream.is_open()) {
        const std::streamoff position = stream.tellp();
        if (position < 0 || static_cast<uintmax_t>(position) < segmentBytes) return true;
        stream.close();
    } else {
        std::filesystem::create_directories(directory, error);
        if (error) return false;
    }
    const auto size = std::filesystem::file_size(path, error);
    if (!error && size >= segmentBytes && !std::filesystem::exists(path.wstring() + L".keep", error)) {
        auto archived = path;
        archived += L"." + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".old";
        MoveFileW(path.c_str(), archived.c_str());
    }
    stream.open(path, std::ios::app);
    return stream.is_open();
}

void DebugLogger::LogFrame(const DebugGameState& state, const DebugAction* action) {
    if (!OpenLogFile_(frameLog_, frameRecords_, "debug_ai_frames.jsonl")) {
        return;
    }

    frameLog_
        << "{"
        << "\"frame\":" << state.frameNumber << ","
        << "\"scene\":\"" << EscapeJson_(state.sceneName) << "\","
        << "\"playerHp\":" << state.playerHp << ","
        << "\"enemyHp\":" << state.enemyHp << ","
        << "\"enemyCount\":" << state.enemyCount << ","
        << "\"playerPosition\":{"
        << "\"x\":" << state.playerPosition.x << ","
        << "\"y\":" << state.playerPosition.y << ","
        << "\"z\":" << state.playerPosition.z
        << "},"
        << "\"fps\":" << state.fps << ","
        << "\"entityCount\":" << state.entities.size() << ","
        << "\"randomSeed\":" << state.randomSeed << ","
        << "\"action\":\"" << EscapeJson_(action ? ActionToString_(*action) : "") << "\""
        << "}\n";
    ++frameLogWriteCount_;
    if (frameLogWriteCount_ >= 60) {
        frameLog_.flush();
        frameLogWriteCount_ = 0;
    }
}

void DebugLogger::LogEvent(const DebugGameState& state, const std::string& eventName, const std::string& message) {
    if (!OpenLogFile_(eventLog_, eventRecords_, "debug_ai_events.jsonl")) {
        return;
    }

    eventLog_
        << "{"
        << "\"frame\":" << state.frameNumber << ","
        << "\"scene\":\"" << EscapeJson_(state.sceneName) << "\","
        << "\"event\":\"" << EscapeJson_(eventName) << "\","
        << "\"message\":\"" << EscapeJson_(message) << "\","
        << "\"playerHp\":" << state.playerHp << ","
        << "\"enemyHp\":" << state.enemyHp << ","
        << "\"enemyCount\":" << state.enemyCount << ","
        << "\"entityCount\":" << state.entities.size() << ","
        << "\"randomSeed\":" << state.randomSeed
        << "}\n";
    eventLog_.flush();
}

void DebugLogger::LogIssue(const DebugIssue& issue) {
    issues_.push_back(issue);

    if (!OpenLogFile_(issueLog_, issueRecords_, "debug_ai_issues.jsonl")) {
        return;
    }

    issueLog_
        << "{"
        << "\"severity\":\"" << SeverityToString_(issue.severity) << "\","
        << "\"message\":\"" << EscapeJson_(issue.message) << "\","
        << "\"frame\":" << issue.frameNumber << ","
        << "\"scene\":\"" << EscapeJson_(issue.sceneName) << "\","
        << "\"lastAction\":\"" << EscapeJson_(ActionToString_(issue.lastAction)) << "\","
        << "\"replayPath\":\"" << EscapeJson_(issue.replayPath) << "\""
        << "}\n";
    issueLog_.flush();
    WriteReport_();
}

void DebugLogger::WriteReport_() {
    const std::string outputDirectory = sessionDirectoryPath_.empty()
        ? directoryPath_
        : sessionDirectoryPath_;
    if (outputDirectory.empty() || issues_.empty()) {
        return;
    }

    std::ofstream report(outputDirectory + "/debug_ai_report.txt", std::ios::out | std::ios::trunc);
    if (!report.is_open()) {
        return;
    }

    report << "Debug AI Report\n";
    report << "Issue Count: " << issues_.size() << "\n\n";

    constexpr size_t reportLimit = 1000;
    const size_t first = issues_.size() > reportLimit ? issues_.size() - reportLimit : 0;
    if (first) report << "Showing the most recent " << reportLimit << " issues. See the issue log for earlier entries.\n\n";
    for (size_t i = first; i < issues_.size(); ++i) {
        const auto& issue = issues_[i];
        report << "Severity: " << SeverityToString_(issue.severity) << "\n";
        report << "Message: " << issue.message << "\n";
        report << "Frame: " << issue.frameNumber << "\n";
        report << "Scene: " << issue.sceneName << "\n";
        report << "LastAction: " << ActionToString_(issue.lastAction) << "\n\n";
        report << "ReplayPath: " << issue.replayPath << "\n\n";
    }
}

std::string DebugLogger::EscapeJson_(const std::string& text) const {
    std::ostringstream escaped;
    for (char c : text) {
        switch (c) {
        case '\\': escaped << "\\\\"; break;
        case '"': escaped << "\\\""; break;
        case '\n': escaped << "\\n"; break;
        case '\r': escaped << "\\r"; break;
        case '\t': escaped << "\\t"; break;
        default: escaped << c; break;
        }
    }
    return escaped.str();
}

std::string DebugLogger::SeverityToString_(DebugIssueSeverity severity) const {
    switch (severity) {
    case DebugIssueSeverity::Info:
        return "Info";
    case DebugIssueSeverity::Warning:
        return "Warning";
    case DebugIssueSeverity::Error:
        return "Error";
    default:
        return "Unknown";
    }
}

std::string DebugLogger::ActionToString_(const DebugAction& action) const {
    if (action.name.empty()) {
        return "";
    }
    if (action.targetId.empty()) {
        return action.name;
    }
    return action.name + "(" + action.targetId + ")";
}

} // namespace YanEngine
