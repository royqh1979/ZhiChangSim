#include "SimulationResultsWidget.h"

#include "CausesStripWidget.h"
#include "DocumentController.h"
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
            document->document().isScalarLiteralVariable(element.id())));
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
            || left[index].kind() != right[index].kind() || left[index].isLiteral() != right[index].isLiteral())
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
    , m_runsCompareTable(new QTableView(this))
    , m_tabs(new QTabWidget(this))
{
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
    connect(m_document, &DocumentController::documentChanged, this, &SimulationResultsWidget::refreshModelVariables);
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
    updateLiveDatasetItem(liveRun);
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
        tableRuns.prepend(*liveRun);
    QVector<SimulationRun> plottedRuns = loadedRuns;
    if (liveRun)
        plottedRuns.push_back(*liveRun);
    if (selectedIndex >= 0)
        m_tableModel->setRuns(tableRuns, nameKey);
    else
        m_tableModel->clear();
    if (liveRun) {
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
    m_runsCompareModel->setRuns(tableRuns);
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
    m_causesStrip->applyRunPresentation(m_controller);
}

