// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "generalconf.h"
#include "utils/confighandler.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QImageWriter>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QVBoxLayout>

namespace {
constexpr int optionInset = 8;
constexpr int checkBoxDiameter = 16;
constexpr int checkBoxGap = 8;
constexpr int optionLabelStart = optionInset + checkBoxDiameter + checkBoxGap;
constexpr int optionHorizontalSpace = optionLabelStart + optionInset;

class SettingsCheckBox : public QCheckBox
{
public:
    SettingsCheckBox(const QString& text, QWidget* parent)
      : QCheckBox(text, parent)
    {
        auto policy = sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::Expanding);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    QSize sizeHint() const override
    {
        const int width = qMin(
          410, fontMetrics().horizontalAdvance(text()) + optionHorizontalSpace);
        return QSize(width, heightForWidth(width));
    }

    QSize minimumSizeHint() const override
    {
        return QSize(165, qMax(29, fontMetrics().height() + 8));
    }

    int heightForWidth(int width) const override
    {
        const auto bounds = fontMetrics().boundingRect(
          QRect(0, 0, qMax(1, width - optionHorizontalSpace), 0),
          Qt::TextWordWrap,
          text());
        return qMax(29, bounds.height() + 8);
    }

protected:
    bool hitButton(const QPoint& pos) const override
    {
        return rect().contains(pos);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto area = rect().adjusted(1, 1, -1, -1);
        if (underMouse() || hasFocus()) {
            painter.setPen(hasFocus() ? QPen(QColor("#8fb8ef")) : Qt::NoPen);
            painter.setBrush(QColor("#edf5ff"));
            painter.drawRoundedRect(area, 5, 5);
        }

        const QRect label(
          optionLabelStart, 0, width() - optionHorizontalSpace, height());
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(
          label, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text());

        const QPointF center(optionInset + checkBoxDiameter / 2.0,
                             height() / 2.0);
        const QRectF indicator(optionInset + 0.5,
                               center.y() - checkBoxDiameter / 2.0 + 0.5,
                               checkBoxDiameter - 1,
                               checkBoxDiameter - 1);
        QColor outline = isChecked() ? QColor("#2166cf") : QColor("#899ab1");
        if (isDown() || !isEnabled()) {
            outline = outline.lighter(125);
        }
        painter.setPen(outline);
        painter.setBrush(isChecked() ? outline : QColor(Qt::white));
        painter.drawEllipse(indicator);

        if (isChecked()) {
            const QPointF check[] = {
                center + QPointF(-4, 0),
                center + QPointF(-1.25, 2.75),
                center + QPointF(4, -2.75),
            };
            painter.setPen(
              QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPolyline(check, 3);
        }
    }
};
}

GeneralConf::GeneralConf(QWidget* parent)
  : QWidget(parent)
  , m_historyConfirmationToDelete(nullptr)
  , m_undoLimit(nullptr)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(10);
    initScrollArea();

    beginOptionsSection(tr("Startup and notifications"), 2);
    initAutostart();
    initShowTrayIcon();
    initShowDesktopNotification();
#if !defined(DISABLE_UPDATE_CHECKER)
    initCheckForUpdates();
#endif
    initAutoCloseIdleDaemon();
    initShowAbortNotification();
    initShowStartupLaunchMessage();

    initSaveSettings();
    initShowSelectionGeometry();

    beginOptionsSection(tr("Capture behavior"), 2);
    initShowQuitPrompt();
    initAllowMultipleGuiInstances();
    initSaveLastRegion();
    initShowHelp();
    initShowSidePanelButton();
    initUseJpgForClipboard();
    initCopyOnDoubleClick();
    initSaveAfterCopy();
    initCopyPathAfterSave();
    initAntialiasingPinZoom();
    initInsecurePixelate();
#if !defined(Q_OS_MACOS)
    initCaptureActiveMonitor();
#endif
#if defined(Q_OS_MACOS)
    initUseNativeFullscreen();
#endif
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    initUseX11LegacyScreenshot();
#endif
    initPredefinedColorPaletteLarge();
    initShowMagnifier();
    initSquareMagnifier();
    initReverseArrow();
    initDrawCircleCounterOutline();
#ifdef ENABLE_IMGUR
    beginOptionsSection(tr("Uploads"), 1);
    initCopyAndCloseAfterUpload();
    initUploadWithoutConfirmation();
    initHistoryConfirmationToDelete();
    initUploadHistoryMax();
    initUploadClientSecret();
#endif
    m_scrollAreaLayout->addStretch();
    initConfigButtons();
    updateComponents();
}

QVBoxLayout* GeneralConf::addSection(const QString& title)
{
    auto* box = new QGroupBox(title);
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(9, 8, 9, 9);
    layout->setSpacing(2);
    m_scrollAreaLayout->addWidget(box);
    return layout;
}

