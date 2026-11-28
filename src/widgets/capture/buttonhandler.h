// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QObject>
#include <QRect>
#include <QVector>

class CaptureToolButton;

class ButtonHandler : public QObject
{
    Q_OBJECT

public:
    explicit ButtonHandler(QObject* parent = nullptr);

    void setButtons(const QVector<CaptureToolButton*>& buttons);
    void updateScreenRegions(const QVector<QRect>& rects);
    void updateScreenRegions(const QRect& rect);
    void updatePosition(const QRect& selection,
                        const QRect& captureArea,
                        const QVector<QRect>& obstacles);

    bool buttonsAreInside() const;
    bool contains(const QPoint& p) const;

    void hide();
    void show();

private:
    QVector<CaptureToolButton*> m_buttons;
    QVector<CaptureToolButton*> m_placedButtons;
    QVector<QRect> m_screenRegions;
    bool m_showButtons = false;
    bool m_buttonsAreInside = false;
};
