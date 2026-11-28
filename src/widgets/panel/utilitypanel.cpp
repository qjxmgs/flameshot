// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "utilitypanel.h"
#include "utils/pathinfo.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>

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

class LayerList : public QListWidget
{
public:
    explicit LayerList(QWidget* parent)
      : QListWidget(parent)
    {
        setSpacing(2);
        m_scrollTimer.setInterval(45);
        connect(&m_scrollTimer, &QTimer::timeout, this, [this] {
            auto* bar = verticalScrollBar();
            bar->setValue(bar->value() + scrollDirection() * bar->singleStep());
        });
        // Disconnect the drag callbacks before QListWidget tears down its model.
        connect(verticalScrollBar(), &QScrollBar::valueChanged, &m_scrollTimer, [this] {
            if (m_dragging) {
                updateDropTarget(m_dragPosition);
            }
        });
        connect(model(), &QAbstractItemModel::modelAboutToBeReset, &m_scrollTimer, [this] {
            cancelDrag();
        });
    }

    std::function<void(int, int, bool)> orderRequested;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) {
            QListWidget::mousePressEvent(event);
            return;
        }

        resetDrag();
        m_ignoreRelease = false;
        const QPoint position = event->position().toPoint();
        if (!indexAt(position).isValid()) {
            setCurrentRow(-1);
            event->accept();
            return;
        }
        if (qobject_cast<QToolButton*>(viewport()->childAt(position))) {
            event->accept();
            return;
        }

        QListWidget::mousePressEvent(event);
        // Selecting a row can finish a text edit and refresh the list.
        m_source = indexAt(position);
        m_pressPosition = position;
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!m_source.isValid() || !(event->buttons() & Qt::LeftButton)) {
            QListWidget::mouseMoveEvent(event);
            return;
        }

        const QPoint position = event->position().toPoint();
        event->accept();
        if (!m_dragging &&
            (position - m_pressPosition).manhattanLength() <
              QApplication::startDragDistance()) {
            return;
        }
        if (!m_dragging) {
            m_dragging = true;
            setFocus(Qt::MouseFocusReason);
            viewport()->setCursor(Qt::ClosedHandCursor);
        }
        updateDropTarget(position);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) {
            QListWidget::mouseReleaseEvent(event);
            return;
        }
        const bool consumed = m_dragging || m_ignoreRelease;
        const int source = m_source.row();
        const DropTarget drop = m_dragging
                                  ? targetAt(event->position().toPoint())
                                  : DropTarget{};
        resetDrag();
        m_ignoreRelease = false;
        if (!consumed) {
            QListWidget::mouseReleaseEvent(event);
            return;
        }
        event->accept();
        if (drop.destination >= 0) {
            orderRequested(source, drop.destination, drop.zone == Zone::Exchange);
        }
    }

    bool event(QEvent* event) override
    {
        if (m_dragging && event->type() == QEvent::ShortcutOverride &&
            static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            event->accept();
            return true;
        }
        if (m_dragging && (event->type() == QEvent::Hide ||
                           event->type() == QEvent::WindowDeactivate ||
                           event->type() == QEvent::FocusOut)) {
            cancelDrag();
        }
        return QListWidget::event(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (m_dragging && event->key() == Qt::Key_Escape) {
            cancelDrag();
            event->accept();
            return;
        }
        QListWidget::keyPressEvent(event);
    }

    bool viewportEvent(QEvent* event) override
    {
        if (m_dragging) {
            if (event->type() == QEvent::Leave) {
                updateDropTarget(QPoint(-1, -1));
            } else if (event->type() == QEvent::UngrabMouse) {
                cancelDrag();
            }
        }
        return QListWidget::viewportEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        QListWidget::paintEvent(event);
        if (m_drop.destination < 0) {
            return;
        }

        const QRect target = visualItemRect(item(m_drop.row));
        QPainter painter(viewport());
        if (m_drop.zone == Zone::Exchange) {
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(palette().highlight().color().lighter(145), 2));
            painter.drawRoundedRect(target.adjusted(1, 1, -1, -1), 5, 5);
            return;
        }

        const bool before = m_drop.zone == Zone::Before;
        const int edge = before ? target.top() : target.bottom() + 1;
        const auto* neighbor = item(m_drop.row + (before ? -1 : 1));
        int otherEdge = edge + (before ? -spacing() : spacing());
        if (neighbor) {
            const QRect other = visualItemRect(neighbor);
            otherEdge = before ? other.bottom() + 1 : other.top();
        }
        const qreal y = (edge + otherEdge) / 2.0;
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#45d590"), 2));
        painter.drawLine(QPointF(target.left() + 3, y),
                         QPointF(target.right() - 3, y));
    }

