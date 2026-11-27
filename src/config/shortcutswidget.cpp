// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2020 Yurii Puchkov at Namecheap & Contributors

#include "shortcutswidget.h"
#include "config/setshortcutwidget.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/globalvalues.h"

#include <QCheckBox>
#include <QDir>
#include <QHeaderView>
#include <QIcon>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRect>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

#include <memory>
#include <utility>

namespace {
constexpr int actionColumn = 0;
constexpr int shortcutColumn = 1;
constexpr int actionIdRole = Qt::UserRole + 1;
constexpr int configKeyRole = Qt::UserRole + 2;
constexpr int isBoundRole = Qt::UserRole + 3;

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

        const bool editable = !index.data(configKeyRole).toString().isEmpty();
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
    m_table->horizontalHeaderItem(actionColumn)
      ->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setSectionResizeMode(actionColumn, QHeaderView::Stretch);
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
    auto shortcuts = loadShortcuts();
    if (shortcuts == m_shortcuts) {
        return;
    }
    m_shortcuts = std::move(shortcuts);

    const auto current = m_table->currentIndex();
    const auto currentId =
      current.siblingAtColumn(actionColumn).data(actionIdRole).toString();
    const int currentColumn = current.column();
    const int scroll = m_table->verticalScrollBar()->value();
    const QMap<ShortcutCategory, QString> titles{
        { ShortcutCategory::Global, tr("Global Shortcuts") },
        { ShortcutCategory::Drawing, tr("Drawing and Annotation") },
        { ShortcutCategory::Selection, tr("Selection Controls") },
        { ShortcutCategory::Editing, tr("Editing and Tool Controls") },
        { ShortcutCategory::Capture, tr("Capture and Pinning") },
    };

    int rowCount = 0;
    for (const auto& entries : m_shortcuts) {
        rowCount += 1 + entries.size();
    }
    m_table->clearSpans();
    m_table->clearContents();
    m_table->setRowCount(rowCount);

    auto titleFont = m_table->font();
    titleFont.setBold(true);
    ToolFactory factory;
    int row = 0;
    int currentRow = -1;
    for (auto group = m_shortcuts.cbegin(); group != m_shortcuts.cend();
         ++group) {
        auto* title = new QTableWidgetItem(titles.value(group.key()));
        title->setFlags(Qt::NoItemFlags);
        title->setFont(titleFont);
        title->setForeground(QColor("#234569"));
        title->setBackground(QColor("#e4eefb"));
        m_table->setItem(row, actionColumn, title);
        // Qt still checks the covered cell when navigating the shortcut column.
        auto* coveredCell = new QTableWidgetItem;
        coveredCell->setFlags(Qt::NoItemFlags);
        m_table->setItem(row, shortcutColumn, coveredCell);
        m_table->setSpan(row, actionColumn, 1, m_table->columnCount());
        ++row;

        for (const auto& shortcut : group.value()) {
            const bool editable = !shortcut.configKey.isEmpty();
            auto key = shortcut.key;
            const bool isBound = !key.isEmpty();
#if defined(Q_OS_MACOS)
            key = nativeOSHotKeyText(key);
#endif
            auto* name = new QTableWidgetItem(shortcut.description);
            name->setToolTip(shortcut.description);
            name->setData(actionIdRole, shortcut.id);
            if (shortcut.toolType != CaptureTool::NONE) {
                const std::unique_ptr<CaptureTool> tool(
                  factory.CreateTool(shortcut.toolType));
                name->setIcon(tool->icon(Qt::white, false));
            }
            m_table->setItem(row, actionColumn, name);

            auto* keycap =
              new QTableWidgetItem(isBound ? key : tr("Unassigned"));
            keycap->setData(configKeyRole, shortcut.configKey);
            keycap->setData(isBoundRole, isBound);
            keycap->setToolTip(editable ? tr("Click to edit shortcut")
                                        : tr("Read-only"));
            m_table->setItem(row, shortcutColumn, keycap);
            if (shortcut.id == currentId) {
                currentRow = row;
            }
            ++row;
        }
    }
    if (currentRow >= 0) {
        m_table->setCurrentCell(currentRow, currentColumn);
    }
    m_table->verticalScrollBar()->setValue(scroll);
}

