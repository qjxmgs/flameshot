// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "circlecounttool.h"
#include "utils/colorutils.h"
#include "utils/confighandler.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

namespace {
constexpr int outlinePadding = 2;
constexpr int radiusOffset = 15;
constexpr int minCounter = 1;

struct BadgeGeometry
{
    QPainterPath silhouette;
    QRectF numberBounds{ -0.68, -0.60, 1.36, 1.20 };
};

BadgeGeometry badgeGeometry(CounterStyle style)
{
    BadgeGeometry badge;
    auto& shape = badge.silhouette;
    switch (style) {
        case CounterStyle::SolidCircle:
        case CounterStyle::OutlineCircle:
            shape.addEllipse(QPointF(), 1, 1);
            break;
        case CounterStyle::RoundedSquare:
            shape.addRoundedRect(QRectF(-0.94, -0.94, 1.88, 1.88), 0.30, 0.30);
            break;
        case CounterStyle::Diamond:
            shape.moveTo(0, -1.06);
            shape.lineTo(1.06, 0);
            shape.lineTo(0, 1.06);
            shape.lineTo(-1.06, 0);
            shape.closeSubpath();
            badge.numberBounds = QRectF(-0.64, -0.50, 1.28, 1.00);
            break;
        case CounterStyle::MapPin:
            shape.moveTo(0, 1.12);
            shape.cubicTo(-0.20, 0.90, -0.87, 0.19, -0.87, -0.24);
            shape.cubicTo(-0.87, -1.38, 0.87, -1.38, 0.87, -0.24);
            shape.cubicTo(0.87, 0.19, 0.20, 0.90, 0, 1.12);
            shape.closeSubpath();
            badge.numberBounds = QRectF(-0.68, -0.86, 1.36, 1.12);
            break;
        case CounterStyle::OutlinedNumber:
            badge.numberBounds = QRectF(-0.82, -0.80, 1.64, 1.60);
            break;
        case CounterStyle::Flag:
            shape.addRoundedRect(QRectF(-1.04, -1.02, 0.14, 2.10), 0.07, 0.07);
            shape.addRect(QRectF(-0.81, -0.90, 1.85, 1.29));
            badge.numberBounds = QRectF(-0.65, -0.77, 1.53, 1.03);
            break;
        case CounterStyle::Bookmark:
            shape.moveTo(-0.79, -1.02);
            shape.lineTo(0.79, -1.02);
            shape.lineTo(0.79, 1.03);
            shape.lineTo(0, 0.54);
            shape.lineTo(-0.79, 1.03);
            shape.closeSubpath();
            badge.numberBounds = QRectF(-0.64, -0.79, 1.28, 1.14);
            break;
    }
    return badge;
}

QRectF badgeBounds(CounterStyle style, int radius)
{
    const auto badge = badgeGeometry(style);
    const auto bounds = badge.silhouette.isEmpty()
                          ? badge.numberBounds
                          : badge.silhouette.boundingRect();
    const auto scaled = QTransform::fromScale(radius, radius).mapRect(bounds);
    const qreal padding = style == CounterStyle::SolidCircle
                            ? outlinePadding + 1
                            : qMax(2.0, radius * 0.08);
    return scaled.adjusted(-padding, -padding, padding, padding);
}

void drawPointer(QPainter& painter,
                 const QPoint& offset,
                 int radius,
                 CounterStyle style,
                 const QColor& color,
                 const QPainterPath& interior)
{
    const QLineF line{ QPointF(), QPointF(offset) };
    if (line.length() <= radius) {
        return;
    }

    const bool classic = style == CounterStyle::SolidCircle;
    QLineF normal = line.normalVector();
    normal.setLength(classic ? radius : radius * 0.30);
    const QPointF side = classic ? QPointF(normal.p2().toPoint()) : normal.p2();
    QPainterPath pointer;
    pointer.moveTo(QPointF());
    pointer.lineTo(side);
    pointer.lineTo(offset);
    pointer.lineTo(-side);
    pointer.closeSubpath();
    if (!interior.isEmpty()) {
        pointer = pointer.subtracted(interior);
    }

    painter.setPen(classic ? QPen(color, 0) : QPen(Qt::NoPen));
    painter.setBrush(color);
    painter.drawPath(pointer);
}

void drawNumber(QPainter& painter,
                const QString& number,
                const QRectF& bounds,
                int fontSize,
                const QColor& fill,
                const QPen& outline = Qt::NoPen)
{
    auto font = painter.font();
    font.setBold(true);
    font.setPixelSize(fontSize);
    while (fontSize > 1 &&
           QFontMetricsF(font, painter.device()).horizontalAdvance(number) >
             bounds.width()) {
        font.setPixelSize(--fontSize);
    }
    if (outline.style() == Qt::NoPen) {
        painter.setFont(font);
        painter.setPen(fill);
        painter.drawText(bounds, Qt::AlignCenter, number);
        return;
    }

    QPainterPath glyphs;
    glyphs.addText(QPointF(), font, number);
    glyphs.translate(bounds.center() - glyphs.boundingRect().center());
    QPen fittedOutline = outline;
    fittedOutline.setWidthF(qMin(outline.widthF(), fontSize * 0.13));
    painter.strokePath(glyphs, fittedOutline);
    painter.fillPath(glyphs, fill);
}

void drawClassicBadge(QPainter& painter,
                      int radius,
                      const QColor& color,
                      const QColor& foreground,
                      const QColor& contrast,
                      const QString& number)
{
    if (ConfigHandler().drawCircleCounterOutline()) {
        painter.setPen(foreground);
        painter.setBrush(contrast);
        const int outlineRadius = radius + outlinePadding;
        painter.drawEllipse(QPoint(), outlineRadius, outlineRadius);
    } else {
        painter.setPen(Qt::NoPen);
    }
    painter.setBrush(color);
    painter.drawEllipse(QPoint(), radius, radius);

    const QRect bounds(-radius / 2, -radius / 2, radius, radius);
    auto font = painter.font();
    font.setBold(true);
    for (int fontSize = radius; fontSize > 0; --fontSize) {
        font.setPixelSize(fontSize);
        painter.setFont(font);
        if (painter.boundingRect(bounds, Qt::AlignCenter, number).width() <=
            bounds.width()) {
            break;
        }
    }
    painter.setPen(foreground);
    painter.drawText(bounds, Qt::AlignCenter, number);
}

void paintBadge(QPainter& painter,
                CounterStyle style,
                const QPoint& center,
                const QPoint& offset,
                int radius,
                const QColor& color,
                int count)
{
    const bool darkColor = ColorUtils::colorIsDark(color);
    const QColor foreground = darkColor ? Qt::white : Qt::black;
    const QColor contrast = darkColor ? Qt::black : Qt::white;
    const QString number = QString::number(count);
    const auto geometry = badgeGeometry(style);
    const auto scale = QTransform::fromScale(radius, radius);
    const auto silhouette = scale.map(geometry.silhouette);
    const auto numberBounds = scale.mapRect(geometry.numberBounds);
    const bool hollow = style == CounterStyle::OutlineCircle;
    const bool outlinedNumber = style == CounterStyle::OutlinedNumber;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.translate(center);

    QPainterPath interior;
    if (hollow) {
        interior = silhouette;
    } else if (outlinedNumber) {
        interior.addRect(numberBounds);
    }
    drawPointer(painter, offset, radius, style, color, interior);

    if (style == CounterStyle::SolidCircle) {
        drawClassicBadge(painter, radius, color, foreground, contrast, number);
    } else if (outlinedNumber) {
        const QPen pen(color, qMax(1.5, radius * 0.13), Qt::SolidLine,
                       Qt::RoundCap, Qt::RoundJoin);
        const QColor fill = color.lightnessF() > 0.75 ? Qt::black : Qt::white;
        drawNumber(painter, number, numberBounds, qRound(radius * 1.90), fill, pen);
    } else if (hollow) {
        painter.setPen(QPen(color, qMax(1.5, radius * 0.12)));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(silhouette);
        const QPen pen(Qt::black, qMax(0.85, radius * 0.055), Qt::SolidLine,
                       Qt::RoundCap, Qt::RoundJoin);
        drawNumber(painter, number, numberBounds, radius, Qt::white, pen);
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(silhouette);
        drawNumber(painter, number, numberBounds, radius, foreground);
    }
    painter.restore();
}
}

