#include "SimulationResultsWidget.h"

#include "CausesStripWidget.h"
#include "RunsCompareModel.h"
#include "SeriesTable.h"
#include "SimulationTableModel.h"
#include "TimeSeriesChartWidget.h"
#include "VariableComboBox.h"

#include <QChart>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineSeries>
#include <QListWidget>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableView>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

using qds::core::RunVariableInfo;

SimulationResultsWidget::SimulationResultsWidget(SimulationController *controller, QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
    , m_variableCombo(new VariableComboBox(this))
    , m_runCombo(new QComboBox(this))
    , m_datasetsList(new QListWidget(this))
    , m_runStatusLabel(new QLabel(this))
    , m_tableModel(new SimulationTableModel(this))
    , m_table(new SeriesTable)
    , m_tableTitle(new QLabel(this))
    , m_chart(new TimeSeriesChartWidget(this))
    , m_causesStrip(new CausesStripWidget(this))
    , m_runsCompareModel(new RunsCompareModel(this))
    , m_runsCompareTable(new QTableView(this))
    , m_tabs(new QTabWidget(this))
{
    m_variableCombo->setObjectName(QStringLiteral("workbenchVariableCombo"));
    m_runCombo->setObjectName(QStringLiteral("resultsRunCombo"));
    m_datasetsList->setObjectName(QStringLiteral("datasetsList"));
    m_runStatusLabel->setObjectName(QStringLiteral("runStatusLabel"));
    m_chart->setObjectName(QStringLiteral("resultsChart"));
    m_tableTitle->setObjectName(QStringLiteral("resultsTableTitle"));
    m_tableTitle->setAlignment(Qt::AlignCenter);

    auto *layout = new QVBoxLayout(this);
    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel(tr("Variable:"), this));
    controls->addWidget(m_variableCombo, 1);
    controls->addWidget(new QLabel(tr("Run:"), this));
    controls->addWidget(m_runCombo, 1);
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
    m_runsCompareTable->setObjectName(QStringLiteral("runsCompareTable"));
    m_runsCompareTable->setModel(m_runsCompareModel);
    m_runsCompareTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_runsCompareTable->setAlternatingRowColors(true);
    m_runsCompareTable->horizontalHeader()->setStretchLastSection(true);
    m_tabs->addTab(m_runsCompareTable, tr("Compare"));
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({180, 600});
    layout->addWidget(splitter, 1);

    connect(m_controller, &SimulationController::namedRunsChanged, this, &SimulationResultsWidget::refreshRuns);
    connect(m_controller, &SimulationController::liveRunReady, this, &SimulationResultsWidget::refreshLiveResults);
    connect(m_controller, &SimulationController::workbenchVariableChanged, this, &SimulationResultsWidget::refreshWorkbench);
    connect(m_controller, &QObject::destroyed, this, &SimulationResultsWidget::refreshRuns);
    connect(m_runCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_refreshing)
            refreshWorkbench();
    });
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
    m_tabs->setCurrentWidget(m_runsCompareTable);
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

void SimulationResultsWidget::showRun(RunId id)
{
    const int index = m_runCombo->findData(id);
    if (index >= 0)
        m_runCombo->setCurrentIndex(index);
}

