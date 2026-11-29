// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2022 Dearsh Oberoi

#include "colorpickerwidget.h"
#include "utils/confighandler.h"
#include "utils/pathinfo.h"
#include "utils/screengrabber.h"
#include "widgets/panel/colorgrabwidget.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QWindow>
#include <cmath>
#include <functional>

namespace {

QString colorName(const QColor& color)
{
    return color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb)
      .toUpper();
}

class SwatchDelegate : public QStyledItemDelegate
{
public:
    explicit SwatchDelegate(QListView* view)
      : QStyledItemDelegate(view)
      , m_view(view)
    {}

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return m_view->gridSize();
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const qreal side = qBound(1, option.rect.width() - 9, 30);
        QRectF chip(0, 0, side, side);
        chip.moveCenter(QRectF(option.rect).center());
        painter->setBrush(index.data(Qt::UserRole).value<QColor>());
        painter->setPen(QColor("#898994"));
        painter->drawRoundedRect(chip, 5, 5);
        if (option.state.testFlag(QStyle::State_Selected)) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(QColor("#d82aff"), 1.5));
            painter->drawRoundedRect(chip.adjusted(0.75, 0.75, -0.75, -0.75), 4.25, 4.25);
        }
        painter->restore();
    }

private:
    const QListView* m_view;
};

}