CircleCountTool::CircleCountTool(QObject* parent)
  : AbstractTwoPointTool(parent)
  , m_valid(false)
{}

QIcon CircleCountTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) + "circlecount-outline.svg");
}

QString CircleCountTool::info()
{
    return QStringLiteral("%1 - %2").arg(name(), QString::number(count()));
}

bool CircleCountTool::isValid() const
{
    return m_valid;
}

QRect CircleCountTool::mousePreviewRect(const CaptureContext& context) const
{
    return badgeBounds(context.counterStyle, context.toolSize + radiusOffset)
      .translated(context.mousePos)
      .toAlignedRect();
}

QRect CircleCountTool::boundingRect() const
{
    if (!isValid()) {
        return {};
    }
    const auto [center, end] = points();
    const int radius = size() + radiusOffset;
    auto bounds = badgeBounds(m_style, radius).translated(center).toAlignedRect();
    if (QLineF(center, end).length() > radius) {
        constexpr int pointerPadding = 2;
        bounds |= QRect(end, end).adjusted(-pointerPadding, -pointerPadding,
                                           pointerPadding, pointerPadding);
    }
    return bounds;
}

QString CircleCountTool::name() const
{
    return tr("Circle Counter");
}

CaptureTool::Type CircleCountTool::type() const
{
    return CaptureTool::TYPE_CIRCLECOUNT;
}

