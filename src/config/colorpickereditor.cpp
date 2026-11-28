// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2022 Dearsh Oberoi

#include "colorpickereditor.h"
#include "utils/confighandler.h"
#include "widgets/colorpickerwidget.h"

#include <QVBoxLayout>

ColorPickerEditor::ColorPickerEditor(QWidget* parent)
  : QWidget(parent)
  , m_picker(new ColorPickerWidget(this, true))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 10);
    m_picker->setFixedWidth(ColorPickerWidget::preferredWidth);
    m_picker->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
    layout->addWidget(m_picker, 0, Qt::AlignHCenter | Qt::AlignTop);
    layout->addStretch();
    connect(m_picker, &ColorPickerWidget::grabRequested,
            m_picker, &ColorPickerWidget::grabDesktopColor);
}

void ColorPickerEditor::updateComponents()
{
    m_picker->setAccent(ConfigHandler().uiColor());
}
