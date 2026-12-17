#pragma once

#include <core/simulation/Simulation.h>
#include <core/experiment/Experiment.h>
#include <core/sensitivity/Sensitivity.h>

#include <QColor>
#include <QObject>
#include <QHash>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QVector>

#include <atomic>
#include <memory>
#include <optional>

class DocumentController;
class QThread;
class SimulationRunRequest;
namespace qds::analysis { class RunCoordinator; }

using qds::core::RunId;
using qds::core::SimulationRun;

enum class RunRevisionStatus {
    Current,
    Outdated,
    Unknown
};

struct RunPresentation {
    QColor color;
    Qt::PenStyle lineStyle = Qt::SolidLine;
};

struct RunCatalogEntry {
    RunId id = 0;
    RunPresentation presentation;
    QString displayName;
    QString filePath;
    bool loaded = false;
    bool loadFailed = false;
    std::shared_ptr<const SimulationRun> run;
    RunRevisionStatus revisionStatus = RunRevisionStatus::Unknown;
    QString diagnostic;
    QByteArray contentHash;
};

struct RunOperationResult {
    RunId id = 0;
    bool success = false;
    QString error;
};

enum class SimulationSessionStatus {
    Idle,
    Compiling,
    Running,
    Cancelling,
    Completed,
    Cancelled,
    Failed
};

class SimulationController : public QObject
{
    Q_OBJECT

public:
    explicit SimulationController(DocumentController *documentController, QObject *parent = nullptr);
    ~SimulationController() override;

    bool start(const QString &runName, bool overwrite = false, const QString &externalDataBaseDirectory = {});
    bool startSensitivity(const QVector<qds::core::EntityId> &targets,
        const QString &externalDataBaseDirectory = {});
    bool startExperiment(const qds::core::ExperimentSpec &spec, const QString &externalDataBaseDirectory = {});
    std::shared_ptr<const qds::core::ExperimentResult> runExperimentSync(const qds::core::ExperimentSpec &spec,
        const QString &externalDataBaseDirectory = {});
    void cancel();
    void reset();

    bool setAssertionCheckingEnabled(bool enabled);
    bool assertionCheckingEnabled() const { return m_assertionCheckingEnabled; }
    bool setLiveSimulationEnabled(bool enabled);
    bool liveSimulationEnabled() const { return m_liveSimulationEnabled; }
    bool requestLiveRun();
    quint32 liveSessionSeed() const { return m_liveSessionSeed; }
    std::shared_ptr<const SimulationRun> liveRun() const { return m_liveRun; }

    bool setInteractiveSimulationEnabled(bool enabled);
    bool interactiveSimulationEnabled() const { return m_interactiveSession != nullptr; }
    bool advanceInteractive(quint64 stepCount);
    bool rewindInteractive(quint64 stepCount);
    std::optional<qds::core::ModelIssue> setInteractiveCurrentValue(qds::core::EntityId id, double value);
    std::optional<qds::core::ModelIssue> holdInteractiveCurrentValue(qds::core::EntityId id);
    std::optional<qds::core::ModelIssue> unholdInteractiveCurrentValue(qds::core::EntityId id);
    bool isInteractiveCurrentValueHeld(qds::core::EntityId id) const;
    std::optional<double> interactiveCurrentValue(qds::core::EntityId id) const;
    std::shared_ptr<const SimulationRun> interactiveRun() const { return m_interactiveRun; }
    double interactiveCurrentTime() const;
    quint64 interactiveCurrentStep() const;
    quint64 interactiveTotalSteps() const;
    QVector<qds::core::InteractiveEditEntry> interactiveEditLog() const;
    bool interactiveBranchSnapshotted() const;
    RunId takeSnapshot();

