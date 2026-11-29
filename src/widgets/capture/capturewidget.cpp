// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

// Based on Lightscreen areadialog.cpp, Copyright 2017  Christian Kaiser
// <info@ckaiser.com.ar> released under the GNU GPL2
// <https://www.gnu.org/licenses/gpl-2.0.txt>

// Based on KDE's KSnapshot regiongrabber.cpp, revision 796531, Copyright 2007
// Luca Gugelmann <lucag@student.ethz.ch> released under the GNU LGPL
// <http://www.gnu.org/licenses/old-licenses/library.txt>

#include "capturewidget.h"
#include "config/cacheutils.h"
#include "config/generalconf.h"
#include "core/flameshot.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/abstracttwopointtool.h"
#include "tools/circlecount/circlecounttool.h"
#include "tools/copy/copytool.h"
#include "tools/shapetools.h"
#include "tools/toolfactory.h"
#include "utils/abstractlogger.h"
#include "utils/screengrabber.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/colorpicker.h"
#include "widgets/capture/hovereventfilter.h"
#include "widgets/capture/modificationcommand.h"
#include "widgets/capture/notifierbox.h"
#include "widgets/capture/overlaymessage.h"
#include "widgets/colorpickerwidget.h"
#include "widgets/panel/colorgrabwidget.h"
#include "widgets/panel/sidepanelwidget.h"
#include "widgets/panel/utilitypanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QFile>
#include <QFontMetrics>
#include <QMessageBox>
#include <QPaintEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QWindow>

#include <algorithm>
#include <memory>

#if !defined(DISABLE_UPDATE_CHECKER)
#include "widgets/updatenotificationwidget.h"
#endif

#define MOUSE_DISTANCE_TO_START_MOVING 3

auto const MOUSE_WHEEL_TRESHOLD = 60;

class ShapeHandleOverlay : public QWidget
{
public:
    ShapeHandleOverlay(const QColor& color, QWidget* parent)
      : QWidget(parent)
      , m_color(color)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(parent->rect());
    }

    void setShape(const AbstractTwoPointTool* tool)
    {
        QList<QPoint> points;
        if (tool) {
            if (tool->type() == CaptureTool::TYPE_DRAWER ||
                tool->type() == CaptureTool::TYPE_ARROW) {
                const auto [start, end] = tool->points();
                points = { start, end };
            } else {
                const QRect bounds = tool->pointRect();
                points = { bounds.topLeft(), bounds.topRight(),
                           bounds.bottomRight(), bounds.bottomLeft() };
            }
        }
        if (points != m_points) {
            const QRect oldBounds = updateBounds();
            m_points = points;
            update(oldBounds.united(updateBounds()));
        }
    }

    int handleAt(const QPoint& pos) const
    {
        if (!rect().contains(pos)) {
            return -1;
        }
        int nearest = -1;
        qint64 nearestDistance = hitRadius * hitRadius + 1;
        for (int i = 0; i < m_points.size(); ++i) {
            const QPoint delta = m_points.at(i) - pos;
            const qint64 distance =
              qint64(delta.x()) * delta.x() + qint64(delta.y()) * delta.y();
            if (distance < nearestDistance) {
                nearest = i;
                nearestDistance = distance;
            }
        }
        return nearest;
    }

    bool hasEndpoints() const { return m_points.size() == 2; }

    QPoint point(int index) const { return m_points.at(index); }

    QPoint opposite(int index) const
    {
        return point((index + m_points.size() / 2) % m_points.size());
    }

    Qt::CursorShape cursorForHandle(int index) const
    {
        return hasEndpoints() ? Qt::CrossCursor
                              : resizeCursor(point(index) - opposite(index));
    }

    static Qt::CursorShape resizeCursor(const QPoint& offset)
    {
        return (offset.x() < 0) == (offset.y() < 0) ? Qt::SizeFDiagCursor
                                                   : Qt::SizeBDiagCursor;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (m_points.isEmpty()) {
            return;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (!hasEndpoints()) {
            const QRectF bounds{ QPointF(point(0)), QPointF(point(2)) };
            painter.setPen(QPen(QColor(32, 33, 37, 180), 2));
            painter.drawRect(bounds);
            painter.setPen(QPen(m_color.lighter(145), 1, Qt::DashLine));
            painter.drawRect(bounds);
        }

        painter.setPen(QPen(QColor(32, 33, 37), 1.5));
        painter.setBrush(Qt::white);
        for (const auto& point : m_points) {
            const QRectF handle(point.x() - handleRadius,
                                point.y() - handleRadius,
                                2 * handleRadius,
                                2 * handleRadius);
            if (hasEndpoints()) {
                painter.drawEllipse(handle);
            } else {
                painter.drawRect(handle);
            }
        }
    }

private:
    static constexpr int handleRadius = 4;
    static constexpr int hitRadius = 7;

    QRect updateBounds() const
    {
        if (m_points.isEmpty()) {
            return {};
        }
        const QRect bounds = hasEndpoints()
                               ? QRect(point(0), point(1)).normalized()
                               : QRect(point(0), point(2));
        constexpr int margin = handleRadius + 2;
        return bounds.adjusted(-margin, -margin, margin, margin);
    }

    QColor m_color;
    QList<QPoint> m_points;
};

// CaptureWidget is the main component used to capture the screen. It contains
// an area of selection with its respective buttons.

// enableSaveWindow

CaptureWidget::CaptureWidget(const CaptureRequest& req,
                             bool fullScreen,
                             QWidget* parent)
  : QWidget(parent)
  , m_toolSizeByKeyboard(0)
  , m_mouseIsClicked(false)
  , m_captureDone(false)
  , m_previewEnabled(true)
  , m_adjustmentButtonPressed(false)
  , m_configError(false)
  , m_configErrorResolved(false)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_updateNotificationWidget(nullptr)
#endif
  , m_lastMouseWheel(0)
  , m_activeButton(nullptr)
  , m_activeTool(nullptr)
  , m_activeToolIsMoved(false)
  , m_toolWidget(nullptr)
  , m_layersPanel(nullptr)
  , m_toolSettings(nullptr)
  , m_colorPicker(nullptr)
  , m_selection(nullptr)
  , m_magnifier(nullptr)
  , m_xywhDisplay(false)
  , m_existingObjectIsChanged(false)
  , m_clipboardWorkaroundDone(false)