private:
    enum class Zone { Before, Exchange, After };
    struct DropTarget
    {
        int row = -1;
        int destination = -1;
        Zone zone = Zone::Exchange;
    };

    DropTarget targetAt(const QPoint& position) const
    {
        if (!m_source.isValid() || !viewport()->rect().contains(position)) {
            return {};
        }

        auto index = indexAt(position);
        Zone zone;
        if (index.isValid()) {
            const QRect area = visualRect(index);
            const qreal fraction = qreal(position.y() - area.top()) / area.height();
            zone = Zone::Exchange;
            if (fraction < 0.2) {
                zone = Zone::Before;
            } else if (fraction >= 0.8) {
                zone = Zone::After;
            }
        } else {
            // A pointer in the gap has the same insertion position as either adjacent edge.
            const QPoint gap(0, 2 * spacing());
            index = indexAt(position + gap);
            zone = Zone::Before;
            if (!index.isValid()) {
                index = indexAt(position - gap);
                zone = Zone::After;
            }
        }
        if (!index.isValid() || index == m_source) {
            return {};
        }

        const int source = m_source.row();
        const int row = index.row();
        const int destination = zone == Zone::Exchange
                                  ? row
                                  : row + (zone == Zone::After) - (source < row);
        return destination == source ? DropTarget{} : DropTarget{ row, destination, zone };
    }

    int scrollDirection() const
    {
        if (!viewport()->rect().contains(m_dragPosition)) {
            return 0;
        }
        const int edge = qMin(20, viewport()->height() / 4);
        const auto* bar = verticalScrollBar();
        if (m_dragPosition.y() < edge && bar->value() > bar->minimum()) {
            return -1;
        }
        if (m_dragPosition.y() >= viewport()->height() - edge &&
            bar->value() < bar->maximum()) {
            return 1;
        }
        return 0;
    }

    void updateDropTarget(const QPoint& position)
    {
        m_dragPosition = position;
        m_drop = targetAt(position);
        if (scrollDirection() == 0) {
            m_scrollTimer.stop();
        } else if (!m_scrollTimer.isActive()) {
            m_scrollTimer.start();
        }
        viewport()->update();
    }

    void resetDrag()
    {
        m_source = QPersistentModelIndex();
        m_dragging = false;
        m_drop = {};
        m_scrollTimer.stop();
        viewport()->unsetCursor();
        viewport()->update();
    }

    void cancelDrag()
    {
        m_ignoreRelease = m_ignoreRelease || m_dragging;
        resetDrag();
    }

    QPersistentModelIndex m_source;
    QPoint m_pressPosition;
    QPoint m_dragPosition;
    DropTarget m_drop;
    bool m_dragging = false;
    bool m_ignoreRelease = false;
    QTimer m_scrollTimer;
};

UtilityPanel::UtilityPanel(QWidget* parent)
  : QWidget(parent)
  , m_captureTools(new LayerList(this))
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
    m_captureTools->orderRequested = [this](int source, int destination, bool exchange) {
        emit layerOrderRequested(source, destination, exchange);
    };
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

void UtilityPanel::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        setActiveLayer(-1);
        event->accept();
    } else {
        QWidget::mousePressEvent(event);
    }
}