void GeneralConf::beginOptionsSection(const QString& title, int columns)
{
    m_optionsLayout = new QGridLayout();
    m_optionsLayout->setHorizontalSpacing(12);
    m_optionsLayout->setVerticalSpacing(2);
    for (int column = 0; column < columns; ++column) {
        m_optionsLayout->setColumnStretch(column, 1);
    }
    addSection(title)->addLayout(m_optionsLayout);
    m_optionColumns = columns;
    m_optionCount = 0;
}

void GeneralConf::addOption(QWidget* option)
{
    const int index = m_optionCount++;
    m_optionsLayout->addWidget(
      option, index / m_optionColumns, index % m_optionColumns);
}

void GeneralConf::updateComponents()
{
    ConfigHandler config;
    m_helpMessage->setChecked(config.showHelp());
    m_sidePanelButton->setChecked(config.showSidePanelButton());
    m_sysNotifications->setChecked(config.showDesktopNotification());
    m_abortNotifications->setChecked(config.showAbortNotification());
    m_autostart->setChecked(config.startupLaunch());
    m_saveAfterCopy->setChecked(config.saveAfterCopy());
    m_copyPathAfterSave->setChecked(config.copyPathAfterSave());
    m_antialiasingPinZoom->setChecked(config.antialiasingPinZoom());
    m_useJpgForClipboard->setChecked(config.useJpgForClipboard());
    m_copyOnDoubleClick->setChecked(config.copyOnDoubleClick());
#ifdef ENABLE_IMGUR
    m_uploadWithoutConfirmation->setChecked(config.uploadWithoutConfirmation());
    m_copyURLAfterUpload->setChecked(config.copyURLAfterUpload());
    m_historyConfirmationToDelete->setChecked(
      config.historyConfirmationToDelete());

    const QSignalBlocker blockUploadHistory(m_uploadHistoryMax);
    m_uploadHistoryMax->setValue(config.uploadHistoryMax());
#endif
#if !defined(DISABLE_UPDATE_CHECKER)
    m_checkForUpdates->setChecked(config.checkForUpdates());
#endif
    m_allowMultipleGuiInstances->setChecked(config.allowMultipleGuiInstances());
    m_showMagnifier->setChecked(config.showMagnifier());
    m_squareMagnifier->setChecked(config.squareMagnifier());
    m_saveLastRegion->setChecked(config.saveLastRegion());
    m_reverseArrow->setChecked(config.reverseArrow());
    m_drawCircleCounterOutline->setChecked(config.drawCircleCounterOutline());
    m_autoCloseIdleDaemon->setChecked(config.autoCloseIdleDaemon());
    m_predefinedColorPaletteLarge->setChecked(
      config.predefinedColorPaletteLarge());
    m_showStartupLaunchMessage->setChecked(config.showStartupLaunchMessage());
    m_showQuitPrompt->setChecked(config.showQuitPrompt());
    m_screenshotPathFixedCheck->setChecked(config.savePathFixed());
    const QSignalBlocker blockUndo(m_undoLimit);
    const QSignalBlocker blockFormat(m_setSaveAsFileExtension);
    const QSignalBlocker blockGeometry(m_selectGeometryLocation);
    const QSignalBlocker blockTimeout(m_xywhTimeout);
    const QSignalBlocker blockQuality(m_jpegQuality);
    m_undoLimit->setValue(config.undoLimit());
    m_setSaveAsFileExtension->setCurrentIndex(
      m_setSaveAsFileExtension->findText(config.saveAsFileExtension()));
    m_selectGeometryLocation->setCurrentIndex(
      m_selectGeometryLocation->findData(
        config.value("showSelectionGeometry")));
    m_xywhTimeout->setValue(
      config.value("showSelectionGeometryHideTime").toInt());
    m_jpegQuality->setValue(config.value("jpegQuality").toInt());
    m_insecurePixelate->setChecked(config.insecurePixelate());

    const auto savePath = config.savePath();
    m_savePath->setText(savePath);
    m_savePath->setToolTip(savePath);

    m_showTray->setChecked(!config.disabledTrayIcon());

#if !defined(Q_OS_MACOS)
    m_captureActiveMonitor->setChecked(config.captureActiveMonitor());
#endif
#if defined(Q_OS_MACOS)
    m_useNativeFullscreen->setChecked(config.useNativeFullscreen());
#endif
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    m_useX11LegacyScreenshot->setChecked(config.useX11LegacyScreenshot());
#endif
}

void GeneralConf::saveLastRegion(bool checked)
{
    ConfigHandler().setSaveLastRegion(checked);
}

void GeneralConf::showHelpChanged(bool checked)
{
    ConfigHandler().setShowHelp(checked);
}

void GeneralConf::showSidePanelButtonChanged(bool checked)
{
    ConfigHandler().setShowSidePanelButton(checked);
}