{
    m_undoStack.setUndoLimit(ConfigHandler().undoLimit());
    m_context.circleCount = 1;
    m_context.counterStyle = counterStyleFromId(m_config.counterStyle());

    // Base config of the widget
    m_eventFilter = new HoverEventFilter(this);
    connect(m_eventFilter,
            &HoverEventFilter::hoverIn,
            this,
            &CaptureWidget::childEnter);
    connect(m_eventFilter,
            &HoverEventFilter::hoverOut,
            this,
            &CaptureWidget::childLeave);
    connect(&m_xywhTimer, &QTimer::timeout, this, &CaptureWidget::xywhTick);
    // else xywhTick keeps triggering when not needed
    m_xywhTimer.setSingleShot(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    m_opacity = m_config.contrastOpacity();
    m_uiColor = m_config.uiColor();
    setMouseTracking(true);
    initContext(fullScreen, req);

    ScreenGrabber grabber;
    QScreen* selectedScreen = nullptr;

#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
    // Top left of the whole set of screens
    QPoint topLeft(0, 0);
#endif
    if (fullScreen) {
        bool ok = true;
        int preSelectedMonitor;
        if (req.hasSelectedMonitor()) {
            preSelectedMonitor = req.selectedMonitor();
        } else {
            preSelectedMonitor = -1;
        }
        m_context.screenshot =
          grabber.grabEntireDesktop(ok, preSelectedMonitor);
        if (!ok) {
            // Error already logged in ScreenGrabber
            this->close();
        }
        m_context.origScreenshot = m_context.screenshot;

        selectedScreen = grabber.getSelectedScreen();

#if defined(Q_OS_WIN)
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::SubWindow // Hides the taskbar icon
        );
#endif
        // Position the window at the selected screen's position
        // (or the topLeft of all screens if no specific screen was selected)
        if (selectedScreen) {
            move(selectedScreen->geometry().topLeft());
        } else {
            for (QScreen* const screen : QGuiApplication::screens()) {
                QPoint topLeftScreen = screen->geometry().topLeft();

                if (topLeftScreen.x() < topLeft.x()) {
                    topLeft.setX(topLeftScreen.x());
                }
                if (topLeftScreen.y() < topLeft.y()) {
                    topLeft.setY(topLeftScreen.y());
                }
            }
            move(topLeft);
        }
        // On Windows, account for DPR when sizing the window
        QSize windowSize = pixmap().size();
        if (pixmap().devicePixelRatio() > 1.0) {
            windowSize = QSize(pixmap().width() / pixmap().devicePixelRatio(),
                               pixmap().height() / pixmap().devicePixelRatio());
        }
        resize(windowSize);

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
#elif defined(Q_OS_MACOS)
        if (!ConfigHandler().useNativeFullscreen()) {
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
        QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
        move(currentScreen->geometry().x(), currentScreen->geometry().y());
        resize(currentScreen->size());
// LINUX
#else
// Call cmake with -DFLAMESHOT_DEBUG_CAPTURE=ON to enable easier debugging
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        if (DesktopInfo().waylandDetected()) {
            setWindowFlags(Qt::BypassWindowManagerHint |
                           Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        } else {
            // Note: Qt::BypassWindowManagerHint is removed to fix x11 gnome
            // crash. It's needed on Cosmic
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
#endif

        // Always display on the selected screen (not spanning entire desktop)
        if (selectedScreen == nullptr) {
            selectedScreen = QGuiApplication::primaryScreen();
        }
        QRect screenGeom = selectedScreen->geometry();
        move(screenGeom.topLeft());
        resize(screenGeom.size());

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
        m_selectedScreen = selectedScreen;
#endif
    }

    QVector<QRect> areas;
    if (m_context.fullscreen) {
        // Always display on a single screen, normalized to (0, 0)
        QScreen* screenForAreas = selectedScreen;
        if (!screenForAreas) {
            screenForAreas = QGuiAppCurrentScreen().currentScreen();
        }
        if (!screenForAreas) {
            screenForAreas = QGuiApplication::primaryScreen();
        }
        QRect r = screenForAreas ? screenForAreas->geometry() : QRect();
        r.moveTo(0, 0);
        areas.append(r);
    } else {
        areas.append(rect());
    }

    m_buttonHandler = new ButtonHandler(this);
    m_buttonHandler->updateScreenRegions(areas);
    m_buttonHandler->hide();

    // Keep annotation handles above the crop border and below the toolbar.
    m_shapeHandles = new ShapeHandleOverlay(m_uiColor, this);
    initButtons();
    initSelection(); // button handler must be initialized before
    m_selection->stackUnder(m_shapeHandles);
    initShortcuts(); // must be called after initSelection
    // init magnify
    if (m_config.showMagnifier()) {
        m_magnifier = new MagnifierWidget(
          m_context.screenshot, m_uiColor, m_config.squareMagnifier(), this);
    }

    // Init color picker
    m_colorPicker = new ColorPicker(this);
    makeChild(m_colorPicker);
    // Init notification widget
    m_notifierBox = new NotifierBox(this);
    initPanels();

    // TODO: Make it more clear why this has moved. In Qt6 some timing related
    // to constructors / connect signals has changed so if initPanels is called
    // after the connect a SEGFAULT occurs
    connect(m_colorPicker->picker(),
            &ColorPickerWidget::colorSelected,
            this,
            &CaptureWidget::applyPickerColor);
    connect(m_colorPicker->picker(),
            &ColorPickerWidget::grabRequested,
            this,
            &CaptureWidget::startColorGrab);
    connect(this,
            &CaptureWidget::colorChanged,
            m_colorPicker->picker(),
            &ColorPickerWidget::setColor);
    m_colorPicker->hide();

    auto* config = ConfigHandler::getInstance();
    connect(config,
            &ConfigHandler::cyclePresetColorsChanged,
            this,
            &CaptureWidget::refreshPresetCycle);
    connect(config,
            &ConfigHandler::fileChanged,
            this,
            &CaptureWidget::refreshPresetCycle);

    m_notifierBox->hide();
    connect(m_notifierBox, &NotifierBox::hidden, this, [this]() {
        // Show cursor if it was hidden while adjusting tool size
        updateCursor();
        m_toolSizeByKeyboard = 0;
    });

    m_config.checkAndHandleError();
    if (m_config.hasError()) {
        m_configError = true;
    }
    connect(
      ConfigHandler::getInstance(), &ConfigHandler::error, this, [=, this]() {
          m_configError = true;
          m_configErrorResolved = false;
          OverlayMessage::instance()->update();
      });
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::errorResolved,
            this,
            [=, this]() {
                m_configError = false;
                m_configErrorResolved = true;
                OverlayMessage::instance()->update();
            });

    // OverlayMessage is a child widget, so use widget-local coordinates
    // In fullscreen mode, use the normalized area; otherwise use widget rect
    QRect overlayArea =
      m_context.fullscreen && !areas.isEmpty() ? areas.first() : rect();
    OverlayMessage::init(this, overlayArea);

    if (m_config.showHelp()) {
        initHelpMessage();
        OverlayMessage::push(m_helpMessage);
    }

    initQuitPrompt();

    updateCursor();
}

CaptureWidget::~CaptureWidget()
{
#if defined(Q_OS_MACOS)
    for (QWidget* widget : qApp->topLevelWidgets()) {
        QString className(widget->metaObject()->className());
        if (0 ==
            className.compare(CaptureWidget::staticMetaObject.className())) {
            widget->showNormal();
            widget->hide();
            break;
        }
    }
#endif
    if (m_captureDone) {
        auto lastRegion = m_selection->geometry();
        const qreal scale = m_context.screenshot.devicePixelRatio();
        lastRegion.setTop(lastRegion.top() * scale);
        lastRegion.setBottom(lastRegion.bottom() * scale);
        lastRegion.setLeft(lastRegion.left() * scale);
        lastRegion.setRight(lastRegion.right() * scale);
        setLastRegion(lastRegion);
        QRect geometry(m_context.selection);
        geometry.setTopLeft(geometry.topLeft() + m_context.widgetOffset);
        Flameshot::instance()->exportCapture(
          pixmap(), geometry, m_context.request);
    } else {
        emit Flameshot::instance()->captureFailed();
    }
}

void CaptureWidget::initButtons()
{
    auto allButtonTypes = CaptureToolButton::getIterableButtonTypes();
    auto visibleButtonTypes = m_config.buttons();
    if ((m_context.request.tasks() == CaptureRequest::NO_TASK) ||
        (m_context.request.tasks() == CaptureRequest::PRINT_GEOMETRY)) {
        allButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
        visibleButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
    } else {
        // Remove irrelevant buttons from both lists
        for (auto* buttonList : { &allButtonTypes, &visibleButtonTypes }) {
            buttonList->removeOne(CaptureTool::TYPE_SAVE);
            buttonList->removeOne(CaptureTool::TYPE_COPY);
#ifdef ENABLE_IMGUR
            buttonList->removeOne(CaptureTool::TYPE_IMAGEUPLOADER);
#endif
            buttonList->removeOne(CaptureTool::TYPE_OPEN_APP);
            buttonList->removeOne(CaptureTool::TYPE_PIN);
        }
    }
    QVector<CaptureToolButton*> vectorButtons;

    // Add all buttons but hide those that were disabled in the Interface config
    // This will allow keyboard shortcuts for those buttons to work
    for (CaptureTool::Type t : allButtonTypes) {
        auto* b = new CaptureToolButton(t, this);
        if (t == CaptureTool::TYPE_SELECTION) {
            m_shapeButton = b;
            b->setObjectName(QStringLiteral("captureShapeButton"));
            b->setToolTip(shapeGroupName());
            b->setAccessibleName(b->toolTip());
        }
        b->hide();
        // must be enabled for SelectionWidget's eventFilter to work correctly
        b->setAttribute(Qt::WA_NoMousePropagation);
        makeChild(b);

        switch (t) {
            case CaptureTool::TYPE_UNDO:
            case CaptureTool::TYPE_REDO:
                // nothing to do, just skip non-dynamic buttons with existing
                // hard coded slots
                break;
            default:
                // Set shortcuts for a tool
                QString shortcut =
                  ConfigHandler().shortcut(QVariant::fromValue(t).toString());
                if (!shortcut.isNull()) {
                    auto shortcuts = newShortcut(shortcut, this, nullptr);
                    for (auto* sc : shortcuts) {
                        connect(sc, &QShortcut::activated, this, [this, b, t]() {
                            if (shapeToolIndex(t) >= 0) {
                                activateShapeShortcut(t);
                            } else {
                                setState(b);
                            }
                        });
                    }
                }
                break;
        }

        m_tools[t] = b->tool();

        connect(b->tool(),
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        if (visibleButtonTypes.contains(t)) {
            connect(b,
                    &CaptureToolButton::pressedButtonLeftClick,
                    this,
                    &CaptureWidget::handleButtonLeftClick);

            if (b->tool()->isSelectable()) {
                connect(b,
                        &CaptureToolButton::pressedButtonRightClick,
                        this,
                        &CaptureWidget::handleButtonRightClick);
            }

            vectorButtons << b;
        }
    }
    m_tools[CaptureTool::TYPE_FILLED_CIRCLE] =
      ToolFactory().CreateTool(CaptureTool::TYPE_FILLED_CIRCLE, this);
    auto* gridButton = new CaptureToolButton(CaptureTool::TYPE_GRID, this);
    gridButton->setObjectName(QStringLiteral("captureGridButton"));
    gridButton->hide();
    gridButton->setAttribute(Qt::WA_NoMousePropagation);
    makeChild(gridButton);
    connect(gridButton, &QPushButton::toggled, this, [this](bool checked) {
        m_displayGrid = checked;
        update(visibleSelection());
    });
    vectorButtons.append(gridButton);
    m_buttonHandler->setButtons(vectorButtons);
}

void CaptureWidget::handleButtonRightClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }

    // if button already selected, do not deselect it on right click
    if (!m_activeButton || m_activeButton != b) {
        setState(b);
    }
    setPanelsVisible(true);
}

void CaptureWidget::handleButtonLeftClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }
    setState(b);
}

void CaptureWidget::xywhTick()
{
    m_xywhDisplay = false;
    update();
}

void CaptureWidget::startColorGrab()
{
    finishShapeDrag(true);
    if (m_colorGrabber || m_context.screenshot.isNull()) {
        return;
    }
    const bool restorePopup = m_colorPicker->isVisible();
    m_colorPicker->hide();
    m_colorGrabActive = true;
    updatePanelLayout();
    updateToolButtonPositions();
    m_colorGrabber = new ColorGrabWidget(m_context.screenshot, this, OverlayMessage::instance());
    const auto finish = [this, restorePopup] {
        m_colorGrabber = nullptr;
        m_colorGrabActive = false;
        updatePanelLayout();
        updateToolButtonPositions();
        if (restorePopup) {
            m_colorPicker->raise();
            m_colorPicker->show();
        }
        updateSelectionState();
        updateCursor();
    };
    connect(m_colorGrabber, &ColorGrabWidget::grabAborted, this, finish);
    connect(m_colorGrabber, &ColorGrabWidget::colorGrabbed, this,
            [this, finish](const QColor& color) {
                applyPickerColor(color);
                finish();
            });
    m_colorGrabber->startGrabbing();
}

void CaptureWidget::showxywh()
{
    m_xywhDisplay = true;
    update();
    int timeout = m_config.showSelectionGeometryHideTime();
    if (timeout != 0) {
        m_xywhTimer.start(timeout);
    }
}

void CaptureWidget::initHelpMessage()
{
    QList<QPair<QString, QString>> keyMap;
    keyMap << std::pair(tr("Mouse"), tr("Select screenshot area"));
    using CT = CaptureTool;
    for (auto toolType : { CT::TYPE_ACCEPT, CT::TYPE_SAVE, CT::TYPE_COPY }) {
        if (!m_tools.contains(toolType)) {
            continue;
        }
        auto* tool = m_tools[toolType];
        QString shortcut =
          ConfigHandler().shortcut(QVariant::fromValue(toolType).toString());
        shortcut.replace("Return", "Enter");
        if (!shortcut.isEmpty()) {
            keyMap << std::pair(shortcut, tool->description());
        }
    }
    keyMap << std::pair(tr("Mouse Wheel"), tr("Change tool size"));
    keyMap << std::pair(tr("Right Click"), tr("Show color picker"));
    keyMap << std::pair(ConfigHandler().shortcut("TYPE_TOGGLE_PANEL"),
                        tr("Open side panel"));
    keyMap << std::pair(tr("Esc"), tr("Exit"));

    m_helpMessage = OverlayMessage::compileFromKeyMap(keyMap);
}

