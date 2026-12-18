#include "ModelPanel.h"

#include "DocumentController.h"

#include <QLineEdit>
#include <QAbstractItemView>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

namespace {

constexpr int categoryRankRole = Qt::UserRole + 1;
constexpr int macroNameRole = Qt::UserRole + 3;
constexpr int macroParametersRole = Qt::UserRole + 4;
constexpr int macroOutputsRole = Qt::UserRole + 5;
constexpr int assertionNameRole = Qt::UserRole + 6;
constexpr int elementKindRole = Qt::UserRole + 7;

bool draggableItem(const QTreeWidgetItem *item)
{
    if (!item || !item->parent() || item->data(0, Qt::UserRole).toULongLong() == 0)
        return false;
    const auto kind = static_cast<ElementKind>(item->data(0, elementKindRole).toInt());
    return kind == ElementKind::Stock || kind == ElementKind::Variable || kind == ElementKind::Lookup
        || kind == ElementKind::Data;
}

class ModelTreeWidget final : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;

    QStringList mimeTypes() const override
    {
        return {QString::fromLatin1(kModelElementMimeType)};
    }

    QMimeData *mimeData(const QList<QTreeWidgetItem *> items) const override
    {
        if (items.size() != 1 || !draggableItem(items.front()))
            return nullptr;
        auto *mime = new QMimeData;
        mime->setData(QString::fromLatin1(kModelElementMimeType),
            QByteArray::number(items.front()->data(0, Qt::UserRole).toULongLong()));
        mime->setText(items.front()->text(0));
        return mime;
    }

protected:
    void startDrag(Qt::DropActions supportedActions) override
    {
        if (draggableItem(currentItem()))
            QTreeWidget::startDrag(supportedActions);
    }
};

QString macroEntryKey(const MacroSignature &signature)
{
    return signature.nameKey + QStringLiteral("/%1/%2").arg(signature.parameterCount).arg(signature.outputCount);
}

} // namespace

ModelPanel::ModelPanel(DocumentController *controller, QWidget *parent, QAction *lockAction)
    : QWidget(parent)
    , m_controller(controller)
    , m_lockAction(lockAction)
    , m_filterEdit(new QLineEdit(this))
    , m_tree(new ModelTreeWidget(this))
{
    setObjectName(QStringLiteral("modelPanel"));
    m_filterEdit->setObjectName(QStringLiteral("modelFilter"));
    m_filterEdit->setPlaceholderText(tr("Search elements"));
    m_tree->setObjectName(QStringLiteral("modelTree"));
    m_tree->setHeaderLabel(tr("Model"));
    m_tree->setUniformRowHeights(true);
    m_tree->setSortingEnabled(false);
    m_tree->setDragEnabled(true);
    m_tree->setDragDropMode(QAbstractItemView::DragOnly);
    m_tree->setDefaultDropAction(Qt::CopyAction);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QWidget::customContextMenuRequested, this, &ModelPanel::showContextMenu);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(5);
    layout->addWidget(m_filterEdit);
    layout->addWidget(m_tree);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &ModelPanel::applyFilter);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item, QTreeWidgetItem *) {
        selectItem(item);
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        activateItem(item);
    });
    if (m_controller) {
        connect(m_controller, &DocumentController::documentChanged, this,
            [this](const ChangeNotification &notification) {
                if (notification.documentReset) {
                    m_tree->clear();
                    m_categories.clear();
                    m_entries.clear();
                    m_macroEntries.clear();
                    m_assertionEntries.clear();
                }
                refresh();
            });
        connect(m_controller, &DocumentController::activeViewChanged, this, &ModelPanel::refresh);
        connect(m_controller, &QObject::destroyed, this, &ModelPanel::refresh);
    }
    refresh();
}

QString ModelPanel::categoryName(Category category) const
{
    switch (category) {
    case Category::Stocks:
        return tr("Stocks");
    case Category::Variables:
        return tr("Variables");
    case Category::Flows:
        return tr("Flows");
    case Category::Lookups:
        return tr("Lookups");
    case Category::Data:
        return tr("Data");
    case Category::Macros:
        return tr("Macros");
    case Category::Assertions:
        return tr("Assertions");
    }
    return tr("Other");
}

QString ModelPanel::elementText(const DocumentElement &element) const
{
    if (const auto *model = dynamic_cast<const ModelElement *>(&element))
        return model->displayName();
    return tr("%1 %2").arg(static_cast<int>(element.kind())).arg(element.id());
}

