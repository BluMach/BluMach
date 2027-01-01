/*
 * BluMach collection browser.
 *
 * Author: rtzor
 * Copyright 2026 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qt_blumach_collection.hpp"
#include "qt_coremach.hpp"
#include "qt_blumach_formfactoricon.hpp"
#include "qt_vmmanager_config.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QApplication>
#include <QCoreApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSplitter>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <functional>
#include <map>
#include <QUrl>
#include <QDir>
#include <QSet>

#include <algorithm>

extern "C" {
#include <86box/86box.h>
#include <86box/plat.h>
}

namespace {
constexpr auto IdRole           = Qt::UserRole;
constexpr auto TypeRole         = Qt::UserRole + 1;
constexpr auto PeriodRole       = Qt::UserRole + 2;
constexpr auto ArchitectureRole = Qt::UserRole + 3;
constexpr auto StatusRole       = Qt::UserRole + 4;
constexpr auto FamilyRole       = Qt::UserRole + 5;
constexpr auto FormFactorRole   = Qt::UserRole + 6;
constexpr auto CountRole        = Qt::UserRole + 7;
constexpr auto BrandMarkRole    = Qt::UserRole + 8;
constexpr auto BrandMarkBackgroundRole = Qt::UserRole + 9;
constexpr auto DebugEntryRole   = Qt::UserRole + 10;
constexpr auto HideResearchFilter = "hide_research";

enum class DebugEntry { None, Research, Hidden };

DebugEntry debugEntry(const BluMachProduct &product)
{
    if (!product.visible)
        return DebugEntry::Hidden;
    return product.hasEmulation ? DebugEntry::None : DebugEntry::Research;
}

QString debugEntryLabel(const BluMachCatalog &catalog, DebugEntry entry)
{
    if (entry == DebugEntry::None)
        return {};
    return catalog.text(entry == DebugEntry::Hidden ? QStringLiteral("collection.debug.hidden")
                                                    : QStringLiteral("collection.debug.research"));
}

QColor debugEntryColor(DebugEntry entry, const QPalette &palette)
{
    const bool dark = palette.color(QPalette::Base).lightnessF() < 0.5;
    if (entry == DebugEntry::Hidden)
        return QColor(dark ? "#e5b5ff" : "#78389b");
    return QColor(dark ? "#ffd18b" : "#875000");
}

QColor
blendColor(const QColor &background, const QColor &foreground, const qreal amount)
{
    const qreal inverse = 1.0 - amount;
    return QColor::fromRgbF(background.redF() * inverse + foreground.redF() * amount,
                            background.greenF() * inverse + foreground.greenF() * amount,
                            background.blueF() * inverse + foreground.blueF() * amount);
}

QString
jsonValueText(const QJsonValue &value)
{
    if (value.isArray()) {
        QStringList values;
        for (const auto &item : value.toArray())
            values.append(item.toVariant().toString());
        return values.join(QStringLiteral(", "));
    }
    if (value.isBool())
        return value.toBool() ? QStringLiteral("Yes") : QStringLiteral("No");
    return value.toVariant().toString();
}

class MachineIllustration final : public QWidget {
public:
    explicit MachineIllustration(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setMinimumSize(210, 118);
        setMaximumWidth(280);
        setFixedHeight(122);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }

    void setProduct(const QString &caption, const QString &formFactor,
                    const QString &genericLabel, const QJsonObject &media,
                    const QString &mediaLabel, const QString &credit)
    {
        m_formFactor = formFactor;
        m_genericLabel = genericLabel;
        m_mediaLabel = mediaLabel;
        m_image.load(media.value(QStringLiteral("resource")).toString());
        m_photograph = media.value(QStringLiteral("kind")).toString() == QStringLiteral("photograph");
        m_credit.clear();
        m_source.clear();
        if (m_image.isNull()) {
            m_mediaLabel = m_genericLabel;
            m_photograph = false;
        } else {
            m_credit = credit;
            const QUrl source(media.value(QStringLiteral("source")).toString());
            if (source.isValid() && source.scheme() == QStringLiteral("https"))
                m_source = source;
        }
        setToolTip(m_source.isEmpty() ? m_credit
                                      : QStringLiteral("%1\n%2").arg(m_credit, m_source.toString()));
        setCursor(m_source.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
        const QString description = m_credit.isEmpty()
                                      ? m_mediaLabel
                                      : QStringLiteral("%1. %2").arg(m_mediaLabel, m_credit);
        setAccessibleName(QStringLiteral("%1 — %2").arg(caption, m_mediaLabel));
        setAccessibleDescription(description);
        update();
    }

    QSize sizeHint() const override { return { 250, 122 }; }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        // The photograph links to the file page that states its author and licence.
        if (event->button() == Qt::LeftButton && !m_source.isEmpty())
            QDesktopServices::openUrl(m_source);
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto pal = palette();
        const QRectF card(1, 1, width() - 2, height() - 2);
        painter.setPen(QPen(pal.color(QPalette::Mid), 1));
        painter.setBrush(blendColor(pal.color(QPalette::Base), pal.color(QPalette::Text), 0.035));
        painter.drawRoundedRect(card, 9, 9);

        painter.setClipPath([card] {
            QPainterPath path;
            path.addRoundedRect(card, 9, 9);
            return path;
        }());
        if (!m_image.isNull()) {
            // Photographs are shown whole; illustrations are composed to fill the card.
            const QPixmap scaled = m_image.scaled(size(),
                                                  m_photograph ? Qt::KeepAspectRatio
                                                               : Qt::KeepAspectRatioByExpanding,
                                                  Qt::SmoothTransformation);
            painter.drawPixmap((width() - scaled.width()) / 2,
                               (height() - scaled.height()) / 2, scaled);
        } else {
            QColor accent = pal.color(QPalette::Highlight);
            accent.setAlpha(22);
            painter.setPen(Qt::NoPen);
            painter.setBrush(accent);
            painter.drawEllipse(card.center(), card.height() * 0.39, card.height() * 0.39);
            const int iconSide = qRound(card.height() * 0.66);
            const QRect iconRect(qRound(card.center().x() - iconSide / 2.0),
                                 qRound(card.center().y() - iconSide / 2.0),
                                 iconSide, iconSide);
            BluMachFormFactorIcon::paint(&painter, iconRect, m_formFactor, pal);
        }
        painter.setClipping(false);

        auto labelFont = font();
        labelFont.setBold(true);
        labelFont.setPointSizeF(qMax(7.0, labelFont.pointSizeF() - 1.5));
        painter.setFont(labelFont);
        const QString label = painter.fontMetrics().elidedText(m_mediaLabel, Qt::ElideRight,
                                                               qMax(0, width() - 38));
        const int labelWidth = painter.fontMetrics().horizontalAdvance(label) + 18;
        QRectF labelRect(10, 10, labelWidth, 24);
        painter.setPen(Qt::NoPen);
        QColor labelBackground = pal.color(QPalette::Base);
        labelBackground.setAlpha(224);
        painter.setBrush(labelBackground);
        painter.drawRoundedRect(labelRect, 12, 12);
        painter.setPen(pal.color(QPalette::Text));
        painter.drawText(labelRect, Qt::AlignCenter, label);

        if (!m_credit.isEmpty()) {
            auto creditFont = font();
            creditFont.setPointSizeF(qMax(6.5, creditFont.pointSizeF() - 2.0));
            painter.setFont(creditFont);
            const QString credit = painter.fontMetrics().elidedText(m_credit, Qt::ElideRight,
                                                                    qMax(0, width() - 28));
            const int creditWidth = painter.fontMetrics().horizontalAdvance(credit) + 12;
            const int creditHeight = painter.fontMetrics().height() + 4;
            const QRectF creditRect(width() - 8 - creditWidth, height() - 8 - creditHeight,
                                    creditWidth, creditHeight);
            painter.setPen(Qt::NoPen);
            painter.setBrush(labelBackground);
            painter.drawRoundedRect(creditRect, creditHeight / 2.0, creditHeight / 2.0);
            painter.setPen(pal.color(QPalette::Text));
            painter.drawText(creditRect, Qt::AlignCenter, credit);
        }
    }

private:
    QString m_formFactor;
    QString m_genericLabel;
    QString m_mediaLabel;
    QString m_credit;
    QUrl m_source;
    QPixmap m_image;
    bool m_photograph = false;
};

class CollectionItemDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const int type = index.data(TypeRole).toInt();
        if (type != 3)
            return { option.rect.width(), 30 };
        return { option.rect.width(), index.data(DebugEntryRole).toInt() == 0 ? 50 : 66 };
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const int type = index.data(TypeRole).toInt();
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        // Paint the same selection and keyboard focus for brands, families and
        // products. A translucent fill keeps the normal text contrast intact.
        const QRect row = opt.rect.adjusted(4, 1, -4, -1);
        if (opt.state & (QStyle::State_Selected | QStyle::State_MouseOver)) {
            const qreal amount = (opt.state & QStyle::State_Selected) ? 0.14 : 0.06;
            painter->setPen(Qt::NoPen);
            painter->setBrush(blendColor(opt.palette.color(QPalette::Base),
                                         opt.palette.color(QPalette::Text), amount));
            painter->drawRoundedRect(row, 6, 6);
        }
        if (opt.state & QStyle::State_HasFocus) {
            painter->setPen(QPen(opt.palette.color(QPalette::Text), 1, Qt::DotLine));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(row.adjusted(1, 1, -1, -1), 5, 5);
        }
        if (type != 3) {
            const int count = index.data(CountRole).toInt();
            const bool manufacturer = type == 1;
            auto font = opt.font;
            font.setBold(true);
            if (manufacturer)
                font.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
            painter->setFont(font);
            painter->setPen(manufacturer ? opt.palette.color(QPalette::Text)
                                         : opt.palette.color(QPalette::PlaceholderText));
            const QRect textRect = opt.rect.adjusted(8, 0, -40, 0);
            const QString brandMarkResource = index.data(BrandMarkRole).toString();
            const QColor brandMarkBackground(index.data(BrandMarkBackgroundRole).toString());
            QPixmap brandMark(brandMarkResource);
            if (manufacturer && !brandMark.isNull()) {
                const QSize available(qMin(104, textRect.width()), qMax(16, textRect.height() - 8));
                const qreal devicePixelRatio = painter->device()->devicePixelRatioF();
                QPixmap scaled = brandMark.scaled(available * devicePixelRatio,
                                                  Qt::KeepAspectRatio, Qt::SmoothTransformation);
                scaled.setDevicePixelRatio(devicePixelRatio);
                const QSize logicalSize(qRound(scaled.width() / devicePixelRatio),
                                        qRound(scaled.height() / devicePixelRatio));
                const QRect markRect(textRect.left(), textRect.center().y() - logicalSize.height() / 2,
                                     logicalSize.width(), logicalSize.height());
                if (brandMarkBackground.isValid()) {
                    const QRect backgroundRect = markRect.adjusted(-5, -3, 5, 3);
                    painter->setPen(Qt::NoPen);
                    painter->setBrush(brandMarkBackground);
                    painter->drawRoundedRect(backgroundRect, 3, 3);
                }
                painter->drawPixmap(markRect, scaled);
            } else {
                painter->drawText(textRect,
                                  Qt::AlignVCenter | Qt::AlignLeft,
                                  painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width()));
            }
            if (count > 0) {
                const QString countText = QString::number(count);
                const int badgeWidth = qMax(22, painter->fontMetrics().horizontalAdvance(countText) + 12);
                const QRect badge(opt.rect.right() - badgeWidth - 7, opt.rect.center().y() - 9,
                                  badgeWidth, 18);
                QColor badgeBackground = manufacturer ? opt.palette.color(QPalette::Highlight)
                                                      : opt.palette.color(QPalette::AlternateBase);
                badgeBackground.setAlpha(manufacturer ? 42 : 140);
                painter->setPen(Qt::NoPen);
                painter->setBrush(badgeBackground);
                painter->drawRoundedRect(badge, 9, 9);
                painter->setPen(opt.palette.color(QPalette::PlaceholderText));
                painter->drawText(badge, Qt::AlignCenter, countText);
            }
            painter->restore();
            return;
        }

        QRect device(row.left() + 8, row.top() + 10, 28, 28);
        QColor deviceColor = opt.palette.color(QPalette::Highlight);
        deviceColor.setAlpha(24);
        painter->setPen(QPen(blendColor(opt.palette.color(QPalette::Base),
                                        opt.palette.color(QPalette::Text), 0.18), 1));
        painter->setBrush(deviceColor);
        painter->drawRoundedRect(device, 7, 7);
        BluMachFormFactorIcon::paint(painter, device, index.data(FormFactorRole).toString(), opt.palette);

        const int textLeft = device.right() + 11;
        auto nameFont = opt.font;
        nameFont.setBold(true);
        painter->setFont(nameFont);
        painter->setPen(opt.palette.color(QPalette::Text));
        const int textWidth = qMax(24, row.right() - textLeft - 22);
        const QString displayName = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textWidth);
        painter->drawText(QRect(textLeft, row.top() + 4, textWidth, 20),
                          Qt::AlignLeft | Qt::AlignVCenter, displayName);
        auto metaFont = opt.font;
        metaFont.setPointSizeF(qMax(7.0, metaFont.pointSizeF() - 1.0));
        painter->setFont(metaFont);
        painter->setPen(opt.palette.color(QPalette::PlaceholderText));
        const QString meta = QStringLiteral("%1 · %2").arg(index.data(PeriodRole).toString(),
                                                           index.data(ArchitectureRole).toString());
        const QString displayMeta = painter->fontMetrics().elidedText(meta, Qt::ElideRight, textWidth);
        painter->drawText(QRect(textLeft, row.top() + 24, textWidth, 17),
                          Qt::AlignLeft | Qt::AlignVCenter, displayMeta);

        const auto debug = static_cast<DebugEntry>(index.data(DebugEntryRole).toInt());
        if (debug != DebugEntry::None) {
            painter->setPen(debugEntryColor(debug, opt.palette));
            const auto label = index.data(Qt::AccessibleDescriptionRole).toString();
            painter->drawText(QRect(textLeft, row.top() + 42, textWidth, 17),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              painter->fontMetrics().elidedText(label, Qt::ElideRight, textWidth));
        }

        QColor statusColor = opt.palette.color(QPalette::Mid);
        const auto status = index.data(StatusRole).toString();
        if (status == QStringLiteral("validated"))
            statusColor = opt.palette.color(QPalette::Highlight);
        else if (status == QStringLiteral("partial") || status == QStringLiteral("experimental"))
            statusColor = opt.palette.color(QPalette::Link);
        else if (status == QStringLiteral("not_bootable"))
            statusColor = opt.palette.color(QPalette::Shadow);
        if (debug != DebugEntry::None)
            statusColor = debugEntryColor(debug, opt.palette);
        painter->setPen(Qt::NoPen);
        painter->setBrush(statusColor);
        painter->drawEllipse(QPointF(row.right() - 11, row.center().y()), 3.5, 3.5);
        painter->restore();
    }
};

QLabel *makeWrappedLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("blumachBodyText"));
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

class FamilyComparisonTable final : public QTableWidget {
public:
    FamilyComparisonTable(const QJsonObject &definition, const BluMachCatalog &catalog, QWidget *parent)
        : QTableWidget(parent)
    {
        setObjectName(QStringLiteral("blumachFamilyComparison"));
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setSelectionMode(QAbstractItemView::NoSelection);
        setWordWrap(true);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        verticalHeader()->hide();
        horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        horizontalHeader()->setTextElideMode(Qt::ElideNone);
        const auto columns = definition.value(QStringLiteral("columns")).toArray();
        const auto rows = definition.value(QStringLiteral("rows")).toArray();
        setColumnCount(columns.size());
        setRowCount(rows.size());
        for (int column = 0; column < columns.size(); ++column) {
            const auto spec = columns[column].toObject();
            minimumWidths.append(spec.value(QStringLiteral("minimum_width")).toInt(100));
            setHorizontalHeaderItem(column, new QTableWidgetItem(catalog.text(spec.value(QStringLiteral("label_key")).toString())));
        }
        for (int row = 0; row < rows.size(); ++row) {
            const auto cells = rows[row].toObject().value(QStringLiteral("cells")).toArray();
            for (int column = 0; column < columns.size(); ++column) {
                const auto cell = cells[column].toObject();
                const auto key = cell.value(QStringLiteral("value_key")).toString();
                auto *item = new QTableWidgetItem(key.isEmpty() ? cell.value(QStringLiteral("value")).toString() : catalog.text(key));
                item->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
                setItem(row, column, item);
            }
        }
        fitContents();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QTableWidget::resizeEvent(event);
        fitContents();
    }

private:
    void fitContents()
    {
        int minimumWidth = 0;
        for (const int width : minimumWidths)
            minimumWidth += width;
        const int extra = columnCount() ? qMax(0, viewport()->width() - minimumWidth) / columnCount() : 0;
        for (int column = 0; column < columnCount(); ++column)
            setColumnWidth(column, minimumWidths[column] + extra);
        resizeRowsToContents();
        int height = horizontalHeader()->height() + 2 * frameWidth() + horizontalScrollBar()->sizeHint().height();
        for (int row = 0; row < rowCount(); ++row)
            height += rowHeight(row);
        if (height != this->height())
            setFixedHeight(height);
    }
    QVector<int> minimumWidths;
};

int firstYear(const QString &period)
{
    static const QRegularExpression year(QStringLiteral("(1[89]|20)\\d\\d"));
    const auto match = year.match(period);
    return match.hasMatch() ? match.captured(0).toInt() : 0;
}

/* Products per year of introduction; the part that can be created is drawn in the accent colour. */
class YearHistogram final : public QWidget {
public:
    struct Year {
        int total   = 0;
        int created = 0;
    };

