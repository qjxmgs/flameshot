// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2022 Dearsh Oberoi

#pragma once

#include <QColor>
#include <QVector>
#include <QWidget>

class ColorPlane;
class PresetList;
class QLabel;
class QLineEdit;
class QPushButton;

class ColorPickerWidget : public QWidget
{
    Q_OBJECT

public:
    static constexpr int preferredWidth = 264;

    explicit ColorPickerWidget(QWidget* parent = nullptr, bool managePresets = false);
    void setColor(const QColor& color);
    void setAccent(const QColor& color);
    void grabDesktopColor();
    static const QVector<QColor>& getDefaultSmallColorPalette();
    static const QVector<QColor>& getDefaultLargeColorPalette();

signals:
    void colorPreviewed(const QColor& color);
    void colorSelected(const QColor& color);
    void grabRequested();

protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void refreshColor();
    void refreshPresets();
    void refreshPresetCycle();
    bool commitHex();
    void applyColor(const QColor& color);
    void addPreset();
    void replacePreset();
    void deletePreset(QColor color);
    void movePreset(int source, int target, int dropZone);
    void selectPreset(int row);
    void updatePresetActions();

    ColorPlane* m_plane;
    PresetList* m_presets;
    QLabel* m_chip;
    QLineEdit* m_hex;
    QPushButton* m_grab;
    QPushButton* m_cycle;
    QPushButton* m_add;
    QPushButton* m_replace{ nullptr };
    QPushButton* m_delete{ nullptr };
    QLabel* m_status;
    QColor m_color;
    QColor m_presetToEdit;
    QColor m_accent;
    QVector<QColor> m_colors;
    bool m_grabbingDesktop{ false };
};
