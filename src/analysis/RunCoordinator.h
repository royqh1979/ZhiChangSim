#pragma once

#include <DocumentEditor.h>
#include <core/simulation/Simulation.h>
#include <core/experiment/Experiment.h>
#include <core/sensitivity/Sensitivity.h>

#include <QObject>
#include <QPointer>

#include <atomic>
#include <memory>
#include <optional>

class QThread;

namespace qds::analysis {

struct RunOptions {
    std::optional<core::SimulationSettings> settings;
    core::SimulationLiteralValues parameterValues;
    QHash<QString, QString> lookupChoices;
    std::optional<quint32> randomSeed;
    bool assertionsEnabled = false;
    QString label;
    QStringList targets;
};

struct RunRequest {
    std::shared_ptr<const core::SimulationPlan> plan;
    std::shared_ptr<const core::DataSnapshot> dataSnapshot;
    std::shared_ptr<const core::SimulationDataOptions> dataOptions;
    std::shared_ptr<const core::SimulationLookupValues> lookupValues;
    core::SimulationLiteralValues literalValues;
    QVector<core::SimulationRunLookupChoice> lookupChoices;
    quint64 definitionRevision = 0;
    QVector<core::RunVariableInfo> variables;
    QHash<QString, QVector<QString>> causes;
    RunOptions options;
};

class RunCoordinator : public QObject
{
    Q_OBJECT

public:
    explicit RunCoordinator(DocumentEditor *editor, QObject *parent = nullptr);
    ~RunCoordinator() override;

    bool start(const RunOptions &options, const QString &externalDataBaseDirectory, QString *errorMessage = nullptr);
    bool startExperiment(const core::ExperimentSpec &spec, const RunOptions &options,
        const QString &externalDataBaseDirectory, QString *errorMessage = nullptr);
    bool startSensitivity(const QStringList &targets, const RunOptions &options,
        const QString &externalDataBaseDirectory, QString *errorMessage = nullptr);
    void cancel();
    void reset();
    bool isBusy() const;
    quint64 generation() const { return m_generation; }
    std::shared_ptr<const RunRequest> activeRequest() const { return m_activeRequest; }
    quint64 compilationCount() const { return m_compilationCount; }
    quint64 externalDataAnalysisCount() const { return m_externalDataAnalysisCount; }
    quint64 externalFileReadCount() const { return m_externalFileReadCount; }
    quint64 dataPreparationCount() const { return m_dataPreparationCount; }
    const QHash<QString, core::DataSeries> &externalSeries() const { return m_cachedExternalSeries; }

signals:
    void busyChanged(bool busy);
    void compilationFailed(const QVector<core::ModelIssue> &issues);
    void finished(std::shared_ptr<const core::SimulationRun> run, quint64 generation);
    void experimentProgress(int completed, int total);
    void experimentFinished(std::shared_ptr<const core::ExperimentResult> result, quint64 generation);
    void sensitivityFinished(std::shared_ptr<const core::SensitivityResult> result, quint64 generation);

private:
    struct CacheKey {
        quint64 planRevision = 0;
        bool assertionsEnabled = false;
        core::SimulationSettings settings;
        bool operator==(const CacheKey &other) const;
    };

    bool prepare(const RunOptions &options, const QString &baseDirectory, QString *errorMessage);
    void workerFinished(std::shared_ptr<const core::SimulationRun> run, quint64 generation);
    void experimentWorkerFinished(std::shared_ptr<const core::ExperimentResult> result, quint64 generation);
    void sensitivityWorkerFinished(std::shared_ptr<const core::SensitivityResult> result, quint64 generation);
    void threadFinished(quint64 generation);

    QPointer<DocumentEditor> m_editor;
    std::shared_ptr<const RunRequest> m_activeRequest;
    std::shared_ptr<const core::ExperimentSpec> m_activeExperiment;
    std::shared_ptr<const core::SimulationPlan> m_cachedPlan;
    std::shared_ptr<const core::DataSnapshot> m_cachedDataSnapshot;
    std::shared_ptr<const core::SimulationDataOptions> m_cachedDataOptions;
    std::shared_ptr<const core::SimulationLookupValues> m_cachedLookupValues;
    QHash<QString, core::DataSeries> m_cachedExternalSeries;
    std::optional<CacheKey> m_cachedKey;
    quint64 m_cachedDefinitionRevision = 0;
    QPointer<QThread> m_thread;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
    quint64 m_generation = 0;
    bool m_busy = false;
    quint64 m_compilationCount = 0;
    quint64 m_externalDataAnalysisCount = 0;
    quint64 m_externalFileReadCount = 0;
    quint64 m_dataPreparationCount = 0;
};

} // namespace qds::analysis
