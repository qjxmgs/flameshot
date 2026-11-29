// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "buttonlistview.h"
#include "tools/shapetools.h"
#include "tools/toolfactory.h"
#include "utils/confighandler.h"
#include "widgets/capture/capturetoolbutton.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QResizeEvent>
#include <algorithm>
#include <memory>

ButtonListView::ButtonListView(QWidget* parent)
  : QWidget(parent)
  , m_layout(new QGridLayout(this))
  , m_types(CaptureToolButton::getIterableButtonTypes())
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(6);

    m_types.removeAll(CaptureTool::TYPE_RECTANGLE);
    m_types.removeAll(CaptureTool::TYPE_CIRCLE);
    ToolFactory factory;
    for (const auto type : m_types) {
        const std::unique_ptr<CaptureTool> tool(factory.CreateTool(type));
        const bool shape = type == CaptureTool::TYPE_SELECTION;
        const QString name = shape ? shapeGroupName() : tool->name();
        auto* button = new QCheckBox(name, this);
        button->setObjectName(QStringLiteral("settingsToolChoice"));
        button->setIcon(tool->icon(Qt::white, false));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(shape ? name : tool->description());
        button->ensurePolished();
        m_cellWidth = qMax(m_cellWidth, button->sizeHint().width());
        m_buttons.append(button);
        connect(button, &QCheckBox::clicked, this, [this, type](bool checked) {
            updateActiveButtons(type, checked);
        });
    }

    arrangeButtons(m_cellWidth * 3 + m_layout->spacing() * 2);
    updateComponents();
}

QSize ButtonListView::minimumSizeHint() const
{
    return QSize(m_cellWidth, m_layout->minimumSize().height());
}

void ButtonListView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    arrangeButtons(event->size().width());
}

void ButtonListView::arrangeButtons(int availableWidth)
{
    const int spacing = m_layout->spacing();
    const int columns =
      qBound(1, (availableWidth + spacing) / (m_cellWidth + spacing), 4);
    if (columns == m_columns) {
        return;
    }

    for (auto* button : m_buttons) {
        m_layout->removeWidget(button);
    }
    for (int col = 0; col < m_columns; ++col) {
        m_layout->setColumnStretch(col, 0);
    }
    for (int i = 0; i < m_buttons.size(); ++i) {
        m_layout->addWidget(m_buttons.at(i), i / columns, i % columns);
    }
    for (int col = 0; col < columns; ++col) {
        m_layout->setColumnStretch(col, 1);
    }
    m_columns = columns;
}

void ButtonListView::updateActiveButtons(CaptureTool::Type type, bool enabled)
{
    ConfigHandler config;
    auto buttons = config.buttons();
    if (enabled && !buttons.contains(type)) {
        const auto position = std::lower_bound(
          buttons.begin(), buttons.end(), type, [](auto first, auto second) {
              return CaptureToolButton::getPriorityByButton(first) <
                     CaptureToolButton::getPriorityByButton(second);
          });
        buttons.insert(position, type);
    } else if (!enabled) {
        buttons.removeAll(type);
    }
    config.setButtons(buttons);
}

void ButtonListView::selectAll()
{
    ConfigHandler().setAllTheButtons();
    updateComponents();
}

void ButtonListView::updateComponents()
{
    const auto activeButtons = ConfigHandler().buttons();
    for (int i = 0; i < m_buttons.size(); ++i) {
        m_buttons.at(i)->setChecked(activeButtons.contains(m_types.at(i)));
    }
}
