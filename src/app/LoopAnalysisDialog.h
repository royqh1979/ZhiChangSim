#pragma once

#include <core/LoopAnalysis.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class DiagramScene;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;

class LoopAnalysisDialog : public QDialog
{
    Q_OBJECT

public:
    LoopAnalysisDialog(DocumentController *controller, qds::core::EntityId root,
        DiagramScene *canvas = nullptr, QWidget *parent = nullptr);
    void setCanvasMessage(const QString &message);

signals:
    void highlightRequested(const QVector<qds::core::LoopLink> &links);
    void loopSelectionRequested(const qds::core::ModelLoop &loop);
    void linkSelectionRequested(const qds::core::LoopLink &link);
    void highlightCleared();

private:
    void refreshLoops();

    QPointer<DocumentController> m_controller;
    QPointer<DiagramScene> m_canvas;
    QComboBox *m_source;
    QComboBox *m_scope;
    QSpinBox *m_loopLimit;
    QPushButton *m_refresh;
    QTreeWidget *m_loops;
    QLabel *m_status;
    QLabel *m_canvasStatus;
    qds::core::LoopAnalysisResult m_result;
};
