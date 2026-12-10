#include "StoragePanel.h"
#include <cstdint>

#if defined(USE_IMGUI) && (defined(_DEBUG) || defined(DEVELOPMENT_BUILD))
#include "StorageManager.h"
#include "StringUtility.h"
#include <Windows.h>
#include <shellapi.h>
#include <imgui.h>
#include <algorithm>
#include <format>

namespace yanEngine {

namespace storage {
namespace {
struct Panel {
    bool open = false;
    bool changed = false;
    bool showPreview = false;
    Group selected = Group::Logs;
    Settings saved{};
    Settings draft{};
    std::array<Preview, GroupCount> usage;
    std::string status;

    void Refresh() {
        const auto root = ProjectRoot();
        for (size_t i = 0; i < GroupCount; ++i) {
            const auto group = static_cast<Group>(i);
            usage[i] = Scan(root, group, saved[group]);
        }
    }

    void Open() {
        saved = LoadSettings(ProjectRoot());
        draft = saved;
        changed = false;
        showPreview = false;
        status = saved.valid ? "" : "Could not read settings. Automatic cleanup is paused until settings are saved.";
        Refresh();
        open = true;
    }

    void OpenFolder() {
        const auto root = ProjectRoot();
        const auto relative = Folder(selected);
        const auto target = relative.empty() ? root : root / relative;
        auto path = root;
        std::error_code error;
        for (const auto& part : relative) {
            if (!PlainDirectories(root, path)) break;
            path /= part;
            std::filesystem::create_directory(path, error);
            if (error) break;
        }
        if (error || path != target || !PlainDirectories(root, path) ||
            reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
            status = "Could not open the storage folder.";
        }
    }
};
}

void DrawManagerButton() {
    static Panel panel;
    if (ImGui::Button("Storage Manager") && !panel.open) panel.Open();
    if (!panel.open) return;

    ImGui::SetNextWindowSize(ImVec2(660, 545), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Storage Manager", &panel.open)) {
        ImGui::End();
        return;
    }
    if (ImGui::Button("Refresh usage")) {
        panel.Refresh();
        panel.showPreview = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Open folder")) panel.OpenFolder();
    if (ImGui::BeginTable("Managed storage", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Category");
        ImGui::TableSetupColumn("Files");
        ImGui::TableSetupColumn("Size (MB)");
        ImGui::TableSetupColumn("Protected");
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < GroupCount; ++i) {
            const auto group = static_cast<Group>(i);
            const auto& stats = panel.usage[i];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (ImGui::Selectable(Label(group), panel.selected == group, ImGuiSelectableFlags_SpanAllColumns)) {
                panel.selected = group;
                panel.showPreview = false;
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%zu", stats.count);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.2f", static_cast<double>(stats.bytes) / 1000000.0);
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%zu", stats.protectedCount);
        }
        ImGui::EndTable();
    }

    const bool legacy = panel.selected == Group::LegacyLogs;
    ImGui::SeparatorText(Label(panel.selected));
    if (legacy) {
        ImGui::TextWrapped("Manual cleanup of known legacy logs older than one day. Git and .keep checks protect local files.");
    } else {
        auto& limit = panel.draft[panel.selected];
        auto days = limit.days;
        if (ImGui::InputScalar("Retention (days)", ImGuiDataType_U32, &days)) {
            limit.days = std::min(days, 36500u);
            panel.changed = true;
        }
        const bool cache = panel.selected == Group::Cache;
        const uint64_t unit = cache ? 1024ull * 1024 : 1000000;
        auto capacity = (limit.maxBytes + unit - 1) / unit;
        if (ImGui::InputScalar(cache ? "Capacity (MiB)" : "Capacity (MB)", ImGuiDataType_U64, &capacity)) {
            limit.maxBytes = std::min(capacity, (1024ull * 1024 * 1024 * 1024) / unit) * unit;
            panel.changed = true;
        }
        auto count = static_cast<uint64_t>(limit.maxFiles);
        if (ImGui::InputScalar("Maximum files", ImGuiDataType_U64, &count)) {
            limit.maxFiles = static_cast<size_t>(std::min<uint64_t>(count, 10000000));
            panel.changed = true;
        }
        panel.changed |= ImGui::Checkbox("Automatic cleanup", &limit.automatic);
        ImGui::TextDisabled("0 removes the corresponding limit. A .keep marker protects a file or folder.");
        ImGui::BeginDisabled(!panel.changed && panel.saved.valid);
        if (ImGui::Button("Save settings")) {
            if (SaveSettings(ProjectRoot(), panel.draft)) {
                panel.draft.valid = true;
                panel.saved = panel.draft;
                panel.changed = false;
                panel.showPreview = false;
                panel.status = "Settings saved.";
                panel.Refresh();
            } else {
                panel.status = "Could not save storage settings.";
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(!legacy && (panel.changed || !panel.saved.valid));
    auto& preview = panel.usage[static_cast<size_t>(panel.selected)];
    if (ImGui::Button("Preview cleanup")) {
        preview = Scan(ProjectRoot(), panel.selected, panel.saved[panel.selected]);
        panel.showPreview = true;
    }
    ImGui::EndDisabled();
    if (!preview.available) {
        ImGui::TextWrapped("Could not verify Git status. Open the checkout with Git for Windows on PATH.");
    } else if (panel.showPreview) {
        ImGui::Text("Files to remove: %zu", preview.candidates.size());
        if (ImGui::BeginChild("Cleanup preview", ImVec2(0, 135), ImGuiChildFlags_Borders)) {
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(preview.candidates.size()));
            const auto root = ProjectRoot();
            while (clipper.Step()) {
                for (int32_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const auto& file = preview.candidates[i];
                    const auto path = stringUtility::ConvertString(file.path.lexically_relative(root).wstring());
                    ImGui::Text("%s  (%.2f MB)", path.c_str(), static_cast<double>(file.bytes) / 1000000.0);
                }
            }
        }
        ImGui::EndChild();
        ImGui::BeginDisabled(preview.candidates.empty() || (!legacy && panel.changed));
        if (ImGui::Button("Clean up previewed files")) ImGui::OpenPopup("Confirm cleanup");
        ImGui::EndDisabled();
    }
    if (ImGui::BeginPopupModal("Confirm cleanup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Remove %zu previewed files?", preview.candidates.size());
        if (ImGui::Button("Remove files")) {
            const auto result = Apply(ProjectRoot(), panel.selected, preview);
            panel.status = std::format("Removed {} files ({:.2f} MB). Skipped {}.",
                result.removed, static_cast<double>(result.bytes) / 1000000.0, result.skipped);
            panel.showPreview = false;
            panel.Refresh();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!panel.status.empty()) ImGui::TextWrapped("%s", panel.status.c_str());
    ImGui::End();
}
}

} // namespace yanEngine
#endif