QPixmap CaptureWidget::pixmap()
{
    return m_context.selectedScreenshotArea();
}

// Finish whatever the current tool is doing, if there is a current active
// tool.
bool CaptureWidget::commitCurrentTool()
{
    finishShapeDrag(true);
    if (m_activeTool) {
        processPixmapWithTool(&m_context.screenshot, m_activeTool);
        if (m_activeTool->isValid() && !m_activeTool->editMode() &&
            m_toolWidget) {
            pushToolToStack();
        }
        if (m_toolWidget) {
            m_toolWidget->update();
        }
        releaseActiveTool();
        return true;
    }
    return false;
}

void CaptureWidget::initQuitPrompt()
{
    m_quitPrompt = new QMessageBox;
    makeChild(m_quitPrompt);

    QString baseSheet = "QDialog { background-color: %1; }"
                        "QLabel, QCheckBox { color: %2 }"
                        "QPushButton { background-color: %1; color: %2 }";
    QColor text = ColorUtils::colorIsDark(m_uiColor) ? Qt::white : Qt::black;
    QString styleSheet = baseSheet.arg(m_uiColor.name(), text.name());

    m_quitPrompt->setStyleSheet(styleSheet);
    m_quitPrompt->setWindowTitle(tr("Quit Capture"));
    m_quitPrompt->setText(tr("Are you sure you want to quit capture?"));
    m_quitPrompt->setIcon(QMessageBox::Icon::Question);
    m_quitPrompt->setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    m_quitPrompt->setDefaultButton(QMessageBox::No);

    auto* check = new QCheckBox(tr("Do not show this again"));
    m_quitPrompt->setCheckBox(check);

    // Call show() first, otherwise the correct geometry cannot be fetched
    // for centering the window on the screen
    m_quitPrompt->show();
    QRect position = m_quitPrompt->frameGeometry();
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    position.moveCenter(currentScreen->availableGeometry().center());
    m_quitPrompt->move(position.topLeft());
    m_quitPrompt->hide();

    QObject::connect(check, &QCheckBox::clicked, [](bool checked) {
        ConfigHandler().setShowQuitPrompt(!checked);
    });
}

bool CaptureWidget::promptQuit()
{
    return m_quitPrompt->exec() == QMessageBox::Yes;
}

void CaptureWidget::deleteToolWidgetOrClose()
{
    if (finishShapeDrag(true)) {
        return;
    }
    if (m_colorPicker && m_colorPicker->isVisible()) {
        m_colorPicker->hide();
        updateSelectionState();
        updateCursor();
    } else if (m_activeButton != nullptr) {
        uncheckActiveTool();
    } else if (m_layersPanel->activeLayerIndex() >= 0) {
        // remove active tool selection
        m_layersPanel->setActiveLayer(-1);
    } else if (m_toolSettingsScroll->isVisible()) {
        setPanelsVisible(false);
    } else if (m_toolWidget) {
        // delete toolWidget if exists
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    } else {
        // close CaptureWidget
        if (m_config.showQuitPrompt()) {
            // need to show prompt
            if (m_quitPrompt->isHidden() && promptQuit()) {
                close();
            }
        } else {
            close();
        }
    }
}

void CaptureWidget::releaseActiveTool()
{
    if (m_activeTool) {
        if (m_activeTool->editMode()) {
            // Object shouldn't be deleted here because it is in the undo/redo
            // stack, just set current pointer to null
            m_activeTool->setEditMode(false);
            if (m_activeTool->isChanged()) {
                pushObjectsStateToUndoStack();
            }
        } else {
            delete m_activeTool;
        }
        m_activeTool = nullptr;
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
}

void CaptureWidget::uncheckActiveTool()
{
    // uncheck active tool
    m_toolSettings->setToolWidget(nullptr);
    m_activeButton->setActive(false);
    updateTool(activeButtonTool());
    m_activeButton = nullptr;
    releaseActiveTool();
    updateToolOptions();
    refreshToolSize();
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::closeEvent(QCloseEvent* event)
{
    finishShapeDrag(true);
#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    /* GNOME copy problem workaround, copy
       operation seems to work only when there
       is a visible window to retrieve the
       data from. On GNOME, the GUI should
       handle the copy operation, not the
       daemon.
    */
    const bool copyRequested =
      (m_context.request.tasks() & CaptureRequest::COPY);

    if (m_captureDone && copyRequested) {
        DesktopInfo desktopInfo;
        const bool needGnomeWorkaround =
          desktopInfo.waylandDetected() &&
          desktopInfo.windowManager() == DesktopInfo::GNOME;

        if (needGnomeWorkaround && !m_clipboardWorkaroundDone) {
            event->ignore();
            m_clipboardWorkaroundDone = true;
            m_context.request.removeTask(CaptureRequest::COPY);
            AbstractLogger::info()
              << "GNOME Wayland detected; keeping capture window alive until "
                 "clipboard data is fetched.";
            saveToClipboardGnomeWorkaround(pixmap(), this);
            return;
        }
    }
#endif

    QWidget::closeEvent(event);
}

bool CaptureWidget::event(QEvent* event)
{
    if (event->type() == QEvent::UngrabMouse) {
        finishShapeDrag(true);
    }
    return QWidget::event(event);
}

void CaptureWidget::paintEvent(QPaintEvent* paintEvent)
{
    Q_UNUSED(paintEvent)
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }
    /* QPainter::save and restore is somewhat costly so we try to guess
       if we need to do it here. What that means is that if you add
       anything to the paintEvent and want to save/restore you should
       add a test to the below if statement -- also if you change
       any of the conditions that current trigger it you'll need to change here,
       too
    */
    auto* previewTool = m_previewEnabled && cursor().shape() != Qt::OpenHandCursor
                          ? activeButtonTool()
                          : nullptr;
    const bool paintPreview = previewTool && previewTool->showMousePreview();
    bool save = false;
    if (m_xywhDisplay ||                           // clause 1: xywh display
        (m_activeTool && m_mouseIsClicked) ||      // clause 2: tool/click
        paintPreview) {                           // clause 3: mouse preview
        painter.save();
        save = true;
    }
    painter.drawPixmap(0, 0, m_context.screenshot);
    if (m_selection && m_xywhDisplay) {
        const QRect selection = m_selection->geometry().normalized();
        const QString text = selectionGeometryText(selection);
        const QRect label = selectionGeometryLabelRect(
          selection, text, m_config.showSelectionGeometry());
        QColor uicolor = ConfigHandler().uiColor();
        uicolor.setAlpha(200);
        painter.fillRect(label, uicolor);
        painter.setPen(ColorUtils::colorIsDark(uicolor) ? Qt::white
                                                        : Qt::black);
        painter.drawText(label, Qt::AlignCenter, text);
    }

    if (m_displayGrid) {
        const QRect selection = visibleSelection();
        const QPoint origin = snapToGrid(selection.topLeft());
        const int firstX =
          origin.x() < selection.left() ? origin.x() + gridSpacing : origin.x();
        const int firstY =
          origin.y() < selection.top() ? origin.y() + gridSpacing : origin.y();
        QColor gridColor = m_uiColor;
        gridColor.setAlpha(100);

        painter.save();
        painter.setClipRect(selection, Qt::IntersectClip);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(gridColor, 2, Qt::SolidLine, Qt::RoundCap));
        for (int y = firstY; y <= selection.bottom(); y += gridSpacing) {
            for (int x = firstX; x <= selection.right(); x += gridSpacing) {
                painter.drawPoint(x, y);
            }
        }
        painter.restore();
    }

    if (m_activeTool && m_mouseIsClicked) {
        m_activeTool->process(painter, m_context.screenshot);
    } else if (paintPreview) {
        previewTool->paintMousePreview(painter, m_context);
    }
    if (save)
        painter.restore();
    // draw inactive region
    drawInactiveRegion(&painter);

    if (!isActiveWindow()) {
        drawErrorMessage(
          tr("Flameshot has lost focus. Keyboard shortcuts won't "
             "work until you click somewhere."),
          &painter);
    } else if (m_configError) {
        drawErrorMessage(ConfigHandler().errorMessage(), &painter);
    } else if (m_configErrorResolved) {
        drawErrorMessage(tr("Configuration error resolved. Launch `flameshot "
                            "gui` again to apply it."),
                         &painter);
    }
}

