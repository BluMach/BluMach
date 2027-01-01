#include "osd_explorer.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

#include "imgui.h"

#include "osd_core.hpp"

#ifdef USE_STD_FILESYSTEM
#include <filesystem>
namespace fs = std::filesystem;
#else
#include "filesystem.hpp"
namespace fs = emu::filesystem;
#endif

namespace {

bool glob_match_ci(const char *pattern, const char *text)
{
    while (*pattern && *text) {
        if (*pattern == '*') {
            while (*pattern == '*')
                pattern++;
            if (!*pattern)
                return true;
            while (*text) {
                if (glob_match_ci(pattern, text++))
                    return true;
            }
            return false;
        }
        if (*pattern != '?' && std::tolower(static_cast<unsigned char>(*pattern)) != std::tolower(static_cast<unsigned char>(*text)))
            return false;
        pattern++;
        text++;
    }
    while (*pattern == '*')
        pattern++;
    return !*pattern && !*text;
}

bool matches_filter(const char *name, const char *const *patterns)
{
    if (patterns == nullptr)
        return true;

    const char *dot = strrchr(name, '.');
    if (dot == nullptr)
        return false;

    for (int index = 0; patterns[index] != nullptr; index++) {
        if (glob_match_ci(patterns[index], dot))
            return true;
    }
    return false;
}

std::string folder_label(const fs::path &path)
{
    return path.empty() ? std::string(osd_core_tr("Computer")) : path.generic_string();
}

/* Seconds without typing after which the jump prefix starts again. */
const double kTypeTimeout = 1.0;

void append_utf8(std::string &text, unsigned int c)
{
    if (c < 0x80) {
        text += (char) c;
    } else if (c < 0x800) {
        text += (char) (0xc0 | (c >> 6));
        text += (char) (0x80 | (c & 0x3f));
    } else {
        text += (char) (0xe0 | (c >> 12));
        text += (char) (0x80 | ((c >> 6) & 0x3f));
        text += (char) (0x80 | (c & 0x3f));
    }
}

void remove_last_utf8(std::string &text)
{
    while (!text.empty() && ((unsigned char) text.back() & 0xc0) == 0x80)
        text.pop_back();
    if (!text.empty())
        text.pop_back();
}

} // namespace

void
OsdExplorer::Open(const OsdExplorerConfig &config)
{
    config_         = config;
    show_all_files_ = false;

    fs::path        start;
    std::string     select;
    std::error_code error;
    if (config.initial_path != nullptr && config.initial_path[0] != '\0') {
        start = fs::path(config.initial_path).lexically_normal();
        const fs::file_status status = fs::status(start, error);
        if (error || !fs::is_directory(status)) {
            select = start.filename().string();
            start  = start.parent_path();
        }
    }
    if (start.empty() || !fs::is_directory(fs::status(start, error))) {
        start = fs::current_path(error).lexically_normal();
        select.clear();
    }

    Enter(start, select);
}

void
OsdExplorer::Enter(const fs::path &path, const std::string &select)
{
    current_path_ = path;
    entries_.clear();
    typed_.clear();

    if (config_.mode == OsdExplorerMode::File) {
        for (const std::string &recent : config_.recent) {
            std::error_code error;
            const fs::path  file(recent);
            const fs::file_status status = fs::status(file, error);
            if (error || !fs::exists(status) || fs::is_directory(status))
                continue;
            Entry entry { EntryKind::File, file.filename().string(), file, {} };
            if (entries_.empty())
                entry.heading = osd_core_tr("RECENT");
            entries_.push_back(entry);
        }
    }
    first_in_folder_ = static_cast<int>(entries_.size());

    std::vector<Entry> directories;
    std::vector<Entry> files;

#ifdef _WIN32
    if (current_path_.empty()) {
        for (char drive = 'A'; drive <= 'Z'; drive++) {
            const fs::path  root(std::string(1, drive) + ":\\");
            std::error_code error;
            const fs::file_status status = fs::status(root, error);
            if (!error && fs::exists(status) && fs::is_directory(status))
                entries_.push_back({ EntryKind::Drive, std::string(1, drive) + ":", root });
        }
    } else
#endif
    {
        if (config_.mode == OsdExplorerMode::Directory)
            entries_.push_back({ EntryKind::Accept, osd_core_tr("Mount this folder"), current_path_ });

#ifdef _WIN32
        /* Going up from a drive root lists the drives. */
        const bool is_root = current_path_ == current_path_.parent_path();
        entries_.push_back({ EntryKind::Parent, "..", is_root ? fs::path() : current_path_.parent_path() });
#else
        if (current_path_ != current_path_.parent_path())
            entries_.push_back({ EntryKind::Parent, "..", current_path_.parent_path() });
#endif

        std::error_code        error;
        fs::directory_iterator iterator(current_path_, fs::directory_options::skip_permission_denied, error);
        for (const fs::directory_entry &item : iterator) {
            const fs::file_status status = item.status(error);
            if (error)
                continue;

            Entry entry;
            entry.path = item.path();
            entry.name = entry.path.filename().string();
            if (fs::is_directory(status)) {
                entry.kind = EntryKind::Directory;
                entry.name += '/';
                directories.push_back(entry);
            } else if (config_.mode == OsdExplorerMode::File
                       && (show_all_files_ || matches_filter(entry.name.c_str(), config_.extension_globs))) {
                entry.kind = EntryKind::File;
                files.push_back(entry);
            }
        }
    }

    auto by_name = [](const Entry &lhs, const Entry &rhs) {
        return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
    };
    std::sort(directories.begin(), directories.end(), by_name);
    std::sort(files.begin(), files.end(), by_name);
    entries_.insert(entries_.end(), directories.begin(), directories.end());
    entries_.insert(entries_.end(), files.begin(), files.end());

    if (first_in_folder_ > 0 && first_in_folder_ < static_cast<int>(entries_.size()))
        entries_[first_in_folder_].heading = osd_core_tr("FOLDER");

    selection_ = std::min(first_in_folder_, std::max(0, static_cast<int>(entries_.size()) - 1));
    for (int index = first_in_folder_; index < static_cast<int>(entries_.size()); index++) {
        const std::string &name = entries_[index].name;
        if (!select.empty() && (name == select || name == select + '/')) {
            selection_ = index;
            break;
        }
    }
    scroll_pending_ = true;
}