    YearHistogram(const std::map<int, Year> &years, QWidget *parent)
        : QWidget(parent)
        , m_years(years)
    {
        setMinimumHeight(132);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMouseTracking(true);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_years.empty())
            return;
        QPainter     painter(this);
        const int    first = m_years.begin()->first;
        const int    last  = m_years.rbegin()->first;
        const int    count = last - first + 1;
        const int    base  = height() - fontMetrics().height() - 6;
        const qreal  step  = width() / static_cast<qreal>(count);
        const QColor text  = palette().color(QPalette::Text);
        int          peak  = 1;
        for (const auto &entry : m_years)
            peak = qMax(peak, entry.second.total);

        QColor rest = text;
        rest.setAlphaF(0.22);
        QColor rule = text;
        rule.setAlphaF(0.14);
        for (int index = 0; index < count; index++) {
            const QRectF slot(index * step + 1, 0, qMax<qreal>(1.0, step - 2), base);
            const auto   found = m_years.find(first + index);
            if (found == m_years.end()) {
                painter.fillRect(QRectF(slot.left(), base - 1, slot.width(), 1), rule);
                continue;
            }
            const qreal total   = qMax<qreal>(2.0, (base - 4) * found->second.total / static_cast<qreal>(peak));
            const qreal created = (base - 4) * found->second.created / static_cast<qreal>(peak);
            painter.fillRect(QRectF(slot.left(), base - total, slot.width(), total), rest);
            painter.fillRect(QRectF(slot.left(), base - created, slot.width(), created),
                             palette().color(QPalette::Highlight));
        }

        QColor muted = text;
        muted.setAlphaF(0.62);
        painter.setPen(muted);
        const QRect labels(0, base + 4, width(), fontMetrics().height());
        painter.drawText(labels, Qt::AlignLeft | Qt::AlignVCenter, QString::number(first));
        painter.drawText(labels, Qt::AlignRight | Qt::AlignVCenter, QString::number(last));
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_years.empty())
            return;
        const int first = m_years.begin()->first;
        const int count = m_years.rbegin()->first - first + 1;
        const int year  = first + qBound(0, static_cast<int>(event->position().x() * count / qMax(1, width())), count - 1);
        const auto found = m_years.find(year);
        setToolTip(found == m_years.end() ? QString::number(year)
                                          : QStringLiteral("%1: %2").arg(year).arg(found->second.total));
    }

private:
    std::map<int, Year> m_years;
};

QLabel *makeSectionHeading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("blumachSectionHeading"));
    label->setWordWrap(true);
    // QScrollArea must grow its content instead of compressing long histories
    // and references below their height-for-width when a sheet is replaced.
    auto policy = label->sizePolicy();
    policy.setVerticalPolicy(QSizePolicy::Minimum);
    label->setSizePolicy(policy);
    auto font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}
} // namespace

