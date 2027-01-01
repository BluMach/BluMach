/*
 * 86Box    A hypervisor and IBM PC system emulator that specializes in
 *          running old operating systems and software designed for IBM
 *          PC systems and compatibles from 1981 through fairly recent
 *          system designs based on the PCI bus.
 *
 *          This file is part of the 86Box distribution.
 *
 *          Backend-neutral OSD core.
 */
#include "imgui.h"

#include <functional>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <utility>

#include <86box/86box.h>
extern "C"
{
#include <86box/machine.h>
#include <86box/device.h>
#include <86box/version.h>
#include <86box/mem.h>
#include <86box/timer.h>
#include <86box/fdd.h>
#include <86box/cdrom_interface.h>
#include <86box/scsi.h>
#include <86box/scsi_device.h>
#include <86box/cdrom.h>
#include <86box/hdc.h>
#include <86box/rdisk.h>
#include <86box/mo.h>
#include <86box/cartridge.h>
#include <86box/rom.h>
#include <86box/ini.h>
#include <86box/config.h>
}
#include <86box/plat.h>
#include <86box/ui.h>

#include "osd_core.hpp"
#include "osd_explorer.hpp"

/* ------------------------------------------------------------------ */
/*  Constants                                                          */
/* ------------------------------------------------------------------ */
enum {
    OSD_FONT_SIZE     = 16,
    OSD_FILE_CAPACITY = 512,
    OSD_PATH_CAPACITY = 1024,
    OSD_LOG_LINES     = 64,
    OSD_LOG_LINE_LEN  = 256,
    OSD_LIST_PAGE     = 12   /* rows moved per PageUp/PageDown */
};

static constexpr float OSD_MIN_OUTPUT_SCALE = 1.0f;
static constexpr float OSD_MIN_LAYOUT_SCALE = 1.0f;
static constexpr float OSD_MAX_SCALE        = 6.0f;
static constexpr float OSD_REF_WIDTH        = 768.0f;
static constexpr float OSD_REF_HEIGHT       = 576.0f;

/* ------------------------------------------------------------------ */
/*  State                                                              */
/* ------------------------------------------------------------------ */
enum OsdView {
    VIEW_MENU,
    VIEW_LOG,
    VIEW_FILE_FLOPPY,
    VIEW_FILE_CD,
    VIEW_FILE_RDISK,
    VIEW_FILE_CART,
    VIEW_FILE_MO,
    VIEW_CD_FOLDER
};

static OsdView   current_view   = VIEW_MENU;
static int       view_drive     = 0; /* drive the file list is choosing for */
static int       menu_sel       = 0;
static float     panel_progress = 0.0f;

static OsdExplorer       explorer;
static OsdExplorerConfig explorer_config;

static char      osd_title[512] = "";
static osd_host_t osd_host       = {};
static float      osd_layout_scale = 1.0f;
static float      osd_font_raster_scale = 1.0f;
static ImGuiStyle osd_style_base;
static bool       osd_style_ready = false;

/* ------------------------------------------------------------------ */
/*  Log ring buffer                                                    */
/* ------------------------------------------------------------------ */
static char        log_ring[OSD_LOG_LINES][OSD_LOG_LINE_LEN];
static int         log_ring_head  = 0;   /* next write slot */
static int         log_ring_count = 0;   /* entries populated */
static std::mutex  log_mutex;
static bool        log_scroll_pending = false;

static void show_main_menu(void);

unsigned int osd_core_row_color(bool selected, bool dim)
{
    if (selected)
        return IM_COL32(28, 37, 44, 255);
    return ImGui::GetColorU32(dim ? ImGuiCol_TextDisabled : ImGuiCol_Text);
}

static const char *tr_osd(const char *text)
{
    return osd_host.translate ? osd_host.translate(text) : text;
}
static bool focused_button(const char *label, bool focused);

static float clamp_layout_scale(float scale)
{
    if (scale < OSD_MIN_LAYOUT_SCALE)
        return OSD_MIN_LAYOUT_SCALE;
    if (scale > OSD_MAX_SCALE)
        return OSD_MAX_SCALE;
    return std::floor(scale + 0.5f);
}

static float clamp_output_scale(float scale)
{
    if (scale < OSD_MIN_OUTPUT_SCALE)
        return OSD_MIN_OUTPUT_SCALE;
    if (scale > OSD_MAX_SCALE)
        return OSD_MAX_SCALE;
    return std::floor(scale + 0.5f);
}

