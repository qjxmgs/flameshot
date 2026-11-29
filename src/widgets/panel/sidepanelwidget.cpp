// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "sidepanelwidget.h"
#include "widgets/colorpickerwidget.h"

#include <QCheckBox>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

namespace {

class GridSwitch : public QCheckBox
{
public:
    explicit GridSwitch(QWidget* parent)
      : QCheckBox(parent)
    {
        setFixedSize(30, 18);
    }

protected:
    bool hitButton(const QPoint& position) const override
    {
        return rect().contains(position);
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF track(1, 2, 28, 14);
        const QColor accent = palette().color(QPalette::Highlight);
        painter.setPen(hasFocus() ? accent : QColor("#666c7b"));
        painter.setBrush(isChecked() ? accent : QColor("#484d59"));
        painter.drawRoundedRect(track, 7, 7);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#f0f2f8"));
        painter.drawEllipse(QRectF(isChecked() ? 17 : 3, 4, 10, 10));
    }
};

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

    auto* gridGroup = addGroup();
    auto* gridRow = new QHBoxLayout(gridGroup);
    gridRow->setContentsMargins(8, 6, 8, 6);
    gridRow->setSpacing(6);
    auto* gridLabel = new QLabel(tr("Display grid"), gridGroup);
    gridLabel->setWordWrap(true);
    m_gridCheck = new GridSwitch(gridGroup);
    m_gridCheck->setAccessibleName(gridLabel->text());
    m_gridCheck->setToolTip(gridLabel->text());
    gridLabel->setBuddy(m_gridCheck);
    m_gridSizeSpin = new QSpinBox(gridGroup);
    m_gridSizeSpin->setRange(5, 50);
    m_gridSizeSpin->setSingleStep(5);
    m_gridSizeSpin->setValue(10);
    m_gridSizeSpin->setDisabled(true);
    m_gridSizeSpin->setFixedWidth(56);
    m_gridSizeSpin->setAccessibleName(tr("Grid spacing"));
    gridRow->addWidget(gridLabel, 1);
    gridRow->addWidget(m_gridCheck);
    gridRow->addWidget(m_gridSizeSpin);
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
    // Grid feature
    connect(m_gridCheck, &QCheckBox::clicked, this, [=, this](bool b) {
        this->m_gridSizeSpin->setEnabled(b);
        emit this->displayGridChanged(b);
    });
    connect(m_gridSizeSpin,
            qOverload<int>(&QSpinBox::valueChanged),
            this,
            &SidePanelWidget::gridSizeChanged);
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

void SidePanelWidget::onColorChanged(const QColor& color)
{
    m_picker->setColor(color);
}

void SidePanelWidget::onToolSizeChanged(int t)
{
    const QSignalBlocker sliderBlocker(m_toolSizeSlider);
    const QSignalBlocker spinBlocker(m_toolSizeSpin);
    m_toolSize = qBound(1, t, maxToolSize);
    m_toolSizeSlider->setValue(m_toolSize);
    m_toolSizeSpin->setValue(m_toolSize);
}

void SidePanelWidget::setGridSettings(bool display, int spacing)
{
    const QSignalBlocker switchBlocker(m_gridCheck);
    const QSignalBlocker sizeBlocker(m_gridSizeSpin);
    m_gridCheck->setChecked(display);
    m_gridSizeSpin->setValue(spacing);
    m_gridSizeSpin->setEnabled(display);
}
