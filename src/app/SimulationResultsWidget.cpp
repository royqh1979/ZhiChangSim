#include "SimulationResultsWidget.h"

#include "CausesStripWidget.h"
#include "DocumentController.h"
#include "RunInputTooltip.h"
#include "RunsCompareModel.h"
#include "SeriesTable.h"
#include "SimulationTableModel.h"
#include "TimeSeriesChartWidget.h"
#include "VariableComboBox.h"

#include <QChart>
#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineSeries>
#include <QListWidget>
#include <QMenu>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

using qds::core::RunVariableInfo;

namespace {

QVector<RunVariableInfo> modelVariables(DocumentController *document)
{
    QVector<RunVariableInfo> variables;
    if (!document)
        return variables;
    for (const qds::core::ModelElement &element : document->document().model().elements()) {
        if ((element.kind() != qds::core::ElementKind::Stock && element.kind() != qds::core::ElementKind::Variable
                && element.kind() != qds::core::ElementKind::Flow) || !element.dimensions().isEmpty())
            continue;
        variables.push_back(RunVariableInfo(element.displayName(), element.nameKey(), element.unit(), element.kind(),
            document->document().scalarLiteralTargetKind(element.id())));
    }
    std::sort(variables.begin(), variables.end(), [](const RunVariableInfo &left, const RunVariableInfo &right) {
        const int order = QString::localeAwareCompare(left.displayName(), right.displayName());
        return order != 0 ? order < 0 : left.nameKey() < right.nameKey();
    });
    return variables;
}

bool sameVariables(const QVector<RunVariableInfo> &left, const QVector<RunVariableInfo> &right)
{
    if (left.size() != right.size())
        return false;
    for (int index = 0; index < left.size(); ++index) {
        if (left[index].displayName() != right[index].displayName()
            || left[index].nameKey() != right[index].nameKey() || left[index].unit() != right[index].unit()
            || left[index].kind() != right[index].kind() || left[index].inputKind() != right[index].inputKind())
            return false;
    }
    return true;
}

}

