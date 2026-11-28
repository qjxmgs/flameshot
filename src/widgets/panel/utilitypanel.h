// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/capturetool.h"

#include <QPointer>
#include <QWidget>

class QLabel;
class QListWidget;

class UtilityPanel : public QWidget
{
    Q_OBJECT
public:
    explicit UtilityPanel(QWidget* parent = nullptr);

    void fillCaptureTools(
      const QList<QPointer<CaptureTool>>& captureToolObjectsHistory);
    void setActiveLayer(int index);
    int activeLayerIndex() const;

signals:
    void closeRequested();
    void layerChanged(int layer);
    void layerDeletionRequested(int layer);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QListWidget* m_captureTools;
    QLabel* m_emptyLayers;
};
