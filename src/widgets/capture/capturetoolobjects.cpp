// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2021 Yurii Puchkov & Contributors

#include "capturetoolobjects.h"

#include <QImage>
#include <QPainter>

#define SEARCH_RADIUS_NEAR 3
#define SEARCH_RADIUS_FAR 5
#define SEARCH_RADIUS_TEXT_HANDICAP 5

CaptureToolObjects::CaptureToolObjects(QObject* parent)
  : QObject(parent)
{}

void CaptureToolObjects::append(const QPointer<CaptureTool>& captureTool)
{
    if (!captureTool.isNull()) {
        m_captureToolObjects.append(captureTool->copy(captureTool->parent()));
    }
}

void CaptureToolObjects::insert(int index,
                                const QPointer<CaptureTool>& captureTool)
{
    if (!captureTool.isNull() && index >= 0 &&
        index <= m_captureToolObjects.size()) {
        m_captureToolObjects.insert(index,
                                    captureTool->copy(captureTool->parent()));
    }
}

void CaptureToolObjects::reorder(int source, int destination, bool exchange)
{
    if (exchange) {
        m_captureToolObjects.swapItemsAt(source, destination);
    } else {
        m_captureToolObjects.move(source, destination);
    }
}

QPointer<CaptureTool> CaptureToolObjects::at(int index)
{
    if (index >= 0 && index < m_captureToolObjects.size()) {
        return m_captureToolObjects[index];
    }
    return nullptr;
}

void CaptureToolObjects::clear()
{
    m_captureToolObjects.clear();
}

QList<QPointer<CaptureTool>> CaptureToolObjects::captureToolObjects()
{
    return m_captureToolObjects;
}

int CaptureToolObjects::size()
{
    return m_captureToolObjects.size();
}

void CaptureToolObjects::removeAt(int index)
{
    if (index >= 0 && index < m_captureToolObjects.size()) {
        m_captureToolObjects.removeAt(index);
    }
}

int CaptureToolObjects::find(const QPoint& pos, QSize captureSize)
{
    const QRect canvas(QPoint(), captureSize);
    const int index = findWithRadius(pos, canvas, SEARCH_RADIUS_NEAR);
    return index >= 0 ? index : findWithRadius(pos, canvas, SEARCH_RADIUS_FAR);
}

int CaptureToolObjects::findWithRadius(const QPoint& pos,
                                       const QRect& canvas,
                                       int radius)
{
    for (int index = m_captureToolObjects.size() - 1; index >= 0; --index) {
        const auto& tool = m_captureToolObjects.at(index);
        if (!tool) {
            continue;
        }
        const bool isText = tool->type() == CaptureTool::TYPE_TEXT;
        if (isText && radius == SEARCH_RADIUS_FAR) {
            continue;
        }
        const int reach = isText ? radius + SEARCH_RADIUS_TEXT_HANDICAP : radius;
        const QPoint offset(reach, reach);
        const QRect sampleRect = canvas.intersected(QRect(pos - offset, pos + offset));
        if (!tool->boundingRect().adjusted(-1, -1, 1, 1).intersects(sampleRect)) {
            continue;
        }

        // Sample only the area around the click and keep each layer independent.
        QPixmap sample(sampleRect.size());
        sample.fill(Qt::transparent);
        QPainter painter(&sample);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(-sampleRect.topLeft());
        tool->drawSearchArea(painter, sample);
        painter.end();

        const QImage image = sample.toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (qAlpha(image.pixel(x, y)) != 0) {
                    return index;
                }
            }
        }
    }
    return -1;
}

CaptureToolObjects& CaptureToolObjects::operator=(
  const CaptureToolObjects& other)
{
    // remove extra items for this if size is bigger
    while (this->m_captureToolObjects.size() >
           other.m_captureToolObjects.size()) {
        this->m_captureToolObjects.removeLast();
    }

    int count = 0;
    for (const auto& item : other.m_captureToolObjects) {
        QPointer<CaptureTool> itemCopy = item->copy(item->parent());
        if (count < this->m_captureToolObjects.size()) {
            this->m_captureToolObjects[count] = itemCopy;
        } else {
            this->m_captureToolObjects.append(itemCopy);
        }
        count++;
    }
    return *this;
}
