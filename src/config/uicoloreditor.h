// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "QtColorWidgets/color_wheel.hpp"

#include <QWidget>
#include <array>

class QGridLayout;
class QLineEdit;
class QToolButton;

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
    color_widgets::ColorWheel* m_colorWheel;
    std::array<QColor, ColorRoleCount> m_colors;
    std::array<QToolButton*, ColorRoleCount> m_swatches;
    std::array<QLineEdit*, ColorRoleCount> m_hexFields;
};
