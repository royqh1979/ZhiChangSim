#pragma once

#include <core/CausalAnalysis.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class QComboBox;
class QLabel;
class QListWidget;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

class CausalAnalysisDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Mode {
        Causes,
        Uses,
        Chain
    };

    CausalAnalysisDialog(DocumentController *controller, Mode mode, qds::core::EntityId root, QWidget *parent = nullptr);

signals:
    void entityActivated(qds::core::EntityId id);

private:
    void populateTree(QTreeWidget *tree, qds::core::CausalDirection direction);
    void populateTreeItem(QTreeWidgetItem *item, const qds::core::CausalNode &node);
    void refreshChain();
    void activateItem(qds::core::EntityId id);

    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_root;
    QTabWidget *m_tabs;
    QTreeWidget *m_causesTree;
    QTreeWidget *m_usesTree;
    QComboBox *m_source;
    QComboBox *m_target;
    QListWidget *m_chain;
    QLabel *m_emptyChain;
};
