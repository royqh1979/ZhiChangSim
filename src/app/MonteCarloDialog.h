#pragma once

#include <core/experiment/Distribution.h>
#include <core/experiment/Experiment.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class MonteCarloPlotWidget;
class QComboBox;
class QLabel;
class QListWidget;
class QProgressDialog;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class SimulationController;

class MonteCarloDialog : public QDialog
{
    Q_OBJECT

public:
    MonteCarloDialog(DocumentController *document, SimulationController *simulation, QWidget *parent = nullptr);

    void updateProgress(int completedRuns, int totalRuns);
    void showResult(const std::shared_ptr<const qds::core::ExperimentResult> &result);

protected:
    void reject() override;

private:
    qds::core::ExperimentSpec spec() const;
    void start();
    void clearResult();
    void exportResults();
    void refreshResult();
    void refreshSummary();
    qds::core::TargetDistribution currentTarget() const;

    QPointer<DocumentController> m_document;
    QPointer<SimulationController> m_simulation;
    QTableWidget *m_parameters;
    QListWidget *m_targets;
    QSpinBox *m_sampleCount;
    QPushButton *m_start;
    QPushButton *m_cancel;
    QPushButton *m_export;
    QProgressDialog *m_progress;
    QLabel *m_status;
    QComboBox *m_target;
    QTableWidget *m_summary;
    MonteCarloPlotWidget *m_histogram;
    MonteCarloPlotWidget *m_boxPlot;
    MonteCarloPlotWidget *m_timeBands;
    std::shared_ptr<const qds::core::ExperimentResult> m_experiment;
    qds::core::ExperimentSpec m_experimentSpec;
    qds::core::DistributionResult m_distribution;
    quint64 m_presentationGeneration = 0;
    bool m_busy = false;
};