class ColorPlane : public QWidget
{
public:
    explicit ColorPlane(QWidget* parent)
      : QWidget(parent)
    {
        setObjectName(QStringLiteral("colorPlane"));
        setAccessibleName(ColorPickerWidget::tr("Saturation, value and hue"));
        setFocusPolicy(Qt::StrongFocus);
        auto policy = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    QSize sizeHint() const override { return { 242, heightForWidth(242) }; }
    QSize minimumSizeHint() const override { return { 92, 62 }; }
    int heightForWidth(int width) const override
    {
        // The palette is slightly wider than it is tall.
        return qMax(62, qRound(squareWidth(width) * 0.92) + 2);
    }

    void setColor(const QColor& color)
    {
        if (color.hsvHueF() >= 0) {
            m_hue = color.hsvHueF();
        }
        m_saturation = color.hsvSaturationF();
        m_value = color.valueF();
        m_alpha = color.alphaF();
        update();
    }

    std::function<void(QColor, bool)> edited;

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ShortcutOverride) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Left || key == Qt::Key_Right ||
                key == Qt::Key_Up || key == Qt::Key_Down ||
                key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
                event->accept();
                return true;
            }
        }
        return QWidget::event(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF square = saturationField();
        const QRectF strip = hueStrip();
        QPainterPath fieldPath;
        fieldPath.addRoundedRect(square, 4, 4);
        QPainterPath stripPath;
        stripPath.addRoundedRect(strip, 3, 3);

        QLinearGradient saturation(square.topLeft(), square.topRight());
        saturation.setColorAt(0, Qt::white);
        saturation.setColorAt(1, QColor::fromHsvF(m_hue, 1, 1));
        painter.fillPath(fieldPath, saturation);
        QLinearGradient brightness(square.topLeft(), square.bottomLeft());
        brightness.setColorAt(0, Qt::transparent);
        brightness.setColorAt(1, Qt::black);
        painter.fillPath(fieldPath, brightness);

        QLinearGradient hues(strip.topLeft(), strip.bottomLeft());
        for (int i = 0; i <= 6; ++i) {
            hues.setColorAt(i / 6.0, QColor::fromHsv((360 - i * 60) % 360, 255, 255));
        }
        painter.fillPath(stripPath, hues);
        painter.strokePath(fieldPath, QPen(QColor(163, 163, 173, 122)));

        const QRectF markerBounds = square.adjusted(6, 6, -6, -6);
        const QPointF marker(
          qBound(markerBounds.left(), square.left() + square.width() * m_saturation,
                 markerBounds.right()),
          qBound(markerBounds.top(), square.top() + square.height() * (1 - m_value),
                 markerBounds.bottom()));
        painter.setPen(QPen(Qt::black, 3));
        painter.drawEllipse(marker, 5, 5);
        painter.setPen(QPen(Qt::white, 1.4));
        painter.drawEllipse(marker, 5, 5);
        const qreal y = qBound(strip.top() + 5, strip.top() + strip.height() * (1 - m_hue),
                               strip.bottom() - 5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawPolygon(QPolygonF{ QPointF(strip.left() - 6, y - 4),
                                       QPointF(strip.left() - 6, y + 4),
                                       QPointF(strip.left(), y) });
        painter.drawPolygon(QPolygonF{ QPointF(strip.right() + 6, y - 4),
                                       QPointF(strip.right() + 6, y + 4),
                                       QPointF(strip.right(), y) });
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        if (hueStrip().adjusted(-3, 0, 6, 0).contains(event->position())) {
            m_part = Hue;
        } else if (saturationField().contains(event->position())) {
            m_part = Square;
        } else {
            event->ignore();
            return;
        }
        updateFromPoint(event->position(), false);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (m_part != None) {
            updateFromPoint(event->position(), false);
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_part != None) {
            updateFromPoint(event->position(), true);
            m_part = None;
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const double amount = event->modifiers().testFlag(Qt::ShiftModifier) ? 0.05 : 0.01;
        switch (event->key()) {
            case Qt::Key_Left: m_saturation = qMax(0.0, m_saturation - amount); break;
            case Qt::Key_Right: m_saturation = qMin(1.0, m_saturation + amount); break;
            case Qt::Key_Up: m_value = qMin(1.0, m_value + amount); break;
            case Qt::Key_Down: m_value = qMax(0.0, m_value - amount); break;
            case Qt::Key_PageUp: m_hue = std::fmod(m_hue + amount, 1.0); break;
            case Qt::Key_PageDown: m_hue = std::fmod(m_hue + 1 - amount, 1.0); break;
            default: QWidget::keyPressEvent(event); return;
        }
        publish(true);
    }

private:
    static int hueWidth(int width) { return qBound(14, width / 10, 24); }
    static int squareWidth(int width) { return qMax(1, width - hueWidth(width) - 16); }

    QRectF saturationField() const
    {
        return { 1, 1, qreal(squareWidth(width())), qreal(height() - 2) };
    }

    QRectF hueStrip() const
    {
        const QRectF square = saturationField();
        return { square.right() + 8, square.top(), qreal(hueWidth(width())), square.height() };
    }

    void updateFromPoint(const QPointF& position, bool commit)
    {
        const QRectF area = m_part == Hue ? hueStrip() : saturationField();
        const qreal y = qBound(0.0, (position.y() - area.top()) / area.height(), 1.0);
        if (m_part == Hue) {
            m_hue = qMin(0.999999, 1 - y);
        } else {
            m_saturation = qBound(0.0, (position.x() - area.left()) / area.width(), 1.0);
            m_value = 1 - y;
        }
        publish(commit);
    }

    void publish(bool commit)
    {
        update();
        edited(QColor::fromHsvF(m_hue, m_saturation, m_value, m_alpha).toRgb(), commit);
    }

    enum Part { None, Square, Hue };
    Part m_part = None;
    double m_hue = 0;
    double m_saturation = 1;
    double m_value = 1;
    double m_alpha = 1;
};

class PresetList : public QListWidget
{
public:
    PresetList(bool reorder, QWidget* parent)
      : QListWidget(parent)
      , m_reorder(reorder)
    {
        setObjectName(QStringLiteral("colorPresets"));
        setAccessibleName(ColorPickerWidget::tr("Presets"));
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setLayoutDirection(Qt::LeftToRight);
        setWrapping(true);
        setMovement(QListView::Static);
        setGridSize(QSize(26, 26));
        setResizeMode(QListView::Adjust);
        setUniformItemSizes(true);
        setFixedHeight(gridSize().height());
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setItemDelegate(new SwatchDelegate(this));
    }

    std::function<void(int, int, int)> moved;
    std::function<void(QColor)> removeRequested;

    bool canEditPreset(int row) const
    {
        return row >= ColorPickerWidget::getDefaultSmallColorPalette().size() &&
               row < count();
    }

    void updateVisibleRows()
    {
        if (m_dragging) {
            resetDrag();
            m_cancelled = true;
        }
        updateGridGeometry();
    }

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ShortcutOverride) {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Delete && key->modifiers() == Qt::NoModifier) {
                event->accept();
                return true;
            }
        }
        return QListWidget::event(event);
    }

    bool viewportEvent(QEvent* event) override
    {
        const bool handled = QListWidget::viewportEvent(event);
        if (event->type() == QEvent::Resize) {
            updateGridGeometry();
        }
        return handled;
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        const int row = event->reason() == QContextMenuEvent::Keyboard
                          ? currentRow()
                          : indexAt(event->pos()).row();
        if (canEditPreset(row)) {
            const QColor color = item(row)->data(Qt::UserRole).value<QColor>();
            auto* menu = new QMenu(this);
            auto* remove = menu->addAction(ColorPickerWidget::tr("Delete preset"));
            connect(remove, &QAction::triggered, this, [this, color] {
                removeRequested(color);
            });
            connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
            const QPoint position = event->reason() == QContextMenuEvent::Keyboard
                                      ? viewport()->mapToGlobal(
                                          visualItemRect(item(row)).bottomLeft())
                                      : event->globalPos();
            menu->popup(position);
        }
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        QListWidget::mousePressEvent(event);
        if (m_reorder && event->button() == Qt::LeftButton) {
            const auto index = indexAt(event->position().toPoint());
            m_source = canEditPreset(index.row()) ? index : QModelIndex();
            m_pressPosition = event->position().toPoint();
            m_dragging = false;
            m_cancelled = false;
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!m_source.isValid() || !event->buttons().testFlag(Qt::LeftButton)) {
            QListWidget::mouseMoveEvent(event);
            return;
        }
        const QPoint position = event->position().toPoint();
        if (!m_dragging &&
            (position - m_pressPosition).manhattanLength() < QApplication::startDragDistance()) {
            return;
        }
        m_dragging = true;
        viewport()->setCursor(Qt::ClosedHandCursor);
        updateDropTarget(position);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && (m_dragging || m_cancelled)) {
            if (m_dragging) {
                updateDropTarget(event->position().toPoint());
            }
            const int source = m_source.row();
            const int target = m_target;
            const int zone = m_zone;
            resetDrag();
            m_cancelled = false;
            if (source >= 0 && target >= 0) {
                moved(source, target, zone);
            }
            event->accept();
            return;
        }
        resetDrag();
        QListWidget::mouseReleaseEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        clearDropTarget();
        QListWidget::leaveEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        QListWidget::paintEvent(event);
        if (m_target < 0) {
            return;
        }
        QPainter painter(viewport());
        const QRect area = visualRect(model()->index(m_target, 0));
        if (m_zone == 0) {
            painter.setPen(QPen(palette().highlight().color(), 2));
            painter.drawRoundedRect(area.adjusted(1, 1, -1, -1), 5, 5);
        } else {
            painter.setPen(QPen(QColor("#45d590"), 2));
            const int boundary = m_zone < 0 ? area.left() : area.right() + 1;
            const int x = qBound(1, boundary, viewport()->width() - 1);
            painter.drawLine(x, area.top() + 2, x, area.bottom() - 2);
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (m_dragging && event->key() == Qt::Key_Escape) {
            resetDrag();
            m_cancelled = true;
            return;
        }
        if (event->key() == Qt::Key_Delete && event->modifiers() == Qt::NoModifier) {
            if (canEditPreset(currentRow())) {
                removeRequested(currentItem()->data(Qt::UserRole).value<QColor>());
            }
            event->accept();
            return;
        }
        if (m_reorder && event->modifiers() == Qt::AltModifier &&
            (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) {
            const int direction = event->key() == Qt::Key_Left ? -1 : 1;
            const int row = currentRow();
            if (canEditPreset(row) && canEditPreset(row + direction)) {
                moved(row, row + direction, direction);
            }
            return;
        }
        QListWidget::keyPressEvent(event);
    }

private:
    void updateGridGeometry()
    {
        const int rows = (count() + columns - 1) / columns;
        const bool scrolls = rows > visibleRows;
        const int scrollWidth = scrolls ? verticalScrollBar()->sizeHint().width() : 0;
        const int availableWidth = contentsRect().width() - scrollWidth;
        const int cellSize = qMax(1, (availableWidth - 1) / columns);
        const QSize cell(cellSize, cellSize);
        if (gridSize() != cell) {
            setGridSize(cell);
        }

        // Keep one trailing pixel for QListView wrapping, then center the seven cells.
        const int spare = qMax(0, availableWidth - columns * cellSize);
        const int left = spare / 2;
        const QMargins margins(left, 0, qMax(0, spare - left - 1), 0);
        if (viewportMargins() != margins) {
            setViewportMargins(margins);
        }
        setVerticalScrollBarPolicy(scrolls ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);

        const int height = qBound(1, rows, visibleRows) * cellSize + 2 * frameWidth();
        if (maximumHeight() != height) {
            setFixedHeight(height);
        }
    }

    void updateDropTarget(const QPoint& position)
    {
        clearDropTarget();
        const QModelIndex index = viewport()->rect().contains(position)
                                    ? indexAt(position)
                                    : QModelIndex();
        if (!canEditPreset(index.row()) || index == m_source) {
            return;
        }
        const QRect area = visualRect(index);
        const qreal fraction = qreal(position.x() - area.left()) / area.width();
        m_target = index.row();
        m_zone = fraction < 0.2 ? -1 : fraction >= 0.8 ? 1 : 0;
        viewport()->update();
    }

    void resetDrag()
    {
        m_source = QPersistentModelIndex();
        m_dragging = false;
        viewport()->unsetCursor();
        clearDropTarget();
    }

    void clearDropTarget()
    {
        if (m_target != -1) {
            m_target = -1;
            viewport()->update();
        }
    }

    static constexpr int columns = 7;
    static constexpr int visibleRows = 2;
    bool m_reorder;
    bool m_dragging = false;
    bool m_cancelled = false;
    QPoint m_pressPosition;
    QPersistentModelIndex m_source;
    int m_target = -1;
    int m_zone = 0;
};

