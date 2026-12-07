#include "CausalGraphView.h"

#include <QResizeEvent>
#include <QWheelEvent>

CausalGraphView::CausalGraphView(QWidget *parent)
    : QGraphicsView(parent)
{
    setRenderHint(QPainter::Antialiasing);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
}

void CausalGraphView::setFitToWindowEnabled(bool enabled)
{
    m_fitToWindow = enabled;
    if (enabled)
        fitToWindow();
}

void CausalGraphView::fitToWindow()
{
    m_fitToWindow = true;
    if (scene() && !scene()->sceneRect().isEmpty())
        fitInView(scene()->sceneRect(), Qt::KeepAspectRatio);
}

void CausalGraphView::wheelEvent(QWheelEvent *event)
{
    m_fitToWindow = false;
    const double factor = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
    scale(factor, factor);
    event->accept();
}

void CausalGraphView::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);
    if (m_fitToWindow)
        fitToWindow();
}
