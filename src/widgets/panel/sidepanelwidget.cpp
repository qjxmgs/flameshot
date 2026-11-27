// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "sidepanelwidget.h"
#include "utils/pathinfo.h"
#include "widgets/panel/colorgrabwidget.h"

#include <QCheckBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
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

SidePanelWidget::SidePanelWidget(QPixmap* p, QWidget* parent)
  : QWidget(parent)
  , m_layout(new QVBoxLayout(this))
  , m_pixmap(p)
{
    if (parent != nullptr) {
        parent->installEventFilter(this);
    }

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

    auto* colorGroup = addGroup();
    auto* colorLayout = new QVBoxLayout(colorGroup);
    colorLayout->setContentsMargins(8, 7, 8, 8);
    colorLayout->setSpacing(7);
    auto* colorRow = new QHBoxLayout();
    colorRow->setSpacing(6);
    colorRow->addWidget(new QLabel(tr("Color"), colorGroup));

    m_colorLabel = new QLabel(colorGroup);
    m_colorLabel->setMinimumWidth(25);
    m_colorLabel->setFixedHeight(18);
    colorRow->addWidget(m_colorLabel, 1);

    m_colorGrabButton = new QPushButton(
      QIcon(PathInfo::whiteIconPath() + "colorize.svg"), tr("Grab Color"), colorGroup);
    m_colorGrabButton->setIconSize(QSize(14, 14));
    colorRow->addWidget(m_colorGrabButton);
    colorLayout->addLayout(colorRow);

    m_colorWheel = new color_widgets::ColorWheel(colorGroup);
    m_colorWheel->setFixedSize(112, 112);
    m_colorWheel->setColor(m_color);
    colorLayout->addWidget(m_colorWheel, 0, Qt::AlignHCenter);

    m_colorHex = new QLineEdit(colorGroup);
    m_colorHex->setObjectName(QStringLiteral("captureHexInput"));
    m_colorHex->setAlignment(Qt::AlignCenter);
    m_colorHex->setAccessibleName(tr("Hex color"));
    colorLayout->addWidget(m_colorHex);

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
    // color hex editor sigslots
    connect(m_colorHex, &QLineEdit::editingFinished, this, [=, this]() {
#if QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
        if (!QColor::isValidColor(m_colorHex->text())) {
#else
        if (!QColor::isValidColorName(m_colorHex->text())) {
#endif
            m_colorHex->setText(m_color.name(QColor::HexRgb).toUpper());
        } else {
            emit colorChanged(m_colorHex->text());
        }
    });
    // color grab button sigslots
    connect(m_colorGrabButton,
            &QPushButton::pressed,
            this,
            &SidePanelWidget::startColorGrab);
    // color wheel sigslots
    //   re-emit ColorWheel::colorSelected as SidePanelWidget::colorChanged
    connect(m_colorWheel,
            &color_widgets::ColorWheel::colorSelected,
            this,
            &SidePanelWidget::colorChanged);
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
    m_color = color;
    updateColorNoWheel(color);
    m_colorWheel->setColor(color);
}

void SidePanelWidget::onToolSizeChanged(int t)
{
    m_toolSize = qBound(0, t, maxToolSize);
    m_toolSizeSlider->setValue(m_toolSize);
    m_toolSizeSpin->setValue(m_toolSize);
}

void SidePanelWidget::startColorGrab()
{
    if (m_colorGrabber) {
        return;
    }
    m_revertColor = m_color;
    m_colorGrabber = new ColorGrabWidget(m_pixmap);
    connect(m_colorGrabber,
            &ColorGrabWidget::colorUpdated,
            this,
            &SidePanelWidget::onTemporaryColorUpdated);
    connect(m_colorGrabber,
            &ColorGrabWidget::colorGrabbed,
            this,
            &SidePanelWidget::onColorGrabFinished);
    connect(m_colorGrabber,
            &ColorGrabWidget::grabAborted,
            this,
            &SidePanelWidget::onColorGrabAborted);

    emit colorGrabActiveChanged(true);
    m_colorGrabber->startGrabbing();
}

void SidePanelWidget::onColorGrabFinished(const QColor& color)
{
    m_color = color;
    m_colorGrabber = nullptr;
    emit colorGrabActiveChanged(false);
    emit colorChanged(m_color);
}

void SidePanelWidget::onColorGrabAborted()
{
    m_colorGrabber = nullptr;
    emit colorGrabActiveChanged(false);
    // Restore color that was selected before we started grabbing
    onColorChanged(m_revertColor);
}

void SidePanelWidget::onTemporaryColorUpdated(const QColor& color)
{
    updateColorNoWheel(color);
}

void SidePanelWidget::updateColorNoWheel(const QColor& c)
{
    m_colorLabel->setStyleSheet(QStringLiteral("QLabel { background-color: %1; "
                                              "border: 1px solid #686e7b; "
                                              "border-radius: 4px; }")
                                .arg(c.name()));
    m_colorHex->setText(c.name(QColor::HexRgb).toUpper());
}

bool SidePanelWidget::eventFilter(QObject* obj, QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        // Override Escape shortcut from CaptureWidget
        auto* e = static_cast<QKeyEvent*>(event);
        if (e->key() == Qt::Key_Escape && m_colorHex->hasFocus()) {
            m_colorHex->clearFocus();
            e->accept();
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonPress) {
        // Clicks outside of the Color Hex editor
        m_colorHex->clearFocus();
    }
    return QWidget::eventFilter(obj, event);
}

void SidePanelWidget::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_colorHex->clearFocus();
}
