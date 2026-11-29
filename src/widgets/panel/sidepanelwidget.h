// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QPointer>
#include <QSpinBox>
#include <QWidget>

class QVBoxLayout;
class ColorPickerWidget;
class QSlider;
class QCheckBox;

constexpr int maxToolSize = 50;

class SidePanelWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SidePanelWidget(QWidget* parent = nullptr);
    [[nodiscard]] QWidget* toolWidget() const;
    void setToolWidget(QWidget* widget);
    void setGridSettings(bool display, int spacing);

signals:
    void colorChanged(const QColor& color);
    void toolSizeChanged(int size);
    void grabRequested();
    void displayGridChanged(bool display);
    void gridSizeChanged(int size);

public slots:
    void onToolSizeChanged(int tool);
    void onColorChanged(const QColor& color);

private:
    QVBoxLayout* m_layout;
    QPointer<QWidget> m_toolWidget;
    ColorPickerWidget* m_picker;
    QSpinBox* m_toolSizeSpin;
    QSlider* m_toolSizeSlider;
    int m_toolSize{};
    QCheckBox* m_gridCheck{ nullptr };
    QSpinBox* m_gridSizeSpin{ nullptr };
};
