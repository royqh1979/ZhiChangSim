#include "RunCoordinator.h"

#include <io/DocumentFile.h>
#include <io/ExternalData.h>

#include <QThread>

#include <algorithm>
#include <cmath>

using namespace qds::core;

namespace qds::analysis {
namespace {

SimulationLiteralValues currentLiteralValues(const Document &document)
{
    SimulationLiteralValues values;
    for (const ModelElement &element : document.model().elements()) {
        const std::optional<double> value = document.scalarLiteralTargetValue(element.id());
        if (value)
            values.insert(element.nameKey(), *value);
    }
    return values;
}

QVector<SimulationRunLookupChoice> currentLookupChoices(const Document &document)
{
    QVector<SimulationRunLookupChoice> choices;
    for (const ModelElement &element : document.model().elements()) {
        const auto *lookup = dynamic_cast<const Lookup *>(&element);
        if (!lookup || !lookup->isModelParameter())
            continue;
        const LookupAlternative *choice = lookup->alternatives().defaultAlternative();
        if (choice)
            choices.push_back({lookup->displayName(), lookup->nameKey(), choice->choiceKey(), choice->displayName()});
    }
    std::sort(choices.begin(), choices.end(), [](const SimulationRunLookupChoice &left,
        const SimulationRunLookupChoice &right) {
        return left.lookupNameKey < right.lookupNameKey;
    });
    return choices;
}

QHash<QString, QVector<QString>> planCauses(const SimulationPlan &plan)
{
    QHash<QString, QVector<QString>> causes;
    for (const QString &nameKey : plan.outputNameKeys())
        causes.insert(nameKey, plan.directCauses(nameKey));
    return causes;
}

LookupAlternativesValues lookupAlternatives(const Document &document)
{
    LookupAlternativesValues result;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Lookup)
            result.insert(element.nameKey(), static_cast<const Lookup &>(element).alternatives());
    }
    return result;
}

bool cloneDocument(const Document &source, Document *target, QString *errorMessage)
{
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(source, {}, &error);
    qds::io::Workspace workspace;
    if (xml.isEmpty() || !qds::io::DocumentFile::fromXml(xml, *target, workspace, &error)) {
        if (errorMessage)
            *errorMessage = error;
        return false;
    }
    return true;
}

class RunWorker : public QObject
{
    Q_OBJECT

public:
    RunWorker(std::shared_ptr<const RunRequest> request, std::shared_ptr<std::atomic_bool> cancelled,
        quint64 generation)
        : m_request(std::move(request))
        , m_cancelled(std::move(cancelled))
        , m_generation(generation)
    {
    }

    void execute()
    {
        const SimulationRun result = SimulationRunner(*m_request->plan, *m_request->dataSnapshot,
            *m_request->dataOptions, *m_request->lookupValues, m_request->literalValues,
            m_request->options.randomSeed).run([this]() { return m_cancelled->load(); })
            .withLookupChoices(m_request->lookupChoices);
        emit finished(std::make_shared<const SimulationRun>(result), m_generation);
    }

signals:
    void finished(std::shared_ptr<const SimulationRun> run, quint64 generation);

private:
    std::shared_ptr<const RunRequest> m_request;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    quint64 m_generation;
};

class ExperimentWorker : public QObject
{
    Q_OBJECT

public:
    ExperimentWorker(std::shared_ptr<const RunRequest> request, std::shared_ptr<const ExperimentSpec> spec,
        std::shared_ptr<std::atomic_bool> cancelled, quint64 generation)
        : m_request(std::move(request))
        , m_spec(std::move(spec))
        , m_cancelled(std::move(cancelled))
        , m_generation(generation)
    {
    }

