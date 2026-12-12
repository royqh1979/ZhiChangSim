#include "MonteCarloDialog.h"

#include "DocumentController.h"
#include "MonteCarloPlotWidget.h"
#include "ParameterDistributionEditor.h"
#include "SimulationController.h"

#include <io/ExperimentExport.h>

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace qds::core;

namespace {

QString number(double value)
{
    return QString::number(value, 'g', 12);
}

}

MonteCarloDialog::MonteCarloDialog(DocumentController *document, SimulationController *simulation, QWidget *parent)
    : QDialog(parent)
    , m_document(document)
    , m_simulation(simulation)
    , m_parameters(new QTableWidget(this))
    , m_targets(new QListWidget(this))
    , m_sampleCount(new QSpinBox(this))
    , m_start(new QPushButton(tr("Start"), this))
    , m_cancel(new QPushButton(tr("Cancel"), this))
    , m_export(new QPushButton(tr("Export..."), this))
    , m_progress(new QProgressDialog(tr("Running Monte Carlo simulation"), tr("Cancel"), 0, 50000, this))
    , m_status(new QLabel(this))
    , m_target(new QComboBox(this))
    , m_summary(new QTableWidget(this))
    , m_histogram(new MonteCarloPlotWidget(MonteCarloPlotWidget::Kind::Histogram, this))
    , m_boxPlot(new MonteCarloPlotWidget(MonteCarloPlotWidget::Kind::BoxPlot, this))
    , m_timeBands(new MonteCarloPlotWidget(MonteCarloPlotWidget::Kind::TimeBands, this))
{
    setObjectName(QStringLiteral("monteCarloDialog"));
    setModal(true);
    setWindowTitle(tr("Monte Carlo simulation"));
    resize(1000, 720);
    m_parameters->setObjectName(QStringLiteral("parametersTable"));
    m_targets->setObjectName(QStringLiteral("targetsList"));
    m_sampleCount->setObjectName(QStringLiteral("sampleCount"));
    m_start->setObjectName(QStringLiteral("monteCarloStart"));
    m_cancel->setObjectName(QStringLiteral("monteCarloCancel"));
    m_export->setObjectName(QStringLiteral("monteCarloExport"));
    m_progress->setObjectName(QStringLiteral("monteCarloProgress"));
    m_progress->setWindowModality(Qt::WindowModal);
    m_progress->setAutoClose(false);
    m_progress->setAutoReset(false);
    m_progress->setMinimumDuration(0);
    m_progress->hide();
    m_status->setObjectName(QStringLiteral("monteCarloStatus"));
    m_target->setObjectName(QStringLiteral("monteCarloTarget"));
    m_summary->setObjectName(QStringLiteral("monteCarloSummary"));
    m_histogram->setObjectName(QStringLiteral("monteCarloHistogram"));
    m_boxPlot->setObjectName(QStringLiteral("monteCarloBoxPlot"));
    m_timeBands->setObjectName(QStringLiteral("monteCarloTimeBands"));

    auto *layout = new QVBoxLayout(this);
    auto *configuration = new QTabWidget(this);
    auto *parameterPage = new QWidget(configuration);
    auto *parameterLayout = new QVBoxLayout(parameterPage);
    m_parameters->setColumnCount(3);
    m_parameters->setHorizontalHeaderLabels({tr("Variable"), tr("Distribution"), tr("Distribution parameters")});
    m_parameters->verticalHeader()->hide();
    m_parameters->setSelectionMode(QAbstractItemView::NoSelection);
    m_parameters->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_parameters->setAlternatingRowColors(true);
    parameterLayout->addWidget(m_parameters);
    configuration->addTab(parameterPage, tr("Parameters"));
    auto *targetPage = new QWidget(configuration);
    auto *targetLayout = new QVBoxLayout(targetPage);
    targetLayout->addWidget(m_targets);
    configuration->addTab(targetPage, tr("Targets"));
    layout->addWidget(configuration, 1);

    auto *runLayout = new QHBoxLayout;
    runLayout->addWidget(new QLabel(tr("Sample count:"), this));
    m_sampleCount->setRange(1, 10000000);
    m_sampleCount->setValue(50000);
    runLayout->addWidget(m_sampleCount);
    runLayout->addStretch();
    runLayout->addWidget(m_start);
    runLayout->addWidget(m_cancel);
    layout->addLayout(runLayout);
    layout->addWidget(m_status);

    auto *resultLayout = new QHBoxLayout;
    resultLayout->addWidget(new QLabel(tr("Target:"), this));
    resultLayout->addWidget(m_target, 1);
    layout->addLayout(resultLayout);
    auto *results = new QTabWidget(this);
    results->addTab(m_summary, tr("Summary"));
    results->addTab(m_histogram, tr("Histogram"));
    results->addTab(m_boxPlot, tr("Box plot"));
    results->addTab(m_timeBands, tr("Time bands"));
    layout->addWidget(results, 2);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addButton(m_export, QDialogButtonBox::ActionRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &MonteCarloDialog::reject);
    layout->addWidget(buttons);

    m_summary->setColumnCount(2);
    m_summary->setHorizontalHeaderLabels({tr("Metric"), tr("Value")});
    m_summary->verticalHeader()->hide();
    m_summary->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_summary->setSelectionMode(QAbstractItemView::NoSelection);
    m_summary->horizontalHeader()->setStretchLastSection(true);

    QVector<const ModelElement *> literals;
    QVector<const ModelElement *> outputs;
    QVector<QPair<QString, LookupDefinition>> lookupDefinitions;
    if (m_document) {
        for (const ModelElement &element : m_document->document().model().elements()) {
            if (m_document->document().isScalarLiteralVariable(element.id()))
                literals.push_back(&element);
            if ((element.kind() == ElementKind::Stock || element.kind() == ElementKind::Variable
                    || element.kind() == ElementKind::Flow) && element.dimensions().isEmpty())
                outputs.push_back(&element);
            if (element.lookup())
                lookupDefinitions.push_back({element.displayName(), *element.lookup()});
        }
    }
    const auto byName = [](const ModelElement *left, const ModelElement *right) {
        return QString::localeAwareCompare(left->displayName(), right->displayName()) < 0;
    };
    std::sort(literals.begin(), literals.end(), byName);
    std::sort(outputs.begin(), outputs.end(), byName);
    m_parameters->setRowCount(literals.size());
    int row = 0;
    for (const ModelElement *element : literals) {
        auto *name = new QTableWidgetItem(element->displayName());
        name->setData(Qt::UserRole, element->nameKey());
        m_parameters->setItem(row, 0, name);
        auto *editor = new ParameterDistributionEditor(element->equation().toDouble(), element->simulationRange(), m_parameters);
        editor->setLookupDefinitions(lookupDefinitions);
        m_parameters->setCellWidget(row, 1, editor->takeKindCombo());
        m_parameters->setCellWidget(row, 2, editor);
        ++row;
    }
    const QString workbench = m_simulation ? m_simulation->workbenchNameKey() : QString();
    int selectedRow = -1;
    for (const ModelElement *element : outputs) {
        auto *item = new QListWidgetItem(element->displayName(), m_targets);
        item->setData(Qt::UserRole, element->nameKey());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
        if (element->nameKey() == workbench || (workbench.isEmpty() && selectedRow < 0 && element->kind() == ElementKind::Stock))
            selectedRow = m_targets->row(item);
    }
    if (selectedRow < 0 && m_targets->count() > 0)
        selectedRow = 0;
    if (selectedRow >= 0)
        m_targets->item(selectedRow)->setCheckState(Qt::Checked);

    connect(m_start, &QPushButton::clicked, this, &MonteCarloDialog::start);
    connect(m_export, &QPushButton::clicked, this, &MonteCarloDialog::exportResults);
    connect(m_cancel, &QPushButton::clicked, m_simulation, &SimulationController::cancel);
    connect(m_progress, &QProgressDialog::canceled, m_simulation, &SimulationController::cancel);
    connect(m_progress, &QProgressDialog::canceled, m_progress, &QProgressDialog::hide);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MonteCarloDialog::refreshResult);
    m_cancel->setEnabled(false);
    m_export->setEnabled(false);
    m_status->setText(tr("Configure the experiment and start."));
}

