// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2020 Yurii Puchkov at Namecheap & Contributors

#pragma once

#include "utils/confighandler.h"

#include <QList>
#include <QMap>
#include <QWidget>

class QCheckBox;
class QTableWidget;
class QVBoxLayout;

class ShortcutsWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ShortcutsWidget(QWidget* parent = nullptr);

private:
    enum class ShortcutCategory
    {
        Global,
        Drawing,
        Selection,
        Editing,
        Capture
    };

    struct ShortcutEntry
    {
        QString id;
        QString configKey;
        QString description;
        QString key;
        CaptureTool::Type toolType = CaptureTool::NONE;

        bool operator==(const ShortcutEntry& other) const = default;
    };

    using ShortcutGroups = QMap<ShortcutCategory, QList<ShortcutEntry>>;

    void initInfoTable();
    ShortcutGroups loadShortcuts();
    static ShortcutCategory categoryForTool(CaptureTool::Type type);
#if (defined(Q_OS_MACOS))
    const QString& nativeOSHotKeyText(const QString& text);
#endif

private slots:
    void populateInfoTable();
    void onShortcutCellClicked(int, int);

private:
#if (defined(Q_OS_MACOS))
    QString m_res;
#endif
    ConfigHandler m_config;
    QTableWidget* m_table;
    QVBoxLayout* m_layout;
    ShortcutGroups m_shortcuts;
#if defined(Q_OS_WIN)
    void checkPrintScreenForcesSnipping();
    bool isPrintScreenKeyForSnippingDisabled();
    bool disablePrintScreenKeyForSnipping();

    void initMsScreenclipCheckbox();
    bool isMsScreenclipRegistered();
    bool registerMsScreenclip();
    bool unregisterMsScreenclip();
    QCheckBox* m_registerMsScreenclip;
#endif
};