    void execute()
    {
        const auto progress = [this](int completed) {
            emit experimentProgress(completed, m_spec->sampleCount);
        };
        const ExperimentResult result = evaluateExperiment(*m_request->plan, *m_request->dataSnapshot,
            *m_request->dataOptions, *m_request->lookupValues, *m_spec, m_request->literalValues,
            [this]() { return m_cancelled->load(); }, progress);
        emit finished(std::make_shared<const ExperimentResult>(result), m_generation);
    }

signals:
    void experimentProgress(int completed, int total);
    void finished(std::shared_ptr<const ExperimentResult> result, quint64 generation);

private:
    std::shared_ptr<const RunRequest> m_request;
    std::shared_ptr<const ExperimentSpec> m_spec;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    quint64 m_generation;
};

struct SensitivityRequest {
    QStringList targets;
    SensitivityRanges ranges;
    QSet<QString> modelParameters;
    SensitivityLookupParameters lookups;
};

class SensitivityWorker : public QObject
{
    Q_OBJECT

public:
    SensitivityWorker(std::shared_ptr<const RunRequest> request, std::shared_ptr<const SensitivityRequest> sensitivity,
        std::shared_ptr<std::atomic_bool> cancelled, quint64 generation)
        : m_request(std::move(request))
        , m_sensitivity(std::move(sensitivity))
        , m_cancelled(std::move(cancelled))
        , m_generation(generation)
    {
    }

    void execute()
    {
        const SensitivityResult result = evaluateSensitivity(*m_request->plan, *m_request->dataSnapshot,
            *m_request->dataOptions, *m_request->lookupValues, m_sensitivity->targets, m_request->literalValues,
            m_sensitivity->ranges, [this]() { return m_cancelled->load(); }, m_sensitivity->modelParameters,
            m_sensitivity->lookups);
        emit finished(std::make_shared<const SensitivityResult>(result), m_generation);
    }

signals:
    void finished(std::shared_ptr<const SensitivityResult> result, quint64 generation);

private:
    std::shared_ptr<const RunRequest> m_request;
    std::shared_ptr<const SensitivityRequest> m_sensitivity;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    quint64 m_generation;
};

} // namespace

bool RunCoordinator::CacheKey::operator==(const CacheKey &other) const
{
    return planRevision == other.planRevision && assertionsEnabled == other.assertionsEnabled
        && settings == other.settings;
}

RunCoordinator::RunCoordinator(DocumentEditor *editor, QObject *parent)
    : QObject(parent)
    , m_editor(editor)
{
    qRegisterMetaType<std::shared_ptr<const SimulationRun>>("std::shared_ptr<const SimulationRun>");
    qRegisterMetaType<std::shared_ptr<const SimulationRun>>("std::shared_ptr<const qds::core::SimulationRun>");
    qRegisterMetaType<std::shared_ptr<const ExperimentResult>>("std::shared_ptr<const ExperimentResult>");
    qRegisterMetaType<std::shared_ptr<const ExperimentResult>>("std::shared_ptr<const qds::core::ExperimentResult>");
    qRegisterMetaType<std::shared_ptr<const SensitivityResult>>("std::shared_ptr<const SensitivityResult>");
    qRegisterMetaType<std::shared_ptr<const SensitivityResult>>("std::shared_ptr<const qds::core::SensitivityResult>");
}

RunCoordinator::~RunCoordinator()
{
    reset();
}

bool RunCoordinator::isBusy() const
{
    return m_busy || m_thread;
}

void RunCoordinator::cancel()
{
    if (m_cancelRequested)
        m_cancelRequested->store(true);
}

void RunCoordinator::reset()
{
    ++m_generation;
    cancel();
    if (m_thread)
        m_thread->wait(3000);
    m_thread.clear();
    m_activeRequest.reset();
    m_activeExperiment.reset();
    m_cancelRequested.reset();
    m_busy = false;
    m_cachedPlan.reset();
    m_cachedDataSnapshot.reset();
    m_cachedDataOptions.reset();
    m_cachedLookupValues.reset();
    m_cachedExternalSeries.clear();
    m_cachedKey.reset();
    m_cachedDefinitionRevision = 0;
    m_compilationCount = 0;
    m_externalDataAnalysisCount = 0;
    m_externalFileReadCount = 0;
    m_dataPreparationCount = 0;
}

