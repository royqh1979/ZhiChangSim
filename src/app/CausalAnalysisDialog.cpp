#include "CausalAnalysisDialog.h"

#include "DocumentController.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

CausalAnalysisDialog::CausalAnalysisDialog(DocumentController *controller, Mode mode, EntityId root, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_root(root)
    , m_tabs(new QTabWidget(this))
    , m_causesTree(new QTreeWidget(this))
    , m_usesTree(new QTreeWidget(this))
    , m_source(new QComboBox(this))
    , m_target(new QComboBox(this))
    , m_chain(new QListWidget(this))
    , m_emptyChain(new QLabel(this))
{
    setObjectName(QStringLiteral("causalAnalysisDialog"));
    setWindowTitle(tr("Causal Analysis"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(640, 480);
    m_tabs->setObjectName(QStringLiteral("causalAnalysisTabs"));
    m_causesTree->setObjectName(QStringLiteral("causesTree"));
    m_usesTree->setObjectName(QStringLiteral("usesTree"));
    m_source->setObjectName(QStringLiteral("chainSource"));
    m_target->setObjectName(QStringLiteral("chainTarget"));
    m_chain->setObjectName(QStringLiteral("chainList"));
    m_emptyChain->setObjectName(QStringLiteral("emptyChainLabel"));
    for (QTreeWidget *tree : {m_causesTree, m_usesTree}) {
        tree->setHeaderLabels({tr("Variable")});
        tree->setUniformRowHeights(true);
        connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
            activateItem(item->data(0, Qt::UserRole).toULongLong());
        });
    }
    m_tabs->addTab(m_causesTree, tr("Causes"));
    m_tabs->addTab(m_usesTree, tr("Uses"));

    auto *chainPage = new QWidget(this);
    auto *endpoints = new QFormLayout;
    endpoints->addRow(tr("Source"), m_source);
    endpoints->addRow(tr("Target"), m_target);
    auto *chainLayout = new QVBoxLayout(chainPage);
    chainLayout->addLayout(endpoints);
    chainLayout->addWidget(m_chain, 1);
    m_emptyChain->setText(tr("No causal chain exists for the selected endpoints."));
    chainLayout->addWidget(m_emptyChain);
    m_tabs->addTab(chainPage, tr("Chain"));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_tabs);
    populateTree(m_causesTree, CausalDirection::Causes);
    populateTree(m_usesTree, CausalDirection::Uses);

    QVector<const ModelElement *> variables;
    for (const ModelElement &element : m_controller->document().model().elements())
        variables.push_back(&element);
    std::sort(variables.begin(), variables.end(), [](const ModelElement *left, const ModelElement *right) {
        return left->displayName() != right->displayName() ? left->displayName() < right->displayName() : left->id() < right->id();
    });
    for (const ModelElement *element : variables) {
        m_source->addItem(element->displayName(), static_cast<qulonglong>(element->id()));
        m_target->addItem(element->displayName(), static_cast<qulonglong>(element->id()));
    }
    const int rootIndex = m_source->findData(static_cast<qulonglong>(root));
    if (rootIndex >= 0)
        m_source->setCurrentIndex(rootIndex);
    if (m_target->count() > 1)
        m_target->setCurrentIndex(m_source->currentIndex() == 0 ? 1 : 0);
    connect(m_source, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CausalAnalysisDialog::refreshChain);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CausalAnalysisDialog::refreshChain);
    connect(m_chain, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        activateItem(item->data(Qt::UserRole).toULongLong());
    });
    refreshChain();
    m_tabs->setCurrentIndex(mode == Mode::Causes ? 0 : mode == Mode::Uses ? 1 : 2);
}

void CausalAnalysisDialog::populateTree(QTreeWidget *tree, CausalDirection direction)
{
    if (!m_controller)
        return;
    const CausalNode root = causalTree(m_controller->document(), m_root, direction);
    if (root.id == 0)
        return;
    const auto *element = static_cast<const ModelElement *>(m_controller->document().find(root.id));
    auto *rootItem = new QTreeWidgetItem(tree);
    rootItem->setText(0, element->displayName());
    rootItem->setData(0, Qt::UserRole, static_cast<qulonglong>(root.id));
    populateTreeItem(rootItem, root);
    tree->expandAll();
}

void CausalAnalysisDialog::populateTreeItem(QTreeWidgetItem *item, const CausalNode &node)
{
    for (const CausalNode &child : node.children) {
        auto *childItem = new QTreeWidgetItem(item);
        const auto *element = static_cast<const ModelElement *>(m_controller->document().find(child.id));
        childItem->setText(0, element->displayName() + (child.cycle ? tr(" (cycle)") : QString()));
        childItem->setData(0, Qt::UserRole, static_cast<qulonglong>(child.id));
        populateTreeItem(childItem, child);
    }
}

void CausalAnalysisDialog::refreshChain()
{
    if (!m_controller)
        return;
    m_chain->clear();
    const EntityId source = m_source->currentData().toULongLong();
    const EntityId target = m_target->currentData().toULongLong();
    const QVector<EntityId> path = causalChain(m_controller->document(), source, target);
    for (EntityId id : path) {
        const auto *element = static_cast<const ModelElement *>(m_controller->document().find(id));
        auto *item = new QListWidgetItem(element->displayName(), m_chain);
        item->setData(Qt::UserRole, static_cast<qulonglong>(id));
    }
    m_emptyChain->setVisible(path.isEmpty());
}

void CausalAnalysisDialog::activateItem(EntityId id)
{
    if (id != 0)
        emit entityActivated(id);
}
