// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QComboBox>
#include <QWidget>

class ExtendedSlider;
class QLabel;
class QVBoxLayout;
class ButtonListView;
class UIcolorEditor;
class ColorPickerEditor;

class VisualsEditor : public QWidget
{
    Q_OBJECT
public:
    explicit VisualsEditor(QWidget* parent = nullptr);

public slots:
    void updateComponents();

private:
    QVBoxLayout* m_layout;

    UIcolorEditor* m_colorEditor;

    ColorPickerEditor* m_colorpickerEditor;

    ButtonListView* m_buttonList;
    ExtendedSlider* m_opacitySlider;
    QLabel* m_opacityValue;

    QComboBox* m_selectTranslation;

    void initWidgets();
    void initOpacitySlider();
    void initTranslations();
};