void CaptureWidget::showColorPicker(const QPoint& pos)
{
    // Try to select new object if current pos out of active object
    auto toolItem = activeToolObject();
    const auto side = m_selection->getMouseSide(pos);
    if (!m_activeButton &&
        (side == SelectionWidget::CENTER || side == SelectionWidget::NO_SIDE) &&
        (!toolItem || !toolItem->boundingRect().contains(pos))) {
        selectToolLayer(toolLayerAt(pos));
    }

    m_colorPicker->picker()->setColor(m_context.color);
    m_colorPicker->showAt(pos);
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::applyPickerColor(const QColor& color)
{
    const bool editingLayer = activeToolObject() != nullptr;
    if (editingLayer) {
        m_captureToolObjectsBackup = m_captureToolObjects;
    }
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    setDrawColor(color);
    if (editingLayer) {
        pushObjectsStateToUndoStack();
    }
}

bool CaptureWidget::startDrawObjectTool(const QPoint& pos)
{
    if (activeButtonToolType() != CaptureTool::NONE &&
        activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        if (commitCurrentTool()) {
            return false;
        }
        m_activeTool = activeButtonTool()->copy(this);

        connect(this,
                &CaptureWidget::colorChanged,
                m_activeTool,
                &CaptureTool::onColorChanged);
        connect(this,
                &CaptureWidget::toolSizeChanged,
                m_activeTool,
                &CaptureTool::onSizeChanged);
        connect(m_activeTool,
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        m_context.mousePos = m_displayGrid ? snapToGrid(pos) : pos;
        m_activeTool->drawStart(m_context);

        return true;
    }
    return false;
}

void CaptureWidget::pushObjectsStateToUndoStack()
{
    m_undoStack.push(new ModificationCommand(
      this, m_captureToolObjects, m_captureToolObjectsBackup));
    m_captureToolObjectsBackup.clear();
}

int CaptureWidget::toolLayerAt(const QPoint& pos)
{
    if (!rect().contains(pos)) {
        return -1;
    }
    const auto side = m_selection->getMouseSide(pos);
    if (side != SelectionWidget::NO_SIDE && side != SelectionWidget::CENTER) {
        return -1;
    }
    const int layer = m_captureToolObjects.find(pos, size());
    const auto tool = m_captureToolObjects.at(layer);
    return tool && !tool->editMode() && tool->pos() ? layer : -1;
}

void CaptureWidget::selectToolLayer(int layer)
{
    if (layer != m_layersPanel->activeLayerIndex()) {
        m_layersPanel->setActiveLayer(layer);
    }
}

void CaptureWidget::mousePressEvent(QMouseEvent* e)
{
    activateWindow();
    m_context.mousePos = e->pos();
    if (m_colorPicker->isVisible()) {
        updateCursor();
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (m_shapeDrag) {
            return;
        }
        if (m_selection->getMouseSide(e->pos()) != SelectionWidget::CENTER) {
            selectToolLayer(-1);
        }
        if (m_activeTool && m_activeTool->editMode()) {
            return;
        }
        showColorPicker(e->pos());
        return;
    }
    if (e->button() != Qt::LeftButton) {
        return;
    }
    m_mouseIsClicked = true;
    m_mousePressedPos = e->pos();
    m_draggedTool = nullptr;

    const bool closedEditor = m_toolWidget && !m_toolWidget->geometry().contains(e->pos());
    if (closedEditor) {
        commitCurrentTool();
        m_toolSettings->setToolWidget(nullptr);
        drawToolsData();
        updateLayersPanel();
    }

    if (startShapeDrag(e->pos())) {
        updateSelectionState();
        updateCursor();
        return;
    }

    const int layer = toolLayerAt(e->pos());
    if (layer >= 0) {
        selectToolLayer(layer);
        const auto tool = activeToolObject();
        if (const auto* start = tool ? tool->pos() : nullptr) {
            m_draggedTool = tool;
            m_draggedToolStartPos = *start;
        }
    } else {
        selectToolLayer(-1);
        if (!closedEditor && startDrawObjectTool(e->pos())) {
            updateCursor();
            return;
        }
    }
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    int activeLayerIndex = m_layersPanel->activeLayerIndex();
    if (activeLayerIndex != -1) {
        // Start object editing
        auto activeTool = m_captureToolObjects.at(activeLayerIndex);
        if (activeTool && activeTool->type() == CaptureTool::TYPE_TEXT) {
            m_activeTool = activeTool;
            m_mouseIsClicked = false;
            m_context.mousePos = *m_activeTool->pos();
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_activeTool->setEditMode(true);
            drawToolsData();
            updateLayersPanel();
            handleToolSignal(CaptureTool::REQ_ADD_CHILD_WIDGET);
            if (!m_activeTool.isNull()) {
                m_toolSettings->setToolWidget(m_activeTool->configurationWidget());
            }
        }
    } else if (m_selection->geometry().contains(event->pos())) {
        if ((event->button() == Qt::LeftButton) &&
            (m_config.copyOnDoubleClick())) {
            CopyTool copyTool;
            connect(&copyTool,
                    &CopyTool::requestAction,
                    this,
                    &CaptureWidget::handleToolSignal);
            copyTool.pressed(m_context);
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    }
}

void CaptureWidget::mouseMoveEvent(QMouseEvent* e)
{
    if (m_magnifier) {
        if (!m_activeButton) {
            m_magnifier->show();
            m_magnifier->update();
        } else {
            m_magnifier->hide();
        }
    }

    m_context.mousePos = e->pos();
    if (e->buttons() != Qt::LeftButton || !m_mouseIsClicked) {
        updateTool(activeButtonTool());
        updateCursor();
        return;
    }

    if (m_shapeDrag) {
        moveShapeHandle(e->pos(), e->modifiers());
    } else if (m_draggedTool) {
        moveDraggedTool(e->pos());
    } else if (m_activeTool) {
        // drawing with a tool
        if (m_adjustmentButtonPressed) {
            m_activeTool->drawMoveWithAdjustment(e->pos());
        } else {
            m_activeTool->drawMove(m_displayGrid ? snapToGrid(e->pos())
                                                 : e->pos());
        }
        // update drawing object
        updateTool(m_activeTool);
        // Hides the buttons under the mouse. If the mouse leaves, it shows
        // them.
        if (m_buttonHandler->buttonsAreInside()) {
            const bool containsMouse =
              m_buttonHandler->contains(m_context.mousePos);
            if (containsMouse) {
                m_buttonHandler->hide();
            } else if (m_selection->isVisible()) {
                m_buttonHandler->show();
            }
        }
    }
    updateCursor();
}

void CaptureWidget::moveDraggedTool(const QPoint& pos)
{
    if (m_draggedTool != activeToolObject()) {
        return;
    }
    const QPoint delta = pos - m_mousePressedPos;
    if (!m_activeToolIsMoved) {
        if (delta.manhattanLength() <= MOUSE_DISTANCE_TO_START_MOVING) {
            return;
        }
        m_captureToolObjectsBackup = m_captureToolObjects;
        m_activeToolIsMoved = true;
    }

    const QPoint target = m_draggedToolStartPos + delta;
    if (*m_draggedTool->pos() != target) {
        update(paddedUpdateRect(m_draggedTool->boundingRect()));
        m_draggedTool->move(target);
        drawToolsData();
    }
}

AbstractTwoPointTool* CaptureWidget::activeShape()
{
    const auto tool = activeToolObject();
    if (!tool || tool->editMode() || !tool->isValid()) {
        return nullptr;
    }
    switch (tool->type()) {
        case CaptureTool::TYPE_DRAWER:
        case CaptureTool::TYPE_ARROW:
        case CaptureTool::TYPE_SELECTION:
        case CaptureTool::TYPE_RECTANGLE:
        case CaptureTool::TYPE_CIRCLE:
        case CaptureTool::TYPE_FILLED_CIRCLE:
            return static_cast<AbstractTwoPointTool*>(tool.data());
        default:
            return nullptr;
    }
}

void CaptureWidget::updateToolOptions()
{
    if (!m_toolSettings) {
        return;
    }
    const auto layer = activeToolObject();
    const auto type = layer ? layer->type() : activeButtonToolType();
    m_toolSettings->setShapeType(type);
    if (type == CaptureTool::TYPE_CIRCLECOUNT) {
        if (layer) {
            const auto* counter = static_cast<const CircleCountTool*>(layer.data());
            m_toolSettings->setCounterStyle(counter->style(), counter->color());
        } else {
            m_toolSettings->setCounterStyle(m_context.counterStyle, m_context.color);
        }
    } else {
        m_toolSettings->setCounterStyle(std::nullopt, QColor());
    }
}

void CaptureWidget::activateShapeShortcut(CaptureTool::Type type)
{
    const bool toggleButton = m_activeButton != m_shapeButton ||
                              m_drawingShape == type;
    setDrawingShape(type);
    if (toggleButton) {
        setState(m_shapeButton);
    }
}

void CaptureWidget::setDrawingShape(CaptureTool::Type type)
{
    if (m_drawingShape == type) {
        return;
    }
    const bool shapeIsActive = m_activeButton && m_activeButton == m_shapeButton;
    if (shapeIsActive) {
        updateTool(activeButtonTool());
    }
    m_drawingShape = type;
    m_config.setShapeMode(shapeToolIndex(type));
    if (shapeIsActive) {
        refreshToolSize();
        m_config.setLastToolSize(m_context.toolSize);
        updateToolOptions();
        updateTool(activeButtonTool());
        updateCursor();
    }
}

void CaptureWidget::onShapeTypeSelected(CaptureTool::Type type)
{
    if (shapeToolIndex(type) < 0) {
        return;
    }
    finishShapeDrag(true);
    const auto selected = activeToolObject();
    if (!selected) {
        setDrawingShape(type);
        return;
    }
    if (shapeToolIndex(selected->type()) < 0 || selected->type() == type) {
        return;
    }

    // Commit any outstanding style edits before taking the conversion snapshot.
    finishLayerEdit();
    const auto* shape = activeShape();
    if (!shape) {
        return;
    }
    auto* prototype = m_tools.value(type);
    const std::unique_ptr<AbstractTwoPointTool> converted(
      static_cast<AbstractTwoPointTool*>(prototype->copy(this)));
    converted->setPoints(shape->points());
    converted->onColorChanged(shape->color());
    converted->onSizeChanged(shape->size());

    const int index = m_layersPanel->activeLayerIndex();
    m_captureToolObjectsBackup = m_captureToolObjects;
    update(paddedUpdateRect(shape->boundingRect()));
    m_captureToolObjects.removeAt(index);
    m_captureToolObjects.insert(index, converted.get());
    pushObjectsStateToUndoStack();
}

void CaptureWidget::onCounterStyleSelected(CounterStyle style)
{
    const auto layer = activeToolObject();
    if (!layer) {
        if (activeButtonToolType() == CaptureTool::TYPE_CIRCLECOUNT &&
            m_context.counterStyle != style) {
            m_context.counterStyle = style;
            m_config.setCounterStyle(static_cast<int>(style));
            updateTool(activeButtonTool());
        }
        return;
    }
    if (layer->type() != CaptureTool::TYPE_CIRCLECOUNT ||
        static_cast<const CircleCountTool*>(layer.data())->style() == style) {
        return;
    }

    finishLayerEdit();
    // Finishing a pending edit can replace the selected object with a copy.
    const auto selected = activeToolObject();
    if (!selected || selected->type() != CaptureTool::TYPE_CIRCLECOUNT) {
        return;
    }
    auto* counter = static_cast<CircleCountTool*>(selected.data());
    m_captureToolObjectsBackup = m_captureToolObjects;
    update(paddedUpdateRect(counter->boundingRect()));
    counter->setStyle(style);
    pushObjectsStateToUndoStack();
}

bool CaptureWidget::startShapeDrag(const QPoint& pos)
{
    const int handle = m_shapeHandles->handleAt(pos);
    if (handle < 0) {
        return false;
    }

    // A pending thickness edit needs its own entry before geometry changes.
    finishLayerEdit();
    auto* tool = activeShape();
    if (!tool) {
        return false;
    }

    const QPoint start = m_shapeHandles->point(handle);
    m_shapeDrag = ShapeDrag{ tool,
                            tool->points(),
                            start,
                            m_shapeHandles->opposite(handle),
                            start,
                            m_shapeHandles->hasEndpoints() ? handle : -1 };
    return true;
}

void CaptureWidget::moveShapeHandle(const QPoint& pos,
                                    Qt::KeyboardModifiers modifiers)
{
    auto& drag = *m_shapeDrag;
    const QPoint delta = pos - m_mousePressedPos;
    if (!drag.tool ||
        (!drag.started &&
         delta.manhattanLength() <= MOUSE_DISTANCE_TO_START_MOVING)) {
        return;
    }

    QPoint target = drag.startPosition + delta;
    if (target != drag.startPosition) {
        if (modifiers.testFlag(Qt::ControlModifier)) {
            target = drag.tool->adjustedPoint(drag.fixedPoint, target);
        } else if (m_displayGrid) {
            target = snapToGrid(target);
        }
    }

    auto points = drag.originalPoints;
    if (target == drag.fixedPoint) {
        return;
    }
    if (drag.endpointIndex == 0) {
        points.first = target;
    } else if (drag.endpointIndex == 1) {
        points.second = target;
    } else if (target != drag.startPosition) {
        if (target.x() == drag.fixedPoint.x() ||
            target.y() == drag.fixedPoint.y()) {
            return;
        }
        points = { drag.fixedPoint, target };
    }
    if (drag.tool->points() == points) {
        return;
    }

    if (!drag.started) {
        m_captureToolObjectsBackup = m_captureToolObjects;
        drag.started = true;
    }
    update(paddedUpdateRect(drag.tool->boundingRect()));
    drag.tool->setPoints(points);
    drag.position = target;
    drawToolsData();
}

bool CaptureWidget::finishShapeDrag(bool cancel)
{
    if (!m_shapeDrag) {
        return false;
    }
    const ShapeDrag drag = *m_shapeDrag;
    m_shapeDrag.reset();
    m_mouseIsClicked = false;

    if (drag.started) {
        if (drag.tool && drag.tool->points() != drag.originalPoints) {
            if (cancel) {
                update(paddedUpdateRect(drag.tool->boundingRect()));
                drag.tool->setPoints(drag.originalPoints);
                drawToolsData();
            } else {
                pushObjectsStateToUndoStack();
            }
        }
        m_captureToolObjectsBackup.clear();
    }
    updateSelectionState();
    updateCursor();
    return true;
}

void CaptureWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        return;
    }
    m_context.mousePos = e->pos();
    if (m_shapeDrag) {
        moveShapeHandle(e->pos(), e->modifiers());
        finishShapeDrag(false);
        return;
    }
    if (m_colorPicker->isVisible()) {
        m_colorPicker->hide();
    } else if (m_mouseIsClicked) {
        if (m_draggedTool) {
            moveDraggedTool(e->pos());
            if (m_activeToolIsMoved) {
                if (m_draggedTool == activeToolObject() &&
                    *m_draggedTool->pos() != m_draggedToolStartPos) {
                    pushObjectsStateToUndoStack();
                } else {
                    m_captureToolObjectsBackup.clear();
                }
            }
        } else if (m_activeTool) {
            // end draw/edit
            m_activeTool->drawEnd(m_context.mousePos);
            if (m_activeTool->isValid()) {
                pushToolToStack();
            } else if (!m_toolWidget) {
                releaseActiveTool();
            }
        }
    }
    m_mouseIsClicked = false;
    m_draggedTool = nullptr;
    m_activeToolIsMoved = false;

    updateSelectionState();
    updateCursor();
}

/**
 * Was updateThickness.
 * - Update tool mouse preview
 * - Show notifier box displaying the new thickness
 * - Update selected object thickness
 */
void CaptureWidget::setToolSize(int size)
{
    const int newSize = qBound(1, size, maxToolSize);
    if (newSize != m_context.toolSize) {
        onToolSizeChanged(newSize);
    }

    QScreen* topLeftScreen = QGuiAppCurrentScreen().currentScreen();
    QPoint topLeft(0, 0);
    if (topLeftScreen) {
        topLeft = topLeftScreen->geometry().topLeft();
    } else {
        QScreen* primary = QGuiApplication::primaryScreen();
        if (primary) {
            topLeft = primary->geometry().topLeft();
        }
    }
    int offset = m_notifierBox->width() / 4;
    m_notifierBox->move(mapFromGlobal(topLeft) + QPoint(offset, offset));
    m_notifierBox->showMessage(QString::number(m_context.toolSize));
}

void CaptureWidget::keyPressEvent(QKeyEvent* e)
{
    // If the key is a digit, change the tool size
    bool ok;
    int digit = e->text().toInt(&ok);
    if (ok && ((e->modifiers() == Qt::NoModifier) ||
               e->modifiers() == Qt::KeypadModifier)) { // digit received
        m_toolSizeByKeyboard = 10 * m_toolSizeByKeyboard + digit;
        setToolSize(m_toolSizeByKeyboard);
        if (m_context.toolSize != m_toolSizeByKeyboard) {
            // The tool size was out of range and was clipped by setToolSize
            m_toolSizeByKeyboard = 0;
        }
    } else {
        m_toolSizeByKeyboard = 0;
    }

    if (!m_selection->isVisible()) {
        return;
    } else if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = true;
        updateCursor();
    } else if (e->key() == Qt::Key_Enter) {
        // Make no difference for Return and Enter keys
        QCoreApplication::postEvent(
          this,
          new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier));
    }
}

