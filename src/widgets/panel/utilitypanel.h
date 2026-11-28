// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/capturetool.h"

#include <QPointer>
#include <QWidget>

class QLabel;
class LayerList;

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
    void layerOrderRequested(int source, int destination, bool exchange);

protected:
    void mousePressEvent(QMouseEvent* event) override;

private:
    LayerList* m_captureTools;
    QLabel* m_emptyLayers;
};