void ShortcutsWidget::onShortcutCellClicked(int row, int col)
{
    const auto* cell = m_table->item(row, col);
    if (col != shortcutColumn || !cell) {
        return;
    }
    const auto shortcutName = cell->data(configKeyRole).toString();
    if (shortcutName.isEmpty()) {
        return;
    }
    SetShortcutDialog setShortcutDialog(this, shortcutName);
    if (setShortcutDialog.exec() == QDialog::Rejected) {
        return;
    }
    QKeySequence shortcutValue = setShortcutDialog.shortcut();

#if defined(Q_OS_MACOS)
    const QKeySequence clearShortcut(Qt::CTRL | Qt::Key_Backspace);
#else
    const QKeySequence clearShortcut(Qt::Key_Backspace);
#endif
    if (shortcutValue == clearShortcut) {
        shortcutValue = QKeySequence();
    }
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

ShortcutsWidget::ShortcutCategory ShortcutsWidget::categoryForTool(
  CaptureTool::Type type)
{
    switch (type) {
        case CaptureTool::TYPE_PENCIL:
        case CaptureTool::TYPE_DRAWER:
        case CaptureTool::TYPE_ARROW:
        case CaptureTool::TYPE_SELECTION:
        case CaptureTool::TYPE_RECTANGLE:
        case CaptureTool::TYPE_CIRCLE:
        case CaptureTool::TYPE_MARKER:
        case CaptureTool::TYPE_TEXT:
        case CaptureTool::TYPE_CIRCLECOUNT:
        case CaptureTool::TYPE_PIXELATE:
        case CaptureTool::TYPE_INVERT:
            return ShortcutCategory::Drawing;
        case CaptureTool::TYPE_MOVESELECTION:
            return ShortcutCategory::Selection;
        case CaptureTool::TYPE_COPY:
        case CaptureTool::TYPE_SAVE:
        case CaptureTool::TYPE_EXIT:
#ifdef ENABLE_IMGUR
        case CaptureTool::TYPE_IMAGEUPLOADER:
#endif
        case CaptureTool::TYPE_OPEN_APP:
        case CaptureTool::TYPE_PIN:
        case CaptureTool::TYPE_ACCEPT:
            return ShortcutCategory::Capture;
        default:
            return ShortcutCategory::Editing;
    }
}

ShortcutsWidget::ShortcutGroups ShortcutsWidget::loadShortcuts()
{
    using Category = ShortcutCategory;
    ShortcutGroups groups;
    const auto addShortcut =
      [this, &groups](Category category,
                      const QString& name,
                      const QString& description,
                      CaptureTool::Type toolType = CaptureTool::NONE) {
          auto key = m_config.shortcut(name);
          groups[category].append(ShortcutEntry{
            name,
            name,
            QObject::tr(description.toStdString().c_str()),
            key.replace("Return", "Enter"),
            toolType,
          });
      };
    const auto addReadOnly = [&groups](Category category,
                                       const QString& id,
                                       const QString& description,
                                       const QString& key) {
        groups[category].append(ShortcutEntry{ id, {}, description, key });
    };

    ToolFactory factory;
    for (const auto type : CaptureToolButton::getIterableButtonTypes()) {
        const std::unique_ptr<CaptureTool> tool(factory.CreateTool(type));
        addShortcut(categoryForTool(type),
                    QVariant::fromValue(type).toString(),
                    tool->description(),
                    type);
        if (type == CaptureTool::TYPE_COPY && m_config.copyOnDoubleClick()) {
            addReadOnly(Category::Capture,
                        "COPY_DOUBLE_CLICK",
                        tool->description(),
                        tr("Left Double-click"));
        }
    }

    addShortcut(
      Category::Selection, "TYPE_RESIZE_LEFT", tr("Resize selection left 1px"));
    addShortcut(Category::Selection,
                "TYPE_RESIZE_RIGHT",
                tr("Resize selection right 1px"));
    addShortcut(
      Category::Selection, "TYPE_RESIZE_UP", tr("Resize selection up 1px"));
    addShortcut(
      Category::Selection, "TYPE_RESIZE_DOWN", tr("Resize selection down 1px"));
    addShortcut(Category::Selection,
                "TYPE_SYM_RESIZE_LEFT",
                tr("Symmetrically decrease width by 2px"));
    addShortcut(Category::Selection,
                "TYPE_SYM_RESIZE_RIGHT",
                tr("Symmetrically increase width by 2px"));
    addShortcut(Category::Selection,
                "TYPE_SYM_RESIZE_UP",
                tr("Symmetrically increase height by 2px"));
    addShortcut(Category::Selection,
                "TYPE_SYM_RESIZE_DOWN",
                tr("Symmetrically decrease height by 2px"));
    addShortcut(
      Category::Selection, "TYPE_SELECT_ALL", tr("Select entire screen"));
    addShortcut(
      Category::Selection, "TYPE_MOVE_LEFT", tr("Move selection left 1px"));
    addShortcut(
      Category::Selection, "TYPE_MOVE_RIGHT", tr("Move selection right 1px"));
    addShortcut(
      Category::Selection, "TYPE_MOVE_UP", tr("Move selection up 1px"));
    addShortcut(
      Category::Selection, "TYPE_MOVE_DOWN", tr("Move selection down 1px"));
    addShortcut(
      Category::Selection, "TYPE_CANCEL", tr("Cancel current selection"));

    addShortcut(Category::Editing, "TYPE_TOGGLE_PANEL", tr("Toggle side panel"));
    addShortcut(
      Category::Editing, "TYPE_GRAB_COLOR", tr("Grab a color from the screen"));
    addShortcut(Category::Editing,
                "TYPE_COMMIT_CURRENT_TOOL",
                tr("Commit text in text area"));
    addShortcut(Category::Editing,
                "TYPE_DELETE_CURRENT_TOOL",
                tr("Delete selected drawn object"));
    addReadOnly(Category::Editing,
                "SHOW_COLOR_PICKER",
                QObject::tr("Show color picker"),
                tr("Right Click"));
    addReadOnly(Category::Editing,
                "CHANGE_TOOL_SIZE",
                QObject::tr("Change the tool's size"),
                tr("Mouse Wheel"));

    addShortcut(Category::Capture,
                "TYPE_CLOSE_ACTIVE_PIN_WINDOW",
                tr("Close Active Pinned Window"));
    addReadOnly(Category::Capture,
                "QUIT_CAPTURE",
                QObject::tr("Quit capture"),
                QKeySequence(Qt::Key_Escape).toString());

    // Global hotkeys
#if defined(Q_OS_MACOS)
    addShortcut(Category::Global, "TAKE_SCREENSHOT", tr("Capture screen"));
#ifdef ENABLE_IMGUR
    addShortcut(
      Category::Global, "SCREENSHOT_HISTORY", tr("Screenshot history"));
#endif
#elif defined(Q_OS_WIN)
    if (isPrintScreenKeyForSnippingDisabled()) {
        addReadOnly(Category::Global,
                    "PRINT_SCREEN",
                    QObject::tr("Capture screen"),
                    "Print Screen");
    }
    addShortcut(Category::Global, "TAKE_SCREENSHOT", tr("Capture screen"));
#ifdef ENABLE_IMGUR
    addReadOnly(Category::Global,
                "SHIFT_PRINT_SCREEN",
                QObject::tr("Screenshot history"),
                "Shift+Print Screen");
#endif
#else
    // TODO - Linux doesn't support global shortcuts for (XServer and Wayland),
    // possibly it will be solved in the QHotKey library later. So it is
    // disabled for now.
#endif
    return groups;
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
