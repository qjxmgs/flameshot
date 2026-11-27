// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "strftimechooserwidget.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
struct FormatToken
{
    const char* code;
    const char* label;
};

const FormatToken dateTokens[] = {
    { "%Y", QT_TR_NOOP("Year (2000)") },
    { "%y", QT_TR_NOOP("Year (00-99)") },
    { "%C", QT_TR_NOOP("Century (00-99)") },
    { "%m", QT_TR_NOOP("Month (01-12)") },
    { "%d", QT_TR_NOOP("Day (01-31)") },
    { "%e", QT_TR_NOOP("Day of Month (1-31)") },
    { "%j", QT_TR_NOOP("Day (001-366)") },
    { "%u", QT_TR_NOOP("Week Day (1-7)") },
    { "%V", QT_TR_NOOP("Week (01-53)") },
    { "%F", QT_TR_NOOP("Full Date (%Y-%m-%d)") },
    { "%d-%m-%Y", QT_TR_NOOP("Full Date (%d-%m-%Y)") },
#ifndef Q_OS_WIN
    { "%b", QT_TR_NOOP("Month Name (jan)") },
    { "%B", QT_TR_NOOP("Month Name (january)") },
    { "%a", QT_TR_NOOP("Day Name (mon)") },
    { "%A", QT_TR_NOOP("Day Name (monday)") },
    { "%D", QT_TR_NOOP("Full Date (%m/%d/%y)") },
#endif
};

const FormatToken timeTokens[] = {
    { "%H", QT_TR_NOOP("Hour (00-23)") },
    { "%I", QT_TR_NOOP("Hour (01-12)") },
    { "%M", QT_TR_NOOP("Minute (00-59)") },
    { "%S", QT_TR_NOOP("Second (00-59)") },
#ifndef Q_OS_WIN
    { "%T", QT_TR_NOOP("Time (%H-%M-%S)") },
    { "%R", QT_TR_NOOP("Time (%H-%M)") },
#endif
};
}

StrftimeChooserWidget::StrftimeChooserWidget(QWidget* parent)
  : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    const auto addGroup = [this, layout](const QString& title,
                                         const auto& tokens) {
        auto* group = new QGroupBox(title, this);
        auto* grid = new QGridLayout(group);
        constexpr int columns = 3;
        int index = 0;
        for (const auto& token : tokens) {
            const auto code = QString::fromLatin1(token.code);
            const auto description = tr(token.label);
            const auto shortLabel =
              description.section(QStringLiteral(" ("), 0, 0);
            auto* button = new QPushButton(
              QStringLiteral("%1  %2").arg(code, shortLabel), group);
            button->setToolTip(description);
            button->setAccessibleName(
              QStringLiteral("%1 %2").arg(code, description));
            grid->addWidget(button, index / columns, index % columns);
            connect(button, &QPushButton::clicked, this, [this, code] {
                emit variableEmitted(code);
            });
            ++index;
        }
        layout->addWidget(group);
    };
    addGroup(tr("Date"), dateTokens);
    addGroup(tr("Time"), timeTokens);
}
