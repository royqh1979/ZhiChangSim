#include "SimulationController.h"

#include "DocumentController.h"
#include <core/formula/Formula.h>
#include <io/DocumentFile.h>
#include <io/ExternalData.h>

#include <QSignalBlocker>
#include <QThread>

#include <algorithm>
#include <utility>

using namespace qds::core;

class SimulationRunRequest
{
public:
    SimulationRunRequest(std::shared_ptr<const SimulationPlan> plan, SimulationLiteralValues literalValues,
        QString runName, quint64 modelRevision, QVector<RunVariableInfo> variables,
        QHash<QString, QVector<QString>> causes, QStringList sensitivityTargets = {},
        SensitivityRanges sensitivityRanges = {})
        : plan(std::move(plan))
        , literalValues(std::move(literalValues))
        , runName(std::move(runName))
        , modelRevision(modelRevision)
        , variables(std::move(variables))
        , causes(std::move(causes))
        , sensitivityTargets(std::move(sensitivityTargets))
        , sensitivityRanges(std::move(sensitivityRanges))
    {
    }

    std::shared_ptr<const SimulationPlan> plan;
    SimulationLiteralValues literalValues;
    QString runName;
    quint64 modelRevision = 0;
    QVector<RunVariableInfo> variables;
    QHash<QString, QVector<QString>> causes;
    QStringList sensitivityTargets;
    SensitivityRanges sensitivityRanges;
};

class ExperimentRunRequest
{
public:
    ExperimentRunRequest(std::shared_ptr<const SimulationPlan> plan, ExperimentSpec spec,
        SimulationLiteralValues literalValues)
        : plan(std::move(plan))
        , spec(std::move(spec))
        , literalValues(std::move(literalValues))
    {
    }

    std::shared_ptr<const SimulationPlan> plan;
    ExperimentSpec spec;
    SimulationLiteralValues literalValues;
};

namespace {

SimulationLiteralValues currentScalarLiteralValues(const Document &document)
{
    SimulationLiteralValues values;
    for (const ModelElement &element : document.model().elements()) {
        if (!document.isScalarLiteralVariable(element.id()))
            continue;
        const std::optional<double> value = numericLiteralValue(element.formula());
        if (value)
            values.insert(element.nameKey(), *value);
    }
    return values;
}

bool sensitivityTargetNames(const Document &document, const QVector<EntityId> &targets,
    QStringList &mapped, QString &missingName)
{
    mapped.clear();
    for (const EntityId id : targets) {
        const auto *element = dynamic_cast<const ModelElement *>(document.find(id));
        if (!element) {
            missingName = QString::number(id);
            return false;
        }
        mapped.push_back(element->nameKey());
    }
    return true;
}

SensitivityRanges currentSensitivityRanges(const Document &document)
{
    SensitivityRanges ranges;
    for (const ModelElement &element : document.model().elements()) {
        if (document.isScalarLiteralVariable(element.id()) && element.simulationRange())
            ranges.insert(element.nameKey(), *element.simulationRange());
    }
    return ranges;
}

QVector<RunVariableInfo> planVariables(const SimulationPlan &plan)
{
    return plan.outputVariables();
}

QHash<QString, QVector<QString>> planCauses(const SimulationPlan &plan)
{
    QHash<QString, QVector<QString>> causes;
    for (const QString &nameKey : plan.outputNameKeys())
        causes.insert(nameKey, plan.directCauses(nameKey));
    return causes;
}

class SimulationWorker : public QObject
{
    Q_OBJECT

public:
    SimulationWorker(std::shared_ptr<const SimulationRunRequest> request,
        std::shared_ptr<std::atomic_bool> cancelRequested, quint64 generation)
        : m_request(std::move(request))
        , m_cancelRequested(std::move(cancelRequested))
        , m_generation(generation)
    {
    }

