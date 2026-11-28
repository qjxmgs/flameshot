// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2022 Dearsh Oberoi

#pragma once

#include <QWidget>

class ColorPickerWidget;

class ColorPickerEditor : public QWidget
{
    Q_OBJECT

public:
    explicit ColorPickerEditor(QWidget* parent = nullptr);
    void updateComponents();

private:
    ColorPickerWidget* m_picker;
};