void ModelPanel::selectItem(QTreeWidgetItem *item)
{
    if (!item || !(item->flags() & Qt::ItemIsSelectable))
        return;
    const qulonglong id = item->data(0, Qt::UserRole).toULongLong();
    if (id != 0)
        emit elementSelected(static_cast<EntityId>(id));
}

void ModelPanel::activateItem(QTreeWidgetItem *item)
{
    if (!item || !(item->flags() & Qt::ItemIsSelectable))
        return;
    if (item->parent() && static_cast<Category>(item->data(0, categoryRankRole).toInt()) == Category::Assertions) {
        emit assertionActivated(item->data(0, assertionNameRole).toString());
        return;
    }
    const qulonglong id = item->data(0, Qt::UserRole).toULongLong();
    if (id != 0) {
        const DocumentElement *element = m_controller ? m_controller->document().find(id) : nullptr;
        const bool projected = m_controller && m_controller->document().view(m_controller->activeViewId()).isProjected(id);
        if (element && element->kind() == ElementKind::Flow && !projected) {
            emit showFlowRequested(static_cast<EntityId>(id));
            return;
        }
        if (m_controller && !projected)
            emit addToViewRequested(static_cast<EntityId>(id));
        else
            emit elementActivated(static_cast<EntityId>(id));
    }
}

