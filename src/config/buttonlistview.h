// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "tools/capturetool.h"

#include <QWidget>

class QCheckBox;
class QGridLayout;
class QResizeEvent;

class ButtonListView : public QWidget
{
public:
    explicit ButtonListView(QWidget* parent = nullptr);

    void selectAll();
    void updateComponents();
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void arrangeButtons(int availableWidth);
    void updateActiveButtons(CaptureTool::Type type, bool enabled);

    QGridLayout* m_layout;
    QList<CaptureTool::Type> m_types;
    QList<QCheckBox*> m_buttons;
    int m_cellWidth = 0;
    int m_columns = 0;
};
