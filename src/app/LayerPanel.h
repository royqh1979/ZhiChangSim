#pragma once

#include <core/Document.h>

#include <QPointer>
#include <QHash>
#include <QWidget>

class DocumentController;
class QAction;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

class LayerPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LayerPanel(DocumentController *controller, QWidget *parent = nullptr, QAction *lockAction = nullptr);
    void refresh();

private:
    qds::core::LayerId selectedLayerId() const;
    void addLayer();
    void renameSelected();
    void deleteSelected();
    void moveSelected(int delta);
    void updateButtons();
    void itemChanged(QTreeWidgetItem *item, int column);
    void activateSelected(QTreeWidgetItem *item);

    QPointer<DocumentController> m_controller;
    QPointer<QAction> m_lockAction;
    QTreeWidget *m_tree;
    QHash<qds::core::LayerId, QTreeWidgetItem *> m_entries;
    QPushButton *m_addButton;
    QPushButton *m_deleteButton;
    QPushButton *m_renameButton;
    QPushButton *m_upButton;
    QPushButton *m_downButton;
    bool m_refreshing = false;
};
