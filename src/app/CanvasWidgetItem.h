#pragma once

#include "DiagramItems.h"

class DocumentController;
class QGraphicsProxyWidget;
class CanvasWidgetItem;

class CanvasResizeHandle : public QGraphicsObject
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

    CanvasResizeHandle(Position position, CanvasWidgetItem *parent);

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
    CanvasWidgetItem *m_canvas;
};

class CanvasWidgetItem : public DiagramItem
{
    Q_OBJECT

public:
    CanvasWidgetItem(qds::core::EntityId id, const QSizeF &size, const QSizeF &minimumSize,
        double topMargin, QWidget *content, QGraphicsItem *parent = nullptr);

    qds::core::EntityId id() const override { return m_id; }
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    QSizeF canvasSize() const { return QSizeF(m_width, m_height); }
    void setCanvasSize(const QSizeF &size);
    bool isResizing() const { return m_resizing; }
    void setResizeHandlesActive(bool active);
    bool ownsResizeHandle(const QGraphicsItem *item) const;
    CanvasResizeHandle *resizeHandle(CanvasResizeHandle::Position position) const;
    virtual void commitResize(DocumentController *controller, const QPointF &position) = 0;

signals:
    void resizeFinished(CanvasWidgetItem *item, const QPointF &position);

protected:
    friend class CanvasResizeHandle;

    QRectF bodyRect() const;
    void updateProxyGeometry();
    void forwardContextMenu(const QPoint &globalPosition);
    void beginResize(CanvasResizeHandle::Position position, const QPointF &scenePosition);
    void updateResize(const QPointF &scenePosition);
    void finishResize();

    qds::core::EntityId m_id;
    QGraphicsProxyWidget *m_proxy;

private:
    void updateResizeHandlePositions();

    double m_width;
    double m_height;
    double m_minimumWidth;
    double m_minimumHeight;
    double m_topMargin;
    QVector<CanvasResizeHandle *> m_resizeHandles;
    bool m_resizing = false;
    CanvasResizeHandle::Position m_resizePosition = CanvasResizeHandle::Position::TopLeft;
    QPointF m_resizeStartScene;
    QPointF m_originalPosition;
    QSizeF m_originalSize;
};
