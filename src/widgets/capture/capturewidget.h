// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

// Based on Lightscreen areadialog.h, Copyright 2017  Christian Kaiser
// <info@ckaiser.com.ar> released under the GNU GPL2
// <https://www.gnu.org/licenses/gpl-2.0.txt>

// Based on KDE's KSnapshot regiongrabber.cpp, revision 796531, Copyright 2007
// Luca Gugelmann <lucag@student.ethz.ch> released under the GNU LGPL
// <http://www.gnu.org/licenses/old-licenses/library.txt>

#pragma once

#include "tools/capturecontext.h"
#include "tools/capturetool.h"
#include "utils/confighandler.h"
#include "widgets/capture/buttonhandler.h"
#include "widgets/capture/capturetoolbutton.h"
#include "widgets/capture/capturetoolobjects.h"
#include "widgets/capture/magnifierwidget.h"
#include "widgets/capture/selectionwidget.h"

#include <QMessageBox>
#include <QPointer>
#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#include <optional>

class AbstractTwoPointTool;
class ShapeHandleOverlay;
class QLabel;
class QPaintEvent;
class QResizeEvent;
class QMouseEvent;
class QScreen;
class QScrollArea;
class QShortcut;
class QNetworkAccessManager;
class QNetworkReply;
class ColorPicker;
class ColorGrabWidget;
class NotifierBox;
class HoverEventFilter;
#if !defined(DISABLE_UPDATE_CHECKER)
class UpdateNotificationWidget;
#endif
class UtilityPanel;
class SidePanelWidget;

class CaptureWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CaptureWidget(const CaptureRequest& req,
                           bool fullScreen = true,
                           QWidget* parent = nullptr);
    ~CaptureWidget();

    QPixmap pixmap();
    void setCaptureToolObjects(const CaptureToolObjects& captureToolObjects);
#if !defined(DISABLE_UPDATE_CHECKER)
    void showAppUpdateNotification(const QString& appLatestVersion,
                                   const QString& appLatestUrl);
#endif

public slots:
    bool commitCurrentTool();
    void deleteToolWidgetOrClose();

signals:
    void colorChanged(const QColor& c);
    void toolSizeChanged(int size);

private slots:
    void undo();
    void redo();
    void cancel();
    void togglePanel();
    void childEnter();
    void childLeave();

    void deleteCurrentTool();

    void setState(CaptureToolButton* b);
    void handleToolSignal(CaptureTool::Request r);
    void handleButtonLeftClick(CaptureToolButton* b);
    void handleButtonRightClick(CaptureToolButton* b);
    void setDrawColor(const QColor& c);
    void onToolSizeChanged(int size);
    void updateActiveLayer(int layer);
    void selectAll();
    void xywhTick();

    void startColorGrab();

public:
    void showxywh();

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* paintEvent) override;
    void mousePressEvent(QMouseEvent* mouseEvent) override;
    void mouseMoveEvent(QMouseEvent* mouseEvent) override;
    void mouseReleaseEvent(QMouseEvent* mouseEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* keyEvent) override;
    void keyReleaseEvent(QKeyEvent* keyEvent) override;
    void wheelEvent(QWheelEvent* wheelEvent) override;
    void resizeEvent(QResizeEvent* resizeEvent) override;
    void moveEvent(QMoveEvent* moveEvent) override;
    void changeEvent(QEvent* changeEvent) override;
    void closeEvent(QCloseEvent* event) override;

