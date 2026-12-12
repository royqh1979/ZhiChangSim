#include "ParameterDistributionEditor.h"

#include "NumericSpinBox.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QSignalBlocker>

#include <algorithm>

using namespace qds::core;

namespace {

QStringList parameterLabels(DistributionKind kind)
{
    switch (kind) {
    case DistributionKind::Fixed: return {ParameterDistributionEditor::tr("Value:")};
    case DistributionKind::Uniform: return {ParameterDistributionEditor::tr("Min:"), ParameterDistributionEditor::tr("Max:")};
    case DistributionKind::Normal:
    case DistributionKind::Lognormal:
        return {ParameterDistributionEditor::tr("Mean:"), ParameterDistributionEditor::tr("StdDev:")};
    case DistributionKind::Exponential:
        return {ParameterDistributionEditor::tr("Stretch:"), ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::Gamma:
        return {ParameterDistributionEditor::tr("Order:"), ParameterDistributionEditor::tr("Stretch:"),
            ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::Weibull:
        return {ParameterDistributionEditor::tr("Shape:"), ParameterDistributionEditor::tr("Stretch:"),
            ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::Beta:
        return {ParameterDistributionEditor::tr("Alpha:"), ParameterDistributionEditor::tr("Beta:"),
            ParameterDistributionEditor::tr("Stretch:"), ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::Triangular:
        return {ParameterDistributionEditor::tr("Left:"), ParameterDistributionEditor::tr("Mode:"),
            ParameterDistributionEditor::tr("Right:")};
    case DistributionKind::Pareto:
        return {ParameterDistributionEditor::tr("Scale:"), ParameterDistributionEditor::tr("Shape:")};
    case DistributionKind::BoundedPowerLaw:
        return {ParameterDistributionEditor::tr("Min:"), ParameterDistributionEditor::tr("Max:"),
            ParameterDistributionEditor::tr("Exponent:")};
    case DistributionKind::Binomial:
        return {ParameterDistributionEditor::tr("Probability:"), ParameterDistributionEditor::tr("Trials:"),
            ParameterDistributionEditor::tr("Stretch:"), ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::NegativeBinomial:
        return {ParameterDistributionEditor::tr("Probability:"), ParameterDistributionEditor::tr("Successes:"),
            ParameterDistributionEditor::tr("Stretch:")};
    case DistributionKind::Poisson:
        return {ParameterDistributionEditor::tr("Mean:"), ParameterDistributionEditor::tr("Stretch:"),
            ParameterDistributionEditor::tr("Shift:")};
    case DistributionKind::Lookup:
        return {ParameterDistributionEditor::tr("Stretch:"), ParameterDistributionEditor::tr("Shift:")};
    }
    return {};
}

QVector<double> defaultParameters(DistributionKind kind, double currentValue, const SimulationRange &range)
{
    const double span = std::max(1.0, std::abs(currentValue));
    switch (kind) {
    case DistributionKind::Fixed: return {currentValue};
    case DistributionKind::Uniform: return {range.minimum, range.maximum};
    case DistributionKind::Normal: return {currentValue, span / 10.0};
    case DistributionKind::Lognormal: return {std::max(1.0, currentValue), 1.0};
    case DistributionKind::Exponential: return {1.0, 0.0};
    case DistributionKind::Gamma: return {2.0, 1.0, 0.0};
    case DistributionKind::Weibull: return {2.0, 1.0, 0.0};
    case DistributionKind::Beta: return {2.0, 3.0, 1.0, 0.0};
    case DistributionKind::Triangular: return {range.minimum, currentValue, range.maximum};
    case DistributionKind::Pareto: return {span, 2.0};
    case DistributionKind::BoundedPowerLaw:
        return {std::min(1.0, range.minimum), std::max(100.0, range.maximum), 2.0};
    case DistributionKind::Binomial: return {0.2, 20.0, 1.0, 0.0};
    case DistributionKind::NegativeBinomial: return {0.4, 5.0, 1.0};
    case DistributionKind::Poisson: return {3.0, 1.0, 0.0};
    case DistributionKind::Lookup: return {1.0, 0.0};
    }
    return {};
}

bool truncationSupported(DistributionKind kind)
{
    return kind != DistributionKind::Fixed && kind != DistributionKind::Uniform
        && kind != DistributionKind::Triangular && kind != DistributionKind::BoundedPowerLaw;
}

class ParameterDistributionDialog : public QDialog
{
public:
    ParameterDistributionDialog(const DistributionSpec &spec, const SimulationRange &range,
        const QVector<QPair<QString, LookupDefinition>> &lookupDefinitions, const QString &lookupName,
        QWidget *parent = nullptr)
        : QDialog(parent)
        , m_spec(spec)
        , m_lookupDefinitions(lookupDefinitions)
    {
        setWindowTitle(ParameterDistributionEditor::tr("Distribution parameters"));
        setModal(true);
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        form->setContentsMargins(0, 0, 0, 0);
        const QStringList labels = parameterLabels(spec.kind);
        const QVector<double> defaults = defaultParameters(spec.kind, 0.0, range);
        for (int index = 0; index < labels.size(); ++index) {
            auto *editor = new NumericSpinBox(this);
            editor->setObjectName(QStringLiteral("distributionParameter%1").arg(index));
            editor->setRange(-1e100, 1e100);
            editor->setDecimals(6);
            editor->setSingleStep(0.1);
            editor->setValue(index < spec.parameters.size() ? spec.parameters[index] : defaults.value(index));
            form->addRow(labels[index], editor);
            m_fields.push_back(editor);
        }
        if (spec.kind == DistributionKind::Lookup) {
            m_lookup = new QComboBox(this);
            m_lookup->setObjectName(QStringLiteral("lookupDistributionCombo"));
            for (const auto &definition : m_lookupDefinitions)
                m_lookup->addItem(definition.first);
            const int selected = m_lookup->findText(lookupName);
            m_lookup->setCurrentIndex(selected >= 0 ? selected : 0);
            form->insertRow(0, ParameterDistributionEditor::tr("Lookup:"), m_lookup);
        }
        m_truncate = new QCheckBox(ParameterDistributionEditor::tr("Truncate"), this);
        m_truncate->setChecked(spec.truncateMinimum.has_value() || spec.truncateMaximum.has_value());
        form->addRow(m_truncate);
        auto *minimumLabel = new QLabel(ParameterDistributionEditor::tr("Min:"), this);
        auto *maximumLabel = new QLabel(ParameterDistributionEditor::tr("Max:"), this);
        m_truncateMinimum = new NumericSpinBox(this);
        m_truncateMaximum = new NumericSpinBox(this);
        m_truncateMinimum->setObjectName(QStringLiteral("truncateMinimum"));
        m_truncateMaximum->setObjectName(QStringLiteral("truncateMaximum"));
        for (NumericSpinBox *editor : {m_truncateMinimum, m_truncateMaximum}) {
            editor->setRange(-1e100, 1e100);
            editor->setDecimals(6);
            editor->setSingleStep(0.1);
        }
        m_truncateMinimum->setValue(spec.truncateMinimum.value_or(range.minimum));
        m_truncateMaximum->setValue(spec.truncateMaximum.value_or(range.maximum));
        form->addRow(minimumLabel, m_truncateMinimum);
        form->addRow(maximumLabel, m_truncateMaximum);
        const bool showTruncate = truncationSupported(spec.kind);
        m_truncate->setVisible(showTruncate);
        minimumLabel->setVisible(showTruncate);
        maximumLabel->setVisible(showTruncate);
        m_truncateMinimum->setVisible(showTruncate);
        m_truncateMaximum->setVisible(showTruncate);
        for (QWidget *widget : {static_cast<QWidget *>(minimumLabel), static_cast<QWidget *>(maximumLabel),
                 static_cast<QWidget *>(m_truncateMinimum), static_cast<QWidget *>(m_truncateMaximum)})
            widget->setVisible(showTruncate && m_truncate->isChecked());
        connect(m_truncate, &QCheckBox::toggled, minimumLabel, &QLabel::setVisible);
        connect(m_truncate, &QCheckBox::toggled, maximumLabel, &QLabel::setVisible);
        connect(m_truncate, &QCheckBox::toggled, m_truncateMinimum, &NumericSpinBox::setVisible);
        connect(m_truncate, &QCheckBox::toggled, m_truncateMaximum, &NumericSpinBox::setVisible);
        layout->addLayout(form);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    DistributionSpec spec() const
    {
        DistributionSpec result;
        result.kind = m_spec.kind;
        for (const NumericSpinBox *field : m_fields)
            result.parameters.push_back(field->value());
        if (m_lookup && m_lookup->currentIndex() >= 0)
            result.lookup = m_lookupDefinitions[m_lookup->currentIndex()].second;
        if (truncationSupported(result.kind) && m_truncate->isChecked()) {
            result.truncateMinimum = m_truncateMinimum->value();
            result.truncateMaximum = m_truncateMaximum->value();
        }
        return result;
    }

    QString lookupName() const
    {
        return m_lookup ? m_lookup->currentText() : QString();
    }

private:
    DistributionSpec m_spec;
    QVector<QPair<QString, LookupDefinition>> m_lookupDefinitions;
    QVector<NumericSpinBox *> m_fields;
    QComboBox *m_lookup = nullptr;
    QCheckBox *m_truncate = nullptr;
    NumericSpinBox *m_truncateMinimum = nullptr;
    NumericSpinBox *m_truncateMaximum = nullptr;
};

} // namespace

ParameterDistributionEditor::ParameterDistributionEditor(double currentValue,
    const std::optional<SimulationRange> &range, QWidget *parent)
    : QWidget(parent)
    , m_currentValue(currentValue)
    , m_range(range.value_or(defaultSimulationRange(currentValue)))
    , m_kind(new QComboBox(this))
    , m_summary(new QLabel(this))
{
    setObjectName(QStringLiteral("parameterDistributionEditor"));
    m_kind->setObjectName(QStringLiteral("parameterKindCombo"));
    m_summary->setObjectName(QStringLiteral("distributionSummary"));
    for (const QString &name : {tr("Fixed"), tr("Uniform"), tr("Normal"),
             tr("Lognormal"), tr("Exponential"), tr("Gamma"),
             tr("Weibull"), tr("Beta"), tr("Triangular"),
             tr("Pareto"), tr("Bounded power law"), tr("Binomial"),
             tr("Negative binomial"), tr("Poisson"), tr("Lookup (custom)")})
        m_kind->addItem(name);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_summary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_summary, 1);
    auto *edit = new QToolButton(this);
    edit->setObjectName(QStringLiteral("editDistributionParameters"));
    edit->setText(QStringLiteral("..."));
    edit->setToolTip(tr("Edit distribution parameters"));
    layout->addWidget(edit);
    connect(m_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &ParameterDistributionEditor::resetSpec);
    connect(edit, &QToolButton::clicked, this, &ParameterDistributionEditor::editParameters);
    resetSpec();
}

void ParameterDistributionEditor::setSpec(const DistributionSpec &spec, const QString &lookupName)
{
    const QSignalBlocker blocker(m_kind);
    m_kind->setCurrentIndex(static_cast<int>(spec.kind));
    m_spec = spec;
    m_lookupName = lookupName;
    updateSummary();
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
    if (kind() == DistributionKind::Lookup)
        resetSpec();
}

void ParameterDistributionEditor::resetSpec()
{
    m_spec = {};
    m_spec.kind = kind();
    m_spec.parameters = defaultParameters(kind(), m_currentValue, m_range);
    m_lookupName.clear();
    if (kind() == DistributionKind::Lookup && !m_lookupDefinitions.isEmpty()) {
        m_lookupName = m_lookupDefinitions.front().first;
        m_spec.lookup = m_lookupDefinitions.front().second;
    }
    updateSummary();
    emit specChanged();
}

void ParameterDistributionEditor::editParameters()
{
    ParameterDistributionDialog dialog(m_spec, m_range, m_lookupDefinitions, m_lookupName, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_spec = dialog.spec();
    m_lookupName = dialog.lookupName();
    updateSummary();
    emit specChanged();
}

void ParameterDistributionEditor::updateSummary()
{
    const QStringList labels = parameterLabels(m_spec.kind);
    QStringList parts;
    if (m_spec.kind == DistributionKind::Lookup && !m_lookupName.isEmpty())
        parts.push_back(tr("Lookup=%1").arg(m_lookupName));
    for (int index = 0; index < labels.size() && index < m_spec.parameters.size(); ++index) {
        QString label = labels[index];
        label.chop(1);
        parts.push_back(label + QLatin1Char('=') + QString::number(m_spec.parameters[index], 'g', 12));
    }
    if (m_spec.truncateMinimum || m_spec.truncateMaximum) {
        parts.push_back(tr("Truncated [%1, %2]")
                .arg(m_spec.truncateMinimum.value_or(-1e100), 0, 'g', 12)
                .arg(m_spec.truncateMaximum.value_or(1e100), 0, 'g', 12));
    }
    const QString text = parts.join(QStringLiteral("; "));
    m_summary->setText(text);
    m_summary->setToolTip(text);
}
