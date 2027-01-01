/*
 * BluMach machine window theme.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QT_BLUMACH_THEME_HPP
#define QT_BLUMACH_THEME_HPP

#include <QIcon>
#include <QString>

class QWidget;

namespace BluMachTheme {

enum class Glyph {
    Pause,
    Run,
    FastForward,
    Reset,
    Power,
    Settings,
    Screenshot,
    Copy,
    Sheet,
    Floppy35,
    Floppy525,
    Disc,
    Dvd,
    HardDisk,
    Removable,
    Optical,
    Cassette,
    Tape,
    Cartridge,
    Network,
    Sound,
    Chip
};

/* Line icon drawn in the theme colours, sharp at any scale. The disabled
 * mode is the faint variant used for empty drives. */
QIcon icon(Glyph glyph);

/* Key cap with a legend, lit or unlit, for the keyboard lock indicators. */
QIcon lockIcon(const QString &legend, bool lit);

/* The machine window keeps a dark frame around the screen in every palette. */
QString menuBarStyle();
QString toolBarStyle();
QString statusBarStyle();

/* Drop-down and context menus of the machine window. */
QString menuStyle();

/* Widget and rich text styles of the machine sheet. */
QString sheetStyle();
QString sheetDocumentStyle();

/* Small tool windows that float beside the machine window. */
QString toolWindowStyle();

/* Match the native title bar to the frame where the platform allows it. */
void applyWindowFrame(QWidget *window);

}

#endif
