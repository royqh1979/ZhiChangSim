#include "ParameterDistributionEditor.h"

#include "NumericSpinBox.h"
#include "SeriesTable.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QSignalBlocker>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace qds::core;

namespace {

bool tableDistribution(DistributionKind kind)
{
    return kind == DistributionKind::FrequencyTable || kind == DistributionKind::Ecdf
        || kind == DistributionKind::PiecewisePdf;
}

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
    case DistributionKind::FrequencyTable:
    case DistributionKind::Ecdf:
    case DistributionKind::PiecewisePdf:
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
    case DistributionKind::FrequencyTable:
    case DistributionKind::Ecdf:
    case DistributionKind::PiecewisePdf:
        return {1.0, 0.0};
    }
    return {};
}

DistributionTable defaultTable(DistributionKind kind, double currentValue, const SimulationRange &range)
{
    if (kind != DistributionKind::PiecewisePdf)
        return {{currentValue}, {1.0}};
    double minimum = range.minimum;
    double maximum = range.maximum;
    if (minimum == maximum) {
        const double margin = std::max(1.0, std::abs(currentValue));
        minimum = currentValue - margin;
        maximum = currentValue + margin;
    }
    return {{minimum, maximum}, {1.0, 1.0}};
}

QStringList tableHeaders(DistributionKind kind)
{
    if (kind == DistributionKind::FrequencyTable)
        return {ParameterDistributionEditor::tr("Value"), ParameterDistributionEditor::tr("Frequency")};
    if (kind == DistributionKind::Ecdf)
        return {ParameterDistributionEditor::tr("Value"), ParameterDistributionEditor::tr("Cumulative probability")};
    return {ParameterDistributionEditor::tr("X"), ParameterDistributionEditor::tr("Density")};
}

QVector<QStringList> tableRows(const DistributionTable &table)
{
    QVector<QStringList> rows;
    for (int index = 0; index < table.x.size() && index < table.y.size(); ++index) {
        rows.push_back({QString::number(table.x[index], 'g', 17), QString::number(table.y[index], 'g', 17)});
    }
    return rows;
}

DistributionTable parseTable(const SeriesTable &table, DistributionKind kind)
{
    DistributionTable result;
    QVector<QPair<double, double>> points;
    const QVector<QStringList> rows = table.rows();
    for (const QStringList &row : rows) {
        if (row.size() < 2)
            continue;
        bool xOk = false;
        bool yOk = false;
        const double x = row[0].toDouble(&xOk);
        const double y = row[1].toDouble(&yOk);
        result.x.push_back(xOk ? x : std::numeric_limits<double>::quiet_NaN());
        result.y.push_back(yOk ? y : std::numeric_limits<double>::quiet_NaN());
        if (xOk && yOk && std::isfinite(x) && std::isfinite(y))
            points.push_back({x, y});
    }
    if (points.size() != result.x.size())
        return result;
    std::sort(points.begin(), points.end(), [](const QPair<double, double> &left, const QPair<double, double> &right) {
        return left.first < right.first;
    });
    result.x.clear();
    result.y.clear();
    for (const auto &point : points) {
        if (kind == DistributionKind::FrequencyTable && !result.x.isEmpty() && result.x.back() == point.first) {
            result.y.back() += point.second;
        } else {
            result.x.push_back(point.first);
            result.y.push_back(point.second);
        }
    }
    return result;
}

bool truncationSupported(DistributionKind kind)
{
    return kind != DistributionKind::Fixed && kind != DistributionKind::Uniform
        && kind != DistributionKind::Triangular && kind != DistributionKind::BoundedPowerLaw;
}

