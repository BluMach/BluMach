/*
 * BluMach machine sheet: the catalogue entry of the running machine.
 *
 * Author: rtzor
 * Copyright 2027 rtzor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qt_blumach_sheet.hpp"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QLabel>
#include <QScreen>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "qt_blumach_theme.hpp"
#include "qt_vmmanager_config.hpp"

extern "C" {
#include <86box/86box.h>
#include <86box/machine.h>
#include <86box/plat.h>
}

namespace {

const int kWidth = 400;

QString
escape(const QString &text)
{
    return text.toHtmlEscaped();
}

QString
paragraphs(const QString &text)
{
    QString html;
    for (const QString &part : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        html += QStringLiteral("<p>%1</p>").arg(escape(part));
    return html;
}

QString
heading(const QString &text)
{
    return text.isEmpty() ? QString() : QStringLiteral("<h2>%1</h2>").arg(escape(text));
}

QString
link(const QString &url, const QString &text)
{
    if (url.isEmpty())
        return escape(text);
    return QStringLiteral("<a href=\"%1\">%2</a>").arg(escape(url), escape(text));
}

/* Two-column table; values are already HTML. */
QString
table(const QVector<QPair<QString, QString>> &rows)
{
    if (rows.isEmpty())
        return {};
    QString html = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\">");
    for (const auto &row : rows)
        html += QStringLiteral("<tr><td class=\"k\" width=\"104\">%1</td><td>%2</td></tr>")
                    .arg(escape(row.first.toUpper()), row.second);
    return html + QStringLiteral("</table>");
}

QString
valueText(const QJsonValue &value)
{
    if (value.isArray()) {
        QStringList values;
        for (const auto &item : value.toArray())
            values.append(item.toVariant().toString());
        return values.join(QStringLiteral(", "));
    }
    return value.toVariant().toString();
}

QString
references(const QVector<BluMachHistoryReference> &items)
{
    QVector<QPair<QString, QString>> rows;
    for (const auto &item : items)
        rows.append({ item.publisher, link(item.url, item.title) });
    return table(rows);
}

bool
isSourceSection(const QJsonObject &section)
{
    const QString key = section.value(QStringLiteral("title_key")).toString();
    return key == QStringLiteral("technical.section.sources")
        || key == QStringLiteral("technical.section.research_material");
}

}

BluMachMachineSheet::BluMachMachineSheet(QWidget *parent)
    : QDialog(parent, Qt::Tool)
{
    /* Shared marker of modeless tools whose keys must not reach the guest. */
    setProperty("blumachPanelControls", true);
    setWindowTitle(tr("Machine sheet"));
    setStyleSheet(BluMachTheme::sheetStyle());
    BluMachTheme::applyWindowFrame(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 12, 0, 0);
    layout->setSpacing(2);

    m_meta = new QLabel(this);
    m_meta->setObjectName(QStringLiteral("sheetMeta"));
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("sheetTitle"));
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("sheetNote"));
    for (QLabel *label : { m_meta, m_title, m_note }) {
        label->setWordWrap(true);
        label->setContentsMargins(14, 0, 14, 0);
        layout->addWidget(label);
    }
    m_note->setTextFormat(Qt::RichText);
    connect(m_note, &QLabel::linkActivated, this, &BluMachMachineSheet::populate);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    layout->addSpacing(6);
    layout->addWidget(m_tabs, 1);

    m_catalog.load();
    m_candidates = candidates(&m_exact);
    populate(m_candidates.value(0));

    parent->installEventFilter(this);
}

QStringList
BluMachMachineSheet::candidates(bool *exact) const
{
    *exact = false;

    /* Machines created from the collection carry their product in the manager settings. */
    if (uuid[0]) {
        const VMManagerConfig settings(VMManagerConfig::ConfigType::System, QString::fromUtf8(uuid));
        const QString         id = settings.getStringValue(QStringLiteral("blumach_catalog_product_id"));
        if (m_catalog.product(id)) {
            *exact = true;
            return { id };
        }
    }

    /* Otherwise go by the emulated board, and by the folder name the collection gives. */
    const QString board  = QString::fromUtf8(machine_get_internal_name());
    const QString folder = QFileInfo(QDir::cleanPath(QString::fromUtf8(usr_path))).fileName();
    QStringList   found;
    QString       named;
    int           length = 0;
    for (const auto &product : m_catalog.products()) {
        const auto *platform = m_catalog.platform(product.platformId);
        if (!product.visible || !platform || platform->emulatorMachineId != board)
            continue;
        found.append(product.id);
        const QString prefix = product.creation.value(QStringLiteral("directory_prefix")).toString();
        if (prefix.size() > length && folder.startsWith(prefix + QLatin1Char('-'))) {
            named  = product.id;
            length = prefix.size();
        }
    }
    if (!named.isEmpty()) {
        found.removeAll(named);
        found.prepend(named);
    }
    *exact = !named.isEmpty() || found.size() == 1;
    return found;
}

