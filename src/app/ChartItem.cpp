#include "ChartItem.h"

#include "CanvasChartWidget.h"
#include "DiagramPalette.h"

#include <QCoreApplication>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QPainter>

namespace {

QString chartTitle(const qds::core::ChartDefinition::Data &data, const qds::core::Document &document)
{
    if (!data.title.trimmed().isEmpty())
        return data.title;
    if (data.variableNameKey.isEmpty())
        return ChartItem::tr("Chart");
    const auto *element = dynamic_cast<const qds::core::ModelElement *>(document.findByNameKey(data.variableNameKey));
    return element ? element->displayName() : data.variableNameKey;
}

Qt::CursorShape resizeCursor(ChartResizeHandle::Position position)
{
    switch (position) {
    case ChartResizeHandle::Position::Left:
    case ChartResizeHandle::Position::Right:
        return Qt::SizeHorCursor;
    case ChartResizeHandle::Position::Top:
    case ChartResizeHandle::Position::Bottom:
        return Qt::SizeVerCursor;
    case ChartResizeHandle::Position::TopLeft:
    case ChartResizeHandle::Position::BottomRight:
        return Qt::SizeFDiagCursor;
    case ChartResizeHandle::Position::TopRight:
    case ChartResizeHandle::Position::BottomLeft:
        return Qt::SizeBDiagCursor;
    }
    return Qt::ArrowCursor;
}

}

ChartResizeHandle::ChartResizeHandle(Position position, ChartItem *parent)
    : QGraphicsObject(parent)
    , m_position(position)
    , m_chart(parent)
{
    setFlag(ItemIsSelectable, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(resizeCursor(position));
    setZValue(30.0);
    setVisible(false);
}

QRectF ChartResizeHandle::boundingRect() const
{
    return QRectF(-7.0, -7.0, 14.0, 14.0);
}

QPainterPath ChartResizeHandle::shape() const
{
    QPainterPath path;
    path.addRect(boundingRect());
    return path;
}

void ChartResizeHandle::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setPen(QPen(diagram_palette::SelectionColor, 1.0));
    painter->setBrush(Qt::white);
    painter->drawRect(QRectF(-4.0, -4.0, 8.0, 8.0));
}

void ChartResizeHandle::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_chart && (m_chart->flags() & ItemIsMovable)) {
        m_chart->beginResize(m_position, event->scenePos());
        event->accept();
        return;
    }
    event->ignore();
}

void ChartResizeHandle::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_chart && m_chart->isResizing()) {
        m_chart->updateResize(event->scenePos());
        event->accept();
        return;
    }
    event->ignore();
}

void ChartResizeHandle::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_chart && m_chart->isResizing()) {
        m_chart->finishResize();
        event->accept();
        return;
    }
    event->ignore();
}

ChartItem::ChartItem(const qds::core::ChartDefinition &chart, const qds::core::Document &document,
    const QPointF &position, QGraphicsItem *parent)
    : DiagramItem(parent)
    , m_id(chart.id())
    , m_data(chart.data())
    , m_title(chartTitle(m_data, document))
    , m_widget(new CanvasChartWidget)
    , m_proxy(new QGraphicsProxyWidget(this))
{
    m_widget->setDefinition(m_data);
    m_proxy->setWidget(m_widget);
    connect(m_widget, &CanvasChartWidget::contextMenuRequested, this, &ChartItem::forwardContextMenu);
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    setPos(position);
    setZValue(10.0);
    static const ChartResizeHandle::Position positions[] = {
        ChartResizeHandle::Position::TopLeft, ChartResizeHandle::Position::Top,
        ChartResizeHandle::Position::TopRight, ChartResizeHandle::Position::Right,
        ChartResizeHandle::Position::BottomRight, ChartResizeHandle::Position::Bottom,
        ChartResizeHandle::Position::BottomLeft, ChartResizeHandle::Position::Left};
    for (const ChartResizeHandle::Position handlePosition : positions)
        m_resizeHandles.push_back(new ChartResizeHandle(handlePosition, this));
    updateProxyGeometry();
}

QRectF ChartItem::bodyRect() const
{
    return QRectF(-m_data.width / 2.0, -m_data.height / 2.0, m_data.width, m_data.height);
}

QRectF ChartItem::boundingRect() const
{
    return bodyRect().adjusted(-4.0, -4.0, 4.0, 4.0);
}

QPainterPath ChartItem::shape() const
{
    QPainterPath path;
    path.addRect(bodyRect());
    return path;
}

QRectF ChartItem::titleRect() const
{
    return QRectF(bodyRect().left(), bodyRect().top(), bodyRect().width(), 28.0);
}

void ChartItem::updateProxyGeometry()
{
    const QRectF contents = bodyRect().adjusted(4.0, 32.0, -4.0, -4.0);
    m_proxy->setPos(contents.topLeft());
    m_proxy->resize(contents.size());
    updateResizeHandlePositions();
}

