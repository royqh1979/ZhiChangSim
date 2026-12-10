#pragma once

#include <core/Document.h>

#include <QHash>
#include <QPointer>
#include <QWidget>

class DocumentController;
class QAction;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QModelIndex;
class QPushButton;
class QToolButton;

class LayerPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LayerPanel(DocumentController *controller, QWidget *parent = nullptr, QAction *lockAction = nullptr);
    void refresh();

private:
    struct LayerRow {
        QWidget *widget = nullptr;
        QLabel *name = nullptr;
        QToolButton *visible = nullptr;
        QToolButton *selectable = nullptr;
        QToolButton *locked = nullptr;
    };

    qds::core::LayerId selectedLayerId() const;
    void createRow(qds::core::LayerId id, QListWidgetItem *item);
    void removeRowWidget(QListWidgetItem *item);
    void updateRow(qds::core::LayerId id, const qds::core::LayerData &layer);
    void stateClicked(qds::core::LayerId id);
    void addLayer();
    void renameSelected();
    void deleteSelected();
    void moveSelected(int delta);
    void updateButtons();
    void layerRowsMoved(const QModelIndex &, int, int, const QModelIndex &, int);

    QPointer<DocumentController> m_controller;
    QPointer<QAction> m_lockAction;
    QListWidget *m_list;
    QHash<qds::core::LayerId, LayerRow> m_entries;
    QToolButton *m_addButton;
    QToolButton *m_deleteButton;
    QToolButton *m_renameButton;
    QToolButton *m_upButton;
    QToolButton *m_downButton;
    bool m_refreshing = false;
};
