// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "configwindow.h"
#include "config/configresolver.h"
#include "config/filenameeditor.h"
#include "config/generalconf.h"
#include "config/shortcutswidget.h"
#include "config/visualseditor.h"
#include "core/qguiappcurrentscreen.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"
#include "utils/pathinfo.h"

#include <QCloseEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <utility>

namespace {
const auto windowSizeKey = QStringLiteral("WindowState/configWindowSize");
const auto settingsStyle = QStringLiteral(R"(
ConfigWindow { background: #f7faff; color: #17273d; }
QLabel#settingsHeading { font-size: 19px; font-weight: bold; }
QLabel#settingsError {
    background: #fff1e8; color: #803d1b; border-radius: 6px; padding: 8px;
}
QListWidget#settingsNavigation {
    background: #e8f1fd; border: 0; border-right: 1px solid #cddced;
    padding: 13px 8px; outline: 0;
}
QListWidget#settingsNavigation::item {
    min-height: 37px; padding: 0 9px; margin-bottom: 4px;
    border-left: 3px solid transparent; border-radius: 5px;
}
QListWidget#settingsNavigation::item:hover { background: #deebfc; }
QListWidget#settingsNavigation::item:selected {
    background: #cadefb; color: #124a9a; border-left: 3px solid #2166cf;
}
QListWidget#settingsNavigation::item:selected:active { background: #bed7fb; }
QListWidget#settingsNavigation::item:focus { outline: none; }
QScrollArea#settingsScroll { background: #f7faff; border: 0; }
QWidget#settingsScrollContent, QWidget#settingsViewport { background: #f7faff; }
QScrollBar { background: #e8eff8; border: 0; border-radius: 3px; margin: 0; }
QScrollBar:vertical { width: 7px; }
QScrollBar:horizontal { height: 7px; }
QScrollBar::handle { background: #9cafc6; border-radius: 3px; }
QScrollBar::handle:vertical { min-height: 26px; }
QScrollBar::handle:horizontal { min-width: 26px; }
QScrollBar::handle:hover { background: #7895b7; }
QScrollBar::handle:pressed { background: #5e7da3; }
QScrollBar::add-line, QScrollBar::sub-line {
    width: 0; height: 0; border: 0; background: none;
}
QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QScrollBar::up-arrow, QScrollBar::down-arrow,
QScrollBar::left-arrow, QScrollBar::right-arrow { image: none; }
QGroupBox {
    background: white; border: 1px solid #d7e1ed; border-radius: 8px;
    margin-top: 12px; padding-top: 6px;
}
QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left;
    left: 10px; padding: 0 4px; color: #20334d; font-weight: bold;
}
QPushButton, QToolButton {
    background: #f4f8fd; border: 1px solid #c3d2e4; border-radius: 5px;
    min-height: 24px; padding: 2px 9px; color: #17273d;
}
QPushButton:hover, QToolButton:hover { background: #e4efff; }
QPushButton:pressed, QToolButton:pressed { background: #d5e6ff; }
QPushButton:focus, QToolButton:focus { border-color: #2166cf; }
QPushButton:disabled, QToolButton:disabled { color: #758399; }
QPushButton#settingsPrimary { background: #2166cf; color: white; border-color: #2166cf; }
QPushButton#settingsPrimary:hover { background: #1956ba; }
QPushButton#settingsPrimary:focus { border-color: #112b63; }
QPushButton#settingsPrimary:pressed { background: #16499c; }
QPushButton#settingsPrimary:disabled { background: #aebdd2; border-color: #aebdd2; }
QLineEdit { background: white; border: 1px solid #c3d2e4;
    border-radius: 5px; min-height: 23px; padding: 2px 7px; }
QLineEdit:focus { border-color: #2166cf; }
QLineEdit:read-only { background: #edf3fa; }
QComboBox, QSpinBox { min-height: 27px; }
QComboBox QLineEdit { border: 0; min-height: 20px; padding: 0 6px; }
QTabWidget::pane { border: 1px solid #d7e1ed; border-radius: 7px; background: white; }
QTabBar::tab {
    background: #edf3fb; border: 1px solid #d7e1ed; border-radius: 5px;
    margin: 0 4px 4px 0; padding: 5px 12px;
}
QTabBar::tab:selected { background: #d7e8ff; color: #124a9a; border-color: #aac8ef; }
QTabBar::tab:focus { border-color: #2166cf; }
QToolButton#settingsSwatch { padding: 2px 3px; }
QToolButton#settingsSwatch:checked { border-color: #2166cf; background: #e0edff; }
QSlider#settingsOpacity::groove:horizontal {
    height: 4px; background: #d7e1ec; border-radius: 2px;
}
QSlider#settingsOpacity::sub-page:horizontal { background: #2166cf; border-radius: 2px; }
QSlider#settingsOpacity::handle:horizontal {
    background: white; border: 1px solid #7c99bf; border-radius: 7px;
    width: 14px; margin: -5px 0;
}
QSlider#settingsOpacity::handle:horizontal:hover,
QSlider#settingsOpacity:focus::handle:horizontal { border-color: #2166cf; }
QCheckBox#settingsToolChoice {
    background: #f8fbff; border: 1px solid #d7e1ed; border-radius: 5px;
    spacing: 5px; padding: 5px 6px;
}
QCheckBox#settingsToolChoice:hover { background: #e9f2ff; }
QCheckBox#settingsToolChoice:focus { border-color: #2166cf; }
QTableWidget#settingsShortcuts {
    border: 1px solid #d7e1ed; border-radius: 7px;
    background: white; alternate-background-color: #f1f6fc;
}
QTableWidget#settingsShortcuts::item { padding-left: 9px; }
QTableWidget#settingsShortcuts::item:selected { color: #153861; background: #daeaff; }
QHeaderView::section {
    border: 0; border-bottom: 1px solid #d7e1ed;
    background: #e8f1fc; padding: 6px 10px; font-weight: bold;
}
QFrame#settingsFormat {
    background: white; border: 1px solid #d7e1ed; border-radius: 8px;
}
)");
}

ConfigWindow::ConfigWindow(QWidget* parent)
  : QWidget(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(tr("Flameshot Settings"));

    QPalette light = palette();
    for (const auto& [role, color] :
         { std::pair{ QPalette::Window, "#f7faff" },
           std::pair{ QPalette::WindowText, "#17273d" },
           std::pair{ QPalette::Text, "#17273d" },
           std::pair{ QPalette::Base, "#ffffff" },
           std::pair{ QPalette::AlternateBase, "#f1f6fc" },
           std::pair{ QPalette::Button, "#f4f8fd" },
           std::pair{ QPalette::ButtonText, "#17273d" },
           std::pair{ QPalette::Highlight, "#2166cf" },
           std::pair{ QPalette::HighlightedText, "#ffffff" } }) {
        light.setColor(role, QColor(QString::fromLatin1(color)));
    }
    light.setColor(QPalette::Disabled, QPalette::Text, QColor("#66768d"));
    light.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#66768d"));
    light.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#66768d"));
    setPalette(light);
    setStyleSheet(settingsStyle);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* navigation = new QListWidget(this);
    navigation->setObjectName(QStringLiteral("settingsNavigation"));
    navigation->setAccessibleName(tr("Configuration"));
    navigation->setIconSize(QSize(19, 19));
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setSpacing(1);
    layout->addWidget(navigation);

    auto* pages = new QStackedWidget(this);
    layout->addWidget(pages, 1);

    const auto addPage = [this, navigation, pages](const QString& title,
                                                   const char* icon,
                                                   QWidget* content,
                                                   bool scroll = false) {
        auto* page = new QWidget(pages);
        auto* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(22, 17, 20, 16);
        pageLayout->setSpacing(10);

        auto* heading = new QLabel(title, page);
        heading->setObjectName(QStringLiteral("settingsHeading"));
        pageLayout->addWidget(heading);

        if (scroll) {
            auto* area = new QScrollArea(page);
            area->setObjectName(QStringLiteral("settingsScroll"));
            area->setWidgetResizable(true);
            area->viewport()->setObjectName(QStringLiteral("settingsViewport"));
            content->setObjectName(QStringLiteral("settingsScrollContent"));
            area->setWidget(content);
            pageLayout->addWidget(area, 1);
        } else {
            pageLayout->addWidget(content, 1);
        }
        initErrorIndicator(page, content);
        pages->addWidget(page);
        auto* item = new QListWidgetItem(
          QIcon(PathInfo::blackIconPath() + QString::fromLatin1(icon)),
          title,
          navigation);
        item->setSizeHint(QSize(0, 40));
    };

    auto* general = new GeneralConf(pages);
    auto* visuals = new VisualsEditor(pages);
    auto* filename = new FileNameEditor(pages);
    addPage(tr("General"), "config.svg", general);
    addPage(tr("Interface"), "graphics.svg", visuals, true);
    addPage(tr("Filename Editor"), "name_edition.svg", filename);
    addPage(tr("Shortcuts"), "shortcut.svg", new ShortcutsWidget(pages));

    int labelWidth = 0;
    for (int index = 0; index < navigation->count(); ++index) {
        labelWidth = qMax(labelWidth,
                          navigation->fontMetrics().horizontalAdvance(
                            navigation->item(index)->text()));
    }
    navigation->setFixedWidth(qMax(156, labelWidth + 68));
    connect(navigation,
            &QListWidget::currentRowChanged,
            pages,
            &QStackedWidget::setCurrentIndex);
    navigation->setCurrentRow(0);
    navigation->setFocus();

    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            &ConfigWindow::updateChildren);
    connect(this,
            &ConfigWindow::updateChildren,
            filename,
            &FileNameEditor::updateComponents);
    connect(this,
            &ConfigWindow::updateChildren,
            visuals,
            &VisualsEditor::updateComponents);
    connect(this,
            &ConfigWindow::updateChildren,
            general,
            &GeneralConf::updateComponents);

    const QSettings settings(ConfigHandler().configFilePath(),
                             QSettings::IniFormat);
    const auto savedSize = settings.value(windowSizeKey).toSize();
    auto requestedSize = savedSize.isEmpty() ? QSize(790, 700) : savedSize;
    if (const auto* screen = QGuiAppCurrentScreen().currentScreen()) {
        requestedSize = requestedSize.boundedTo(screen->availableSize());
    }
    layout->activate();
    resize(requestedSize);
    m_openingSize = size();
}

void ConfigWindow::closeEvent(QCloseEvent* e)
{
    QWidget::closeEvent(e);

    const auto normalSize = normalGeometry().size();
    if (!e->isAccepted() || normalSize.isEmpty() ||
        normalSize == m_openingSize) {
        return;
    }
    ConfigHandler config;
    if (config.hasError()) {
        return;
    }
    QSettings settings(config.configFilePath(), QSettings::IniFormat);
    settings.setValue(windowSizeKey, normalSize);
    settings.sync();
}

void ConfigWindow::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(e);
}

void ConfigWindow::initErrorIndicator(QWidget* tab, QWidget* widget)
{
    auto* label = new QLabel(tab);
    auto* btnResolve = new QPushButton(tr("Resolve"), tab);
    label->setText(tr(
      "<b>Configuration file has errors. Resolve them before continuing.</b>"));
    label->setObjectName(QStringLiteral("settingsError"));
    label->setWordWrap(true);

    const bool hasError = ConfigHandler().hasError();
    label->setVisible(hasError);
    btnResolve->setVisible(hasError);
    widget->setEnabled(!hasError);

    auto* layout = static_cast<QBoxLayout*>(tab->layout());
    layout->insertWidget(1, label);
    layout->insertWidget(2, btnResolve, 0, Qt::AlignLeft);

    // Sigslots
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::error,
            widget,
            [widget, label, btnResolve]() {
                widget->setEnabled(false);
                label->show();
                btnResolve->show();
            });
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::errorResolved,
            widget,
            [widget, label, btnResolve]() {
                widget->setEnabled(true);
                label->hide();
                btnResolve->hide();
            });
    connect(btnResolve, &QPushButton::clicked, this, []() {
        ConfigResolver().exec();
    });
}