BluMachCollectionWidget::BluMachCollectionWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("blumachCollection"));
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(20, 14, 20, 16);
    mainLayout->setSpacing(8);
    m_heading = new QLabel(this);
    m_heading->setObjectName(QStringLiteral("blumachCollectionHeading"));
    auto headingFont = m_heading->font();
    headingFont.setPointSize(headingFont.pointSize() + 4);
    headingFont.setBold(true);
    m_heading->setFont(headingFont);
    mainLayout->addWidget(m_heading);
    m_intro = makeWrappedLabel(QString(), this);
    m_intro->setObjectName(QStringLiteral("blumachCollectionIntro"));
    mainLayout->addWidget(m_intro);

    m_filterLayout = new QGridLayout();
    m_filterLayout->setHorizontalSpacing(8);
    m_filterLayout->setVerticalSpacing(7);
    m_search = new QLineEdit(this);
    m_search->setClearButtonEnabled(true);
    m_statusFilter = new QComboBox(this);
    m_statusFilter->setMinimumWidth(190);
    m_advancedFiltersButton = new QToolButton(this);
    m_advancedFiltersButton->setObjectName(QStringLiteral("blumachAdvancedFiltersButton"));
    m_advancedFiltersButton->setCheckable(true);
    m_advancedFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_advancedFiltersButton->setIcon(QIcon::fromTheme(
        QStringLiteral("view-filter"), style()->standardIcon(QStyle::SP_FileDialogDetailedView)));
    m_clearFiltersButton = new QToolButton(this);
    m_clearFiltersButton->setObjectName(QStringLiteral("blumachClearFiltersButton"));
    m_clearFiltersButton->setIcon(QIcon::fromTheme(
        QStringLiteral("edit-clear"), style()->standardIcon(QStyle::SP_DialogResetButton)));
    m_clearFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_clearFiltersButton->setVisible(false);
    m_advancedFiltersPanel = new QFrame(this);
    m_advancedFiltersPanel->setObjectName(QStringLiteral("blumachAdvancedFilters"));
    m_advancedFiltersPanel->setVisible(false);
    m_advancedFiltersLayout = new QGridLayout(m_advancedFiltersPanel);
    m_advancedFiltersLayout->setContentsMargins(10, 9, 10, 9);
    m_advancedFiltersLayout->setHorizontalSpacing(8);
    m_advancedFiltersLayout->setVerticalSpacing(7);
    m_resultsLabel = new QLabel(this);
    m_resultsLabel->setObjectName(QStringLiteral("blumachResultsLabel"));
    m_resultsLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    mainLayout->addLayout(m_filterLayout);

    m_splitter = new QSplitter(this);
    m_splitter->setChildrenCollapsible(false);
    m_tree = new QTreeWidget(m_splitter);
    m_tree->setHeaderHidden(true);
    m_tree->setMinimumWidth(270);
    m_tree->setMaximumWidth(430);
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setIndentation(14);
    m_tree->setRootIsDecorated(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setMouseTracking(true);
    m_tree->setItemDelegate(new CollectionItemDelegate(m_tree));

    auto *detailPanel = new QWidget(m_splitter);
    auto *detailLayout = new QVBoxLayout(detailPanel);
    detailLayout->setContentsMargins(18, 4, 2, 0);
    detailLayout->setSpacing(10);
    auto *productHeader = new QHBoxLayout();
    productHeader->setSpacing(18);
    auto *productText = new QVBoxLayout();
    productText->setSpacing(5);
    m_title = new QLabel(detailPanel);
    m_title->setObjectName(QStringLiteral("blumachProductTitle"));
    m_title->setWordWrap(true);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto titleFont = m_title->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    m_subtitle = new QLabel(detailPanel);
    m_subtitle->setObjectName(QStringLiteral("blumachProductSubtitle"));
    m_subtitle->setWordWrap(true);
    m_subtitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_summary = makeWrappedLabel(QString(), detailPanel);
    m_summary->setObjectName(QStringLiteral("blumachProductSummary"));
    m_summary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    productText->addWidget(m_title);
    productText->addWidget(m_subtitle);
    productText->addWidget(m_summary);
    m_badgeLayout = new QGridLayout();
    m_badgeLayout->setHorizontalSpacing(6);
    m_badgeLayout->setVerticalSpacing(5);
    int badgeColumn = 0;
    for (auto **badge : { &m_statusBadge, &m_architectureBadge }) {
        *badge = new QLabel(detailPanel);
        (*badge)->setObjectName(QStringLiteral("blumachBadge"));
        (*badge)->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        m_badgeLayout->addWidget(*badge, 0, badgeColumn++);
    }
    m_badgeLayout->setColumnStretch(2, 1);
    productText->addLayout(m_badgeLayout);
    m_plate = new QFrame(detailPanel);
    m_plate->setObjectName(QStringLiteral("blumachPlate"));
    m_plate->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    m_plateLayout = new QGridLayout(m_plate);
    m_plateLayout->setContentsMargins(1, 1, 1, 1);
    m_plateLayout->setSpacing(0);
    productText->addWidget(m_plate, 0, Qt::AlignLeft);
    productText->addStretch(1);
    productHeader->addLayout(productText, 1);
    m_machineIllustration = new MachineIllustration(detailPanel);
    productHeader->addWidget(m_machineIllustration, 0, Qt::AlignTop);
    detailLayout->addLayout(productHeader);

    m_warningFrame = new QFrame(detailPanel);
    m_warningFrame->setObjectName(QStringLiteral("blumachWarning"));
    auto *warningLayout = new QHBoxLayout(m_warningFrame);
    warningLayout->setContentsMargins(12, 9, 12, 9);
    m_warningLabel = makeWrappedLabel(QString(), m_warningFrame);
    m_warningLabel->setObjectName(QStringLiteral("blumachWarningText"));
    warningLayout->addWidget(m_warningLabel);
    detailLayout->addWidget(m_warningFrame);

    m_infoTabs = new QTabWidget(detailPanel);
    m_infoTabs->setDocumentMode(true);
    m_infoTabs->setElideMode(Qt::ElideRight);
    m_infoTabs->tabBar()->setUsesScrollButtons(true);
    const auto createPage = [this](QScrollArea **scroll, QVBoxLayout **layout) {
        *scroll = new QScrollArea(m_infoTabs);
        (*scroll)->setWidgetResizable(true);
        (*scroll)->setFrameShape(QFrame::NoFrame);
        auto *container = new QWidget(*scroll);
        container->setObjectName(QStringLiteral("blumachPage"));
        *layout = new QVBoxLayout(container);
        (*layout)->setSizeConstraint(QLayout::SetMinAndMaxSize);
        (*layout)->setContentsMargins(4, 14, 10, 10);
        (*layout)->setSpacing(12);
        (*scroll)->setWidget(container);
        return *scroll;
    };
    m_infoTabs->addTab(createPage(&m_overviewScroll, &m_overviewLayout), QString());
    m_infoTabs->addTab(createPage(&m_researchScroll, &m_researchLayout), QString());
    m_engineeringView = new QTextBrowser(m_infoTabs);
    m_engineeringView->setObjectName(QStringLiteral("blumachEngineering"));
    m_engineeringView->setFrameShape(QFrame::NoFrame);
    m_engineeringView->setOpenLinks(false);
    m_engineeringView->document()->setDocumentMargin(16.0);
    connect(m_engineeringView, &QTextBrowser::anchorClicked, this,
            [](const QUrl &url) { QDesktopServices::openUrl(url); });
    m_infoTabs->addTab(m_engineeringView, QString());
    m_infoTabs->addTab(createPage(&m_sourcesScroll, &m_sourcesLayout), QString());
    detailLayout->addWidget(m_infoTabs, 1);

    m_splitter->addWidget(m_tree);
    m_splitter->addWidget(detailPanel);
    m_splitter->setSizes({ 340, 660 });
    m_splitter->setStretchFactor(1, 1);
    mainLayout->addWidget(m_splitter, 1);

    QString error;
    if (!m_catalog.load(&error)) {
        m_title->setText(tr("Catalog unavailable"));
        m_subtitle->setText(error);
    }
    m_skin.loadConfigured();
    loadUiState();
    m_uiStateSaveTimer.setSingleShot(true);
    m_uiStateSaveTimer.setInterval(200);
    m_uiStateWriter.setMaxThreadCount(1);
    connect(&m_uiStateSaveTimer, &QTimer::timeout, this, &BluMachCollectionWidget::writeUiState);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &BluMachCollectionWidget::finishSavingUiState);
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current) {
                if (current)
                    m_showHome = false;
                updateDetails(current);
            });
    m_heading->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    connect(m_heading, &QLabel::linkActivated, this, [this] { showHome(); });
    connect(m_search, &QLineEdit::textChanged, this, [this] { applyFilter(); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (m_tree->currentItem()) {
            m_tree->setFocus();
            m_tree->scrollToItem(m_tree->currentItem());
        }
    });
    connect(m_statusFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { applyFilter(); });
    connect(m_advancedFiltersButton, &QToolButton::toggled, m_advancedFiltersPanel,
            &QWidget::setVisible);
    connect(m_clearFiltersButton, &QToolButton::clicked, this, &BluMachCollectionWidget::clearFilters);
    connect(m_tree, &QTreeWidget::itemExpanded, this, [this] { if (!m_filterRevealActive) saveUiState(); });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this] { if (!m_filterRevealActive) saveUiState(); });
    connect(m_splitter, &QSplitter::splitterMoved, this, [this] { saveUiState(); });
    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findShortcut, &QShortcut::activated, m_search, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    auto *escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escapeShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escapeShortcut, &QShortcut::activated, this, [this] {
        if (m_advancedFiltersButton->isChecked()) {
            m_advancedFiltersButton->setChecked(false);
            m_advancedFiltersButton->setFocus();
        } else if (!m_clearFiltersButton->isHidden()) {
            clearFilters();
        }
    });
    QWidget::setTabOrder(m_search, m_advancedFiltersButton);
    QWidget::setTabOrder(m_advancedFiltersButton, m_clearFiltersButton);
    QWidget::setTabOrder(m_clearFiltersButton, m_statusFilter);
    QWidget::setTabOrder(m_statusFilter, m_tree);
    QWidget::setTabOrder(m_tree, m_infoTabs);
    reloadLanguage();
    updateAppearance();
    /* The collection opens on its cover unless the user prefers the last sheet read. */
    if (VMManagerConfig(VMManagerConfig::ConfigType::General).getStringValue(QStringLiteral("blumach_catalog_open_cover"))
        != QStringLiteral("0"))
        showHome();
    // The catalogue is constructed before the main-window header connects to
    // selectionContextChanged. Repeat the initial context once the event loop
    // starts so the primary action always reflects the visible first product.
    QTimer::singleShot(0, this, [this] { updateDetails(m_tree->currentItem()); });
}

BluMachCollectionWidget::~BluMachCollectionWidget()
{
    finishSavingUiState();
}

void BluMachCollectionWidget::createSelectedMachine()
{
    const auto *product = m_catalog.product(m_selectedProductId);
    if (!product || !canCreateProduct(*product))
        return;
    if (const auto *platform = m_catalog.platform(product->platformId))
        emit createMachineRequested(product->id, platform->emulatorMachineId);
}

void BluMachCollectionWidget::resizeEvent(QResizeEvent *event)
{
    QTimer::singleShot(0, this, &BluMachCollectionWidget::arrangePlate);
    QWidget::resizeEvent(event);
    updateResponsiveLayout();
}

void BluMachCollectionWidget::updateResponsiveLayout()
{
    const bool compact = width() < 900;
    const bool narrow = width() < 700;
    if (compact != m_compactLayout) {
        m_compactLayout = compact;
        if (auto *mainLayout = qobject_cast<QVBoxLayout *>(layout()))
            mainLayout->setContentsMargins(compact ? 12 : 20, compact ? 10 : 14,
                                           compact ? 12 : 20, compact ? 12 : 16);
        m_tree->setMinimumWidth(compact ? 210 : 270);
        m_tree->setMaximumWidth(compact ? 250 : 430);
        m_splitter->setSizes(compact ? QList<int>({ 225, 535 })
                                     : QList<int>({ 340, 660 }));

        updateAppearance();
    }
    if (narrow != m_narrowLayout) {
        m_narrowLayout = narrow;
        rebuildFilterLayout();

        for (auto *badge : { m_statusBadge, m_architectureBadge })
            m_badgeLayout->removeWidget(badge);
        m_badgeLayout->addWidget(m_statusBadge, 0, 0);
        m_badgeLayout->addWidget(m_architectureBadge, 0, 1);
    }
    m_machineIllustration->setVisible(!m_selectedProductId.isEmpty() && width() >= 900);
}

void BluMachCollectionWidget::openTechnicalLink(const QUrl &url)
{
    if (url.scheme() != QStringLiteral("blumach-doc")) {
        QDesktopServices::openUrl(url);
        return;
    }
    QString documentName = url.path();
    if (documentName.isEmpty())
        documentName = url.toString().section(':', 1);
    if (documentName.startsWith('/'))
        documentName.remove(0, 1);
    documentName = QUrl::fromPercentEncoding(documentName.toUtf8());
    if (documentName.isEmpty() || QFileInfo(documentName).fileName() != documentName || documentName.contains(QStringLiteral("..")))
        return;
    const QString documentPath = QCoreApplication::applicationDirPath()
                               + QStringLiteral("/catalog/documents/") + documentName;
    if (QFileInfo(documentPath).isFile())
        QDesktopServices::openUrl(QUrl::fromLocalFile(documentPath));
}

void BluMachCollectionWidget::reloadLanguage()
{
    m_catalog.reloadLocale();
    const QString selected = m_selectedProductId;
    const QString selectedStatus = m_statusFilter->currentData().toString();
    /* The heading leads back to the cover. */
    m_heading->setText(QStringLiteral("<a href=\"home\" style=\"color: %1; text-decoration: none;\">%2</a>")
                           .arg(QApplication::palette().color(QPalette::WindowText).name(),
                                m_catalog.text(QStringLiteral("collection.title")).toHtmlEscaped()));
    m_intro->setText(m_catalog.text(QStringLiteral("collection.intro")));
    m_search->setPlaceholderText(m_catalog.text(QStringLiteral("collection.search")));
    m_search->setAccessibleName(m_catalog.text(QStringLiteral("collection.search_accessible")));
    m_resultsLabel->setAccessibleName(m_catalog.text(QStringLiteral("collection.results")));
    m_tree->setAccessibleName(m_catalog.text(QStringLiteral("collection.catalogue")));
    m_infoTabs->setAccessibleName(m_catalog.text(QStringLiteral("collection.information")));
    m_clearFiltersButton->setText(m_catalog.text(QStringLiteral("filter.clear_all")));
    m_clearFiltersButton->setToolTip(m_catalog.text(QStringLiteral("filter.clear_all")));
    m_clearFiltersButton->setAccessibleName(m_catalog.text(QStringLiteral("filter.clear_all")));
    m_infoTabs->setTabText(0, m_catalog.text(QStringLiteral("technical.ui.overview")));
    m_infoTabs->setTabText(1, m_catalog.text(QStringLiteral("technical.ui.research")));
    m_infoTabs->setTabText(2, m_catalog.text(QStringLiteral("technical.ui.engineering")));
    m_infoTabs->setTabText(3, m_catalog.text(QStringLiteral("technical.ui.sources")));

    QSet<QString> availableStatuses;
    for (const auto &product : m_catalog.products())
        availableStatuses.insert(product.status);
    const QSignalBlocker blocker(m_statusFilter);
    m_statusFilter->clear();
    m_statusFilter->addItem(m_catalog.text(QStringLiteral("collection.all_states")), QString());
    m_statusFilter->addItem(m_catalog.text(QStringLiteral("collection.hide_research")), QString::fromLatin1(HideResearchFilter));
    for (const auto &status : { QStringLiteral("validated"), QStringLiteral("partial"), QStringLiteral("experimental"), QStringLiteral("research"), QStringLiteral("not_bootable") }) {
        if (availableStatuses.contains(status))
            m_statusFilter->addItem(m_catalog.statusText(status), status);
    }
    const int statusIndex = m_statusFilter->findData(selectedStatus);
    m_statusFilter->setCurrentIndex(statusIndex >= 0 ? statusIndex : 0);
    rebuildFacetFilters();
    rebuildFilterLayout();
    updateAdvancedFiltersButton();
    rebuildTree();
    applyFilter();
    if (!selected.isEmpty()) {
        for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
            if ((*iterator)->data(0, IdRole).toString() == selected && !(*iterator)->isHidden()) {
                m_tree->setCurrentItem(*iterator);
                break;
            }
        }
    }
}