void CircleCountTool::copyParams(const CircleCountTool* from,
                                 CircleCountTool* to)
{
    AbstractTwoPointTool::copyParams(from, to);
    to->setCount(from->count());
    to->m_valid = from->m_valid;
    to->m_style = from->m_style;
}

QString CircleCountTool::description() const
{
    return tr("Add an autoincrementing counter bubble");
}

CaptureTool* CircleCountTool::copy(QObject* parent)
{
    auto* tool = new CircleCountTool(parent);
    copyParams(this, tool);
    return tool;
}

void CircleCountTool::process(QPainter& painter, const QPixmap& pixmap)
{
    Q_UNUSED(pixmap)
    const auto [center, end] = points();
    paintBadge(painter, m_style, center, end - center, size() + radiusOffset,
               color(), count());
}

void CircleCountTool::paintMousePreview(QPainter& painter,
                                        const CaptureContext& context)
{
    painter.save();
    painter.setOpacity(0.35);
    paintBadge(painter, context.counterStyle, context.mousePos, QPoint(),
               context.toolSize + radiusOffset, context.color, context.circleCount);
    painter.restore();
}

QPixmap CircleCountTool::stylePreview(CounterStyle style,
                                     const QColor& color,
                                     int edge,
                                     qreal devicePixelRatio)
{
    QPixmap preview(QSize(edge, edge) * devicePixelRatio);
    preview.setDevicePixelRatio(devicePixelRatio);
    preview.fill(Qt::transparent);
    QPainter painter(&preview);
    constexpr int radius = 1 + radiusOffset;
    const QSizeF extent = preview.deviceIndependentSize();
    const qreal scale = qMin(extent.width(), extent.height()) /
                        (2.0 * (radius * 1.12 + outlinePadding));
    painter.translate(extent.width() / 2, extent.height() / 2);
    painter.scale(scale, scale);
    paintBadge(painter, style, QPoint(), QPoint(), radius, color, 1);
    painter.end();
    return preview;
}

bool CircleCountTool::handleMouseWheelEvent(int delta,
                                            bool adjustmentButtonPressed,
                                            CaptureContext& ctx)
{
    if (adjustmentButtonPressed) {
        ctx.circleCount = qBound(minCounter, ctx.circleCount + delta, maxCount);
    }
    return adjustmentButtonPressed;
}

void CircleCountTool::drawStart(const CaptureContext& context)
{
    setCount(context.circleCount);
    m_style = context.counterStyle;
    // The capture context owns the sequence across all counter styles.
    auto& ctx = const_cast<CaptureContext&>(context);
    ctx.circleCount = qBound(minCounter, ctx.circleCount + 1, maxCount);
    AbstractTwoPointTool::drawStart(context);
    m_valid = true;
}

void CircleCountTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
}
