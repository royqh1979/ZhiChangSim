#include "SimulationParametersPage.h"

#include "DocumentController.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

using namespace qds::core;

SimulationParametersPage::SimulationParametersPage(DocumentController *controller, QWidget *parent)
    : SettingsPage(tr("Model Parameters"), QIcon(QStringLiteral(":/icons/simulation-settings.svg")), parent)
    , m_controller(controller)
    , m_filter(new QLineEdit(this))
    , m_kindFilter(new QComboBox(this))
    , m_parameters(new QTreeWidget(this))
{
    setObjectName(QStringLiteral("modelParametersPage"));
    m_filter->setObjectName(QStringLiteral("modelParameterFilter"));
    m_filter->setPlaceholderText(tr("Filter parameters"));
    m_filter->setToolTip(tr("Filter the parameter list by display name. This does not change the model."));
    m_kindFilter->setObjectName(QStringLiteral("modelParameterKindFilter"));
    m_kindFilter->setToolTip(tr("Show only the selected kind of model parameter. This does not change parameter declarations."));
    m_kindFilter->addItem(tr("All types"), -1);
    m_kindFilter->addItem(kindTitle(ScalarLiteralTargetKind::LiteralVariable),
        static_cast<int>(ScalarLiteralTargetKind::LiteralVariable));
    m_kindFilter->addItem(kindTitle(ScalarLiteralTargetKind::StockInitialValue),
        static_cast<int>(ScalarLiteralTargetKind::StockInitialValue));
    m_kindFilter->addItem(kindTitle(ScalarLiteralTargetKind::ConstantFlow),
        static_cast<int>(ScalarLiteralTargetKind::ConstantFlow));
    m_parameters->setObjectName(QStringLiteral("modelParameterList"));
    m_parameters->setColumnCount(2);
    m_parameters->setHeaderLabels({tr("Model parameter"), tr("Current value")});
    m_parameters->setToolTip(tr("Select the scalar literals that are independent model parameters usable by sliders and parameter analyses."));
    m_parameters->setRootIsDecorated(true);
    m_parameters->setUniformRowHeights(true);
    m_parameters->header()->setStretchLastSection(true);

    auto *layout = new QVBoxLayout(this);
    auto *filters = new QFormLayout;
    filters->addRow(tr("Search"), m_filter);
    filters->addRow(tr("Type"), m_kindFilter);
    layout->addLayout(filters);
    layout->addWidget(m_parameters, 1);

    connect(m_filter, &QLineEdit::textChanged, this, &SimulationParametersPage::updateVisibility);
    connect(m_kindFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &SimulationParametersPage::updateVisibility);
    connect(m_parameters, &QTreeWidget::itemChanged, this, [this]() {
        if (!m_loading)
            emit changed();
    });
}

QString SimulationParametersPage::kindTitle(ScalarLiteralTargetKind kind)
{
    switch (kind) {
    case ScalarLiteralTargetKind::LiteralVariable:
        return tr("Literal Variables");
    case ScalarLiteralTargetKind::StockInitialValue:
        return tr("Stock Initial Values");
    case ScalarLiteralTargetKind::ConstantFlow:
        return tr("Constant Flows");
    }
    return {};
}

void SimulationParametersPage::load()
{
    m_loading = true;
    m_parameters->clear();
    if (m_controller) {
        const QVector<ScalarLiteralTargetKind> kinds {ScalarLiteralTargetKind::LiteralVariable,
            ScalarLiteralTargetKind::StockInitialValue, ScalarLiteralTargetKind::ConstantFlow};
        for (const ScalarLiteralTargetKind kind : kinds) {
            auto *group = new QTreeWidgetItem(m_parameters, {kindTitle(kind), QString()});
            group->setFlags(Qt::ItemIsEnabled);
            for (const ModelElement &element : m_controller->document().model().elements()) {
                if (m_controller->document().scalarLiteralTargetKind(element.id()) != kind)
                    continue;
                const double value = m_controller->document().scalarLiteralTargetValue(element.id()).value_or(0.0);
                auto *item = new QTreeWidgetItem(group, {element.displayName(), QString::number(value, 'g', 12)});
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                item->setCheckState(0, m_controller->document().isModelParameter(element.id()) ? Qt::Checked : Qt::Unchecked);
                item->setData(0, Qt::UserRole, static_cast<qulonglong>(element.id()));
                item->setData(0, Qt::UserRole + 1, static_cast<int>(kind));
                item->setToolTip(0, tr("Declare %1 as an independent model parameter.").arg(element.displayName()));
            }
            group->setExpanded(true);
        }
    }
    updateVisibility();
    m_loading = false;
}

void SimulationParametersPage::updateVisibility()
{
    const QString filter = m_filter->text().trimmed();
    const int kind = m_kindFilter->currentData().toInt();
    for (int groupIndex = 0; groupIndex < m_parameters->topLevelItemCount(); ++groupIndex) {
        QTreeWidgetItem *group = m_parameters->topLevelItem(groupIndex);
        bool anyVisible = false;
        for (int index = 0; index < group->childCount(); ++index) {
            QTreeWidgetItem *item = group->child(index);
            const bool matchesKind = kind < 0 || item->data(0, Qt::UserRole + 1).toInt() == kind;
            const bool matchesName = filter.isEmpty() || item->text(0).contains(filter, Qt::CaseInsensitive);
            item->setHidden(!matchesKind || !matchesName);
            anyVisible = anyVisible || !item->isHidden();
        }
        group->setHidden(!anyVisible);
    }
}

bool SimulationParametersPage::apply()
{
    if (!m_controller)
        return false;
    for (int groupIndex = 0; groupIndex < m_parameters->topLevelItemCount(); ++groupIndex) {
        const QTreeWidgetItem *group = m_parameters->topLevelItem(groupIndex);
        for (int index = 0; index < group->childCount(); ++index) {
            const QTreeWidgetItem *item = group->child(index);
            const EntityId id = static_cast<EntityId>(item->data(0, Qt::UserRole).toULongLong());
            const bool parameter = item->checkState(0) == Qt::Checked;
            if (m_controller->document().isModelParameter(id) != parameter
                && !m_controller->setModelParameter(id, parameter)) {
                return false;
            }
        }
    }
    return true;
}
