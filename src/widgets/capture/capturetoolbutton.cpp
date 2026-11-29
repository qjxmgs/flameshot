// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturetoolbutton.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"

#include <QIcon>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>

namespace {
constexpr int glyphOversampling = 4;

QColor glassShade(const QColor& theme, float lightness, int alpha = 255)
{
    return QColor::fromHslF(
      theme.hslHueF(), theme.hslSaturationF(), lightness, alpha / 255.0f);
}

QPointF glyphAlignmentCenter(const QImage& glyph)
{
    const QImage alpha = glyph.convertToFormat(QImage::Format_Alpha8);
    QRect bounds;
    QPointF weightedCenter;
    qreal totalCoverage = 0;
    for (int y = 0; y < alpha.height(); ++y) {
        const auto* row = alpha.constScanLine(y);
        for (int x = 0; x < alpha.width(); ++x) {
            if (row[x] != 0) {
                bounds |= QRect(x, y, 1, 1);
                weightedCenter += QPointF(x + 0.5, y + 0.5) * row[x];
                totalCoverage += row[x];
            }
        }
    }
    const QPointF center = QRectF(bounds).center();
    if (totalCoverage == 0) {
        return center;
    }

    // Balance heavier parts of asymmetric symbols while keeping their outlines centered.
    const QPointF correction = (weightedCenter / totalCoverage - center) * 0.22;
    constexpr qreal limit = 0.25 * glyphOversampling;
    return center + QPointF(qBound(-limit, correction.x(), limit),
                            qBound(-limit, correction.y(), limit));
}

QPixmap rasterizeCenteredGlyph(const QPixmap& source,
                               const QSize& pixelSize,
                               const QPointF& pixelCenter,
                               qreal scale,
                               const QColor& color)
{
    QImage glyph = source.toImage();
    const QPointF glyphCenter = glyphAlignmentCenter(glyph);
    glyph.setDevicePixelRatio(1.0);

    QImage canvas(pixelSize * glyphOversampling,
                  QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter placement(&canvas);
    placement.drawImage((pixelCenter * glyphOversampling - glyphCenter).toPoint(),
                        glyph);
    placement.end();

    QImage centered = canvas.scaled(
      pixelSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPainter tint(&centered);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(centered.rect(), color);
    tint.end();
    centered.setDevicePixelRatio(scale);
    return QPixmap::fromImage(centered);
}
} // namespace

// Button represents a single button of the capture widget, it can enable
// multiple functionality.

CaptureToolButton::CaptureToolButton(const CaptureTool::Type t, QWidget* parent)
  : CaptureButton(parent)
  , m_tool(nullptr)
  , m_buttonType(t)
  , m_emergeAnimation(nullptr)
  , m_themeColor(ConfigHandler().uiColor())
  , m_activeColor(ConfigHandler().contrastUiColor())
{
    setGraphicsEffect(nullptr);
    setAttribute(Qt::WA_Hover);
    initButton();
    setIcon(m_tool->icon(Qt::white, true));
    if (m_buttonType == CaptureTool::TYPE_GRID) {
        setCheckable(true);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(m_tool->name());
    }

    m_haloAnimation.setStartValue(0.0);
    m_haloAnimation.setEndValue(360.0);
    m_haloAnimation.setDuration(2600);
    m_haloAnimation.setLoopCount(-1);
    connect(&m_haloAnimation, &QVariantAnimation::valueChanged, this, [this] {
        update();
    });
}

CaptureToolButton::~CaptureToolButton()
{
    if (m_tool) {
        delete m_tool;
        m_tool = nullptr;
    }
    if (m_emergeAnimation) {
        delete m_emergeAnimation;
        m_emergeAnimation = nullptr;
    }
}

void CaptureToolButton::initButton()
{
    if (m_tool) {
        delete m_tool;
        m_tool = nullptr;
    }
    m_tool = ToolFactory().CreateTool(m_buttonType, this);

    resize(GlobalValues::buttonBaseSize(), GlobalValues::buttonBaseSize());
    setMask(QRegion(QRect(-1,
                          -1,
                          GlobalValues::buttonBaseSize() + 2,
                          GlobalValues::buttonBaseSize() + 2),
                    QRegion::Ellipse));

    // Set a tooltip showing a shortcut in parentheses (if there is a shortcut)
    QString tooltip = m_tool->description();
    QString shortcut =
      ConfigHandler().shortcut(QVariant::fromValue(m_buttonType).toString());
    if (m_buttonType == CaptureTool::TYPE_COPY &&
        ConfigHandler().copyOnDoubleClick()) {
        const QString doubleClick = tr("Double-click with the left mouse button");
        const QString gesture = shortcut.isEmpty()
                                  ? doubleClick
                                  : tr("%1 or %2").arg(shortcut, doubleClick);
        tooltip += QStringLiteral(" (%1)").arg(gesture);
    } else if (!shortcut.isEmpty()) {
        tooltip += QStringLiteral(" (%1)").arg(shortcut);
    }
    tooltip.replace("Return", "Enter");
    setToolTip(tooltip);

    m_emergeAnimation = new QPropertyAnimation(this, "size", this);
    m_emergeAnimation->setEasingCurve(QEasingCurve::InOutQuad);
    m_emergeAnimation->setDuration(80);
    m_emergeAnimation->setStartValue(QSize(0, 0));
    m_emergeAnimation->setEndValue(
      QSize(GlobalValues::buttonBaseSize(), GlobalValues::buttonBaseSize()));
}

const QList<CaptureTool::Type>& CaptureToolButton::getIterableButtonTypes()
{
    return iterableButtonTypes;
}

void CaptureToolButton::paintEvent(QPaintEvent*)
{
    if (width() < 5 || height() < 5) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const bool gridButton = m_buttonType == CaptureTool::TYPE_GRID;
    const bool gridOn = gridButton && isChecked();
    const bool highlighted = underMouse() || (gridButton && hasFocus());
    const QColor accent = gridButton && !gridOn
                            ? QColor(128, 128, 128)
                            : m_active ? m_activeColor : m_themeColor;
    const int extraTint = (m_active || gridOn) ? 26 : highlighted ? 14 : 0;
    QLinearGradient glass(0, 0, 0, height());
    glass.setColorAt(0, QColor(255, 255, 255, 26 + extraTint));
    glass.setColorAt(1, glassShade(accent, 0.76f, 12 + extraTint));

    painter.setBrush(glass);
    if (m_active) {
        const QRectF circle = QRectF(rect()).adjusted(2.2, 2.2, -2.2, -2.2);
        QConicalGradient halo(circle.center(), m_haloAnimation.currentValue().toReal());
        const QColor red(255, 75, 105);
        halo.setStops({ { 0.00, red },
                        { 0.16, QColor(255, 196, 68) },
                        { 0.33, QColor(93, 239, 120) },
                        { 0.50, QColor(67, 226, 255) },
                        { 0.67, QColor(85, 117, 255) },
                        { 0.84, QColor(232, 104, 255) },
                        { 1.00, red } });

        painter.setPen(Qt::NoPen);
        painter.drawEllipse(circle);
        painter.setBrush(Qt::NoBrush);
        painter.setOpacity(0.24);
        painter.setPen(QPen(QBrush(halo), 4.0));
        painter.drawEllipse(circle);
        painter.setOpacity(1.0);
        painter.setPen(QPen(QBrush(halo), 1.9));
        painter.drawEllipse(circle);
    } else {
        // The bright upper arc and tinted lower edge show the thickness of the glass.
        QLinearGradient rim(0, 0, width(), height());
        rim.setColorAt(0, glassShade(accent, m_darkBackdrop ? 0.92f : 0.77f, 240));
        rim.setColorAt(0.52, glassShade(accent, m_darkBackdrop ? 0.73f : 0.59f, 175));
        rim.setColorAt(1, glassShade(accent, m_darkBackdrop ? 0.59f : 0.33f, 235));
        const qreal stroke = gridOn ? 1.8 : highlighted ? 1.5 : 1.1;
        const qreal inset = stroke / 2 + 0.3;
        painter.setPen(QPen(QBrush(rim), stroke));
        painter.drawEllipse(QRectF(rect()).adjusted(inset, inset, -inset, -inset));
    }

    const qreal scale = painter.device()->devicePixelRatioF();
    const QPixmap glyph = icon().pixmap(size() * 0.6, scale * glyphOversampling);
    if (!glyph.isNull()) {
        // Match the ring's device-space center even when it falls between pixels.
        const QTransform device = painter.deviceTransform();
        const QPointF pixelCenter = device.map(QRectF(rect()).center()) -
                                    device.map(QPointF()).toPoint();
        const QSize pixelSize = size() * scale;
        const qint64 glyphKey = glyph.cacheKey();
        const QColor glyphColor =
          gridButton && !gridOn
            ? glassShade(accent, m_darkBackdrop ? 0.64f : 0.29f)
            : glassShade(m_themeColor, m_darkBackdrop ? 0.86f : 0.17f);
        if (m_glyphCacheKey != glyphKey || m_glyphPixelCenter != pixelCenter ||
            m_glyphColor != glyphColor ||
            m_centeredGlyph.size() != pixelSize ||
            m_centeredGlyph.devicePixelRatio() != scale) {
            m_centeredGlyph =
              rasterizeCenteredGlyph(glyph, pixelSize, pixelCenter, scale, glyphColor);
            m_glyphColor = glyphColor;
            m_glyphCacheKey = glyphKey;
            m_glyphPixelCenter = pixelCenter;
        }
        painter.drawPixmap(QPointF(), m_centeredGlyph);
    }
}

void CaptureToolButton::showEvent(QShowEvent* event)
{
    CaptureButton::showEvent(event);
    if (m_active) {
        if (m_haloAnimation.state() == QAbstractAnimation::Paused) {
            m_haloAnimation.resume();
        } else {
            m_haloAnimation.start();
        }
    }
}

void CaptureToolButton::hideEvent(QHideEvent* event)
{
    if (m_haloAnimation.state() == QAbstractAnimation::Running) {
        m_haloAnimation.pause();
    }
    CaptureButton::hideEvent(event);
}

void CaptureToolButton::mousePressEvent(QMouseEvent* e)
{
    activateWindow();
    if (m_buttonType == CaptureTool::TYPE_GRID) {
        CaptureButton::mousePressEvent(e);
        return;
    }
    if (e->button() == Qt::LeftButton) {
        emit pressedButtonLeftClick(this);
        emit pressed();
    } else if (e->button() == Qt::RightButton) {
        emit pressedButtonRightClick(this);
        emit pressed();
    }
}

void CaptureToolButton::animatedShow()
{
    if (!isVisible()) {
        show();
        m_emergeAnimation->start();
    }
}

CaptureTool* CaptureToolButton::tool() const
{
    return m_tool;
}

void CaptureToolButton::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    if (m_active && isVisible()) {
        m_haloAnimation.start();
    } else {
        m_haloAnimation.stop();
    }
    update();
}

void CaptureToolButton::setDarkBackdrop(bool dark)
{
    if (m_darkBackdrop != dark) {
        m_darkBackdrop = dark;
        m_centeredGlyph = QPixmap();
        update();
    }
}

static std::map<CaptureTool::Type, int> buttonTypeOrder
{
    { CaptureTool::TYPE_PENCIL, 0 }, { CaptureTool::TYPE_DRAWER, 1 },
      { CaptureTool::TYPE_ARROW, 2 }, { CaptureTool::TYPE_SELECTION, 3 },
      { CaptureTool::TYPE_RECTANGLE, 4 }, { CaptureTool::TYPE_CIRCLE, 5 },
      { CaptureTool::TYPE_MARKER, 6 }, { CaptureTool::TYPE_TEXT, 7 },
      { CaptureTool::TYPE_PIXELATE, 8 }, { CaptureTool::TYPE_INVERT, 9 },
      { CaptureTool::TYPE_CIRCLECOUNT, 10 },
      { CaptureTool::TYPE_MOVESELECTION, 12 }, { CaptureTool::TYPE_UNDO, 13 },
      { CaptureTool::TYPE_REDO, 14 }, { CaptureTool::TYPE_COPY, 15 },
      { CaptureTool::TYPE_SAVE, 16 },
#ifdef ENABLE_IMGUR
      { CaptureTool::TYPE_IMAGEUPLOADER, 17 },
#endif
      { CaptureTool::TYPE_ACCEPT, 18 },
#if !defined(Q_OS_MACOS)
      { CaptureTool::TYPE_OPEN_APP, 19 }, { CaptureTool::TYPE_EXIT, 20 },
      { CaptureTool::TYPE_PIN, 21 },
#else
      { CaptureTool::TYPE_EXIT, 19 }, { CaptureTool::TYPE_PIN, 20 },
#endif

      { CaptureTool::TYPE_SIZEINCREASE, 22 },
      { CaptureTool::TYPE_SIZEDECREASE, 23 },
};

int CaptureToolButton::getPriorityByButton(CaptureTool::Type b)
{
    auto it = buttonTypeOrder.find(b);
    return it == buttonTypeOrder.cend() ? (int)buttonTypeOrder.size()
                                        : it->second;
}

QList<CaptureTool::Type> CaptureToolButton::iterableButtonTypes = {
    CaptureTool::TYPE_PENCIL,        CaptureTool::TYPE_DRAWER,
    CaptureTool::TYPE_ARROW,         CaptureTool::TYPE_SELECTION,
    CaptureTool::TYPE_RECTANGLE,     CaptureTool::TYPE_CIRCLE,
    CaptureTool::TYPE_MARKER,        CaptureTool::TYPE_TEXT,
    CaptureTool::TYPE_CIRCLECOUNT,   CaptureTool::TYPE_PIXELATE,
    CaptureTool::TYPE_INVERT,        CaptureTool::TYPE_MOVESELECTION,
    CaptureTool::TYPE_UNDO,          CaptureTool::TYPE_REDO,
    CaptureTool::TYPE_COPY,          CaptureTool::TYPE_SAVE,
    CaptureTool::TYPE_EXIT,
#ifdef ENABLE_IMGUR
    CaptureTool::TYPE_IMAGEUPLOADER,
#endif
#if !defined(Q_OS_MACOS)
    CaptureTool::TYPE_OPEN_APP,
#endif
    CaptureTool::TYPE_PIN,           CaptureTool::TYPE_SIZEINCREASE,
    CaptureTool::TYPE_SIZEDECREASE,  CaptureTool::TYPE_ACCEPT,
};
