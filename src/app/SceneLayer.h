#pragma once

#include <core/Diagram.h>

#include <QGraphicsItem>

class SceneLayer : public QGraphicsItem
{
public:
    explicit SceneLayer(qds::core::LayerId id = 0, QGraphicsItem *parent = nullptr)
        : QGraphicsItem(parent)
        , m_id(id)
    {
        setAcceptedMouseButtons(Qt::NoButton);
    }

    qds::core::LayerId id() const { return m_id; }
    void addChild(QGraphicsItem *item) { item->setParentItem(this); }

    QRectF boundingRect() const override { return {}; }
    void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override {}

private:
    qds::core::LayerId m_id = 0;
};
