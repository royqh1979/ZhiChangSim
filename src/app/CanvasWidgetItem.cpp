#include "CanvasWidgetItem.h"

#include "DiagramPalette.h"

#include <QCoreApplication>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QPainter>

namespace {

Qt::CursorShape resizeCursor(CanvasResizeHandle::Position position)
{
    switch (position) {
    case CanvasResizeHandle::Position::Left:
    case CanvasResizeHandle::Position::Right:
        return Qt::SizeHorCursor;
    case CanvasResizeHandle::Position::Top:
    case CanvasResizeHandle::Position::Bottom:
        return Qt::SizeVerCursor;
    case CanvasResizeHandle::Position::TopLeft:
    case CanvasResizeHandle::Position::BottomRight:
        return Qt::SizeFDiagCursor;
    case CanvasResizeHandle::Position::TopRight:
    case CanvasResizeHandle::Position::BottomLeft:
        return Qt::SizeBDiagCursor;
    }
    return Qt::ArrowCursor;
}

}

CanvasResizeHandle::CanvasResizeHandle(Position position, CanvasWidgetItem *parent)
    : QGraphicsObject(parent)
    , m_position(position)
    , m_canvas(parent)
{
    setFlag(ItemIsSelectable, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(resizeCursor(position));
    setZValue(30.0);
    setVisible(false);
}

QRectF CanvasResizeHandle::boundingRect() const
{
    return QRectF(-7.0, -7.0, 14.0, 14.0);
}

QPainterPath CanvasResizeHandle::shape() const
{
    QPainterPath path;
    path.addRect(boundingRect());
    return path;
}

void CanvasResizeHandle::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setPen(QPen(diagram_palette::SelectionColor, 1.0));
    painter->setBrush(Qt::white);
    painter->drawRect(QRectF(-4.0, -4.0, 8.0, 8.0));
}

void CanvasResizeHandle::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_canvas && (m_canvas->flags() & ItemIsMovable)) {
        m_canvas->beginResize(m_position, event->scenePos());
        event->accept();
        return;
    }
    event->ignore();
}

void CanvasResizeHandle::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_canvas && m_canvas->isResizing()) {
        m_canvas->updateResize(event->scenePos());
        event->accept();
        return;
    }
    event->ignore();
}

void CanvasResizeHandle::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_canvas && m_canvas->isResizing()) {
        m_canvas->finishResize();
        event->accept();
        return;
    }
    event->ignore();
}

CanvasWidgetItem::CanvasWidgetItem(qds::core::EntityId id, const QSizeF &size, const QSizeF &minimumSize,
    double topMargin, QWidget *content, QGraphicsItem *parent)
    : DiagramItem(parent)
    , m_id(id)
    , m_proxy(new QGraphicsProxyWidget(this))
    , m_width(size.width())
    , m_height(size.height())
    , m_minimumWidth(minimumSize.width())
    , m_minimumHeight(minimumSize.height())
    , m_topMargin(topMargin)
{
    m_proxy->setWidget(content);
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    static const CanvasResizeHandle::Position positions[] = {
        CanvasResizeHandle::Position::TopLeft, CanvasResizeHandle::Position::Top,
        CanvasResizeHandle::Position::TopRight, CanvasResizeHandle::Position::Right,
        CanvasResizeHandle::Position::BottomRight, CanvasResizeHandle::Position::Bottom,
        CanvasResizeHandle::Position::BottomLeft, CanvasResizeHandle::Position::Left};
    for (const CanvasResizeHandle::Position handlePosition : positions)
        m_resizeHandles.push_back(new CanvasResizeHandle(handlePosition, this));
    updateProxyGeometry();
}

QRectF CanvasWidgetItem::bodyRect() const
{
    return QRectF(-m_width / 2.0, -m_height / 2.0, m_width, m_height);
}

QRectF CanvasWidgetItem::boundingRect() const
{
    return bodyRect().adjusted(-4.0, -4.0, 4.0, 4.0);
}

QPainterPath CanvasWidgetItem::shape() const
{
    QPainterPath path;
    path.addRect(bodyRect());
    return path;
}

void CanvasWidgetItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setPen(outlinePen(diagram_palette::EntityOutlineColor, 1.0, 2.0));
    painter->setBrush(m_proxy->widget()->palette().color(QPalette::Base));
    painter->drawRect(bodyRect());
}

void CanvasWidgetItem::setCanvasSize(const QSizeF &size)
{
    if (qFuzzyCompare(m_width, size.width()) && qFuzzyCompare(m_height, size.height()))
        return;
    prepareGeometryChange();
    m_width = size.width();
    m_height = size.height();
    updateProxyGeometry();
    update();
}

void CanvasWidgetItem::updateProxyGeometry()
{
    const QRectF contents = bodyRect().adjusted(4.0, m_topMargin, -4.0, -4.0);
    m_proxy->setPos(contents.topLeft());
    m_proxy->resize(contents.size());
    updateResizeHandlePositions();
}

