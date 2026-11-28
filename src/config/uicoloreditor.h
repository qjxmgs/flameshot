// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QWidget>
#include <array>

class QGridLayout;
class QLineEdit;
class QToolButton;
class ColorPickerWidget;

class UIcolorEditor : public QWidget
{
    Q_OBJECT
public:
    explicit UIcolorEditor(QWidget* parent = nullptr);

    void updateComponents();

private:
    enum ColorRole
    {
        Main,
        Contrast,
        ColorRoleCount
    };

    void addColorRow(QGridLayout* layout, ColorRole role, const QString& title);
    void selectColor(ColorRole role);
    void updateSwatch(ColorRole role);
    void saveColor(ColorRole role);

    ColorRole m_activeRole = Main;
    ColorPickerWidget* m_picker;
    std::array<QColor, ColorRoleCount> m_colors;
    std::array<QToolButton*, ColorRoleCount> m_swatches;
    std::array<QLineEdit*, ColorRoleCount> m_hexFields;
};