float osd_core_layout_scale_for_output(int output_w, int output_h)
{
    if (output_w <= 0 || output_h <= 0)
        return 1.0f;

    const float x_scale = (float) output_w / OSD_REF_WIDTH;
    const float y_scale = (float) output_h / OSD_REF_HEIGHT;
    return clamp_output_scale(std::min(x_scale, y_scale));
}

float osd_core_scaled(float value)
{
    return (value > 0.0f) ? (value * osd_layout_scale) : value;
}

static void apply_layout_scale(void)
{
    if (!osd_style_ready || ImGui::GetCurrentContext() == nullptr)
        return;

    ImGuiStyle &s = ImGui::GetStyle();

    s = osd_style_base;
    s.ScaleAllSizes(osd_layout_scale);
    s.FontScaleMain = osd_layout_scale / std::max(1.0f, osd_font_raster_scale);
}

void osd_core_set_layout_scale(float scale)
{
    osd_layout_scale = clamp_layout_scale(scale);
    apply_layout_scale();
}

int
osd_core_default_font_size(void)
{
    return OSD_FONT_SIZE;
}

void
osd_core_rebuild_default_font(int pixel_size)
{
    ImGuiIO &io = ImGui::GetIO();
    ImFontConfig cfg;
    char font_cfg_fn[4096] = { 0 };

    if (pixel_size < OSD_FONT_SIZE)
        pixel_size = OSD_FONT_SIZE;

    io.Fonts->Clear();
    cfg.PixelSnapH  = true;
    cfg.OversampleH = 1;
    cfg.OversampleV = 1;
    cfg.SizePixels  = (float) pixel_size;

    static const ImWchar glyph_ranges[] = { 0x0020, 0xffff, 0 }; // Will not be copied by AddFont* so keep in scope.
    /* Latin, Greek, Cyrillic, punctuation and arrows. */
    static const ImWchar ui_ranges[] = { 0x0020, 0x052f, 0x2010, 0x205e, 0x2190, 0x2193, 0 };
    const char *ui_font = osd_host.ui_font ? osd_host.ui_font() : nullptr;
    if (ui_font && io.Fonts->AddFontFromFileTTF(ui_font, (float) pixel_size, &cfg, ui_ranges)) {
        osd_font_raster_scale = (float) pixel_size / (float) OSD_FONT_SIZE;
        apply_layout_scale();
        return;
    }
    int ret = asset_getfile("assets/fonts/unifont-17.0.05.otf", font_cfg_fn, 4096);
    if (ret)
        io.Fonts->AddFontFromFileTTF(font_cfg_fn, (float)pixel_size, &cfg, glyph_ranges);
    else
        io.Fonts->AddFontDefaultBitmap(&cfg);

    osd_font_raster_scale = (float) pixel_size / (float) OSD_FONT_SIZE;
    apply_layout_scale();
}

static void osd_log_push(const char *line)
{
    std::lock_guard<std::mutex> lock(log_mutex);
    strncpy(log_ring[log_ring_head], line, OSD_LOG_LINE_LEN - 1);
    log_ring[log_ring_head][OSD_LOG_LINE_LEN - 1] = '\0';
    int len = (int)strlen(log_ring[log_ring_head]);
    while (len > 0 && (log_ring[log_ring_head][len - 1] == '\n'
                    || log_ring[log_ring_head][len - 1] == '\r'))
        log_ring[log_ring_head][--len] = '\0';
    log_ring_head = (log_ring_head + 1) % OSD_LOG_LINES;
    if (log_ring_count < OSD_LOG_LINES)
        log_ring_count++;
}

extern "C" void osd_core_log_push_c(const char *line)
{
    osd_log_push(line);
}

/* ------------------------------------------------------------------ */
/*  File extensions per media type                                     */
/* ------------------------------------------------------------------ */
static const char *const floppy_exts[] = {
    ".0??", ".1??", ".??0",
    ".86f", ".cq?", ".ddi", ".dsk",
    ".fdf", ".fdi", ".flp", ".hdm", ".im?", ".json", ".mfm", ".td0", ".vfd", ".xdf",
    nullptr
};

/* .ccd/.nrg/.mdf not supported by backend; .mdx is encrypted MDS. */
static const char *const cd_exts[] = {
    ".iso", ".cue", ".mds", ".mdx", nullptr
};

static const char *const rdisk_exts[] = {
    ".im?", ".rdi", ".sdi", ".zdi", nullptr
};