void
BluMachCollectionWidget::reloadSkin()
{
    m_skin.loadConfigured();
    const QString selected = m_selectedProductId;
    rebuildTree();
    applyFilter();
    if (!selected.isEmpty()) {
        for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
            if ((*iterator)->data(0, IdRole).toString() == selected && !(*iterator)->isHidden()) {
                m_tree->setCurrentItem(*iterator);
                break;
            }
        }
    }
}

void BluMachCollectionWidget::rebuildFacetFilters()
{
    for (auto it = m_facetFilters.cbegin(); it != m_facetFilters.cend(); ++it) {
        m_facetSelections.insert(it.key(), it.value()->currentData().toString());
        delete it.value();
    }
    m_facetFilters.clear();

    for (const auto &facet : m_catalog.filterFacets()) {
        auto *filter = new QComboBox(this);
        const QString facetLabel = m_catalog.facetLabel(facet.id);
        filter->setMinimumWidth(140);
        filter->setPlaceholderText(facetLabel);
        filter->setToolTip(facetLabel);
        filter->setAccessibleName(facetLabel);
        filter->addItem(m_catalog.text(QStringLiteral("filter.any")), QString());
        for (const auto &value : facet.values)
            filter->addItem(m_catalog.facetValueText(facet.id, value.id), value.id);
        const QString selection = m_facetSelections.value(facet.id);
        filter->setCurrentIndex(selection.isEmpty() ? -1 : filter->findData(selection));
        connect(filter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { applyFilter(); });
        m_facetFilters.insert(facet.id, filter);
    }
}

void BluMachCollectionWidget::rebuildFilterLayout()
{
    while (m_filterLayout->count())
        delete m_filterLayout->takeAt(0);
    while (m_advancedFiltersLayout->count())
        delete m_advancedFiltersLayout->takeAt(0);

    const int filterColumns = m_narrowLayout ? 2 : 3;
    QWidget *previousFilter = m_statusFilter;
    QWidget::setTabOrder(m_clearFiltersButton, previousFilter);
    m_advancedFiltersLayout->addWidget(m_statusFilter, 0, 0);
    int advancedRow = 0;
    int advancedColumn = 1;
    for (const auto &facet : m_catalog.filterFacets()) {
        if (!m_facetFilters.contains(facet.id))
            continue;
        auto *filter = m_facetFilters.value(facet.id);
        m_advancedFiltersLayout->addWidget(filter, advancedRow, advancedColumn++);
        QWidget::setTabOrder(previousFilter, filter);
        previousFilter = filter;
        if (advancedColumn == filterColumns) {
            advancedColumn = 0;
            ++advancedRow;
        }
    }
    QWidget::setTabOrder(previousFilter, m_tree);
    QWidget::setTabOrder(m_tree, m_infoTabs);
    for (int index = 0; index < 3; ++index)
        m_advancedFiltersLayout->setColumnStretch(index, index < filterColumns ? 1 : 0);
    for (int index = 0; index < 4; ++index)
        m_filterLayout->setColumnStretch(index, 0);

    if (m_narrowLayout) {
        m_filterLayout->addWidget(m_search, 0, 0, 1, 3);
        m_filterLayout->addWidget(m_advancedFiltersButton, 1, 0);
        m_filterLayout->addWidget(m_clearFiltersButton, 1, 1);
        m_filterLayout->addWidget(m_resultsLabel, 1, 2);
        m_filterLayout->addWidget(m_advancedFiltersPanel, 2, 0, 1, 3);
        m_filterLayout->setColumnStretch(0, 1);
        m_filterLayout->setColumnStretch(1, 1);
        return;
    }

    m_filterLayout->addWidget(m_search, 0, 0);
    m_filterLayout->addWidget(m_advancedFiltersButton, 0, 1);
    m_filterLayout->addWidget(m_clearFiltersButton, 0, 2);
    m_filterLayout->addWidget(m_resultsLabel, 0, 3);
    m_filterLayout->addWidget(m_advancedFiltersPanel, 1, 0, 1, 4);
    m_filterLayout->setColumnStretch(0, 1);
}

void BluMachCollectionWidget::updateAdvancedFiltersButton()
{
    int activeFilters = m_statusFilter->currentData().toString().isEmpty() ? 0 : 1;
    for (const auto *filter : m_facetFilters)
        activeFilters += !filter->currentData().toString().isEmpty();

    const QString label = m_catalog.text(QStringLiteral("filter.advanced"));
    m_advancedFiltersButton->setText(activeFilters == 0
                                         ? label
                                         : QStringLiteral("%1 (%2)").arg(label).arg(activeFilters));
    m_advancedFiltersButton->setToolTip(label);
    m_advancedFiltersButton->setAccessibleName(label);
    m_clearFiltersButton->setVisible(activeFilters > 0 || !m_search->text().trimmed().isEmpty());
}

void BluMachCollectionWidget::clearFilters()
{
    const QSignalBlocker searchBlocker(m_search);
    const QSignalBlocker statusBlocker(m_statusFilter);
    m_search->clear();
    m_statusFilter->setCurrentIndex(0);
    for (auto *filter : m_facetFilters) {
        const QSignalBlocker blocker(filter);
        filter->setCurrentIndex(-1);
    }
    applyFilter();
    m_search->setFocus();
}

QSet<QString> BluMachCollectionWidget::expandedTreeIds() const
{
    QSet<QString> ids;
    for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
        if ((*iterator)->isExpanded() && (*iterator)->data(0, TypeRole).toInt() != ProductItem)
            ids.insert((*iterator)->data(0, IdRole).toString());
    }
    return ids;
}

void BluMachCollectionWidget::restoreTreeExpansion(const QSet<QString> &expandedIds)
{
    m_restoringUiState = true;
    for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
        if ((*iterator)->data(0, TypeRole).toInt() != ProductItem)
            (*iterator)->setExpanded(expandedIds.contains((*iterator)->data(0, IdRole).toString()));
    }
    m_restoringUiState = false;
}

void BluMachCollectionWidget::loadUiState()
{
    const VMManagerConfig config(VMManagerConfig::ConfigType::General);
    m_selectedProductId = config.getStringValue(QStringLiteral("blumach_catalog_selected_product"));
    m_uiStateSelectedId = m_selectedProductId;
    const QString expandedValue = config.getStringValue(QStringLiteral("blumach_catalog_expanded_nodes"));
    m_hasSavedTreeState = !expandedValue.isEmpty();
    const auto expanded = expandedValue.split('|', Qt::SkipEmptyParts);
    m_savedExpandedIds = QSet<QString>(expanded.cbegin(), expanded.cend());
    m_savedExpandedIds.remove(QStringLiteral("-"));
    bool widthOk = false;
    const int treeWidth = config.getStringValue(QStringLiteral("blumach_catalog_tree_width")).toInt(&widthOk);
    if (widthOk && treeWidth >= m_tree->minimumWidth() && treeWidth <= m_tree->maximumWidth())
        m_splitter->setSizes({ treeWidth, qMax(1, width() - treeWidth) });
}

void BluMachCollectionWidget::saveUiState()
{
    if (m_restoringUiState || m_rebuildingTree)
        return;
    /* The cover selects nothing; the last sheet stays remembered for those who open on it. */
    if (!m_selectedProductId.isEmpty())
        m_uiStateSelectedId = m_selectedProductId;
    m_savedExpandedIds = m_filterRevealActive ? m_expandedBeforeFilter : expandedTreeIds();
    m_hasSavedTreeState = true;
    m_uiStateTreeWidth = m_splitter->sizes().value(0);
    m_uiStateSaveTimer.start();
}

void BluMachCollectionWidget::writeUiState()
{
    // Only the most recent snapshot needs to follow a write that is already running.
    m_uiStateWriter.clear();
    m_uiStateWriter.start([selectedId = m_uiStateSelectedId, expandedIds = m_savedExpandedIds,
                           treeWidth = m_uiStateTreeWidth] {
        QStringList expanded(expandedIds.cbegin(), expandedIds.cend());
        expanded.sort();
        const VMManagerConfig config(VMManagerConfig::ConfigType::General);
        config.setStringValue(QStringLiteral("blumach_catalog_selected_product"), selectedId);
        config.setStringValue(QStringLiteral("blumach_catalog_expanded_nodes"),
                              expanded.isEmpty() ? QStringLiteral("-") : expanded.join('|'));
        if (treeWidth > 0)
            config.setStringValue(QStringLiteral("blumach_catalog_tree_width"), QString::number(treeWidth));
        config.sync();
    });
}

void BluMachCollectionWidget::finishSavingUiState()
{
    if (m_uiStateSaveTimer.isActive()) {
        m_uiStateSaveTimer.stop();
        writeUiState();
    }
    m_uiStateWriter.waitForDone();
}

