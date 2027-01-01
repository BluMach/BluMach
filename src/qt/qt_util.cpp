/*
 * 86Box    A hypervisor and IBM PC system emulator that specializes in
 *          running old operating systems and software designed for IBM
 *          PC systems and compatibles from 1981 through fairly recent
 *          system designs based on the PCI bus.
 *
 *          This file is part of the 86Box distribution.
 *
 *          Utility functions.
 *
 * Authors: Teemu Korhonen
 *
 *          Copyright 2022 Teemu Korhonen
 */
#include <QDir>
#include <QFileInfo>
#include <QStringBuilder>
#include <QStringList>
#include <QWidget>
#include <QApplication>
#include <QUuid>
#include "qt_util.hpp"

#ifdef Q_OS_WINDOWS
#    include <windows.h>
#    include <dwmapi.h>
#    ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#        define DWMWA_WINDOW_CORNER_PREFERENCE 33
#    endif
#    ifndef DWMWCP_DEFAULT
#        define DWMWCP_DEFAULT 0
#    endif
#    ifndef DWMWCP_DONOTROUND
#        define DWMWCP_DONOTROUND 1
#    endif
#endif

extern "C" {
#include <86box/86box.h>
#include <86box/config.h>
#include <86box/device.h>
#include <86box/ini.h>
#include <86box/random.h>
#include <86box/thread.h>
#include <86box/timer.h>
#include <86box/network.h>
}

namespace util {
QScreen *
screenOfWidget(QWidget *widget)
{
    return widget->screen();
}

#ifdef Q_OS_WINDOWS

bool
isWindowsLightTheme(void)
{
    if (color_scheme != 0) {
        return (color_scheme == 1);
    }

    // based on https://stackoverflow.com/questions/51334674/how-to-detect-windows-10-light-dark-mode-in-win32-application

    // The value is expected to be a REG_DWORD, which is a signed 32-bit little-endian
    auto buffer = std::vector<char>(4);
    auto cbData = static_cast<DWORD>(buffer.size() * sizeof(char));
    auto res    = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",
        RRF_RT_REG_DWORD, // expected value type
        nullptr,
        buffer.data(),
        &cbData);

    if (res != ERROR_SUCCESS) {
        return 1;
    }

    // convert bytes written to our buffer to an int, assuming little-endian
    auto i = int(buffer[3] << 24 | buffer[2] << 16 | buffer[1] << 8 | buffer[0]);

    return i == 1;
}

/* Casa Blu, the colours of the application icon: ceramic blue over concrete by
 * day and over a night blue in the dark scheme. */
static QPalette
blumachPalette(const char *window, const char *base, const char *alternate, const char *text, const char *muted,
               const char *button, const char *highlight, const char *link, const char *light, const char *mid,
               const char *dark, const char *shadow, const char *tip, const char *tipText)
{
    const auto color = [](const char *name) { return QColor(QLatin1String(name)); };

    QPalette palette;
    palette.setColor(QPalette::Window, color(window));
    palette.setColor(QPalette::WindowText, color(text));
    palette.setColor(QPalette::Base, color(base));
    palette.setColor(QPalette::AlternateBase, color(alternate));
    palette.setColor(QPalette::ToolTipBase, color(tip));
    palette.setColor(QPalette::ToolTipText, color(tipText));
    palette.setColor(QPalette::Text, color(text));
    palette.setColor(QPalette::Button, color(button));
    palette.setColor(QPalette::ButtonText, color(text));
    palette.setColor(QPalette::BrightText, color(text));
    palette.setColor(QPalette::Link, color(link));
    palette.setColor(QPalette::LinkVisited, color(muted));
    palette.setColor(QPalette::Highlight, color(highlight));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::Light, color(light));
    palette.setColor(QPalette::Midlight, color(alternate));
    palette.setColor(QPalette::Mid, color(mid));
    palette.setColor(QPalette::Dark, color(dark));
    palette.setColor(QPalette::Shadow, color(shadow));
    palette.setColor(QPalette::PlaceholderText, color(muted));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, color(muted));
    palette.setColor(QPalette::Disabled, QPalette::Text, color(muted));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, color(muted));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, color(muted));
    palette.setColor(QPalette::Disabled, QPalette::Highlight, color(mid));
    return palette;
}

QPalette
darkUiPalette()
{
    return blumachPalette("#0f1c28", "#0f1c28", "#16283a", "#e6e2db", "#7f93a4", "#223a4e", "#315b7e", "#8db4d8",
                          "#4c6a82", "#223a4e", "#16283a", "#070d13", "#315b7e", "#e6e2db");
}

