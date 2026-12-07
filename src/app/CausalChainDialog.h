#pragma once

#include <core/CausalAnalysis.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class QComboBox;
class QLabel;
class QSpinBox;
class QTreeWidget;

class CausalChainDialog : public QDialog
{
    Q_OBJECT

public:
    CausalChainDialog(DocumentController *controller, qds::core::EntityId root, QWidget *parent = nullptr);

signals:
    void entityActivated(qds::core::EntityId id);

private:
    void refreshChain();

    QPointer<DocumentController> m_controller;
    QComboBox *m_source;
    QComboBox *m_target;
    QSpinBox *m_chainLimit;
    QTreeWidget *m_chain;
    QLabel *m_emptyChain;
};
