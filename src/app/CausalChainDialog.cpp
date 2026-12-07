#include "CausalChainDialog.h"

#include "DocumentController.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

CausalChainDialog::CausalChainDialog(DocumentController *controller, EntityId root, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_source(new QComboBox(this))
    , m_target(new QComboBox(this))
    , m_chainLimit(new QSpinBox(this))
    , m_chain(new QTreeWidget(this))
    , m_emptyChain(new QLabel(this))
{
    setObjectName(QStringLiteral("causalChainDialog"));
    setWindowTitle(tr("Causal Chain"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(720, 560);
    m_source->setObjectName(QStringLiteral("chainSource"));
    m_target->setObjectName(QStringLiteral("chainTarget"));
    m_chainLimit->setObjectName(QStringLiteral("chainLimit"));
    m_chainLimit->setRange(1, 500);
    m_chainLimit->setValue(50);
    m_chain->setObjectName(QStringLiteral("chainList"));
    m_chain->setColumnCount(2);
    m_chain->setHeaderLabels({tr("Type"), tr("Variables")});
    m_chain->setColumnWidth(0, 150);
    m_chain->setUniformRowHeights(true);
    m_emptyChain->setObjectName(QStringLiteral("emptyChainLabel"));

    auto *endpoints = new QHBoxLayout;
    endpoints->setObjectName(QStringLiteral("chainEndpoints"));
    endpoints->addWidget(new QLabel(tr("Source"), this));
    endpoints->addWidget(m_source);
    endpoints->addWidget(new QLabel(tr("Target"), this));
    endpoints->addWidget(m_target);
    endpoints->addStretch();
    auto *settings = new QHBoxLayout;
    settings->addWidget(new QLabel(tr("Number of causal chains to show:"), this));
    settings->addWidget(m_chainLimit);
    settings->addStretch();
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(endpoints);
    layout->addLayout(settings);
    layout->addWidget(m_chain, 1);
    m_emptyChain->setText(tr("No causal chain exists for the selected endpoints."));
    layout->addWidget(m_emptyChain);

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
    connect(m_source, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CausalChainDialog::refreshChain);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CausalChainDialog::refreshChain);
    connect(m_chainLimit, QOverload<int>::of(&QSpinBox::valueChanged), this, &CausalChainDialog::refreshChain);
    connect(m_chain, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        const EntityId id = item->data(1, Qt::UserRole).toULongLong();
        if (id != 0)
            emit entityActivated(id);
    });
    refreshChain();
}

void CausalChainDialog::refreshChain()
{
    if (!m_controller)
        return;
    m_chain->clear();
    const EntityId source = m_source->currentData().toULongLong();
    const EntityId target = m_target->currentData().toULongLong();
    const auto *sourceElement = static_cast<const ModelElement *>(m_controller->document().find(source));
    const auto *targetElement = static_cast<const ModelElement *>(m_controller->document().find(target));
    if (sourceElement && targetElement) {
        setWindowTitle(tr("Causal chain(s) between %1 and %2").arg(sourceElement->displayName(), targetElement->displayName()));
    }
    const QVector<QVector<EntityId>> paths = causalChains(m_controller->document(), source, target);
    const int visibleCount = qMin(paths.size(), m_chainLimit->value());
    for (int index = 0; index < visibleCount; ++index) {
        const QVector<EntityId> &path = paths[index];
        auto *chainItem = new QTreeWidgetItem(m_chain);
        chainItem->setText(0, tr("Causal chain %1").arg(index + 1));
        chainItem->setText(1, sourceElement->displayName() + QStringLiteral(" --> ") + targetElement->displayName());
        chainItem->setData(1, Qt::UserRole, static_cast<qulonglong>(target));
        for (EntityId id : path) {
            const auto *element = static_cast<const ModelElement *>(m_controller->document().find(id));
            auto *variableItem = new QTreeWidgetItem(chainItem);
            variableItem->setText(1, element->displayName());
            variableItem->setData(1, Qt::UserRole, static_cast<qulonglong>(id));
        }
    }
    m_chain->expandAll();
    m_emptyChain->setVisible(paths.isEmpty());
}
