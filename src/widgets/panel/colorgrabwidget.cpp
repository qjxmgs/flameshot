#include "colorgrabwidget.h"
#include "core/qguiappcurrentscreen.h"
#include "widgets/capture/overlaymessage.h"

#include <QApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QTimer>
#include <QtMath>

// Width (= height) and zoom level of the widget before the user clicks
#define WIDTH1 77
#define ZOOM1 11
// Width (= height) and zoom level of the widget after the user clicks
#define WIDTH2 165
#define ZOOM2 15

// NOTE: WIDTH1(2) should be divisible by ZOOM1(2) for best precision.
//       WIDTH1 should be odd so the cursor can be centered on a pixel.

ColorGrabWidget::ColorGrabWidget(const QPixmap& frame,
                                 QWidget* source,
                                 OverlayMessage* overlay)
  : QWidget(source)
  , m_frame(frame.toImage())
  , m_overlay(overlay)
  , m_mousePressReceived(false)
  , m_extraZoomActive(false)
  , m_magnifierActive(false)
{
    setAttribute(Qt::WA_DeleteOnClose);
    // We don't need this widget to receive mouse events because we use
    // eventFilter on other objects that do
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_QuitOnClose, false);
    // On Windows: don't activate the widget so CaptureWidget remains active
    setAttribute(Qt::WA_ShowWithoutActivating);
    setWindowFlags(Qt::Tool | Qt::BypassWindowManagerHint | Qt::WindowStaysOnTopHint |
                   Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    setMouseTracking(true);
}

ColorGrabWidget::~ColorGrabWidget()
{
    stopGrabbing();
}

void ColorGrabWidget::startGrabbing()
{
    // NOTE: grabMouse() would prevent move events being received
    // With this method we just need to make sure that mouse press and release
    // events get consumed before they reach their target widget.
    // This is undone in the destructor.
    m_grabbing = true;
    qApp->setOverrideCursor(Qt::CrossCursor);
    qApp->installEventFilter(this);
    if (m_overlay) {
        OverlayMessage::pushKeyMap(
          { { tr("Enter or Left Click"), tr("Accept color") },
            { tr("Hold Left Click"), tr("Precisely select color") },
            { tr("Space or Right Click"), tr("Toggle magnifier") },
            { tr("Esc"), tr("Cancel") } });
    }
}

bool ColorGrabWidget::eventFilter(QObject*, QEvent* event)
{
    // Consume shortcut events and handle key presses from whole app
    if (event->type() == QEvent::KeyPress ||
        event->type() == QEvent::Shortcut) {
        QKeySequence key = event->type() == QEvent::KeyPress
                             ? static_cast<QKeyEvent*>(event)->key()
                             : static_cast<QShortcutEvent*>(event)->key();
        if (key == Qt::Key_Escape) {
            finalize();
        } else if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            const QColor color = getColorAtPoint(cursorPos());
            if (color.isValid()) {
                finalize(color);
            }
        } else if (key == Qt::Key_Space && !m_extraZoomActive) {
            setMagnifierActive(!m_magnifierActive);
        }
        return true;
    } else if (event->type() == QEvent::MouseMove) {
        // NOTE: This relies on the fact that CaptureWidget tracks mouse moves

        if (m_extraZoomActive && !geometry().contains(cursorPos())) {
            setExtraZoomActive(false);
            return true;
        }
        if (!m_extraZoomActive && !m_magnifierActive) {
            // This fixes an issue when the mouse leaves the zoom area before
            // the widget even appears.
            hide();
        }
        if (!m_extraZoomActive) {
            // Update only before the user clicks the mouse, after the mouse
            // press the widget remains static.
            updateWidget();
        }

        // Hide overlay message when cursor is over it
        if (m_overlay && parentWidget()) {
            OverlayMessage::setVisibility(
              !m_overlay->geometry().contains(parentWidget()->mapFromGlobal(cursorPos())));
        }
        return true;
    } else if (event->type() == QEvent::MouseButtonPress) {
        m_mousePressReceived = true;
        auto* e = static_cast<QMouseEvent*>(event);
        if (e->buttons() == Qt::RightButton) {
            setMagnifierActive(!m_magnifierActive);
        } else if (e->buttons() == Qt::LeftButton) {
            setExtraZoomActive(true);
        }
        return true;
    } else if (event->type() == QEvent::MouseButtonRelease) {
        if (!m_mousePressReceived) {
            // Do not consume event if it corresponds to the mouse press that
            // triggered the color grabbing in the first place. This prevents
            // focus issues in the capture widget when the color grabber is
            // closed.
            return false;
        }
        auto* e = static_cast<QMouseEvent*>(event);
        if (e->button() == Qt::LeftButton && m_extraZoomActive) {
            const QColor color = getColorAtPoint(cursorPos());
            if (color.isValid()) {
                finalize(color);
            } else {
                setExtraZoomActive(false);
            }
        }
        return true;
    } else if (event->type() == QEvent::MouseButtonDblClick) {
        return true;
    }
    return false;
}

void ColorGrabWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    if (!painter.isActive())
        return;
    painter.drawImage(QRectF(0, 0, width(), height()), m_previewImage);
}

void ColorGrabWidget::showEvent(QShowEvent*)
{
    updateWidget();
}

QPoint ColorGrabWidget::cursorPos() const
{
    return QCursor::pos(QGuiAppCurrentScreen().currentScreen());
}

/// @note The point is in screen coordinates.
QColor ColorGrabWidget::getColorAtPoint(const QPoint& p) const
{
    if (m_extraZoomActive && geometry().contains(p)) {
        QPoint point = mapFromGlobal(p);
        // we divide coordinate-wise to avoid rounding to nearest
        const QPoint sample(point.x() / ZOOM2, point.y() / ZOOM2);
        if (m_previewImage.rect().contains(sample)) {
            return m_previewImage.pixelColor(sample);
        }
    }
    const QPoint sample = imagePoint(p);
    return m_frame.rect().contains(sample) ? m_frame.pixelColor(sample) : QColor();
}

QPoint ColorGrabWidget::imagePoint(const QPoint& globalPosition) const
{
    const QWidget* source = parentWidget();
    if (!source || source->size().isEmpty()) {
        return { -1, -1 };
    }
    const QPoint local = source->mapFromGlobal(globalPosition);
    const qreal scaleX = m_overlay ? m_frame.devicePixelRatio()
                                  : qreal(m_frame.width()) / source->width();
    const qreal scaleY = m_overlay ? m_frame.devicePixelRatio()
                                  : qreal(m_frame.height()) / source->height();
    return { qFloor(local.x() * scaleX), qFloor(local.y() * scaleY) };
}

void ColorGrabWidget::setExtraZoomActive(bool active)
{
    m_extraZoomActive = active;
    if (!active && !m_magnifierActive) {
        hide();
    } else {
        if (!isVisible()) {
            QTimer::singleShot(250, this, [this]() {
                if (m_grabbing && m_extraZoomActive) {
                    show();
                }
            });
        } else {
            QTimer::singleShot(250, this, [this]() { updateWidget(); });
        }
    }
}

void ColorGrabWidget::setMagnifierActive(bool active)
{
    m_magnifierActive = active;
    setVisible(active);
}

void ColorGrabWidget::updateWidget()
{
    int width = m_extraZoomActive ? WIDTH2 : WIDTH1;
    float zoom = m_extraZoomActive ? ZOOM2 : ZOOM1;
    // Set window size and move its center to the mouse cursor
    QRect rect(0, 0, width, width);

    rect.moveCenter(cursorPos());
    setGeometry(rect);
    // Store a pixmap containing the zoomed-in section around the cursor
    QRect sourceRect(0, 0, width / zoom, width / zoom);
    sourceRect.moveCenter(imagePoint(cursorPos()));
    m_previewImage = m_frame.copy(sourceRect);
    // Repaint
    update();
}

void ColorGrabWidget::stopGrabbing()
{
    if (!m_grabbing || !qApp) {
        return;
    }
    m_grabbing = false;
    qApp->removeEventFilter(this);
    qApp->restoreOverrideCursor();
    if (m_overlay) {
        OverlayMessage::pop();
    }
}

void ColorGrabWidget::finalize(const QColor& color)
{
    stopGrabbing();
    close();
    if (color.isValid()) {
        emit colorGrabbed(color);
    } else {
        emit grabAborted();
    }
}
