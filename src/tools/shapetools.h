// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "capturetool.h"

#include <QCoreApplication>
#include <array>

inline constexpr std::array shapeToolTypes{
    CaptureTool::TYPE_SELECTION,
    CaptureTool::TYPE_RECTANGLE,
    CaptureTool::TYPE_CIRCLE,
    CaptureTool::TYPE_FILLED_CIRCLE,
};

inline constexpr int shapeToolIndex(CaptureTool::Type type)
{
    for (int index = 0; index < static_cast<int>(shapeToolTypes.size()); ++index) {
        if (shapeToolTypes[index] == type) {
            return index;
        }
    }
    return -1;
}

inline QString shapeGroupName()
{
    return QCoreApplication::translate("ShapeTools", "Shape");
}