void
BluMachMachineSheet::addPage(const QString &title, const QString &html)
{
    if (html.isEmpty())
        return;
    auto *page = new QTextBrowser(m_tabs);
    page->setOpenExternalLinks(true);
    page->document()->setDefaultStyleSheet(BluMachTheme::sheetDocumentStyle());
    page->document()->setDocumentMargin(14);
    page->setHtml(html);
    m_tabs->addTab(page, title);
}

void
BluMachMachineSheet::populate(const QString &productId)
{
    const int current = m_tabs->currentIndex();
    while (m_tabs->count() > 0) {
        QWidget *page = m_tabs->widget(0);
        m_tabs->removeTab(0);
        delete page;
    }

    const auto *product = m_catalog.product(productId);
    if (!product) {
        m_meta->clear();
        m_title->setText(QString::fromUtf8(vm_name));
        m_note->setText(tr("This machine has no sheet in the catalogue."));
        return;
    }

    const auto text = [this](const char *key) { return m_catalog.text(QString::fromLatin1(key)); };
    const auto *maker  = m_catalog.manufacturer(product->manufacturerId);
    const auto *family = m_catalog.family(product->familyId);

    QStringList meta;
    if (maker)
        meta.append(family ? QStringLiteral("%1 / %2").arg(maker->name, family->name) : maker->name);
    meta.append(m_catalog.periodText(*product));
    meta.append(m_catalog.statusText(product->status));
    meta.removeAll(QString());
    m_meta->setText(meta.join(QStringLiteral("  ·  ")).toUpper());
    m_title->setText(product->name);

    if (m_exact || m_candidates.size() < 2) {
        m_note->clear();
    } else {
        QStringList links;
        for (const QString &id : m_candidates) {
            const auto *other = m_catalog.product(id);
            if (other)
                links.append(id == productId ? QStringLiteral("<b>%1</b>").arg(escape(other->name))
                                             : QStringLiteral("<a style=\"color:#8db4d8\" href=\"%1\">%2</a>")
                                                   .arg(escape(id), escape(other->name)));
        }
        m_note->setText(tr("Several catalogue sheets share this board:") + QLatin1Char(' ')
                        + links.join(QStringLiteral(" · ")));
    }
    m_note->setVisible(!m_note->text().isEmpty());

    /* Sheet */
    QString sheet;
    const QString image = product->media.value(QStringLiteral("resource")).toString();
    const QSize   size  = image.isEmpty() ? QSize() : QImageReader(image).size();
    if (size.isValid() && size.height() > 0) {
        const int width = qMin(kWidth - 44, 250 * size.width() / size.height());
        sheet += QStringLiteral("<p><img src=\"%1\" width=\"%2\"></p><p class=\"c\">%3 · %4 · %5</p>")
                     .arg(escape(image))
                     .arg(width)
                     .arg(escape(m_catalog.text(product->media.value(QStringLiteral("label_key")).toString())),
                          link(product->media.value(QStringLiteral("source")).toString(),
                               product->media.value(QStringLiteral("credit")).toString()),
                          escape(product->media.value(QStringLiteral("license")).toString()));
    }
    const QString warning = m_catalog.text(product->warningKey);
    if (!product->warningKey.isEmpty() && !warning.isEmpty())
        sheet += QStringLiteral("<p class=\"w\">%1</p>").arg(escape(warning));
    sheet += paragraphs(m_catalog.text(product->summaryKey));
    sheet += heading(text("collection.history")) + paragraphs(m_catalog.text(product->historyKey));

    QVector<QPair<QString, QString>> rows;
    for (auto it = product->hardware.constBegin(); it != product->hardware.constEnd(); ++it)
        rows.append({ m_catalog.text(QStringLiteral("hardware.%1").arg(it.key())), escape(valueText(it.value())) });
    sheet += heading(text("collection.hardware")) + table(rows);

    rows.clear();
    for (const auto &facet : m_catalog.filterFacets()) {
        QStringList labels;
        for (const auto &value : product->facets.value(facet.id).toArray())
            labels.append(m_catalog.facetValueText(facet.id, value.toString()));
        if (!labels.isEmpty())
            rows.append({ m_catalog.facetLabel(facet.id), escape(labels.join(QStringLiteral(", "))) });
    }
    if (!rows.isEmpty())
        sheet += heading(text("filter.classification")) + table(rows);
    addPage(tr("Sheet"), sheet);

    /* Research and sources */
    QString research;
    QString sources;
    for (const auto &value : product->technical) {
        const auto section = value.toObject();
        QString   &target  = isSourceSection(section) ? sources : research;
        target += heading(m_catalog.text(section.value(QStringLiteral("title_key")).toString()));
        const QString evidence = section.value(QStringLiteral("evidence_key")).toString();
        if (!evidence.isEmpty())
            target += QStringLiteral("<p class=\"e\">%1</p>")
                          .arg(escape(text("collection.evidence").arg(m_catalog.text(evidence))));
        target += paragraphs(m_catalog.text(section.value(QStringLiteral("description_key")).toString()));
        rows.clear();
        for (const auto &entryValue : section.value(QStringLiteral("entries")).toArray()) {
            const auto entry = entryValue.toObject();
            rows.append({ m_catalog.text(entry.value(QStringLiteral("label_key")).toString()),
                          link(entry.value(QStringLiteral("url")).toString(),
                               m_catalog.text(entry.value(QStringLiteral("value_key")).toString())) });
        }
        target += table(rows);
    }
    addPage(text("technical.ui.research"), research);
    addPage(text("technical.ui.sources"), sources);

    /* Family and manufacturer */
    QString lineage;
    if (family) {
        lineage += heading(maker ? QStringLiteral("%1 %2").arg(maker->name, family->name) : family->name);
        lineage += paragraphs(m_catalog.text(family->descriptionKey)) + paragraphs(m_catalog.text(family->historyKey));

        const auto &comparison = family->comparisonTable;
        if (!comparison.isEmpty()) {
            lineage += heading(m_catalog.text(comparison.value(QStringLiteral("title_key")).toString()));
            lineage += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\"><tr>");
            for (const auto &column : comparison.value(QStringLiteral("columns")).toArray())
                lineage += QStringLiteral("<td class=\"k\">%1</td>")
                               .arg(escape(m_catalog.text(column.toObject().value(QStringLiteral("label_key")).toString()).toUpper()));
            lineage += QStringLiteral("</tr>");
            for (const auto &row : comparison.value(QStringLiteral("rows")).toArray()) {
                lineage += QStringLiteral("<tr>");
                for (const auto &cellValue : row.toObject().value(QStringLiteral("cells")).toArray()) {
                    const auto    cell  = cellValue.toObject();
                    const QString plain = cell.value(QStringLiteral("value")).toString();
                    lineage += QStringLiteral("<td>%1</td>")
                                   .arg(escape(plain.isEmpty() ? m_catalog.text(cell.value(QStringLiteral("value_key")).toString())
                                                               : plain));
                }
                lineage += QStringLiteral("</tr>");
            }
            lineage += QStringLiteral("</table><p class=\"c\">%1</p>")
                           .arg(escape(m_catalog.text(comparison.value(QStringLiteral("note_key")).toString())));
        }
        lineage += references(family->historyReferences);
    }
    if (maker) {
        const QString history = m_catalog.text(maker->historyKey);
        if (!maker->historyKey.isEmpty() && !history.isEmpty())
            lineage += heading(maker->name) + paragraphs(history) + references(maker->historyReferences);
        const QString notice = m_catalog.text(maker->trademarkNoticeKey);
        if (!maker->trademarkNoticeKey.isEmpty() && !notice.isEmpty())
            lineage += QStringLiteral("<p class=\"c\">%1</p>").arg(escape(notice));
    }
    addPage(tr("Family"), lineage);

    m_tabs->setCurrentIndex(qBound(0, current, m_tabs->count() - 1));
}