void
OsdExplorer::GoUp()
{
    if (current_path_.empty())
        return;
#ifndef _WIN32
    if (current_path_ == current_path_.parent_path())
        return;
#endif
    const bool        is_root = current_path_ == current_path_.parent_path();
    const std::string child   = is_root ? current_path_.generic_string().substr(0, 2) : current_path_.filename().string();
    Enter(is_root ? fs::path() : current_path_.parent_path(), child);
}

void
OsdExplorer::Type(unsigned int character)
{
    const double now = ImGui::GetTime();
    if (now - typed_time_ > kTypeTimeout)
        typed_.clear();
    typed_time_ = now;

    const std::string before = typed_;
    append_utf8(typed_, character);
    for (int index = first_in_folder_; index < static_cast<int>(entries_.size()); index++) {
        const Entry &entry = entries_[index];
        if (entry.kind != EntryKind::Accept && entry.kind != EntryKind::Parent
            && !strncasecmp(entry.name.c_str(), typed_.c_str(), typed_.size())) {
            selection_ = index;
            return;
        }
    }
    /* Nothing starts like that: keep what did match. */
    typed_ = before;
}

OsdExplorerResult
OsdExplorer::Draw()
{
    OsdExplorerResult result;

    const int  count = static_cast<int>(entries_.size());
    const int  old   = selection_;
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false)
                    || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);

    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))
        selection_ = (selection_ > 0) ? selection_ - 1 : count - 1;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))
        selection_ = (selection_ + 1 < count) ? selection_ + 1 : 0;
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true))
        selection_ -= 8;
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true))
        selection_ += 8;
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
        selection_ = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_End, false))
        selection_ = count - 1;
    const ImGuiIO &input = ImGui::GetIO();
    for (int index = 0; index < input.InputQueueCharacters.Size; index++)
        if (input.InputQueueCharacters[index] >= 0x20 && input.InputQueueCharacters[index] != 0x7f)
            Type(input.InputQueueCharacters[index]);
    const bool typing = !typed_.empty() && ImGui::GetTime() - typed_time_ <= kTypeTimeout;

    selection_ = std::max(0, std::min(selection_, count - 1));
    if (selection_ != old)
        scroll_pending_ = true;

    ImGui::TextWrapped("%s", config_.title);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", folder_label(current_path_).c_str());
    ImGui::PopStyleColor();
    if (typing)
        ImGui::Text("\xc2\xbb %s", typed_.c_str());

    const char *hint   = osd_core_tr("Enter: choose   Left: up   A-Z: jump   Tab: all files   Esc: back");
    const float footer = ImGui::CalcTextSize(hint, nullptr, false, ImGui::GetContentRegionAvail().x).y
                       + ImGui::GetStyle().ItemSpacing.y * 2.0f;

    int activated = (enter && count > 0) ? selection_ : -1;

    ImGui::BeginChild("##entries", ImVec2(0.0f, -footer), ImGuiChildFlags_None, ImGuiWindowFlags_NoNav);
    const ImGuiIO &io = ImGui::GetIO();
    for (int index = 0; index < count; index++) {
        if (!entries_[index].heading.empty()) {
            if (index > 0)
                ImGui::Dummy(ImVec2(0.0f, osd_core_scaled(4.0f)));
            ImGui::TextDisabled("%s", entries_[index].heading.c_str());
        }
        ImGui::PushID(index);
        if (ImGui::Selectable("##entry", index == selection_))
            activated = index;
        if (ImGui::IsItemHovered() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f))
            selection_ = index;
        if (scroll_pending_ && index == selection_)
            ImGui::SetScrollHereY();
        ImGui::SameLine(osd_core_scaled(8.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, osd_core_row_color(index == selection_, false));
        ImGui::TextUnformatted(entries_[index].name.c_str());
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    if (count == 0)
        ImGui::TextDisabled("%s", osd_core_tr("No entries found."));
    scroll_pending_ = false;
    ImGui::EndChild();

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", hint);
    ImGui::PopStyleColor();

    if (typing && ImGui::IsKeyPressed(ImGuiKey_Backspace, true)) {
        remove_last_utf8(typed_);
        typed_time_ = ImGui::GetTime();
    } else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
        GoUp();
    } else if (ImGui::IsKeyPressed(ImGuiKey_Tab, false) && config_.mode == OsdExplorerMode::File) {
        show_all_files_ = !show_all_files_;
        Enter(current_path_, count > 0 ? entries_[selection_].name : std::string());
    } else if (activated >= 0) {
        const Entry entry = entries_[activated];
        if (entry.kind == EntryKind::File || entry.kind == EntryKind::Accept) {
            snprintf(result.path.data(), result.path.size(), "%s", entry.path.generic_string().c_str());
            result.type = OsdExplorerResultType::Accepted;
        } else if (entry.kind == EntryKind::Parent) {
            GoUp();
        } else {
            Enter(entry.path, std::string());
        }
    }

    return result;
}