void CanvasWidgetItem::updateResizeHandlePositions()
{
    const QRectF body = bodyRect();
    for (CanvasResizeHandle *handle : m_resizeHandles) {
        switch (handle->position()) {
        case CanvasResizeHandle::Position::TopLeft: handle->setPos(body.topLeft()); break;
        case CanvasResizeHandle::Position::Top: handle->setPos(body.center().x(), body.top()); break;
        case CanvasResizeHandle::Position::TopRight: handle->setPos(body.topRight()); break;
        case CanvasResizeHandle::Position::Right: handle->setPos(body.right(), body.center().y()); break;
        case CanvasResizeHandle::Position::BottomRight: handle->setPos(body.bottomRight()); break;
        case CanvasResizeHandle::Position::Bottom: handle->setPos(body.center().x(), body.bottom()); break;
        case CanvasResizeHandle::Position::BottomLeft: handle->setPos(body.bottomLeft()); break;
        case CanvasResizeHandle::Position::Left: handle->setPos(body.left(), body.center().y()); break;
        }
    }
}

void CanvasWidgetItem::setResizeHandlesActive(bool active)
{
    if (m_resizing)
        return;
    for (CanvasResizeHandle *handle : m_resizeHandles)
        handle->setVisible(active && (flags() & ItemIsMovable));
}

bool CanvasWidgetItem::ownsResizeHandle(const QGraphicsItem *item) const
{
    for (const CanvasResizeHandle *handle : m_resizeHandles) {
        if (handle == item)
            return true;
    }
    return false;
}

CanvasResizeHandle *CanvasWidgetItem::resizeHandle(CanvasResizeHandle::Position position) const
{
    for (CanvasResizeHandle *handle : m_resizeHandles) {
        if (handle->position() == position)
            return handle;
    }
    return nullptr;
}

void CanvasWidgetItem::forwardContextMenu(const QPoint &globalPosition)
{
    if (!scene() || scene()->views().isEmpty())
        return;
    QGraphicsView *view = scene()->views().front();
    const QPoint local = view->viewport()->mapFromGlobal(globalPosition);
    QGraphicsSceneContextMenuEvent event(QEvent::GraphicsSceneContextMenu);
    event.setReason(QGraphicsSceneContextMenuEvent::Mouse);
    event.setScenePos(view->mapToScene(local));
    event.setScreenPos(globalPosition);
    QCoreApplication::sendEvent(scene(), &event);
}

void CanvasWidgetItem::beginResize(CanvasResizeHandle::Position position, const QPointF &scenePosition)
{
    if (!(flags() & ItemIsMovable))
        return;
    m_resizing = true;
    m_resizePosition = position;
    m_resizeStartScene = scenePosition;
    m_originalPosition = pos();
    m_originalSize = canvasSize();
}

void CanvasWidgetItem::updateResize(const QPointF &scenePosition)
{
    if (!m_resizing)
        return;
    const QPointF delta = scenePosition - m_resizeStartScene;
    double left = m_originalPosition.x() - m_originalSize.width() / 2.0;
    double right = m_originalPosition.x() + m_originalSize.width() / 2.0;
    double top = m_originalPosition.y() - m_originalSize.height() / 2.0;
    double bottom = m_originalPosition.y() + m_originalSize.height() / 2.0;
    const bool resizeLeft = m_resizePosition == CanvasResizeHandle::Position::TopLeft
        || m_resizePosition == CanvasResizeHandle::Position::BottomLeft
        || m_resizePosition == CanvasResizeHandle::Position::Left;
    const bool resizeRight = m_resizePosition == CanvasResizeHandle::Position::TopRight
        || m_resizePosition == CanvasResizeHandle::Position::BottomRight
        || m_resizePosition == CanvasResizeHandle::Position::Right;
    const bool resizeTop = m_resizePosition == CanvasResizeHandle::Position::TopLeft
        || m_resizePosition == CanvasResizeHandle::Position::TopRight
        || m_resizePosition == CanvasResizeHandle::Position::Top;
    const bool resizeBottom = m_resizePosition == CanvasResizeHandle::Position::BottomLeft
        || m_resizePosition == CanvasResizeHandle::Position::BottomRight
        || m_resizePosition == CanvasResizeHandle::Position::Bottom;
    if (resizeLeft) {
        const double width = qMax(m_minimumWidth, right - (left + delta.x()));
        left = right - width;
    } else if (resizeRight) {
        const double width = qMax(m_minimumWidth, right + delta.x() - left);
        right = left + width;
    }
    if (resizeTop) {
        const double height = qMax(m_minimumHeight, bottom - (top + delta.y()));
        top = bottom - height;
    } else if (resizeBottom) {
        const double height = qMax(m_minimumHeight, bottom + delta.y() - top);
        bottom = top + height;
    }
    prepareGeometryChange();
    m_width = right - left;
    m_height = bottom - top;
    setPos(QPointF((left + right) / 2.0, (top + bottom) / 2.0));
    updateProxyGeometry();
    update();
}

void CanvasWidgetItem::finishResize()
{
    if (!m_resizing)
        return;
    m_resizing = false;
    emit resizeFinished(this, pos());
    if (scene()) {
        scene()->clearSelection();
        setSelected(true);
    }
}
