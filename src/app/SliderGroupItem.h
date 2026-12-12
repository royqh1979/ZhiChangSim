#pragma once

#include "CanvasWidgetItem.h"
#include <core/Document.h>

class QMouseEvent;
class SliderGroupWidget;

class SliderGroupItem : public CanvasWidgetItem
{
    Q_OBJECT

public:
    enum { Type = UserType + 8 };

    SliderGroupItem(const qds::core::SliderGroupDefinition &group, DocumentController *controller,
        const QPointF &position, QGraphicsItem *parent = nullptr);

    int type() const override { return Type; }
    void refresh(const qds::core::SliderGroupDefinition &group, const QPointF &position);
    void commitResize(DocumentController *controller, const QPointF &position) override;
    SliderGroupWidget *widget() const { return m_widget; }
    void setReadOnly(bool readOnly);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void installDragForwarding();
    void forwardMouse(QMouseEvent *source);

    qds::core::SliderGroupDefinition::Data m_data;
    SliderGroupWidget *m_widget;
    QPointF m_mousePressScenePosition;
    QPointF m_mousePressItemPosition;
};