ExperimentSpec MonteCarloDialog::spec() const
{
    ExperimentSpec result;
    result.mode = ExperimentMode::MonteCarlo;
    result.sampleCount = m_sampleCount->value();
    for (int row = 0; row < m_parameters->rowCount(); ++row) {
        const auto *editor = qobject_cast<ParameterDistributionEditor *>(m_parameters->cellWidget(row, 2));
        if (!editor)
            continue;
        const QString nameKey = m_parameters->item(row, 0)->data(Qt::UserRole).toString();
        result.parameters.push_back({nameKey, m_parameters->item(row, 0)->text(), editor->spec()});
    }
    for (int row = 0; row < m_targets->count(); ++row) {
        const QListWidgetItem *item = m_targets->item(row);
        if (item->checkState() == Qt::Checked)
            result.targets.push_back(item->data(Qt::UserRole).toString());
    }
    return result;
}

void MonteCarloDialog::start()
{
    if (m_busy || !m_simulation)
        return;
    const ExperimentSpec experiment = spec();
    if (experiment.targets.isEmpty()) {
        QMessageBox::warning(this, tr("Monte Carlo simulation"), tr("Select at least one target variable."));
        return;
    }
    m_busy = true;
    m_start->setEnabled(false);
    m_cancel->setEnabled(true);
    clearResult();
    m_experimentSpec = experiment;
    const quint64 presentationGeneration = ++m_presentationGeneration;
    QPointer<MonteCarloDialog> guard(this);
    m_progress->setMaximum(experiment.sampleCount);
    m_progress->setValue(0);
    m_progress->setLabelText(tr("Cases: 0 / %1").arg(experiment.sampleCount));
    m_progress->show();
    m_status->setText(tr("Running the experiment..."));
    QCoreApplication::processEvents();
    const std::shared_ptr<const ExperimentResult> result = m_simulation->runExperimentSync(experiment);
    if (guard && presentationGeneration == m_presentationGeneration)
        showResult(result);
}