    SimulationSessionStatus status() const { return m_status; }
    bool isBusy() const;
    quint64 compilationCount() const { return m_compilationCount; }
    quint64 dataPreparationCount() const { return m_dataPreparationCount; }
    quint64 externalDataAnalysisCount() const { return m_externalDataAnalysisCount; }
    quint64 externalFileReadCount() const { return m_externalFileReadCount; }
    QVector<SimulationRun> runs() const;
    const QVector<RunCatalogEntry> &runEntries() const { return m_entries; }
    RunPresentation runPresentation(RunId id) const;
    std::shared_ptr<const qds::core::SimulationRun> lastRun() const { return m_lastRun; }
    const QString &lastRunName() const { return m_lastRunName; }
    RunId lastRunId() const { return m_lastRunId; }
    bool hasRunName(const QString &name) const;
    bool isOutdated(const SimulationRun &run) const;
    RunRevisionStatus revisionStatus(const SimulationRun &run) const;
    std::optional<int> applyModelParametersFromRun(RunId id);
    bool setRunLoaded(RunId id, bool loaded, QString *errorMessage = nullptr);
    bool isRunLoaded(RunId id) const;
    bool reloadRun(RunId id, QString *errorMessage = nullptr);
    bool renameRun(RunId id, const QString &name, QString *errorMessage = nullptr);
    QVector<RunOperationResult> deleteRuns(const QVector<RunId> &ids);
    void refreshRuns();
    void configureDocument(const QString &modelFileName, bool customDirectory, const QString &directory);
    void documentSaved(const QString &modelFileName);
    bool setResultsDirectory(bool customDirectory, const QString &directory, QString *errorMessage = nullptr);
    QString resultsDirectory() const { return m_resultsDirectory; }
    bool usesCustomResultsDirectory() const { return m_customResultsDirectory; }
    QString configuredResultsDirectory() const { return m_configuredResultsDirectory; }
    qds::core::EntityId workbenchVariable() const { return m_workbenchVariable; }
    const QString &workbenchNameKey() const { return m_workbenchNameKey; }
    void setWorkbenchVariable(qds::core::EntityId id);
    void setWorkbenchVariableName(const QString &nameKey);

signals:
    void statusChanged(SimulationSessionStatus status);
    void busyChanged(bool busy);
    void runTerminated(std::shared_ptr<const qds::core::SimulationRun> run);
    void sensitivityTerminated(std::shared_ptr<const qds::core::SensitivityResult> result);
    void experimentProgress(int completedRuns, int totalRuns);
    void experimentTerminated(std::shared_ptr<const qds::core::ExperimentResult> result);
    void assertionCheckingChanged(bool enabled);
    void liveSimulationChanged(bool enabled);
    void liveRunReady(std::shared_ptr<const qds::core::SimulationRun> run);
    void interactiveSimulationChanged(bool enabled);
    void interactiveRunReady(std::shared_ptr<const qds::core::SimulationRun> run);
    void namedRunsChanged();
    void workbenchVariableChanged();
    void compilationFailed(const QVector<qds::core::ModelIssue> &issues);
    void assertionIssuesDetected(const QVector<qds::core::ModelIssue> &issues, const QString &runName);
    void errorOccurred(const QString &message);

private:
    void setStatus(SimulationSessionStatus status);
    enum class AnalysisPreparation {
        New,
        Existing
    };

    bool startInternal(const QString &runName, bool overwrite, const QString &externalDataBaseDirectory,
        const QStringList &sensitivityTargets);
    bool prepareSimulationPlan(const QString &externalDataBaseDirectory, AnalysisPreparation preparation);
    void launchWorker(QObject *worker, QThread *thread, quint64 generation);
    void workerFinished(std::shared_ptr<const qds::core::SimulationRun> run, quint64 generation);
    void liveWorkerFinished(std::shared_ptr<const qds::core::SimulationRun> run, quint64 generation);
    void stopActiveTask();
    void sensitivityWorkerFinished(std::shared_ptr<const qds::core::SensitivityResult> result, quint64 generation);
    void experimentWorkerFinished(std::shared_ptr<const qds::core::ExperimentResult> result, quint64 generation);
    void workerThreadFinished(quint64 generation);
    int entryIndex(RunId id) const;
    int nameIndex(const QString &name) const;
    RunPresentation allocateRunPresentation() const;
    QString updateResultsDirectory(const QString &modelFileName, bool customDirectory, const QString &directory) const;
    bool loadEntry(RunCatalogEntry &entry, QString *errorMessage);
    void applyModelParametersError(const QString &message);
    bool persistMemoryRuns();
    void publishInteractiveResult(const qds::core::SimulationRun &result);
    bool reportAssertionIssues(const QVector<qds::core::ModelIssue> &issues, const QString &runName);
    std::optional<qds::core::ModelIssue> setInteractiveCurrentValueHeld(qds::core::EntityId id, bool held);
    QHash<qds::core::EntityId, double> interactiveCurrentValues() const;