static const char *const cart_exts[] = {
    ".a", ".b", ".jrc", nullptr
};

static const char *const mo_exts[] = {
    ".im?", ".mdi", nullptr
};

/* ------------------------------------------------------------------ */
/*  File browser helpers                                               */
/* ------------------------------------------------------------------ */
static const char *const *exts_for_view(OsdView v)
{
    switch (v) {
        case VIEW_FILE_FLOPPY: return floppy_exts;
        case VIEW_FILE_CD:     return cd_exts;
        case VIEW_FILE_RDISK:  return rdisk_exts;
        case VIEW_FILE_CART:   return cart_exts;
        case VIEW_FILE_MO:     return mo_exts;
        default:               return nullptr;
    }
}

/* ------------------------------------------------------------------ */
/*  Mount helpers                                                      */
/* ------------------------------------------------------------------ */
static void mount_path(const char *path)
{
    /* Disable log suppression around mount to capture all output. */
    char msg[OSD_PATH_CAPACITY + 32];
    snprintf(msg, sizeof(msg), "Loading: %s", path);
    osd_log_push(msg);
    pclog_toggle_suppr();
    const uint8_t drive = (uint8_t) view_drive;
    switch (current_view) {
        case VIEW_FILE_FLOPPY:
            floppy_mount(drive, (char *) path, 0);
            break;
        case VIEW_FILE_CD:
        case VIEW_CD_FOLDER:
            cdrom_mount(drive, (char *) path);
            break;
        case VIEW_FILE_RDISK:
            rdisk_mount(drive, (char *) path, 0);
            break;
        case VIEW_FILE_CART:
            cartridge_mount(drive, (char *) path, 0);
            break;
        case VIEW_FILE_MO:
            mo_mount(drive, (char *) path, 0);
            break;
        default:
            pclog_toggle_suppr();
            return;
    }
    pclog_toggle_suppr();
}

/* ------------------------------------------------------------------ */
/*  OSD theme                                                          */
/* ------------------------------------------------------------------ */
void osd_core_setup_style(void)
{
    osd_style_base      = ImGuiStyle();
    ImGuiStyle &s       = osd_style_base;
    s.WindowRounding    = 0.0f;
    s.ChildRounding     = 3.0f;
    s.FrameRounding     = 3.0f;
    s.ScrollbarRounding = 3.0f;
    s.GrabRounding      = 3.0f;
    s.WindowBorderSize  = 0.0f;
    s.FrameBorderSize   = 0.0f;
    s.ItemSpacing       = ImVec2(8, 4);
    s.WindowPadding     = ImVec2(14, 12);
    s.FramePadding      = ImVec2(8, 4);
    s.ScrollbarSize     = 8.0f;

    const ImVec4 night    = ImVec4(0.063f, 0.153f, 0.227f, 0.97f);
    const ImVec4 raised   = ImVec4(0.106f, 0.224f, 0.314f, 1.00f);
    const ImVec4 blue     = ImVec4(0.192f, 0.357f, 0.494f, 1.00f);
    const ImVec4 concrete = ImVec4(0.902f, 0.886f, 0.859f, 1.00f);
    const ImVec4 pressed  = ImVec4(0.800f, 0.780f, 0.745f, 1.00f);

    ImVec4 *c = s.Colors;
    c[ImGuiCol_WindowBg]             = night;
    c[ImGuiCol_ChildBg]              = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg]              = night;
    c[ImGuiCol_Border]               = raised;
    c[ImGuiCol_TitleBg]              = raised;
    c[ImGuiCol_TitleBgActive]        = raised;
    /* The selected row is a light bar; see osd_core_row_color(). */
    c[ImGuiCol_Header]               = concrete;
    c[ImGuiCol_HeaderHovered]        = concrete;
    c[ImGuiCol_HeaderActive]         = pressed;
    c[ImGuiCol_Button]               = raised;
    c[ImGuiCol_ButtonHovered]        = blue;
    c[ImGuiCol_ButtonActive]         = blue;
    c[ImGuiCol_FrameBg]              = raised;
    c[ImGuiCol_FrameBgHovered]       = raised;
    c[ImGuiCol_FrameBgActive]        = blue;
    c[ImGuiCol_CheckMark]            = concrete;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab]        = raised;
    c[ImGuiCol_ScrollbarGrabHovered] = blue;
    c[ImGuiCol_ScrollbarGrabActive]  = blue;
    c[ImGuiCol_Text]                 = concrete;
    c[ImGuiCol_TextDisabled]         = ImVec4(0.522f, 0.596f, 0.659f, 1.00f);
    c[ImGuiCol_Separator]            = raised;
    c[ImGuiCol_NavHighlight]         = concrete;

    osd_style_ready = true;
    apply_layout_scale();
}

