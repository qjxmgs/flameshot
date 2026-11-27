// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2020 Yurii Puchkov at Namecheap & Contributors

#include "shortcutswidget.h"
#include "config/setshortcutwidget.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/globalvalues.h"

#include <QCheckBox>
#include <QCursor>
#include <QDir>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMetaEnum>
#include <QPainter>
#include <QRect>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVector>

#include <memory>
#include <utility>

namespace {
constexpr int shortcutColumn = 1;
constexpr int canEditRole = Qt::UserRole + 1;
constexpr int isBoundRole = Qt::UserRole + 2;

class ShortcutKeyDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem row(option);
        initStyleOption(&row, index);
        const auto text = row.text;
        row.text.clear();
        option.widget->style()->drawControl(
          QStyle::CE_ItemViewItem, &row, painter, option.widget);

        const bool editable = index.data(canEditRole).toBool();
        const bool bound = index.data(isBoundRole).toBool();
        const auto textMetrics = option.fontMetrics;
        const int width = qMin(option.rect.width() - 12,
                               textMetrics.horizontalAdvance(text) + 18);
        const int height =
          qMin(option.rect.height() - 6, textMetrics.height() + 6);
        QRect keycap(0, 0, width, height);
        keycap.moveCenter(option.rect.center());

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(editable ? QColor("#a8bed9") : QColor("#d1dae7"),
                             1,
                             bound ? Qt::SolidLine : Qt::DashLine));
        painter->setBrush(editable ? QColor("#f9fcff") : QColor("#e9eff6"));
        painter->drawRoundedRect(keycap, 4, 4);
        painter->setPen(editable && bound ? QColor("#204269")
                                          : QColor("#5a6980"));
        painter->drawText(
          keycap,
          Qt::AlignCenter,
          textMetrics.elidedText(text, Qt::ElideRight, width - 8));
        painter->restore();
    }
};
}

ShortcutsWidget::ShortcutsWidget(QWidget* parent)
  : QWidget(parent)
{
    if (isWindow()) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowIcon(QIcon(GlobalValues::iconPath()));
        setWindowTitle(tr("Hot Keys"));

        QRect position = frameGeometry();
        QScreen* screen = QGuiAppCurrentScreen().currentScreen();
        position.moveCenter(screen->availableGeometry().center());
        move(position.topLeft());
    }

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(12);

#if defined(Q_OS_WIN)
    checkPrintScreenForcesSnipping();
#endif

    initInfoTable();
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            &ShortcutsWidget::populateInfoTable);

#if defined(Q_OS_WIN)
    initMsScreenclipCheckbox();
#endif

    if (isWindow()) {
        show();
    }
}

void ShortcutsWidget::initInfoTable()
{
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("settingsShortcuts"));
    m_table->setToolTip(tr("Available shortcuts in the screen capture mode."));
    m_layout->addWidget(m_table, 1);

    m_table->setColumnCount(2);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setIconSize(QSize(16, 16));
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->verticalHeader()->setDefaultSectionSize(
      qMax(29, m_table->fontMetrics().height() + 12));
    m_table->setItemDelegateForColumn(shortcutColumn,
                                      new ShortcutKeyDelegate(m_table));
    m_table->setHorizontalHeaderLabels({ tr("Action"), tr("Shortcut") });
    auto* header = m_table->horizontalHeader();
    header->setMinimumSectionSize(0);
    m_table->horizontalHeaderItem(0)->setTextAlignment(Qt::AlignLeft |
                                                       Qt::AlignVCenter);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(shortcutColumn, QHeaderView::Fixed);
    header->resizeSection(shortcutColumn,
                          qMax(156,
                               m_table->fontMetrics().horizontalAdvance(
                                 QStringLiteral("Ctrl+Shift+Backspace")) +
                                 30));

    connect(m_table,
            &QTableWidget::cellClicked,
            this,
            &ShortcutsWidget::onShortcutCellClicked);
    for (const auto key : { Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space }) {
        auto* activate = new QShortcut(QKeySequence(key), m_table);
        activate->setContext(Qt::WidgetShortcut);
        connect(activate, &QShortcut::activated, this, [this] {
            onShortcutCellClicked(m_table->currentRow(), shortcutColumn);
        });
    }
    populateInfoTable();
}

