#pragma once

#include "DiagramItems.h"
#include <core/Diagram.h>

class QGraphicsProxyWidget;
class CanvasChartWidget;
class ChartItem;

class ChartResizeHandle : public QGraphicsObject
{
    Q_OBJECT

public:
    enum class Position {
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    enum { Type = UserType + 7 };

    ChartResizeHandle(Position position, ChartItem *parent);

    int type() const override { return Type; }
    Position position() const { return m_position; }
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;

private:
    Position m_position;
    ChartItem *m_chart;
};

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
    bool isResizing() const { return m_resizing; }
    void setResizeHandlesActive(bool active);
    bool ownsResizeHandle(const QGraphicsItem *item) const;
    ChartResizeHandle *resizeHandle(ChartResizeHandle::Position position) const;

signals:
    void resizeFinished(qds::core::EntityId id, const qds::core::ChartDefinition::Data &data,
        const QPointF &position);

private:
    friend class ChartResizeHandle;

    QRectF bodyRect() const;
    void updateProxyGeometry();
    void updateResizeHandlePositions();
    void forwardContextMenu(const QPoint &globalPosition);
    void beginResize(ChartResizeHandle::Position position, const QPointF &scenePosition);
    void updateResize(const QPointF &scenePosition);
    void finishResize();

    qds::core::EntityId m_id;
    qds::core::ChartDefinition::Data m_data;
    QString m_title;
    CanvasChartWidget *m_widget;
    QGraphicsProxyWidget *m_proxy;
    QVector<ChartResizeHandle *> m_resizeHandles;
    bool m_resizing = false;
    ChartResizeHandle::Position m_resizePosition = ChartResizeHandle::Position::TopLeft;
    QPointF m_resizeStartScene;
    QPointF m_originalPosition;
    QSizeF m_originalSize;
};