void MonteCarloDialog::updateProgress(int completedRuns, int totalRuns)
{
    m_progress->setMaximum(totalRuns);
    m_progress->setValue(completedRuns);
    m_progress->setLabelText(tr("Cases: %1 / %2").arg(completedRuns).arg(totalRuns));
}

void MonteCarloDialog::showResult(const std::shared_ptr<const ExperimentResult> &result)
{
    m_busy = false;
    m_start->setEnabled(true);
    m_cancel->setEnabled(false);
    m_experiment = result;
    m_export->setEnabled(result && !result->cases.isEmpty());
    if (result && m_progress->maximum() > 0)
        m_progress->setValue(m_progress->maximum());
    m_distribution = result ? analyzeDistribution(*result, m_experimentSpec.targets) : DistributionResult {};
    m_progress->hide();
    const QString previous = m_target->currentData().toString();
    {
        const QSignalBlocker blocker(m_target);
        m_target->clear();
        for (const TargetDistribution &target : m_distribution.targets)
            m_target->addItem(target.displayName, target.nameKey);
        const int previousIndex = m_target->findData(previous);
        m_target->setCurrentIndex(previousIndex >= 0 ? previousIndex : 0);
    }
    if (!result) {
        m_status->setText(tr("No experiment result."));
    } else if (result->status == SimulationRunStatus::Cancelled) {
        m_status->setText(tr("The experiment was cancelled. No partial distribution is shown."));
    } else {
        int completed = 0;
        for (const ExperimentCase &item : result->cases) {
            if (item.status == SimulationRunStatus::Completed)
                ++completed;
        }
        m_status->setText(tr("%1: %2 successful samples, %3 failed.")
                .arg(result->status == SimulationRunStatus::Completed ? tr("Completed") : tr("Completed with failures"))
                .arg(completed).arg(result->cases.size() - completed));
        if (!result->issues.isEmpty())
            m_status->setText(m_status->text() + QLatin1Char(' ') + result->issues.front().message);
        else if (!m_distribution.issues.isEmpty())
            m_status->setText(m_status->text() + QLatin1Char(' ') + m_distribution.issues.front().message);
    }
    refreshResult();
}