SimulationResultsWidget::SimulationResultsWidget(SimulationController *controller, DocumentController *document,
    QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
    , m_document(document)
    , m_variableCombo(new VariableComboBox(this))
    , m_datasetsList(new QListWidget(this))
    , m_runStatusLabel(new QLabel(this))
    , m_tableModel(new SimulationTableModel(this))
    , m_table(new SeriesTable)
    , m_tableTitle(new QLabel(this))
    , m_chart(new TimeSeriesChartWidget(this))
    , m_causesStrip(new CausesStripWidget(this))
    , m_runsCompareModel(new RunsCompareModel(this))
    , m_compareStatusLabel(new QLabel(this))
    , m_runsCompareTable(new QTableView(this))
    , m_tabs(new QTabWidget(this))
    , m_interactiveResults(new QTableWidget(m_tabs))
    , m_editHistory(new QTableWidget(m_tabs))
{
    m_tabs->setObjectName(QStringLiteral("resultsTabs"));
    m_variableCombo->setObjectName(QStringLiteral("workbenchVariableCombo"));
    m_datasetsList->setObjectName(QStringLiteral("datasetsList"));
    m_runStatusLabel->setObjectName(QStringLiteral("runStatusLabel"));
    m_chart->setObjectName(QStringLiteral("resultsChart"));
    m_tableTitle->setObjectName(QStringLiteral("resultsTableTitle"));
    m_tableTitle->setAlignment(Qt::AlignCenter);

    auto *layout = new QVBoxLayout(this);
    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel(tr("Variable:"), this));
    controls->addWidget(m_variableCombo, 1);
    layout->addLayout(controls);
    layout->addWidget(m_runStatusLabel);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(m_datasetsList);
    auto *tablePage = new QWidget(m_tabs);
    auto *tableLayout = new QVBoxLayout(tablePage);
    tableLayout->setContentsMargins(0, 0, 0, 0);
    tableLayout->setSpacing(0);
    tableLayout->addWidget(m_tableTitle);
    m_table->setObjectName(QStringLiteral("resultsTable"));
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAutomaticRowGrowth(false);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(true);
    tableLayout->addWidget(m_table);
    m_tabs->addTab(m_chart, tr("Chart"));
    m_tabs->addTab(tablePage, tr("Data"));
    m_tabs->addTab(m_causesStrip, tr("Causes"));
    m_compareStatusLabel->setObjectName(QStringLiteral("compareStatusLabel"));
    m_compareStatusLabel->setWordWrap(true);
    m_compareStatusLabel->hide();
    m_runsCompareTable->setObjectName(QStringLiteral("runsCompareTable"));
    m_runsCompareTable->setModel(m_runsCompareModel);
    m_runsCompareTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_runsCompareTable->setAlternatingRowColors(true);
    m_runsCompareTable->horizontalHeader()->setStretchLastSection(true);
    auto *comparePage = new QWidget(m_tabs);
    auto *compareLayout = new QVBoxLayout(comparePage);
    compareLayout->setContentsMargins(0, 0, 0, 0);
    compareLayout->setSpacing(0);
    compareLayout->addWidget(m_compareStatusLabel);
    compareLayout->addWidget(m_runsCompareTable);
    m_tabs->addTab(comparePage, tr("Compare Parameters"));
    m_interactiveResults->setObjectName(QStringLiteral("interactiveResultsTable"));
    m_interactiveResults->setColumnCount(6);
    m_interactiveResults->setHorizontalHeaderLabels({tr("Variable"), tr("Initial value"), tr("Current value"),
        tr("Hold"), tr("Change"), tr("Unit")});
    m_interactiveResults->horizontalHeader()->setStretchLastSection(true);
    m_editHistory->setObjectName(QStringLiteral("interactiveEditHistoryTable"));
    m_editHistory->setColumnCount(7);
    m_editHistory->setHorizontalHeaderLabels({tr("Step"), tr("Time"), tr("Variable"), tr("Action"), tr("Previous value"),
        tr("New value"), tr("Unit")});
    m_editHistory->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_editHistory->horizontalHeader()->setStretchLastSection(true);
    m_tabs->addTab(m_interactiveResults, tr("Results"));
    m_tabs->addTab(m_editHistory, tr("Edit history"));
    m_tabs->setTabVisible(m_tabs->indexOf(m_interactiveResults), false);
    m_tabs->setTabVisible(m_tabs->indexOf(m_editHistory), false);
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({180, 600});
    layout->addWidget(splitter, 1);

    connect(m_controller, &SimulationController::namedRunsChanged, this, &SimulationResultsWidget::refreshRuns);
    connect(m_controller, &SimulationController::liveRunReady, this, &SimulationResultsWidget::refreshLiveResults);
    connect(m_controller, &SimulationController::interactiveRunReady, this, &SimulationResultsWidget::refreshLiveResults);
    connect(m_controller, &SimulationController::interactiveSimulationChanged, this, [this](bool) {
        refreshRuns();
    });
    connect(m_controller, &SimulationController::workbenchVariableChanged, this, &SimulationResultsWidget::refreshWorkbench);
    connect(m_controller, &QObject::destroyed, this, &SimulationResultsWidget::refreshRuns);
    connect(m_document, &DocumentController::documentChanged, this, &SimulationResultsWidget::refreshModelVariables);
    connect(m_document, &DocumentController::documentChanged, this, &SimulationResultsWidget::refreshRunToolTips);
    connect(m_document, &QObject::destroyed, this, &SimulationResultsWidget::refreshModelVariables);
    connect(m_variableCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_refreshing && m_controller) {
            const std::optional<QString> selected = m_variableCombo->selectedNameKey();
            if (selected)
                m_controller->setWorkbenchVariableName(*selected);
        }
    });
    connect(m_datasetsList, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if (!m_refreshing && m_controller && item->data(Qt::UserRole).toULongLong() != 0)
            m_controller->setRunLoaded(item->data(Qt::UserRole).toULongLong(), item->checkState() == Qt::Checked);
    });
    m_datasetsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_datasetsList, &QListWidget::customContextMenuRequested,
        this, &SimulationResultsWidget::showRunContextMenu);
    connect(m_interactiveResults, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_refreshing || !m_controller || item->column() != 2)
            return;
        bool ok = false;
        const double value = item->text().toDouble(&ok);
        const auto issue = ok ? m_controller->setInteractiveCurrentValue(item->data(Qt::UserRole).toULongLong(), value)
            : std::optional<qds::core::ModelIssue>(qds::core::ModelIssue {QString(), qds::core::IssueSeverity::Error,
                tr("Interactive value must be a finite number"), QStringLiteral("invalid-interactive-value"), {}});
        if (issue) {
            m_runStatusLabel->setText(issue->message);
            refreshInteractiveResults();
        }
    });
    m_modelVariables = modelVariables(document);
    refreshRuns();
}

