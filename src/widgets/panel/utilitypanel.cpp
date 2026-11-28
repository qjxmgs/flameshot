// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "utilitypanel.h"
#include "utils/pathinfo.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
constexpr int deleteButtonSize = 26;
constexpr int deleteInset = 4;
constexpr int deleteColumnWidth = deleteButtonSize + 2 * deleteInset;

class LayerItemDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem row(option);
        initStyleOption(&row, index);
        const auto* style = row.widget ? row.widget->style() : QApplication::style();
        const QRect label = style->subElementRect(
          QStyle::SE_ItemViewItemText, &row, row.widget);
        row.text = row.fontMetrics.elidedText(
          row.text, row.textElideMode, qMax(0, label.width() - deleteColumnWidth));
        style->drawControl(QStyle::CE_ItemViewItem, &row, painter, row.widget);
    }
};
}

UtilityPanel::UtilityPanel(QWidget* parent)
  : QWidget(parent)
  , m_captureTools(new QListWidget(this))
  , m_emptyLayers(new QLabel(tr("No layers"), m_captureTools->viewport()))
{
    setCursor(Qt::ArrowCursor);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(8);
    auto* title = new QLabel(tr("Layers"), this);
    title->setObjectName(QStringLiteral("capturePanelTitle"));

    const auto iconPath = PathInfo::whiteIconPath();
    auto* closeButton = new QPushButton(QIcon(iconPath + "close.svg"), {}, this);
    closeButton->setObjectName(QStringLiteral("capturePanelClose"));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setFixedSize(26, 26);
    closeButton->setToolTip(tr("Hide side panels"));
    closeButton->setAccessibleName(closeButton->toolTip());

    auto* header = new QHBoxLayout();
    header->addWidget(title, 1);
    header->addWidget(closeButton);
    layout->addLayout(header);

    m_captureTools->setObjectName(QStringLiteral("captureLayers"));
    m_captureTools->setAccessibleName(title->text());
    m_captureTools->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_captureTools->setTextElideMode(Qt::ElideRight);
    m_captureTools->setItemDelegate(new LayerItemDelegate(m_captureTools));
    m_captureTools->viewport()->installEventFilter(this);
    layout->addWidget(m_captureTools, 1);

    m_emptyLayers->move(13, 7);
    m_emptyLayers->adjustSize();
    m_emptyLayers->setAttribute(Qt::WA_TransparentForMouseEvents);

    connect(m_captureTools, &QListWidget::currentRowChanged, this, [this] {
        emit layerChanged(activeLayerIndex());
    });
    connect(closeButton,
            &QPushButton::clicked,
            this,
            &UtilityPanel::closeRequested);
}

void UtilityPanel::fillCaptureTools(
  const QList<QPointer<CaptureTool>>& captureToolObjects)
{
    const int currentSelection = m_captureTools->currentRow();
    auto* scrollBar = m_captureTools->verticalScrollBar();
    const int scrollPosition = scrollBar->value();
    const QSignalBlocker blocker(m_captureTools);
    m_captureTools->clear();
    m_emptyLayers->setVisible(captureToolObjects.isEmpty());

    const QIcon deleteIcon(QStringLiteral(":/img/material/red/delete.svg"));
    for (const auto& toolItem : captureToolObjects) {
        auto* item = new QListWidgetItem(
          toolItem->icon(QColor("#1b1e25"), false), toolItem->info());
        item->setToolTip(item->text());
        m_captureTools->addItem(item);

        auto* action = new QWidget(m_captureTools);
        auto* row = new QHBoxLayout(action);
        row->setContentsMargins(0, 0, deleteInset, 0);
        row->addStretch();

        auto* button = new QToolButton(action);
        button->setObjectName(QStringLiteral("captureLayerDelete"));
        button->setIcon(deleteIcon);
        button->setIconSize(QSize(16, 16));
        button->setFixedSize(deleteButtonSize, deleteButtonSize);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::TabFocus);
        button->setToolTip(tr("Delete layer"));
        button->setAccessibleName(button->toolTip());
        button->setAccessibleDescription(item->text());
        row->addWidget(button, 0, Qt::AlignVCenter);
        m_captureTools->setItemWidget(item, action);

        const QPersistentModelIndex index(m_captureTools->indexFromItem(item));
        connect(button, &QToolButton::clicked, this, [this, index] {
            if (index.isValid()) {
                emit layerDeletionRequested(index.row());
            }
        });
    }
    if (currentSelection >= 0) {
        m_captureTools->setCurrentRow(
          qMin(currentSelection, m_captureTools->count() - 1));
    }
    if (scrollPosition > 0) {
        m_captureTools->doItemsLayout();
        scrollBar->setValue(scrollPosition);
    }
}

void UtilityPanel::setActiveLayer(int index)
{
    Q_ASSERT(index >= -1);
    m_captureTools->setCurrentRow(index);
}

int UtilityPanel::activeLayerIndex() const
{
    return m_captureTools->currentRow();
}

bool UtilityPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress &&
        watched == m_captureTools->viewport()) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton &&
            !m_captureTools->itemAt(mouse->position().toPoint())) {
            setActiveLayer(-1);
            mouse->accept();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void UtilityPanel::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        setActiveLayer(-1);
        event->accept();
    } else {
        QWidget::mousePressEvent(event);
    }
}