void SimulationResultsWidget::refreshRuns()
{
    if (m_refreshing)
        return;
    m_refreshing = true;
    if (!m_controller) {
        m_runCombo->clear();
        m_datasetsList->clear();
        m_knownRuns.clear();
        m_refreshing = false;
        refreshWorkbench();
        return;
    }
    const RunId selected = m_runCombo->currentData().toULongLong();
    m_runCombo->clear();
    m_datasetsList->clear();
    int selectedIndex = -1;
    int firstLoadedIndex = -1;
    bool hasNewRun = false;
    for (const SimulationRun &run : m_controller->runs()) {
        hasNewRun = hasNewRun || !m_knownRuns.contains(run.id());
        m_runCombo->addItem(run.name(), run.id());
        if (run.id() == selected)
            selectedIndex = m_runCombo->count() - 1;
        if (firstLoadedIndex < 0 && m_controller->isRunLoaded(run.id()))
            firstLoadedIndex = m_runCombo->count() - 1;
        auto *item = new QListWidgetItem(run.name() + (m_controller->isOutdated(run) ? tr(" (older model)") : QString()), m_datasetsList);
        item->setData(Qt::UserRole, run.id());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_controller->isRunLoaded(run.id()) ? Qt::Checked : Qt::Unchecked);
    }
    m_runCombo->setCurrentIndex(!hasNewRun && selectedIndex >= 0 ? selectedIndex : firstLoadedIndex);
    m_runStatusLabel->clear();
    m_knownRuns.clear();
    for (const SimulationRun &run : m_controller->runs())
        m_knownRuns.insert(run.id());
    m_refreshing = false;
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
    const std::optional<SimulationRun> run = currentRun();
    const std::shared_ptr<const SimulationRun> liveRun = m_controller && m_controller->liveSimulationEnabled()
        ? m_controller->liveRun() : nullptr;
    updateLiveDatasetItem(liveRun);
    m_variableCombo->clear();
    if (!run && !liveRun) {
        m_tableModel->clear();
        m_tableTitle->setText(tr("No variable selected"));
        m_chart->setRuns({}, QString());
        m_causesStrip->setRuns({}, QString());
        m_runsCompareModel->clear();
        m_runStatusLabel->setText(tr("No completed runs"));
        refreshTable();
        m_refreshing = false;
        return;
    }

    QVector<RunVariableInfo> availableVariables;
    QSet<QString> seenNames;
    for (const SimulationRun &candidate : m_controller->runs()) {
        for (const RunVariableInfo &variable : candidate.variables()) {
            if (!variable.isLiteral() && !seenNames.contains(variable.nameKey())) {
                seenNames.insert(variable.nameKey());
                availableVariables.push_back(variable);
            }
        }
    }
    if (liveRun) {
        for (const RunVariableInfo &variable : liveRun->variables()) {
            if (!variable.isLiteral() && !seenNames.contains(variable.nameKey())) {
                seenNames.insert(variable.nameKey());
                availableVariables.push_back(variable);
            }
        }
    }
    std::sort(availableVariables.begin(), availableVariables.end(), [](const RunVariableInfo &left, const RunVariableInfo &right) {
        const int displayOrder = QString::localeAwareCompare(left.displayName(), right.displayName());
        return displayOrder != 0 ? displayOrder < 0 : left.nameKey() < right.nameKey();
    });
    int selectedIndex = -1;
    for (const RunVariableInfo &variable : availableVariables) {
        m_variableCombo->addItem(variable.displayName(), variable.nameKey());
        m_variableCombo->setItemData(m_variableCombo->count() - 1, static_cast<int>(variable.kind()), Qt::UserRole + 1);
        if (variable.nameKey() == m_controller->workbenchNameKey())
            selectedIndex = m_variableCombo->count() - 1;
        if (selectedIndex < 0 && m_controller->workbenchNameKey().isEmpty()
            && variable.kind() == qds::core::ElementKind::Stock)
            selectedIndex = m_variableCombo->count() - 1;
    }
    if (selectedIndex < 0 && m_controller->workbenchNameKey().isEmpty() && m_variableCombo->count() > 0)
        selectedIndex = 0;
    m_variableCombo->setCurrentIndex(selectedIndex);
    m_tableTitle->setText(selectedIndex >= 0 ? m_variableCombo->currentText() : tr("No variable selected"));
    const QString nameKey = selectedIndex >= 0
        ? m_variableCombo->currentData().toString()
        : m_controller->workbenchNameKey();
    if (selectedIndex >= 0 && m_controller->workbenchNameKey() != nameKey)
        m_controller->setWorkbenchVariableName(nameKey);
    QVector<SimulationRun> loadedRuns;
    for (const SimulationRun &candidate : m_controller->runs()) {
        if (m_controller->isRunLoaded(candidate.id()))
            loadedRuns.push_back(candidate);
    }
    const QVector<SimulationRun> displayedRuns = liveRun
        ? QVector<SimulationRun> {*liveRun} : loadedRuns;
    if (selectedIndex >= 0)
        m_tableModel->setRuns(displayedRuns, nameKey);
    else
        m_tableModel->clear();
    if (liveRun) {
        m_runStatusLabel->setText(tr("Live — %1 samples").arg(liveRun->times().size()));
    } else if (run) {
        m_runStatusLabel->setText(tr("%1 — %2 samples%3")
            .arg(run->name()).arg(run->times().size())
            .arg(m_controller->isOutdated(*run) ? tr(", older model") : QString()));
    }
    m_chart->setRuns(displayedRuns, nameKey);
    refreshRunColors();
    refreshCauses(displayedRuns, nameKey);
    QVector<SimulationRun> comparisonRuns = loadedRuns;
    if (liveRun)
        comparisonRuns.prepend(*liveRun);
    m_runsCompareModel->setRuns(comparisonRuns);
    refreshTable();
    m_refreshing = false;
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
}

std::optional<SimulationRun> SimulationResultsWidget::currentRun() const
{
    if (!m_controller)
        return std::nullopt;
    const RunId id = m_runCombo->currentData().toULongLong();
    const auto &runs = m_controller->runs();
    const auto found = std::find_if(runs.begin(), runs.end(), [id](const SimulationRun &run) {
        return run.id() == id;
    });
    return found == runs.end() ? std::nullopt : std::optional<SimulationRun>(*found);
}