void BluMachCollectionWidget::rebuildTree()
{
    m_rebuildingTree = true;
    m_tree->clear();
    int manufacturerIndex = 0;
    for (const auto &manufacturer : m_catalog.manufacturers()) {
        auto *manufacturerItem = new QTreeWidgetItem(m_tree, { manufacturer.name });
        manufacturerItem->setData(0, IdRole, manufacturer.id);
        manufacturerItem->setData(0, TypeRole, ManufacturerItem);
        auto mark = m_skin.manufacturerMark(manufacturer.id);
        if (BluMachCatalogSkin::manufacturerMarksEnabled() && mark.imagePath.isEmpty())
            mark = { manufacturer.brandMarkResource, manufacturer.brandMarkBackground };
        manufacturerItem->setData(0, BrandMarkRole, mark.imagePath);
        manufacturerItem->setData(0, BrandMarkBackgroundRole, mark.background);
        manufacturerItem->setExpanded(manufacturerIndex == 0);
        int manufacturerCount = 0;
        int familyIndex = 0;
        /* Sub-families (parent_family_id set) are nested under their parent
           family node, after the parent's own products. */
        std::function<int(QTreeWidgetItem *, const BluMachFamily &, bool)> addFamily;
        addFamily = [&](QTreeWidgetItem *parentItem, const BluMachFamily &family, bool expand) -> int {
            auto *familyItem = new QTreeWidgetItem(parentItem, { family.name });
            familyItem->setData(0, IdRole, family.id);
            familyItem->setData(0, TypeRole, FamilyItem);
            familyItem->setExpanded(expand);
            int familyCount = 0;
            QHash<QString, QTreeWidgetItem *> variantParents;
            for (const auto &group : m_catalog.variantGroups()) {
                if (group.familyId != family.id)
                    continue;
                QTreeWidgetItem *groupItem = nullptr;
                for (const auto &id : group.variants) {
                    if (!m_catalog.product(id))
                        continue;
                    if (!groupItem) {
                        groupItem = new QTreeWidgetItem(familyItem, { group.name });
                        groupItem->setData(0, IdRole, group.id);
                        groupItem->setData(0, TypeRole, VariantGroupItem);
                    }
                    variantParents.insert(id, groupItem);
                }
            }
            for (const auto &product : m_catalog.products()) {
                if (product.familyId != family.id)
                    continue;
                auto *productItem = new QTreeWidgetItem(variantParents.value(product.id, familyItem), { product.name });
                productItem->setData(0, IdRole, product.id);
                productItem->setData(0, TypeRole, ProductItem);
                productItem->setData(0, PeriodRole, m_catalog.periodText(product));
                productItem->setData(0, StatusRole, product.status);
                const auto debug = debugEntry(product);
                const auto label = debugEntryLabel(m_catalog, debug);
                productItem->setData(0, DebugEntryRole, static_cast<int>(debug));
                productItem->setData(0, Qt::AccessibleDescriptionRole, label);
                productItem->setData(0, FamilyRole, product.familyId);
                const auto formFactors = product.facets.value(QStringLiteral("form_factor")).toArray();
                productItem->setData(0, FormFactorRole,
                                     formFactors.isEmpty() ? QString() : formFactors.at(0).toString());
                if (const auto *platform = m_catalog.platform(product.platformId))
                    productItem->setData(0, ArchitectureRole, platform->architecture);
                else
                    productItem->setData(0, ArchitectureRole, m_catalog.text(QStringLiteral("collection.unpreserved")));
                QStringList tooltip{ product.name, m_catalog.text(product.summaryKey) };
                if (!label.isEmpty())
                    tooltip.append(label);
                productItem->setToolTip(0, tooltip.join('\n'));
                ++familyCount;
            }
            for (const auto &child : m_catalog.families()) {
                if (child.parentFamilyId == family.id && child.id != family.id)
                    familyCount += addFamily(familyItem, child, false);
            }
            familyItem->setData(0, CountRole, familyCount);
            return familyCount;
        };
        for (const auto &family : m_catalog.families()) {
            if (family.manufacturerId != manufacturer.id || !family.parentFamilyId.isEmpty())
                continue;
            manufacturerCount += addFamily(manufacturerItem, family,
                                           manufacturerIndex == 0 && familyIndex == 0);
            ++familyIndex;
        }
        manufacturerItem->setData(0, CountRole, manufacturerCount);
        ++manufacturerIndex;
    }
    if (m_hasSavedTreeState)
        restoreTreeExpansion(m_savedExpandedIds);
    bool restoredSelection = false;
    for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
        const int type = (*iterator)->data(0, TypeRole).toInt();
        if (type == ProductItem || type == VariantGroupItem) {
            if ((*iterator)->data(0, IdRole).toString() == m_selectedProductId) {
                m_tree->setCurrentItem(*iterator);
                restoredSelection = true;
                break;
            }
        }
    }
    if (!restoredSelection) {
        for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
            if ((*iterator)->data(0, TypeRole).toInt() == ProductItem) {
                m_tree->setCurrentItem(*iterator);
                break;
            }
        }
    }
    m_rebuildingTree = false;
}

bool BluMachCollectionWidget::matchesFacetFilters(const BluMachProduct &product) const
{
    const auto *destination = m_facetFilters.value(QStringLiteral("test_destinations"));
    if (destination && destination->currentData().toString() == QStringLiteral("blumach")
        && !canCreateProduct(product))
        return false;
    if (product.filterProfiles.isEmpty())
        return matchesFacetFilters(product.facets, {});
    for (const auto &profileValue : product.filterProfiles) {
        const auto profile = profileValue.toObject();
        if (matchesFacetFilters(product.facets, profile.value(QStringLiteral("facets")).toObject()))
            return true;
    }
    return false;
}

bool BluMachCollectionWidget::matchesFacetFilters(const QJsonObject &commonFacets,
                                                   const QJsonObject &profileFacets) const
{
    for (auto it = m_facetFilters.cbegin(); it != m_facetFilters.cend(); ++it) {
        const QString selectedValue = it.value()->currentData().toString();
        if (selectedValue.isEmpty())
            continue;
        bool found = false;
        for (const auto *facets : { &commonFacets, &profileFacets }) {
            for (const auto &value : facets->value(it.key()).toArray()) {
                if (value.toString() == selectedValue) {
                    found = true;
                    break;
                }
            }
            if (found)
                break;
        }
        if (!found)
            return false;
    }
    return true;
}

void BluMachCollectionWidget::fillPlate(const QVector<QPair<QString, QString>> &cells)
{
    while (auto *child = m_plateLayout->takeAt(0)) {
        delete child->widget();
        delete child;
    }
    for (const auto &entry : cells) {
        auto *cell = new QFrame(m_plate);
        cell->setObjectName(QStringLiteral("blumachPlateCell"));
        auto *layout = new QVBoxLayout(cell);
        layout->setContentsMargins(12, 6, 14, 7);
        layout->setSpacing(1);
        auto *key = new QLabel(entry.first.toUpper(), cell);
        key->setObjectName(QStringLiteral("blumachPlateKey"));
        auto *value = new QLabel(entry.second, cell);
        value->setObjectName(QStringLiteral("blumachPlateValue"));
        layout->addWidget(key);
        layout->addWidget(value);
        /* The style sheet sets the fonts, and the widths are measured right away. */
        key->ensurePolished();
        value->ensurePolished();
        m_plateLayout->addWidget(cell, 0, m_plateLayout->count());
    }
    m_plate->setVisible(!cells.isEmpty());
    m_plateColumns = 0;
    arrangePlate();
    /* The text column takes its width once the picture beside it is laid out. */
    QTimer::singleShot(0, this, &BluMachCollectionWidget::arrangePlate);
}

/* Put the cells of the plate in as many rows as the width of the text column asks for. */
void BluMachCollectionWidget::arrangePlate()
{
    QVector<QWidget *> cells;
    for (int index = 0; index < m_plateLayout->count(); index++)
        cells.append(m_plateLayout->itemAt(index)->widget());
    if (cells.isEmpty())
        return;

    /* Cells line up in columns, so a column is as wide as its widest cell. */
    const auto fits = [&cells](int columns, int available) {
        int total = 2;
        for (int column = 0; column < columns; column++) {
            int widest = 0;
            for (int index = column; index < cells.size(); index += columns)
                widest = qMax(widest, cells.at(index)->sizeHint().width());
            total += widest;
        }
        return total <= available;
    };
    const int available = m_title->width() > 0 ? m_title->width() : 520;
    int       columns   = cells.size();
    while (columns > 1 && !fits(columns, available))
        columns--;
    /* Rows of similar length, when they fit: five cells in two rows go three and two. */
    const int rows     = (cells.size() + columns - 1) / columns;
    const int balanced = (cells.size() + rows - 1) / rows;
    if (fits(balanced, available))
        columns = balanced;
    if (columns == m_plateColumns)
        return;
    m_plateColumns = columns;

    for (QWidget *cell : cells)
        m_plateLayout->removeWidget(cell);
    for (int index = 0; index < cells.size(); index++) {
        QWidget *cell = cells.at(index);
        cell->setProperty("last", index % columns == columns - 1 || index == cells.size() - 1);
        cell->setProperty("lower", index >= columns);
        cell->style()->unpolish(cell);
        cell->style()->polish(cell);
        m_plateLayout->addWidget(cell, index / columns, index % columns);
    }
}

void BluMachCollectionWidget::showHome()
{
    m_showHome = true;
    m_selectedProductId.clear();
    if (m_tree->currentItem()) {
        m_tree->clearSelection();
        m_tree->setCurrentItem(nullptr);
    } else
        updateDetails(nullptr);
}

void BluMachCollectionWidget::populateHome()
{
    int                               total    = 0;
    int                               created  = 0;
    int                               pictured = 0;
    QSet<QString>                     makers;
    std::map<int, YearHistogram::Year> years;
    for (const auto &product : m_catalog.products()) {
        if (!product.visible)
            continue;
        const bool creatable = canCreateProduct(product);
        total++;
        created += creatable ? 1 : 0;
        pictured += product.media.value(QStringLiteral("resource")).toString().isEmpty() ? 0 : 1;
        makers.insert(product.manufacturerId);
        if (const int year = firstYear(product.period)) {
            years[year].total++;
            years[year].created += creatable ? 1 : 0;
        }
    }

    m_title->setText(tr("%1 computers documented").arg(total));
    m_subtitle->setText(tr("Cover").toUpper());
    m_summary->clear();
    QVector<QPair<QString, QString>> plate {
        { tr("Ready to create"), QString::number(created) },
        { tr("With a picture"), QString::number(pictured) },
        { tr("Manufacturers"), QString::number(makers.size()) }
    };
    if (!years.empty())
        plate.append({ tr("Years"), QStringLiteral("%1\u2013%2").arg(years.begin()->first).arg(years.rbegin()->first) });
    fillPlate(plate);

    if (!years.empty()) {
        m_overviewLayout->addWidget(makeSectionHeading(tr("Year by year"), m_overviewScroll));
        m_overviewLayout->addWidget(new YearHistogram(years, m_overviewScroll));
    }

    /* Machines of the manager that came from the collection, latest first. */
    char folder[1024] = {};
    plat_get_global_config_dir(folder, sizeof(folder) - 1);
    QSettings manager(QDir::cleanPath(QString::fromUtf8(folder) + QStringLiteral("/vmm.ini")), QSettings::IniFormat);
    QVector<QPair<QString, QString>> used;
    for (const QString &group : manager.childGroups()) {
        const QString id = manager.value(group + QStringLiteral("/blumach_catalog_product_id")).toString();
        if (!id.isEmpty() && m_catalog.product(id))
            used.append({ manager.value(group + QStringLiteral("/timestamp")).toString(), id });
    }
    std::sort(used.begin(), used.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList recent;
    for (const auto &entry : used)
        if (!recent.contains(entry.second) && recent.size() < 6)
            recent.append(entry.second);

    if (!recent.isEmpty()) {
        m_overviewLayout->addWidget(makeSectionHeading(tr("Used lately"), m_overviewScroll));
        auto *cards = new QWidget(m_overviewScroll);
        auto *grid  = new QGridLayout(cards);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(8);
        for (int index = 0; index < recent.size(); index++) {
            const auto *product = m_catalog.product(recent.at(index));
            auto       *card    = new QPushButton(QStringLiteral("%1\n%2").arg(product->name, m_catalog.periodText(*product)), cards);
            card->setObjectName(QStringLiteral("blumachRecent"));
            card->setCursor(Qt::PointingHandCursor);
            const QString id = product->id;
            connect(card, &QPushButton::clicked, this, [this, id] {
                for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
                    if ((*iterator)->data(0, IdRole).toString() == id && (*iterator)->data(0, TypeRole).toInt() == ProductItem) {
                        m_tree->setCurrentItem(*iterator);
                        m_tree->scrollToItem(*iterator);
                        break;
                    }
                }
            });
            grid->addWidget(card, index / 3, index % 3);
        }
        m_overviewLayout->addWidget(cards);
    }

    auto *option = new QCheckBox(tr("Open the collection on this cover"), m_overviewScroll);
    option->setObjectName(QStringLiteral("blumachCoverOption"));
    const VMManagerConfig config(VMManagerConfig::ConfigType::General);
    option->setChecked(config.getStringValue(QStringLiteral("blumach_catalog_open_cover")) != QStringLiteral("0"));
    connect(option, &QCheckBox::toggled, this, [](bool checked) {
        const VMManagerConfig config(VMManagerConfig::ConfigType::General);
        config.setStringValue(QStringLiteral("blumach_catalog_open_cover"), checked ? QStringLiteral("1") : QStringLiteral("0"));
        config.sync();
    });
    m_overviewLayout->addWidget(option);
    m_overviewLayout->addStretch(1);
}

