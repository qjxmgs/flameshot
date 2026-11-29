// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "buttonhandler.h"
#include "capturetoolbutton.h"
#include "utils/globalvalues.h"

#include <QPixmap>
#include <QRegion>
#include <QtAlgorithms>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <utility>

namespace {

using ToolType = CaptureTool::Type;
constexpr ToolType actionOrder[] = {
    CaptureTool::TYPE_UNDO, CaptureTool::TYPE_REDO, CaptureTool::TYPE_COPY,
    CaptureTool::TYPE_SAVE,
#ifdef ENABLE_IMGUR
    CaptureTool::TYPE_IMAGEUPLOADER,
#endif
    CaptureTool::TYPE_OPEN_APP, CaptureTool::TYPE_ACCEPT, CaptureTool::TYPE_EXIT,
};

constexpr ToolType drawingOrder[] = {
    CaptureTool::TYPE_SELECTION, CaptureTool::TYPE_ARROW,
    CaptureTool::TYPE_DRAWER, CaptureTool::TYPE_CIRCLECOUNT,
    CaptureTool::TYPE_TEXT, CaptureTool::TYPE_PENCIL, CaptureTool::TYPE_MARKER,
    CaptureTool::TYPE_PIXELATE, CaptureTool::TYPE_INVERT,
    CaptureTool::TYPE_MOVESELECTION,
};

enum class Anchor { TopLeft, TopRight, BottomCenter };

struct ButtonGroup
{
    Anchor anchor;
    QVector<CaptureToolButton*> buttons;
};

class ToolbarLayout
{
public:
    ToolbarLayout(const QRect& selection, const QRegion& available, int size)
      : m_selection(selection)
      , m_available(available)
      , m_size(size)
      , m_gap(size / 4)
    {}

    void avoid(const QRect& rect)
    {
        if (!rect.isEmpty()) {
            m_available -= rect.adjusted(-m_gap, -m_gap, m_gap, m_gap);
        }
    }

    int outsideY(Anchor anchor) const
    {
        return anchor == Anchor::BottomCenter
                 ? m_selection.bottom() + 1 + m_gap
                 : m_selection.top() - m_gap - m_size;
    }

    int insideY(Anchor anchor) const
    {
        return anchor == Anchor::BottomCenter
                 ? m_selection.bottom() + 1 - m_gap - m_size
                 : m_selection.top() + m_gap;
    }

    void placeTopRow(ButtonGroup& topLeft, ButtonGroup& actions, int y)
    {
        if (topLeft.buttons.isEmpty() || actions.buttons.isEmpty()) {
            return;
        }

        const int topLeftWidth = rowWidth(topLeft.buttons.size());
        const int actionsWidth = rowWidth(actions.buttons.size());
        const int totalWidth = topLeftWidth + m_gap + actionsWidth;
        const int idealActionX = anchorX(actions.anchor, actionsWidth);
        QRect topLeftArea;
        QRect actionArea;
        int bestDistance = std::numeric_limits<int>::max();
        const auto spans = rowSpans(y);
        for (const QRect& span : spans) {
            if (span.width() < totalWidth) {
                continue;
            }
            const int topLeftX = qBound(span.left(), m_selection.left(),
                                        span.right() + 1 - totalWidth);
            const int actionX = qBound(topLeftX + topLeftWidth + m_gap,
                                       idealActionX,
                                       span.right() + 1 - actionsWidth);
            const int distance = std::abs(topLeftX - m_selection.left()) +
                                 std::abs(actionX - idealActionX);
            if (distance < bestDistance) {
                bestDistance = distance;
                topLeftArea = QRect(topLeftX, y, topLeftWidth, m_size);
                actionArea = QRect(actionX, y, actionsWidth, m_size);
            }
        }

        if (!topLeftArea.isEmpty()) {
            place(topLeft, topLeftArea, topLeft.buttons.size());
            place(actions, actionArea, actions.buttons.size());
        }
    }

    bool placeRow(ButtonGroup& group, int y, bool allowPartial = false)
    {
        const int count = group.buttons.size();
        if (count == 0) {
            return false;
        }

        QRect best;
        int bestCount = 0;
        int bestDistance = std::numeric_limits<int>::max();
        const auto spans = rowSpans(y);
        for (QRect span : spans) {
            // Keep the action buttons to the right of the top-left group.
            if (group.anchor == Anchor::TopRight && !m_topLeftArea.isEmpty() &&
                span.top() <= m_topLeftArea.bottom() &&
                span.bottom() >= m_topLeftArea.top()) {
                span.setLeft(qMax(span.left(), m_topLeftArea.right() + 1 + m_gap));
            }
            const int fit = qMin(count, (span.width() + m_gap) / (m_size + m_gap));
            if (fit <= 0 || (!allowPartial && fit < count)) {
                continue;
            }
            const int width = rowWidth(fit);
            const int idealX = anchorX(group.anchor, width);
            const int x = qBound(span.left(), idealX, span.right() + 1 - width);
            const int distance = std::abs(x - idealX);
            if (fit > bestCount || (fit == bestCount && distance < bestDistance)) {
                best = QRect(x, y, width, m_size);
                bestCount = fit;
                bestDistance = distance;
            }
        }

        if (bestCount == 0) {
            return false;
        }
        place(group, best, bestCount);
        return true;
    }

