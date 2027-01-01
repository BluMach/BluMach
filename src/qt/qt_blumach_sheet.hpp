/*
 * BluMach machine sheet: the catalogue entry of the running machine.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QT_BLUMACH_SHEET_HPP
#define QT_BLUMACH_SHEET_HPP

#include <QDialog>
#include <QPoint>
#include <QStringList>

#include "qt_blumach_catalog.hpp"

class QLabel;
class QTabWidget;

class BluMachMachineSheet final : public QDialog {
    Q_OBJECT
public:
    explicit BluMachMachineSheet(QWidget *parent);

signals:
    void visibilityChanged(bool visible);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void moveEvent(QMoveEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    /* Catalogue products that describe the running machine, best match first.
     * exact is false when several share its board and nothing tells them apart. */
    QStringList candidates(bool *exact) const;
    void        populate(const QString &productId);
    void        addPage(const QString &title, const QString &html);
    void        placeBesideOwner();

    BluMachCatalog m_catalog;
    QStringList    m_candidates;
    bool           m_exact    = false;
    bool           m_attached = true;
    QPoint         m_expected;
    QLabel        *m_meta     = nullptr;
    QLabel        *m_title    = nullptr;
    QLabel        *m_note     = nullptr;
    QTabWidget    *m_tabs     = nullptr;
};

#endif