/* ------------------------------------------------------------------ */
/*  Menu items definition                                              */
/* ------------------------------------------------------------------ */
enum OsdAction {
    ACT_NONE,
    ACT_EJECT,
    ACT_HARDRESET,
    ACT_SEND_F12,
    ACT_SHEET,
    ACT_FULLSCREEN,
    ACT_EXIT,
    ACT_CLOSE_OSD
};

struct MenuItem {
    const char *label;
    OsdAction   action;     /* ACT_NONE → open a view */
    OsdView     view;       /* used when action == ACT_NONE */
    std::function<bool()> is_enabled;
};

static bool
ide_present(void)
{
    const char *name = hdc_get_internal_name(hdc_current[0]);
    return (machine_has_flags(machine, MACHINE_IDE_QUAD) > 0) || other_ide_present
        || !memcmp(name, "ide", 3) || !memcmp(name, "xtide", 5) || !memcmp(name, "mcide", 5);
}

static bool
scsi_present(void)
{
    return (machine_has_flags(machine, MACHINE_SCSI) > 0) || other_scsi_present
        || scsi_card_current[0] || scsi_card_current[1] || scsi_card_current[2] || scsi_card_current[3];
}

static bool
cdrom_available(int drive)
{
    switch (cdrom[drive].bus_type) {
        case 0:                 return false;
        case CDROM_BUS_ATAPI:   return ide_present();
        case CDROM_BUS_SCSI:    return scsi_present();
        case CDROM_BUS_MITSUMI:
        case CDROM_BUS_MKE:     return cdrom_interface_current != 0;
        default:                return true;
    }
}

static bool
rdisk_available(int drive)
{
    switch (rdisk_drives[drive].bus_type) {
        case 0:               return false;
        case RDISK_BUS_ATAPI: return ide_present();
        case RDISK_BUS_SCSI:  return scsi_present();
        default:              return true;
    }
}

static bool
mo_available(int drive)
{
    switch (mo_drives[drive].bus_type) {
        case 0:               return false;
        case RDISK_BUS_ATAPI: return ide_present();
        case RDISK_BUS_SCSI:  return scsi_present();
        default:              return true;
    }
}

struct MenuRow {
    const char *section; /* heading shown above this row, or nullptr */
    std::string label;
    std::string detail;  /* mounted image name, for media rows */
    OsdAction   action;  /* ACT_NONE opens view */
    OsdView     view;
    int         drive;
    bool        loaded;  /* there is an image to eject */
};

static std::string
media_name(const char *path)
{
    const char *name = path;
    for (const char *p = path; *p; p++)
        if ((*p == '/' || *p == '\\') && p[1])
            name = p + 1;
    return name;
}

