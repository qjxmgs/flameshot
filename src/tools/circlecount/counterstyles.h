// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

enum class CounterStyle
{
    SolidCircle = 1,
    OutlineCircle = 2,
    RoundedSquare = 4,
    Diamond = 5,
    MapPin = 8,
    OutlinedNumber = 9,
    Flag = 11,
    Bookmark = 12,
};

inline constexpr std::array counterStyles{
    CounterStyle::SolidCircle,    CounterStyle::OutlineCircle,
    CounterStyle::RoundedSquare, CounterStyle::Diamond,
    CounterStyle::MapPin,        CounterStyle::OutlinedNumber,
    CounterStyle::Flag,          CounterStyle::Bookmark,
};

inline constexpr CounterStyle counterStyleFromId(int id)
{
    for (const auto style : counterStyles) {
        if (static_cast<int>(style) == id) {
            return style;
        }
    }
    return CounterStyle::SolidCircle;
}
