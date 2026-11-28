#pragma once

#include <QImage>
#include <QPointer>
#include <QWidget>

class OverlayMessage;

class ColorGrabWidget : public QWidget
{
    Q_OBJECT
public:
    ColorGrabWidget(const QPixmap& frame, QWidget* source, OverlayMessage* overlay = nullptr);
    ~ColorGrabWidget() override;

    void startGrabbing();

signals:
    void colorGrabbed(const QColor& color);
    void grabAborted();

private:
    bool eventFilter(QObject* obj, QEvent* event) override;
    void paintEvent(QPaintEvent* e) override;
    void showEvent(QShowEvent* event) override;

    QPoint cursorPos() const;
    QPoint imagePoint(const QPoint& globalPosition) const;
    QColor getColorAtPoint(const QPoint& point) const;
    void setExtraZoomActive(bool active);
    void setMagnifierActive(bool active);
    void updateWidget();
    void finalize(const QColor& color = {});
    void stopGrabbing();

    QImage m_frame;
    QImage m_previewImage;
    QPointer<OverlayMessage> m_overlay;
    bool m_grabbing{ false };

    bool m_mousePressReceived;
    bool m_extraZoomActive;
    bool m_magnifierActive;
};