void ChartItem::updateResizeHandlePositions()
{
    const QRectF body = bodyRect();
    for (ChartResizeHandle *handle : m_resizeHandles) {
        switch (handle->position()) {
        case ChartResizeHandle::Position::TopLeft: handle->setPos(body.topLeft()); break;
        case ChartResizeHandle::Position::Top: handle->setPos(body.center().x(), body.top()); break;
        case ChartResizeHandle::Position::TopRight: handle->setPos(body.topRight()); break;
        case ChartResizeHandle::Position::Right: handle->setPos(body.right(), body.center().y()); break;
        case ChartResizeHandle::Position::BottomRight: handle->setPos(body.bottomRight()); break;
        case ChartResizeHandle::Position::Bottom: handle->setPos(body.center().x(), body.bottom()); break;
        case ChartResizeHandle::Position::BottomLeft: handle->setPos(body.bottomLeft()); break;
        case ChartResizeHandle::Position::Left: handle->setPos(body.left(), body.center().y()); break;
        }
    }
}

void ChartItem::setResizeHandlesActive(bool active)
{
    if (m_resizing)
        return;
    for (ChartResizeHandle *handle : m_resizeHandles)
        handle->setVisible(active && (flags() & ItemIsMovable));
}

bool ChartItem::ownsResizeHandle(const QGraphicsItem *item) const
{
    for (const ChartResizeHandle *handle : m_resizeHandles) {
        if (handle == item)
            return true;
    }
    return false;
}

ChartResizeHandle *ChartItem::resizeHandle(ChartResizeHandle::Position position) const
{
    for (ChartResizeHandle *handle : m_resizeHandles) {
        if (handle->position() == position)
            return handle;
    }
    return nullptr;
}

void ChartItem::forwardContextMenu(const QPoint &globalPosition)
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

void ChartItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setPen(outlinePen(diagram_palette::EntityOutlineColor, 1.0, 2.0));
    painter->setBrush(m_widget->palette().color(QPalette::Base));
    painter->drawRect(bodyRect());
    painter->setFont(labelFont());
    const QFontMetricsF metrics(painter->font());
    const QString elided = metrics.elidedText(m_title, Qt::ElideRight, qRound(titleRect().width() - 16.0));
    painter->drawText(titleRect().adjusted(8.0, 0.0, -8.0, 0.0), Qt::AlignCenter, elided);
}

void ChartItem::refresh(const qds::core::ChartDefinition &chart, const qds::core::Document &document,
    const QPointF &position)
{
    if (m_data.width != chart.data().width || m_data.height != chart.data().height)
        prepareGeometryChange();
    m_data = chart.data();
    m_title = chartTitle(m_data, document);
    m_widget->setDefinition(m_data);
    if (pos() != position)
        setPos(position);
    updateProxyGeometry();
    update();
}

void ChartItem::beginResize(ChartResizeHandle::Position position, const QPointF &scenePosition)
{
    if (!(flags() & ItemIsMovable))
        return;
    m_resizing = true;
    m_resizePosition = position;
    m_resizeStartScene = scenePosition;
    m_originalPosition = pos();
    m_originalSize = QSizeF(m_data.width, m_data.height);
}

void ChartItem::updateResize(const QPointF &scenePosition)
{
    if (!m_resizing)
        return;
    const QPointF delta = scenePosition - m_resizeStartScene;
    double left = m_originalPosition.x() - m_originalSize.width() / 2.0;
    double right = m_originalPosition.x() + m_originalSize.width() / 2.0;
    double top = m_originalPosition.y() - m_originalSize.height() / 2.0;
    double bottom = m_originalPosition.y() + m_originalSize.height() / 2.0;
    const bool resizeLeft = m_resizePosition == ChartResizeHandle::Position::TopLeft
        || m_resizePosition == ChartResizeHandle::Position::BottomLeft
        || m_resizePosition == ChartResizeHandle::Position::Left;
    const bool resizeRight = m_resizePosition == ChartResizeHandle::Position::TopRight
        || m_resizePosition == ChartResizeHandle::Position::BottomRight
        || m_resizePosition == ChartResizeHandle::Position::Right;
    const bool resizeTop = m_resizePosition == ChartResizeHandle::Position::TopLeft
        || m_resizePosition == ChartResizeHandle::Position::TopRight
        || m_resizePosition == ChartResizeHandle::Position::Top;
    const bool resizeBottom = m_resizePosition == ChartResizeHandle::Position::BottomLeft
        || m_resizePosition == ChartResizeHandle::Position::BottomRight
        || m_resizePosition == ChartResizeHandle::Position::Bottom;
    if (resizeLeft) {
        const double width = qMax(240.0, right - (left + delta.x()));
        left = right - width;
    } else if (resizeRight) {
        const double width = qMax(240.0, right + delta.x() - left);
        right = left + width;
    }
    if (resizeTop) {
        const double height = qMax(180.0, bottom - (top + delta.y()));
        top = bottom - height;
    } else if (resizeBottom) {
        const double height = qMax(180.0, bottom + delta.y() - top);
        bottom = top + height;
    }
    prepareGeometryChange();
    m_data.width = right - left;
    m_data.height = bottom - top;
    setPos(QPointF((left + right) / 2.0, (top + bottom) / 2.0));
    updateProxyGeometry();
    update();
}

void ChartItem::finishResize()
{
    if (!m_resizing)
        return;
    m_resizing = false;
    emit resizeFinished(m_id, m_data, pos());
    if (scene()) {
        scene()->clearSelection();
        setSelected(true);
    }
}