void GeneralConf::showDesktopNotificationChanged(bool checked)
{
    ConfigHandler().setShowDesktopNotification(checked);
}

void GeneralConf::showAbortNotificationChanged(bool checked)
{
    ConfigHandler().setShowAbortNotification(checked);
}

#if !defined(DISABLE_UPDATE_CHECKER)
void GeneralConf::checkForUpdatesChanged(bool checked)
{
    ConfigHandler().setCheckForUpdates(checked);
}
#endif

void GeneralConf::allowMultipleGuiInstancesChanged(bool checked)
{
    ConfigHandler().setAllowMultipleGuiInstances(checked);
}

void GeneralConf::autoCloseIdleDaemonChanged(bool checked)
{
    ConfigHandler().setAutoCloseIdleDaemon(checked);
}

void GeneralConf::autostartChanged(bool checked)
{
    ConfigHandler().setStartupLaunch(checked);
}

void GeneralConf::importConfiguration()
{
    QString fileName = QFileDialog::getOpenFileName(this, tr("Import"));
    if (fileName.isEmpty()) {
        return;
    }
    QFile file(fileName);
    if (!file.open(QFile::ReadOnly)) {
        QMessageBox::about(this, tr("Error"), tr("Unable to read file."));
        return;
    }
    QStringDecoder decoder(QStringDecoder::System);
    QString text = decoder(file.readAll());
    file.close();

    QFile config(ConfigHandler().configFilePath());
    if (!config.open(QFile::WriteOnly)) {
        QMessageBox::about(this, tr("Error"), tr("Unable to write file."));
        return;
    }
    QStringEncoder encoder(QStringEncoder::System);
    config.write(encoder(text));
    config.close();
}

void GeneralConf::exportFileConfiguration()
{
    const QString defaultFileName = ConfigHandler().configFilePath();
    QString fileName =
      QFileDialog::getSaveFileName(this, tr("Save File"), defaultFileName);

    // Cancel button or target same as source
    if (fileName.isEmpty() ||
        QFileInfo(fileName) == QFileInfo(defaultFileName)) {
        return;
    }

    QFile targetFile(fileName);
    if (targetFile.exists()) {
        targetFile.remove();
    }
    bool ok = QFile::copy(ConfigHandler().configFilePath(), fileName);
    if (!ok) {
        QMessageBox::about(this, tr("Error"), tr("Unable to write file."));
    }
}

void GeneralConf::resetConfiguration()
{
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(
      this,
      tr("Confirm Reset"),
      tr("Are you sure you want to reset the configuration?"),
      QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        ConfigHandler().setDefaultSettings();
        updateComponents();
    }
}

void GeneralConf::initScrollArea()
{
    auto* scrollArea = new QScrollArea(this);
    m_layout->addWidget(scrollArea, 1);

    scrollArea->viewport()->setObjectName(QStringLiteral("settingsViewport"));
    auto* content = new QWidget(scrollArea);
    content->setObjectName(QStringLiteral("settingsScrollContent"));
    scrollArea->setWidget(content);
    scrollArea->setWidgetResizable(true);
    scrollArea->setObjectName(QStringLiteral("settingsScroll"));
    m_scrollAreaLayout = new QVBoxLayout(content);
    m_scrollAreaLayout->setContentsMargins(0, 0, 8, 0);
    m_scrollAreaLayout->setSpacing(6);
}

void GeneralConf::initShowHelp()
{
    m_helpMessage = new SettingsCheckBox(tr("Show help message"), this);
    m_helpMessage->setToolTip(tr("Show the help message at the beginning "
                                 "in the capture mode"));
    addOption(m_helpMessage);

    connect(
      m_helpMessage, &QCheckBox::clicked, this, &GeneralConf::showHelpChanged);
}

void GeneralConf::initSaveLastRegion()
{
    m_saveLastRegion =
      new SettingsCheckBox(tr("Use last region for GUI mode"), this);
    m_saveLastRegion->setToolTip(
      tr("Use the last region as the default selection for the next screenshot "
         "in GUI mode"));
    addOption(m_saveLastRegion);

    connect(m_saveLastRegion,
            &QCheckBox::clicked,
            this,
            &GeneralConf::saveLastRegion);
}

void GeneralConf::initShowSidePanelButton()
{
    m_sidePanelButton =
      new SettingsCheckBox(tr("Show the side panel button"), this);
    m_sidePanelButton->setToolTip(
      tr("Show the side panel toggle button in the capture mode"));
    addOption(m_sidePanelButton);

    connect(m_sidePanelButton,
            &QCheckBox::clicked,
            this,
            &GeneralConf::showSidePanelButtonChanged);
}

