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
    Copy
};

/* Line icon drawn in the theme colours, sharp at any scale. */
QIcon icon(Glyph glyph);

/* The machine window keeps a dark frame around the screen in every palette. */
QString menuBarStyle();
QString toolBarStyle();
QString statusBarStyle();

/* Match the native title bar to the frame where the platform allows it. */
void applyWindowFrame(QWidget *window);

}

#endif