    void execute()
    {
        if (!m_request->sensitivityTargets.isEmpty()) {
            const SensitivityResult result = evaluateSensitivity(*m_request->plan, m_request->sensitivityTargets,
                m_request->literalValues, m_request->sensitivityRanges, [this]() { return m_cancelRequested->load(); });
            emit sensitivityFinished(std::make_shared<const SensitivityResult>(result), m_generation);
            return;
        }
        const SimulationRun result = SimulationRunner(*m_request->plan, m_request->literalValues).run([this]() {
            return m_cancelRequested->load();
        });
        emit finished(std::make_shared<const SimulationRun>(result), m_generation);
    }

signals:
    void finished(std::shared_ptr<const SimulationRun> run, quint64 generation);
    void sensitivityFinished(std::shared_ptr<const SensitivityResult> result, quint64 generation);

private:
    std::shared_ptr<const SimulationRunRequest> m_request;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
    quint64 m_generation;
};

class ExperimentWorker : public QObject
{
    Q_OBJECT

public:
    ExperimentWorker(std::shared_ptr<const ExperimentRunRequest> request,
        std::shared_ptr<std::atomic_bool> cancelRequested, quint64 generation)
        : m_request(std::move(request))
        , m_cancelRequested(std::move(cancelRequested))
        , m_generation(generation)
    {
    }

    void execute()
    {
        const ExperimentResult result = evaluateExperiment(*m_request->plan, m_request->spec,
            m_request->literalValues, [this]() { return m_cancelRequested->load(); });
        emit finished(std::make_shared<const ExperimentResult>(result), m_generation);
    }

signals:
    void finished(std::shared_ptr<const ExperimentResult> result, quint64 generation);

private:
    std::shared_ptr<const ExperimentRunRequest> m_request;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
    quint64 m_generation;
};

} // namespace

SimulationController::SimulationController(DocumentController *documentController, QObject *parent)
    : QObject(parent)
    , m_documentController(documentController)
{
    qRegisterMetaType<std::shared_ptr<const SimulationRun>>("std::shared_ptr<const SimulationRun>");
    qRegisterMetaType<std::shared_ptr<const SimulationRun>>("std::shared_ptr<const qds::core::SimulationRun>");
    qRegisterMetaType<QVector<ModelIssue>>();
    qRegisterMetaType<std::shared_ptr<const SensitivityResult>>("std::shared_ptr<const SensitivityResult>");
    qRegisterMetaType<std::shared_ptr<const SensitivityResult>>("std::shared_ptr<const qds::core::SensitivityResult>");
    qRegisterMetaType<std::shared_ptr<const ExperimentResult>>("std::shared_ptr<const ExperimentResult>");
    qRegisterMetaType<std::shared_ptr<const ExperimentResult>>("std::shared_ptr<const qds::core::ExperimentResult>");
    connect(m_documentController, &DocumentController::documentChanged, this,
        [this](const ChangeNotification &notification) {
            if (!m_documentController) {
                reset();
                return;
            }
            if (notification.documentReset) {
                reset();
                return;
            }
            if (m_workbenchVariable == 0)
                return;
            const auto *element = dynamic_cast<const ModelElement *>(m_documentController->document().find(m_workbenchVariable));
            if (!element) {
                setWorkbenchVariable(0);
                return;
            }
            if (m_workbenchNameKey != element->nameKey()) {
                m_workbenchNameKey = element->nameKey();
                emit workbenchVariableChanged();
            }
        });
    connect(m_documentController, &QObject::destroyed, this, [this]() {
        reset();
    });
}

SimulationController::~SimulationController()
{
    const QSignalBlocker blocker(this);
    reset();
}

bool SimulationController::start(const QString &runName, bool overwrite, const QString &externalDataBaseDirectory)
{
    return startInternal(runName, overwrite, externalDataBaseDirectory, {});
}