static std::vector<MenuRow>
build_rows(void)
{
    std::vector<MenuRow> rows;
    const char          *section = tr_osd("DISKS");

    auto media = [&](const std::string &label, const char *path, OsdView view, int drive) {
        const bool loaded = path[0] != 0;
        rows.push_back({ section, label, loaded ? media_name(path) : tr_osd("empty"), ACT_NONE, view, drive, loaded });
        section = nullptr;
    };
    auto item = [&](const char *label, OsdAction action, OsdView view, int drive = 0) {
        rows.push_back({ section, tr_osd(label), "", action, view, drive, false });
        section = nullptr;
    };
    /* "CD" when there is one drive of the kind, "CD 1", "CD 2" when there are more. */
    auto numbered = [](const char *name, int index, int total) {
        return total > 1 ? std::string(name) + ' ' + std::to_string(index) : std::string(name);
    };
    auto count = [](int drives, bool (*available)(int)) {
        int total = 0;
        for (int i = 0; i < drives; i++)
            total += available(i) ? 1 : 0;
        return total;
    };

    for (int i = 0; i < FDD_NUM; i++)
        if (fdd_get_type(i))
            media(std::string(1, (char) ('A' + i)) + ':', floppyfns[i], VIEW_FILE_FLOPPY, i);

    int total = count(CDROM_NUM, cdrom_available);
    for (int i = 0, n = 0; i < CDROM_NUM; i++)
        if (cdrom_available(i)) {
            media(numbered("CD", ++n, total), cdrom[i].image_path, VIEW_FILE_CD, i);
            item("Mount folder as CD", ACT_NONE, VIEW_CD_FOLDER, i);
        }

    total = count(RDISK_NUM, rdisk_available);
    for (int i = 0, n = 0; i < RDISK_NUM; i++)
        if (rdisk_available(i))
            media(numbered(tr_osd("Removable"), ++n, total), rdisk_drives[i].image_path, VIEW_FILE_RDISK, i);

    if (machine_has_cartridge(machine))
        for (int i = 0; i < 2; i++)
            media(numbered(tr_osd("Cartridge"), i + 1, 2), cart_fns[i], VIEW_FILE_CART, i);

    total = count(MO_NUM, mo_available);
    for (int i = 0, n = 0; i < MO_NUM; i++)
        if (mo_available(i))
            media(numbered("MO", ++n, total), mo_drives[i].image_path, VIEW_FILE_MO, i);

    section = tr_osd("MACHINE");
    item("Full screen", ACT_FULLSCREEN, VIEW_MENU);
    item("Send F12", ACT_SEND_F12, VIEW_MENU);
    item("Hard reset", ACT_HARDRESET, VIEW_MENU);
    item("Machine sheet", ACT_SHEET, VIEW_MENU);
    item("Event log", ACT_NONE, VIEW_LOG);
    item("Exit", ACT_EXIT, VIEW_MENU);

    return rows;
}

static void show_main_menu(void)
{
    current_view = VIEW_MENU;
}

static const char *
view_title(OsdView v, int drive)
{
    static char floppy[128];

    switch (v) {
        case VIEW_FILE_FLOPPY:
            snprintf(floppy, sizeof(floppy), tr_osd("Select Floppy Image for %c:"), 'A' + drive);
            return floppy;
        case VIEW_FILE_CD:
            return tr_osd("Select CD-ROM Image");
        case VIEW_FILE_RDISK:
            return tr_osd("Select Removable Disk Image");
        case VIEW_FILE_CART:
            return tr_osd("Select Cartridge");
        case VIEW_FILE_MO:
            return tr_osd("Select MO Image");
        case VIEW_CD_FOLDER:
            return tr_osd("Mount Folder as CD-ROM");
        default:
            return tr_osd("Select File");
    }
}

/* Configuration key holding the last image picked for each kind of media. */
static const char *
memory_key(OsdView v)
{
    switch (v) {
        case VIEW_FILE_CD:    return "last_cd";
        case VIEW_FILE_RDISK: return "last_removable";
        case VIEW_FILE_CART:  return "last_cartridge";
        case VIEW_FILE_MO:    return "last_mo";
        case VIEW_CD_FOLDER:  return "last_cd_folder";
        default:              return "last_floppy";
    }
}

static const char *
mounted_path(OsdView v, int drive)
{
    switch (v) {
        case VIEW_FILE_FLOPPY: return floppyfns[drive];
        case VIEW_FILE_CD:     return cdrom[drive].image_path;
        case VIEW_FILE_RDISK:  return rdisk_drives[drive].image_path;
        case VIEW_FILE_CART:   return cart_fns[drive];
        case VIEW_FILE_MO:     return mo_drives[drive].image_path;
        default:               return "";
    }
}

/* Images the drive has held before, newest first: the history of the Media menu. */
static std::vector<std::string>
recent_images(OsdView v, int drive)
{
    char **history = nullptr;
    int    size    = 0;
    switch (v) {
        case VIEW_FILE_FLOPPY:
            history = fdd_image_history[drive];
            size    = FLOPPY_IMAGE_HISTORY;
            break;
        case VIEW_FILE_CD:
            history = cdrom[drive].image_history;
            size    = CD_IMAGE_HISTORY;
            break;
        case VIEW_FILE_RDISK:
            history = rdisk_drives[drive].image_history;
            size    = RDISK_IMAGE_HISTORY;
            break;
        case VIEW_FILE_CART:
            history = cart_image_history[drive];
            size    = CART_IMAGE_HISTORY;
            break;
        case VIEW_FILE_MO:
            history = mo_drives[drive].image_history;
            size    = MO_IMAGE_HISTORY;
            break;
        default:
            break;
    }

    std::vector<std::string> images;
    for (int i = 0; i < size; i++) {
        const char *path = history[i];
        if (!path || !path[0])
            continue;
        if (!strncmp(path, "wp://", 5))
            path += 5;
        /* Host drives and the like are not files to pick. */
        if (strstr(path, "://"))
            continue;
        std::string full = path_abs((char *) path) ? path : std::string(usr_path) + path;
        if (std::find(images.begin(), images.end(), full) == images.end())
            images.push_back(full);
    }
    return images;
}