    enum class TaskKind {
        None,
        Named,
        Sensitivity,
        Experiment,
        Live
    };

    struct SimulationPlanCacheKey {
        quint64 modelPlanRevision = 0;
        bool assertionCheckingEnabled = false;

        bool operator==(const SimulationPlanCacheKey &other) const
        {
            return modelPlanRevision == other.modelPlanRevision
                && assertionCheckingEnabled == other.assertionCheckingEnabled;
        }
        bool operator!=(const SimulationPlanCacheKey &other) const { return !(*this == other); }
    };

    QPointer<DocumentController> m_documentController;
    qds::analysis::RunCoordinator *m_runCoordinator = nullptr;
    QVector<RunCatalogEntry> m_entries;
    std::shared_ptr<const SimulationRunRequest> m_activeRequest;
    std::shared_ptr<const qds::core::SimulationPlan> m_cachedPlan;
    std::shared_ptr<const qds::core::DataSnapshot> m_cachedDataSnapshot;
    std::shared_ptr<const qds::core::SimulationDataOptions> m_cachedDataOptions;
    std::shared_ptr<const qds::core::SimulationLookupValues> m_cachedLookupValues;
    QHash<QString, qds::core::DataSeries> m_cachedExternalSeries;
    QVector<qds::core::RunVariableInfo> m_cachedVariables;
    QHash<QString, QVector<QString>> m_cachedCauses;
    std::optional<SimulationPlanCacheKey> m_cachedPlanKey;
    std::shared_ptr<const qds::core::SimulationRun> m_lastRun;
    QString m_lastRunName;
    RunId m_lastRunId = 0;
    qds::core::EntityId m_workbenchVariable = 0;
    QString m_workbenchNameKey;
    QPointer<QThread> m_thread;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
    SimulationSessionStatus m_status = SimulationSessionStatus::Idle;
    quint64 m_generation = 0;
    RunId m_nextRunId = 1;
    QString m_modelFileName;
    QString m_resultsDirectory;
    QString m_configuredResultsDirectory;
    bool m_customResultsDirectory = false;
    quint64 m_compilationCount = 0;
    quint64 m_dataPreparationCount = 0;
    quint64 m_externalDataAnalysisCount = 0;
    quint64 m_externalFileReadCount = 0;
    quint64 m_cachedDataDefinitionRevision = 0;
    TaskKind m_taskKind = TaskKind::None;
    bool m_analysisDataValid = false;
    bool m_assertionCheckingEnabled = false;
    bool m_liveSimulationEnabled = false;
    quint32 m_liveSessionSeed = 0;
    quint32 m_liveSessionSerial = 0;
    int m_nextSnapshotNumber = 1;
    std::shared_ptr<const SimulationRun> m_liveRun;
    std::shared_ptr<const qds::core::SimulationPlan> m_interactivePlan;
    std::shared_ptr<const qds::core::DataSnapshot> m_interactiveDataSnapshot;
    std::shared_ptr<const qds::core::SimulationDataOptions> m_interactiveDataOptions;
    std::shared_ptr<const qds::core::SimulationLookupValues> m_interactiveLookupValues;
    QVector<qds::core::SimulationRunLookupChoice> m_interactiveLookupChoices;
    std::unique_ptr<qds::core::InteractiveSimulationSession> m_interactiveSession;
    std::shared_ptr<const SimulationRun> m_interactiveRun;
    quint64 m_interactiveSnapshotStep = 0;
    QVector<qds::core::InteractiveEditEntry> m_interactiveSnapshotLog;
    std::optional<QHash<qds::core::EntityId, double>> m_interactiveSnapshotValues;
};

Q_DECLARE_METATYPE(SimulationSessionStatus)
Q_DECLARE_METATYPE(std::shared_ptr<const qds::core::SimulationRun>)
Q_DECLARE_METATYPE(QVector<qds::core::ModelIssue>)
Q_DECLARE_METATYPE(std::shared_ptr<const qds::core::SensitivityResult>)
Q_DECLARE_METATYPE(std::shared_ptr<const qds::core::ExperimentResult>)