void GeneralConf::initShowDesktopNotification()
{
    m_sysNotifications =
      new SettingsCheckBox(tr("Show desktop notifications"), this);
    m_sysNotifications->setToolTip(tr("Enable desktop notifications"));
    addOption(m_sysNotifications);

    connect(m_sysNotifications,
            &QCheckBox::clicked,
            this,
            &GeneralConf::showDesktopNotificationChanged);
}

void GeneralConf::initShowAbortNotification()
{
    m_abortNotifications =
      new SettingsCheckBox(tr("Show abort notifications"), this);
    m_abortNotifications->setToolTip(tr("Enable abort notifications"));
    addOption(m_abortNotifications);

    connect(m_abortNotifications,
            &QCheckBox::clicked,
            this,
            &GeneralConf::showAbortNotificationChanged);
}

void GeneralConf::initShowTrayIcon()
{
    m_showTray = new SettingsCheckBox(tr("Show tray icon"), this);
    m_showTray->setToolTip(tr("Show icon in the system tray"));
    addOption(m_showTray);

    connect(m_showTray, &QCheckBox::clicked, this, [](bool checked) {
        ConfigHandler().setDisabledTrayIcon(!checked);
    });
}

void GeneralConf::initHistoryConfirmationToDelete()
{
    m_historyConfirmationToDelete = new SettingsCheckBox(
      tr("Confirmation required to delete screenshot from the latest uploads"),
      this);
    m_historyConfirmationToDelete->setToolTip(
      tr("Ask for confirmation to delete screenshot from the latest uploads"));
    addOption(m_historyConfirmationToDelete);

    connect(m_historyConfirmationToDelete,
            &QCheckBox::clicked,
            this,
            &GeneralConf::historyConfirmationToDelete);
}

void GeneralConf::initConfigButtons()
{
    auto* buttonLayout = new QHBoxLayout();
    auto* box = new QGroupBox(tr("Configuration File"));
    box->setFlat(true);
    box->setLayout(buttonLayout);
    m_layout->addWidget(box);

    m_exportButton = new QPushButton(tr("Export"));
    buttonLayout->addWidget(m_exportButton);
    connect(m_exportButton,
            &QPushButton::clicked,
            this,
            &GeneralConf::exportFileConfiguration);

    m_importButton = new QPushButton(tr("Import"));
    buttonLayout->addWidget(m_importButton);
    connect(m_importButton,
            &QPushButton::clicked,
            this,
            &GeneralConf::importConfiguration);

    m_resetButton = new QPushButton(tr("Reset"));
    buttonLayout->addWidget(m_resetButton);
    connect(m_resetButton,
            &QPushButton::clicked,
            this,
            &GeneralConf::resetConfiguration);
}

#if !defined(DISABLE_UPDATE_CHECKER)
void GeneralConf::initCheckForUpdates()
{
    m_checkForUpdates =
      new SettingsCheckBox(tr("Automatic check for updates"), this);
    m_checkForUpdates->setToolTip(tr("Check for updates automatically"));
    addOption(m_checkForUpdates);

    connect(m_checkForUpdates,
            &QCheckBox::clicked,
            this,
            &GeneralConf::checkForUpdatesChanged);
}
#endif

void GeneralConf::initAllowMultipleGuiInstances()
{
    m_allowMultipleGuiInstances = new SettingsCheckBox(
      tr("Allow multiple flameshot GUI instances simultaneously"), this);
    m_allowMultipleGuiInstances->setToolTip(tr(
      "This allows you to take screenshots of Flameshot itself for example"));
    addOption(m_allowMultipleGuiInstances);
    connect(m_allowMultipleGuiInstances,
            &QCheckBox::clicked,
            this,
            &GeneralConf::allowMultipleGuiInstancesChanged);
}

void GeneralConf::initAutoCloseIdleDaemon()
{
    m_autoCloseIdleDaemon =
      new SettingsCheckBox(tr("Close flameshot when idle"), this);
    m_autoCloseIdleDaemon->setToolTip(tr(
      "Automatically close daemon (background process) when it is not needed"));
    addOption(m_autoCloseIdleDaemon);
    connect(m_autoCloseIdleDaemon,
            &QCheckBox::clicked,
            this,
            &GeneralConf::autoCloseIdleDaemonChanged);
}

void GeneralConf::initAutostart()
{
    m_autostart =
      new SettingsCheckBox(tr("Launch in background at startup"), this);
    m_autostart->setToolTip(tr(
      "Launch Flameshot daemon (background process) when computer is booted"));
    addOption(m_autostart);

    connect(
      m_autostart, &QCheckBox::clicked, this, &GeneralConf::autostartChanged);
}

void GeneralConf::initShowStartupLaunchMessage()
{
    m_showStartupLaunchMessage =
      new SettingsCheckBox(tr("Show welcome message on launch"), this);
    ConfigHandler config;
    m_showStartupLaunchMessage->setToolTip(
      tr("Show the welcome message box in the middle of the screen while "
         "taking a screenshot"));
    addOption(m_showStartupLaunchMessage);

    connect(m_showStartupLaunchMessage, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setShowStartupLaunchMessage(checked);
    });
}

