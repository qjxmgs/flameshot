// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "capturebutton.h"
#include "tools/capturetool.h"

#include <QMap>
#include <QPixmap>
#include <QPointF>
#include <QVariantAnimation>
#include <QVector>

class QWidget;
class QPaintEvent;
class QPropertyAnimation;

class CaptureToolButton : public CaptureButton
{
    Q_OBJECT

public:
    explicit CaptureToolButton(const CaptureTool::Type,
                               QWidget* parent = nullptr);
    ~CaptureToolButton();

    static const QList<CaptureTool::Type>& getIterableButtonTypes();
    static int getPriorityByButton(CaptureTool::Type);

    QString name() const;
    QString description() const;
    CaptureTool* tool() const;

    void setActive(bool active);
    void setDarkBackdrop(bool dark);
    void animatedShow();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void mousePressEvent(QMouseEvent* e) override;
    static QList<CaptureTool::Type> iterableButtonTypes;

    CaptureTool* m_tool;

signals:
    void pressedButtonLeftClick(CaptureToolButton*);
    void pressedButtonRightClick(CaptureToolButton*);

private:
    CaptureToolButton(QWidget* parent = nullptr);
    CaptureTool::Type m_buttonType;

    QPropertyAnimation* m_emergeAnimation;
    QVariantAnimation m_haloAnimation;

    const QColor m_themeColor;
    const QColor m_activeColor;
    QPixmap m_centeredGlyph;
    QColor m_glyphColor;
    QPointF m_glyphPixelCenter;
    qint64 m_glyphCacheKey = 0;
    bool m_active = false;
    bool m_darkBackdrop = true;

    void initButton();
};