static void
open_browser(OsdView view, int drive)
{
    static char section[] = "OSD";
    static char initial[OSD_PATH_CAPACITY];

    const char *path = mounted_path(view, drive);
    if (!path[0])
        path = config_get_string(section, (char *) memory_key(view), (char *) "");
    if (!strncmp(path, "wp://", 5))
        path += 5;
    snprintf(initial, sizeof(initial), "%s", path);

    explorer_config.title           = view_title(view, drive);
    explorer_config.mode            = (view == VIEW_CD_FOLDER) ? OsdExplorerMode::Directory : OsdExplorerMode::File;
    explorer_config.extension_globs = exts_for_view(view);
    explorer_config.initial_path    = initial;
    explorer_config.recent          = recent_images(view, drive);

    explorer.Open(explorer_config);
    current_view = view;
    view_drive   = drive;
}

static void
remember_path(const char *path)
{
    static char section[] = "OSD";
    config_set_string(section, (char *) memory_key(current_view), (char *) path);
    config_save();
}

static void run_action(OsdAction action, OsdView view, int drive, bool *close_osd)
{
    switch (action) {
        case ACT_EJECT:
            switch (view) {
                case VIEW_FILE_FLOPPY: floppy_eject((uint8_t) drive);    break;
                case VIEW_FILE_CD:     cdrom_eject((uint8_t) drive);     break;
                case VIEW_FILE_RDISK:  rdisk_eject((uint8_t) drive);     break;
                case VIEW_FILE_CART:   cartridge_eject((uint8_t) drive); break;
                case VIEW_FILE_MO:     mo_eject((uint8_t) drive);        break;
                default:               break;
            }
            return;
        case ACT_HARDRESET:      pc_reset_hard();    break;
        case ACT_FULLSCREEN:
            if (osd_host.toggle_fullscreen)
                osd_host.toggle_fullscreen();
            break;
        case ACT_SEND_F12:
            if (osd_host.send_f12)
                osd_host.send_f12();
            break;
        case ACT_SHEET:
            if (osd_host.show_sheet)
                osd_host.show_sheet();
            break;
        case ACT_EXIT:
            if (osd_host.request_exit)
                osd_host.request_exit();
            break;
        case ACT_CLOSE_OSD:
            break;
        case ACT_NONE:
            if (view == VIEW_LOG) {
                log_scroll_pending = true;
                current_view       = view;
            } else
                open_browser(view, drive);
            return;
    }
    *close_osd = true;
}

/* ------------------------------------------------------------------ */
/*  Draw: Side panel                                                   */
/* ------------------------------------------------------------------ */
/* Window shared by the main menu and the file list. */
static void begin_panel(void)
{
    const ImGuiIO &io = ImGui::GetIO();
    panel_progress    = std::min(1.0f, panel_progress + io.DeltaTime / 0.15f);
    const float eased = 1.0f - (1.0f - panel_progress) * (1.0f - panel_progress);
    const float width = std::min(osd_core_scaled(300.0f), io.DisplaySize.x);

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize,
                                                  IM_COL32(0, 0, 0, (int) (110.0f * eased)));
    ImGui::SetNextWindowPos(ImVec2(-width * (1.0f - eased), 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y), ImGuiCond_Always);
    ImGui::Begin("##blumach_panel", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
}

