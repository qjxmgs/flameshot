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
    { "%Y",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Year (2000)") },
    { "%y",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Year (00-99)") },
    { "%C",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Century (00-99)") },
    { "%m",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Month (01-12)") },
    { "%d",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Day (01-31)") },
    { "%e",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Day of Month (1-31)") },
    { "%j",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Day (001-366)") },
    { "%u",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Week Day (1-7)") },
    { "%V",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Week (01-53)") },
    { "%F",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Full Date (%Y-%m-%d)") },
    { "%d-%m-%Y",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Full Date (%d-%m-%Y)") },
#ifndef Q_OS_WIN
    { "%b",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Month Name (jan)") },
    { "%B",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Month Name (january)") },
    { "%a",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Day Name (mon)") },
    { "%A",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Day Name (monday)") },
    { "%D",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Full Date (%m/%d/%y)") },
#endif
};

const FormatToken timeTokens[] = {
    { "%H",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Hour (00-23)") },
    { "%I",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Hour (01-12)") },
    { "%M",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Minute (00-59)") },
    { "%S",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Second (00-59)") },
#ifndef Q_OS_WIN
    { "%T",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Time (%H-%M-%S)") },
    { "%R",
      QT_TRANSLATE_NOOP("StrftimeChooserWidget", "Time (%H-%M)") },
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
