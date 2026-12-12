#include "ParameterDistributionEditor.h"

#include "NumericSpinBox.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>

#include <algorithm>

using namespace qds::core;

ParameterDistributionEditor::ParameterDistributionEditor(double currentValue,
    const std::optional<SimulationRange> &range, QWidget *parent)
    : QWidget(parent)
    , m_currentValue(currentValue)
    , m_range(range.value_or(defaultSimulationRange(currentValue)))
    , m_kind(new QComboBox(this))
    , m_fieldsLayout(new QHBoxLayout)
    , m_lookup(nullptr)
    , m_truncate(new QCheckBox(tr("Truncate"), this))
    , m_truncateMinimumLabel(new QLabel(tr("Min:"), this))
    , m_truncateMaximumLabel(new QLabel(tr("Max:"), this))
    , m_truncateMinimum(new NumericSpinBox(this))
    , m_truncateMaximum(new NumericSpinBox(this))
{
    setObjectName(QStringLiteral("parameterDistributionEditor"));
    m_kind->setObjectName(QStringLiteral("parameterKindCombo"));
    for (const QString &name : {tr("Fixed"), tr("Uniform"), tr("Normal"),
             tr("Lognormal"), tr("Exponential"), tr("Gamma"),
             tr("Weibull"), tr("Beta"), tr("Triangular"),
             tr("Pareto"), tr("Bounded power law"), tr("Binomial"),
             tr("Negative binomial"), tr("Poisson"), tr("Lookup (custom)")})
        m_kind->addItem(name);
    m_fieldsLayout->setContentsMargins(0, 0, 0, 0);
    m_fieldsLayout->setSpacing(4);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_kind);
    layout->addLayout(m_fieldsLayout, 1);
    layout->addWidget(m_truncate);
    layout->addWidget(m_truncateMinimumLabel);
    layout->addWidget(m_truncateMinimum);
    layout->addWidget(m_truncateMaximumLabel);
    layout->addWidget(m_truncateMaximum);
    for (NumericSpinBox *editor : {m_truncateMinimum, m_truncateMaximum}) {
        editor->setRange(-1e100, 1e100);
        editor->setDecimals(6);
        editor->setSingleStep(0.1);
        editor->setMaximumWidth(90);
    }
    m_truncateMinimum->setObjectName(QStringLiteral("truncateMinimum"));
    m_truncateMaximum->setObjectName(QStringLiteral("truncateMaximum"));
    m_truncateMinimum->setValue(m_range.minimum);
    m_truncateMaximum->setValue(m_range.maximum);
    connect(m_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &ParameterDistributionEditor::rebuildFields);
    connect(m_truncate, &QCheckBox::toggled, this, [this](bool checked) {
        m_truncateMinimumLabel->setVisible(checked);
        m_truncateMinimum->setVisible(checked);
        m_truncateMaximumLabel->setVisible(checked);
        m_truncateMaximum->setVisible(checked);
    });
    rebuildFields();
}

QComboBox *ParameterDistributionEditor::takeKindCombo()
{
    QComboBox *result = m_kind;
    result->setParent(parentWidget());
    layout()->removeWidget(result);
    return result;
}

void ParameterDistributionEditor::setLookupDefinitions(const QVector<QPair<QString, LookupDefinition>> &definitions)
{
    m_lookupDefinitions = definitions;
    if (m_kind->currentIndex() == static_cast<int>(DistributionKind::Lookup))
        rebuildFields();
}

void ParameterDistributionEditor::addField(const QString &name, double value)
{
    auto *label = new QLabel(name, this);
    auto *editor = new NumericSpinBox(this);
    editor->setObjectName(QStringLiteral("distributionParameter%1").arg(m_fields.size()));
    editor->setRange(-1e100, 1e100);
    editor->setDecimals(6);
    editor->setSingleStep(0.1);
    editor->setMaximumWidth(90);
    editor->setValue(value);
    m_fieldsLayout->addWidget(label);
    m_fieldsLayout->addWidget(editor);
    m_fields.push_back({label, editor});
}