bool SimulationController::startSensitivity(const QVector<EntityId> &targets,
    const QString &externalDataBaseDirectory)
{
    if (targets.isEmpty()) {
        emit errorOccurred(tr("Select model variables for sensitivity analysis."));
        return false;
    }
    if (!m_documentController) {
        emit errorOccurred(tr("The document is no longer available."));
        return false;
    }
    QStringList names;
    QString missingName;
    if (!sensitivityTargetNames(m_documentController->document(), targets, names, missingName)) {
        emit errorOccurred(tr("Sensitivity target is not present in the model: %1").arg(missingName));
        return false;
    }
    return startInternal(QStringLiteral("Sensitivity"), true, externalDataBaseDirectory, names);
}

bool SimulationController::prepareSimulationPlan(const QString &externalDataBaseDirectory)
{
    if (isBusy()) {
        emit errorOccurred(tr("A simulation is already running."));
        return false;
    }
    if (!m_documentController) {
        setStatus(SimulationSessionStatus::Failed);
        emit errorOccurred(tr("The document is no longer available."));
        return false;
    }
    setStatus(SimulationSessionStatus::Compiling);
    const quint64 compilationRevision = m_documentController->compilationRevision();
    if (!m_cachedPlan || m_cachedCompilationRevision != compilationRevision) {
        m_cachedPlan.reset();
        m_cachedVariables.clear();
        m_cachedCauses.clear();
        QString error;
        const QByteArray xml = qds::io::DocumentFile::toXml(m_documentController->document(), {}, &error);
        Document copied;
        qds::io::Workspace ignoredWorkspace;
        if (xml.isEmpty()
            || !qds::io::DocumentFile::fromXml(xml, copied, ignoredWorkspace, &error)) {
            setStatus(SimulationSessionStatus::Failed);
            emit errorOccurred(error);
            return false;
        }
        auto model = std::make_shared<const Document>(std::move(copied));
        qds::io::ExternalDataLoadContext externalContext;
        externalContext.baseDirectory = externalDataBaseDirectory;
        ++m_compilationCount;
        SimulationCompileResult compiled = qds::io::compileSimulationWithExternalData(*model, externalContext,
            compilationRevision);
        if (compiled.cancelled) {
            setStatus(SimulationSessionStatus::Cancelled);
            return false;
        }
        if (!compiled.plan) {
            setStatus(SimulationSessionStatus::Failed);
            emit compilationFailed(compiled.issues);
            return false;
        }
        m_cachedVariables = planVariables(*compiled.plan);
        m_cachedCauses = planCauses(*compiled.plan);
        m_cachedPlan = std::make_shared<const SimulationPlan>(std::move(*compiled.plan));
        m_cachedCompilationRevision = compilationRevision;
    }
    return true;
}