QPalette
lightUiPalette()
{
    return blumachPalette("#e6e2db", "#f5f2ed", "#eeeae3", "#28343d", "#6f7a82", "#dcd7ce", "#315b7e", "#315b7e",
                          "#fbf9f6", "#c3bdb2", "#a9a398", "#28343d", "#28343d", "#e6e2db");
}

QString
blumachDarkStyle(QString sheet)
{
    /* The bundled dark sheet is written in greys; move them to the night blues. */
    static const char *const map[][2] = {
        { "#272727", "#0f1c28" }, { "#2C2C2C", "#11202d" }, { "#333333", "#16283a" }, { "#353535", "#16283a" },
        { "#383838", "#16283a" }, { "#414141", "#1e3242" }, { "#444444", "#1e3242" }, { "#454545", "#1e3242" },
        { "#525252", "#223a4e" }, { "#616161", "#315b7e" }, { "#666666", "#3a566a" }, { "#767676", "#4c6a82" },
        { "#898989", "#7f93a4" }, { "#8B8B8B", "#7f93a4" }, { "#9B9B9B", "#9fb1c1" }, { "#A9A9A9", "#9fb1c1" },
        { "#E3E3E3", "#e6e2db" }
    };
    for (const auto &entry : map)
        sheet.replace(QLatin1String(entry[0]), QLatin1String(entry[1]), Qt::CaseInsensitive);
    return sheet;
}

void
setWin11RoundedCorners(WId hwnd, bool enable)
{
    auto cornerPreference = (enable ? DWMWCP_DEFAULT : DWMWCP_DONOTROUND);
    DwmSetWindowAttribute((HWND) hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, (LPCVOID) &cornerPreference, sizeof(cornerPreference));
}
#endif

QString
DlgFilter(QStringList extensions, bool last)
{
    QStringList temp;

    for (auto ext : extensions) {
#ifdef Q_OS_UNIX
        if (ext == "*") {
            temp.append("*");
            continue;
        }
        temp.append("*." % ext.toUpper());
#endif
        temp.append("*." % ext);
    }

#ifdef Q_OS_UNIX
    temp.removeDuplicates();
#endif
    return " (" % temp.join(' ') % ")" % (!last ? ";;" : "");
}

QString
DlgFilter(std::initializer_list<QString> extensions, bool last)
{
    QStringList temp(extensions);

    return DlgFilter(temp, last);
}

QString
currentUuid()
{
    return generateUuid(QString(cfg_path));
}

QString
generateUuid(const QString &path)
{
    auto dirPath = QFileInfo(path).dir().canonicalPath();
    if (!dirPath.endsWith("/")) {
        dirPath.append("/");
    }
    return QUuid::createUuidV5(QUuid {}, dirPath).toString(QUuid::WithoutBraces);
}

bool
compareUuid()
{
    // A uuid not set in the config file will have a zero length.
    // Any uuid that is lower than the minimum length will be considered invalid
    // and a new one will be generated
    if (const auto currentUuidLength = QString(uuid).length(); currentUuidLength < UUID_MIN_LENGTH) {
        storeCurrentUuid();
        return true;
    }
    // Do not prompt on mismatch if the system does not have any configured NICs. Just update the uuid
    if (!hasConfiguredNICs() && uuid != currentUuid()) {
        storeCurrentUuid();
        return true;
    }
    // The uuid appears to be a valid, at least by length.
    // Compare with a simple string match
    return uuid == currentUuid();
}

void
storeCurrentUuid()
{
    strncpy(uuid, currentUuid().toUtf8().constData(), sizeof(uuid) - 1);
}

void
generateNewMacAdresses()
{
    for (int i = 0; i < NET_CARD_MAX; ++i) {
        auto net_card = net_cards_conf[i];
        if (net_card.device_num != 0) {
            const auto       network_device = network_card_getdevice(net_card.device_num);
            device_context_t device_context;
            device_set_context(&device_context, network_device, i + 1);
            auto generatedMac = QString::asprintf("%02X:%02X:%02X", random_generate(), random_generate(), random_generate()).toLower();
            config_set_string(device_context.name, "mac", generatedMac.toUtf8().constData());
        }
    }
}

bool
hasConfiguredNICs()
{
    for (int i = 0; i < NET_CARD_MAX; ++i) {
        if (const auto net_card = net_cards_conf[i]; net_card.device_num != 0) {
            return true;
        }
    }
    return false;
}

}
