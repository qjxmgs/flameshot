// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "utilitypanel.h"
#include "widgets/capture/capturewidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

UtilityPanel::UtilityPanel(CaptureWidget* captureWidget)
  : QWidget(captureWidget)
  , m_captureTools(new QListWidget(this))
  , m_buttonDelete(new QPushButton(this))
  , m_buttonMoveUp(new QPushButton(this))
  , m_buttonMoveDown(new QPushButton(this))
  , m_captureWidget(captureWidget)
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

    m_buttonDelete->setIcon(QIcon(iconPath + "delete.svg"));
    m_buttonDelete->setToolTip(tr("Delete layer"));
    m_buttonMoveUp->setIcon(QIcon(iconPath + "move_up.svg"));
    m_buttonMoveUp->setToolTip(tr("Move layer up"));
    m_buttonMoveDown->setIcon(QIcon(iconPath + "move_down.svg"));
    m_buttonMoveDown->setToolTip(tr("Move layer down"));

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(6);
    for (auto* button : { m_buttonDelete, m_buttonMoveUp, m_buttonMoveDown }) {
        button->setDisabled(true);
        button->setIconSize(QSize(16, 16));
        button->setFixedSize(32, 28);
        button->setAccessibleName(button->toolTip());
        buttons->addWidget(button);
    }
    buttons->addStretch();
    layout->addLayout(buttons);

    m_captureTools->setObjectName(QStringLiteral("captureLayers"));
    m_captureTools->setAccessibleName(title->text());
    m_captureTools->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_captureTools->setTextElideMode(Qt::ElideRight);
    layout->addWidget(m_captureTools, 1);

    connect(m_captureTools,
            &QListWidget::currentRowChanged,
            this,
            &UtilityPanel::onCurrentRowChanged);
    connect(m_buttonDelete,
            &QPushButton::clicked,
            this,
            &UtilityPanel::slotButtonDelete);
    connect(m_buttonMoveUp,
            &QPushButton::clicked,
            this,
            &UtilityPanel::slotUpClicked);
    connect(m_buttonMoveDown,
            &QPushButton::clicked,
            this,
            &UtilityPanel::slotDownClicked);
    connect(closeButton,
            &QPushButton::clicked,
            this,
            &UtilityPanel::closeRequested);
}
void UtilityPanel::fillCaptureTools(
  const QList<QPointer<CaptureTool>>& captureToolObjects)
{
    int currentSelection = m_captureTools->currentRow();
    m_captureTools->clear();
    m_captureTools->addItem(captureToolObjects.isEmpty() ? tr("No layers")
                                                       : tr("Clear selection"));

    for (auto toolItem : captureToolObjects) {
        auto* item = new QListWidgetItem(
          toolItem->icon(QColor("#1b1e25"), false), toolItem->info());
        item->setToolTip(item->text());
        m_captureTools->addItem(item);
    }
    if (currentSelection >= 0 && currentSelection < m_captureTools->count()) {
        m_captureTools->setCurrentRow(currentSelection);
    }
}

void UtilityPanel::setActiveLayer(int index)
{
    Q_ASSERT(index >= -1);
    m_captureTools->setCurrentRow(index + 1);
}

int UtilityPanel::activeLayerIndex()
{
    return m_captureTools->currentRow() >= 0 ? m_captureTools->currentRow() - 1
                                             : -1;
}

void UtilityPanel::onCurrentRowChanged(int currentRow)
{
    m_buttonDelete->setDisabled(currentRow <= 0);
    m_buttonMoveDown->setDisabled(currentRow <= 0 ||
                                  currentRow + 1 == m_captureTools->count());
    m_buttonMoveUp->setDisabled(currentRow <= 1);

    emit layerChanged(activeLayerIndex());
}

void UtilityPanel::slotUpClicked(bool clicked)
{
    Q_UNUSED(clicked);
    // Row zero clears the layer selection.
    int toolRow = m_captureTools->currentRow() - 1;
    m_captureTools->setCurrentRow(toolRow);
    emit moveUpClicked(toolRow);
}

void UtilityPanel::slotDownClicked(bool clicked)
{
    Q_UNUSED(clicked);
    // Row zero clears the layer selection.
    int toolRow = m_captureTools->currentRow() - 1;
    m_captureTools->setCurrentRow(toolRow + 2);
    emit moveDownClicked(toolRow);
}

void UtilityPanel::slotButtonDelete(bool clicked)
{
    Q_UNUSED(clicked)
    int currentRow = m_captureTools->currentRow();
    if (currentRow > 0) {
        m_captureWidget->removeToolObject(currentRow);
        if (currentRow >= m_captureTools->count()) {
            currentRow = m_captureTools->count() - 1;
        }
    } else {
        currentRow = 0;
    }
    m_captureTools->setCurrentRow(currentRow);
}