void ParameterDistributionEditor::addLookupField()
{
    m_lookup = new QComboBox(this);
    m_lookup->setObjectName(QStringLiteral("lookupDistributionCombo"));
    for (const auto &definition : m_lookupDefinitions)
        m_lookup->addItem(definition.first);
    m_fieldsLayout->addWidget(m_lookup);
}

void ParameterDistributionEditor::rebuildFields()
{
    for (const Field &field : m_fields) {
        field.label->deleteLater();
        field.editor->deleteLater();
    }
    m_fields.clear();
    if (m_lookup) {
        m_lookup->deleteLater();
        m_lookup = nullptr;
    }
    const double span = std::max(1.0, std::abs(m_currentValue));
    switch (kind()) {
    case DistributionKind::Fixed:
        addField(tr("Value:"), m_currentValue);
        break;
    case DistributionKind::Uniform:
        addField(tr("Min:"), m_range.minimum);
        addField(tr("Max:"), m_range.maximum);
        break;
    case DistributionKind::Normal:
        addField(tr("Mean:"), m_currentValue);
        addField(tr("StdDev:"), span / 10.0);
        break;
    case DistributionKind::Lognormal:
        addField(tr("Mean:"), std::max(1.0, m_currentValue));
        addField(tr("StdDev:"), 1.0);
        break;
    case DistributionKind::Exponential:
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::Gamma:
        addField(tr("Order:"), 2.0);
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::Weibull:
        addField(tr("Shape:"), 2.0);
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::Beta:
        addField(tr("Alpha:"), 2.0);
        addField(tr("Beta:"), 3.0);
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::Triangular:
        addField(tr("Left:"), m_range.minimum);
        addField(tr("Mode:"), m_currentValue);
        addField(tr("Right:"), m_range.maximum);
        break;
    case DistributionKind::Pareto:
        addField(tr("Scale:"), span);
        addField(tr("Shape:"), 2.0);
        break;
    case DistributionKind::BoundedPowerLaw:
        addField(tr("Min:"), std::min(1.0, m_range.minimum));
        addField(tr("Max:"), std::max(100.0, m_range.maximum));
        addField(tr("Exponent:"), 2.0);
        break;
    case DistributionKind::Binomial:
        addField(tr("Probability:"), 0.2);
        addField(tr("Trials:"), 20.0);
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::NegativeBinomial:
        addField(tr("Probability:"), 0.4);
        addField(tr("Successes:"), 5.0);
        addField(tr("Stretch:"), 1.0);
        break;
    case DistributionKind::Poisson:
        addField(tr("Mean:"), 3.0);
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    case DistributionKind::Lookup:
        addLookupField();
        addField(tr("Stretch:"), 1.0);
        addField(tr("Shift:"), 0.0);
        break;
    }
    const bool showTruncate = kind() != DistributionKind::Fixed && kind() != DistributionKind::Uniform
        && kind() != DistributionKind::Triangular && kind() != DistributionKind::BoundedPowerLaw;
    m_truncate->setVisible(showTruncate);
    m_truncate->setChecked(false);
    m_truncateMinimumLabel->setVisible(false);
    m_truncateMinimum->setVisible(false);
    m_truncateMaximumLabel->setVisible(false);
    m_truncateMaximum->setVisible(false);
}

DistributionSpec ParameterDistributionEditor::spec() const
{
    DistributionSpec result;
    result.kind = kind();
    for (const Field &field : m_fields)
        result.parameters.push_back(field.editor->value());
    if (m_truncate->isVisible() && m_truncate->isChecked()) {
        result.truncateMinimum = m_truncateMinimum->value();
        result.truncateMaximum = m_truncateMaximum->value();
    }
    if (result.kind == DistributionKind::Lookup && m_lookup && m_lookup->currentIndex() >= 0
        && m_lookup->currentIndex() < m_lookupDefinitions.size())
        result.lookup = m_lookupDefinitions[m_lookup->currentIndex()].second;
    return result;
}