ColorPickerWidget::ColorPickerWidget(QWidget* parent, bool managePresets)
  : QWidget(parent)
  , m_plane(new ColorPlane(this))
  , m_presets(new PresetList(managePresets, this))
  , m_chip(new QLabel(this))
  , m_hex(new QLineEdit(this))
  , m_grab(new QPushButton(QIcon(PathInfo::whiteIconPath() + "colorize.svg"),
                           tr("Grab Color"), this))
  , m_cycle(new QPushButton(tr("Cycle"), this))
  , m_add(new QPushButton(tr("+ Add"), this))
  , m_status(new QLabel(this))
  , m_color(ConfigHandler().drawColor())
{
    setObjectName(QStringLiteral("sharedColorPicker"));
    setAttribute(Qt::WA_StyledBackground);
    setAccent(ConfigHandler().uiColor());
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(11, 10, 11, 10);
    layout->setSpacing(0);

    auto* row = new QHBoxLayout();
    row->setSpacing(8);
    m_chip->setFixedSize(30, 30);
    m_hex->setObjectName(QStringLiteral("captureHexInput"));
    m_hex->setAccessibleName(tr("Hex color"));
    m_hex->setMinimumWidth(0);
    m_hex->setFixedHeight(30);
    m_hex->installEventFilter(this);
    m_grab->setObjectName(QStringLiteral("grabPickerColor"));
    m_grab->setAccessibleName(tr("Grab Color"));
    m_grab->setToolTip(tr("Grab Color"));
    m_grab->setIconSize(QSize(16, 16));
    m_grab->setFixedHeight(30);
    row->addWidget(m_chip);
    row->addWidget(m_hex, 1);
    row->addWidget(m_grab);
    layout->addLayout(row);
    layout->addSpacing(10);
    layout->addWidget(m_plane);
    layout->addSpacing(11);

    auto* divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("presetDivider"));
    divider->setFixedHeight(1);
    layout->addWidget(divider);
    layout->addSpacing(8);

    auto* header = new QHBoxLayout();
    header->setSpacing(4);
    auto* title = new QLabel(tr("Presets"), this);
    title->setObjectName(QStringLiteral("presetTitle"));
    m_cycle->setObjectName(QStringLiteral("cyclePresetColors"));
    m_cycle->setCheckable(true);
    m_cycle->setToolTip(tr("Use the next preset color after each drawing"));
    m_add->setObjectName(QStringLiteral("addColorPreset"));
    m_add->setAccessibleName(tr("Add current color to presets"));
    m_add->setToolTip(m_add->accessibleName());
    header->addWidget(title);
    header->addWidget(m_cycle);
    header->addStretch();
    header->addWidget(m_add);
    layout->addLayout(header);
    layout->addSpacing(5);
    layout->addWidget(m_presets);

    setTabOrder(m_hex, m_grab);
    setTabOrder(m_grab, m_plane);
    setTabOrder(m_plane, m_cycle);
    setTabOrder(m_cycle, m_add);
    setTabOrder(m_add, m_presets);

    if (managePresets) {
        auto* actions = new QHBoxLayout();
        m_replace = new QPushButton(tr("Replace preset"), this);
        m_delete = new QPushButton(tr("Delete preset"), this);
        actions->addWidget(m_replace);
        actions->addWidget(m_delete);
        layout->addSpacing(8);
        layout->addLayout(actions);
        connect(m_replace, &QPushButton::clicked, this, &ColorPickerWidget::replacePreset);
        connect(m_delete, &QPushButton::clicked, this, [this] {
            deletePreset(m_presetToEdit);
        });
        m_presets->setToolTip(tr("Drag presets to reorder, or use Alt with an arrow key."));
    }
    m_status->setObjectName(QStringLiteral("pickerStatus"));
    m_status->setWordWrap(true);
    m_status->hide();
    layout->addWidget(m_status);

    m_plane->edited = [this](const QColor& color, bool commit) {
        if (commit) {
            applyColor(color);
        } else {
            setColor(color);
            emit colorPreviewed(m_color);
        }
    };
    connect(m_grab, &QPushButton::clicked, this, &ColorPickerWidget::grabRequested);
    connect(m_add, &QPushButton::clicked, this, &ColorPickerWidget::addPreset);
    connect(m_hex, &QLineEdit::editingFinished, this, &ColorPickerWidget::commitHex);
    connect(m_hex, &QLineEdit::textEdited, this, &ColorPickerWidget::updatePresetActions);
    connect(m_presets, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) { selectPreset(m_presets->row(item)); });
    connect(m_presets, &QListWidget::itemActivated, this,
            [this](QListWidgetItem* item) { selectPreset(m_presets->row(item)); });
    m_presets->moved = [this](int source, int target, int zone) {
        movePreset(source, target, zone);
    };
    m_presets->removeRequested = [this](QColor color) { deletePreset(color); };
    auto* config = ConfigHandler::getInstance();
    connect(m_cycle, &QPushButton::toggled, config, &ConfigHandler::setCyclePresetColors);
    connect(config, &ConfigHandler::fileChanged, this, &ColorPickerWidget::refreshPresets);
    connect(config, &ConfigHandler::fileChanged, this, &ColorPickerWidget::refreshPresetCycle);
    connect(config, &ConfigHandler::userColorsChanged, this, &ColorPickerWidget::refreshPresets);
    connect(config, &ConfigHandler::cyclePresetColorsChanged,
            this, &ColorPickerWidget::refreshPresetCycle);
    refreshPresets();
    refreshPresetCycle();
    refreshColor();
}

void ColorPickerWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const QString label = tr("Grab Color");
    const int colorWidth = m_hex->fontMetrics().horizontalAdvance(QStringLiteral("#FFFFFF"));
    const int labelWidth = m_grab->fontMetrics().horizontalAdvance(label);
    const bool compact = width() < 114 + colorWidth + labelWidth;
    m_chip->setFixedSize(width() < 162 ? QSize(20, 20) : QSize(30, 30));
    m_grab->setText(compact ? QString() : label);
    m_add->setText(width() < 162 ? QStringLiteral("+") : tr("+ Add"));
}

void ColorPickerWidget::setAccent(const QColor& color)
{
    if (m_accent == color) {
        return;
    }
    m_accent = color;
    QPalette themed = palette();
    themed.setColor(QPalette::Highlight, color.lighter(145));
    setPalette(themed);
    QFile style(QStringLiteral(":/colorpicker.qss"));
    if (style.open(QIODevice::ReadOnly)) {
        setStyleSheet(QString::fromUtf8(style.readAll())
                        .replace(QStringLiteral("@accent@"), themed.highlight().color().name()));
    }
}

bool ColorPickerWidget::eventFilter(QObject* object, QEvent* event)
{
    if (object == m_hex && event->type() == QEvent::ShortcutOverride &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        m_hex->setText(colorName(m_color));
        m_hex->clearFocus();
        updatePresetActions();
        event->accept();
        return true;
    }
    return QWidget::eventFilter(object, event);
}