void GeneralConf::initShowQuitPrompt()
{
    m_showQuitPrompt =
      new SettingsCheckBox(tr("Ask before quit capture"), this);
    ConfigHandler config;
    m_showQuitPrompt->setToolTip(
      tr("Show the confirmation prompt before ESC quit"));
    addOption(m_showQuitPrompt);

    connect(m_showQuitPrompt, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setShowQuitPrompt(checked);
    });
}

void GeneralConf::initPredefinedColorPaletteLarge()
{
    m_predefinedColorPaletteLarge =
      new SettingsCheckBox(tr("Use large predefined color palette"), this);
    m_predefinedColorPaletteLarge->setToolTip(
      tr("Use a large predefined color palette"));
    addOption(m_predefinedColorPaletteLarge);

    connect(
      m_predefinedColorPaletteLarge, &QCheckBox::clicked, [](bool checked) {
          ConfigHandler().setPredefinedColorPaletteLarge(checked);
      });
}
void GeneralConf::initCopyOnDoubleClick()
{
    m_copyOnDoubleClick =
      new SettingsCheckBox(tr("Copy on double click"), this);
    m_copyOnDoubleClick->setToolTip(
      tr("Enable Copy to clipboard on Double Click"));
    addOption(m_copyOnDoubleClick);

    connect(m_copyOnDoubleClick, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setCopyOnDoubleClick(checked);
    });
}

void GeneralConf::initCopyAndCloseAfterUpload()
{
    m_copyURLAfterUpload =
      new SettingsCheckBox(tr("Copy URL after upload"), this);
    m_copyURLAfterUpload->setToolTip(
      tr("Copy URL after uploading was successful"));
    addOption(m_copyURLAfterUpload);

    connect(m_copyURLAfterUpload, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setCopyURLAfterUpload(checked);
    });
}

void GeneralConf::initSaveAfterCopy()
{
    m_saveAfterCopy = new SettingsCheckBox(tr("Save image after copy"), this);
    m_saveAfterCopy->setToolTip(
      tr("After copying the screenshot, save it to a file as well"));
    addOption(m_saveAfterCopy);
    connect(m_saveAfterCopy,
            &QCheckBox::clicked,
            this,
            &GeneralConf::saveAfterCopyChanged);
}

void GeneralConf::initSaveSettings()
{
    auto* vboxLayout = addSection(tr("Save settings"));
    vboxLayout->setSpacing(7);
    auto* pathLayout = new QHBoxLayout();

    QString path = ConfigHandler().savePath();
    m_savePath = new QLineEdit(path, this);
    m_savePath->setReadOnly(true);
    auto* pathLabel = new QLabel(tr("Save Path"), this);
    pathLabel->setBuddy(m_savePath);
    pathLayout->addWidget(pathLabel);
    pathLayout->addWidget(m_savePath, 1);

    m_changeSaveButton = new QPushButton(tr("Change..."), this);
    pathLayout->addWidget(m_changeSaveButton);
    connect(m_changeSaveButton,
            &QPushButton::clicked,
            this,
            &GeneralConf::changeSavePath);

    m_screenshotPathFixedCheck =
      new QCheckBox(tr("Use fixed path for screenshots to save"), this);
    connect(m_screenshotPathFixedCheck,
            &QCheckBox::clicked,
            this,
            &GeneralConf::togglePathFixed);

    vboxLayout->addLayout(pathLayout);
    vboxLayout->addWidget(m_screenshotPathFixedCheck);

    auto* extensionLayout = new QHBoxLayout();

    extensionLayout->addWidget(
      new QLabel(tr("Preferred save file extension:")));
    m_setSaveAsFileExtension = new QComboBox(this);

    QStringList imageFormatList;
    for (const auto& mimeType : QImageWriter::supportedImageFormats())
        imageFormatList.append(mimeType);

    m_setSaveAsFileExtension->addItems(imageFormatList);

    int currentIndex =
      m_setSaveAsFileExtension->findText(ConfigHandler().saveAsFileExtension());
    m_setSaveAsFileExtension->setCurrentIndex(currentIndex);

    connect(m_setSaveAsFileExtension,
            &QComboBox::currentTextChanged,
            this,
            &GeneralConf::setSaveAsFileExtension);

    extensionLayout->addStretch();
    extensionLayout->addWidget(m_setSaveAsFileExtension);
    vboxLayout->addLayout(extensionLayout);
    initUndoLimit(vboxLayout);
    initJpegQuality(vboxLayout);
}

void GeneralConf::historyConfirmationToDelete(bool checked)
{
    ConfigHandler().setHistoryConfirmationToDelete(checked);
}

