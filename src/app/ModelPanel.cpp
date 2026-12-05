#include "ModelPanel.h"

#include "DocumentController.h"

#include <QLineEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

namespace {

constexpr int categoryRankRole = Qt::UserRole + 1;
constexpr int actionRole = Qt::UserRole + 2;
constexpr int macroNameRole = Qt::UserRole + 3;
constexpr int macroParametersRole = Qt::UserRole + 4;
constexpr int macroOutputsRole = Qt::UserRole + 5;

QString macroEntryKey(const MacroSignature &signature)
{
    return signature.nameKey + QStringLiteral("/%1/%2").arg(signature.parameterCount).arg(signature.outputCount);
}

} // namespace

ModelPanel::ModelPanel(DocumentController *controller, QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
    , m_filterEdit(new QLineEdit(this))
    , m_tree(new QTreeWidget(this))
{
    setObjectName(QStringLiteral("modelPanel"));
    m_filterEdit->setObjectName(QStringLiteral("modelFilter"));
    m_filterEdit->setPlaceholderText(tr("Search elements"));
    m_tree->setObjectName(QStringLiteral("modelTree"));
    m_tree->setHeaderLabel(tr("Name"));
    m_tree->setUniformRowHeights(true);
    m_tree->setSortingEnabled(false);
    QVBoxLayout *layout = new QVBoxLayout(this);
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
        connect(m_controller, &DocumentController::documentChanged, this, &ModelPanel::refresh);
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
    const auto category = static_cast<Category>(item->data(0, categoryRankRole).toInt());
    const bool create = item->data(0, actionRole).toBool();
    const qulonglong id = item->data(0, Qt::UserRole).toULongLong();
    if (category == Category::Lookups)
        emit lookupActivated(create ? 0 : static_cast<EntityId>(id));
    else if (category == Category::Data)
        emit dataActivated(create ? 0 : static_cast<EntityId>(id));
    else if (category == Category::Macros) {
        const MacroSignature signature {item->data(0, macroNameRole).toString(),
            item->data(0, macroParametersRole).toInt(), item->data(0, macroOutputsRole).toInt()};
        emit macroActivated(signature);
    } else if (!create && id != 0) {
        emit elementActivated(static_cast<EntityId>(id));
    }
}

void ModelPanel::addDefinitionAction(Category category, QTreeWidgetItem *parent)
{
    QString text;
    if (category == Category::Lookups)
        text = tr("New Lookup...");
    else if (category == Category::Data)
        text = tr("New Data...");
    else if (category == Category::Macros)
        text = tr("New Macro...");
    else
        return;
    for (int index = 0; index < parent->childCount(); ++index) {
        QTreeWidgetItem *item = parent->child(index);
        if (item->data(0, actionRole).toBool()) {
            item->setText(0, text);
            item->setData(0, categoryRankRole, static_cast<int>(category));
            return;
        }
    }
    auto *item = new QTreeWidgetItem(parent);
    item->setText(0, text);
    item->setData(0, categoryRankRole, static_cast<int>(category));
    item->setData(0, actionRole, true);
}

void ModelPanel::refresh()
{
    if (!m_controller) {
        m_entries.clear();
        m_macroEntries.clear();
        m_categories.clear();
        m_tree->clear();
        return;
    }
    const Category categories[] = {
        Category::Stocks, Category::Variables, Category::Flows, Category::Lookups, Category::Data, Category::Macros};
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

    for (int categoryRank = 0; categoryRank < 6; ++categoryRank) {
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
        category->setHidden(false);
        const int entryCount = categoryKind == Category::Macros ? int(m_controller->document().macros().size()) : entries.size();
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
            item->setData(0, actionRole, false);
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
                item->setData(0, actionRole, false);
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
        addDefinitionAction(categoryKind, category);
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
        const bool hidden = !filter.isEmpty() && visibleCount == 0;
        if (category->isHidden() != hidden)
            category->setHidden(hidden);
    }
}
