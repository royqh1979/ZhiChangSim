#pragma once

#include <core/experiment/Distribution.h>
#include <core/experiment/Experiment.h>

#include <QDialog>
#include <QHash>
#include <QPointer>

class DocumentController;
class MonteCarloPlotWidget;
class QComboBox;
class QLabel;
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

    void showResult(const std::shared_ptr<const qds::core::ExperimentResult> &result);

protected:
    void reject() override;

private:
    qds::core::ExperimentSpec spec() const;
    void persistSettings();
    void start();
    void removeInvalidParameter();
    void updateRemoveInvalidEnabled();
    void clearResult();
    void exportResults();
    void refreshResult();
    void refreshSummary();
    qds::core::TargetDistribution currentTarget();
    qds::core::DistributionResult analysisForTarget(const QString &nameKey);

    QPointer<DocumentController> m_document;
    QPointer<SimulationController> m_simulation;
    QTableWidget *m_parameters;
    QTableWidget *m_lookupParameters;
    QTableWidget *m_selectedParameters = nullptr;
    QSpinBox *m_sampleCount;
    QPushButton *m_removeInvalid;
    QTabWidget *m_pages;
    QPushButton *m_export;
    QLabel *m_status;
    QComboBox *m_target;
    QTableWidget *m_summary;
    MonteCarloPlotWidget *m_histogram;
    MonteCarloPlotWidget *m_boxPlot;
    MonteCarloPlotWidget *m_timeBands;
    std::shared_ptr<const qds::core::ExperimentResult> m_experiment;
    qds::core::ExperimentSpec m_experimentSpec;
    QHash<QString, qds::core::DistributionResult> m_distributionCache;
};