void GeneralConf::initUploadHistoryMax()
{
    auto* row = new QHBoxLayout();
    auto* label = new QLabel(tr("Latest Uploads Max Size"), this);
    row->addWidget(label, 1);
    m_uploadHistoryMax = new QSpinBox(this);
    m_uploadHistoryMax->setMaximum(50);
    QString foreground = this->palette().windowText().color().name();
    m_uploadHistoryMax->setStyleSheet(
      QStringLiteral("color: %1").arg(foreground));

    connect(m_uploadHistoryMax,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this,
            &GeneralConf::uploadHistoryMaxChanged);
    label->setBuddy(m_uploadHistoryMax);
    row->addWidget(m_uploadHistoryMax);
    m_optionsLayout->addLayout(row, m_optionCount++, 0);
}

void GeneralConf::initUploadClientSecret()
{
    auto* row = new QHBoxLayout();
    auto* label = new QLabel(tr("Imgur Application Client ID"), this);
    row->addWidget(label, 1);
    m_uploadClientKey = new QLineEdit(this);
    QString foreground = this->palette().windowText().color().name();
    m_uploadClientKey->setStyleSheet(
      QStringLiteral("color: %1").arg(foreground));
    m_uploadClientKey->setText(ConfigHandler().uploadClientSecret());
    connect(m_uploadClientKey,
            &QLineEdit::editingFinished,
            this,
            &GeneralConf::uploadClientKeyEdited);
    label->setBuddy(m_uploadClientKey);
    row->addWidget(m_uploadClientKey);
    m_optionsLayout->addLayout(row, m_optionCount++, 0);
}

void GeneralConf::uploadClientKeyEdited()
{
    ConfigHandler().setUploadClientSecret(m_uploadClientKey->text());
}

void GeneralConf::uploadHistoryMaxChanged(int max)
{
    ConfigHandler().setUploadHistoryMax(max);
}

void GeneralConf::initUndoLimit(QVBoxLayout* layout)
{
    auto* row = new QHBoxLayout();
    auto* label = new QLabel(tr("Undo limit"), this);
    row->addWidget(label, 1);
    m_undoLimit = new QSpinBox(this);
    m_undoLimit->setMinimum(1);
    m_undoLimit->setMaximum(999);
    QString foreground = this->palette().windowText().color().name();
    m_undoLimit->setStyleSheet(QStringLiteral("color: %1").arg(foreground));

    connect(m_undoLimit,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this,
            &GeneralConf::undoLimit);

    label->setBuddy(m_undoLimit);
    row->addWidget(m_undoLimit);
    layout->addLayout(row);
}

void GeneralConf::initJpegQuality(QVBoxLayout* layout)
{
    auto* row = new QHBoxLayout();

    m_jpegQuality = new QSpinBox(this);
    m_jpegQuality->setRange(0, 100);
    m_jpegQuality->setToolTip(tr("Quality range of 0-100; Higher number is "
                                 "better quality and larger file size"));
    m_jpegQuality->setValue(ConfigHandler().value("jpegQuality").toInt());

    auto* label = new QLabel(tr("JPEG Quality"), this);
    label->setWordWrap(true);
    label->setBuddy(m_jpegQuality);
    row->addWidget(label, 1);
    row->addWidget(m_jpegQuality);
    layout->addLayout(row);
    connect(m_jpegQuality,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this,
            &GeneralConf::setJpegQuality);
}

void GeneralConf::undoLimit(int limit)
{
    ConfigHandler().setUndoLimit(limit);
}

void GeneralConf::initUseJpgForClipboard()
{
    m_useJpgForClipboard = new SettingsCheckBox(
      tr("Use JPG format for clipboard (PNG default)"), this);

#ifdef Q_OS_WIN
    ConfigHandler().setUseJpgForClipboard(false);
    m_useJpgForClipboard->setVisible(false);
#else
    m_useJpgForClipboard->setToolTip(
      tr("Use lossy JPG format for clipboard (lossless PNG default)"));
    connect(m_useJpgForClipboard,
            &QCheckBox::clicked,
            this,
            &GeneralConf::useJpgForClipboardChanged);
    addOption(m_useJpgForClipboard);
#endif
}

void GeneralConf::saveAfterCopyChanged(bool checked)
{
    ConfigHandler().setSaveAfterCopy(checked);
}

void GeneralConf::changeSavePath()
{
    QString path = ConfigHandler().savePath();
    path = chooseFolder(path);
    if (!path.isEmpty()) {
        m_savePath->setText(path);
        ConfigHandler().setSavePath(path);
    }
}

void GeneralConf::initCopyPathAfterSave()
{
    m_copyPathAfterSave =
      new SettingsCheckBox(tr("Copy file path after save"), this);
    m_copyPathAfterSave->setToolTip(tr("Copy the file path to clipboard after "
                                       "the file is saved"));
    addOption(m_copyPathAfterSave);
    connect(m_copyPathAfterSave, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setCopyPathAfterSave(checked);
    });
}

