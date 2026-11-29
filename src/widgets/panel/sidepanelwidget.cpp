// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "sidepanelwidget.h"
#include "tools/circlecount/circlecounttool.h"
#include "tools/shapetools.h"
#include "tools/toolfactory.h"
#include "widgets/colorpickerwidget.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <memory>

namespace {
constexpr int counterPreviewEdge = 26;
}

SidePanelWidget::SidePanelWidget(QWidget* parent)
  : QWidget(parent)
  , m_layout(new QVBoxLayout(this))
  , m_picker(new ColorPickerWidget(this))
{
    m_layout->setContentsMargins(10, 8, 10, 10);
    m_layout->setSpacing(8);
    auto* title = new QLabel(tr("Tool Settings"), this);
    title->setObjectName(QStringLiteral("capturePanelTitle"));
    title->setMinimumHeight(26);
    m_layout->addWidget(title);

    const auto addGroup = [this]() {
        auto* group = new QWidget(this);
        group->setProperty("capturePanelGroup", true);
        group->setAttribute(Qt::WA_StyledBackground);
        m_layout->addWidget(group);
        return group;
    };

    auto* sizeGroup = addGroup();
    auto* sizeRow = new QHBoxLayout(sizeGroup);
    sizeRow->setContentsMargins(8, 6, 8, 6);
    sizeRow->setSpacing(6);
    auto* sizeLabel = new QLabel(tr("Size"), sizeGroup);

    m_toolSizeSpin = new QSpinBox(sizeGroup);
    m_toolSizeSpin->setRange(1, maxToolSize);
    m_toolSizeSpin->setFixedWidth(56);
    m_toolSizeSpin->setAccessibleName(sizeLabel->text());
    sizeLabel->setBuddy(m_toolSizeSpin);

    m_toolSizeSlider = new QSlider(Qt::Horizontal, sizeGroup);
    m_toolSizeSlider->setRange(1, maxToolSize);
    m_toolSizeSlider->setValue(m_toolSize);
    m_toolSizeSlider->setMinimumWidth(42);
    m_toolSizeSlider->setAccessibleName(sizeLabel->text());
    sizeRow->addWidget(sizeLabel);
    sizeRow->addWidget(m_toolSizeSlider, 1);
    sizeRow->addWidget(m_toolSizeSpin);

    m_layout->addWidget(m_picker);
    connect(m_picker, &ColorPickerWidget::colorSelected, this, &SidePanelWidget::colorChanged);
    connect(m_picker, &ColorPickerWidget::grabRequested, this, &SidePanelWidget::grabRequested);

    m_counterPicker = new QWidget(this);
    m_counterPicker->setObjectName(QStringLiteral("captureCounterStylePicker"));
    auto* counterGrid = new QGridLayout(m_counterPicker);
    counterGrid->setContentsMargins(0, 0, 0, 0);
    counterGrid->setSpacing(5);
    constexpr int columns = 4;
    auto* counterTitle = new QLabel(tr("Counter Style"), m_counterPicker);
    counterTitle->setObjectName(QStringLiteral("captureCounterStyleTitle"));
    counterGrid->addWidget(counterTitle, 0, 0, 1, columns);
    m_counterOptions = new QButtonGroup(m_counterPicker);
    for (int column = 0; column < columns; ++column) {
        counterGrid->setColumnStretch(column, 1);
    }
    for (int index = 0; index < static_cast<int>(counterStyles.size()); ++index) {
        const auto style = counterStyles[index];
        const auto name = counterStyleName(style);
        auto* button = new QPushButton(m_counterPicker);
        button->setObjectName(QStringLiteral("captureCounterStyleOption"));
        button->setToolTip(name);
        button->setAccessibleName(name);
        button->setCheckable(true);
        button->setIconSize(QSize(counterPreviewEdge, counterPreviewEdge));
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        button->setMinimumWidth(counterPreviewEdge + 4);
        button->setFixedHeight(36);
        m_counterOptions->addButton(button, static_cast<int>(style));
        counterGrid->addWidget(button, 1 + index / columns, index % columns);
    }
    connect(m_counterOptions, &QButtonGroup::idClicked, this, [this](int id) {
        emit counterStyleSelected(counterStyleFromId(id));
    });
    m_layout->addWidget(m_counterPicker);
    m_counterPicker->hide();

    m_shapePicker = addGroup();
    m_shapePicker->setObjectName(QStringLiteral("captureShapePicker"));
    auto* shapeRow = new QHBoxLayout(m_shapePicker);
    shapeRow->setContentsMargins(8, 5, 8, 5);
    shapeRow->setSpacing(5);
    m_shapeOptions = new QButtonGroup(m_shapePicker);
    ToolFactory factory;
    for (const auto type : shapeToolTypes) {
        const std::unique_ptr<CaptureTool> tool(factory.CreateTool(type));
        const QIcon icon = tool->icon(QColor("#1b1e25"), false);
        const QString name = tool->name();
        auto* button = new QPushButton(icon, QString(), m_shapePicker);
        button->setObjectName(QStringLiteral("captureShapeOption"));
        button->setToolTip(name);
        button->setAccessibleName(name);
        button->setCheckable(true);
        button->setIconSize(QSize(17, 17));
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        m_shapeOptions->addButton(button, type);
        shapeRow->addWidget(button, 1);
    }
    connect(m_shapeOptions, &QButtonGroup::idClicked, this, [this](int type) {
        emit shapeTypeSelected(static_cast<CaptureTool::Type>(type));
    });
    m_shapePicker->hide();
    m_layout->addStretch();

    // tool size sigslots
    connect(m_toolSizeSpin,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this,
            &SidePanelWidget::toolSizeChanged);
    connect(m_toolSizeSlider,
            &QSlider::valueChanged,
            this,
            &SidePanelWidget::toolSizeChanged);
    connect(this,
            &SidePanelWidget::toolSizeChanged,
            this,
            &SidePanelWidget::onToolSizeChanged);
}