void ShortcutsWidget::populateInfoTable()
{
    const int row = m_table->currentRow();
    const int column = m_table->currentColumn();
    const int scroll = m_table->verticalScrollBar()->value();
    const auto previous = std::move(m_shortcuts);
    loadShortcuts();
    if (m_shortcuts == previous) {
        return;
    }
    m_table->setRowCount(m_shortcuts.size());

    const auto toolTypes = QMetaEnum::fromType<CaptureTool::Type>();
    const auto buttonTypes = CaptureToolButton::getIterableButtonTypes();
    ToolFactory factory;
    for (int i = 0; i < m_shortcuts.size(); ++i) {
        const auto& shortcut = m_shortcuts.at(i);
        const bool editable = !shortcut.at(0).isEmpty();
        const auto& description = shortcut.at(1);
        auto key = shortcut.at(2);
        const bool isBound = !key.isEmpty();
#if defined(Q_OS_MACOS)
        key = nativeOSHotKeyText(key);
#endif
        auto* name = new QTableWidgetItem(description);
        name->setToolTip(description);
        const auto toolType = static_cast<CaptureTool::Type>(
          toolTypes.keyToValue(shortcut.at(0).toLatin1().constData()));
        if (buttonTypes.contains(toolType)) {
            const std::unique_ptr<CaptureTool> tool(
              factory.CreateTool(toolType));
            name->setIcon(tool->icon(Qt::white, false));
        }
        m_table->setItem(i, 0, name);
        auto* keycap = new QTableWidgetItem(isBound ? key : tr("Unassigned"));
        keycap->setData(canEditRole, editable);
        keycap->setData(isBoundRole, isBound);
        keycap->setToolTip(editable ? tr("Click to edit shortcut")
                                    : tr("Read-only"));
        m_table->setItem(i, shortcutColumn, keycap);
    }
    if (row >= 0 && row < m_table->rowCount()) {
        m_table->setCurrentCell(row, column);
    }
    m_table->verticalScrollBar()->setValue(scroll);
}

void ShortcutsWidget::onShortcutCellClicked(int row, int col)
{
    if (col == shortcutColumn && row >= 0) {
        if (!m_table->item(row, col)->data(canEditRole).toBool()) {
            return;
        }

        QString shortcutName = m_shortcuts.at(row).at(0);
        SetShortcutDialog setShortcutDialog(this, shortcutName);
        if (setShortcutDialog.exec() != QDialog::Rejected) {
            QKeySequence shortcutValue = setShortcutDialog.shortcut();

            // set no shortcut is Backspace
#if defined(Q_OS_MACOS)
            if (shortcutValue == QKeySequence(Qt::CTRL | Qt::Key_Backspace)) {
                shortcutValue = QKeySequence("");
            }
#else
            if (shortcutValue == QKeySequence(Qt::Key_Backspace)) {
                shortcutValue = QKeySequence("");
            }
#endif
            if (m_config.setShortcut(shortcutName, shortcutValue.toString())) {
                populateInfoTable();
            } else {
                QMessageBox::warning(
                  this,
                  tr("Set Shortcut"),
                  tr("Could not save this shortcut. It may already be assigned "
                     "or reserved."));
            }
        }
    }
}