void CaptureWidget::keyReleaseEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = false;
        updateCursor();
    }
}

void CaptureWidget::wheelEvent(QWheelEvent* e)
{
    /* Mouse scroll usually gives value 120, not more or less, just how many
     * times.
     * Touchpad gives the value 2 or more (usually 2-8), it doesn't give
     * too big values like mouse wheel on normal scrolling, so it is almost
     * impossible to scroll. It's easier to calculate number of requests and do
     * not accept events faster that one in 200ms.
     * */
    int toolSizeOffset = 0;
    if (qAbs(e->angleDelta().y()) >= MOUSE_WHEEL_TRESHOLD) {
        auto const delta =
          qMax(qMin(e->angleDelta().y() / MOUSE_WHEEL_TRESHOLD, 1), -1);
        if (activeButtonTool() &&
            activeButtonTool()->handleMouseWheelEvent(
              delta, m_adjustmentButtonPressed, m_context)) {
            this->repaint();
            return;
        }
        toolSizeOffset = delta;
    } else {
        // touchpad scroll
        qint64 current = QDateTime::currentMSecsSinceEpoch();
        if ((current - m_lastMouseWheel) > 200) {
            if (e->angleDelta().y() > 0) {
                toolSizeOffset = 1;
            } else if (e->angleDelta().y() < 0) {
                toolSizeOffset = -1;
            }
            m_lastMouseWheel = current;
        } else {
            return;
        }
    }

    setToolSize(m_context.toolSize + toolSizeOffset);
}

void CaptureWidget::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    if (m_shapeHandles) {
        m_shapeHandles->setGeometry(rect());
    }
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    if (m_buttonHandler && !m_context.fullscreen) {
        m_buttonHandler->updateScreenRegions(rect());
    }
    updatePanelLayout();
    updateToolButtonPositions();
}

void CaptureWidget::moveEvent(QMoveEvent* e)
{
    QWidget::moveEvent(e);
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // If a compositor moved the window to the wrong screen, move it back
    if (m_context.fullscreen && m_selectedScreen &&
        geometry().topLeft() != m_selectedScreen->geometry().topLeft()) {
        move(m_selectedScreen->geometry().topLeft());
    }
#endif
}

void CaptureWidget::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange) {
        if (!isActiveWindow()) {
            finishShapeDrag(true);
        }
        QPoint bottomRight = rect().bottomRight();
        // Update the message in the bottom right corner. A rough estimate is
        // used for the update rect
        update(QRect(bottomRight - QPoint(1000, 200), bottomRight));
    }
}

void CaptureWidget::initContext(bool fullscreen, const CaptureRequest& req)
{
    m_cyclePresetColors = m_config.cyclePresetColors();
    m_drawingShape = shapeToolTypes.at(m_config.shapeMode());
    m_context.color = initialDrawColor();
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    m_context.toolSize = qBound(1, m_config.lastToolSize(), maxToolSize);
    m_context.fullscreen = fullscreen;

    // initialize m_context.request
    m_context.request = req;
}

void CaptureWidget::initPanels()
{
    const QColor accent = m_uiColor.lighter(145);
    QPalette panelPalette = palette();
    panelPalette.setColor(QPalette::Window, QColor("#17191e"));
    panelPalette.setColor(QPalette::WindowText, QColor("#eef0f5"));
    panelPalette.setColor(QPalette::Base, QColor("#1b1e25"));
    panelPalette.setColor(QPalette::Text, QColor("#eef0f5"));
    panelPalette.setColor(QPalette::Highlight, accent);
    panelPalette.setColor(QPalette::HighlightedText, Qt::white);
    QFile stylesheet(QStringLiteral(":/capturepanels.qss"));
    QString panelStyle;
    if (stylesheet.open(QIODevice::ReadOnly)) {
        panelStyle = QString::fromUtf8(stylesheet.readAll());
        panelStyle.replace(QStringLiteral("@accent@"), accent.name());
    }

    const auto makePanel = [this, &panelPalette, &panelStyle](QWidget* content) {
        auto* scroll = new QScrollArea(this);
        makeChild(scroll);
        scroll->setObjectName(QStringLiteral("capturePanel"));
        scroll->setPalette(panelPalette);
        scroll->setAttribute(Qt::WA_NoMousePropagation);
        scroll->setCursor(Qt::ArrowCursor);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setWidget(content);
        content->setAutoFillBackground(false);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setStyleSheet(panelStyle);
        return scroll;
    };

    m_layersPanel = new UtilityPanel(this);
    m_layersScroll = makePanel(m_layersPanel);
    connect(m_layersPanel, &UtilityPanel::closeRequested, this, [this]() {
        setPanelsVisible(false);
    });
    connect(m_layersPanel,
            &UtilityPanel::layerChanged,
            this,
            &CaptureWidget::updateActiveLayer);
    connect(m_layersPanel,
            &UtilityPanel::layerDeletionRequested,
            this,
            &CaptureWidget::removeToolObject);
    connect(m_layersPanel,
            &UtilityPanel::layerOrderRequested,
            this,
            &CaptureWidget::reorderLayers);

    m_toolSettings = new SidePanelWidget(this);
    m_toolSettingsScroll = makePanel(m_toolSettings);
    connect(m_toolSettings,
            &SidePanelWidget::colorChanged,
            this,
            &CaptureWidget::applyPickerColor);
    connect(m_toolSettings,
            &SidePanelWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);
    connect(this,
            &CaptureWidget::colorChanged,
            m_toolSettings,
            &SidePanelWidget::onColorChanged);
    connect(this,
            &CaptureWidget::toolSizeChanged,
            m_toolSettings,
            &SidePanelWidget::onToolSizeChanged);
    connect(m_toolSettings,
            &SidePanelWidget::grabRequested,
            this,
            &CaptureWidget::startColorGrab);
    connect(m_toolSettings,
            &SidePanelWidget::shapeTypeSelected,
            this,
            &CaptureWidget::onShapeTypeSelected);
    connect(m_toolSettings,
            &SidePanelWidget::counterStyleSelected,
            this,
            &CaptureWidget::onCounterStyleSelected);
    m_toolSettings->onColorChanged(m_context.color);
    m_toolSettings->onToolSizeChanged(m_context.toolSize);
    m_layersPanel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
    updatePanelLayout();
    updateToolButtonPositions();
}