void BluMachCollectionWidget::updateDetails(QTreeWidgetItem *item)
{
    m_selectedProductId.clear();
    m_plate->hide();
    m_statusBadge->hide();
    m_architectureBadge->hide();
    m_warningFrame->hide();
    m_machineIllustration->hide();
    setDetailTabsAvailable(false, false, false);
    clearLayout(m_overviewLayout);
    clearLayout(m_researchLayout);
    clearLayout(m_sourcesLayout);
    m_engineeringView->clear();
    // A new sheet must start at the top, not at the previous model's scroll
    // position (particularly confusing when comparing technical details).
    for (auto *scroll : { m_overviewScroll, m_researchScroll, m_sourcesScroll })
        scroll->verticalScrollBar()->setValue(0);
    if (!item && m_showHome) {
        populateHome();
        emit selectionContextChanged({}, {}, false);
        return;
    }
    if (!item) {
        m_title->setText(m_catalog.text(QStringLiteral("filter.no_results")));
        m_subtitle->setText(m_catalog.text(QStringLiteral("filter.no_results_hint")));
        m_summary->clear();
        m_overviewLayout->addStretch(1);
        emit selectionContextChanged({}, {}, false);
        return;
    }

    const auto id = item->data(0, IdRole).toString();
    const auto type = item->data(0, TypeRole).toInt();
    if (type == ManufacturerItem) {
        if (const auto *manufacturer = m_catalog.manufacturer(id)) {
            m_title->setText(manufacturer->name);
            m_subtitle->setText(m_catalog.text(QStringLiteral("collection.manufacturer")));
            m_summary->setText(m_catalog.text(manufacturer->descriptionKey));
            if (!manufacturer->trademarkNoticeKey.isEmpty()) {
                auto *notice = makeWrappedLabel(m_catalog.text(manufacturer->trademarkNoticeKey), m_overviewScroll);
                notice->setObjectName(QStringLiteral("blumachBrandNotice"));
                m_overviewLayout->addWidget(notice);
            }
            if (!manufacturer->historyKey.isEmpty()) {
                m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("collection.history")), m_overviewScroll));
                m_overviewLayout->addWidget(makeWrappedLabel(m_catalog.text(manufacturer->historyKey), m_overviewScroll));
            }
            if (!manufacturer->historyReferences.isEmpty()) {
                m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("manufacturer.history.references")), m_overviewScroll));
                for (const auto &reference : manufacturer->historyReferences) {
                    auto *label = makeWrappedLabel({}, m_overviewScroll);
                    label->setTextFormat(Qt::RichText);
                    label->setTextInteractionFlags(Qt::TextBrowserInteraction);
                    label->setText(QStringLiteral("%1 — <a href=\"%2\">%3</a>")
                                       .arg(reference.publisher.toHtmlEscaped(), reference.url.toHtmlEscaped(), reference.title.toHtmlEscaped()));
                    connect(label, &QLabel::linkActivated, this, [this](const QString &url) {
                        openTechnicalLink(QUrl(url));
                    });
                    m_overviewLayout->addWidget(label);
                }
            } else if (!manufacturer->historySourceUrl.isEmpty()) {
                auto *source = new QToolButton(m_overviewScroll);
                source->setText(m_catalog.text(QStringLiteral("manufacturer.history.source")));
                source->setAutoRaise(true);
                connect(source, &QToolButton::clicked, this, [this, manufacturer] {
                    openTechnicalLink(QUrl(manufacturer->historySourceUrl));
                });
                m_overviewLayout->addWidget(source, 0, Qt::AlignLeft);
            }
        }
        m_overviewLayout->addStretch(1);
        emit selectionContextChanged({}, {}, false);
        return;
    }
    if (type == VariantGroupItem) {
        m_selectedProductId = id;
        saveUiState();
        populateVariantGroup(item);
        emit selectionContextChanged({}, {}, false);
        return;
    }
    if (type == FamilyItem) {
        if (const auto *family = m_catalog.family(id)) {
            m_title->setText(family->name);
            m_subtitle->setText(m_catalog.text(QStringLiteral("collection.family")));
            m_summary->setText(m_catalog.text(family->descriptionKey));
            if (!family->comparisonTable.isEmpty()) {
                const auto &table = family->comparisonTable;
                m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(table.value(QStringLiteral("title_key")).toString()), m_overviewScroll));
                m_overviewLayout->addWidget(new FamilyComparisonTable(table, m_catalog, m_overviewScroll));
                m_overviewLayout->addWidget(makeWrappedLabel(m_catalog.text(table.value(QStringLiteral("note_key")).toString()), m_overviewScroll));
            }
            if (!family->historyKey.isEmpty()) {
                m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("collection.history")), m_overviewScroll));
                auto *history = makeWrappedLabel(m_catalog.text(family->historyKey), m_overviewScroll);
                history->setObjectName(QStringLiteral("blumachFamilyHistory"));
                m_overviewLayout->addWidget(history);
            }
            if (!family->historyReferences.isEmpty()) {
                m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("manufacturer.history.references")), m_overviewScroll));
                for (const auto &reference : family->historyReferences) {
                    auto *label = makeWrappedLabel({}, m_overviewScroll);
                    label->setObjectName(QStringLiteral("blumachFamilyReference"));
                    label->setTextFormat(Qt::RichText);
                    label->setTextInteractionFlags(Qt::TextBrowserInteraction);
                    label->setText(QStringLiteral("%1 — <a href=\"%2\">%3</a>")
                                       .arg(reference.publisher.toHtmlEscaped(), reference.url.toHtmlEscaped(), reference.title.toHtmlEscaped()));
                    connect(label, &QLabel::linkActivated, this, [this](const QString &url) {
                        openTechnicalLink(QUrl(url));
                    });
                    m_overviewLayout->addWidget(label);
                }
            }
        }
        m_overviewLayout->addStretch(1);
        emit selectionContextChanged({}, {}, false);
        return;
    }

    const auto *product = m_catalog.product(id);
    if (!product) {
        emit selectionContextChanged({}, {}, false);
        return;
    }
    m_selectedProductId = product->id;
    saveUiState();
    m_title->setText(product->name);
    {
        const auto *maker  = m_catalog.manufacturer(product->manufacturerId);
        const auto *family = m_catalog.family(product->familyId);
        QStringList trail;
        if (maker)
            trail.append(maker->name);
        if (family)
            trail.append(family->name);
        m_subtitle->setText(trail.join(QStringLiteral("  /  ")).toUpper());
    }
    m_summary->setText(m_catalog.text(product->summaryKey));
    const auto debug = debugEntry(*product);
    const auto label = debugEntryLabel(m_catalog, debug);

    QVector<QPair<QString, QString>> plate;
    const QString period = m_catalog.periodText(*product);
    if (!period.isEmpty())
        plate.append({ tr("Year"), period });
    for (const char *facet : { "form_factor", "cpu_generation", "video" }) {
        const QString id = QString::fromLatin1(facet);
        QStringList   values;
        for (const auto &value : product->facets.value(id).toArray())
            values.append(m_catalog.facetValueText(id, value.toString()));
        if (!values.isEmpty())
            plate.append({ m_catalog.facetLabel(id), values.join(QStringLiteral(", ")) });
    }
    plate.append({ tr("Status"), label.isEmpty() ? m_catalog.statusText(product->status) : label });
    fillPlate(plate);
    const auto formFactors = product->facets.value(QStringLiteral("form_factor")).toArray();
    const QString formFactor = formFactors.isEmpty() ? QStringLiteral("desktop")
                                                     : formFactors.at(0).toString();
    const QString genericLabel = m_catalog.text(QStringLiteral("media.kind.generic_form_factor"))
                                     .arg(m_catalog.facetValueText(QStringLiteral("form_factor"), formFactor));
    const QString mediaLabel = product->media.isEmpty()
                                 ? genericLabel
                                 : m_catalog.text(product->media.value(QStringLiteral("label_key")).toString());
    QString mediaCredit;
    const QString mediaAuthor = product->media.value(QStringLiteral("credit")).toString();
    if (!mediaAuthor.isEmpty()) {
        const QString license = product->media.value(QStringLiteral("license")).toString();
        mediaCredit = m_catalog.text(QStringLiteral("media.credit"))
                          .arg(mediaAuthor,
                               license == QStringLiteral("public-domain")
                                   ? m_catalog.text(QStringLiteral("media.license.public_domain"))
                                   : license);
    }
    static_cast<MachineIllustration *>(m_machineIllustration)
        ->setProduct(product->name, formFactor, genericLabel, product->media, mediaLabel, mediaCredit);
    updateResponsiveLayout();
    populateOverview(*product);
    bool hasResearch = false;
    bool hasSources = false;
    for (const auto &sectionValue : product->technical) {
        if (isSourceSection(sectionValue.toObject()))
            hasSources = true;
        else
            hasResearch = true;
    }
    if (hasResearch)
        populateTechnicalPage(*product, false);
    const bool hasEngineering =
        !product->implementation.value(QStringLiteral("document")).toString().isEmpty();
    if (hasEngineering)
        populateEngineeringPage(*product);
    if (hasSources)
        populateTechnicalPage(*product, true);
    setDetailTabsAvailable(hasResearch, hasEngineering, hasSources);
    emit selectionContextChanged(product->id, product->name, canCreateProduct(*product));
}

void BluMachCollectionWidget::populateVariantGroup(QTreeWidgetItem *item)
{
    const auto *group = m_catalog.variantGroup(item->data(0, IdRole).toString());
    if (!group)
        return;
    m_title->setText(item->text(0));
    m_subtitle->setText(m_catalog.text(QStringLiteral("collection.family")));
    m_summary->setText(m_catalog.text(group->summaryKey));
    m_overviewLayout->addWidget(makeSectionHeading(
        m_catalog.text(QStringLiteral("technical.label.commercial_configurations")), m_overviewScroll));

    auto *frame = new QFrame(m_overviewScroll);
    frame->setObjectName(QStringLiteral("blumachDetailSection"));
    auto *grid = new QGridLayout(frame);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setColumnStretch(1, 1);
    for (int row = 0; row < item->childCount(); ++row) {
        auto *variant = item->child(row);
        const auto *product = m_catalog.product(variant->data(0, IdRole).toString());
        if (!product || variant->isHidden())
            continue;
        auto *button = new QToolButton(frame);
        button->setObjectName(QStringLiteral("blumachFactoryVariant"));
        button->setText(product->name);
        button->setAutoRaise(true);
        connect(button, &QToolButton::clicked, this, [this, variantId = product->id] {
            for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
                auto *target = *it;
                if (target->data(0, IdRole).toString() != variantId)
                    continue;
                if (target->isHidden() || target->parent()->isHidden())
                    break;
                target->parent()->setExpanded(true);
                m_tree->setCurrentItem(target);
                m_tree->scrollToItem(target);
                break;
            }
        }, Qt::QueuedConnection);
        grid->addWidget(button, row, 0, Qt::AlignLeft);
        grid->addWidget(makeWrappedLabel(jsonValueText(product->hardware.value(QStringLiteral("cpu"))),
                                        frame), row, 1);
    }
    m_overviewLayout->addWidget(frame);

    if (!group->upgradesKey.isEmpty()) {
        m_overviewLayout->addWidget(makeSectionHeading(
            m_catalog.text(QStringLiteral("collection.variants.upgrades")), m_overviewScroll));
        auto *upgrades = makeWrappedLabel(m_catalog.text(group->upgradesKey), m_overviewScroll);
        upgrades->setObjectName(QStringLiteral("blumachVariantUpgrades"));
        m_overviewLayout->addWidget(upgrades);
    }
    if (!group->firmwareKey.isEmpty()) {
        m_overviewLayout->addWidget(makeSectionHeading(
            m_catalog.text(QStringLiteral("technical.section.firmware")), m_overviewScroll));
        m_overviewLayout->addWidget(makeWrappedLabel(m_catalog.text(group->firmwareKey),
                                                    m_overviewScroll));
    }
    auto *source = new QToolButton(m_overviewScroll);
    source->setText(m_catalog.text(QStringLiteral("technical.label.manual")));
    source->setAutoRaise(true);
    connect(source, &QToolButton::clicked, this, [this, url = group->sourceUrl] {
        openTechnicalLink(QUrl(url));
    });
    m_overviewLayout->addWidget(source, 0, Qt::AlignLeft);
    m_overviewLayout->addStretch(1);
}

