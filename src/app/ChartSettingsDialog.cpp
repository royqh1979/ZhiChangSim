#include "ChartSettingsDialog.h"

#include "DocumentController.h"
#include "VariableComboBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

ChartSettingsDialog::ChartSettingsDialog(DocumentController *controller, const ChartDefinition::Data &data,
    QWidget *parent)
    : QDialog(parent)
    , m_data(data)
    , m_type(new QComboBox(this))
    , m_variable(new VariableComboBox(this))
    , m_seriesStyle(new QComboBox(this))
{
    setObjectName(QStringLiteral("chartSettingsDialog"));
    setWindowTitle(tr("Chart Settings"));
    m_type->setObjectName(QStringLiteral("chartTypeCombo"));
    m_type->addItem(tr("Graph"), static_cast<int>(ChartDefinition::Type::Graph));
    m_type->addItem(tr("Causes Strip"), static_cast<int>(ChartDefinition::Type::CausesStrip));
    m_type->setCurrentIndex(m_type->findData(static_cast<int>(data.type)));

    m_variable->setObjectName(QStringLiteral("chartVariableCombo"));
    m_variable->addItem(tr("Select a variable..."), QString());
    QVector<const ModelElement *> variables;
    if (controller) {
        for (const ModelElement &element : controller->document().model().elements()) {
            if ((element.kind() == ElementKind::Stock || element.kind() == ElementKind::Variable
                    || element.kind() == ElementKind::Flow) && element.dimensions().isEmpty())
                variables.push_back(&element);
        }
    }
    std::sort(variables.begin(), variables.end(), [](const ModelElement *left, const ModelElement *right) {
        const int order = QString::localeAwareCompare(left->displayName(), right->displayName());
        return order != 0 ? order < 0 : left->id() < right->id();
    });
    for (const ModelElement *element : variables)
        m_variable->addItem(element->displayName(), element->nameKey());
    int currentIndex = m_variable->findData(data.variableNameKey);
    if (currentIndex < 0 && !data.variableNameKey.isEmpty()) {
        m_variable->addItem(tr("%1 (unavailable)").arg(data.variableNameKey), data.variableNameKey);
        currentIndex = m_variable->count() - 1;
    }
    m_variable->setCurrentIndex(qMax(0, currentIndex));

    m_seriesStyle->setObjectName(QStringLiteral("chartSeriesStyleCombo"));
    m_seriesStyle->addItem(tr("Line"), static_cast<int>(ChartDefinition::SeriesStyle::Line));
    m_seriesStyle->addItem(tr("Line with Points"), static_cast<int>(ChartDefinition::SeriesStyle::LinePoints));
    m_seriesStyle->addItem(tr("Points"), static_cast<int>(ChartDefinition::SeriesStyle::Points));
    m_seriesStyle->setCurrentIndex(m_seriesStyle->findData(static_cast<int>(data.seriesStyle)));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ChartSettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ChartSettingsDialog::reject);
    auto *form = new QFormLayout;
    form->addRow(tr("Type"), m_type);
    form->addRow(tr("Variable"), m_variable);
    form->addRow(tr("Draw Style"), m_seriesStyle);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

ChartDefinition::Data ChartSettingsDialog::data() const
{
    ChartDefinition::Data result = m_data;
    result.type = static_cast<ChartDefinition::Type>(m_type->currentData().toInt());
    const std::optional<QString> selected = m_variable->selectedNameKey();
    result.variableNameKey = selected ? *selected : m_data.variableNameKey;
    result.seriesStyle = static_cast<ChartDefinition::SeriesStyle>(m_seriesStyle->currentData().toInt());
    return result;
}