void ColorPickerWidget::setColor(const QColor& color)
{
    if (color.isValid()) {
        m_color = color.toRgb();
        m_status->hide();
        refreshColor();
    }
}

void ColorPickerWidget::refreshColor()
{
    m_plane->setColor(m_color);
    const QString name = colorName(m_color);
    m_hex->setText(name);
    m_chip->setStyleSheet(QStringLiteral("background: rgba(%1, %2, %3, %4); "
                                       "border: 1px solid #858996; border-radius: 6px;")
                           .arg(m_color.red()).arg(m_color.green())
                           .arg(m_color.blue()).arg(m_color.alpha()));
    updatePresetActions();
}

void ColorPickerWidget::applyColor(const QColor& color)
{
    if (color.isValid()) {
        setColor(color);
        emit colorSelected(m_color);
    }
}

bool ColorPickerWidget::commitHex()
{
    const QColor color(m_hex->text().trimmed());
    if (!color.isValid()) {
        refreshColor();
        return false;
    }
    if (color.toRgb() != m_color) {
        applyColor(color);
    } else {
        refreshColor();
    }
    return true;
}

void ColorPickerWidget::refreshPresets()
{
    const auto colors = ConfigHandler().userColors();
    if (colors != m_colors) {
        m_colors = colors;
        const int scroll = m_presets->verticalScrollBar()->value();
        m_presets->clear();
        for (const QColor& color : colors) {
            auto* item = new QListWidgetItem(colorName(color), m_presets);
            item->setData(Qt::UserRole, color);
            item->setToolTip(colorName(color));
        }
        m_presets->updateVisibleRows();
        m_presets->verticalScrollBar()->setValue(scroll);
    }
    updatePresetActions();
}