void BluMachCollectionWidget::populateOverview(const BluMachProduct &product)
{
    clearLayout(m_overviewLayout);
    if (!product.warningKey.isEmpty()) {
        auto *warning = new QFrame(m_overviewScroll);
        warning->setObjectName(QStringLiteral("blumachWarning"));
        auto *warningLayout = new QHBoxLayout(warning);
        warningLayout->setContentsMargins(12, 9, 12, 9);
        auto *text = makeWrappedLabel(m_catalog.text(product.warningKey), warning);
        text->setObjectName(QStringLiteral("blumachWarningText"));
        warningLayout->addWidget(text);
        m_overviewLayout->addWidget(warning);
    }
    m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("collection.history")), m_overviewScroll));
    m_overviewLayout->addWidget(makeWrappedLabel(m_catalog.text(product.historyKey), m_overviewScroll));
    m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("collection.hardware")), m_overviewScroll));
    auto *hardwareFrame = new QFrame(m_overviewScroll);
    hardwareFrame->setObjectName(QStringLiteral("blumachDetailSection"));
    auto *hardwareGrid = new QGridLayout(hardwareFrame);
    hardwareGrid->setContentsMargins(14, 12, 14, 12);
    hardwareGrid->setHorizontalSpacing(18);
    hardwareGrid->setVerticalSpacing(8);
    int row = 0;
    for (auto it = product.hardware.constBegin(); it != product.hardware.constEnd(); ++it) {
        auto *name = new QLabel(m_catalog.text(QStringLiteral("hardware.%1").arg(it.key())), hardwareFrame);
        name->setObjectName(QStringLiteral("blumachFieldName"));
        hardwareGrid->addWidget(name, row, 0, Qt::AlignTop);
        hardwareGrid->addWidget(makeWrappedLabel(jsonValueText(it.value()), hardwareFrame), row, 1);
        ++row;
    }
    hardwareGrid->setColumnStretch(1, 1);
    m_overviewLayout->addWidget(hardwareFrame);
    if (!product.facets.isEmpty()) {
        m_overviewLayout->addWidget(makeSectionHeading(m_catalog.text(QStringLiteral("filter.classification")), m_overviewScroll));
        auto *facetFrame = new QFrame(m_overviewScroll);
        facetFrame->setObjectName(QStringLiteral("blumachDetailSection"));
        auto *facetGrid = new QGridLayout(facetFrame);
        facetGrid->setContentsMargins(14, 12, 14, 12);
        facetGrid->setHorizontalSpacing(18);
        facetGrid->setVerticalSpacing(8);
        int row = 0;
        for (const auto &facet : m_catalog.filterFacets()) {
            const auto values = product.facets.value(facet.id).toArray();
            if (values.isEmpty())
                continue;
            QStringList labels;
            for (const auto &value : values)
                labels.append(m_catalog.facetValueText(facet.id, value.toString()));
            auto *name = new QLabel(m_catalog.facetLabel(facet.id), facetFrame);
            name->setObjectName(QStringLiteral("blumachFieldName"));
            facetGrid->addWidget(name, row, 0, Qt::AlignTop);
            facetGrid->addWidget(makeWrappedLabel(labels.join(QStringLiteral(", ")), facetFrame), row, 1);
            ++row;
        }
        facetGrid->setColumnStretch(1, 1);
        m_overviewLayout->addWidget(facetFrame);
    }
    m_overviewLayout->addStretch(1);
}