private:
    friend class LayerOrderCommand;

    void pushObjectsStateToUndoStack();
    void finishLayerEdit();
    void removeToolObject(int index);
    void reorderLayers(int source, int destination, bool exchange);
    void applyLayerOrder(int source, int destination, bool exchange);
    void releaseActiveTool();
    void uncheckActiveTool();
    int toolLayerAt(const QPoint& pos);
    void selectToolLayer(int layer);
    void moveDraggedTool(const QPoint& pos);
    AbstractTwoPointTool* activeShape();
    void updateToolOptions();
    void activateShapeShortcut(CaptureTool::Type type);
    void setDrawingShape(CaptureTool::Type type);
    void onShapeTypeSelected(CaptureTool::Type type);
    void onCounterStyleSelected(CounterStyle style);
    bool startShapeDrag(const QPoint& pos);
    void moveShapeHandle(const QPoint& pos, Qt::KeyboardModifiers modifiers);
    bool finishShapeDrag(bool cancel);
    void showColorPicker(const QPoint& pos);
    void applyPickerColor(const QColor& color);
    QColor initialDrawColor();
    void refreshPresetCycle();
    void setCurrentDrawColor(const QColor& color);
    void advancePresetColor();
    bool startDrawObjectTool(const QPoint& pos);
    QPointer<CaptureTool> activeToolObject();
    void initContext(bool fullscreen, const CaptureRequest& req);
    void initPanels();
    void setPanelsVisible(bool visible);
    void updatePanelLayout();
    void updateToolButtonPositions();
    QRect visibleSelection() const;
    QString selectionGeometryText(const QRect& selection) const;
    QRect selectionGeometryLabelRect(const QRect& selection,
                                     const QString& text,
                                     int position) const;
    void initSelection();
    void initShortcuts();
    void initButtons();
    void initHelpMessage();
    void initQuitPrompt();
    void updateSizeIndicator();
    void updateCursor();
    void updateSelectionState();
    void updateTool(CaptureTool* tool);
    void refreshToolSize();
    void updateLayersPanel();
    bool promptQuit();
    void pushToolToStack();
    void makeChild(QWidget* w);
    void restoreCircleCountState();

    QList<QShortcut*> newShortcut(const QKeySequence& key,
                                  QWidget* parent,
                                  const char* slot);

    void setToolSize(int size);

    QRect extendedSelection() const;
    QRect extendedRect(const QRect& r) const;
    QRect paddedUpdateRect(const QRect& r) const;
    void drawErrorMessage(const QString& msg, QPainter* painter);
    void drawInactiveRegion(QPainter* painter);
    void drawToolsData(bool drawSelection = true);
    void drawObjectSelection();

    void processPixmapWithTool(QPixmap* pixmap, CaptureTool* tool);

    CaptureTool* activeButtonTool() const;
    CaptureTool::Type activeButtonToolType() const;

    QPoint snapToGrid(const QPoint& point) const;

    ////////////////////////////////////////
    // Class members

    // Context information
    CaptureContext m_context;
    QScreen* m_selectedScreen = nullptr;

    // Main ui color
    QColor m_uiColor;

    // Outside selection opacity
    int m_opacity;
    int m_toolSizeByKeyboard;

    // utility flags
    bool m_mouseIsClicked;
    bool m_newSelection;
    bool m_movingSelection;
    bool m_captureDone;
    bool m_previewEnabled;
    bool m_adjustmentButtonPressed;
    bool m_configError;
    bool m_configErrorResolved;

#if !defined(DISABLE_UPDATE_CHECKER)
    UpdateNotificationWidget* m_updateNotificationWidget;
#endif
    quint64 m_lastMouseWheel;
    QPointer<CaptureToolButton> m_sizeIndButton;
    // Last pressed button
    QPointer<CaptureToolButton> m_activeButton;
    QPointer<CaptureToolButton> m_shapeButton;
    CaptureTool::Type m_drawingShape = CaptureTool::TYPE_SELECTION;
    QPointer<CaptureTool> m_activeTool;
    QPointer<CaptureTool> m_draggedTool;
    bool m_activeToolIsMoved;

    struct ShapeDrag
    {
        QPointer<AbstractTwoPointTool> tool;
        QPair<QPoint, QPoint> originalPoints;
        QPoint startPosition;
        QPoint fixedPoint;
        QPoint position;
        int endpointIndex;
        bool started = false;
    };
    ShapeHandleOverlay* m_shapeHandles = nullptr;
    std::optional<ShapeDrag> m_shapeDrag;

    QPointer<QWidget> m_toolWidget;
    QPointer<QMessageBox> m_quitPrompt;

    ButtonHandler* m_buttonHandler{ nullptr };
    UtilityPanel* m_layersPanel;
    SidePanelWidget* m_toolSettings;
    QScrollArea* m_toolSettingsScroll{ nullptr };
    QScrollArea* m_layersScroll{ nullptr };
    bool m_panelsRequestedVisible{ false };
    bool m_panelsAutoShown{ false };
    bool m_colorGrabActive{ false };
    ColorPicker* m_colorPicker;
    QPointer<ColorGrabWidget> m_colorGrabber;
    ConfigHandler m_config;
    NotifierBox* m_notifierBox;
    HoverEventFilter* m_eventFilter;
    SelectionWidget* m_selection;
    MagnifierWidget* m_magnifier;
    QString m_helpMessage;

    SelectionWidget::SideType m_mouseOverHandle;

    QMap<CaptureTool::Type, CaptureTool*> m_tools;
    CaptureToolObjects m_captureToolObjects;
    CaptureToolObjects m_captureToolObjectsBackup;

    QPoint m_mousePressedPos;
    QPoint m_draggedToolStartPos;

    // XYWH display position and timer
    bool m_xywhDisplay;
    QTimer m_xywhTimer;

    QUndoStack m_undoStack;

    bool m_existingObjectIsChanged;

    // Grid
    static constexpr int gridSpacing = 10;
    bool m_displayGrid{ false };
    bool m_cyclePresetColors{ false };

    bool m_clipboardWorkaroundDone{ false };
};