bool RunCoordinator::prepare(const RunOptions &options, const QString &baseDirectory, QString *errorMessage)
{
    if (!m_editor || isBusy())
        return false;
    Document copied;
    if (!cloneDocument(m_editor->document(), &copied, errorMessage))
        return false;
    if (options.settings && !copied.setSimulationSettings(*options.settings)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Invalid simulation settings override.");
        return false;
    }
    for (auto it = options.parameterValues.constBegin(); it != options.parameterValues.constEnd(); ++it) {
        const ModelElement *element = copied.findByNameKey(it.key());
        if (!element || !copied.isModelParameter(element->id()) || !std::isfinite(it.value())) {
            if (errorMessage)
                *errorMessage = QStringLiteral("Invalid model parameter override: %1").arg(it.key());
            return false;
        }
    }
    for (auto it = options.lookupChoices.constBegin(); it != options.lookupChoices.constEnd(); ++it) {
        const auto *lookup = dynamic_cast<const Lookup *>(copied.findByNameKey(it.key()));
        if (!lookup || !lookup->isModelParameter() || !lookup->alternatives().find(it.value())) {
            if (errorMessage)
                *errorMessage = QStringLiteral("Invalid Lookup choice override: %1").arg(it.key());
            return false;
        }
    }

    const CacheKey key {m_editor->planRevision(), options.assertionsEnabled, copied.simulationSettings()};
    const bool validCache = m_cachedPlan && m_cachedDataSnapshot && m_cachedDataOptions && m_cachedLookupValues
        && m_cachedKey && *m_cachedKey == key;
    std::shared_ptr<const SimulationPlan> plan;
    std::shared_ptr<const DataSnapshot> dataSnapshot;
    std::shared_ptr<const SimulationDataOptions> dataOptions;
    std::shared_ptr<const SimulationLookupValues> lookupValues;
    if (validCache) {
        qds::io::ExternalDataLoadContext context;
        context.baseDirectory = baseDirectory;
        qds::io::ExternalDataLoadResult loaded = qds::io::loadExternalData(copied, context);
        ++m_externalDataAnalysisCount;
        m_externalFileReadCount += static_cast<quint64>(loaded.fileReads);
        if (!loaded.issues.isEmpty()) {
            emit compilationFailed(loaded.issues);
            return false;
        }
        plan = m_cachedPlan;
        dataSnapshot = m_cachedDataSnapshot;
        dataOptions = prepareSimulationDataOptions(*plan, copied);
        lookupValues = prepareSimulationLookupValues(*plan, copied);
        if (!loaded.series.isEmpty()) {
            const SimulationDataPreparationContext dataContext {&loaded.series};
            const SimulationDataPreparationResult prepared = prepareSimulationDataSnapshot(*m_cachedPlan, copied, dataContext);
            if (!prepared.dataSnapshot) {
                emit compilationFailed(prepared.issues);
                return false;
            }
            dataSnapshot = prepared.dataSnapshot;
            m_cachedDataSnapshot = dataSnapshot;
            m_cachedDataOptions = dataOptions;
            m_cachedLookupValues = lookupValues;
            m_cachedExternalSeries = loaded.series;
            m_cachedDefinitionRevision = m_editor->definitionRevision();
            ++m_dataPreparationCount;
        }
    } else {
        qds::io::ExternalDataLoadContext context;
        context.baseDirectory = baseDirectory;
        ++m_compilationCount;
        qds::io::ExternalDataCompileResult compiled = qds::io::compileExternalDataSimulation(copied, context,
            key.planRevision, key.assertionsEnabled);
        ++m_externalDataAnalysisCount;
        m_externalFileReadCount += static_cast<quint64>(compiled.fileReads);
        if (!compiled.compiled.plan) {
            emit compilationFailed(compiled.compiled.issues);
            return false;
        }
        plan = std::make_shared<const SimulationPlan>(std::move(*compiled.compiled.plan));
        dataSnapshot = compiled.compiled.dataSnapshot;
        dataOptions = compiled.compiled.dataOptions;
        lookupValues = compiled.compiled.lookupValues;
        m_cachedExternalSeries = compiled.externalSeries;
        m_cachedPlan = plan;
        m_cachedKey = key;
        ++m_dataPreparationCount;
    }
    if (validCache && dataOptions && lookupValues
        && (m_cachedDefinitionRevision != m_editor->definitionRevision()
            || *dataOptions != *m_cachedDataOptions || *lookupValues != *m_cachedLookupValues)) {
        const SimulationDataPreparationContext dataContext {&m_cachedExternalSeries};
        const SimulationDataPreparationResult prepared = prepareSimulationDataSnapshot(*m_cachedPlan, copied, dataContext);
        if (!prepared.dataSnapshot) {
            emit compilationFailed(prepared.issues);
            return false;
        }
        dataSnapshot = prepared.dataSnapshot;
        m_cachedDataSnapshot = dataSnapshot;
        m_cachedDataOptions = dataOptions;
        m_cachedLookupValues = lookupValues;
        m_cachedDefinitionRevision = m_editor->definitionRevision();
        ++m_dataPreparationCount;
    }
    if (!dataSnapshot || !dataOptions || !lookupValues) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Data or Lookup values do not match the simulation plan.");
        return false;
    }
    m_cachedLookupValues = lookupValues;
    lookupValues = lookupValues->withChoices(options.lookupChoices, lookupAlternatives(copied));
    if (!lookupValues) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not apply Lookup choices.");
        return false;
    }
    SimulationLiteralValues literals = currentLiteralValues(copied);
    for (auto it = options.parameterValues.constBegin(); it != options.parameterValues.constEnd(); ++it)
        literals.insert(it.key(), it.value());
    QVector<SimulationRunLookupChoice> choices = currentLookupChoices(copied);
    for (SimulationRunLookupChoice &choice : choices) {
        const QString requested = options.lookupChoices.value(choice.lookupNameKey);
        if (requested.isEmpty())
            continue;
        const auto *lookup = static_cast<const Lookup *>(copied.findByNameKey(choice.lookupNameKey));
        const LookupAlternative *selected = lookup->alternatives().find(requested);
        choice.choiceKey = selected->choiceKey();
        choice.choiceDisplayName = selected->displayName();
    }
    auto request = std::make_shared<RunRequest>();
    request->plan = plan;
    request->dataSnapshot = dataSnapshot;
    request->dataOptions = dataOptions;
    request->lookupValues = lookupValues;
    request->literalValues = std::move(literals);
    request->lookupChoices = std::move(choices);
    request->definitionRevision = m_editor->definitionRevision();
    request->variables = plan->outputVariables();
    request->causes = planCauses(*plan);
    request->options = options;
    m_cachedDataSnapshot = dataSnapshot;
    m_cachedDataOptions = dataOptions;
    m_cachedDefinitionRevision = m_editor->definitionRevision();
    m_activeRequest = std::move(request);
    return true;
}