TargetDistribution MonteCarloDialog::currentTarget() const
{
    const QString key = m_target->currentData().toString();
    for (const TargetDistribution &target : m_distribution.targets) {
        if (target.nameKey == key)
            return target;
    }
    return {};
}

void MonteCarloDialog::refreshSummary()
{
    const TargetDistribution target = currentTarget();
    if (target.finalValues.isEmpty()) {
        m_summary->setRowCount(0);
        return;
    }
    const DistributionStatistics &stats = target.finalStatistics;
    const QVector<QPair<QString, double>> rows {
        {tr("Count"), static_cast<double>(stats.count)}, {tr("Mean"), stats.mean}, {tr("Std. deviation"), stats.standardDeviation},
        {tr("Standard error"), stats.standardError}, {tr("Minimum"), stats.minimum}, {tr("P05"), stats.p05},
        {tr("P25"), stats.p25}, {tr("Median (P50)"), stats.p50}, {tr("P75"), stats.p75}, {tr("P95"), stats.p95},
        {tr("Maximum"), stats.maximum}
    };
    m_summary->setRowCount(rows.size());
    for (int row = 0; row < rows.size(); ++row) {
        m_summary->setItem(row, 0, new QTableWidgetItem(rows[row].first));
        m_summary->setItem(row, 1, new QTableWidgetItem(number(rows[row].second)));
    }
}

void MonteCarloDialog::refreshResult()
{
    refreshSummary();
    const TargetDistribution target = currentTarget();
    m_histogram->setDistribution(target);
    m_boxPlot->setDistribution(target);
    m_timeBands->setDistribution(target);
}

void MonteCarloDialog::clearResult()
{
    m_experiment.reset();
    m_experimentSpec = {};
    m_distribution = {};
    m_export->setEnabled(false);
    {
        const QSignalBlocker blocker(m_target);
        m_target->clear();
    }
    m_summary->setRowCount(0);
    const TargetDistribution empty;
    m_histogram->setDistribution(empty);
    m_boxPlot->setDistribution(empty);
    m_timeBands->setDistribution(empty);
    m_status->setText(tr("Configure the experiment and start."));
}

void MonteCarloDialog::exportResults()
{
    if (!m_experiment || m_experiment->cases.isEmpty())
        return;
    QString fileName = QFileDialog::getSaveFileName(this, tr("Export Monte Carlo results"),
        QStringLiteral("monte-carlo.csv"), tr("CSV files (*.csv);;All files (*)"));
    if (fileName.isEmpty())
        return;
    if (QFileInfo(fileName).suffix().isEmpty())
        fileName += QStringLiteral(".csv");
    QString error;
    if (!qds::io::exportMonteCarloCsv(fileName, m_experimentSpec, *m_experiment, m_distribution, &error)) {
        QMessageBox::warning(this, tr("Export failed"), error);
        return;
    }
    m_status->setText(tr("Exported Monte Carlo CSV files."));
}

void MonteCarloDialog::reject()
{
    ++m_presentationGeneration;
    if (m_busy && m_simulation)
        m_simulation->cancel();
    m_busy = false;
    m_start->setEnabled(true);
    m_cancel->setEnabled(false);
    m_progress->hide();
    clearResult();
    hide();
}