static bool draw_menu(void)
{
    const std::vector<MenuRow> rows  = build_rows();
    const int                  count = (int) rows.size();

    const bool up    = ImGui::IsKeyPressed(ImGuiKey_UpArrow,     true);
    const bool down  = ImGui::IsKeyPressed(ImGuiKey_DownArrow,   true);
    const bool home  = ImGui::IsKeyPressed(ImGuiKey_Home,        false);
    const bool end   = ImGui::IsKeyPressed(ImGuiKey_End,         false);
    const bool del   = ImGui::IsKeyPressed(ImGuiKey_Delete,      false);
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter,       false)
                    || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);

    if (up)
        menu_sel--;
    if (down)
        menu_sel++;
    if (home)
        menu_sel = 0;
    if (end)
        menu_sel = count - 1;
    menu_sel = (menu_sel + count) % count;

    bool close_osd = false;
    if (enter)
        run_action(rows[menu_sel].action, rows[menu_sel].view, rows[menu_sel].drive, &close_osd);
    else if (del && rows[menu_sel].loaded)
        run_action(ACT_EJECT, rows[menu_sel].view, rows[menu_sel].drive, &close_osd);

    const ImGuiIO &io = ImGui::GetIO();
    begin_panel();

    /* Machine names start with the CPU family in brackets. */
    const char *name = machines[machine].name;
    if (name[0] == '[' && std::strstr(name, "] "))
        name = std::strstr(name, "] ") + 2;
    ImGui::TextWrapped("%s", name);
    ImGui::TextDisabled("%u KB RAM", (unsigned) mem_size);

    const float row_height = ImGui::GetTextLineHeight() + osd_core_scaled(6.0f);
    const float pad        = osd_core_scaled(8.0f);
    for (int i = 0; i < count; i++) {
        const MenuRow &row = rows[i];
        if (row.section) {
            ImGui::Dummy(ImVec2(0.0f, osd_core_scaled(4.0f)));
            ImGui::TextDisabled("%s", row.section);
        }

        ImGui::PushID(i);
        const ImVec2 pos  = ImGui::GetCursorScreenPos();
        const float  full = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemAllowOverlap();
        const bool clicked = ImGui::Selectable("##row", i == menu_sel, ImGuiSelectableFlags_AllowOverlap,
                                               ImVec2(full, row_height));
        if (ImGui::IsItemHovered() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f))
            menu_sel = i;
        if ((up || down || home || end) && i == menu_sel)
            ImGui::SetScrollHereY();

        const ImVec2 next = ImGui::GetCursorScreenPos();
        ImDrawList  *draw = ImGui::GetWindowDrawList();
        const float  y    = pos.y + (row_height - ImGui::GetTextLineHeight()) * 0.5f;
        draw->AddText(ImVec2(pos.x + pad, y), osd_core_row_color(i == menu_sel, false), row.label.c_str());

        bool ejected = false;
        if (!row.detail.empty()) {
            const float x     = pos.x + std::max(osd_core_scaled(44.0f),
                                                 ImGui::CalcTextSize(row.label.c_str()).x + pad * 2.0f);
            const float right = pos.x + full - (row.loaded ? row_height : pad);
            const ImU32 color = osd_core_row_color(i == menu_sel, !row.loaded);
            draw->PushClipRect(ImVec2(x, pos.y), ImVec2(right, pos.y + row_height), true);
            draw->AddText(ImVec2(x, y), color, row.detail.c_str());
            draw->PopClipRect();

            if (row.loaded) {
                ImGui::SetCursorScreenPos(ImVec2(pos.x + full - row_height, pos.y));
                ejected = ImGui::Button("\xc3\x97", ImVec2(row_height, row_height));
                ImGui::SetCursorScreenPos(next);
                ImGui::Dummy(ImVec2(0.0f, 0.0f));
            }
        }
        ImGui::PopID();

        if (ejected)
            run_action(ACT_EJECT, row.view, row.drive, &close_osd);
        else if (clicked) {
            menu_sel = i;
            run_action(row.action, row.view, row.drive, &close_osd);
        }
    }

    ImGui::Dummy(ImVec2(0.0f, osd_core_scaled(6.0f)));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", tr_osd("Enter: choose   Del: eject   Esc: close"));
    ImGui::PopStyleColor();

    ImGui::End();
    return !close_osd;
}

/* ------------------------------------------------------------------ */
/*  Draw: Log viewer                                                   */
/* ------------------------------------------------------------------ */

/* Button with keyboard-focus highlight; Enter handled by caller. */
static bool focused_button(const char *label, bool focused)
{
    if (focused)
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    bool clicked = ImGui::Button(label);
    if (focused)
        ImGui::PopStyleColor();
    return clicked;
}