bool RunCoordinator::start(const RunOptions &options, const QString &externalDataBaseDirectory, QString *errorMessage)
{
    if (!prepare(options, externalDataBaseDirectory, errorMessage))
        return false;
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    auto *thread = new QThread(this);
    auto *worker = new RunWorker(m_activeRequest, m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &RunWorker::execute);
    connect(worker, &RunWorker::finished, this, [this](std::shared_ptr<const SimulationRun> run, quint64 value) {
        workerFinished(std::move(run), value);
    });
    connect(worker, &RunWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, generation]() { threadFinished(generation); });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_thread = thread;
    m_busy = true;
    emit busyChanged(true);
    thread->start();
    return true;
}

bool RunCoordinator::startExperiment(const ExperimentSpec &spec, const RunOptions &options,
    const QString &externalDataBaseDirectory, QString *errorMessage)
{
    if (!prepare(options, externalDataBaseDirectory, errorMessage))
        return false;
    m_activeExperiment = std::make_shared<ExperimentSpec>(spec);
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    auto *thread = new QThread(this);
    auto *worker = new ExperimentWorker(m_activeRequest, m_activeExperiment, m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &ExperimentWorker::execute);
    connect(worker, &ExperimentWorker::experimentProgress, this, &RunCoordinator::experimentProgress);
    connect(worker, &ExperimentWorker::finished, this,
        [this](std::shared_ptr<const ExperimentResult> result, quint64 value) {
            experimentWorkerFinished(std::move(result), value);
        });
    connect(worker, &ExperimentWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, generation]() { threadFinished(generation); });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_thread = thread;
    m_busy = true;
    emit busyChanged(true);
    thread->start();
    return true;
}

