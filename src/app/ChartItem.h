#pragma once

#include "CanvasWidgetItem.h"
#include <core/Diagram.h>

class CanvasChartWidget;
using ChartResizeHandle = CanvasResizeHandle;

class ChartItem : public CanvasWidgetItem
{
    Q_OBJECT

public:
    enum { Type = UserType + 6 };

    ChartItem(const qds::core::ChartDefinition &chart, const qds::core::Document &document,
        const QPointF &position, QGraphicsItem *parent = nullptr);

    int type() const override { return Type; }
    QRectF labelRect() const override { return titleRect(); }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    void refresh(const qds::core::ChartDefinition &chart, const qds::core::Document &document, const QPointF &position);
    CanvasChartWidget *widget() const { return m_widget; }
    QString title() const { return m_title; }
    QRectF titleRect() const;
    void commitResize(DocumentController *controller, const QPointF &position) override;

private:
    qds::core::ChartDefinition::Data m_data;
    QString m_title;
    CanvasChartWidget *m_widget;
};