void CaptureWidget::setPanelsVisible(bool visible)
{
    m_panelsRequestedVisible = visible;
    updatePanelLayout();
    updateToolButtonPositions();
}

void CaptureWidget::updatePanelLayout()
{
    if (!m_toolSettingsScroll) {
        return;
    }

    const QRect selection = visibleSelection();
    const int gap = qMin(8, width() / 8);
    const int maxPanelWidth = qMin(232, (width() - gap) / 3);
    const bool visible = m_panelsRequestedVisible && !m_colorGrabActive &&
                         !selection.isEmpty() && maxPanelWidth > 0;
    if (visible) {
        const int minPanelWidth = qMin(160, maxPanelWidth);
        const int leftEdge = selection.left() - gap;
        const int rightEdge = selection.right() + 1 + gap;
        const int leftWidth = qBound(minPanelWidth, leftEdge, maxPanelWidth);
        const int rightWidth =
          qBound(minPanelWidth, width() - rightEdge, maxPanelWidth);

        // Keep both panels on-screen when the selection leaves no outside room.
        const int leftX = qBound(
          0, leftEdge - leftWidth, width() - leftWidth - gap - rightWidth);
        const int rightX =
          qBound(leftX + leftWidth + gap, rightEdge, width() - rightWidth);
        m_toolSettingsScroll->setGeometry(
          leftX, selection.top(), leftWidth, selection.height());
        m_layersScroll->setGeometry(
          rightX, selection.top(), rightWidth, selection.height());
    }
    m_toolSettingsScroll->setVisible(visible);
    m_layersScroll->setVisible(visible);
}

QRect CaptureWidget::visibleSelection() const
{
    if (!m_selection || !m_selection->isVisibleTo(this)) {
        return {};
    }
    return m_selection->geometry().normalized().intersected(rect());
}

QString CaptureWidget::selectionGeometryText(const QRect& selection) const
{
    const qreal scale = m_context.screenshot.devicePixelRatio();
    return QStringLiteral("%1x%2+%3+%4")
      .arg(static_cast<int>(selection.width() * scale))
      .arg(static_cast<int>(selection.height() * scale))
      .arg(static_cast<int>(selection.left() * scale))
      .arg(static_cast<int>(selection.top() * scale));
}

QRect CaptureWidget::selectionGeometryLabelRect(const QRect& selection,
                                               const QString& text,
                                               int position) const
{
    const QSize size = fontMetrics().boundingRect(text).size() + QSize(10, 12);
    const int left = selection.left();
    const int top = selection.top();
    const int right = selection.right() - size.width();
    const int bottom = selection.bottom() - size.height();
    switch (position) {
        case GeneralConf::xywh_top_left:
            return QRect(QPoint(left, top), size);
        case GeneralConf::xywh_bottom_left:
            return QRect(QPoint(left, bottom), size);
        case GeneralConf::xywh_top_right:
            return QRect(QPoint(right, top), size);
        case GeneralConf::xywh_bottom_right:
            return QRect(QPoint(right, bottom), size);
        default:
            return QRect(QPoint(left + (selection.width() - size.width()) / 2,
                                top + (selection.height() - size.height()) / 2),
                         size);
    }
}

void CaptureWidget::updateToolButtonPositions()
{
    const QRect selection = visibleSelection();
    if (selection.isEmpty()) {
        return;
    }
    QVector<QRect> obstacles;
    if (m_toolSettingsScroll && !m_toolSettingsScroll->isHidden()) {
        obstacles.append(m_toolSettingsScroll->geometry());
        obstacles.append(m_layersScroll->geometry());
    }
    const int labelPosition = m_config.showSelectionGeometry();
    if (labelPosition) {
        // Keep the reserved space after the label's display timer expires.
        const QRect geometry = m_selection->geometry().normalized();
        obstacles.append(selectionGeometryLabelRect(
          geometry, selectionGeometryText(geometry), labelPosition));
    }
    m_buttonHandler->updatePosition(
      selection, rect(), obstacles, m_context.screenshot, m_opacity);
}


#if !defined(DISABLE_UPDATE_CHECKER)
void CaptureWidget::showAppUpdateNotification(const QString& appLatestVersion,
                                              const QString& appLatestUrl)
{
    if (!ConfigHandler().checkForUpdates()) {
        // option check for updates disabled
        return;
    }
    if (nullptr == m_updateNotificationWidget) {
        m_updateNotificationWidget =
          new UpdateNotificationWidget(this, appLatestVersion, appLatestUrl);
    }
#if defined(Q_OS_MACOS)
    int ax = (width() - m_updateNotificationWidget->width()) / 2;
#else
    QRect helpRect;
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    if (currentScreen) {
        helpRect = currentScreen->geometry();
    } else {
        helpRect = QGuiApplication::primaryScreen()->geometry();
    }
    int ax = helpRect.left() +
             ((helpRect.width() - m_updateNotificationWidget->width()) / 2);
#endif
    m_updateNotificationWidget->move(ax, 0);
    makeChild(m_updateNotificationWidget);
    m_updateNotificationWidget->show();
}
#endif

void CaptureWidget::initSelection()
{
    // Be mindful of the order of statements, so that slots are called properly
    m_selection = new SelectionWidget(m_uiColor, this);
    QRect initialSelection = m_context.request.initialSelection();
    connect(m_selection, &SelectionWidget::geometryChanged, this, [this]() {
        QRect constrainedToCaptureArea =
          m_selection->geometry().intersected(rect());
        m_context.selection = extendedRect(constrainedToCaptureArea);

        m_buttonHandler->hide();
        updatePanelLayout();
        updateCursor();
        updateSizeIndicator();
        OverlayMessage::pop();
    });
    connect(m_selection, &SelectionWidget::geometrySettled, this, [this]() {
        if (visibleSelection().isEmpty()) {
            m_buttonHandler->hide();
            return;
        }
        auto& req = m_context.request;
        if (req.tasks() & CaptureRequest::ACCEPT_ON_SELECT) {
            req.removeTask(CaptureRequest::ACCEPT_ON_SELECT);
            m_captureDone = true;
            close();
            return;
        }
        if (!m_panelsAutoShown) {
            m_panelsAutoShown = true;
            setPanelsVisible(true);
        } else {
            updateToolButtonPositions();
        }
        m_buttonHandler->show();
    });
    connect(m_selection, &SelectionWidget::visibilityChanged, this, [this]() {
        updatePanelLayout();
        if (!m_selection->isVisible()) {
            m_buttonHandler->hide();
            if (!m_helpMessage.isEmpty()) {
                OverlayMessage::push(m_helpMessage);
            }
        }
    });
    if (!initialSelection.isNull()) {
        const qreal scale = m_context.screenshot.devicePixelRatio();
        initialSelection.setTop(initialSelection.top() / scale);
        initialSelection.setBottom(initialSelection.bottom() / scale);
        initialSelection.setLeft(initialSelection.left() / scale);
        initialSelection.setRight(initialSelection.right() / scale);
    }
    m_selection->setGeometry(initialSelection);
    m_selection->setVisible(!initialSelection.isNull());
    if (!initialSelection.isNull()) {
        m_context.selection = extendedRect(m_selection->geometry());
        emit m_selection->geometrySettled();
    }
}

void CaptureWidget::setState(CaptureToolButton* b)
{
    if (!b) {
        return;
    }

    commitCurrentTool();
    if (m_toolWidget && m_activeTool) {
        if (m_activeTool->isValid()) {
            pushToolToStack();
        } else {
            releaseActiveTool();
        }
    }
    if (m_activeButton != b) {
        auto backup = m_activeTool;
        // The tool is active during the pressed().
        // This must be done in order to handle tool requests correctly.
        m_activeTool = b->tool();
        m_activeTool->pressed(m_context);
        m_activeTool = backup;
    }

    if (b->tool()->isSelectable()) {
        if (m_activeButton != b) {
            if (m_activeButton) {
                m_activeButton->setActive(false);
            }
            m_activeButton = b;
            m_activeButton->setActive(true);
            m_layersPanel->setActiveLayer(-1);
            m_toolSettings->setToolWidget(b->tool()->configurationWidget());
        } else if (m_activeButton) {
            m_toolSettings->setToolWidget(nullptr);
            m_activeButton->setActive(false);
            m_activeButton = nullptr;
        }
        updateToolOptions();
        refreshToolSize();
        if (m_activeButton) {
            m_config.setLastToolSize(m_context.toolSize);
        }
        updateCursor();
        updateSelectionState();
        updateTool(m_activeButton ? activeButtonTool() : b->tool());
    }
}