static bool draw_log(void)
{
    /* Slots: 0=log area, 1=Back. Tab cycles; ESC → osd_handle. */
    static int  log_focused_slot = 1;
    static bool log_focus_area   = false;

    const bool tab     = ImGui::IsKeyPressed(ImGuiKey_Tab,         false);
    const bool up      = ImGui::IsKeyPressed(ImGuiKey_UpArrow,     true);
    const bool enter   = ImGui::IsKeyPressed(ImGuiKey_Enter,       false)
                      || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);

    if (log_scroll_pending) {
        log_focused_slot = 1;
        log_focus_area   = false;
    }

    if (tab) {
        log_focused_slot = (log_focused_slot == 0) ? 1 : 0;
        if (log_focused_slot == 0) log_focus_area = true;
    }
    bool swallowed_up = false;
    if (log_focused_slot > 0 && up) {
        log_focused_slot = 0;
        log_focus_area   = true;
        swallowed_up     = true;
    }
    if (enter && log_focused_slot == 1)
        show_main_menu();

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(osd_core_scaled(560.0f), osd_core_scaled(340.0f)), ImGuiCond_Always);
    ImGui::Begin("Log", nullptr,
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove     | ImGuiWindowFlags_NoNav);

    if (log_focus_area) { ImGui::SetNextWindowFocus(); log_focus_area = false; }
    ImGui::BeginChild("##loglines", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()),
                      true, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav);

    {
        std::lock_guard<std::mutex> lock(log_mutex);
        const int total  = log_ring_count;
        const int oldest = (log_ring_count < OSD_LOG_LINES) ? 0 : log_ring_head;
        for (int i = 0; i < total; i++) {
            int idx = (oldest + i) % OSD_LOG_LINES;
            if (log_ring[idx][0])
                ImGui::TextUnformatted(log_ring[idx]);
        }
    }

    if (log_focused_slot == 0 && !swallowed_up) {
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp,   true))
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetWindowHeight() * 0.8f);
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true))
            ImGui::SetScrollY(ImGui::GetScrollY() + ImGui::GetWindowHeight() * 0.8f);
        if (ImGui::IsKeyPressed(ImGuiKey_Home,     true))
            ImGui::SetScrollY(0.0f);
        if (ImGui::IsKeyPressed(ImGuiKey_End,      true))
            ImGui::SetScrollHereY(1.0f);
    }

    if (log_scroll_pending) { ImGui::SetScrollHereY(1.0f); log_scroll_pending = false; }

    ImGui::EndChild();

    if (focused_button("Back", log_focused_slot == 1))
        show_main_menu();
    if (ImGui::IsItemClicked()) log_focused_slot = 1;

    ImGui::End();
    return true;
}

/* ------------------------------------------------------------------ */
/*  Draw: File selector                                               */
/* ------------------------------------------------------------------ */
static bool draw_browser(void)
{
    begin_panel();
    const OsdExplorerResult result = explorer.Draw();
    ImGui::End();

    if (result.type == OsdExplorerResultType::Accepted) {
        mount_path(result.path.data());
        remember_path(result.path.data());
        show_main_menu();
    }

    return true;
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */
const char *osd_core_tr(const char *text)
{
    return tr_osd(text);
}

void osd_core_set_host(const osd_host_t *host)
{
    if (host)
        osd_host = *host;
    else
        osd_host = osd_host_t{};
}

void osd_core_set_title(const char *title)
{
    if (!title) { osd_title[0] = '\0'; return; }
    strncpy(osd_title, title, sizeof(osd_title) - 1);
    osd_title[sizeof(osd_title) - 1] = '\0';
}

void osd_core_reset_to_menu(void)
{
    panel_progress = 0.0f;
    menu_sel       = 0;
    show_main_menu();
}

bool osd_core_escape(void)
{
    if (current_view == VIEW_MENU)
        return true; /* close OSD entirely */
    show_main_menu();
    return false;
}

bool osd_core_build_ui(void)
{
    switch (current_view) {
        case VIEW_MENU:      return draw_menu();
        case VIEW_LOG:       return draw_log();
        default:             return draw_browser();
    }
}

int osd_percentage = 0;

void osd_core_draw_indicators(void)
{
#if 0
    ImGuiWindowFlags window_flags = 0;
    window_flags |= ImGuiWindowFlags_NoBackground;
    window_flags |= ImGuiWindowFlags_NoTitleBar;
    bool open_ptr = true;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    if (ImGui::Begin("DrawWin", &open_ptr, window_flags)) {
        ImGui::TextColored(ImVec4(0, 1, 0, 1.0), "%d%%", osd_percentage);
        ImGui::End();
    }
#endif
}

void osd_core_install_log_hook(void)
{
    pclog_hook = osd_core_log_push_c;
}

void osd_core_remove_log_hook(void)
{
    if (pclog_hook == osd_core_log_push_c)
        pclog_hook = nullptr;
}