void ColorPickerWidget::updatePresetActions()
{
    const QColor rowColor = m_replace && m_presetToEdit.isValid() ? m_presetToEdit : m_color;
    const int index = m_colors.indexOf(rowColor);
    if (m_presets->currentRow() != index) {
        const QSignalBlocker block(m_presets);
        m_presets->setCurrentRow(index);
    }
    const QColor proposed(m_hex->text().trimmed());
    const bool available = proposed.isValid() && !m_colors.contains(proposed.toRgb());
    m_add->setEnabled(available);
    if (m_replace) {
        const bool editable = m_presetToEdit.isValid() && m_presets->canEditPreset(index);
        m_replace->setEnabled(editable && available);
        m_delete->setEnabled(editable);
    }
}

void ColorPickerWidget::refreshPresetCycle()
{
    const QSignalBlocker blocker(m_cycle);
    m_cycle->setChecked(ConfigHandler::getInstance()->cyclePresetColors());
}

void ColorPickerWidget::selectPreset(int row)
{
    if (row >= 0 && row < m_colors.size()) {
        if (m_replace) {
            m_presetToEdit = m_colors.at(row);
        }
        applyColor(m_colors.at(row));
    }
}

void ColorPickerWidget::addPreset()
{
    if (!commitHex()) {
        return;
    }
    const QColor color = m_color;
    const bool saved = ConfigHandler::getInstance()->editUserColors(
      [color](QVector<QColor>& colors) {
          if (!colors.contains(color)) {
              colors.append(color);
          }
          return true;
      });
    if (saved) {
        m_presetToEdit = color;
        refreshPresets();
        m_presets->scrollToItem(m_presets->currentItem());
    } else {
        m_status->setText(tr("Could not save presets."));
        m_status->show();
    }
}

void ColorPickerWidget::replacePreset()
{
    if (getDefaultSmallColorPalette().contains(m_presetToEdit) || !commitHex()) {
        return;
    }
    const QColor previous = m_presetToEdit;
    const QColor next = m_color;
    if (ConfigHandler::getInstance()->editUserColors([previous, next](QVector<QColor>& colors) {
        const int index = colors.indexOf(previous);
        if (index < 0 || colors.contains(next)) {
            return false;
        }
        colors[index] = next;
        return true;
    })) {
        m_presetToEdit = next;
        refreshPresets();
    }
}

