#pragma once

#include "SimulationController.h"

#include <QPointer>
#include <QWidget>

class DocumentController;
class VariableComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QTableView;
class QTableWidget;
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
    explicit SimulationResultsWidget(SimulationController *controller, DocumentController *document,
        QWidget *parent = nullptr);
    void showGraph();
    void showTable();
    void showCausesStrip();
    void showRunsCompare();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refreshRuns();
    void showRunContextMenu(const QPoint &position);
    void refreshModelVariables();
    void refreshWorkbench();
    void refreshLiveResults();
    void updateLiveDatasetItem(const std::shared_ptr<const SimulationRun> &liveRun);
    void refreshRunColors();
    void refreshRunToolTips();
    void refreshTable();
    void refreshInteractiveResults();
    void refreshCauses(const QVector<SimulationRun> &loadedRuns, const QString &rootNameKey);

    QPointer<SimulationController> m_controller;
    QPointer<DocumentController> m_document;
    QVector<qds::core::RunVariableInfo> m_modelVariables;
    VariableComboBox *m_variableCombo;
    QListWidget *m_datasetsList;
    QLabel *m_runStatusLabel;
    SimulationTableModel *m_tableModel;
    SeriesTable *m_table;
    QLabel *m_tableTitle;
    TimeSeriesChartWidget *m_chart;
    CausesStripWidget *m_causesStrip;
    RunsCompareModel *m_runsCompareModel;
    QLabel *m_compareStatusLabel;
    QTableView *m_runsCompareTable;
    QTabWidget *m_tabs;
    QTableWidget *m_interactiveResults;
    QTableWidget *m_editHistory;
    bool m_liveRefreshPending = false;
    bool m_refreshing = false;
};
