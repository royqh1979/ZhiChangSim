#include "MonteCarloDialog.h"

#include "DocumentController.h"
#include "LookupChoiceDistributionEditor.h"
#include "MonteCarloPlotWidget.h"
#include "ParameterDistributionEditor.h"
#include "SimulationController.h"

#include <io/ExperimentExport.h>

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSet>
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
    , m_lookupParameters(new QTableWidget(this))
    , m_sampleCount(new QSpinBox(this))
    , m_removeInvalid(new QPushButton(tr("Remove Invalid Parameter"), this))
    , m_pages(new QTabWidget(this))
    , m_export(new QPushButton(tr("Export..."), this))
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
    resize(760, 520);
    auto *startButton = new QPushButton(tr("Start Simulation"), this);
    startButton->setObjectName(QStringLiteral("monteCarloStart"));
    m_parameters->setObjectName(QStringLiteral("parametersTable"));
    m_lookupParameters->setObjectName(QStringLiteral("lookupParametersTable"));
    m_sampleCount->setObjectName(QStringLiteral("sampleCount"));
    m_removeInvalid->setObjectName(QStringLiteral("removeInvalidMonteCarloParameter"));
    m_removeInvalid->setToolTip(tr("Remove the selected unavailable parameter from the saved Monte Carlo configuration."));
    m_export->setObjectName(QStringLiteral("monteCarloExport"));
    m_status->setObjectName(QStringLiteral("monteCarloStatus"));
    m_target->setObjectName(QStringLiteral("monteCarloTarget"));
    m_summary->setObjectName(QStringLiteral("monteCarloSummary"));
    m_histogram->setObjectName(QStringLiteral("monteCarloHistogram"));
    m_boxPlot->setObjectName(QStringLiteral("monteCarloBoxPlot"));
    m_timeBands->setObjectName(QStringLiteral("monteCarloTimeBands"));
    if (m_document)
        m_timeBands->setTimeUnit(m_document->document().simulationSettings().timeUnit());
    for (MonteCarloPlotWidget *plot : {m_histogram, m_boxPlot, m_timeBands})
        plot->setMinimumHeight(120);
    for (QPushButton *button : {startButton, m_export, m_removeInvalid})
        button->setAutoDefault(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    m_pages->setObjectName(QStringLiteral("monteCarloPages"));
    auto *parameterPage = new QWidget(m_pages);
    auto *parameterLayout = new QVBoxLayout(parameterPage);
    parameterLayout->setContentsMargins(6, 6, 6, 6);
    parameterLayout->setSpacing(6);
    for (QTableWidget *table : {m_parameters, m_lookupParameters}) {
        table->setColumnCount(3);
        table->setHorizontalHeaderLabels({tr("Variable"), tr("Distribution"), tr("Distribution parameters")});
        table->verticalHeader()->hide();
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setAlternatingRowColors(true);
        table->setMinimumHeight(100);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        table->horizontalHeader()->setStretchLastSection(true);
    }
    parameterLayout->addWidget(m_parameters);
    auto *lookupLabel = new QLabel(tr("Lookup parameters"), parameterPage);
    parameterLayout->addWidget(lookupLabel);
    parameterLayout->addWidget(m_lookupParameters);
    auto *sampleLayout = new QHBoxLayout;
    sampleLayout->addWidget(new QLabel(tr("Sample count:"), this));
    m_sampleCount->setRange(1, 10000000);
    m_sampleCount->setValue(m_document ? m_document->document().monteCarloSettings().sampleCount : 10000);
    sampleLayout->addWidget(m_sampleCount);
    sampleLayout->addStretch();
    parameterLayout->addLayout(sampleLayout);
    auto *runLayout = new QHBoxLayout;
    runLayout->addWidget(m_removeInvalid);
    runLayout->addStretch();
    runLayout->addWidget(startButton);
    parameterLayout->addLayout(runLayout);
    m_pages->addTab(parameterPage, tr("Parameters"));

    auto *resultsPage = new QWidget(m_pages);
    auto *resultsLayout = new QVBoxLayout(resultsPage);
    resultsLayout->setContentsMargins(6, 6, 6, 6);
    resultsLayout->setSpacing(6);
    auto *resultLayout = new QHBoxLayout;
    resultLayout->addWidget(new QLabel(tr("Target:"), this));
    resultLayout->addWidget(m_target, 1);
    resultLayout->addWidget(m_export);
    resultsLayout->addLayout(resultLayout);
    auto *results = new QTabWidget(resultsPage);
    results->addTab(m_summary, tr("Summary"));
    results->addTab(m_histogram, tr("Histogram"));
    results->addTab(m_boxPlot, tr("Box plot"));
    results->addTab(m_timeBands, tr("Time bands"));
    resultsLayout->addWidget(results);
    m_pages->addTab(resultsPage, tr("Results"));
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    for (QAbstractButton *button : buttons->buttons()) {
        if (auto *pushButton = qobject_cast<QPushButton *>(button))
            pushButton->setAutoDefault(false);
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &MonteCarloDialog::reject);
    layout->addWidget(buttons);

    m_summary->setColumnCount(2);
    m_summary->setHorizontalHeaderLabels({tr("Metric"), tr("Value")});
    m_summary->verticalHeader()->hide();
    m_summary->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_summary->setSelectionMode(QAbstractItemView::NoSelection);
    m_summary->horizontalHeader()->setStretchLastSection(true);

    QVector<const ModelElement *> parameters;
    QVector<const ModelElement *> outputs;
    QVector<const Lookup *> lookupParameters;
    QVector<LookupTableOption> lookupDefinitions;
    QSet<QString> includedParameters;
    QSet<QString> includedLookupParameters;
    if (m_document) {
        for (const ModelElement &element : m_document->document().model().elements()) {
            if (element.kind() == ElementKind::Lookup && m_document->document().isModelParameter(element.id())) {
                lookupParameters.push_back(static_cast<const Lookup *>(&element));
                includedLookupParameters.insert(element.nameKey());
            }
            if (m_document->document().isModelParameter(element.id())
                && m_document->document().scalarLiteralTargetKind(element.id())) {
                parameters.push_back(&element);
                includedParameters.insert(element.nameKey());
            }
            if ((element.kind() == ElementKind::Stock || element.kind() == ElementKind::Variable
                    || element.kind() == ElementKind::Flow) && element.dimensions().isEmpty()) {
                outputs.push_back(&element);
            }
            if (element.lookup())
                lookupDefinitions.push_back({element.nameKey(), element.displayName(), *element.lookup()});
        }
    }
    const auto byName = [](const ModelElement *left, const ModelElement *right) {
        return QString::localeAwareCompare(left->displayName(), right->displayName()) < 0;
    };
    std::sort(parameters.begin(), parameters.end(), byName);
    std::sort(lookupParameters.begin(), lookupParameters.end(), byName);
    std::sort(outputs.begin(), outputs.end(), byName);
    QVector<QString> parameterKeys;
    for (const ModelElement *element : parameters)
        parameterKeys.push_back(element->nameKey());
    QStringList unavailableParameters;
    for (auto it = m_document->document().monteCarloSettings().parameters.constBegin();
         it != m_document->document().monteCarloSettings().parameters.constEnd(); ++it) {
        if (!includedParameters.contains(it.key()))
            unavailableParameters.push_back(it.key());
    }
    unavailableParameters.sort(Qt::CaseInsensitive);
    for (const QString &nameKey : unavailableParameters)
        parameterKeys.push_back(nameKey);
    m_parameters->setRowCount(parameterKeys.size());
    int row = 0;
    for (const QString &nameKey : parameterKeys) {
        const ModelElement *element = m_document->document().findByNameKey(nameKey);
        const bool available = element && m_document->document().isModelParameter(element->id())
            && m_document->document().scalarLiteralTargetKind(element->id()).has_value();
        auto *name = new QTableWidgetItem(element ? element->displayName() : nameKey);
        if (!available)
            name->setText(name->text() + tr(" (unavailable)"));
        name->setData(Qt::UserRole, nameKey);
        name->setData(Qt::UserRole + 1, available);
        m_parameters->setItem(row, 0, name);
        const double currentValue = element
            ? m_document->document().scalarLiteralTargetValue(element->id()).value_or(0.0) : 0.0;
        auto *editor = new ParameterDistributionEditor(currentValue,
            available ? element->parameterRange() : std::nullopt, m_parameters);
        editor->setLookupDefinitions(lookupDefinitions);
        const auto saved = m_document->document().monteCarloSettings().parameters.constFind(nameKey);
        if (saved != m_document->document().monteCarloSettings().parameters.constEnd())
            editor->setSpec(saved.value());
        connect(editor, &ParameterDistributionEditor::specChanged, this, &MonteCarloDialog::persistSettings);
        m_parameters->setCellWidget(row, 1, editor->takeKindCombo());
        m_parameters->setCellWidget(row, 2, editor);
        ++row;
    }
    QVector<QString> lookupParameterKeys;
    for (const Lookup *element : lookupParameters)
        lookupParameterKeys.push_back(element->nameKey());
    QStringList unavailableLookups;
    for (auto it = m_document->document().monteCarloSettings().lookupParameters.constBegin();
         it != m_document->document().monteCarloSettings().lookupParameters.constEnd(); ++it) {
        if (!includedLookupParameters.contains(it.key()))
            unavailableLookups.push_back(it.key());
    }
    unavailableLookups.sort(Qt::CaseInsensitive);
    for (const QString &nameKey : unavailableLookups)
        lookupParameterKeys.push_back(nameKey);
    m_lookupParameters->setRowCount(lookupParameterKeys.size());
    for (int row = 0; row < lookupParameterKeys.size(); ++row) {
        const QString nameKey = lookupParameterKeys[row];
        const ModelElement *element = m_document->document().findByNameKey(nameKey);
        const bool available = element && element->kind() == ElementKind::Lookup
            && m_document->document().isModelParameter(element->id());
        auto *name = new QTableWidgetItem(element ? element->displayName() : nameKey);
        if (!available)
            name->setText(name->text() + tr(" (unavailable)"));
        name->setData(Qt::UserRole, nameKey);
        name->setData(Qt::UserRole + 1, available);
        m_lookupParameters->setItem(row, 0, name);
        if (available) {
            const auto *lookup = static_cast<const Lookup *>(element);
            auto *editor = new LookupChoiceDistributionEditor(lookup->alternatives(), m_lookupParameters);
            const auto saved = m_document->document().monteCarloSettings().lookupParameters.constFind(nameKey);
            if (saved != m_document->document().monteCarloSettings().lookupParameters.constEnd())
                editor->setSpec(saved.value());
            connect(editor, &LookupChoiceDistributionEditor::specChanged, this, &MonteCarloDialog::persistSettings);
            m_lookupParameters->setCellWidget(row, 1, editor->takeKindCombo());
            m_lookupParameters->setCellWidget(row, 2, editor);
        } else {
            m_lookupParameters->setCellWidget(row, 1, new QLabel(tr("Unavailable"), m_lookupParameters));
            m_lookupParameters->setCellWidget(row, 2, new QLabel(tr("Saved configuration"), m_lookupParameters));
        }
    }
    lookupLabel->setVisible(!lookupParameterKeys.isEmpty());
    m_lookupParameters->setVisible(!lookupParameterKeys.isEmpty());
    const QString workbench = m_simulation ? m_simulation->workbenchNameKey() : QString();
    int selectedIndex = -1;
    for (const ModelElement *element : outputs) {
        m_target->addItem(element->displayName(), element->nameKey());
        if (element->nameKey() == workbench || (workbench.isEmpty() && selectedIndex < 0 && element->kind() == ElementKind::Stock))
            selectedIndex = m_target->count() - 1;
    }
    if (selectedIndex < 0 && m_target->count() > 0)
        selectedIndex = 0;
    m_target->setCurrentIndex(selectedIndex);

    connect(startButton, &QPushButton::clicked, this, &MonteCarloDialog::start);
    connect(m_removeInvalid, &QPushButton::clicked, this, &MonteCarloDialog::removeInvalidParameter);
    m_selectedParameters = m_parameters;
    connect(m_parameters, &QTableWidget::currentCellChanged, this, [this]() {
        m_selectedParameters = m_parameters;
        updateRemoveInvalidEnabled();
    });
    connect(m_lookupParameters, &QTableWidget::currentCellChanged, this, [this]() {
        m_selectedParameters = m_lookupParameters;
        updateRemoveInvalidEnabled();
    });
    updateRemoveInvalidEnabled();
    connect(m_export, &QPushButton::clicked, this, &MonteCarloDialog::exportResults);
    connect(m_sampleCount, &QSpinBox::editingFinished, this, &MonteCarloDialog::persistSettings);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MonteCarloDialog::refreshResult);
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
    for (int row = 0; row < m_lookupParameters->rowCount(); ++row) {
        const auto *editor = qobject_cast<LookupChoiceDistributionEditor *>(m_lookupParameters->cellWidget(row, 2));
        if (!editor)
            continue;
        const QString nameKey = m_lookupParameters->item(row, 0)->data(Qt::UserRole).toString();
        result.lookupParameters.push_back({nameKey, m_lookupParameters->item(row, 0)->text(), editor->spec()});
    }
    for (int row = 0; row < m_target->count(); ++row)
        result.targets.push_back(m_target->itemData(row).toString());
    return result;
}

