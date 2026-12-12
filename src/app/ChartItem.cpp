#include "ChartItem.h"

#include "CanvasChartWidget.h"
#include "DocumentController.h"

#include <QGraphicsProxyWidget>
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
    : CanvasWidgetItem(chart.id(), QSizeF(chart.data().width, chart.data().height), QSizeF(240.0, 180.0),
        32.0, new CanvasChartWidget, parent)
    , m_data(chart.data())
    , m_title(chartTitle(m_data, document))
    , m_widget(qobject_cast<CanvasChartWidget *>(m_proxy->widget()))
{
    m_widget->setDefinition(m_data);
    connect(m_widget, &CanvasChartWidget::contextMenuRequested, this, &ChartItem::forwardContextMenu);
    setPos(position);
    setZValue(10.0);
}

QRectF ChartItem::titleRect() const
{
    return QRectF(bodyRect().left(), bodyRect().top(), bodyRect().width(), 28.0);
}

void ChartItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    CanvasWidgetItem::paint(painter, option, widget);
    painter->setFont(labelFont());
    const QFontMetricsF metrics(painter->font());
    const QString elided = metrics.elidedText(m_title, Qt::ElideRight, qRound(titleRect().width() - 16.0));
    painter->drawText(titleRect().adjusted(8.0, 0.0, -8.0, 0.0), Qt::AlignCenter, elided);
}

void ChartItem::refresh(const qds::core::ChartDefinition &chart, const qds::core::Document &document,
    const QPointF &position)
{
    m_data = chart.data();
    m_title = chartTitle(m_data, document);
    m_widget->setDefinition(m_data);
    setCanvasSize(QSizeF(m_data.width, m_data.height));
    if (pos() != position)
        setPos(position);
    updateProxyGeometry();
    update();
}

void ChartItem::commitResize(DocumentController *controller, const QPointF &position)
{
    if (!controller || !controller->canEditFromCanvas(id()))
        return;
    m_data.width = canvasSize().width();
    m_data.height = canvasSize().height();
    controller->resizeChart(id(), m_data, position);
}