QWidget* SidePanelWidget::toolWidget() const
{
    return m_toolWidget;
}

void SidePanelWidget::setToolWidget(QWidget* widget)
{
    if (m_toolWidget == widget) {
        return;
    }
    if (m_toolWidget) {
        m_layout->removeWidget(m_toolWidget);
        m_toolWidget->hide();
        m_toolWidget->deleteLater();
    }
    m_toolWidget = widget;
    if (widget) {
        widget->setProperty("capturePanelGroup", true);
        widget->setAttribute(Qt::WA_StyledBackground);
        widget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_layout->insertWidget(1, widget);
    }
}

void SidePanelWidget::setShapeType(CaptureTool::Type type)
{
    auto* option = m_shapeOptions->button(type);
    m_shapePicker->setVisible(option != nullptr);
    if (option) {
        option->setChecked(true);
    }
}

void SidePanelWidget::onColorChanged(const QColor& color)
{
    m_picker->setColor(color);
    if (!m_counterPicker->isHidden()) {
        refreshCounterPreviews(color);
    }
}

void SidePanelWidget::setCounterStyle(std::optional<CounterStyle> style,
                                      const QColor& color)
{
    m_counterPicker->setVisible(style.has_value());
    if (style) {
        refreshCounterPreviews(color);
        m_counterOptions->button(static_cast<int>(*style))->setChecked(true);
    }
}

QString SidePanelWidget::counterStyleName(CounterStyle style)
{
    switch (style) {
        case CounterStyle::SolidCircle:
            return tr("Solid Circle");
        case CounterStyle::OutlineCircle:
            return tr("Outline Circle");
        case CounterStyle::RoundedSquare:
            return tr("Rounded Square");
        case CounterStyle::Diamond:
            return tr("Diamond");
        case CounterStyle::MapPin:
            return tr("Map Pin");
        case CounterStyle::OutlinedNumber:
            return tr("Outlined Number");
        case CounterStyle::Flag:
            return tr("Flag");
        case CounterStyle::Bookmark:
            return tr("Bookmark");
    }
    return {};
}

void SidePanelWidget::refreshCounterPreviews(const QColor& color)
{
    const qreal dpr = devicePixelRatioF();
    if (m_counterPreviewColor == color && m_counterPreviewDpr == dpr) {
        return;
    }
    m_counterPreviewColor = color;
    m_counterPreviewDpr = dpr;
    for (auto* button : m_counterOptions->buttons()) {
        const auto style = counterStyleFromId(m_counterOptions->id(button));
        button->setIcon(QIcon(CircleCountTool::stylePreview(style, color,
                                                          counterPreviewEdge, dpr)));
    }
}

void SidePanelWidget::onToolSizeChanged(int t)
{
    const QSignalBlocker sliderBlocker(m_toolSizeSlider);
    const QSignalBlocker spinBlocker(m_toolSizeSpin);
    m_toolSize = qBound(1, t, maxToolSize);
    m_toolSizeSlider->setValue(m_toolSize);
    m_toolSizeSpin->setValue(m_toolSize);
}