void MonteCarloDialog::removeInvalidParameter()
{
    if (!m_selectedParameters)
        return;
    const int row = m_selectedParameters->currentRow();
    if (row < 0 || m_selectedParameters->item(row, 0)->data(Qt::UserRole + 1).toBool())
        return;
    m_selectedParameters->removeRow(row);
    persistSettings();
    updateRemoveInvalidEnabled();
}

void MonteCarloDialog::updateRemoveInvalidEnabled()
{
    const int row = m_selectedParameters ? m_selectedParameters->currentRow() : -1;
    m_removeInvalid->setEnabled(m_selectedParameters && row >= 0
        && !m_selectedParameters->item(row, 0)->data(Qt::UserRole + 1).toBool());
}

void MonteCarloDialog::persistSettings()
{
    if (!m_document)
        return;
    MonteCarloSettings settings;
    settings.sampleCount = m_sampleCount->value();
    for (int row = 0; row < m_parameters->rowCount(); ++row) {
        const auto *editor = qobject_cast<ParameterDistributionEditor *>(m_parameters->cellWidget(row, 2));
        if (editor)
            settings.parameters.insert(m_parameters->item(row, 0)->data(Qt::UserRole).toString(), editor->spec());
    }
    for (int row = 0; row < m_lookupParameters->rowCount(); ++row) {
        const QString nameKey = m_lookupParameters->item(row, 0)->data(Qt::UserRole).toString();
        if (const auto *editor = qobject_cast<LookupChoiceDistributionEditor *>(m_lookupParameters->cellWidget(row, 2))) {
            settings.lookupParameters.insert(nameKey, editor->spec());
        } else {
            const auto saved = m_document->document().monteCarloSettings().lookupParameters.constFind(nameKey);
            if (saved != m_document->document().monteCarloSettings().lookupParameters.constEnd())
                settings.lookupParameters.insert(nameKey, saved.value());
        }
    }
    m_document->setMonteCarloSettings(settings);
}

