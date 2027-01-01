#ifndef SDL_OSD_EXPLORER_H
#define SDL_OSD_EXPLORER_H

#include <array>
#include <string>
#include <vector>

#include "filesystem.hpp"

namespace fs = emu::filesystem;

enum class OsdExplorerMode {
    File,
    Directory
};

enum class OsdExplorerResultType {
    None,
    Accepted
};

struct OsdExplorerConfig {
    const char        *title           = "Select";
    OsdExplorerMode    mode            = OsdExplorerMode::File;
    const char *const *extension_globs = nullptr;
    const char        *initial_path    = nullptr; /* file to select, or folder to open */
    std::vector<std::string> recent;             /* files offered above every folder */
};

struct OsdExplorerResult {
    OsdExplorerResultType type = OsdExplorerResultType::None;
    std::array<char, 1024>   path = {};
};

/* File list drawn inside the current ImGui window. */
class OsdExplorer {
public:
    void Open(const OsdExplorerConfig &config);
    OsdExplorerResult Draw();

private:
    enum class EntryKind {
        Accept,
        Parent,
        Drive,
        Directory,
        File
    };

    struct Entry {
        EntryKind   kind = EntryKind::File;
        std::string name;
        fs::path    path;
        std::string heading; /* shown above the entry */
    };

    void Enter(const fs::path &path, const std::string &select);
    void GoUp();
    void Type(unsigned int character);

    OsdExplorerConfig  config_         = {};
    fs::path           current_path_;
    std::vector<Entry> entries_;
    int                selection_      = 0;
    bool               show_all_files_ = false;
    bool               scroll_pending_ = false;
    int                first_in_folder_ = 0; /* entries before it are recent files */
    std::string        typed_;               /* prefix typed to jump to an entry */
    double             typed_time_     = 0.0;
};

#endif
