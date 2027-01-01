/*
 * BluMach machine window theme.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qt_blumach_theme.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QWidget>

#ifdef Q_OS_WINDOWS
#    include <windows.h>
#    include <dwmapi.h>
#endif

namespace {

/* Casa Blu palette, shared with the application icon. */
const char *const kNight    = "#0c1620";
const char *const kRaised   = "#16283a";
const char *const kLine     = "#1e3242";
const char *const kEdge     = "#3a566a";
const char *const kConcrete = "#e6e2db";
const char *const kMuted    = "#9fb1c1";
const char *const kFaint    = "#5f7283";

/* Glyphs are designed on a 20 x 20 grid. */
QPixmap
draw(BluMachTheme::Glyph glyph, int size, const QColor &color)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 20.0, size / 20.0);
    painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    const QRectF ring(4, 4, 12, 12);
    switch (glyph) {
        case BluMachTheme::Glyph::Pause:
            painter.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(7, 4.5), QPointF(7, 15.5));
            painter.drawLine(QPointF(13, 4.5), QPointF(13, 15.5));
            break;
        case BluMachTheme::Glyph::Run:
            painter.setBrush(color);
            painter.drawPolygon(QPolygonF({ QPointF(6.5, 4.5), QPointF(15.5, 10), QPointF(6.5, 15.5) }));
            break;
        case BluMachTheme::Glyph::FastForward:
            painter.drawPolygon(QPolygonF({ QPointF(3.5, 5), QPointF(9.5, 10), QPointF(3.5, 15) }));
            painter.drawPolygon(QPolygonF({ QPointF(10.5, 5), QPointF(16.5, 10), QPointF(10.5, 15) }));
            break;
        case BluMachTheme::Glyph::Reset:
            painter.drawArc(ring, 180 * 16, 312 * 16);
            painter.drawPolyline(QPolygonF({ QPointF(4, 4), QPointF(4, 7.5), QPointF(7.5, 7.5) }));
            break;
        case BluMachTheme::Glyph::Power:
            painter.drawArc(ring, 132 * 16, 276 * 16);
            painter.drawLine(QPointF(10, 3), QPointF(10, 10));
            break;
        case BluMachTheme::Glyph::Settings:
            {
                const QPointF knobs[] = { QPointF(7, 5), QPointF(13, 10), QPointF(7, 15) };
                for (const QPointF &knob : knobs) {
                    painter.drawLine(QPointF(3, knob.y()), QPointF(knob.x() - 2, knob.y()));
                    painter.drawLine(QPointF(knob.x() + 2, knob.y()), QPointF(17, knob.y()));
                    painter.drawEllipse(knob, 2, 2);
                }
                break;
            }
        case BluMachTheme::Glyph::Screenshot:
            painter.drawPolygon(QPolygonF({ QPointF(3, 7), QPointF(6, 7), QPointF(7.5, 5), QPointF(12.5, 5),
                                            QPointF(14, 7), QPointF(17, 7), QPointF(17, 16), QPointF(3, 16) }));
            painter.drawEllipse(QPointF(10, 11.3), 2.6, 2.6);
            break;
        case BluMachTheme::Glyph::Copy:
            painter.drawRoundedRect(QRectF(7, 7, 10, 10), 1.5, 1.5);
            painter.drawPolyline(QPolygonF({ QPointF(4.5, 13), QPointF(3, 13), QPointF(3, 3), QPointF(13, 3),
                                             QPointF(13, 4.5) }));
            break;
    }

    return pixmap;
}

}

QIcon
BluMachTheme::icon(Glyph glyph)
{
    QIcon icon;
    for (const int size : { 16, 20, 24, 30, 32, 40, 48, 64 }) {
        icon.addPixmap(draw(glyph, size, QColor(kConcrete)), QIcon::Normal);
        icon.addPixmap(draw(glyph, size, QColor(kFaint)), QIcon::Disabled);
    }
    return icon;
}

QString
BluMachTheme::menuBarStyle()
{
    return QStringLiteral(
               "QMenuBar { background: %1; color: %4; border-bottom: 1px solid %3; }"
               "QMenuBar::item { background: transparent; padding: 6px 10px; }"
               "QMenuBar::item:selected, QMenuBar::item:pressed { background: %2; }"
               "QMenuBar::item:disabled { color: %5; }")
        .arg(kNight, kRaised, kLine, kConcrete, kFaint);
}

QString
BluMachTheme::toolBarStyle()
{
    return QStringLiteral(
               "QToolBar { background: %1; border: 0; border-bottom: 1px solid %3; padding: 3px 6px; spacing: 2px; }"
               "QToolBar::separator { width: 1px; background: %3; margin: 5px 6px; }"
               "QToolBar QToolButton { color: %5; background: transparent; border: 0; border-radius: 4px; padding: 5px; }"
               "QToolBar QToolButton:hover { background: %2; }"
               "QToolBar QToolButton:pressed, QToolBar QToolButton:checked { background: %4; }"
               "QToolBar QToolButton:disabled { color: %7; }"
               "QToolBar QToolButton[keycap=\"true\"] { border: 1px solid %4; border-bottom-width: 2px;"
               " padding: 2px 7px; margin: 0 2px; font-size: 11px; }"
               "QToolBar QLabel { color: %6; background: transparent; }")
        .arg(kNight, kRaised, kLine, kEdge, kConcrete, kMuted, kFaint);
}

QString
BluMachTheme::statusBarStyle()
{
    return QStringLiteral(
               "QStatusBar { background: %1; color: %3; border-top: 1px solid %2; }"
               "QStatusBar::item { border: none; }"
               "QStatusBar QLabel { color: %4; background: transparent; margin-right: 2px; margin-bottom: 1px; }"
               "QStatusBar QLabel[mediaName=\"true\"] { color: %3; margin-right: 12px; }"
               "QStatusBar QLabel[mediaName=\"true\"][empty=\"true\"] { color: %5; }"
               "QStatusBar QSizeGrip { background: transparent; }")
        .arg(kNight, kLine, kConcrete, kMuted, kFaint);
}

void
BluMachTheme::applyWindowFrame(QWidget *window)
{
#ifdef Q_OS_WINDOWS
    /* Windows 11 attributes; earlier versions ignore them. */
    enum { BorderColor = 34, CaptionColor = 35, TextColor = 36 };
    const auto set = [window](int attribute, const QColor &color) {
        const COLORREF value = RGB(color.red(), color.green(), color.blue());
        DwmSetWindowAttribute((HWND) window->winId(), attribute, &value, sizeof(value));
    };
    set(CaptionColor, QColor(kNight));
    set(TextColor, QColor(kConcrete));
    set(BorderColor, QColor(kLine));
#else
    (void) window;
#endif
}
