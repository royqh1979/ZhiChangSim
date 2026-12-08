#pragma once

#include <core/LoopAnalysis.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;

class LoopAnalysisDialog : public QDialog
{
    Q_OBJECT

public:
    LoopAnalysisDialog(DocumentController *controller, qds::core::EntityId root, QWidget *parent = nullptr);

signals:
    void entityActivated(qds::core::EntityId id);
    void loopActivated(const QVector<qds::core::EntityId> &path);

private:
    void refreshLoops();

    QPointer<DocumentController> m_controller;
    QComboBox *m_source;
    QComboBox *m_scope;
    QSpinBox *m_loopLimit;
    QPushButton *m_refresh;
    QTreeWidget *m_loops;
    QLabel *m_status;
    qds::core::LoopAnalysisResult m_result;
};
