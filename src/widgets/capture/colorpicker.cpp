// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "colorpicker.h"
#include "widgets/colorpickerwidget.h"

ColorPicker::ColorPicker(QWidget* parent)
  : QScrollArea(parent)
  , m_picker(new ColorPickerWidget())
{
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    setWidgetResizable(true);
    setWidget(m_picker);
    viewport()->setAutoFillBackground(false);
    m_picker->setAutoFillBackground(false);
}

void ColorPicker::showAt(const QPoint& position)
{
    const QSize bounds = parentWidget()->size();
    const int desiredWidth = qMin(ColorPickerWidget::preferredWidth, bounds.width());
    const int desiredHeight = m_picker->heightForWidth(desiredWidth);
    resize(desiredWidth, qMin(bounds.height(), desiredHeight));
    move(qBound(0, position.x() - width() / 2, bounds.width() - width()),
         qBound(0, position.y() - height() / 2, bounds.height() - height()));
    raise();
    show();
}