void CaptureWidget::handleToolSignal(CaptureTool::Request r)
{
    switch (r) {
        case CaptureTool::REQ_CLOSE_GUI:
            close();
            break;
        case CaptureTool::REQ_HIDE_GUI:
            hide();
            break;
        case CaptureTool::REQ_UNDO_MODIFICATION:
            undo();
            break;
        case CaptureTool::REQ_REDO_MODIFICATION:
            redo();
            break;
        case CaptureTool::REQ_SHOW_COLOR_PICKER:
            // TODO
            break;
        case CaptureTool::REQ_CAPTURE_DONE_OK:
            m_captureDone = true;
            break;
        case CaptureTool::REQ_CLEAR_SELECTION:
            if (m_layersPanel->activeLayerIndex() >= 0) {
                m_layersPanel->setActiveLayer(-1);
                drawToolsData(false);
            }
            break;
        case CaptureTool::REQ_ADD_CHILD_WIDGET:
            if (!m_activeTool) {
                break;
            }
            if (m_toolWidget) {
                m_toolWidget->hide();
                delete m_toolWidget;
                m_toolWidget = nullptr;
            }
            m_toolWidget = m_activeTool->widget();
            if (m_toolWidget) {
                makeChild(m_toolWidget);
                m_toolWidget->move(m_context.mousePos);
                m_toolWidget->show();
                m_toolWidget->setFocus();
            }
            break;
        case CaptureTool::REQ_ADD_EXTERNAL_WIDGETS:
            if (!m_activeTool) {
                break;
            } else {
                QWidget* w = m_activeTool->widget();
                w->setAttribute(Qt::WA_DeleteOnClose);
                w->activateWindow();
                w->show();
                Flameshot::instance()->setExternalWidget(true);
            }
            break;
        case CaptureTool::REQ_INCREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize + 1);
            break;
        case CaptureTool::REQ_DECREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize - 1);
            break;
        case CaptureTool::REQ_COMMIT_CURRENT_TOOL: {
            const bool editingExistingTool =
              m_activeTool && m_activeTool->editMode();
            if (commitCurrentTool()) {
                if (editingExistingTool) {
                    m_toolSettings->setToolWidget(nullptr);
                }
                drawToolsData();
                updateLayersPanel();
            }
            break;
        }
        default:
            break;
    }
}

void CaptureWidget::onToolSizeChanged(int toolSize)
{
    finishShapeDrag(true);
    const auto toolItem = activeToolObject();
    const auto type = toolItem ? toolItem->type() : activeButtonToolType();
    const int size = qBound(1, toolSize, maxToolSize);
    m_context.toolSize = size;
    m_config.setToolSize(type, size);
    m_config.setLastToolSize(size);
    emit toolSizeChanged(size);

    CaptureTool* tool = activeButtonTool();
    if (tool && tool->showMousePreview()) {
        setCursor(Qt::BlankCursor);
        tool->onSizeChanged(size);
        updateTool(tool);
    }

    // update tool size of object being drawn
    if (m_activeTool != nullptr) {
        updateTool(m_activeTool);
    }

    // update tool size of selected object
    if (toolItem) {
        if (!m_existingObjectIsChanged) {
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_existingObjectIsChanged = true;
        }
        toolItem->onSizeChanged(size);
        drawToolsData();
        updateTool(toolItem);
    }

    // Force a repaint to prevent artifacting
    this->repaint();
}

void CaptureWidget::setDrawColor(const QColor& c)
{
    finishShapeDrag(true);
    if (c.isValid()) {
        ConfigHandler().setDrawColor(c);
    }
    setCurrentDrawColor(c);
    if (c.isValid()) {
        auto toolItem = activeToolObject();
        if (toolItem) {
            toolItem->onColorChanged(c);
            drawToolsData();
        }
    }
}

QColor CaptureWidget::initialDrawColor()
{
    if (m_cyclePresetColors) {
        const auto presets = m_config.userColors();
        if (!presets.isEmpty()) {
            return presets.first();
        }
    }
    return m_config.drawColor();
}

void CaptureWidget::refreshPresetCycle()
{
    const bool enabled = m_config.cyclePresetColors();
    if (m_cyclePresetColors != enabled) {
        m_cyclePresetColors = enabled;
        setCurrentDrawColor(initialDrawColor());
    }
}

void CaptureWidget::setCurrentDrawColor(const QColor& color)
{
    m_context.color = color;
    if (color.isValid()) {
        emit colorChanged(color);
        updateTool(activeButtonTool());
    }
}

void CaptureWidget::advancePresetColor()
{
    const auto presets = m_config.userColors();
    if (presets.isEmpty()) {
        return;
    }
    const QRgb color = m_context.color.rgba();
    const auto current = std::find_if(
      presets.cbegin(), presets.cend(), [color](const QColor& preset) {
          return preset.rgba() == color;
      });
    const auto next = current == presets.cend() ? current : current + 1;
    setCurrentDrawColor(next == presets.cend() ? presets.first() : *next);
}

void CaptureWidget::finishLayerEdit()
{
    // TODO - refactor this part, make all objects to work with
    // m_activeTool->isChanged() and remove m_existingObjectIsChanged
    if (m_activeTool && m_activeTool->type() == CaptureTool::TYPE_TEXT &&
        m_activeTool->isChanged()) {
        commitCurrentTool();
    }

    if (m_toolWidget) {
        // Release active tool if it is in the editing mode but not changed and
        // has editing widget (ex: text tool)
        releaseActiveTool();
    }

    if (m_existingObjectIsChanged) {
        m_existingObjectIsChanged = false;
        pushObjectsStateToUndoStack();
    }
}