    void placeRemaining(ButtonGroup& group, bool allowPartial)
    {
        while (!group.buttons.isEmpty()) {
            const auto rows = candidateRows(insideY(group.anchor));
            const auto placed = std::find_if(rows.cbegin(), rows.cend(),
              [this, &group, allowPartial](int y) {
                  return placeRow(group, y, allowPartial);
              });
            if (placed == rows.cend()) {
                break;
            }
        }
    }

    QVector<CaptureToolButton*> placedButtons;

private:
    int rowWidth(int count) const { return count * (m_size + m_gap) - m_gap; }

    int anchorX(Anchor anchor, int width) const
    {
        switch (anchor) {
            case Anchor::TopLeft:
                return m_selection.left();
            case Anchor::TopRight:
                return m_selection.right() + 1 - width;
            case Anchor::BottomCenter:
                return m_selection.left() + (m_selection.width() - width) / 2;
        }
        Q_UNREACHABLE();
    }

    QRegion rowSpans(int y) const
    {
        const QRect bounds = m_available.boundingRect();
        const QRect band(bounds.left(), y, bounds.width(), m_size);
        if (band.isEmpty() || !bounds.contains(band)) {
            return {};
        }

        // A valid span needs free pixels for the full height of every button.
        const QRegion blocked = QRegion(band) - m_available;
        QRegion spans(band);
        for (const QRect& rect : blocked) {
            spans -= QRect(rect.left(), y, rect.width(), m_size);
        }
        return spans;
    }

    QVector<int> candidateRows(int idealY) const
    {
        QVector<int> rows{ idealY };
        for (const QRect& rect : m_available) {
            rows.append(rect.top());
            rows.append(rect.bottom() + 1 - m_size);
        }
        std::sort(rows.begin(), rows.end(), [idealY](int a, int b) {
            const int distanceA = std::abs(a - idealY);
            const int distanceB = std::abs(b - idealY);
            return distanceA == distanceB ? a < b : distanceA < distanceB;
        });
        rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
        return rows;
    }

    void place(ButtonGroup& group, const QRect& area, int count)
    {
        // Wrapped action rows place the rightmost actions (including Close) first.
        const int start = group.anchor == Anchor::TopRight
                            ? group.buttons.size() - count
                            : 0;
        for (int i = 0; i < count; ++i) {
            auto* button = group.buttons.at(start + i);
            button->move(area.x() + i * (m_size + m_gap), area.y());
            placedButtons.append(button);
        }
        group.buttons.remove(start, count);
        if (group.anchor == Anchor::TopLeft) {
            m_topLeftArea = area;
        }
        avoid(area);
    }

    const QRect m_selection;
    QRegion m_available;
    const int m_size;
    const int m_gap;
    QRect m_topLeftArea;
};

} // namespace

ButtonHandler::ButtonHandler(QObject* parent)
  : QObject(parent)
{}

void ButtonHandler::setButtons(const QVector<CaptureToolButton*>& buttons)
{
    m_placedButtons.clear();
    m_buttonsAreInside = false;
    qDeleteAll(m_buttons);
    m_buttons = buttons;
}

void ButtonHandler::updateScreenRegions(const QVector<QRect>& rects)
{
    m_screenRegions = rects;
}

void ButtonHandler::updateScreenRegions(const QRect& rect)
{
    m_screenRegions = { rect };
}