void ColorPickerWidget::deletePreset(QColor color)
{
    if (getDefaultSmallColorPalette().contains(color)) {
        return;
    }
    if (ConfigHandler::getInstance()->editUserColors([color](QVector<QColor>& colors) {
        const int index = colors.indexOf(color);
        if (index < 0) {
            return false;
        }
        colors.removeAt(index);
        return true;
    })) {
        if (m_presetToEdit == color) {
            m_presetToEdit = {};
        }
        refreshPresets();
    }
}

void ColorPickerWidget::movePreset(int source, int target, int dropZone)
{
    if (!m_presets->canEditPreset(source) || !m_presets->canEditPreset(target) ||
        source == target) {
        return;
    }
    const QColor from = m_colors.at(source);
    const QColor to = m_colors.at(target);
    if (ConfigHandler::getInstance()->editUserColors([from, to, dropZone](QVector<QColor>& colors) {
        const int first = colors.indexOf(from);
        const int second = colors.indexOf(to);
        if (first < 0 || second < 0 || first == second) {
            return false;
        }
        if (dropZone == 0) {
            colors.swapItemsAt(first, second);
        } else {
            const int insertAt = second + (dropZone > 0 ? 1 : 0) - (first < second ? 1 : 0);
            colors.move(first, insertAt);
        }
        return true;
    })) {
        m_presetToEdit = from;
        applyColor(from);
        refreshPresets();
    }
}

void ColorPickerWidget::grabDesktopColor()
{
    if (m_grabbingDesktop || !window()->screen()) {
        return;
    }
    QScreen* screen = window()->screen();
    const auto displays = QGuiApplication::screens();
    const QRect geometry = screen->geometry();
    const QPointer<ColorPickerWidget> self(this);
    m_grabbingDesktop = true;
    bool ok = true;
    QPixmap frame = screen->grabWindow(0);
    if (frame.isNull()) {
        ScreenGrabber grabber;
        frame = grabber.grabEntireDesktop(ok, displays.indexOf(screen));
    }
    if (!self) {
        return;
    }
    if (!ok || frame.isNull()) {
        m_grabbingDesktop = false;
        m_status->setText(tr("Could not capture the screen for color sampling."));
        m_status->show();
        return;
    }

    auto* canvas = new QLabel(window(), Qt::Tool | Qt::FramelessWindowHint |
                                        Qt::WindowStaysOnTopHint);
    canvas->setAttribute(Qt::WA_DeleteOnClose);
    canvas->setMouseTracking(true);
    canvas->setScaledContents(true);
    canvas->setPixmap(frame);
    canvas->setGeometry(geometry);
    connect(canvas, &QObject::destroyed, this, [this] { m_grabbingDesktop = false; });
    auto* sampler = new ColorGrabWidget(frame, canvas);
    connect(sampler, &ColorGrabWidget::colorGrabbed, this, &ColorPickerWidget::applyColor);
    connect(sampler, &ColorGrabWidget::colorGrabbed, canvas, &QWidget::close);
    connect(sampler, &ColorGrabWidget::grabAborted, canvas, &QWidget::close);
    canvas->show();
    canvas->activateWindow();
    canvas->setFocus();
    sampler->startGrabbing();
}

const QVector<QColor>& ColorPickerWidget::getDefaultSmallColorPalette()
{
    static const QVector<QColor> palette = {
        Qt::red, QColor(255, 128, 0), Qt::yellow, Qt::green,
        Qt::cyan, Qt::blue, QColor(128, 0, 255)
    };
    return palette;
}

const QVector<QColor>& ColorPickerWidget::getDefaultLargeColorPalette()
{
    static const QVector<QColor> palette = {
        QColor(), Qt::white, Qt::red, Qt::green, Qt::blue, Qt::black,
        Qt::darkRed, Qt::darkGreen, Qt::darkBlue, Qt::darkGray, Qt::cyan,
        Qt::magenta, Qt::yellow, Qt::lightGray, Qt::darkCyan, Qt::darkMagenta, Qt::darkYellow
    };
    return palette;
}
