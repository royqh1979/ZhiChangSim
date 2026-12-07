#pragma once

#include <QGraphicsView>

class CausalGraphView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit CausalGraphView(QWidget *parent = nullptr);

    bool fitToWindowEnabled() const { return m_fitToWindow; }
    void setFitToWindowEnabled(bool enabled);
    void fitToWindow();

protected:
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    bool m_fitToWindow = true;
};
