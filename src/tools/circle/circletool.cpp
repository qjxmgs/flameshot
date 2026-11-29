// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "circletool.h"

#include <QPainter>

CircleTool::CircleTool(QObject* parent, bool filled)
  : AbstractTwoPointTool(parent)
  , m_filled(filled)
{
    m_supportsDiagonalAdj = true;
}

QIcon CircleTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) +
                 (m_filled ? "circle-filled.svg" : "circle-outline.svg"));
}
QString CircleTool::name() const
{
    return m_filled ? tr("Filled Circle") : tr("Hollow Circle");
}

CaptureTool::Type CircleTool::type() const
{
    return m_filled ? CaptureTool::TYPE_FILLED_CIRCLE : CaptureTool::TYPE_CIRCLE;
}

QString CircleTool::description() const
{
    return tr("Set the Circle as the paint tool");
}

CaptureTool* CircleTool::copy(QObject* parent)
{
    auto* tool = new CircleTool(parent, m_filled);
    copyParams(this, tool);
    return tool;
}

void CircleTool::process(QPainter& painter, const QPixmap& pixmap)
{
    Q_UNUSED(pixmap)
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (m_filled) {
        const qreal offset = size() / 2.0;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color());
        const QRectF bounds = QRectF(pointRect()).adjusted(
          -offset, -offset, offset, offset);
        painter.drawEllipse(bounds);
    } else {
        painter.setPen(QPen(color(), size()));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(pointRect());
    }
    painter.restore();
}

void CircleTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
}