class ParameterDistributionDialog : public QDialog
{
public:
    ParameterDistributionDialog(const DistributionSpec &spec, const SimulationRange &range, double currentValue,
        const QVector<LookupTableOption> &lookupDefinitions, QWidget *parent = nullptr)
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
        if (tableDistribution(spec.kind)) {
            m_tableSource = new QComboBox(this);
            m_tableSource->setObjectName(QStringLiteral("distributionTableSource"));
            m_tableSource->addItem(ParameterDistributionEditor::tr("Inline table"));
            m_tableSource->addItem(ParameterDistributionEditor::tr("Model Lookup"));
            if (m_lookupDefinitions.isEmpty())
                m_tableSource->setItemData(1, false, Qt::UserRole - 1);
            form->insertRow(0, ParameterDistributionEditor::tr("Table source:"), m_tableSource);
            m_table = new SeriesTable(this);
            m_table->setObjectName(QStringLiteral("distributionTable"));
            m_table->setColumnCount(2);
            m_table->setHorizontalHeaderLabels(tableHeaders(spec.kind));
            m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            m_table->setMinimumHeight(160);
            DistributionTable initial = defaultTable(spec.kind, currentValue, range);
            if (spec.table) {
                if (const auto *table = std::get_if<DistributionTable>(&*spec.table))
                    initial = *table;
            }
            m_table->setRows(tableRows(initial));
            form->addRow(m_table);
            m_lookup = new QComboBox(this);
            m_lookup->setObjectName(QStringLiteral("lookupDistributionCombo"));
            for (const LookupTableOption &option : m_lookupDefinitions)
                m_lookup->addItem(option.displayName, option.nameKey);
            const QString selectedName = spec.table && std::holds_alternative<DistributionLookupReference>(*spec.table)
                ? std::get<DistributionLookupReference>(*spec.table).nameKey : QString();
            const int selected = m_lookup->findData(selectedName);
            m_lookup->setCurrentIndex(selected >= 0 ? selected : 0);
            m_lookupLabel = new QLabel(ParameterDistributionEditor::tr("Lookup:"), this);
            form->addRow(m_lookupLabel, m_lookup);
            const bool reference = !selectedName.isEmpty();
            m_tableSource->setCurrentIndex(reference ? 1 : 0);
            updateTableSource(reference ? 1 : 0);
            connect(m_tableSource, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &ParameterDistributionDialog::updateTableSource);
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
        if (tableDistribution(result.kind)) {
            if (m_tableSource->currentIndex() == 1 && m_lookup->currentIndex() >= 0)
                result.table = DistributionLookupReference {m_lookup->currentData().toString()};
            else
                result.table = parseTable(*m_table, result.kind);
        }
        if (truncationSupported(result.kind) && m_truncate->isChecked()) {
            result.truncateMinimum = m_truncateMinimum->value();
            result.truncateMaximum = m_truncateMaximum->value();
        }
        return result;
    }

private:
    void updateTableSource(int index)
    {
        const bool reference = index == 1;
        m_table->setVisible(!reference);
        m_lookup->setVisible(reference);
        m_lookupLabel->setVisible(reference);
    }

    DistributionSpec m_spec;
    QVector<LookupTableOption> m_lookupDefinitions;
    QVector<NumericSpinBox *> m_fields;
    QComboBox *m_tableSource = nullptr;
    SeriesTable *m_table = nullptr;
    QComboBox *m_lookup = nullptr;
    QLabel *m_lookupLabel = nullptr;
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
             tr("Negative binomial"), tr("Poisson"), tr("Frequency Table"),
             tr("ECDF"), tr("Piecewise PDF")})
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

void ParameterDistributionEditor::setSpec(const DistributionSpec &spec)
{
    const QSignalBlocker blocker(m_kind);
    m_kind->setCurrentIndex(static_cast<int>(spec.kind));
    m_spec = spec;
    updateSummary();
}

QComboBox *ParameterDistributionEditor::takeKindCombo()
{
    QComboBox *result = m_kind;
    result->setParent(parentWidget());
    layout()->removeWidget(result);
    return result;
}

void ParameterDistributionEditor::setLookupDefinitions(const QVector<LookupTableOption> &definitions)
{
    m_lookupDefinitions = definitions;
    if (tableDistribution(kind()))
        resetSpec();
}

void ParameterDistributionEditor::resetSpec()
{
    m_spec = {};
    m_spec.kind = kind();
    m_spec.parameters = defaultParameters(kind(), m_currentValue, m_range);
    if (tableDistribution(kind()))
        m_spec.table = defaultTable(kind(), m_currentValue, m_range);
    updateSummary();
    emit specChanged();
}

void ParameterDistributionEditor::editParameters()
{
    ParameterDistributionDialog dialog(m_spec, m_range, m_currentValue, m_lookupDefinitions, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_spec = dialog.spec();
    updateSummary();
    emit specChanged();
}

void ParameterDistributionEditor::updateSummary()
{
    const QStringList labels = parameterLabels(m_spec.kind);
    QStringList parts;
    if (m_spec.table) {
        if (const auto *reference = std::get_if<DistributionLookupReference>(&*m_spec.table)) {
            QString displayName = reference->nameKey;
            for (const LookupTableOption &option : m_lookupDefinitions) {
                if (option.nameKey == reference->nameKey) {
                    displayName = option.displayName;
                    break;
                }
            }
            parts.push_back(tr("Lookup=%1").arg(displayName));
        } else {
            const auto &table = std::get<DistributionTable>(*m_spec.table);
            parts.push_back(tr("Table=%1 points").arg(table.x.size()));
        }
    }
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