void ShortcutsWidget::loadShortcuts()
{
    m_shortcuts.clear();
    auto buttonTypes = CaptureToolButton::getIterableButtonTypes();

    // get shortcuts names from capture buttons
    for (const CaptureTool::Type& t : buttonTypes) {
        CaptureTool* tool = ToolFactory().CreateTool(t);
        QString shortcutName = QVariant::fromValue(t).toString();
        appendShortcut(shortcutName, tool->description());
        if (shortcutName == "TYPE_COPY") {
            if (m_config.copyOnDoubleClick()) {
                m_shortcuts << (QStringList() << "" << tool->description()
                                              << tr("Left Double-click"));
            }
        }
        delete tool;
    }

    // additional tools that don't have their own buttons
    appendShortcut("TYPE_TOGGLE_PANEL", tr("Toggle side panel"));
    appendShortcut("TYPE_GRAB_COLOR", tr("Grab a color from the screen"));
    appendShortcut("TYPE_RESIZE_LEFT", tr("Resize selection left 1px"));
    appendShortcut("TYPE_RESIZE_RIGHT", tr("Resize selection right 1px"));
    appendShortcut("TYPE_RESIZE_UP", tr("Resize selection up 1px"));
    appendShortcut("TYPE_RESIZE_DOWN", tr("Resize selection down 1px"));
    appendShortcut("TYPE_SYM_RESIZE_LEFT",
                   tr("Symmetrically decrease width by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_RIGHT",
                   tr("Symmetrically increase width by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_UP",
                   tr("Symmetrically increase height by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_DOWN",
                   tr("Symmetrically decrease height by 2px"));
    appendShortcut("TYPE_SELECT_ALL", tr("Select entire screen"));
    appendShortcut("TYPE_MOVE_LEFT", tr("Move selection left 1px"));
    appendShortcut("TYPE_MOVE_RIGHT", tr("Move selection right 1px"));
    appendShortcut("TYPE_MOVE_UP", tr("Move selection up 1px"));
    appendShortcut("TYPE_MOVE_DOWN", tr("Move selection down 1px"));
    appendShortcut("TYPE_COMMIT_CURRENT_TOOL", tr("Commit text in text area"));
    appendShortcut("TYPE_DELETE_CURRENT_TOOL",
                   tr("Delete selected drawn object"));
    appendShortcut("TYPE_CANCEL", tr("Cancel current selection"));
    appendShortcut("TYPE_CLOSE_ACTIVE_PIN_WINDOW",
                   tr("Close Active Pinned Window"));
    // non-editable shortcuts have an empty shortcut name

    m_shortcuts << (QStringList() << "" << QObject::tr("Quit capture")
                                  << QKeySequence(Qt::Key_Escape).toString());

    // Global hotkeys
#if defined(Q_OS_MACOS)
    appendShortcut("TAKE_SCREENSHOT", tr("Capture screen"));
#ifdef ENABLE_IMGUR
    appendShortcut("SCREENSHOT_HISTORY", tr("Screenshot history"));
#endif
#elif defined(Q_OS_WIN)
    if (this->isPrintScreenKeyForSnippingDisabled()) {
        m_shortcuts << (QStringList() << "" << QObject::tr("Capture screen")
                                      << "Print Screen");
    }
    appendShortcut("TAKE_SCREENSHOT", tr("Capture screen"));
#ifdef ENABLE_IMGUR
    m_shortcuts << (QStringList() << "" << QObject::tr("Screenshot history")
                                  << "Shift+Print Screen");
#endif
#else
    // TODO - Linux doesn't support global shortcuts for (XServer and Wayland),
    // possibly it will be solved in the QHotKey library later. So it is
    // disabled for now.
#endif
    m_shortcuts << (QStringList() << "" << QObject::tr("Show color picker")
                                  << tr("Right Click"));
    m_shortcuts << (QStringList() << "" << QObject::tr("Change the tool's size")
                                  << tr("Mouse Wheel"));
}

void ShortcutsWidget::appendShortcut(const QString& shortcutName,
                                     const QString& description)
{
    QString shortcut = ConfigHandler().shortcut(shortcutName);
    m_shortcuts << (QStringList()
                    << shortcutName
                    << QObject::tr(description.toStdString().c_str())
                    << shortcut.replace("Return", "Enter"));
}

#if defined(Q_OS_MACOS)
const QString& ShortcutsWidget::nativeOSHotKeyText(const QString& text)
{
    m_res = text;
    m_res.replace("Ctrl+", "⌘");
    m_res.replace("Alt+", "⌥");
    m_res.replace("Meta+", "⌃");
    m_res.replace("Shift+", "⇧");
    return m_res;
}
#endif

#if defined(Q_OS_WIN)
void ShortcutsWidget::checkPrintScreenForcesSnipping()
{
    if (!isPrintScreenKeyForSnippingDisabled() &&
        !ConfigHandler().ignorePrntScrForcesSnipping()) {
        QMessageBox msgBox;
        msgBox.setWindowTitle("Flameshot");
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setText(tr("It seems, that Windows forces to open its screenshot"
                          " tool when the 'Print Screen' key is pressed. Would "
                          "you like to disable this so that Flameshot can use "
                          "the 'Print Screen' key?") +
                       "\n\n" +
                       tr("Flameshot must be restarted for changes to take "
                          "effect."));
        QPushButton* yesBtn = msgBox.addButton(QMessageBox::Yes);
        QPushButton* noBtn = msgBox.addButton(QMessageBox::No);
        QPushButton* noDontAskAgainBtn =
          new QPushButton(tr("No, don't ask again"));
        msgBox.addButton(noDontAskAgainBtn, QMessageBox::RejectRole);
        msgBox.setDefaultButton(yesBtn);
        msgBox.exec();

        if (msgBox.clickedButton() == yesBtn) {
            if (!disablePrintScreenKeyForSnipping()) {
                QMessageBox::warning(
                  this, "Flameshot", tr("The registry could not be changed!"));
            }
        } else if (msgBox.clickedButton() == noDontAskAgainBtn) {
            ConfigHandler().setIgnorePrntScrForcesSnipping(true);
        }
    }
}

bool ShortcutsWidget::isPrintScreenKeyForSnippingDisabled()
{
    QSettings PrintKeyForSnipping("HKEY_CURRENT_USER\\Control Panel\\Keyboard",
                                  QSettings::NativeFormat);
    return PrintKeyForSnipping.value("PrintScreenKeyForSnippingEnabled", 1)
             .toInt() == 0;
}

bool ShortcutsWidget::disablePrintScreenKeyForSnipping()
{
    QSettings PrintKeyForSnipping("HKEY_CURRENT_USER\\Control Panel\\Keyboard",
                                  QSettings::NativeFormat);
    PrintKeyForSnipping.setValue("PrintScreenKeyForSnippingEnabled", 0);
    PrintKeyForSnipping.sync();
    if (QSettings::AccessError == PrintKeyForSnipping.status()) {
        return false;
    }
    return this->isPrintScreenKeyForSnippingDisabled();
}

void ShortcutsWidget::initMsScreenclipCheckbox()
{
    m_registerMsScreenclip =
      new QCheckBox(tr("Register Flameshot as MS-SCREENCLIP application "
                       "(administrator privileges required)"),
                    this);
    m_registerMsScreenclip->setToolTip(
      tr("After registering, you can select Flameshot as the default "
         "screenshot application in Windows Settings."));
    m_registerMsScreenclip->setChecked(isMsScreenclipRegistered());
    m_layout->addWidget(m_registerMsScreenclip);

    connect(
      m_registerMsScreenclip, &QCheckBox::clicked, this, [this](bool checked) {
          if (checked) {
              if (!registerMsScreenclip()) {
                  QMessageBox::warning(
                    this,
                    "Flameshot",
                    tr("The registry could not be changed!") + "\n" +
                      tr("You may start Flameshot as administrator ONCE and "
                         "try again!"));
                  m_registerMsScreenclip->setChecked(false);
              }
          } else {
              if (!unregisterMsScreenclip()) {
                  QMessageBox::warning(
                    this,
                    "Flameshot",
                    tr("The registry could not be changed!") + "\n" +
                      tr("You may start Flameshot as administrator ONCE and "
                         "try again!"));
                  m_registerMsScreenclip->setChecked(true);
              }
          }
      });
}

bool ShortcutsWidget::isMsScreenclipRegistered()
{
    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\Flameshot\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    QString value = URLAssociations.value("ms-screenclip", "").toString();
    if (value.toLower() != "flameshot")
        return false;

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    value = RegisteredApplications.value("Flameshot", "").toString();
    if (value.toLower() !=
        QString("SOFTWARE\\Flameshot\\Capabilities").toLower())
        return false;

    QSettings FlameshotShellCmd(
      "HKEY_CURRENT_USER\\Software\\Classes\\Flameshot\\Shell\\Open\\command",
      QSettings::NativeFormat);
    value = FlameshotShellCmd.value(".").toString();
    if (value.toLower() != QString("\"" +
                                   QDir::toNativeSeparators(
                                     QCoreApplication::applicationFilePath()) +
                                   "\" gui")
                             .toLower())
        return false;

    return true; // All registry entries found
}

bool ShortcutsWidget::registerMsScreenclip()
{
    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\Flameshot\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    URLAssociations.setValue("ms-screenclip", "Flameshot");
    URLAssociations.sync();
    if (QSettings::AccessError == URLAssociations.status()) {
        return false;
    }

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    RegisteredApplications.setValue("Flameshot",
                                    "SOFTWARE\\Flameshot\\Capabilities");
    RegisteredApplications.sync();
    if (QSettings::AccessError == RegisteredApplications.status()) {
        return false;
    }

    QSettings FlameshotShellCmd(
      "HKEY_CURRENT_USER\\Software\\Classes\\Flameshot\\Shell\\Open\\command",
      QSettings::NativeFormat);
    FlameshotShellCmd.setValue(
      ".",
      "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) +
        "\" gui");
    FlameshotShellCmd.sync();
    if (QSettings::AccessError == FlameshotShellCmd.status()) {
        return false;
    }

    return isMsScreenclipRegistered();
}

bool ShortcutsWidget::unregisterMsScreenclip()
{
    QSettings FlameshotShellCmd("HKEY_CURRENT_USER\\Software\\Classes",
                                QSettings::NativeFormat);
    FlameshotShellCmd.remove("Flameshot");
    FlameshotShellCmd.sync();
    if (QSettings::AccessError == FlameshotShellCmd.status()) {
        return false;
    }

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    RegisteredApplications.remove("Flameshot");
    RegisteredApplications.sync();
    if (QSettings::AccessError == RegisteredApplications.status()) {
        return false;
    }

    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\Flameshot\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    URLAssociations.remove("ms-screenclip");
    URLAssociations.sync();
    if (QSettings::AccessError == URLAssociations.status()) {
        return false;
    }

    return !isMsScreenclipRegistered();
}

#endif