void GeneralConf::initAntialiasingPinZoom()
{
    m_antialiasingPinZoom = new SettingsCheckBox(
      tr("Anti-aliasing image when zoom the pinned image"), this);
    m_antialiasingPinZoom->setToolTip(
      tr("After zooming the pinned image, should the image get smoothened or "
         "stay pixelated"));
    addOption(m_antialiasingPinZoom);
    connect(m_antialiasingPinZoom, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setAntialiasingPinZoom(checked);
    });
}

void GeneralConf::initUploadWithoutConfirmation()
{
    m_uploadWithoutConfirmation =
      new SettingsCheckBox(tr("Upload image without confirmation"), this);
    m_uploadWithoutConfirmation->setToolTip(
      tr("Upload image without confirmation"));
    addOption(m_uploadWithoutConfirmation);
    connect(m_uploadWithoutConfirmation, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setUploadWithoutConfirmation(checked);
    });
}

const QString GeneralConf::chooseFolder(const QString& pathDefault)
{
    QString path;
    if (pathDefault.isEmpty()) {
        path =
          QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    path = QFileDialog::getExistingDirectory(
      this,
      tr("Choose a Folder"),
      path,
      QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (path.isEmpty()) {
        return path;
    }

    if (!QFileInfo(path).isWritable()) {
        QMessageBox::about(
          this, tr("Error"), tr("Unable to write to directory."));
        return QString();
    }

    return path;
}

void GeneralConf::initShowMagnifier()
{
    m_showMagnifier = new SettingsCheckBox(tr("Show magnifier"), this);
    m_showMagnifier->setToolTip(tr("Enable a magnifier while selecting the "
                                   "screenshot area"));

    addOption(m_showMagnifier);
    connect(m_showMagnifier, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setShowMagnifier(checked);
    });
}

void GeneralConf::initSquareMagnifier()
{
    m_squareMagnifier =
      new SettingsCheckBox(tr("Square shaped magnifier"), this);
    m_squareMagnifier->setToolTip(tr("Make the magnifier to be square-shaped"));
    addOption(m_squareMagnifier);
    connect(m_squareMagnifier, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setSquareMagnifier(checked);
    });
}

void GeneralConf::initShowSelectionGeometry()
{
    auto* tobox = new QHBoxLayout();

    int timeout =
      ConfigHandler().value("showSelectionGeometryHideTime").toInt();
    m_xywhTimeout = new QSpinBox();
    m_xywhTimeout->setRange(0, INT_MAX);
    m_xywhTimeout->setToolTip(
      tr("Milliseconds before geometry display hides; 0 means do not hide"));
    m_xywhTimeout->setValue(timeout);
    auto* timeoutLabel = new QLabel(tr("Set geometry display timeout (ms)"));
    timeoutLabel->setBuddy(m_xywhTimeout);
    tobox->addWidget(timeoutLabel, 1);
    tobox->addWidget(m_xywhTimeout);

    connect(m_xywhTimeout,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this,
            &GeneralConf::setSelGeoHideTime);

    auto* boxLayout = addSection(tr("Selection Geometry Display"));
    auto* selGeoLayout = new QHBoxLayout();
    auto* locLabel = new QLabel(tr("Display Location"));
    selGeoLayout->addWidget(locLabel, 1);
    m_selectGeometryLocation = new QComboBox(this);

    m_selectGeometryLocation->addItem(tr("None"), GeneralConf::xywh_none);
    m_selectGeometryLocation->addItem(tr("Top Left"),
                                      GeneralConf::xywh_top_left);
    m_selectGeometryLocation->addItem(tr("Top Right"),
                                      GeneralConf::xywh_top_right);
    m_selectGeometryLocation->addItem(tr("Bottom Left"),
                                      GeneralConf::xywh_bottom_left);
    m_selectGeometryLocation->addItem(tr("Bottom Right"),
                                      GeneralConf::xywh_bottom_right);
    m_selectGeometryLocation->addItem(tr("Center"), GeneralConf::xywh_center);

    // pick up int from config and use findData
    int pos = ConfigHandler().value("showSelectionGeometry").toInt();
    m_selectGeometryLocation->setCurrentIndex(
      m_selectGeometryLocation->findData(pos));

    connect(
      m_selectGeometryLocation,
      static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
      this,
      &GeneralConf::setGeometryLocation);

    locLabel->setBuddy(m_selectGeometryLocation);
    selGeoLayout->addWidget(m_selectGeometryLocation);
    boxLayout->addLayout(selGeoLayout);
    boxLayout->addLayout(tobox);
}