void MonteCarloDialog::start()
{
    if (!m_simulation)
        return;
    for (int row = 0; row < m_parameters->rowCount(); ++row) {
        const QTableWidgetItem *item = m_parameters->item(row, 0);
        if (!item->data(Qt::UserRole + 1).toBool()) {
            QMessageBox::warning(this, tr("Invalid model parameter"),
                tr("%1 is no longer a model parameter. Restore the declaration or remove the invalid parameter before starting.")
                    .arg(item->text()));
            return;
        }
    }
    for (int row = 0; row < m_lookupParameters->rowCount(); ++row) {
        const QTableWidgetItem *item = m_lookupParameters->item(row, 0);
        if (!item->data(Qt::UserRole + 1).toBool()) {
            QMessageBox::warning(this, tr("Invalid model parameter"),
                tr("%1 is no longer a model parameter. Restore the declaration or remove the invalid parameter before starting.")
                    .arg(item->text()));
            return;
        }
    }
    persistSettings();
    const ExperimentSpec experiment = spec();
    if (experiment.targets.isEmpty()) {
        QMessageBox::warning(this, tr("Monte Carlo simulation"), tr("Select at least one target variable."));
        return;
    }
    clearResult();
    m_experimentSpec = experiment;
    QPointer<MonteCarloDialog> guard(this);
    QProgressDialog progress(tr("Running Monte Carlo simulation"), tr("Cancel"), 0, experiment.sampleCount, this);
    progress.setObjectName(QStringLiteral("monteCarloProgress"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(0);
    if (QProgressBar *bar = progress.findChild<QProgressBar *>()) {
        bar->setFormat(QStringLiteral("%p%"));
        bar->setAlignment(Qt::AlignCenter);
        bar->setTextVisible(true);
    }
    progress.setValue(0);
    progress.setLabelText(tr("Cases: 0 / %1").arg(experiment.sampleCount));
    connect(m_simulation, &SimulationController::experimentProgress, &progress,
        [&progress](int completedRuns, int totalRuns) {
            progress.setMaximum(totalRuns);
            progress.setValue(completedRuns);
            progress.setLabelText(tr("Cases: %1 / %2").arg(completedRuns).arg(totalRuns));
        });
    connect(&progress, &QProgressDialog::canceled, m_simulation, &SimulationController::cancel);
    progress.show();
    m_status->setText(tr("Running the experiment..."));
    QCoreApplication::processEvents();
    const std::shared_ptr<const ExperimentResult> result = m_simulation->runExperimentSync(experiment);
    if (guard && guard->isVisible())
        showResult(result);
}

void MonteCarloDialog::showResult(const std::shared_ptr<const ExperimentResult> &result)
{
    if (result && result->status != SimulationRunStatus::Cancelled)
        m_pages->setCurrentIndex(1);
    m_experiment = result;
    m_export->setEnabled(result && !result->cases.isEmpty());
    m_distributionCache.clear();
    const DistributionResult analysis = analysisForTarget(m_target->currentData().toString());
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
        else if (!analysis.issues.isEmpty())
            m_status->setText(m_status->text() + QLatin1Char(' ') + analysis.issues.front().message);
    }
    refreshResult();
}

DistributionResult MonteCarloDialog::analysisForTarget(const QString &nameKey)
{
    if (!m_experiment || nameKey.isEmpty())
        return {};
    const auto cached = m_distributionCache.constFind(nameKey);
    if (cached != m_distributionCache.constEnd())
        return cached.value();
    const DistributionResult analysis = analyzeDistribution(*m_experiment, {nameKey});
    m_distributionCache.insert(nameKey, analysis);
    return analysis;
}

TargetDistribution MonteCarloDialog::currentTarget()
{
    const DistributionResult analysis = analysisForTarget(m_target->currentData().toString());
    return analysis.targets.isEmpty() ? TargetDistribution {} : analysis.targets.front();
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
    m_distributionCache.clear();
    m_export->setEnabled(false);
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
    DistributionResult distribution;
    for (const QString &target : m_experimentSpec.targets) {
        const DistributionResult analysis = analysisForTarget(target);
        distribution.targets.append(analysis.targets);
        distribution.issues.append(analysis.issues);
    }
    QString error;
    if (!qds::io::exportMonteCarloCsv(fileName, m_experimentSpec, *m_experiment, distribution, &error)) {
        QMessageBox::warning(this, tr("Export failed"), error);
        return;
    }
    m_status->setText(tr("Exported Monte Carlo CSV files."));
}

void MonteCarloDialog::reject()
{
    if (m_experiment && !m_experiment->cases.isEmpty()) {
        const QMessageBox::StandardButton answer = QMessageBox::question(this, tr("Close Monte Carlo simulation"),
            tr("Closing will clear the experiment results. Close anyway?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    if (m_simulation)
        m_simulation->cancel();
    clearResult();
    m_pages->setCurrentIndex(0);
    hide();
}
