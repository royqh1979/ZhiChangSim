#pragma once

#include "SimulationController.h"

#include <QPointer>
#include <QWidget>

#include <optional>

class QComboBox;
class VariableComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QTableView;
class QTabWidget;
class CausesStripWidget;
class RunsCompareModel;
class SeriesTable;
class SimulationTableModel;
class TimeSeriesChartWidget;

class SimulationResultsWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SimulationResultsWidget(SimulationController *controller, QWidget *parent = nullptr);
    void showGraph();
    void showTable();
    void showCausesStrip();
    void showRunsCompare();
    void showRun(RunId id);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refreshRuns();
    void refreshWorkbench();
    void refreshLiveResults();
    void updateLiveDatasetItem(const std::shared_ptr<const SimulationRun> &liveRun);
    void refreshRunColors();
    void refreshTable();
    void refreshCauses(const QVector<SimulationRun> &loadedRuns, const QString &rootNameKey);
    std::optional<SimulationRun> currentRun() const;

    QPointer<SimulationController> m_controller;
    VariableComboBox *m_variableCombo;
    QComboBox *m_runCombo;
    QListWidget *m_datasetsList;
    QLabel *m_runStatusLabel;
    SimulationTableModel *m_tableModel;
    SeriesTable *m_table;
    QLabel *m_tableTitle;
    TimeSeriesChartWidget *m_chart;
    CausesStripWidget *m_causesStrip;
    RunsCompareModel *m_runsCompareModel;
    QTableView *m_runsCompareTable;
    QTabWidget *m_tabs;
    QSet<RunId> m_knownRuns;
    bool m_liveRefreshPending = false;
    bool m_refreshing = false;
};
