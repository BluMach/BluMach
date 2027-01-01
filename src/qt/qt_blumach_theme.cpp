/*
 * BluMach machine window theme.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qt_blumach_theme.hpp"

#include <QDir>
#include <QFileInfo>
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
const char *const kPanel    = "#10273a";
const char *const kRaised   = "#16283a";
const char *const kLine     = "#1e3242";
const char *const kEdge     = "#3a566a";
const char *const kConcrete = "#e6e2db";
const char *const kMuted    = "#9fb1c1";
const char *const kFaint    = "#5f7283";
const char *const kInk      = "#1c252c";

using BluMachTheme::Glyph;

const int kSizes[] = { 16, 20, 24, 30, 32, 40, 48, 64 };

/* Glyphs are designed on a 20 x 20 grid. */
QPixmap
draw(Glyph glyph, int size, const QColor &color)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 20.0, size / 20.0);
    painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    const QRectF ring(4, 4, 12, 12);
    const QRectF body(3, 3, 14, 14);
    const auto   line = [&painter](qreal x1, qreal y1, qreal x2, qreal y2) {
        painter.drawLine(QPointF(x1, y1), QPointF(x2, y2));
    };

    switch (glyph) {
        case Glyph::Pause:
            painter.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap));
            line(7, 4.5, 7, 15.5);
            line(13, 4.5, 13, 15.5);
            break;
        case Glyph::Run:
            painter.setBrush(color);
            painter.drawPolygon(QPolygonF({ QPointF(6.5, 4.5), QPointF(15.5, 10), QPointF(6.5, 15.5) }));
            break;
        case Glyph::FastForward:
            painter.drawPolygon(QPolygonF({ QPointF(3.5, 5), QPointF(9.5, 10), QPointF(3.5, 15) }));
            painter.drawPolygon(QPolygonF({ QPointF(10.5, 5), QPointF(16.5, 10), QPointF(10.5, 15) }));
            break;
        case Glyph::Reset:
            painter.drawArc(ring, 180 * 16, 312 * 16);
            painter.drawPolyline(QPolygonF({ QPointF(4, 4), QPointF(4, 7.5), QPointF(7.5, 7.5) }));
            break;
        case Glyph::Power:
            painter.drawArc(ring, 132 * 16, 276 * 16);
            line(10, 3, 10, 10);
            break;
        case Glyph::Settings:
            {
                const QPointF knobs[] = { QPointF(7, 5), QPointF(13, 10), QPointF(7, 15) };
                for (const QPointF &knob : knobs) {
                    line(3, knob.y(), knob.x() - 2, knob.y());
                    line(knob.x() + 2, knob.y(), 17, knob.y());
                    painter.drawEllipse(knob, 2, 2);
                }
                break;
            }
        case Glyph::Screenshot:
            painter.drawPolygon(QPolygonF({ QPointF(3, 7), QPointF(6, 7), QPointF(7.5, 5), QPointF(12.5, 5),
                                            QPointF(14, 7), QPointF(17, 7), QPointF(17, 16), QPointF(3, 16) }));
            painter.drawEllipse(QPointF(10, 11.3), 2.6, 2.6);
            break;
        case Glyph::Copy:
            painter.drawRoundedRect(QRectF(7, 7, 10, 10), 1.5, 1.5);
            painter.drawPolyline(QPolygonF({ QPointF(4.5, 13), QPointF(3, 13), QPointF(3, 3), QPointF(13, 3),
                                             QPointF(13, 4.5) }));
            break;
        case Glyph::Sheet:
            painter.drawRoundedRect(QRectF(4, 2.5, 12, 15), 1.5, 1.5);
            line(7, 6.5, 13, 6.5);
            line(7, 10, 13, 10);
            line(7, 13.5, 10.5, 13.5);
            break;
        case Glyph::Floppy35:
            painter.drawPolygon(QPolygonF({ QPointF(3, 3), QPointF(14.5, 3), QPointF(17, 5.5), QPointF(17, 17),
                                            QPointF(3, 17) }));
            painter.drawRect(QRectF(6.5, 3, 6, 4.5));
            painter.drawRect(QRectF(6, 11.5, 8, 5.5));
            break;
        case Glyph::Floppy525:
            painter.drawRect(body);
            painter.drawEllipse(QPointF(10, 9), 2.4, 2.4);
            line(10, 13.5, 10, 16.5);
            break;
        case Glyph::Dvd:
            painter.drawEllipse(QPointF(10, 10), 4.5, 4.5);
            [[fallthrough]];
        case Glyph::Disc:
            painter.drawEllipse(QPointF(10, 10), 7, 7);
            painter.drawEllipse(QPointF(10, 10), 1.6, 1.6);
            break;
        case Glyph::HardDisk:
            painter.drawRoundedRect(QRectF(2.5, 4.5, 15, 11), 1.5, 1.5);
            line(2.5, 11.5, 17.5, 11.5);
            line(5.5, 13.6, 9.5, 13.6);
            painter.drawPoint(QPointF(14, 13.6));
            break;
        case Glyph::Removable:
            painter.drawRoundedRect(body, 1.5, 1.5);
            line(6, 7, 14, 7);
            painter.drawRect(QRectF(8, 11.5, 4, 5.5));
            break;
        case Glyph::Optical:
            painter.drawRoundedRect(body, 1.5, 1.5);
            painter.drawEllipse(QPointF(10, 10.5), 3.6, 3.6);
            line(6, 5.8, 14, 5.8);
            break;
        case Glyph::Tape:
            line(5, 13.6, 15, 13.6);
            [[fallthrough]];
        case Glyph::Cassette:
            painter.drawRoundedRect(QRectF(2.5, 5, 15, 10.5), 1.5, 1.5);
            painter.drawEllipse(QPointF(7, 9.6), 1.7, 1.7);
            painter.drawEllipse(QPointF(13, 9.6), 1.7, 1.7);
            break;
        case Glyph::Cartridge:
            painter.drawRoundedRect(QRectF(4, 3, 12, 11), 1.5, 1.5);
            painter.drawRect(QRectF(6.5, 14, 7, 3));
            line(7.5, 6.5, 12.5, 6.5);
            break;
        case Glyph::Network:
            painter.drawRect(QRectF(8, 3, 4, 4));
            painter.drawRect(QRectF(3, 13, 4, 4));
            painter.drawRect(QRectF(13, 13, 4, 4));
            line(10, 7, 10, 10);
            line(5, 10, 15, 10);
            line(5, 10, 5, 13);
            line(15, 10, 15, 13);
            break;
        case Glyph::Sound:
            painter.drawPolygon(QPolygonF({ QPointF(3, 8), QPointF(6, 8), QPointF(10, 4.5), QPointF(10, 15.5),
                                            QPointF(6, 12), QPointF(3, 12) }));
            painter.drawArc(QRectF(8.5, 6.5, 7, 7), -50 * 16, 100 * 16);
            painter.drawArc(QRectF(6, 4, 12, 12), -50 * 16, 100 * 16);
            break;
        case Glyph::Chip:
            painter.drawRoundedRect(QRectF(6, 6, 8, 8), 1, 1);
            for (const qreal at : { 8.0, 12.0 }) {
                line(at, 3, at, 6);
                line(at, 14, at, 17);
                line(3, at, 6, at);
                line(14, at, 17, at);
            }
            break;
    }

    return pixmap;
}

