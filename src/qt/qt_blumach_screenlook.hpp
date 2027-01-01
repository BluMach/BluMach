/*
 * BluMach screen look: what the display of the machine adds to the picture.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QT_BLUMACH_SCREENLOOK_HPP
#define QT_BLUMACH_SCREENLOOK_HPP

#include <QRectF>
#include <QSize>

class QPainter;

namespace BluMachScreenLook {

/* Saved with the machine. */
bool enabled();
void setEnabled(bool on);

/* Fill the area around the picture with a faint glow in the colour of the display.
 * kind is a VIDEO_PANEL_* value; VIDEO_PANEL_NONE stands for a CRT monitor. */
void paintStage(QPainter &painter, const QSize &widget, const QRectF &picture, int kind);

/* Draw the structure of the display over the picture: the dot grid of a flat
 * panel or the scan lines of a tube, only where the scale leaves room for them.
 * source is the size of the picture in guest pixels. */
void paintOverlay(QPainter &painter, const QRectF &picture, const QSizeF &source, int kind, qreal devicePixelRatio);

}

#endif