void SimulationResultsWidget::showGraph()
{
    m_tabs->setCurrentWidget(m_chart);
}

void SimulationResultsWidget::showTable()
{
    m_tabs->setCurrentIndex(1);
}

void SimulationResultsWidget::showCausesStrip()
{
    m_tabs->setCurrentWidget(m_causesStrip);
}

void SimulationResultsWidget::showRunsCompare()
{
    m_tabs->setCurrentWidget(m_runsCompareTable->parentWidget());
}

void SimulationResultsWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_liveRefreshPending)
        return;
    m_liveRefreshPending = false;
    refreshWorkbench();
}

void SimulationResultsWidget::refreshLiveResults()
{
    if (!isVisible()) {
        m_liveRefreshPending = true;
        return;
    }
    m_liveRefreshPending = false;
    refreshWorkbench();
}

void SimulationResultsWidget::refreshRuns()
{
    if (m_refreshing)
        return;
    m_refreshing = true;
    m_datasetsList->clear();
    if (m_controller) {
        for (const SimulationRun &run : m_controller->runs()) {
            auto *item = new QListWidgetItem(run.name() + (m_controller->isOutdated(run) ? tr(" (older model)") : QString()), m_datasetsList);
            item->setData(Qt::UserRole, run.id());
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(m_controller->isRunLoaded(run.id()) ? Qt::Checked : Qt::Unchecked);
        }
    }
    m_runStatusLabel->clear();
    m_refreshing = false;
    refreshWorkbench();
}

void SimulationResultsWidget::showRunContextMenu(const QPoint &position)
{
    if (!m_controller)
        return;
    QListWidgetItem *item = m_datasetsList->itemAt(position);
    if (!item)
        return;
    const RunId id = item->data(Qt::UserRole).toULongLong();
    QMenu menu(this);
    QAction *apply = menu.addAction(tr("Apply Model Parameters from Run"));
    apply->setObjectName(QStringLiteral("applyModelParametersFromRunAction"));
    apply->setToolTip(tr("Apply recorded values to the current Model Parameters. Available only for a loaded Current Run."));
    bool enabled = false;
    for (const RunCatalogEntry &entry : m_controller->runEntries()) {
        if (entry.id != id)
            continue;
        enabled = id != 0 && entry.loaded && entry.run && entry.revisionStatus == RunRevisionStatus::Current
            && !m_controller->isBusy() && !m_controller->interactiveSimulationEnabled();
        break;
    }
    apply->setEnabled(enabled);
    connect(apply, &QAction::triggered, &menu, [this, id]() {
        if (!m_controller)
            return;
        const std::optional<int> applied = m_controller->applyModelParametersFromRun(id);
        if (!applied) {
            m_runStatusLabel->setText(tr("The Model Parameters could not be applied."));
        } else if (*applied == 0) {
            m_runStatusLabel->setText(tr("No Model Parameter values changed."));
        } else {
            m_runStatusLabel->setText(tr("Applied %1 Model Parameter values from the Run.").arg(*applied));
        }
    });
    menu.exec(m_datasetsList->viewport()->mapToGlobal(position));
}

void SimulationResultsWidget::refreshModelVariables()
{
    const QVector<RunVariableInfo> variables = modelVariables(m_document);
    if (sameVariables(m_modelVariables, variables))
        return;
    m_modelVariables = variables;
    refreshWorkbench();
}