void
BluMachMachineSheet::placeBesideOwner()
{
    const QWidget *owner = parentWidget();
    const QRect    frame = owner->frameGeometry();
    const QRect    area  = owner->screen()->availableGeometry();

    int x = frame.right() + 1;
    if (x + kWidth > area.right())
        x = qMax(area.left(), frame.left() - kWidth);

    m_expected = QPoint(x, frame.top());
    resize(kWidth, qMax(520, owner->height()));
    move(m_expected);
}

bool
BluMachMachineSheet::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && m_attached && isVisible()
        && (event->type() == QEvent::Move || event->type() == QEvent::Resize))
        placeBesideOwner();
    return QDialog::eventFilter(watched, event);
}

void
BluMachMachineSheet::moveEvent(QMoveEvent *event)
{
    /* Once the user drags the sheet away it stops following the machine window. */
    if (isVisible() && pos() != m_expected)
        m_attached = false;
    QDialog::moveEvent(event);
}

void
BluMachMachineSheet::showEvent(QShowEvent *event)
{
    m_attached = true;
    placeBesideOwner();
    QDialog::showEvent(event);
    emit visibilityChanged(true);
}

void
BluMachMachineSheet::hideEvent(QHideEvent *event)
{
    QDialog::hideEvent(event);
    emit visibilityChanged(false);
}
