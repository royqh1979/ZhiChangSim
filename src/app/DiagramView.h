#pragma once

#include <QGraphicsView>
#include <core/Element.h>

class QFrame;

class DiagramView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit DiagramView(QGraphicsScene *scene, QWidget *parent = nullptr);

    void zoomIn();
    void zoomOut();
    void resetZoom();
    void fitAll();
    void fitSelection();
    double zoomFactor() const;
    void setZoomFactor(double factor);

signals:
    void fileOpenRequested(const QString &fileName);
    void modelElementDropRequested(qds::core::EntityId id, const QPointF &scenePosition);
    void viewportChanged();

protected:
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void zoomBy(double factor);
    void updateSelection(const QPoint &position);
    void finishSelection();
    void updateMouseCursor();

    bool m_panning = false;
    QPoint m_mousePosition;
    QPoint m_lastPanPosition;
    QFrame *m_selectionFrame = nullptr;
    QPoint m_selectionStart;
    QRect m_rubberBandRect;
    Qt::ItemSelectionOperation m_selectionOperation = Qt::ReplaceSelection;
    bool m_areaSelecting = false;
};
