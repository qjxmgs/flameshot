// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "selectiontool.h"

#include <QPainter>

SelectionTool::SelectionTool(QObject* parent)
  : AbstractTwoPointTool(parent)
{
    m_supportsDiagonalAdj = true;
}

bool SelectionTool::closeOnButtonPressed() const
{
    return false;
}

QIcon SelectionTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) + "square-outline.svg");
}
QString SelectionTool::name() const
{
    return tr("Rectangular Selection");
}

CaptureTool::Type SelectionTool::type() const
{
    return CaptureTool::TYPE_SELECTION;
}

QString SelectionTool::description() const
{
    return tr("Set Selection as the paint tool");
}

CaptureTool* SelectionTool::copy(QObject* parent)
{
    auto* tool = new SelectionTool(parent);
    copyParams(this, tool);
    return tool;
}

void SelectionTool::process(QPainter& painter, const QPixmap& pixmap)
{
    Q_UNUSED(pixmap)
    const auto [start, end] = points();
    const QPoint topLeft(qMin(start.x(), end.x()), qMin(start.y(), end.y()));
    const QPoint bottomRight(qMax(start.x(), end.x()), qMax(start.y(), end.y()));

    painter.save();
    // Keep the outline identical on the capture widget and the saved pixmap.
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(
      QPen(color(), size(), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRect(topLeft, bottomRight));
    painter.restore();
}

void SelectionTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
}
