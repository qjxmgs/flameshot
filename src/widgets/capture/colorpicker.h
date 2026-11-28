// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QScrollArea>

class ColorPickerWidget;

class ColorPicker : public QScrollArea
{
public:
    explicit ColorPicker(QWidget* parent);
    ColorPickerWidget* picker() const { return m_picker; }
    void showAt(const QPoint& position);

private:
    ColorPickerWidget* m_picker;
};