/* Style sheets take marks only as image files, so the tick and the submenu
 * arrow are painted once into the temporary folder. */
QString
markFile(bool arrow, const char *color)
{
    const QString folder = QDir::tempPath() + QStringLiteral("/blumach-theme");
    const QString file   = QStringLiteral("%1/%2-%3.png")
                               .arg(folder, arrow ? QStringLiteral("arrow") : QStringLiteral("tick"),
                                    QString::fromLatin1(color + 1));
    if (!QFileInfo::exists(file)) {
        QDir().mkpath(folder);
        QPixmap pixmap(48, 48);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(4, 4);
        painter.setPen(QPen(QColor(color), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (arrow)
            painter.drawPolyline(QPolygonF({ QPointF(4.5, 2.5), QPointF(8, 6), QPointF(4.5, 9.5) }));
        else
            painter.drawPolyline(QPolygonF({ QPointF(2.5, 6.2), QPointF(5, 8.8), QPointF(9.5, 3.5) }));
        painter.end();
        pixmap.save(file);
    }
    return file;
}

QPixmap
drawLock(const QString &legend, bool lit, int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 20.0, size / 20.0);

    const QColor edge(lit ? kConcrete : kFaint);
    painter.setPen(QPen(edge, 1.4));
    painter.setBrush(lit ? QBrush(edge) : Qt::NoBrush);
    painter.drawRoundedRect(QRectF(2.5, 2.5, 15, 15), 3, 3);

    QFont font = painter.font();
    font.setPixelSize(11);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QColor(lit ? kNight : kFaint));
    painter.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, legend);

    return pixmap;
}

}

QIcon
BluMachTheme::icon(Glyph glyph)
{
    QIcon icon;
    for (const int size : kSizes) {
        icon.addPixmap(draw(glyph, size, QColor(kConcrete)), QIcon::Normal);
        icon.addPixmap(draw(glyph, size, QColor(kFaint)), QIcon::Disabled);
    }
    return icon;
}