void CaptureWidget::updateActiveLayer(int layer)
{
    finishShapeDrag(true);
    finishLayerEdit();
    drawToolsData();
    refreshToolSize();
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::selectAll()
{
    m_selection->show();
    m_selection->setGeometry(rect());
    emit m_selection->geometrySettled();
    m_buttonHandler->show();
    updateSelectionState();
}

void CaptureWidget::removeToolObject(int index)
{
    finishShapeDrag(true);
    if (index < 0 || index >= m_captureToolObjects.size()) {
        return;
    }

    finishLayerEdit();

    const auto removed = m_captureToolObjects.at(index);
    const bool isCounter = removed->type() == CaptureTool::TYPE_CIRCLECOUNT;
    m_captureToolObjectsBackup = m_captureToolObjects;
    m_captureToolObjects.removeAt(index);
    update(paddedUpdateRect(removed->boundingRect()));

    if (isCounter) {
        for (const auto& tool : m_captureToolObjects.captureToolObjects()) {
            if (tool->type() == CaptureTool::TYPE_CIRCLECOUNT &&
                tool->count() > removed->count()) {
                tool->setCount(tool->count() - 1);
            }
        }
        restoreCircleCountState();
    }

    const int selected = m_layersPanel->activeLayerIndex();
    if (selected > index || selected == m_captureToolObjects.size()) {
        const QSignalBlocker blocker(m_layersPanel);
        m_layersPanel->setActiveLayer(selected - 1);
    }

    pushObjectsStateToUndoStack();
}

void CaptureWidget::reorderLayers(int source, int destination, bool exchange)
{
    finishShapeDrag(true);
    if (source == destination || !m_captureToolObjects.at(source) ||
        !m_captureToolObjects.at(destination)) {
        return;
    }

    finishLayerEdit();
    m_undoStack.push(new LayerOrderCommand(this, source, destination, exchange));
}

void CaptureWidget::applyLayerOrder(int source, int destination, bool exchange)
{
    const auto selected = activeToolObject();
    m_captureToolObjects.reorder(source, destination, exchange);
    if (selected) {
        const QSignalBlocker blocker(m_layersPanel);
        m_layersPanel->setActiveLayer(
          m_captureToolObjects.captureToolObjects().indexOf(selected));
    }
    updateLayersPanel();
    drawToolsData();
    updateSelectionState();
}

void CaptureWidget::initShortcuts()
{
    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_UNDO")), this, SLOT(undo()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_REDO")), this, SLOT(redo()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_TOGGLE_PANEL")),
                this,
                SLOT(togglePanel()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_GRAB_COLOR")),
                this,
                SLOT(startColorGrab()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_LEFT")),
                m_selection,
                SLOT(resizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_RIGHT")),
                m_selection,
                SLOT(resizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_UP")),
                m_selection,
                SLOT(resizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_DOWN")),
                m_selection,
                SLOT(resizeDown()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_LEFT")),
                m_selection,
                SLOT(symResizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_RIGHT")),
                m_selection,
                SLOT(symResizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_UP")),
                m_selection,
                SLOT(symResizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_DOWN")),
                m_selection,
                SLOT(symResizeDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_LEFT")),
                m_selection,
                SLOT(moveLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_RIGHT")),
                m_selection,
                SLOT(moveRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_UP")),
                m_selection,
                SLOT(moveUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_DOWN")),
                m_selection,
                SLOT(moveDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_CANCEL")),
                this,
                SLOT(cancel()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_DELETE_CURRENT_TOOL")),
      this,
      SLOT(deleteCurrentTool()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_COMMIT_CURRENT_TOOL")),
      this,
      SLOT(commitCurrentTool()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SELECT_ALL")),
                this,
                SLOT(selectAll()));

    newShortcut(Qt::Key_Escape, this, SLOT(deleteToolWidgetOrClose()));
}

void CaptureWidget::deleteCurrentTool()
{
    removeToolObject(m_layersPanel->activeLayerIndex());
}

void CaptureWidget::updateSizeIndicator()
{
    if (m_config.showSelectionGeometry()) {
        showxywh();
    }
    if (m_sizeIndButton) {
        const QRect& selection = extendedSelection();
        m_sizeIndButton->setText(
          QStringLiteral("%1\n%2").arg(selection.width(), selection.height()));
    }
}

void CaptureWidget::updateCursor()
{
    if (m_colorGrabActive || (m_colorPicker && m_colorPicker->isVisible())) {
        setCursor(Qt::ArrowCursor);
        return;
    }
    if (m_shapeDrag) {
        const auto& drag = *m_shapeDrag;
        setCursor(drag.endpointIndex >= 0
                    ? Qt::CrossCursor
                    : ShapeHandleOverlay::resizeCursor(drag.position -
                                                        drag.fixedPoint));
        return;
    }
    const int handle = m_previewEnabled && !m_mouseIsClicked && m_shapeHandles
                         ? m_shapeHandles->handleAt(m_context.mousePos)
                         : -1;
    if (handle >= 0) {
        setCursor(m_shapeHandles->cursorForHandle(handle));
    } else if (m_mouseIsClicked && m_draggedTool && m_layersPanel &&
               m_draggedTool == activeToolObject()) {
        setCursor(m_activeToolIsMoved ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else if (!m_previewEnabled) {
        setCursor(Qt::ArrowCursor);
    } else if (!m_mouseIsClicked && toolLayerAt(m_context.mousePos) >= 0) {
        setCursor(Qt::OpenHandCursor);
    } else if (m_activeButton != nullptr &&
               activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        setCursor(Qt::CrossCursor);
    } else {
        setCursor(m_selection->cursorAt(m_context.mousePos));
    }
}

void CaptureWidget::updateSelectionState()
{
    if (m_shapeDrag || m_draggedTool || m_colorGrabActive ||
        (m_colorPicker && m_colorPicker->isVisible())) {
        m_selection->setIgnoreMouse(true);
        return;
    }
    auto toolType = activeButtonToolType();
    if (toolType == CaptureTool::TYPE_MOVESELECTION) {
        m_selection->setIdleCentralCursor(Qt::OpenHandCursor);
        m_selection->setIgnoreMouse(false);
    } else {
        m_selection->setIdleCentralCursor(Qt::ArrowCursor);
        if (toolType == CaptureTool::NONE) {
            m_selection->setIgnoreMouse(m_layersPanel->activeLayerIndex() != -1);
        } else {
            m_selection->setIgnoreMouse(true);
        }
    }
}

void CaptureWidget::updateTool(CaptureTool* tool)
{
    if (!tool || !tool->showMousePreview()) {
        return;
    }

    static QRect oldPreviewRect, oldToolObjectRect;

    QRect previewRect(tool->mousePreviewRect(m_context));
    previewRect += QMargins(previewRect.width(),
                            previewRect.height(),
                            previewRect.width(),
                            previewRect.height());

    QRect toolObjectRect = paddedUpdateRect(tool->boundingRect());

    // old rects are united with current rects to handle sudden mouse movement
    update(previewRect);
    update(toolObjectRect);
    update(oldPreviewRect);
    update(oldToolObjectRect);

    oldPreviewRect = previewRect;
    oldToolObjectRect = toolObjectRect;
}

void CaptureWidget::updateLayersPanel()
{
    m_layersPanel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
}

void CaptureWidget::refreshToolSize()
{
    const auto layer = activeToolObject();
    const int configuredSize = m_activeButton
                                 ? m_config.toolSize(activeButtonToolType())
                                 : m_config.lastToolSize();
    const int size =
      qBound(1, layer ? layer->size() : configuredSize, maxToolSize);
    if (m_context.toolSize != size) {
        m_context.toolSize = size;
        emit toolSizeChanged(size);
    }
}

void CaptureWidget::pushToolToStack()
{
    // append current tool to the new state
    if (m_activeTool && m_activeButton) {
        const auto type = m_activeTool->type();
        const bool advanceColor = m_cyclePresetColors &&
                                  !m_activeTool->editMode() &&
                                  type != CaptureTool::TYPE_PIXELATE &&
                                  type != CaptureTool::TYPE_INVERT;
        disconnect(this,
                   &CaptureWidget::colorChanged,
                   m_activeTool,
                   &CaptureTool::onColorChanged);
        disconnect(this,
                   &CaptureWidget::toolSizeChanged,
                   m_activeTool,
                   &CaptureTool::onSizeChanged);
        if (auto* settings = m_toolSettings->toolWidget()) {
            disconnect(settings, nullptr, m_activeTool, nullptr);
        }

        // disable signal connect for updating layer because it may call this
        // function again on text objects
        m_layersPanel->blockSignals(true);

        m_captureToolObjectsBackup = m_captureToolObjects;
        m_captureToolObjects.append(m_activeTool);
        pushObjectsStateToUndoStack();
        releaseActiveTool();
        drawToolsData();
        updateLayersPanel();

        // restore signal connection for updating layer
        m_layersPanel->blockSignals(false);
        if (advanceColor) {
            advancePresetColor();
        }
    }
}

void CaptureWidget::drawToolsData(bool drawSelection)
{
    // TODO refactor this for performance. The objects should not all be updated
    // at once every time
    QPixmap pixmapItem = m_context.origScreenshot;
    for (const auto& toolItem : m_captureToolObjects.captureToolObjects()) {
        processPixmapWithTool(&pixmapItem, toolItem);
        update(paddedUpdateRect(toolItem->boundingRect()));
    }

    m_context.screenshot = pixmapItem;
    if (drawSelection) {
        drawObjectSelection();
    } else {
        m_shapeHandles->setShape(nullptr);
    }
}

void CaptureWidget::drawObjectSelection()
{
    auto toolItem = activeToolObject();
    const auto* shape = activeShape();
    m_shapeHandles->setShape(shape);
    if (toolItem && !toolItem->editMode()) {
        if (!shape) {
            QPainter painter(&m_context.screenshot);
            toolItem->drawObjectSelection(painter);
        }
        if (activeToolObject() && m_activeButton) {
            uncheckActiveTool();
        }
    }
    updateToolOptions();
}

void CaptureWidget::processPixmapWithTool(QPixmap* pixmap, CaptureTool* tool)
{
    QPainter painter(pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    tool->process(painter, *pixmap);
}

CaptureTool* CaptureWidget::activeButtonTool() const
{
    if (m_activeButton == nullptr) {
        return nullptr;
    }
    return m_activeButton == m_shapeButton ? m_tools.value(m_drawingShape)
                                          : m_activeButton->tool();
}

CaptureTool::Type CaptureWidget::activeButtonToolType() const
{
    auto* activeTool = activeButtonTool();
    if (activeTool == nullptr) {
        return CaptureTool::NONE;
    }
    return activeTool->type();
}

QPoint CaptureWidget::snapToGrid(const QPoint& point) const
{
    const QPoint globalPoint = mapToGlobal(point);
    const int x = qRound(globalPoint.x() / double(gridSpacing)) * gridSpacing;
    const int y = qRound(globalPoint.y() / double(gridSpacing)) * gridSpacing;
    return mapFromGlobal(QPoint(x, y));
}

QPointer<CaptureTool> CaptureWidget::activeToolObject()
{
    return m_layersPanel
             ? m_captureToolObjects.at(m_layersPanel->activeLayerIndex())
             : QPointer<CaptureTool>();
}

void CaptureWidget::makeChild(QWidget* w)
{
    w->setParent(this);
    w->installEventFilter(m_eventFilter);
}

void CaptureWidget::restoreCircleCountState()
{
    int largest = 0;
    for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
        auto toolItem = m_captureToolObjects.at(cnt);
        if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
            continue;
        }
        if (toolItem->count() > largest) {
            largest = toolItem->count();
        }
    }
    m_context.circleCount = qMin(largest + 1, CircleCountTool::maxCount);
}

/**
 * @brief Wrapper around `new QShortcut`, properly handling Enter/Return.
 */
QList<QShortcut*> CaptureWidget::newShortcut(const QKeySequence& key,
                                             QWidget* parent,
                                             const char* slot)
{
    QList<QShortcut*> shortcuts;
    QString strKey = key.toString();
    if (strKey.contains("Enter") || strKey.contains("Return")) {
        strKey.replace("Enter", "Return");
        shortcuts << new QShortcut(strKey, parent, slot);
        strKey.replace("Return", "Enter");
        shortcuts << new QShortcut(strKey, parent, slot);
    } else {
        shortcuts << new QShortcut(key, parent, slot);
    }
    return shortcuts;
}

void CaptureWidget::togglePanel()
{
    setPanelsVisible(!m_panelsRequestedVisible);
}

void CaptureWidget::childEnter()
{
    m_previewEnabled = false;
    updateTool(activeButtonTool());
    updateCursor();
}

void CaptureWidget::childLeave()
{
    m_previewEnabled = true;
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    updateTool(activeButtonTool());
    updateCursor();
}

void CaptureWidget::setCaptureToolObjects(
  const CaptureToolObjects& captureToolObjects)
{
    // Used for undo/redo
    finishShapeDrag(true);
    m_captureToolObjects = captureToolObjects;
    updateLayersPanel();
    drawToolsData();
    refreshToolSize();
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::undo()
{
    if (finishShapeDrag(true)) {
        return;
    }
    if (m_activeTool &&
        (m_activeTool->isChanged() || m_activeTool->editMode())) {
        // Remove selection on undo, at the same time commit current tool will
        // be called
        m_layersPanel->setActiveLayer(-1);
    }

    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.undo();
    drawToolsData();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::redo()
{
    if (finishShapeDrag(true)) {
        return;
    }
    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.redo();
    drawToolsData();
    update();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::cancel()
{
    finishShapeDrag(true);
    if (m_activeButton != nullptr) {
        uncheckActiveTool();
    }
    if (m_layersPanel) {
        m_layersPanel->setActiveLayer(-1);
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
    m_selection->hide();
    emit m_selection->geometrySettled();
}

QRect CaptureWidget::extendedSelection() const
{
    if (m_selection == nullptr) {
        return {};
    }
    QRect r = m_selection->geometry();
    return extendedRect(r);
}

QRect CaptureWidget::extendedRect(const QRect& r) const
{
    auto devicePixelRatio = m_context.screenshot.devicePixelRatio();
    return { static_cast<int>(r.left() * devicePixelRatio),
             static_cast<int>(r.top() * devicePixelRatio),
             static_cast<int>(r.width() * devicePixelRatio),
             static_cast<int>(r.height() * devicePixelRatio) };
}

QRect CaptureWidget::paddedUpdateRect(const QRect& r) const
{
    if (r.isNull()) {
        return r;
    } else {
        return r + QMargins(20, 20, 20, 20);
    }
}

void CaptureWidget::drawErrorMessage(const QString& msg, QPainter* painter)
{
    auto textRect = painter->fontMetrics().boundingRect(msg);
    int w = textRect.width(), h = textRect.height();
    textRect = {
        size().width() - w - 10, size().height() - h - 5, w + 100, h + 100
    };
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();

    if (!textRect.contains(QCursor::pos(currentScreen))) {
        QColor textColor(Qt::white);
        painter->setPen(textColor);
        painter->drawText(textRect, msg);
    }
}

void CaptureWidget::drawInactiveRegion(QPainter* painter)
{
    QColor overlayColor(0, 0, 0, m_opacity);
    painter->setBrush(overlayColor);
    QRect r;
    if (m_selection->isVisible()) {
        r = m_selection->geometry().normalized();
    }
    QRegion grey(rect());
    grey = grey.subtracted(r);

    painter->setClipRegion(grey);
    painter->drawRect(-1, -1, rect().width() + 1, rect().height() + 1);
}