void ButtonHandler::updatePosition(const QRect& selection,
                                   const QRect& captureArea,
                                   const QVector<QRect>& obstacles,
                                   const QPixmap& screenshot,
                                   int outsideOpacity)
{
    QRegion available;
    for (const QRect& screen : m_screenRegions) {
        available += screen.intersected(captureArea);
    }

    std::array<ButtonGroup, 3> groups{ ButtonGroup{ Anchor::TopLeft, {} },
                                      ButtonGroup{ Anchor::TopRight, {} },
                                      ButtonGroup{ Anchor::BottomCenter, {} } };
    auto& topLeft = groups[0];
    auto& actions = groups[1];
    auto& drawing = groups[2];
    const auto actionPriority = [](const CaptureToolButton* button) {
        return std::find(std::begin(actionOrder), std::end(actionOrder), button->tool()->type());
    };
    for (auto* button : m_buttons) {
        if (button->tool()->type() == CaptureTool::TYPE_PIN) {
            topLeft.buttons.prepend(button);
        } else if (button->tool()->type() == CaptureTool::TYPE_GRID) {
            topLeft.buttons.append(button);
        } else if (actionPriority(button) != std::end(actionOrder)) {
            actions.buttons.append(button);
        } else {
            drawing.buttons.append(button);
        }
    }
    std::sort(actions.buttons.begin(), actions.buttons.end(),
              [&actionPriority](const auto* a, const auto* b) {
                  return actionPriority(a) < actionPriority(b);
              });

    const auto drawingPriority = [](const CaptureToolButton* button) {
        return std::find(std::begin(drawingOrder),
                         std::end(drawingOrder),
                         button->tool()->type());
    };
    std::stable_sort(drawing.buttons.begin(), drawing.buttons.end(),
                     [&drawingPriority](const auto* a, const auto* b) {
                         return drawingPriority(a) < drawingPriority(b);
                     });

    const int size = GlobalValues::buttonBaseSize();
    ToolbarLayout layout(selection, available, size);
    for (const QRect& obstacle : obstacles) {
        layout.avoid(obstacle);
    }

    layout.placeTopRow(topLeft, actions, layout.outsideY(topLeft.anchor));
    for (auto& group : groups) {
        layout.placeRow(group, layout.outsideY(group.anchor));
    }
    layout.placeTopRow(topLeft, actions, layout.insideY(topLeft.anchor));
    for (auto& group : groups) {
        layout.placeRow(group, layout.insideY(group.anchor));
    }
    for (auto& group : groups) {
        layout.placeRemaining(group, false);
    }
    for (auto& group : groups) {
        layout.placeRemaining(group, true);
    }

    m_placedButtons = std::move(layout.placedButtons);
    m_buttonsAreInside = std::any_of(
      m_placedButtons.cbegin(), m_placedButtons.cend(),
      [selection, size](const auto* button) {
          return selection.intersects(QRect(button->pos(), QSize(size, size)));
      });

    updateButtonBackdrops(selection, screenshot, outsideOpacity, size);

    for (auto* button : m_buttons) {
        if (!m_placedButtons.contains(button)) {
            button->hide();
        }
    }
    if (m_showButtons) {
        show();
    }
}

void ButtonHandler::updateButtonBackdrops(const QRect& selection,
                                         const QPixmap& screenshot,
                                         int outsideOpacity,
                                         int buttonSize)
{
    if (m_screenshotKey != screenshot.cacheKey()) {
        m_screenshotImage = screenshot.toImage();
        m_screenshotKey = screenshot.cacheKey();
    }

    constexpr int lightBackdropThreshold = 112;
    const int sampleOffset = buttonSize / 6;
    const qreal scale = screenshot.devicePixelRatio();
    const QRect sampleBounds = m_screenshotImage.rect();
    for (auto* button : m_placedButtons) {
        // Sample the area under the glyph after accounting for the selection shade.
        const QPoint center = button->pos() + QPoint(buttonSize / 2, buttonSize / 2);
        int brightness = 0;
        int sampleCount = 0;
        for (const int y : { -sampleOffset, 0, sampleOffset }) {
            for (const int x : { -sampleOffset, 0, sampleOffset }) {
                const QPoint point = center + QPoint(x, y);
                const QPoint pixel = (point * scale);
                if (sampleBounds.contains(pixel)) {
                    const int gray = qGray(m_screenshotImage.pixel(pixel));
                    brightness += selection.contains(point)
                                    ? gray
                                    : gray * (255 - outsideOpacity) / 255;
                    ++sampleCount;
                }
            }
        }
        button->setDarkBackdrop(brightness <= lightBackdropThreshold * sampleCount);
    }
}

bool ButtonHandler::buttonsAreInside() const
{
    return m_buttonsAreInside;
}

bool ButtonHandler::contains(const QPoint& p) const
{
    const int size = GlobalValues::buttonBaseSize();
    const int gap = size / 4;
    return std::any_of(m_placedButtons.cbegin(), m_placedButtons.cend(),
      [p, size, gap](const auto* button) {
          const QRect area(button->pos(), QSize(size, size));
          return area.adjusted(-gap, -gap, gap, gap).contains(p);
      });
}

void ButtonHandler::hide()
{
    m_showButtons = false;
    for (auto* button : m_placedButtons) {
        button->hide();
    }
}

void ButtonHandler::show()
{
    m_showButtons = true;
    for (auto* button : m_placedButtons) {
        button->animatedShow();
    }
}