bool SimulationController::startInternal(const QString &runName, bool overwrite,
    const QString &externalDataBaseDirectory, const QStringList &sensitivityTargets)
{
    const QString name = runName.trimmed();
    if (name.isEmpty()) {
        emit errorOccurred(tr("Run name cannot be empty."));
        return false;
    }
    if (hasRunName(name) && !overwrite) {
        emit errorOccurred(tr("A run with this name already exists."));
        return false;
    }
    if (!prepareSimulationPlan(externalDataBaseDirectory))
        return false;
    if (sensitivityTargets.isEmpty())
        m_lastRunName = name;

    m_activeRequest = std::make_shared<SimulationRunRequest>(m_cachedPlan,
        currentScalarLiteralValues(m_documentController->document()), name,
        m_documentController->simulationRevision(), m_cachedVariables, m_cachedCauses, sensitivityTargets,
        !sensitivityTargets.isEmpty() ? currentSensitivityRanges(m_documentController->document())
                          : SensitivityRanges {});
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;

    auto *thread = new QThread(this);
    auto *worker = new SimulationWorker(m_activeRequest, m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &SimulationWorker::execute);
    connect(worker, &SimulationWorker::finished, this,
        [this, generation](std::shared_ptr<const SimulationRun> run) {
            workerFinished(std::move(run), generation);
        });
    connect(worker, &SimulationWorker::sensitivityFinished, this,
        [this, generation](std::shared_ptr<const SensitivityResult> result) {
            sensitivityWorkerFinished(std::move(result), generation);
        });
    connect(worker, &SimulationWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(worker, &SimulationWorker::sensitivityFinished, thread, &QThread::quit, Qt::DirectConnection);
    launchWorker(worker, thread, generation);
    return true;
}

bool SimulationController::startExperiment(const ExperimentSpec &spec, const QString &externalDataBaseDirectory)
{
    if (!prepareSimulationPlan(externalDataBaseDirectory))
        return false;
    auto request = std::make_shared<ExperimentRunRequest>(m_cachedPlan, spec,
        currentScalarLiteralValues(m_documentController->document()));
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    auto *thread = new QThread(this);
    auto *worker = new ExperimentWorker(std::move(request), m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &ExperimentWorker::execute);
    connect(worker, &ExperimentWorker::finished, this,
        [this, generation](std::shared_ptr<const ExperimentResult> result) {
            experimentWorkerFinished(std::move(result), generation);
        });
    connect(worker, &ExperimentWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    launchWorker(worker, thread, generation);
    return true;
}

void SimulationController::launchWorker(QObject *worker, QThread *thread, quint64 generation)
{
    connect(thread, &QThread::finished, this, [this, generation]() {
        workerThreadFinished(generation);
    });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_thread = thread;
    setStatus(SimulationSessionStatus::Running);
    thread->start();
}

void SimulationController::cancel()
{
    if (!isBusy() || !m_cancelRequested)
        return;
    m_cancelRequested->store(true);
    setStatus(SimulationSessionStatus::Cancelling);
}

void SimulationController::reset()
{
    ++m_generation;
    if (m_cancelRequested)
        m_cancelRequested->store(true);
    if (m_thread) {
        QThread *thread = m_thread;
        m_thread.clear();
        if (thread->isRunning())
            thread->wait();
    }
    m_activeRequest.reset();
    m_cachedPlan.reset();
    m_cachedVariables.clear();
    m_cachedCauses.clear();
    m_cachedCompilationRevision = 0;
    m_compilationCount = 0;
    m_cancelRequested.reset();
    m_lastRun.reset();
    m_lastRunName.clear();
    m_lastRunId = 0;
    m_workbenchVariable = 0;
    m_workbenchNameKey.clear();
    m_runs.clear();
    m_loadedRuns.clear();
    emit workbenchVariableChanged();
    m_nextRunId = 1;
    setStatus(SimulationSessionStatus::Idle);
    emit namedRunsChanged();
}

bool SimulationController::isBusy() const
{
    return m_thread != nullptr || m_status == SimulationSessionStatus::Compiling
        || m_status == SimulationSessionStatus::Running || m_status == SimulationSessionStatus::Cancelling;
}

bool SimulationController::hasRunName(const QString &name) const
{
    const QString trimmed = name.trimmed();
    return std::any_of(m_runs.begin(), m_runs.end(), [&trimmed](const SimulationRun &run) {
        return run.name() == trimmed;
    });
}

bool SimulationController::isOutdated(const SimulationRun &run) const
{
    return !m_documentController || run.modelRevision() != m_documentController->simulationRevision();
}

void SimulationController::setRunLoaded(RunId id, bool loaded)
{
    const auto found = std::find_if(m_runs.begin(), m_runs.end(), [id](const SimulationRun &run) {
        return run.id() == id;
    });
    if (found == m_runs.end())
        return;
    const bool old = m_loadedRuns.contains(id);
    if (loaded)
        m_loadedRuns.insert(id);
    else
        m_loadedRuns.remove(id);
    if (old != loaded)
        emit namedRunsChanged();
}

bool SimulationController::isRunLoaded(RunId id) const
{
    return m_loadedRuns.contains(id);
}

void SimulationController::setWorkbenchVariable(EntityId id)
{
    const auto *element = m_documentController
        ? dynamic_cast<const ModelElement *>(m_documentController->document().find(id)) : nullptr;
    const EntityId normalized = element ? id : 0;
    const QString nameKey = element ? element->nameKey() : QString();
    if (m_workbenchVariable == normalized && m_workbenchNameKey == nameKey)
        return;
    m_workbenchVariable = normalized;
    m_workbenchNameKey = nameKey;
    emit workbenchVariableChanged();
}

void SimulationController::setWorkbenchVariableName(const QString &nameKey)
{
    const ModelElement *element = nameKey.isEmpty() || !m_documentController
        ? nullptr : m_documentController->document().findByNameKey(nameKey);
    const EntityId id = element ? element->id() : 0;
    if (m_workbenchVariable == id && m_workbenchNameKey == nameKey)
        return;
    m_workbenchVariable = id;
    m_workbenchNameKey = nameKey;
    emit workbenchVariableChanged();
}

void SimulationController::setStatus(SimulationSessionStatus status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged(m_status);
    emit busyChanged(isBusy());
}

void SimulationController::workerFinished(std::shared_ptr<const SimulationRun> run, quint64 generation)
{
    if (generation != m_generation || !m_activeRequest)
        return;
    m_lastRun = std::move(run);
    m_lastRunName = m_activeRequest->runName;
    switch (m_lastRun->status()) {
    case SimulationRunStatus::Completed: {
        SimulationRun named = m_lastRun->withMetadata({m_nextRunId++, m_activeRequest->runName,
            m_activeRequest->modelRevision, m_activeRequest->variables, m_activeRequest->causes});
        m_lastRunId = named.id();
        auto existing = std::find_if(m_runs.begin(), m_runs.end(), [this](const SimulationRun &candidate) {
            return candidate.name() == m_activeRequest->runName;
        });
        if (existing != m_runs.end()) {
            const bool loaded = m_loadedRuns.contains(existing->id());
            m_loadedRuns.remove(existing->id());
            *existing = std::move(named);
            if (loaded)
                m_loadedRuns.insert(existing->id());
        } else {
            m_loadedRuns.insert(named.id());
            m_runs.prepend(std::move(named));
        }
        setStatus(SimulationSessionStatus::Completed);
        emit namedRunsChanged();
        break;
    }
    case SimulationRunStatus::Cancelled:
        setStatus(SimulationSessionStatus::Cancelled);
        break;
    case SimulationRunStatus::Failed:
        setStatus(SimulationSessionStatus::Failed);
        break;
    }
    emit runTerminated(m_lastRun);
}

void SimulationController::sensitivityWorkerFinished(std::shared_ptr<const SensitivityResult> result,
    quint64 generation)
{
    if (generation != m_generation)
        return;
    switch (result->status) {
    case SimulationRunStatus::Completed:
        setStatus(SimulationSessionStatus::Completed);
        break;
    case SimulationRunStatus::Cancelled:
        setStatus(SimulationSessionStatus::Cancelled);
        break;
    case SimulationRunStatus::Failed:
        setStatus(SimulationSessionStatus::Failed);
        break;
    }
    emit sensitivityTerminated(std::move(result));
}

void SimulationController::experimentWorkerFinished(std::shared_ptr<const ExperimentResult> result,
    quint64 generation)
{
    if (generation != m_generation)
        return;
    switch (result->status) {
    case SimulationRunStatus::Completed:
        setStatus(SimulationSessionStatus::Completed);
        break;
    case SimulationRunStatus::Cancelled:
        setStatus(SimulationSessionStatus::Cancelled);
        break;
    case SimulationRunStatus::Failed:
        setStatus(SimulationSessionStatus::Failed);
        break;
    }
    emit experimentTerminated(std::move(result));
}

void SimulationController::workerThreadFinished(quint64 generation)
{
    if (generation != m_generation)
        return;
    m_thread.clear();
    m_activeRequest.reset();
    m_cancelRequested.reset();
    emit busyChanged(isBusy());
}

#include "SimulationController.moc"