void BluMachCollectionWidget::populateTechnicalPage(const BluMachProduct &product, const bool sourcesPage)
{
    auto *targetLayout = sourcesPage ? m_sourcesLayout : m_researchLayout;
    auto *targetScroll = sourcesPage ? m_sourcesScroll : m_researchScroll;
    clearLayout(targetLayout);
    for (const auto &sectionValue : product.technical) {
        const auto section = sectionValue.toObject();
        if (isSourceSection(section) != sourcesPage)
            continue;
        auto *sectionFrame = new QFrame(targetScroll);
        sectionFrame->setObjectName(QStringLiteral("blumachDetailSection"));
        auto *sectionLayout = new QVBoxLayout(sectionFrame);
        sectionLayout->setContentsMargins(14, 12, 14, 12);
        sectionLayout->setSpacing(8);
        sectionLayout->addWidget(makeSectionHeading(m_catalog.text(section.value(QStringLiteral("title_key")).toString()), sectionFrame));
        const QString evidenceKey = section.value(QStringLiteral("evidence_key")).toString();
        if (!evidenceKey.isEmpty()) {
            auto *evidence = makeWrappedLabel(m_catalog.text(QStringLiteral("collection.evidence")).arg(m_catalog.text(evidenceKey)), sectionFrame);
            evidence->setObjectName(QStringLiteral("blumachEvidence"));
            sectionLayout->addWidget(evidence);
        }
        const QString descriptionKey = section.value(QStringLiteral("description_key")).toString();
        if (!descriptionKey.isEmpty())
            sectionLayout->addWidget(makeWrappedLabel(m_catalog.text(descriptionKey), sectionFrame));
        auto *entries = new QGridLayout();
        entries->setHorizontalSpacing(18);
        entries->setVerticalSpacing(8);
        int row = 0;
        for (const auto &entryValue : section.value(QStringLiteral("entries")).toArray()) {
            const auto entry = entryValue.toObject();
            auto *name = new QLabel(m_catalog.text(entry.value(QStringLiteral("label_key")).toString()), sectionFrame);
            name->setObjectName(QStringLiteral("blumachFieldName"));
            entries->addWidget(name, row, 0, Qt::AlignTop);
            const QString value = m_catalog.text(entry.value(QStringLiteral("value_key")).toString());
            const QString url = entry.value(QStringLiteral("url")).toString();
            const QString document = entry.value(QStringLiteral("document")).toString();
            if (!url.isEmpty() || !document.isEmpty()) {
                auto *link = makeWrappedLabel({}, sectionFrame);
                link->setTextFormat(Qt::RichText);
                link->setTextInteractionFlags(Qt::TextBrowserInteraction);
                link->setCursor(Qt::PointingHandCursor);
                const QUrl target = document.isEmpty()
                                      ? QUrl(url)
                                      : QUrl(QStringLiteral("blumach-doc:%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(document))));
                link->setText(QStringLiteral("<a href=\"%1\">%2</a>")
                                  .arg(target.toString().toHtmlEscaped(), value.toHtmlEscaped()));
                connect(link, &QLabel::linkActivated, this, [this, target] { openTechnicalLink(target); });
                entries->addWidget(link, row, 1);
            } else {
                entries->addWidget(makeWrappedLabel(value, sectionFrame), row, 1);
            }
            ++row;
        }
        entries->setColumnStretch(1, 1);
        sectionLayout->addLayout(entries);
        targetLayout->addWidget(sectionFrame);
    }
    targetLayout->addStretch(1);
}

void BluMachCollectionWidget::populateEngineeringPage(const BluMachProduct &product)
{
    const QString document = product.implementation.value(QStringLiteral("document")).toString();
    QFile file(QStringLiteral(":/blumach/catalog/documents/%1").arg(document));
    if (!file.open(QIODevice::ReadOnly)) {
        m_engineeringView->setPlainText(m_catalog.text(QStringLiteral("technical.ui.preparing")));
        return;
    }

    QString introduction = m_catalog.text(QStringLiteral("technical.ui.engineering_intro"));
    const QString language = product.implementation.value(QStringLiteral("language")).toString();
    if (!language.isEmpty() && language != m_catalog.localeCode())
        introduction += QStringLiteral("\n\n")
                      + m_catalog.text(QStringLiteral("technical.ui.engineering_language"));

    const QString markdown = QStringLiteral("> %1\n\n%2")
                                 .arg(introduction.replace(QStringLiteral("\n\n"), QStringLiteral("\n> \n> ")),
                                      QString::fromUtf8(file.readAll()));
    m_engineeringView->document()->setBaseUrl(
        QUrl(QStringLiteral("https://github.com/BluMach/BluMach/blob/master/doc/machines/")));
    m_engineeringView->setMarkdown(markdown);
    m_engineeringView->moveCursor(QTextCursor::Start);
}

void BluMachCollectionWidget::setDetailTabsAvailable(const bool researchAvailable,
                                                     const bool engineeringAvailable,
                                                     const bool sourcesAvailable)
{
    if ((!researchAvailable && m_infoTabs->currentIndex() == 1)
        || (!engineeringAvailable && m_infoTabs->currentIndex() == 2)
        || (!sourcesAvailable && m_infoTabs->currentIndex() == 3))
        m_infoTabs->setCurrentIndex(0);
    m_infoTabs->setTabVisible(1, researchAvailable);
    m_infoTabs->setTabVisible(2, engineeringAvailable);
    m_infoTabs->setTabVisible(3, sourcesAvailable);
    m_infoTabs->tabBar()->setVisible(researchAvailable || engineeringAvailable || sourcesAvailable);
}

void BluMachCollectionWidget::clearLayout(QLayout *layout)
{
    while (auto *item = layout->takeAt(0)) {
        if (item->layout())
            clearLayout(item->layout());
        delete item->widget();
        delete item;
    }
}

bool BluMachCollectionWidget::isSourceSection(const QJsonObject &section) const
{
    const auto key = section.value(QStringLiteral("title_key")).toString();
    return key == QStringLiteral("technical.section.sources")
        || key == QStringLiteral("technical.section.research_material");
}

bool BluMachCollectionWidget::canCreateProduct(const BluMachProduct &product) const
{
    const auto *platform = m_catalog.platform(product.platformId);
    return product.hasEmulation
        && product.status != QStringLiteral("research")
        && product.status != QStringLiteral("not_bootable")
        && platform != nullptr
        && platform->hasMachineProfile()
        // A CoreMach machine needs a build that runs its system.
        && (!platform->isCoreMach() || CoreMachBridge::findSystem(platform->coremachSystemId));
}

void BluMachCollectionWidget::applyFilter()
{
    updateAdvancedFiltersButton();
    const QString needle = m_search->text().trimmed();
    const QString status = m_statusFilter->currentData().toString();
    const bool hideResearch = status == QString::fromLatin1(HideResearchFilter);
    bool hasAdvancedSelection = !status.isEmpty();
    for (const auto *filter : m_facetFilters)
        hasAdvancedSelection |= !filter->currentData().toString().isEmpty();
    const bool revealMatches = !needle.isEmpty() || hasAdvancedSelection;
    if (revealMatches && !m_filterRevealActive) {
        m_expandedBeforeFilter = expandedTreeIds();
        m_filterRevealActive = true;
    } else if (!revealMatches && m_filterRevealActive) {
        m_filterRevealActive = false;
        restoreTreeExpansion(m_expandedBeforeFilter);
        m_expandedBeforeFilter.clear();
    }
    int visibleProducts = 0;
    QTreeWidgetItem *exactVariant = nullptr;
    QTreeWidgetItem *exactGroup = nullptr;
    for (int mi = 0; mi < m_tree->topLevelItemCount(); ++mi) {
        auto *manufacturerItem = m_tree->topLevelItem(mi);
        int manufacturerMatches = 0;
        const auto *manufacturer = m_catalog.manufacturer(manufacturerItem->data(0, IdRole).toString());
        const QString brandPrefix = manufacturer ? manufacturer->name + QLatin1Char(' ') : QString();
        std::function<int(QTreeWidgetItem *)> filterFamily;
        filterFamily = [&](QTreeWidgetItem *familyItem) -> int {
            int familyMatches = 0;
            const bool variantGroup = familyItem->data(0, TypeRole).toInt() == VariantGroupItem;
            const QString groupLabel = variantGroup ? familyItem->text(0) : QString();
            const bool groupMatches = variantGroup && !needle.isEmpty()
                && (needle.compare(groupLabel, Qt::CaseInsensitive) == 0
                    || needle.compare(familyItem->data(0, IdRole).toString(), Qt::CaseInsensitive) == 0
                    || (!brandPrefix.isEmpty() && groupLabel.startsWith(brandPrefix, Qt::CaseInsensitive)
                        && needle.compare(groupLabel.mid(brandPrefix.size()), Qt::CaseInsensitive) == 0));
            const auto *familyNode = variantGroup ? familyItem->parent() : familyItem;
            const auto *family = m_catalog.family(familyNode->data(0, IdRole).toString());
            for (int pi = 0; pi < familyItem->childCount(); ++pi) {
                auto *productItem = familyItem->child(pi);
                if (productItem->data(0, TypeRole).toInt() != ProductItem) {
                    familyMatches += filterFamily(productItem);
                    continue;
                }
                const auto *product = m_catalog.product(productItem->data(0, IdRole).toString());
                const auto *platform = product ? m_catalog.platform(product->platformId) : nullptr;
                const QString haystack = product
                    ? QStringList({ product->name, product->aliases.join(' '), product->tags.join(' '),
                                    m_catalog.periodText(*product), m_catalog.text(product->summaryKey),
                                    manufacturer ? manufacturer->name : QString(),
                                    family ? family->name : QString(),
                                    platform ? platform->architecture : QString(),
                                    product->id, jsonValueText(product->hardware.value(QStringLiteral("cpu"))) }).join(' ')
                    : QString();
                const bool visible = product
                    && (hideResearch ? product->status != QStringLiteral("research")
                                     : status.isEmpty() || product->status == status)
                    && matchesFacetFilters(*product)
                    && (needle.isEmpty() || groupMatches || haystack.contains(needle, Qt::CaseInsensitive));
                productItem->setHidden(!visible);
                if (visible && variantGroup && !needle.isEmpty()
                    && (needle.compare(product->name, Qt::CaseInsensitive) == 0
                        || needle.compare(product->id, Qt::CaseInsensitive) == 0
                        || needle.compare(product->id.mid(product->manufacturerId.size() + 1), Qt::CaseInsensitive) == 0
                        || product->aliases.contains(needle, Qt::CaseInsensitive)))
                    exactVariant = productItem;
                familyMatches += visible ? 1 : 0;
                visibleProducts += visible ? 1 : 0;
            }
            if (groupMatches && familyMatches > 0)
                exactGroup = familyItem;
            familyItem->setData(0, CountRole, familyMatches);
            familyItem->setHidden(familyMatches == 0);
            if (revealMatches && familyMatches > 0) {
                if (variantGroup)
                    familyItem->setExpanded(familyMatches < familyItem->childCount()
                                            || (exactVariant && exactVariant->parent() == familyItem));
                else
                    familyItem->setExpanded(true);
            }
            return familyMatches;
        };
        for (int fi = 0; fi < manufacturerItem->childCount(); ++fi)
            manufacturerMatches += filterFamily(manufacturerItem->child(fi));
        manufacturerItem->setData(0, CountRole, manufacturerMatches);
        manufacturerItem->setHidden(manufacturerMatches == 0);
        if (revealMatches && manufacturerMatches > 0)
            manufacturerItem->setExpanded(true);
    }
    m_resultsLabel->setText(visibleProducts == 0 && revealMatches
                                ? m_catalog.text(QStringLiteral("filter.no_results"))
                                : (visibleProducts == 1
                                       ? m_catalog.text(QStringLiteral("collection.count_one")).arg(visibleProducts)
                                       : m_catalog.text(QStringLiteral("collection.count_many")).arg(visibleProducts)));
    const auto itemIsVisible = [](QTreeWidgetItem *item) {
        for (auto *current = item; current; current = current->parent()) {
            if (current->isHidden())
                return false;
        }
        return true;
    };
    if (auto *exactMatch = exactVariant ? exactVariant : exactGroup) {
        if (m_tree->currentItem() == exactMatch)
            updateDetails(exactMatch);
        else
            m_tree->setCurrentItem(exactMatch);
        m_tree->scrollToItem(exactMatch);
        return;
    }
    if (auto *current = m_tree->currentItem(); current && itemIsVisible(current)) {
        if (current->data(0, TypeRole).toInt() == VariantGroupItem)
            updateDetails(current);
        return;
    }
    if (m_showHome && !revealMatches) {
        updateDetails(nullptr);
        return;
    }
    for (auto iterator = QTreeWidgetItemIterator(m_tree); *iterator; ++iterator) {
        auto *candidate = *iterator;
        const int type = candidate->data(0, TypeRole).toInt();
        if ((type == ProductItem || type == VariantGroupItem) && itemIsVisible(candidate)) {
            m_tree->setCurrentItem(candidate);
            m_tree->scrollToItem(candidate);
            return;
        }
    }
    if (m_tree->currentItem())
        m_tree->setCurrentItem(nullptr);
    else
        updateDetails(nullptr);
}

void BluMachCollectionWidget::updateAppearance()
{
    const auto pal = QApplication::palette();
    const bool dark = pal.color(QPalette::Window).lightnessF() < 0.5;
    const QColor windowColor = pal.color(QPalette::Window);
    const QColor baseColor = pal.color(QPalette::Base);
    const QColor textColor = pal.color(QPalette::Text);
    const QColor accentColor = pal.color(QPalette::Highlight);
    const QColor linkColor = pal.color(QPalette::Link);
    const QColor surfaceColor = blendColor(baseColor, textColor, dark ? 0.055 : 0.018);
    const QColor mutedColor = blendColor(baseColor, textColor, dark ? 0.74 : 0.68);
    const QColor borderColor = blendColor(baseColor, textColor, dark ? 0.28 : 0.16);
    const QColor badgeColor = blendColor(baseColor, accentColor, dark ? 0.26 : 0.11);
    const QColor badgeBorder = blendColor(baseColor, accentColor, dark ? 0.58 : 0.42);
    const QColor warningColor = blendColor(baseColor, linkColor, dark ? 0.20 : 0.075);
    auto contentPalette = pal;
    contentPalette.setColor(QPalette::Base, baseColor);
    contentPalette.setColor(QPalette::AlternateBase, surfaceColor);
    contentPalette.setColor(QPalette::Text, textColor);
    contentPalette.setColor(QPalette::WindowText, textColor);
    contentPalette.setColor(QPalette::PlaceholderText, mutedColor);
    setStyleSheet(QStringLiteral(
        "QWidget#blumachCollection { background: %1; color: %4; }"
        "QLabel#blumachCollectionHeading, QLabel#blumachProductTitle, QLabel#blumachBodyText { color: %4; background: transparent; }"
        "QLabel#blumachCollectionIntro, QLabel#blumachResultsLabel, QLabel#blumachProductSubtitle, QLabel#blumachEvidence { color: %5; background: transparent; }"
        "QLabel#blumachProductSummary, QLabel#blumachWarningText, QLabel#blumachBrandNotice { color: %4; background: transparent; }"
        "QLineEdit, QComboBox { color: %4; background: %2; border: 1px solid %6; border-radius: 6px; padding: 6px 8px; }"
        "QLineEdit:focus, QComboBox:focus { border-color: %4; }"
        "QComboBox QAbstractItemView { color: %4; background: %2; selection-background-color: %7; selection-color: %4; }"
        "QFrame#blumachAdvancedFilters { background: %3; border: 1px solid %6; border-radius: 7px; }"
        "QToolButton#blumachAdvancedFiltersButton, QToolButton#blumachClearFiltersButton { color: %4; background: %3; border: 1px solid %6; border-radius: 6px; padding: 6px 10px; }"
        "QToolButton:hover { background: %7; }"
        "QToolButton:focus { border: 1px solid %4; }"
        "QToolButton#blumachAdvancedFiltersButton:checked { background: %7; border-color: %8; }"
        "QLabel#blumachBadge { color: %4; background: %7; border: 1px solid %8; border-radius: 9px; padding: 3px 9px; }"
        "QWidget#blumachCollection[compact=\"true\"] QLabel#blumachBadge { padding: 2px 6px; }"
        "QFrame#blumachWarning { color: %4; background: %9; border: 0; border-left: 3px solid %8; border-radius: 6px; }"
        "QFrame#blumachDetailSection { background: %3; border: 1px solid %6; border-radius: 7px; }"
        "QFrame#blumachPlate { background: %2; border: 1px solid %4; border-radius: 3px; }"
        "QPushButton#blumachRecent { color: %4; background: %3; border: 1px solid %6; border-radius: 4px; padding: 9px 12px; text-align: left; }"
        "QPushButton#blumachRecent:hover, QPushButton#blumachRecent:focus { border-color: %4; }"
        "QCheckBox#blumachCoverOption { color: %5; background: transparent; }"
        "QFrame#blumachPlateCell { background: transparent; border: 0; border-right: 1px solid %6; }"
        "QFrame#blumachPlateCell[last=\"true\"] { border-right: 0; }"
        "QFrame#blumachPlateCell[lower=\"true\"] { border-top: 1px solid %6; }"
        "QLabel#blumachPlateKey { color: %5; background: transparent; font-size: 10px; }"
        "QLabel#blumachPlateValue { color: %4; background: transparent; font-weight: 600; }"
        "QLabel#blumachSectionHeading { color: %4; background: transparent; font-weight: 600; }"
        "QLabel#blumachFieldName { color: %5; background: transparent; font-weight: 600; }"
        "QScrollArea { background: transparent; border: 0; }"
        "QWidget#blumachPage { background: %2; }"
        "QSplitter::handle { background: %1; }"
        "QSplitter::handle:hover { background: %6; }"
        "QTextBrowser#blumachEngineering { color: %4; background: %2; border: 0; padding: 2px 8px; }"
        "QTabWidget::pane { background: %2; border: 0; border-top: 1px solid %6; }"
        "QTabBar { background: %2; }"
        "QTabBar::tab { background: transparent; color: %5; border: 0; padding: 9px 8px; }"
        "QTabBar::tab:selected { color: %4; border-bottom: 2px solid %8; font-weight: 600; }"
        "QTabBar::tab:hover { color: %4; background: %3; }"
        "QTabBar::tab:focus { color: %4; border-bottom: 2px solid %4; }"
        "QTreeWidget { background: %2; border: 1px solid %6; border-radius: 7px; outline: 0; show-decoration-selected: 0; }"
        "QTreeWidget::item:selected, QTreeWidget::item:focus { background: transparent; border: 0; }"
        "QToolButton { color: %4; text-decoration: none; }")
        .arg(windowColor.name(), baseColor.name(), surfaceColor.name(), textColor.name(),
             mutedColor.name(), borderColor.name(), badgeColor.name(), badgeBorder.name(),
             warningColor.name()) + QStringLiteral(
        "QLabel#blumachBadge[debugEntry=\"%1\"] { color: %2; border-color: %2; background: %5; }"
        "QLabel#blumachBadge[debugEntry=\"%3\"] { color: %4; border-color: %4; background: %5; }")
        .arg(QString::number(static_cast<int>(DebugEntry::Research)), debugEntryColor(DebugEntry::Research, pal).name(),
             QString::number(static_cast<int>(DebugEntry::Hidden)), debugEntryColor(DebugEntry::Hidden, pal).name(),
             baseColor.name()));
    m_heading->setText(QStringLiteral("<a href=\"home\" style=\"color: %1; text-decoration: none;\">%2</a>")
                           .arg(textColor.name(), m_catalog.text(QStringLiteral("collection.title")).toHtmlEscaped()));
    setProperty("compact", m_compactLayout);
    style()->unpolish(this);
    style()->polish(this);
    // Repolishing restores the stylesheet's cached palette. Apply the custom
    // delegate roles afterwards so switching themes cannot retain old text.
    m_tree->setPalette(contentPalette);
    update();
}