void GeneralConf::initReverseArrow()
{
    m_reverseArrow = new SettingsCheckBox(tr("Reverse arrow"), this);
    m_reverseArrow->setToolTip(tr("Draw the arrow head first"));
    addOption(m_reverseArrow);

    connect(
      m_reverseArrow, &QCheckBox::clicked, this, &GeneralConf::setReverseArrow);
}

void GeneralConf::initDrawCircleCounterOutline()
{
    m_drawCircleCounterOutline =
      new SettingsCheckBox(tr("Draw outline around circle counter"), this);
    m_drawCircleCounterOutline->setToolTip(
      tr("Draw a contrasting ring around the counter bubble so it stays "
         "visible on any background"));
    addOption(m_drawCircleCounterOutline);

    connect(m_drawCircleCounterOutline, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setDrawCircleCounterOutline(checked);
    });
}

void GeneralConf::initInsecurePixelate()
{
    m_insecurePixelate = new SettingsCheckBox(tr("Insecure Pixelate"), this);
    m_insecurePixelate->setToolTip(
      tr("Draw the pixelation effect in an insecure but more asethetic way."));
    m_insecurePixelate->setChecked(ConfigHandler().insecurePixelate());
    addOption(m_insecurePixelate);

    connect(m_insecurePixelate,
            &QCheckBox::clicked,
            this,
            &GeneralConf::setInsecurePixelate);
}

void GeneralConf::setSelGeoHideTime(int v)
{
    ConfigHandler().setValue("showSelectionGeometryHideTime", v);
}

void GeneralConf::setJpegQuality(int v)
{
    ConfigHandler().setJpegQuality(v);
}

void GeneralConf::setGeometryLocation(int index)
{
    ConfigHandler().setValue("showSelectionGeometry",
                             m_selectGeometryLocation->itemData(index));
}

void GeneralConf::togglePathFixed()
{
    ConfigHandler().setSavePathFixed(m_screenshotPathFixedCheck->isChecked());
}

void GeneralConf::setSaveAsFileExtension(const QString& extension)
{
    ConfigHandler().setSaveAsFileExtension(extension);
}

void GeneralConf::useJpgForClipboardChanged(bool checked)
{
    ConfigHandler().setUseJpgForClipboard(checked);
}

void GeneralConf::setReverseArrow(bool checked)
{
    ConfigHandler().setReverseArrow(checked);
}

void GeneralConf::setInsecurePixelate(bool checked)
{
    ConfigHandler().setInsecurePixelate(checked);
}

#if !defined(Q_OS_MACOS)
void GeneralConf::initCaptureActiveMonitor()
{
    m_captureActiveMonitor = new SettingsCheckBox(
      tr("Capture active monitor in X11 and Windows (skip monitor selection)"),
      this);
    m_captureActiveMonitor->setToolTip(
      tr("Automatically capture the monitor where the cursor is located "
         "instead of showing the monitor selection dialog. "
         "This feature is not supported on macOS and Wayland."));
    addOption(m_captureActiveMonitor);

    connect(m_captureActiveMonitor,
            &QCheckBox::clicked,
            this,
            &GeneralConf::captureActiveMonitorChanged);
}

void GeneralConf::captureActiveMonitorChanged(bool checked)
{
    ConfigHandler().setCaptureActiveMonitor(checked);
}
#endif

#if defined(Q_OS_MACOS)
void GeneralConf::initUseNativeFullscreen()
{
    m_useNativeFullscreen = new SettingsCheckBox(
      tr("Use native fullscreen for capture overlay"), this);
    m_useNativeFullscreen->setToolTip(
      tr("Use macOS native fullscreen mode for the capture overlay. "
         "When disabled (default), the overlay avoids the fullscreen "
         "desktop animation."));
    addOption(m_useNativeFullscreen);

    connect(m_useNativeFullscreen,
            &QCheckBox::clicked,
            this,
            &GeneralConf::useNativeFullscreenChanged);
}

void GeneralConf::useNativeFullscreenChanged(bool checked)
{
    ConfigHandler().setUseNativeFullscreen(checked);
}
#endif

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
void GeneralConf::initUseX11LegacyScreenshot()
{
    m_useX11LegacyScreenshot =
      new SettingsCheckBox(tr("Use legacy X11 screenshot method"), this);
    m_useX11LegacyScreenshot->setToolTip(
      tr("Bypass the freedesktop portal and use Qt's native X11 screen "
         "capture. Enable this if your window manager lacks "
         "xdg-desktop-portal (e.g. xmonad, i3). "
         "Only effective on X11; ignored on Wayland."));
    addOption(m_useX11LegacyScreenshot);

    connect(m_useX11LegacyScreenshot,
            &QCheckBox::clicked,
            this,
            &GeneralConf::useX11LegacyScreenshotChanged);
}

void GeneralConf::useX11LegacyScreenshotChanged(bool checked)
{
    ConfigHandler().setUseX11LegacyScreenshot(checked);
}
#endif
