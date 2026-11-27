// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2021 Jeremy Borgman

#include "strfparse.h"

#include <QDate>

#include <ctime>
#include <string_view>

namespace strfparse {
namespace {
constexpr std::string_view supportedSpecifiers =
  "aAbBcCdDeFgGhHIjmMnprRStTuUVwWxXyYzZ";

std::string formatSpecifier(char specifier, const std::tm& time)
{
#ifdef Q_OS_WIN
    // The Windows CRT used by MinGW lacks some of the POSIX conversions
    // exposed in the filename editor. Match the POSIX numeric formats here.
    const auto date = QDate(time.tm_year + 1900, time.tm_mon + 1, time.tm_mday);
    int isoYear;
    switch (specifier) {
        case 'C':
            return QStringLiteral("%1")
              .arg(date.year() / 100, 2, 10, QLatin1Char('0'))
              .toStdString();
        case 'D':
            return date.toString(QStringLiteral("MM/dd/yy")).toStdString();
        case 'e':
            return QStringLiteral("%1").arg(date.day(), 2).toStdString();
        case 'F':
            return date.toString(Qt::ISODate).toStdString();
        case 'g':
        case 'G':
            date.weekNumber(&isoYear);
            return QStringLiteral("%1")
              .arg(specifier == 'G' ? isoYear : isoYear % 100,
                   specifier == 'G' ? 4 : 2,
                   10,
                   QLatin1Char('0'))
              .toStdString();
        case 'h':
            specifier = 'b';
            break;
        case 'n':
            return "\n";
        case 'r':
            return formatSpecifier('I', time) + ":" +
                   formatSpecifier('M', time) + ":" +
                   formatSpecifier('S', time) + " " +
                   formatSpecifier('p', time);
        case 'R':
            return formatSpecifier('H', time) + ":" +
                   formatSpecifier('M', time);
        case 't':
            return "\t";
        case 'T':
            return formatSpecifier('R', time) + ":" +
                   formatSpecifier('S', time);
        case 'u':
            return std::to_string(date.dayOfWeek());
        case 'V':
            return QStringLiteral("%1")
              .arg(date.weekNumber(), 2, 10, QLatin1Char('0'))
              .toStdString();
    }
#endif
    const char pattern[] = { '%', specifier, '\0' };
    char buffer[256];
    const auto length = std::strftime(buffer, sizeof(buffer), pattern, &time);
    return length > 0 ? std::string(buffer, length) : std::string(pattern, 2);
}
}

std::string format_time_string(const std::string& specifier)
{
    const auto timestamp = std::time(nullptr);
    const auto* local = std::localtime(&timestamp);
    if (!local) {
        return specifier;
    }
    const auto time = *local;

    std::string output;
    output.reserve(specifier.size());
    for (size_t i = 0; i < specifier.size(); ++i) {
        if (specifier[i] == '%' && i + 1 < specifier.size()) {
            const char code = specifier[i + 1];
            if (code == '%') {
                output += '%';
                ++i;
                continue;
            }
            if (supportedSpecifiers.find(code) != std::string_view::npos) {
                output += formatSpecifier(code, time);
                ++i;
                continue;
            }
        }
        output += specifier[i];
    }
    return output;
}
}
