// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "uicoloreditor.h"
#include "utils/confighandler.h"
#include "widgets/colorpickerwidget.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QRegularExpressionValidator>
#include <QToolButton>

UIcolorEditor::UIcolorEditor(QWidget* parent)
  : QWidget(parent)
  , m_picker(new ColorPickerWidget(this))
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(15, 10, 15, 10);
    layout->setSpacing(22);

    m_picker->setFixedWidth(ColorPickerWidget::preferredWidth);
    m_picker->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
    layout->addStretch();
    layout->addWidget(m_picker, 0, Qt::AlignVCenter);

    auto* fields = new QGridLayout();
    fields->setVerticalSpacing(10);
    addColorRow(fields, Main, tr("Main Color"));
    addColorRow(fields, Contrast, tr("Contrast Color"));
    layout->addLayout(fields);
    layout->setAlignment(fields, Qt::AlignVCenter);
    layout->addStretch();

    const auto preview = [this](const QColor& color) {
        m_colors[m_activeRole] = color;
        updateSwatch(m_activeRole);
        m_hexFields[m_activeRole]->setText(color.name());
    };
    connect(m_picker, &ColorPickerWidget::colorPreviewed, this, preview);
    connect(m_picker, &ColorPickerWidget::colorSelected, this,
            [this, preview](const QColor& color) {
                preview(color);
                saveColor(m_activeRole);
            });
    connect(m_picker, &ColorPickerWidget::grabRequested,
            m_picker, &ColorPickerWidget::grabDesktopColor);
    updateComponents();
}

void UIcolorEditor::addColorRow(QGridLayout* layout,
                                ColorRole role,
                                const QString& title)
{
    auto* label = new QLabel(title, this);
    auto* swatch = new QToolButton(this);
    auto* hex = new QLineEdit(this);
    label->setBuddy(hex);
    swatch->setCheckable(true);
    swatch->setAccessibleName(title);
    swatch->setToolTip(title);
    swatch->setIconSize(QSize(20, 20));
    swatch->setObjectName(QStringLiteral("settingsSwatch"));
    hex->setMaxLength(7);
    hex->setFixedWidth(90);
    hex->setValidator(new QRegularExpressionValidator(
      QRegularExpression(QStringLiteral("#[0-9A-Fa-f]{6}")), hex));
    layout->addWidget(label, role, 0);
    layout->addWidget(swatch, role, 1);
    layout->addWidget(hex, role, 2);
    m_swatches[role] = swatch;
    m_hexFields[role] = hex;

    connect(
      swatch, &QToolButton::clicked, this, [this, role] { selectColor(role); });
    connect(hex, &QLineEdit::textEdited, this, [this, role, hex] {
        if (hex->hasAcceptableInput()) {
            m_colors[role] = QColor(hex->text());
            selectColor(role);
            updateSwatch(role);
            saveColor(role);
        }
    });
    connect(hex, &QLineEdit::editingFinished, this, [this, role, hex] {
        hex->setText(m_colors[role].name());
    });
}

void UIcolorEditor::selectColor(ColorRole role)
{
    m_activeRole = role;
    m_swatches[Main]->setChecked(role == Main);
    m_swatches[Contrast]->setChecked(role == Contrast);
    m_picker->setColor(m_colors[role]);
}

void UIcolorEditor::updateSwatch(ColorRole role)
{
    // Rasterize at the display scale to keep the color sample crisp.
    const qreal scale = m_swatches[role]->devicePixelRatioF();
    QPixmap preview(QSize(20, 20) * scale);
    preview.setDevicePixelRatio(scale);
    preview.fill(Qt::transparent);
    {
        QPainter painter(&preview);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QColor("#879ab2"));
        painter.setBrush(m_colors[role]);
        painter.drawRoundedRect(QRectF(1, 1, 18, 18), 4, 4);
    }
    m_swatches[role]->setIcon(QIcon(preview));
}

void UIcolorEditor::updateComponents()
{
    ConfigHandler config;
    const std::array<QColor, ColorRoleCount> colors{ config.uiColor(),
                                                     config.contrastUiColor() };
    m_picker->setAccent(colors[Main]);
    for (const auto role : { Main, Contrast }) {
        if (m_colors[role] != colors[role]) {
            m_colors[role] = colors[role];
            updateSwatch(role);
            m_hexFields[role]->setText(colors[role].name());
        }
    }
    selectColor(m_activeRole);
}

void UIcolorEditor::saveColor(ColorRole role)
{
    ConfigHandler config;
    if (role == Main) {
        config.setUiColor(m_colors[role]);
    } else {
        config.setContrastUiColor(m_colors[role]);
    }
}
