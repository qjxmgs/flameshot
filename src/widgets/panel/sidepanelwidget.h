// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/capturetool.h"
#include "tools/circlecount/counterstyles.h"

#include <QPointer>
#include <QSpinBox>
#include <QWidget>

#include <optional>

class QButtonGroup;
class QVBoxLayout;
class ColorPickerWidget;
class QSlider;

constexpr int maxToolSize = 50;

class SidePanelWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SidePanelWidget(QWidget* parent = nullptr);
    [[nodiscard]] QWidget* toolWidget() const;
    void setToolWidget(QWidget* widget);
    void setShapeType(CaptureTool::Type type);
    void setCounterStyle(std::optional<CounterStyle> style, const QColor& color);

signals:
    void colorChanged(const QColor& color);
    void toolSizeChanged(int size);
    void grabRequested();
    void shapeTypeSelected(CaptureTool::Type type);
    void counterStyleSelected(CounterStyle style);

public slots:
    void onToolSizeChanged(int tool);
    void onColorChanged(const QColor& color);

private:
    static QString counterStyleName(CounterStyle style);
    void refreshCounterPreviews(const QColor& color);

    QVBoxLayout* m_layout;
    QPointer<QWidget> m_toolWidget;
    ColorPickerWidget* m_picker;
    QSpinBox* m_toolSizeSpin;
    QSlider* m_toolSizeSlider;
    QWidget* m_shapePicker;
    QButtonGroup* m_shapeOptions;
    QWidget* m_counterPicker;
    QButtonGroup* m_counterOptions;
    QColor m_counterPreviewColor;
    qreal m_counterPreviewDpr = 0;
    int m_toolSize{};
};
