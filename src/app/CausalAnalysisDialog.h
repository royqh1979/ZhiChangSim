#pragma once

#include <core/CausalAnalysis.h>

#include <QDialog>
#include <QPointer>

class CausalGraphView;
class DocumentController;
class QGraphicsRectItem;
class QGraphicsScene;
class QSpinBox;

class CausalAnalysisDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Mode {
        Causes,
        Uses
    };

    CausalAnalysisDialog(DocumentController *controller, Mode mode, qds::core::EntityId root, QWidget *parent = nullptr);

    QImage graphImage() const;
    bool saveGraph(const QString &fileName) const;
    void copyGraph() const;
    void fitGraph();

signals:
    void entityActivated(qds::core::EntityId id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuildGraph();
    double treeHeight(const qds::core::CausalNode &node) const;
    double layoutTree(const qds::core::CausalNode &node, QGraphicsRectItem *parent,
        int direction, int depth, double top);
    QGraphicsRectItem *addNode(qds::core::EntityId id, const QPointF &center, bool cycle);
    void activateItem(qds::core::EntityId id);

    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_root;
    QGraphicsScene *m_graphScene;
    CausalGraphView *m_graphView;
    QSpinBox *m_causesDepth;
    QSpinBox *m_usesDepth;
};