void ModelPanel::showContextMenu(const QPoint &position)
{
    QTreeWidgetItem *item = m_tree->itemAt(position);
    QMenu menu(this);
    const auto category = item ? static_cast<Category>(item->data(0, categoryRankRole).toInt()) : Category::Stocks;
    const bool categoryItem = item && !item->parent();
    if (!item || categoryItem) {
        QMenu *newMenu = menu.addMenu(tr("New"));
        newMenu->setObjectName(QStringLiteral("newDefinitionMenu"));
        const struct {
            QString text;
            ElementKind kind;
            const char *objectName;
        } definitions[] = {
            {tr("Stock"), ElementKind::Stock, "newStockAction"},
            {tr("Variable"), ElementKind::Variable, "newVariableAction"},
            {tr("Lookup"), ElementKind::Lookup, "newLookupAction"},
            {tr("Data"), ElementKind::Data, "newDataAction"}
        };
        for (const auto &definition : definitions) {
            QAction *action = newMenu->addAction(definition.text);
            action->setObjectName(QString::fromLatin1(definition.objectName));
            action->setEnabled(!m_lockAction || !m_lockAction->isChecked());
            connect(action, &QAction::triggered, this, [this, kind = definition.kind]() {
                emit newDefinitionRequested(kind);
            });
        }
        QAction *macro = newMenu->addAction(tr("Macro"));
        macro->setObjectName(QStringLiteral("newMacroAction"));
        macro->setEnabled(!m_lockAction || !m_lockAction->isChecked());
        connect(macro, &QAction::triggered, this, [this]() { emit macroActivated(MacroSignature {}); });
        QAction *assertion = newMenu->addAction(tr("Assertion"));
        assertion->setObjectName(QStringLiteral("newAssertionAction"));
        assertion->setEnabled(!m_lockAction || !m_lockAction->isChecked());
        connect(assertion, &QAction::triggered, this, [this]() { emit assertionActivated(QString()); });
    }
    const qulonglong id = item && !categoryItem ? item->data(0, Qt::UserRole).toULongLong() : 0;
    const bool isMacro = item && !categoryItem && category == Category::Macros;
    const bool isAssertion = item && !categoryItem && category == Category::Assertions;
    const QString assertionName = isAssertion ? item->data(0, assertionNameRole).toString() : QString();
    if (id != 0 && !isMacro && m_controller) {
        const bool projected = m_controller->document().view(m_controller->activeViewId()).isProjected(id);
        const bool flow = m_controller->document().find(id)->kind() == ElementKind::Flow;
        const bool locked = m_lockAction && m_lockAction->isChecked();
        QAction *projection = menu.addAction(projected ? tr("Remove from Current View")
            : flow ? tr("Show in Current View") : tr("Add to Current View"));
        projection->setObjectName(projected ? QStringLiteral("removeFromViewAction")
            : flow ? QStringLiteral("showFlowAction") : QStringLiteral("addToViewAction"));
        projection->setEnabled(!locked && (projected || m_controller->canCreateInActiveLayer()));
        connect(projection, &QAction::triggered, this, [this, id, projected, flow]() {
            if (projected)
                m_controller->removeProjections({static_cast<EntityId>(id)});
            else if (flow)
                emit showFlowRequested(static_cast<EntityId>(id));
            else
                emit addToViewRequested(static_cast<EntityId>(id));
        });
        menu.addSeparator();
    }
    if (id != 0 || isMacro || isAssertion) {
        QAction *edit = menu.addAction(tr("Edit..."));
        edit->setObjectName(QStringLiteral("editElementAction"));
        const MacroSignature signature {item->data(0, macroNameRole).toString(),
            item->data(0, macroParametersRole).toInt(), item->data(0, macroOutputsRole).toInt()};
        connect(edit, &QAction::triggered, this, [this, id, category, isMacro, isAssertion, assertionName, signature]() {
            if (isAssertion)
                emit assertionActivated(assertionName);
            else if (isMacro)
                emit macroActivated(signature);
            else if (category == Category::Lookups)
                emit lookupActivated(static_cast<EntityId>(id));
            else if (category == Category::Data)
                emit dataActivated(static_cast<EntityId>(id));
            else
                emit formulaEditorRequested(static_cast<EntityId>(id));
        });
        QAction *remove = menu.addAction(tr("Delete from Model..."));
        remove->setObjectName(QStringLiteral("deleteElementAction"));
        remove->setEnabled(!m_lockAction || !m_lockAction->isChecked());
        connect(remove, &QAction::triggered, this, [this, id, isMacro, isAssertion, assertionName, signature]() {
            if (!m_controller)
                return;
            const auto answer = QMessageBox::warning(this, tr("Delete from model"),
                tr("Delete this definition from the model and every view?"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes)
                return;
            if (isAssertion)
                m_controller->removeAssertion(assertionName);
            else if (isMacro)
                m_controller->removeMacro(signature);
            else
                m_controller->removeElements({static_cast<EntityId>(id)});
        });
    }
    if (m_lockAction) {
        if (!menu.isEmpty())
            menu.addSeparator();
        menu.addAction(m_lockAction);
    }
    if (!menu.isEmpty())
        menu.exec(m_tree->viewport()->mapToGlobal(position));
}

void ModelPanel::refresh()
{
    if (!m_controller) {
        m_entries.clear();
        m_macroEntries.clear();
        m_assertionEntries.clear();
        m_categories.clear();
        m_tree->clear();
        return;
    }
    const Category categories[] = {
        Category::Stocks, Category::Flows, Category::Variables, Category::Lookups, Category::Data, Category::Macros,
        Category::Assertions};
    m_tree->setUpdatesEnabled(false);
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (m_controller->document().find(it.key())) {
            ++it;
            continue;
        }
        delete it.value();
        it = m_entries.erase(it);
    }
    QSet<QString> macroKeys;
    for (const MacroDefinition &macro : m_controller->document().macros())
        macroKeys.insert(macroEntryKey(macro.signature()));
    for (auto it = m_macroEntries.begin(); it != m_macroEntries.end();) {
        if (macroKeys.contains(it.key())) {
            ++it;
            continue;
        }
        delete it.value();
        it = m_macroEntries.erase(it);
    }

    QSet<QString> assertionKeys;
    for (const ConditionalAssertion &assertion : m_controller->document().assertions())
        assertionKeys.insert(assertion.nameKey());
    for (auto it = m_assertionEntries.begin(); it != m_assertionEntries.end();) {
        if (assertionKeys.contains(it.key())) {
            ++it;
            continue;
        }
        delete it.value();
        it = m_assertionEntries.erase(it);
    }

    for (int categoryRank = 0; categoryRank < 7; ++categoryRank) {
        const Category categoryKind = categories[categoryRank];
        QVector<QPair<QString, EntityId>> entries;
        for (const DocumentElement &element : m_controller->document().elements()) {
            const bool matches = (categoryKind == Category::Stocks && element.kind() == ElementKind::Stock)
                || (categoryKind == Category::Variables && element.kind() == ElementKind::Variable)
                || (categoryKind == Category::Flows && element.kind() == ElementKind::Flow)
                || (categoryKind == Category::Lookups && element.kind() == ElementKind::Lookup)
                || (categoryKind == Category::Data && element.kind() == ElementKind::Data);
            if (matches)
                entries.push_back({elementText(element), element.id()});
        }
        std::sort(entries.begin(), entries.end(), [](const auto &left, const auto &right) {
            const int folded = QString::compare(left.first, right.first, Qt::CaseInsensitive);
            if (folded != 0)
                return folded < 0;
            const int exact = QString::compare(left.first, right.first, Qt::CaseSensitive);
            return exact != 0 ? exact < 0 : left.second < right.second;
        });
        QTreeWidgetItem *category = m_categories.value(categoryKind, nullptr);
        if (!category) {
            category = new QTreeWidgetItem;
            category->setFlags(Qt::ItemIsEnabled);
            category->setData(0, categoryRankRole, categoryRank);
            m_categories.insert(categoryKind, category);
            m_tree->addTopLevelItem(category);
        }
        const int entryCount = categoryKind == Category::Macros ? int(m_controller->document().macros().size())
            : categoryKind == Category::Assertions ? int(m_controller->document().assertions().size()) : entries.size();
        const QString title = tr("%1 (%2)").arg(categoryName(categoryKind)).arg(entryCount);
        if (category->text(0) != title)
            category->setText(0, title);
        for (int position = 0; position < entries.size(); ++position) {
            const auto &entry = entries[position];
            QTreeWidgetItem *item = m_entries.value(entry.second, nullptr);
            if (!item) {
                item = new QTreeWidgetItem;
                item->setData(0, Qt::UserRole, static_cast<qulonglong>(entry.second));
                m_entries.insert(entry.second, item);
            }
            item->setData(0, categoryRankRole, categoryRank);
            item->setData(0, elementKindRole, static_cast<int>(m_controller->document().find(entry.second)->kind()));
            if (item->text(0) != entry.first)
                item->setText(0, entry.first);
            if (item->parent() != category) {
                if (item->parent())
                    item->parent()->removeChild(item);
                category->insertChild(position, item);
            } else if (category->indexOfChild(item) != position) {
                category->removeChild(item);
                category->insertChild(position, item);
            }
        }
        if (categoryKind == Category::Macros) {
            int position = 0;
            for (const MacroDefinition &macro : m_controller->document().macros()) {
                const MacroSignature signature = macro.signature();
                const QString key = macroEntryKey(signature);
                QTreeWidgetItem *item = m_macroEntries.value(key, nullptr);
                if (!item) {
                    item = new QTreeWidgetItem;
                    m_macroEntries.insert(key, item);
                }
                const QString text = tr("%1 (%2/%3)").arg(macro.displayName()).arg(signature.parameterCount).arg(signature.outputCount);
                if (item->text(0) != text)
                    item->setText(0, text);
                item->setData(0, categoryRankRole, categoryRank);
                    item->setData(0, macroNameRole, signature.nameKey);
                item->setData(0, macroParametersRole, signature.parameterCount);
                item->setData(0, macroOutputsRole, signature.outputCount);
                if (item->parent() != category) {
                    if (item->parent())
                        item->parent()->removeChild(item);
                    category->insertChild(position, item);
                } else if (category->indexOfChild(item) != position) {
                    category->removeChild(item);
                    category->insertChild(position, item);
                }
                ++position;
            }
        }
        if (categoryKind == Category::Assertions) {
            int position = 0;
            for (const ConditionalAssertion &assertion : m_controller->document().assertions()) {
                QTreeWidgetItem *item = m_assertionEntries.value(assertion.nameKey(), nullptr);
                if (!item) {
                    item = new QTreeWidgetItem;
                    m_assertionEntries.insert(assertion.nameKey(), item);
                }
                if (item->text(0) != assertion.displayName())
                    item->setText(0, assertion.displayName());
                item->setData(0, categoryRankRole, categoryRank);
                item->setData(0, assertionNameRole, assertion.nameKey());
                if (item->parent() != category) {
                    if (item->parent())
                        item->parent()->removeChild(item);
                    category->insertChild(position, item);
                } else if (category->indexOfChild(item) != position) {
                    category->removeChild(item);
                    category->insertChild(position, item);
                }
                ++position;
            }
        }
    }
    m_tree->expandAll();
    applyFilter();
    m_tree->setUpdatesEnabled(true);
    m_tree->viewport()->update();
}

void ModelPanel::applyFilter()
{
    const QString filter = m_filterEdit->text().trimmed();
    for (int categoryIndex = 0; categoryIndex < m_tree->topLevelItemCount(); ++categoryIndex) {
        QTreeWidgetItem *category = m_tree->topLevelItem(categoryIndex);
        int visibleCount = 0;
        for (int itemIndex = 0; itemIndex < category->childCount(); ++itemIndex) {
            QTreeWidgetItem *item = category->child(itemIndex);
            const bool visible = filter.isEmpty() || item->text(0).contains(filter, Qt::CaseInsensitive);
            if (item->isHidden() == visible)
                item->setHidden(!visible);
            visibleCount += visible ? 1 : 0;
        }
        const bool hidden = category->childCount() == 0 || (!filter.isEmpty() && visibleCount == 0);
        if (category->isHidden() != hidden)
            category->setHidden(hidden);
    }
    if (QTreeWidgetItem *current = m_tree->currentItem()) {
        if (current->isHidden() || (current->parent() && current->parent()->isHidden()))
            m_tree->setCurrentItem(nullptr);
    }
}
