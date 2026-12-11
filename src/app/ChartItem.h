#pragma once

#include "DiagramItems.h"
#include <core/Diagram.h>

class QGraphicsProxyWidget;
class CanvasChartWidget;

class ChartItem : public DiagramItem
{
    Q_OBJECT

public:
    enum { Type = UserType + 6 };

    ChartItem(const qds::core::ChartDefinition &chart, const qds::core::Document &document,
        const QPointF &position, QGraphicsItem *parent = nullptr);

    int type() const override { return Type; }
    qds::core::EntityId id() const override { return m_id; }
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    QRectF labelRect() const override { return titleRect(); }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    void refresh(const qds::core::ChartDefinition &chart, const qds::core::Document &document, const QPointF &position);
    CanvasChartWidget *widget() const { return m_widget; }
    QString title() const { return m_title; }
    QRectF titleRect() const;

signals:
    void resizeFinished(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data);

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;

private:
    QRectF bodyRect() const;
    QRectF resizeHandleRect() const;
    void updateProxyGeometry();
    void forwardContextMenu(const QPoint &globalPosition);

    qds::core::EntityId m_id;
    qds::core::ChartDefinition::Data m_data;
    QString m_title;
    CanvasChartWidget *m_widget;
    QGraphicsProxyWidget *m_proxy;
    bool m_resizing = false;
    QPointF m_resizeStart;
    QSizeF m_originalSize;
};
