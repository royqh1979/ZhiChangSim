#include "SliderGroupItem.h"

#include "DocumentController.h"
#include "SliderGroupWidget.h"

#include <QComboBox>
#include <QContextMenuEvent>
#include <QGraphicsProxyWidget>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QMouseEvent>
#include <QSlider>

namespace {

bool isParameterInputWidget(QWidget *widget)
{
    if (qobject_cast<QSlider *>(widget))
        return true;
    for (QWidget *current = widget; current; current = current->parentWidget()) {
        if (qobject_cast<QComboBox *>(current))
            return true;
    }
    return false;
}

}

SliderGroupItem::SliderGroupItem(const qds::core::SliderGroupDefinition &group, DocumentController *controller,
    const QPointF &position, QGraphicsItem *parent)
    : CanvasWidgetItem(group.id(), QSizeF(group.data().width, group.data().height), QSizeF(200.0, 60.0),
        4.0, new SliderGroupWidget(controller), parent)
    , m_data(group.data())
    , m_widget(qobject_cast<SliderGroupWidget *>(m_proxy->widget()))
{
    m_widget->setDefinition(m_data);
    installDragForwarding();
    setPos(position);
    setZValue(10.0);
}

void SliderGroupItem::refresh(const qds::core::SliderGroupDefinition &group, const QPointF &position)
{
    m_data = group.data();
    m_widget->setDefinition(m_data);
    setCanvasSize(QSizeF(m_data.width, m_data.height));
    if (pos() != position)
        setPos(position);
    installDragForwarding();
    updateProxyGeometry();
    update();
}

void SliderGroupItem::commitResize(DocumentController *controller, const QPointF &position)
{
    if (!controller || !controller->canEditFromCanvas(id()))
        return;
    m_data.width = canvasSize().width();
    m_data.height = canvasSize().height();
    controller->resizeSliderGroup(id(), m_data, position);
}

void SliderGroupItem::setReadOnly(bool readOnly)
{
    m_widget->setReadOnly(readOnly);
}

void SliderGroupItem::installDragForwarding()
{
    const QList<QWidget *> widgets = m_widget->findChildren<QWidget *>();
    for (QWidget *widget : widgets) {
        if (isParameterInputWidget(widget))
            continue;
        widget->installEventFilter(this);
        widget->setCursor(Qt::OpenHandCursor);
    }
    m_widget->installEventFilter(this);
    m_widget->setCursor(Qt::OpenHandCursor);
}

void SliderGroupItem::forwardMouse(QMouseEvent *source)
{
    if (!scene() || scene()->views().isEmpty())
        return;
    QGraphicsView *view = scene()->views().front();
    const QPoint local = view->viewport()->mapFromGlobal(source->globalPos());
    const QPointF scenePosition = view->mapToScene(local);
    const QEvent::Type type = source->type();
    QGraphicsSceneMouseEvent event(type);
    event.setScenePos(scenePosition);
    event.setScreenPos(source->globalPos());
    event.setPos(mapFromScene(scenePosition));
    if (type == QEvent::MouseButtonPress)
        m_mousePressScenePosition = scenePosition;
    event.setLastScenePos(m_mousePressScenePosition);
    event.setLastPos(mapFromScene(m_mousePressScenePosition));
    event.setButton(source->button());
    event.setButtons(source->buttons());
    event.setModifiers(source->modifiers());
    if (type == QEvent::MouseButtonPress) {
        m_mousePressItemPosition = pos();
        scene()->clearSelection();
        setSelected(true);
        CanvasWidgetItem::mousePressEvent(&event);
    } else if (type == QEvent::MouseMove) {
        if (flags() & ItemIsMovable)
            setPos(m_mousePressItemPosition + scenePosition - m_mousePressScenePosition);
        event.accept();
    } else {
        CanvasWidgetItem::mouseReleaseEvent(&event);
    }
}

bool SliderGroupItem::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ContextMenu) {
        const auto *context = static_cast<QContextMenuEvent *>(event);
        forwardContextMenu(context->globalPos());
        return true;
    }
    const QEvent::Type type = event->type();
    if ((type == QEvent::MouseButtonPress || type == QEvent::MouseMove || type == QEvent::MouseButtonRelease)
        && !isParameterInputWidget(qobject_cast<QWidget *>(watched))) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton || mouse->buttons() & Qt::LeftButton) {
            forwardMouse(mouse);
            return true;
        }
    }
    return CanvasWidgetItem::eventFilter(watched, event);
}
