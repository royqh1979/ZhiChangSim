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

QRectF ChartItem::resizeHandleRect() const
{
    return QRectF(bodyRect().right() - 14.0, bodyRect().bottom() - 14.0, 14.0, 14.0);
}

QRectF ChartItem::titleRect() const
{
    return QRectF(bodyRect().left(), bodyRect().top(), bodyRect().width(), 28.0);
}

void ChartItem::updateProxyGeometry()
{
    const QRectF contents = bodyRect().adjusted(4.0, 32.0, -14.0, -14.0);
    m_proxy->setPos(contents.topLeft());
    m_proxy->resize(contents.size());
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
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(bodyRect());
    painter->drawLine(titleRect().bottomLeft(), titleRect().bottomRight());
    painter->setFont(labelFont());
    const QFontMetricsF metrics(painter->font());
    const QString elided = metrics.elidedText(m_title, Qt::ElideRight, qRound(titleRect().width() - 16.0));
    painter->drawText(titleRect().adjusted(8.0, 0.0, -8.0, 0.0), Qt::AlignCenter, elided);
    if (isSelected()) {
        painter->setBrush(diagram_palette::SelectionColor);
        painter->drawRect(resizeHandleRect().adjusted(4.0, 4.0, -2.0, -2.0));
    }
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

void ChartItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && isSelected() && resizeHandleRect().contains(event->pos())
        && (flags() & ItemIsMovable)) {
        m_resizing = true;
        m_resizeStart = event->pos();
        m_originalSize = QSizeF(m_data.width, m_data.height);
        event->accept();
        return;
    }
    DiagramItem::mousePressEvent(event);
}

void ChartItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_resizing) {
        const QPointF delta = event->pos() - m_resizeStart;
        const double width = qMax(240.0, m_originalSize.width() + delta.x() * 2.0);
        const double height = qMax(180.0, m_originalSize.height() + delta.y() * 2.0);
        prepareGeometryChange();
        m_data.width = width;
        m_data.height = height;
        updateProxyGeometry();
        update();
        event->accept();
        return;
    }
    DiagramItem::mouseMoveEvent(event);
}

void ChartItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_resizing && event->button() == Qt::LeftButton) {
        m_resizing = false;
        emit resizeFinished(m_id, m_data);
        event->accept();
        return;
    }
    DiagramItem::mouseReleaseEvent(event);
}
