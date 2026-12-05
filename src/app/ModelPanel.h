#pragma once

#include <core/Document.h>

#include <QHash>
#include <QMap>
#include <QPointer>
#include <QWidget>

class DocumentController;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

class ModelPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ModelPanel(DocumentController *controller, QWidget *parent = nullptr);
    void refresh();
    void applyFilter();

signals:
    void elementSelected(qds::core::EntityId id);
    void elementActivated(qds::core::EntityId id);
    void lookupActivated(qds::core::EntityId id);
    void dataActivated(qds::core::EntityId id);
    void macroActivated(const qds::core::MacroSignature &signature);

private:
    enum class Category {
        Stocks,
        Variables,
        Flows,
        Lookups,
        Data,
        Macros
    };

    QString categoryName(Category category) const;
    QString elementText(const qds::core::DocumentElement &element) const;
    void selectItem(QTreeWidgetItem *item);
    void activateItem(QTreeWidgetItem *item);
    void addDefinitionAction(Category category, QTreeWidgetItem *parent);

    QPointer<DocumentController> m_controller;
    QLineEdit *m_filterEdit;
    QTreeWidget *m_tree;
    QMap<Category, QTreeWidgetItem *> m_categories;
    QHash<qds::core::EntityId, QTreeWidgetItem *> m_entries;
    QHash<QString, QTreeWidgetItem *> m_macroEntries;
};
