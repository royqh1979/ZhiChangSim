#pragma once

#include <core/Document.h>

#include <QHash>
#include <QMap>
#include <QPointer>
#include <QWidget>

class DocumentController;
class QAction;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

constexpr char kModelElementMimeType[] = "application/x-qds-model-element-id";

class ModelPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ModelPanel(DocumentController *controller, QWidget *parent = nullptr, QAction *lockAction = nullptr);
    void refresh();
    void applyFilter();

signals:
    void elementSelected(qds::core::EntityId id);
    void elementActivated(qds::core::EntityId id);
    void addToViewRequested(qds::core::EntityId id);
    void formulaEditorRequested(qds::core::EntityId id);
    void lookupActivated(qds::core::EntityId id);
    void dataActivated(qds::core::EntityId id);
    void macroActivated(const qds::core::MacroSignature &signature);
    void assertionActivated(const QString &nameKey);
    void newDefinitionRequested(qds::core::ElementKind kind);
    void showFlowRequested(qds::core::EntityId id);

private:
    enum class Category {
        Stocks,
        Flows,
        Variables,
        Lookups,
        Data,
        Macros,
        Assertions
    };

    QString categoryName(Category category) const;
    QString elementText(const qds::core::DocumentElement &element) const;
    void selectItem(QTreeWidgetItem *item);
    void activateItem(QTreeWidgetItem *item);
    void showContextMenu(const QPoint &position);

    QPointer<DocumentController> m_controller;
    QPointer<QAction> m_lockAction;
    QLineEdit *m_filterEdit;
    QTreeWidget *m_tree;
    QMap<Category, QTreeWidgetItem *> m_categories;
    QHash<qds::core::EntityId, QTreeWidgetItem *> m_entries;
    QHash<QString, QTreeWidgetItem *> m_macroEntries;
    QHash<QString, QTreeWidgetItem *> m_assertionEntries;
};