bool RunCoordinator::startSensitivity(const QStringList &targets, const RunOptions &options,
    const QString &externalDataBaseDirectory, QString *errorMessage)
{
    if (targets.isEmpty()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("At least one sensitivity target is required.");
        return false;
    }
    if (!prepare(options, externalDataBaseDirectory, errorMessage))
        return false;
    auto sensitivity = std::make_shared<SensitivityRequest>();
    sensitivity->targets = targets;
    for (const ModelElement &element : m_editor->document().model().elements()) {
        if (m_editor->document().isModelParameter(element.id()) && element.parameterRange())
            sensitivity->ranges.insert(element.nameKey(), *element.parameterRange());
        if (m_editor->document().isModelParameter(element.id())
            && m_editor->document().scalarLiteralTargetKind(element.id()))
            sensitivity->modelParameters.insert(element.nameKey());
        if (element.kind() == ElementKind::Lookup && m_editor->document().isModelParameter(element.id())) {
            sensitivity->lookups.push_back({element.nameKey(), element.displayName(),
                static_cast<const Lookup &>(element).alternatives()});
        }
    }
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    auto *thread = new QThread(this);
    auto *worker = new SensitivityWorker(m_activeRequest, sensitivity, m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &SensitivityWorker::execute);
    connect(worker, &SensitivityWorker::finished, this,
        [this](std::shared_ptr<const SensitivityResult> result, quint64 value) {
            sensitivityWorkerFinished(std::move(result), value);
        });
    connect(worker, &SensitivityWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, generation]() { threadFinished(generation); });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_thread = thread;
    m_busy = true;
    emit busyChanged(true);
    thread->start();
    return true;
}

void RunCoordinator::workerFinished(std::shared_ptr<const SimulationRun> run, quint64 generation)
{
    if (generation != m_generation)
        return;
    m_busy = false;
    emit finished(std::move(run), generation);
    emit busyChanged(false);
}

void RunCoordinator::experimentWorkerFinished(std::shared_ptr<const ExperimentResult> result, quint64 generation)
{
    if (generation != m_generation)
        return;
    m_busy = false;
    emit experimentFinished(std::move(result), generation);
    emit busyChanged(false);
}

void RunCoordinator::sensitivityWorkerFinished(std::shared_ptr<const SensitivityResult> result, quint64 generation)
{
    if (generation != m_generation)
        return;
    m_busy = false;
    emit sensitivityFinished(std::move(result), generation);
    emit busyChanged(false);
}

void RunCoordinator::threadFinished(quint64 generation)
{
    if (generation != m_generation)
        return;
    m_thread.clear();
    m_activeRequest.reset();
    m_activeExperiment.reset();
    m_cancelRequested.reset();
}

} // namespace qds::analysis

#include "RunCoordinator.moc"
