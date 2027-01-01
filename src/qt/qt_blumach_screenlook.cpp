/*
 * BluMach screen look: what the display of the machine adds to the picture.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qt_blumach_screenlook.hpp"

#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QRadialGradient>

#include <cmath>
#include <cstdint>

extern "C" {
#include <86box/86box.h>
#include <86box/ini.h>
#include <86box/config.h>
#include <86box/video_panel.h>
}

namespace {

char kSection[] = "BluMach";
char kKey[]     = "screen_look";

int g_enabled = -1;

const QColor kStage(7, 13, 19);

QColor
glow(int kind)
{
    switch (kind) {
        case VIDEO_PANEL_LCD:    return QColor(139, 163, 31);
        case VIDEO_PANEL_PLASMA: return QColor(255, 106, 31);
        default:                 return QColor(216, 221, 226);
    }
}

QColor
mix(const QColor &from, const QColor &to, qreal amount)
{
    return QColor(qRound(from.red() + (to.red() - from.red()) * amount),
                  qRound(from.green() + (to.green() - from.green()) * amount),
                  qRound(from.blue() + (to.blue() - from.blue()) * amount));
}

QImage
buildOverlay(const QSize &size, const QSizeF &source, int kind)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter     painter(&image);
    const qreal  sx    = size.width() / source.width();
    const qreal  sy    = size.height() / source.height();
    const bool   panel = kind != VIDEO_PANEL_NONE;

    if (panel && qMin(sx, sy) >= 3.0) {
        /* Gaps between the dots of the panel; a grid in one direction only would read as scan lines. */
        const QColor gap(0, 0, 0, kind == VIDEO_PANEL_PLASMA ? 64 : 30);
        for (int column = 1; column < qRound(source.width()); column++)
            painter.fillRect(QRect(qRound(column * sx) - 1, 0, 1, size.height()), gap);
        for (int row = 1; row < qRound(source.height()); row++)
            painter.fillRect(QRect(0, qRound(row * sy) - 1, size.width(), 1), gap);
    } else if (!panel && sy >= 2.0) {
        /* Dark band between the lines of the tube. */
        const int    band = qMax(1, qRound(sy / 3.0));
        const QColor dark(0, 0, 0, 72);
        for (int row = 1; row <= qRound(source.height()); row++)
            painter.fillRect(QRect(0, qRound(row * sy) - band, size.width(), band), dark);
    }

    /* Light falls off towards the corners. */
    QRadialGradient falloff(QPointF(size.width() / 2.0, size.height() / 2.0),
                            std::hypot(size.width(), size.height()) / 2.0);
    falloff.setColorAt(0.0, QColor(0, 0, 0, 0));
    falloff.setColorAt(0.62, QColor(0, 0, 0, 0));
    falloff.setColorAt(1.0, QColor(0, 0, 0, panel ? 34 : 70));
    painter.fillRect(image.rect(), falloff);

    return image;
}

}

bool
BluMachScreenLook::enabled()
{
    if (g_enabled < 0)
        g_enabled = config_get_int(kSection, kKey, 1) ? 1 : 0;
    return g_enabled == 1;
}

void
BluMachScreenLook::setEnabled(bool on)
{
    g_enabled = on ? 1 : 0;
    config_set_int(kSection, kKey, g_enabled);
    config_save();
}

void
BluMachScreenLook::paintStage(QPainter &painter, const QSize &widget, const QRectF &picture, int kind)
{
    static QPixmap cache;
    static QRectF  cachedPicture;
    static int     cachedKind = -1;

    if (cache.size() != widget || cachedPicture != picture || cachedKind != kind) {
        cache = QPixmap(widget);
        QRadialGradient gradient(picture.center(), qMax(widget.width(), widget.height()) * 0.7);
        gradient.setColorAt(0.0, mix(kStage, glow(kind), 0.2));
        gradient.setColorAt(1.0, kStage);
        QPainter fill(&cache);
        fill.fillRect(cache.rect(), gradient);
        cachedPicture = picture;
        cachedKind    = kind;
    }
    painter.drawPixmap(0, 0, cache);
}

void
BluMachScreenLook::paintOverlay(QPainter &painter, const QRectF &picture, const QSizeF &source, int kind,
                                qreal devicePixelRatio)
{
    static QImage cache;
    static QSizeF cachedSource;
    static int    cachedKind = -1;

    const QSize size = (picture.size() * devicePixelRatio).toSize();
    if (size.isEmpty() || source.isEmpty())
        return;

    if (cache.size() != size || cachedSource != source || cachedKind != kind) {
        cache        = buildOverlay(size, source, kind);
        cachedSource = source;
        cachedKind   = kind;
    }
    painter.drawImage(picture, cache);
}