QIcon
BluMachTheme::lockIcon(const QString &legend, bool lit)
{
    QIcon icon;
    for (const int size : kSizes)
        icon.addPixmap(drawLock(legend, lit, size));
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
               .arg(kNight, kRaised, kLine, kConcrete, kFaint)
        + menuStyle();
}

QString
BluMachTheme::menuStyle()
{
    return QStringLiteral(
               "QMenu { background: %1; color: %3; border: 1px solid %2; padding: 4px; }"
               "QMenu::item { background: transparent; padding: 5px 26px 5px 26px; border-radius: 3px; }"
               "QMenu::item:selected { background: %3; color: %5; }"
               "QMenu::item:disabled { color: %4; background: transparent; }"
               "QMenu::separator { height: 1px; background: %2; margin: 4px 8px; }"
               "QMenu::indicator { width: 12px; height: 12px; left: 8px; }"
               "QMenu::indicator:checked { image: url(%6); }"
               "QMenu::indicator:checked:selected { image: url(%7); }"
               "QMenu::right-arrow { width: 12px; height: 12px; margin-right: 6px; image: url(%8); }"
               "QMenu::right-arrow:selected { image: url(%9); }")
        .arg(kPanel, kLine, kConcrete, kFaint, kInk, markFile(false, kConcrete), markFile(false, kInk),
             markFile(true, kConcrete), markFile(true, kInk));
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

QString
BluMachTheme::sheetStyle()
{
    return QStringLiteral(
               "QDialog { background: %1; }"
               "QLabel { color: %3; background: transparent; }"
               "QLabel#sheetTitle { font-size: 19px; font-weight: 700; }"
               "QLabel#sheetMeta { color: %4; font-size: 11px; }"
               "QLabel#sheetNote { color: %4; }"
               "QTabWidget::pane { border: 0; border-top: 1px solid %2; }"
               "QTabBar { background: %1; }"
               "QTabBar::tab { background: transparent; color: %4; border: 0; border-bottom: 3px solid transparent;"
               " padding: 7px 10px; }"
               "QTabBar::tab:selected { color: %3; border-bottom-color: %3; }"
               "QTabBar::tab:hover { color: %3; }"
               "QTextBrowser { background: %1; color: %3; border: 0; selection-background-color: %5; }"
               "QScrollBar:vertical { background: %1; width: 10px; margin: 0; }"
               "QScrollBar::handle:vertical { background: %5; border-radius: 4px; min-height: 28px; }"
               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
               "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
        .arg(kPanel, kLine, kConcrete, kMuted, kEdge);
}

QString
BluMachTheme::toolWindowStyle()
{
    return sheetStyle()
        + QStringLiteral(
              "QLabel[heading=\"true\"] { font-weight: 700; }"
              "QLabel:disabled, QCheckBox:disabled { color: %5; }"
              "QCheckBox { color: %3; background: transparent; spacing: 8px; }"
              "QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid %4; border-radius: 3px; background: %1; }"
              "QCheckBox::indicator:checked { background: %3; border-color: %3; image: url(%6); }"
              "QCheckBox::indicator:disabled { border-color: %2; }"
              "QSlider::groove:horizontal { height: 4px; background: %2; border-radius: 2px; }"
              "QSlider::sub-page:horizontal { background: %7; border-radius: 2px; }"
              "QSlider::handle:horizontal { width: 14px; margin: -5px 0; border-radius: 7px; background: %3; }"
              "QSlider::sub-page:horizontal:disabled, QSlider::handle:horizontal:disabled { background: %5; }"
              "QPushButton { background: %8; color: %3; border: 1px solid %4; border-radius: 4px; padding: 5px 14px; }"
              "QPushButton:hover { background: %4; }"
              "QPushButton:pressed { background: %2; }"
              "QPushButton:disabled { color: %5; border-color: %2; }")
              .arg(kNight, kLine, kConcrete, kEdge, kFaint, markFile(false, kInk), kMuted, kRaised);
}

QString
BluMachTheme::sheetDocumentStyle()
{
    return QStringLiteral(
               "body { color: %1; }"
               "h2 { color: %1; font-size: 15px; font-weight: 700; }"
               "a { color: #8db4d8; }"
               "td.k { color: %2; font-size: 10px; }"
               ".c { color: %2; font-size: 11px; }"
               ".w { color: #e0a94e; }"
               ".e { color: #62c195; font-size: 11px; }")
        .arg(kConcrete, kMuted);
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