void SimulationResultsWidget::updateLiveDatasetItem(const std::shared_ptr<const SimulationRun> &liveRun)
{
    for (int row = 0; row < m_datasetsList->count(); ++row) {
        QListWidgetItem *item = m_datasetsList->item(row);
        if (item->data(Qt::UserRole).toULongLong() != 0)
            continue;
        if (!liveRun) {
            delete m_datasetsList->takeItem(row);
            return;
        }
        item->setText(liveRun->name());
        item->setCheckState(Qt::Checked);
        return;
    }
    if (!liveRun)
        return;
    auto *item = new QListWidgetItem(liveRun->name());
    item->setData(Qt::UserRole, qulonglong(0));
    item->setFlags((item->flags() & ~Qt::ItemIsUserCheckable) | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    item->setCheckState(Qt::Checked);
    m_datasetsList->insertItem(0, item);
}

void SimulationResultsWidget::refreshWorkbench()
{
    if (m_refreshing)
        return;
    m_refreshing = true;
    const QVector<RunVariableInfo> variables = modelVariables(m_document);
    if (!sameVariables(m_modelVariables, variables))
        m_modelVariables = variables;
    const std::shared_ptr<const SimulationRun> liveRun = m_controller && m_controller->liveSimulationEnabled()
        ? m_controller->liveRun() : nullptr;
    const std::shared_ptr<const SimulationRun> interactiveRun = m_controller
        && m_controller->interactiveSimulationEnabled() ? m_controller->interactiveRun() : nullptr;
    updateLiveDatasetItem(liveRun ? liveRun : interactiveRun);
    refreshRunToolTips();
    const QString workbenchName = m_controller ? m_controller->workbenchNameKey() : QString();
    m_variableCombo->clear();
    int selectedIndex = -1;
    for (const RunVariableInfo &variable : m_modelVariables) {
        m_variableCombo->addItem(variable.displayName(), variable.nameKey());
        m_variableCombo->setItemData(m_variableCombo->count() - 1, static_cast<int>(variable.kind()), Qt::UserRole + 1);
        if (variable.nameKey() == workbenchName)
            selectedIndex = m_variableCombo->count() - 1;
        if (selectedIndex < 0 && workbenchName.isEmpty() && variable.kind() == qds::core::ElementKind::Stock)
            selectedIndex = m_variableCombo->count() - 1;
    }
    if (selectedIndex < 0 && workbenchName.isEmpty() && m_variableCombo->count() > 0)
        selectedIndex = 0;
    m_variableCombo->setCurrentIndex(selectedIndex);
    m_tableTitle->setText(selectedIndex >= 0 ? m_variableCombo->currentText() : tr("No variable selected"));
    const QString nameKey = selectedIndex >= 0 ? m_variableCombo->currentData().toString() : workbenchName;
    if (m_controller && selectedIndex >= 0 && workbenchName != nameKey)
        m_controller->setWorkbenchVariableName(nameKey);

    QVector<SimulationRun> loadedRuns;
    if (m_controller) {
        for (const SimulationRun &candidate : m_controller->runs()) {
            if (m_controller->isRunLoaded(candidate.id()))
                loadedRuns.push_back(candidate);
        }
    }
    QVector<SimulationRun> tableRuns = loadedRuns;
    if (liveRun)
        tableRuns.prepend(SimulationRun(*liveRun));
    if (interactiveRun)
        tableRuns.prepend(SimulationRun(*interactiveRun));
    QVector<SimulationRun> plottedRuns = loadedRuns;
    if (liveRun)
        plottedRuns.push_back(*liveRun);
    if (interactiveRun)
        plottedRuns.push_back(*interactiveRun);
    if (selectedIndex >= 0)
        m_tableModel->setRuns(tableRuns, nameKey);
    else
        m_tableModel->clear();
    if (interactiveRun) {
        m_runStatusLabel->setText(tr("Interactive — step %1 / %2").arg(m_controller->interactiveCurrentStep())
            .arg(m_controller->interactiveTotalSteps()));
    } else if (liveRun) {
        m_runStatusLabel->setText(tr("Live — %1 samples").arg(liveRun->times().size()));
    } else if (loadedRuns.isEmpty()) {
        m_runStatusLabel->setText(tr("No completed runs"));
    } else {
        bool older = false;
        for (const SimulationRun &run : loadedRuns)
            older = older || m_controller->isOutdated(run);
        m_runStatusLabel->setText(tr("%1 loaded runs%2").arg(loadedRuns.size())
            .arg(older ? tr(", older model") : QString()));
    }
    m_chart->setRuns(plottedRuns, nameKey);
    m_chart->applyRunPresentation(m_controller);
    refreshRunColors();
    refreshCauses(plottedRuns, nameKey);
    if (m_controller && m_document) {
        m_runsCompareModel->setRuns(tableRuns, m_document->document(), *m_controller);
        m_compareStatusLabel->setText(m_runsCompareModel->statusMessage());
        m_compareStatusLabel->setVisible(!m_compareStatusLabel->text().isEmpty());
    } else {
        m_runsCompareModel->clear();
        m_compareStatusLabel->clear();
        m_compareStatusLabel->hide();
    }
    refreshInteractiveResults();
    refreshTable();
    m_refreshing = false;
}

void SimulationResultsWidget::refreshInteractiveResults()
{
    if (!m_controller || !m_document)
        return;
    const bool active = m_controller->interactiveSimulationEnabled();
    const int resultsIndex = m_tabs->indexOf(m_interactiveResults);
    if (resultsIndex >= 0)
        m_tabs->setTabVisible(resultsIndex, active);
    const int historyIndex = m_tabs->indexOf(m_editHistory);
    if (historyIndex >= 0)
        m_tabs->setTabVisible(historyIndex, active);
    const bool wasRefreshing = m_refreshing;
    m_refreshing = true;
    m_interactiveResults->setRowCount(0);
    m_editHistory->setRowCount(0);
    if (!active) {
        m_refreshing = wasRefreshing;
        return;
    }
    const std::shared_ptr<const SimulationRun> run = m_controller->interactiveRun();
    m_interactiveResults->setRowCount(m_modelVariables.size());
    for (int row = 0; row < m_modelVariables.size(); ++row) {
        const RunVariableInfo &variable = m_modelVariables[row];
        const qds::core::ModelElement *element = m_document->document().findByNameKey(variable.nameKey());
        if (!element)
            continue;
        const std::optional<double> current = m_controller->interactiveCurrentValue(element->id());
        const QVector<double> series = run ? run->series(variable.nameKey()) : QVector<double> {};
        const std::optional<double> initial = series.isEmpty() ? std::nullopt : std::optional<double>(series.first());
        auto *name = new QTableWidgetItem(variable.displayName());
        name->setData(Qt::UserRole, static_cast<qulonglong>(element->id()));
        m_interactiveResults->setItem(row, 0, name);
        m_interactiveResults->setItem(row, 1, new QTableWidgetItem(initial
            ? QString::number(*initial, 'g', 12) : QString()));
        auto *value = new QTableWidgetItem(current ? QString::number(*current, 'g', 12) : QString());
        value->setData(Qt::UserRole, static_cast<qulonglong>(element->id()));
        m_interactiveResults->setItem(row, 2, value);
        const bool held = m_controller->isInteractiveCurrentValueHeld(element->id());
        auto *hold = new QToolButton(m_interactiveResults);
        hold->setObjectName(QStringLiteral("interactiveHoldButton"));
        hold->setCursor(Qt::PointingHandCursor);
        hold->setCheckable(true);
        hold->setChecked(held);
        hold->setIcon(QIcon(held ? QStringLiteral(":/icons/hold.svg") : QStringLiteral(":/icons/unhold.svg")));
        hold->setToolTip(held ? tr("Unhold current value") : tr("Hold current value"));
        m_interactiveResults->setCellWidget(row, 3, hold);
        const qds::core::EntityId id = element->id();
        connect(hold, &QToolButton::clicked, this, [this, id]() {
            if (!m_controller)
                return;
            const auto issue = m_controller->isInteractiveCurrentValueHeld(id)
                ? m_controller->unholdInteractiveCurrentValue(id) : m_controller->holdInteractiveCurrentValue(id);
            if (issue)
                m_runStatusLabel->setText(issue->message);
        });
        m_interactiveResults->setItem(row, 4, new QTableWidgetItem(initial && current
            ? QString::number(*current - *initial, 'g', 12) : QString()));
        m_interactiveResults->setItem(row, 5, new QTableWidgetItem(variable.unit()));
    }
    const QVector<qds::core::InteractiveEditEntry> entries = m_controller->interactiveEditLog();
    m_editHistory->setRowCount(entries.size());
    const qds::core::SimulationSettings settings = m_document->document().simulationSettings();
    for (int row = 0; row < entries.size(); ++row) {
        const auto &entry = entries[row];
        const qds::core::ModelElement *element = m_document->document().findByNameKey(entry.nameKey);
        const double time = std::min(settings.finalTime(), settings.initialTime() + entry.stepIndex * settings.timeStep());
        QString action;
        const bool valueChanged = entry.previousValue != entry.newValue;
        if (entry.previousHeld != entry.newHeld) {
            if (entry.newHeld)
                action = valueChanged ? tr("Set + Hold") : tr("Hold");
            else
                action = valueChanged ? tr("Set + Unhold") : tr("Unhold");
        } else {
            action = tr("Set");
        }
        m_editHistory->setItem(row, 0, new QTableWidgetItem(QString::number(entry.stepIndex)));
        m_editHistory->setItem(row, 1, new QTableWidgetItem(QString::number(time, 'g', 12)));
        m_editHistory->setItem(row, 2, new QTableWidgetItem(element ? element->displayName() : entry.nameKey));
        m_editHistory->setItem(row, 3, new QTableWidgetItem(action));
        m_editHistory->setItem(row, 4, new QTableWidgetItem(QString::number(entry.previousValue, 'g', 12)));
        m_editHistory->setItem(row, 5, new QTableWidgetItem(QString::number(entry.newValue, 'g', 12)));
        m_editHistory->setItem(row, 6, new QTableWidgetItem(element ? element->unit() : QString()));
    }
    m_refreshing = wasRefreshing;
}

void SimulationResultsWidget::refreshTable()
{
    const int columnCount = qMax(1, m_tableModel->columnCount());
    m_table->setColumnCount(columnCount);
    QStringList headers;
    for (int column = 0; column < columnCount; ++column)
        headers.push_back(m_tableModel->headerData(column, Qt::Horizontal).toString());
    m_table->setHorizontalHeaderLabels(headers);
    QVector<QStringList> rows;
    rows.reserve(m_tableModel->rowCount());
    for (int row = 0; row < m_tableModel->rowCount(); ++row) {
        QStringList values;
        for (int column = 0; column < m_tableModel->columnCount(); ++column)
            values.push_back(m_tableModel->data(m_tableModel->index(row, column)).toString());
        rows.push_back(std::move(values));
    }
    m_table->setRows(rows);
}

void SimulationResultsWidget::refreshRunToolTips()
{
    for (int row = 0; row < m_datasetsList->count(); ++row) {
        QListWidgetItem *item = m_datasetsList->item(row);
        const RunId id = item->data(Qt::UserRole).toULongLong();
        std::shared_ptr<const SimulationRun> run;
        if (id == 0 && m_controller) {
            run = m_controller->liveSimulationEnabled() ? m_controller->liveRun() : m_controller->interactiveRun();
        } else if (m_controller) {
            for (const RunCatalogEntry &entry : m_controller->runEntries()) {
                if (entry.id == id && entry.loaded && entry.run) {
                    run = entry.run;
                    break;
                }
            }
        }
        item->setToolTip(run ? runInputToolTip(*run, m_document ? &m_document->document() : nullptr,
            palette().color(QPalette::Highlight)) : QString());
    }
}

void SimulationResultsWidget::refreshRunColors()
{
    const QList<QtCharts::QAbstractSeries *> seriesList = m_chart->chart()->series();
    for (int row = 0; row < m_datasetsList->count(); ++row) {
        QListWidgetItem *item = m_datasetsList->item(row);
        QColor color;
        for (QtCharts::QAbstractSeries *series : seriesList) {
            if (series->property("runId").toULongLong() != item->data(Qt::UserRole).toULongLong())
                continue;
            if (auto *line = qobject_cast<QtCharts::QLineSeries *>(series))
                color = line->pen().color();
            break;
        }
        if (!color.isValid()) {
            item->setIcon(QIcon());
            continue;
        }
        QPixmap swatch(12, 12);
        swatch.fill(color);
        item->setIcon(QIcon(swatch));
    }
}

void SimulationResultsWidget::refreshCauses(const QVector<SimulationRun> &loadedRuns, const QString &rootNameKey)
{
    m_causesStrip->setRuns(loadedRuns, rootNameKey);
    m_causesStrip->applyRunPresentation(m_controller);
}

