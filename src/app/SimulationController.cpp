#include "SimulationController.h"

#include "DocumentController.h"
#include <RunCoordinator.h>
#include <core/formula/Formula.h>
#include <io/DocumentFile.h>
#include <io/ExternalData.h>

#include <io/RunFile.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace qds::core;

class SimulationRunRequest
{
public:
    SimulationRunRequest(std::shared_ptr<const SimulationPlan> plan,
        std::shared_ptr<const DataSnapshot> dataSnapshot,
        std::shared_ptr<const SimulationDataOptions> dataOptions,
        std::shared_ptr<const SimulationLookupValues> lookupValues, SimulationLiteralValues literalValues,
        QVector<SimulationRunLookupChoice> lookupChoices, QString runName, quint64 modelDefinitionRevision,
        QVector<RunVariableInfo> variables,
        QHash<QString, QVector<QString>> causes, QStringList sensitivityTargets = {},
        SensitivityRanges sensitivityRanges = {}, std::optional<quint32> randomSeedOverride = std::nullopt,
        QSet<QString> modelParameters = {})
        : plan(std::move(plan))
        , dataSnapshot(std::move(dataSnapshot))
        , dataOptions(std::move(dataOptions))
        , lookupValues(std::move(lookupValues))
        , literalValues(std::move(literalValues))
        , lookupChoices(std::move(lookupChoices))
        , runName(std::move(runName))
        , modelDefinitionRevision(modelDefinitionRevision)
        , variables(std::move(variables))
        , causes(std::move(causes))
        , sensitivityTargets(std::move(sensitivityTargets))
        , sensitivityRanges(std::move(sensitivityRanges))
        , randomSeedOverride(randomSeedOverride)
        , modelParameters(std::move(modelParameters))
    {
    }

    std::shared_ptr<const SimulationPlan> plan;
    std::shared_ptr<const DataSnapshot> dataSnapshot;
    std::shared_ptr<const SimulationDataOptions> dataOptions;
    std::shared_ptr<const SimulationLookupValues> lookupValues;
    SimulationLiteralValues literalValues;
    QVector<SimulationRunLookupChoice> lookupChoices;
    QString runName;
    quint64 modelDefinitionRevision = 0;
    QVector<RunVariableInfo> variables;
    QHash<QString, QVector<QString>> causes;
    QStringList sensitivityTargets;
    SensitivityRanges sensitivityRanges;
    std::optional<quint32> randomSeedOverride;
    QSet<QString> modelParameters;
    SensitivityLookupParameters sensitivityLookups;
};

class ExperimentRunRequest
{
public:
    ExperimentRunRequest(std::shared_ptr<const SimulationPlan> plan,
        std::shared_ptr<const DataSnapshot> dataSnapshot,
        std::shared_ptr<const SimulationDataOptions> dataOptions,
        std::shared_ptr<const SimulationLookupValues> lookupValues, ExperimentSpec spec,
        SimulationLiteralValues literalValues)
        : plan(std::move(plan))
        , dataSnapshot(std::move(dataSnapshot))
        , dataOptions(std::move(dataOptions))
        , lookupValues(std::move(lookupValues))
        , spec(std::move(spec))
        , literalValues(std::move(literalValues))
    {
    }

    std::shared_ptr<const SimulationPlan> plan;
    std::shared_ptr<const DataSnapshot> dataSnapshot;
    std::shared_ptr<const SimulationDataOptions> dataOptions;
    std::shared_ptr<const SimulationLookupValues> lookupValues;
    ExperimentSpec spec;
    SimulationLiteralValues literalValues;
};

namespace {

const QVector<QColor> &runColorPalette()
{
    static const QVector<QColor> palette {
        QColor(35, 120, 210), QColor(220, 80, 60), QColor(40, 150, 90), QColor(160, 90, 180),
        QColor(230, 150, 30), QColor(40, 160, 180), QColor(190, 80, 130), QColor(100, 110, 120),
        QColor(50, 90, 160), QColor(200, 60, 90), QColor(30, 130, 110), QColor(120, 70, 160),
        QColor(210, 120, 40), QColor(30, 110, 150), QColor(150, 70, 110), QColor(80, 100, 130),
        QColor(0, 150, 200), QColor(240, 100, 50), QColor(100, 170, 60), QColor(180, 100, 200),
        QColor(200, 180, 40), QColor(40, 180, 140), QColor(220, 100, 160), QColor(110, 130, 150),
        QColor(70, 130, 230), QColor(230, 90, 80), QColor(60, 170, 110), QColor(190, 120, 210),
        QColor(240, 170, 50), QColor(60, 180, 200), QColor(210, 110, 170), QColor(130, 140, 160)
    };
    return palette;
}

RunPresentation liveRunPresentation()
{
    return {QColor(205, 55, 115), Qt::DashLine};
}

quint64 runPresentationKey(const RunPresentation &presentation)
{
    return (quint64(presentation.color.rgb()) << 32) | quint32(presentation.lineStyle);
}

RunPresentation generatedRunPresentation(quint64 serial)
{
    const qreal hue = std::fmod(serial * 0.6180339887498949, 1.0);
    const qreal saturation = 0.58 + 0.08 * (serial % 4);
    const qreal value = 0.76 + 0.06 * ((serial / 4) % 4);
    return {QColor::fromHsvF(hue, saturation, value), serial % 2 == 0 ? Qt::SolidLine : Qt::DashLine};
}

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
        if (!choice)
            continue;
        choices.push_back({lookup->displayName(), lookup->nameKey(), choice->choiceKey(), choice->displayName()});
    }
    std::sort(choices.begin(), choices.end(), [](const SimulationRunLookupChoice &left,
        const SimulationRunLookupChoice &right) {
        const int order = QString::localeAwareCompare(left.lookupDisplayName, right.lookupDisplayName);
        return order != 0 ? order < 0 : left.lookupNameKey < right.lookupNameKey;
    });
    return choices;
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
        if (document.isModelParameter(element.id()) && element.parameterRange())
            ranges.insert(element.nameKey(), *element.parameterRange());
    }
    return ranges;
}

SensitivityLookupParameters currentSensitivityLookups(const Document &document)
{
    SensitivityLookupParameters result;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Lookup && document.isModelParameter(element.id())) {
            result.push_back({element.nameKey(), element.displayName(), static_cast<const Lookup &>(element).alternatives()});
        }
    }
    return result;
}

QSet<QString> currentModelParameters(const Document &document)
{
    QSet<QString> parameters;
    for (const ModelElement &element : document.model().elements()) {
        if (document.isModelParameter(element.id()) && document.scalarLiteralTargetKind(element.id()))
            parameters.insert(element.nameKey());
    }
    return parameters;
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
            const SensitivityResult result = evaluateSensitivity(*m_request->plan, *m_request->dataSnapshot, *m_request->dataOptions, *m_request->lookupValues,
                m_request->sensitivityTargets, m_request->literalValues, m_request->sensitivityRanges,
                [this]() { return m_cancelRequested->load(); }, m_request->modelParameters, m_request->sensitivityLookups);
            emit sensitivityFinished(std::make_shared<const SensitivityResult>(result), m_generation);
            return;
        }
        const SimulationRun result = SimulationRunner(*m_request->plan, *m_request->dataSnapshot, *m_request->dataOptions, *m_request->lookupValues,
            m_request->literalValues, m_request->randomSeedOverride).run([this]() {
            return m_cancelRequested->load();
        }).withLookupChoices(m_request->lookupChoices);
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
        const bool sampling = m_request->spec.mode == ExperimentMode::MonteCarlo
            || m_request->spec.mode == ExperimentMode::LatinHypercube;
        const int total = sampling ? m_request->spec.sampleCount : 0;
        const auto progress = [this, total](int completed) {
            if (total > 0)
                emit experimentProgress(completed, total);
        };
        const ExperimentResult result = evaluateExperiment(*m_request->plan, *m_request->dataSnapshot, *m_request->dataOptions, *m_request->lookupValues,
            m_request->spec, m_request->literalValues, [this]() { return m_cancelRequested->load(); }, progress);
        emit finished(std::make_shared<const ExperimentResult>(result), m_generation);
    }

signals:
    void finished(std::shared_ptr<const ExperimentResult> result, quint64 generation);
    void experimentProgress(int completedRuns, int totalRuns);

private:
    std::shared_ptr<const ExperimentRunRequest> m_request;
    std::shared_ptr<std::atomic_bool> m_cancelRequested;
    quint64 m_generation;
};

LookupAlternativesValues experimentLookupAlternatives(const Document &document)
{
    LookupAlternativesValues result;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Lookup)
            result.insert(element.nameKey(), static_cast<const Lookup &>(element).alternatives());
    }
    return result;
}

QByteArray fileHash(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
}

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
    m_runCoordinator = new qds::analysis::RunCoordinator(m_documentController, this);
    connect(m_runCoordinator, &qds::analysis::RunCoordinator::compilationFailed,
        this, &SimulationController::compilationFailed);
    connect(m_runCoordinator, &qds::analysis::RunCoordinator::busyChanged, this,
        [this](bool) { emit busyChanged(isBusy()); });
    connect(m_runCoordinator, &qds::analysis::RunCoordinator::finished, this,
        [this](std::shared_ptr<const SimulationRun> run, quint64) {
            if (m_taskKind != TaskKind::Named || !m_activeRequest)
                return;
            workerFinished(std::move(run), m_generation);
            m_activeRequest.reset();
        });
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
            bool revisionChanged = false;
            if (notification.modelDefinitionChanged) {
                for (RunCatalogEntry &entry : m_entries) {
                    if (entry.revisionStatus == RunRevisionStatus::Unknown || !entry.run)
                        continue;
                    const RunRevisionStatus status = entry.run->modelDefinitionRevision() == m_documentController->definitionRevision()
                        ? RunRevisionStatus::Current : RunRevisionStatus::Outdated;
                    revisionChanged = revisionChanged || entry.revisionStatus != status;
                    entry.revisionStatus = status;
                }
            }
            if (revisionChanged)
                emit namedRunsChanged();
            if (m_liveSimulationEnabled && notification.evaluationRequired)
                requestLiveRun();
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
    const QString name = runName.trimmed();
    if (name.isEmpty()) {
        emit errorOccurred(tr("Run name cannot be empty."));
        return false;
    }
    if (hasRunName(name) && !overwrite) {
        emit errorOccurred(tr("A run with this name already exists."));
        return false;
    }
    if (!m_documentController) {
        setStatus(SimulationSessionStatus::Failed);
        emit errorOccurred(tr("The document is no longer available."));
        return false;
    }
    if (interactiveSimulationEnabled()) {
        emit errorOccurred(tr("Interactive simulation is active."));
        return false;
    }
    if (isBusy()) {
        emit errorOccurred(tr("A simulation is already running."));
        return false;
    }
    qds::analysis::RunOptions options;
    options.label = name;
    options.assertionsEnabled = m_assertionCheckingEnabled;
    m_taskKind = TaskKind::Named;
    setStatus(SimulationSessionStatus::Compiling);
    QString error;
    if (!m_runCoordinator->start(options, externalDataBaseDirectory, &error)) {
        m_compilationCount = m_runCoordinator->compilationCount();
        m_dataPreparationCount = m_runCoordinator->dataPreparationCount();
        m_externalDataAnalysisCount = m_runCoordinator->externalDataAnalysisCount();
        m_externalFileReadCount = m_runCoordinator->externalFileReadCount();
        m_taskKind = TaskKind::None;
        setStatus(SimulationSessionStatus::Failed);
        if (!error.isEmpty())
            emit errorOccurred(error);
        return false;
    }
    const auto request = m_runCoordinator->activeRequest();
    m_activeRequest = std::make_shared<SimulationRunRequest>(request->plan, request->dataSnapshot,
        request->dataOptions, request->lookupValues, request->literalValues, request->lookupChoices, name,
        request->definitionRevision, request->variables, request->causes);
    ++m_generation;
    m_lastRunName = name;
    m_cachedPlan = request->plan;
    m_cachedDataSnapshot = request->dataSnapshot;
    m_cachedDataOptions = request->dataOptions;
    m_cachedLookupValues = request->lookupValues;
    m_cachedExternalSeries = m_runCoordinator->externalSeries();
    m_cachedVariables = request->variables;
    m_cachedCauses = request->causes;
    m_cachedPlanKey = SimulationPlanCacheKey {m_documentController->planRevision(), m_assertionCheckingEnabled};
    m_cachedDataDefinitionRevision = request->definitionRevision;
    m_analysisDataValid = true;
    m_compilationCount = m_runCoordinator->compilationCount();
    m_dataPreparationCount = m_runCoordinator->dataPreparationCount();
    m_externalDataAnalysisCount = m_runCoordinator->externalDataAnalysisCount();
    m_externalFileReadCount = m_runCoordinator->externalFileReadCount();
    setStatus(SimulationSessionStatus::Running);
    emit busyChanged(true);
    return true;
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

bool SimulationController::prepareSimulationPlan(const QString &externalDataBaseDirectory,
    AnalysisPreparation preparation)
{
    if (interactiveSimulationEnabled()) {
        emit errorOccurred(tr("Interactive simulation is active."));
        return false;
    }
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
    const bool loadAnalysis = preparation == AnalysisPreparation::New || !m_analysisDataValid;
    m_analysisDataValid = false;
    const SimulationPlanCacheKey cacheKey {m_documentController->planRevision(), m_assertionCheckingEnabled};
    const bool validCache = m_cachedPlan && m_cachedDataSnapshot && m_cachedDataOptions && m_cachedLookupValues
        && m_cachedPlanKey && *m_cachedPlanKey == cacheKey;
    if (loadAnalysis && validCache) {
        qds::io::ExternalDataLoadContext externalContext;
        externalContext.baseDirectory = externalDataBaseDirectory;
        qds::io::ExternalDataLoadResult loaded = qds::io::loadExternalData(
            m_documentController->document(), externalContext);
        ++m_externalDataAnalysisCount;
        m_externalFileReadCount += static_cast<quint64>(loaded.fileReads);
        if (loaded.cancelled) {
            setStatus(SimulationSessionStatus::Cancelled);
            return false;
        }
        if (!loaded.issues.isEmpty()) {
            setStatus(SimulationSessionStatus::Failed);
            emit compilationFailed(loaded.issues);
            return false;
        }
        if (!loaded.series.isEmpty()) {
            auto dataOptions = prepareSimulationDataOptions(*m_cachedPlan, m_documentController->document());
            auto lookupValues = prepareSimulationLookupValues(*m_cachedPlan, m_documentController->document());
            if (!dataOptions || !lookupValues) {
                setStatus(SimulationSessionStatus::Failed);
                emit errorOccurred(tr("Data or Lookup values do not match the simulation plan."));
                return false;
            }
            const SimulationDataPreparationContext context {&loaded.series};
            const SimulationDataPreparationResult prepared = prepareSimulationDataSnapshot(*m_cachedPlan,
                m_documentController->document(), context);
            if (!prepared.dataSnapshot) {
                setStatus(SimulationSessionStatus::Failed);
                emit compilationFailed(prepared.issues);
                return false;
            }
            m_cachedExternalSeries = std::move(loaded.series);
            m_cachedDataSnapshot = prepared.dataSnapshot;
            m_cachedDataOptions = std::move(dataOptions);
            m_cachedLookupValues = std::move(lookupValues);
            m_cachedDataDefinitionRevision = m_documentController->definitionRevision();
            ++m_dataPreparationCount;
        }
    }
    if (!validCache) {
        m_cachedPlan.reset();
        m_cachedDataSnapshot.reset();
        m_cachedDataOptions.reset();
        m_cachedLookupValues.reset();
        m_cachedExternalSeries.clear();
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
        qds::io::ExternalDataCompileResult externalCompiled = qds::io::compileExternalDataSimulation(
            *model, externalContext, cacheKey.modelPlanRevision, m_assertionCheckingEnabled);
        ++m_externalDataAnalysisCount;
        m_externalFileReadCount += static_cast<quint64>(externalCompiled.fileReads);
        SimulationCompileResult compiled = std::move(externalCompiled.compiled);
        if (compiled.cancelled) {
            setStatus(SimulationSessionStatus::Cancelled);
            return false;
        }
        if (!compiled.plan || !compiled.dataSnapshot || !compiled.dataOptions || !compiled.lookupValues) {
            setStatus(SimulationSessionStatus::Failed);
            emit compilationFailed(compiled.issues);
            return false;
        }
        m_cachedVariables = planVariables(*compiled.plan);
        m_cachedCauses = planCauses(*compiled.plan);
        m_cachedPlan = std::make_shared<const SimulationPlan>(std::move(*compiled.plan));
        m_cachedDataSnapshot = std::move(compiled.dataSnapshot);
        m_cachedDataOptions = std::move(compiled.dataOptions);
        m_cachedLookupValues = std::move(compiled.lookupValues);
        m_cachedExternalSeries = std::move(externalCompiled.externalSeries);
        m_cachedDataDefinitionRevision = m_documentController->definitionRevision();
        ++m_dataPreparationCount;
        m_cachedPlanKey = cacheKey;
    }
    auto dataOptions = prepareSimulationDataOptions(*m_cachedPlan, m_documentController->document());
    auto lookupValues = prepareSimulationLookupValues(*m_cachedPlan, m_documentController->document());
    if (!dataOptions || !lookupValues) {
        setStatus(SimulationSessionStatus::Failed);
        emit errorOccurred(tr("Data or Lookup values do not match the simulation plan."));
        return false;
    }
    const quint64 definitionRevision = m_documentController->definitionRevision();
    if (definitionRevision != m_cachedDataDefinitionRevision || *dataOptions != *m_cachedDataOptions
        || *lookupValues != *m_cachedLookupValues) {
        const SimulationDataPreparationContext context {&m_cachedExternalSeries};
        const SimulationDataPreparationResult prepared = prepareSimulationDataSnapshot(*m_cachedPlan,
            m_documentController->document(), context);
        if (!prepared.dataSnapshot) {
            setStatus(SimulationSessionStatus::Failed);
            emit compilationFailed(prepared.issues);
            return false;
        }
        m_cachedDataSnapshot = prepared.dataSnapshot;
        m_cachedDataOptions = std::move(dataOptions);
        m_cachedLookupValues = std::move(lookupValues);
        m_cachedDataDefinitionRevision = definitionRevision;
        ++m_dataPreparationCount;
    }
    m_analysisDataValid = true;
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
    if (m_taskKind == TaskKind::Live && isBusy())
        stopActiveTask();
    if (!prepareSimulationPlan(externalDataBaseDirectory, AnalysisPreparation::New))
        return false;
    m_taskKind = sensitivityTargets.isEmpty() ? TaskKind::Named : TaskKind::Sensitivity;
    if (sensitivityTargets.isEmpty())
        m_lastRunName = name;

    auto request = std::make_shared<SimulationRunRequest>(m_cachedPlan, m_cachedDataSnapshot, m_cachedDataOptions, m_cachedLookupValues,
        currentLiteralValues(m_documentController->document()), currentLookupChoices(m_documentController->document()), name,
        m_documentController->definitionRevision(), m_cachedVariables, m_cachedCauses, sensitivityTargets,
        !sensitivityTargets.isEmpty() ? currentSensitivityRanges(m_documentController->document())
                          : SensitivityRanges {}, std::nullopt,
        !sensitivityTargets.isEmpty() ? currentModelParameters(m_documentController->document()) : QSet<QString> {});
    if (!sensitivityTargets.isEmpty())
        request->sensitivityLookups = currentSensitivityLookups(m_documentController->document());
    m_activeRequest = std::move(request);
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
    if (m_taskKind == TaskKind::Live && isBusy())
        stopActiveTask();
    if (!prepareSimulationPlan(externalDataBaseDirectory, AnalysisPreparation::New))
        return false;
    m_taskKind = TaskKind::Experiment;
    ExperimentSpec resolvedSpec = spec;
    resolvedSpec.distributionTables = distributionTableValues(m_documentController->document());
    resolvedSpec.lookupAlternatives = experimentLookupAlternatives(m_documentController->document());
    auto request = std::make_shared<ExperimentRunRequest>(m_cachedPlan, m_cachedDataSnapshot, m_cachedDataOptions, m_cachedLookupValues,
        std::move(resolvedSpec), currentLiteralValues(m_documentController->document()));
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    auto *thread = new QThread(this);
    auto *worker = new ExperimentWorker(std::move(request), m_cancelRequested, generation);
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &ExperimentWorker::execute);
    connect(worker, &ExperimentWorker::experimentProgress, this, &SimulationController::experimentProgress);
    connect(worker, &ExperimentWorker::finished, this,
        [this, generation](std::shared_ptr<const ExperimentResult> result) {
            experimentWorkerFinished(std::move(result), generation);
        });
    connect(worker, &ExperimentWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    launchWorker(worker, thread, generation);
    return true;
}

std::shared_ptr<const ExperimentResult> SimulationController::runExperimentSync(const ExperimentSpec &spec,
    const QString &externalDataBaseDirectory)
{
    if (m_taskKind == TaskKind::Live && isBusy())
        stopActiveTask();
    if (isBusy())
        return {};
    if (!prepareSimulationPlan(externalDataBaseDirectory, AnalysisPreparation::New))
        return {};
    m_taskKind = TaskKind::Experiment;
    ExperimentSpec resolvedSpec = spec;
    resolvedSpec.distributionTables = distributionTableValues(m_documentController->document());
    resolvedSpec.lookupAlternatives = experimentLookupAlternatives(m_documentController->document());
    const auto request = std::make_shared<ExperimentRunRequest>(m_cachedPlan, m_cachedDataSnapshot, m_cachedDataOptions, m_cachedLookupValues,
        std::move(resolvedSpec), currentLiteralValues(m_documentController->document()));
    m_cancelRequested = std::make_shared<std::atomic_bool>(false);
    const quint64 generation = ++m_generation;
    const auto cancelFlag = m_cancelRequested;
    QPointer<SimulationController> guard(this);
    setStatus(SimulationSessionStatus::Running);
    const auto cancelled = [this, guard, generation, cancelFlag]() {
        return cancelFlag->load() || guard.isNull() || generation != m_generation;
    };
    const auto progress = [this, guard, generation, spec](int completed) {
        if (guard.isNull() || generation != m_generation)
            return;
        const int total = spec.mode == ExperimentMode::MonteCarlo || spec.mode == ExperimentMode::LatinHypercube
            ? spec.sampleCount : 0;
        emit experimentProgress(completed, total);
        QCoreApplication::processEvents();
    };
    const ExperimentResult result = evaluateExperiment(*request->plan, *request->dataSnapshot, *request->dataOptions, *request->lookupValues,
        request->spec, request->literalValues, cancelled, progress);
    if (guard.isNull() || generation != m_generation)
        return {};
    m_activeRequest.reset();
    m_cancelRequested.reset();
    m_taskKind = TaskKind::None;
    switch (result.status) {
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
    emit busyChanged(isBusy());
    return std::make_shared<const ExperimentResult>(result);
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

bool SimulationController::setAssertionCheckingEnabled(bool enabled)
{
    if (m_assertionCheckingEnabled == enabled)
        return true;
    if (isBusy() || m_liveSimulationEnabled || interactiveSimulationEnabled())
        return false;
    m_assertionCheckingEnabled = enabled;
    emit assertionCheckingChanged(enabled);
    return true;
}

bool SimulationController::setLiveSimulationEnabled(bool enabled)
{
    if (m_liveSimulationEnabled == enabled)
        return true;
    if (!enabled) {
        if (m_taskKind == TaskKind::Live && isBusy())
            stopActiveTask();
        m_liveSimulationEnabled = false;
        m_liveSessionSeed = 0;
        m_liveRun.reset();
        emit liveRunReady({});
        emit liveSimulationChanged(false);
        return true;
    }
    if (interactiveSimulationEnabled())
        return false;
    if (!m_documentController)
        return false;
    m_liveSimulationEnabled = true;
    m_liveRun.reset();
    m_nextSnapshotNumber = 1;
    const quint64 clock = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
    m_liveSessionSeed = static_cast<quint32>(clock ^ (clock >> 32))
        ^ (++m_liveSessionSerial * quint32(0x9e3779b9));
    emit liveSimulationChanged(true);
    if (!prepareSimulationPlan(m_modelFileName.isEmpty() ? QString() : QFileInfo(m_modelFileName).absolutePath(),
        AnalysisPreparation::New)) {
        emit liveRunReady({});
        return false;
    }
    setStatus(SimulationSessionStatus::Idle);
    return requestLiveRun();
}

bool SimulationController::requestLiveRun()
{
    if (!m_liveSimulationEnabled || !m_documentController)
        return false;
    if (isBusy()) {
        if (m_taskKind != TaskKind::Live)
            return false;
        stopActiveTask();
    }
    if (!prepareSimulationPlan(m_modelFileName.isEmpty() ? QString() : QFileInfo(m_modelFileName).absolutePath(),
        AnalysisPreparation::Existing)) {
        m_taskKind = TaskKind::None;
        m_liveRun.reset();
        emit liveRunReady({});
        return false;
    }
    m_taskKind = TaskKind::Live;
    m_activeRequest = std::make_shared<SimulationRunRequest>(m_cachedPlan, m_cachedDataSnapshot, m_cachedDataOptions, m_cachedLookupValues,
        currentLiteralValues(m_documentController->document()), currentLookupChoices(m_documentController->document()),
        QStringLiteral("Live"), m_documentController->definitionRevision(), m_cachedVariables, m_cachedCauses, QStringList(), SensitivityRanges {}, m_liveSessionSeed);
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
    connect(worker, &SimulationWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    launchWorker(worker, thread, generation);
    return true;
}

bool SimulationController::setInteractiveSimulationEnabled(bool enabled)
{
    if (enabled == interactiveSimulationEnabled())
        return true;
    if (!enabled) {
        m_interactiveSession.reset();
        m_interactivePlan.reset();
        m_interactiveDataSnapshot.reset();
        m_interactiveDataOptions.reset();
        m_interactiveLookupValues.reset();
        m_interactiveLookupChoices.clear();
        m_interactiveRun.reset();
        m_interactiveSnapshotLog.clear();
        m_interactiveSnapshotValues.reset();
        emit interactiveRunReady({});
        emit interactiveSimulationChanged(false);
        if (!isBusy())
            setStatus(SimulationSessionStatus::Idle);
        return true;
    }
    if (m_liveSimulationEnabled || isBusy() || !m_documentController)
        return false;
    if (!prepareSimulationPlan(m_modelFileName.isEmpty() ? QString() : QFileInfo(m_modelFileName).absolutePath(),
        AnalysisPreparation::New))
        return false;
    const quint64 clock = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
    const quint32 seed = static_cast<quint32>(clock ^ (clock >> 32)) ^ (++m_liveSessionSerial * quint32(0x9e3779b9));
    auto session = std::make_unique<InteractiveSimulationSession>(*m_cachedPlan, *m_cachedDataSnapshot, *m_cachedDataOptions,
        *m_cachedLookupValues, currentLiteralValues(m_documentController->document()), seed,
        m_documentController->document().interactiveSimulationSettings());
    const SimulationRun initial = session->initialize();
    if (initial.status() != SimulationRunStatus::Completed) {
        setStatus(SimulationSessionStatus::Failed);
        if (!reportAssertionIssues(initial.issues(), QStringLiteral("Interactive")))
            emit compilationFailed(initial.issues());
        return false;
    }
    m_interactivePlan = m_cachedPlan;
    m_interactiveDataSnapshot = m_cachedDataSnapshot;
    m_interactiveDataOptions = m_cachedDataOptions;
    m_interactiveLookupValues = m_cachedLookupValues;
    m_interactiveLookupChoices = currentLookupChoices(m_documentController->document());
    m_interactiveSession = std::move(session);
    m_interactiveSnapshotLog.clear();
    m_interactiveSnapshotValues.reset();
    m_nextSnapshotNumber = 1;
    setStatus(SimulationSessionStatus::Completed);
    emit interactiveSimulationChanged(true);
    publishInteractiveResult(initial);
    return true;
}

void SimulationController::publishInteractiveResult(const SimulationRun &result)
{
    if (!m_interactiveSession || !m_documentController)
        return;
    const SimulationRun current = result.withLookupChoices(m_interactiveLookupChoices).withMetadata(
        {0, QStringLiteral("Interactive"), m_documentController->definitionRevision(), m_cachedVariables, m_cachedCauses});
    m_interactiveRun = std::make_shared<const SimulationRun>(current);
    emit interactiveRunReady(m_interactiveRun);
}

bool SimulationController::advanceInteractive(quint64 stepCount)
{
    if (!m_interactiveSession)
        return false;
    const SimulationRun result = m_interactiveSession->advance(stepCount);
    publishInteractiveResult(result.status() == SimulationRunStatus::Completed
        ? result : m_interactiveSession->currentResult());
    if (result.status() == SimulationRunStatus::Completed)
        return true;
    if (!reportAssertionIssues(result.issues(), QStringLiteral("Interactive"))
        && !result.issues().isEmpty()) {
        emit errorOccurred(result.issues().first().message);
    }
    return false;
}

bool SimulationController::rewindInteractive(quint64 stepCount)
{
    if (!m_interactiveSession)
        return false;
    const SimulationRun result = m_interactiveSession->rewind(stepCount);
    publishInteractiveResult(result);
    return true;
}

std::optional<ModelIssue> SimulationController::setInteractiveCurrentValue(EntityId id, double value)
{
    if (!m_interactiveSession || !m_documentController)
        return ModelIssue {QString(), IssueSeverity::Error, "Interactive simulation is not active",
            "simulation-not-initialized", {}};
    const ModelElement *element = dynamic_cast<const ModelElement *>(m_documentController->document().find(id));
    if (!element)
        return ModelIssue {QString(), IssueSeverity::Error, "Interactive variable is unavailable",
            "invalid-interactive-value", {}};
    const std::optional<ModelIssue> issue = m_interactiveSession->setCurrentValue(element->nameKey(), value);
    if (!issue)
        publishInteractiveResult(m_interactiveSession->currentResult());
    return issue;
}

std::optional<ModelIssue> SimulationController::holdInteractiveCurrentValue(EntityId id)
{
    return setInteractiveCurrentValueHeld(id, true);
}

std::optional<ModelIssue> SimulationController::unholdInteractiveCurrentValue(EntityId id)
{
    return setInteractiveCurrentValueHeld(id, false);
}

std::optional<ModelIssue> SimulationController::setInteractiveCurrentValueHeld(EntityId id, bool held)
{
    if (!m_interactiveSession || !m_documentController)
        return ModelIssue {QString(), IssueSeverity::Error, "Interactive simulation is not active",
            "simulation-not-initialized", {}};
    const ModelElement *element = dynamic_cast<const ModelElement *>(m_documentController->document().find(id));
    if (!element)
        return ModelIssue {QString(), IssueSeverity::Error, "Interactive variable is unavailable",
            "invalid-interactive-value", {}};
    const std::optional<ModelIssue> issue = held
        ? m_interactiveSession->holdCurrentValue(element->nameKey())
        : m_interactiveSession->unholdCurrentValue(element->nameKey());
    if (!issue)
        publishInteractiveResult(m_interactiveSession->currentResult());
    return issue;
}

bool SimulationController::isInteractiveCurrentValueHeld(EntityId id) const
{
    if (!m_interactiveSession || !m_documentController)
        return false;
    const ModelElement *element = dynamic_cast<const ModelElement *>(m_documentController->document().find(id));
    return element && m_interactiveSession->isCurrentValueHeld(element->nameKey());
}

std::optional<double> SimulationController::interactiveCurrentValue(EntityId id) const
{
    if (!m_interactiveSession || !m_documentController)
        return std::nullopt;
    const ModelElement *element = dynamic_cast<const ModelElement *>(m_documentController->document().find(id));
    return element ? m_interactiveSession->currentValue(element->nameKey()) : std::nullopt;
}

double SimulationController::interactiveCurrentTime() const
{
    return m_interactiveSession ? m_interactiveSession->currentTime() : 0.0;
}

quint64 SimulationController::interactiveCurrentStep() const
{
    return m_interactiveSession ? m_interactiveSession->currentStepIndex() : 0;
}

quint64 SimulationController::interactiveTotalSteps() const
{
    if (!m_interactivePlan)
        return 0;
    const SimulationSettings &settings = m_interactivePlan->settings();
    return static_cast<quint64>(std::ceil((settings.finalTime() - settings.initialTime()) / settings.timeStep()));
}

QVector<InteractiveEditEntry> SimulationController::interactiveEditLog() const
{
    return m_interactiveSession ? m_interactiveSession->editLog() : QVector<InteractiveEditEntry> {};
}

bool SimulationController::interactiveBranchSnapshotted() const
{
    return m_interactiveSession && m_interactiveSnapshotValues
        && m_interactiveSnapshotStep == m_interactiveSession->currentStepIndex()
        && m_interactiveSession->editLog() == m_interactiveSnapshotLog
        && interactiveCurrentValues() == *m_interactiveSnapshotValues;
}

QHash<EntityId, double> SimulationController::interactiveCurrentValues() const
{
    QHash<EntityId, double> values;
    if (!m_interactiveSession || !m_documentController)
        return values;
    for (const ModelElement &element : m_documentController->document().model().elements()) {
        const std::optional<double> value = m_interactiveSession->currentValue(element.nameKey());
        if (value)
            values.insert(element.id(), *value);
    }
    return values;
}

void SimulationController::stopActiveTask()
{
    if (m_taskKind == TaskKind::Named && m_runCoordinator) {
        m_runCoordinator->reset();
        ++m_generation;
        m_activeRequest.reset();
        m_taskKind = TaskKind::None;
        setStatus(SimulationSessionStatus::Idle);
        emit busyChanged(false);
        return;
    }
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
    m_cancelRequested.reset();
    m_taskKind = TaskKind::None;
    setStatus(SimulationSessionStatus::Idle);
    emit busyChanged(isBusy());
}

void SimulationController::cancel()
{
    if (m_taskKind == TaskKind::Named && m_runCoordinator && m_runCoordinator->isBusy()) {
        m_runCoordinator->cancel();
        setStatus(SimulationSessionStatus::Cancelling);
        return;
    }
    if (!isBusy() || !m_cancelRequested)
        return;
    m_cancelRequested->store(true);
    setStatus(SimulationSessionStatus::Cancelling);
}

void SimulationController::reset()
{
    const bool hadAssertionChecking = m_assertionCheckingEnabled;
    const bool hadLiveSession = m_liveSimulationEnabled || m_liveRun != nullptr;
    const bool hadInteractiveSession = interactiveSimulationEnabled() || m_interactiveRun != nullptr;
    if (m_runCoordinator)
        m_runCoordinator->reset();
    m_assertionCheckingEnabled = false;
    m_liveSimulationEnabled = false;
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
    m_taskKind = TaskKind::None;
    m_cachedPlan.reset();
    m_cachedDataSnapshot.reset();
    m_cachedDataOptions.reset();
    m_cachedLookupValues.reset();
    m_cachedExternalSeries.clear();
    m_cachedVariables.clear();
    m_cachedCauses.clear();
    m_cachedPlanKey.reset();
    m_compilationCount = 0;
    m_dataPreparationCount = 0;
    m_externalDataAnalysisCount = 0;
    m_externalFileReadCount = 0;
    m_cachedDataDefinitionRevision = 0;
    m_analysisDataValid = false;
    m_cancelRequested.reset();
    m_lastRun.reset();
    m_lastRunName.clear();
    m_lastRunId = 0;
    m_workbenchVariable = 0;
    m_workbenchNameKey.clear();
    m_entries.clear();
    m_modelFileName.clear();
    m_resultsDirectory.clear();
    m_configuredResultsDirectory.clear();
    m_customResultsDirectory = false;
    m_liveSessionSeed = 0;
    m_nextSnapshotNumber = 1;
    m_liveRun.reset();
    m_interactiveSession.reset();
    m_interactivePlan.reset();
    m_interactiveDataSnapshot.reset();
    m_interactiveDataOptions.reset();
    m_interactiveLookupValues.reset();
    m_interactiveLookupChoices.clear();
    m_interactiveRun.reset();
    m_interactiveSnapshotLog.clear();
    m_interactiveSnapshotValues.reset();
    emit workbenchVariableChanged();
    m_nextRunId = 1;
    if (hadAssertionChecking)
        emit assertionCheckingChanged(false);
    if (hadLiveSession) {
        emit liveRunReady({});
        emit liveSimulationChanged(false);
    }
    if (hadInteractiveSession) {
        emit interactiveRunReady({});
        emit interactiveSimulationChanged(false);
    }
    setStatus(SimulationSessionStatus::Idle);
    emit namedRunsChanged();
}

bool SimulationController::isBusy() const
{
    return m_thread != nullptr || (m_runCoordinator && m_runCoordinator->isBusy())
        || m_status == SimulationSessionStatus::Compiling
        || m_status == SimulationSessionStatus::Running || m_status == SimulationSessionStatus::Cancelling;
}

int SimulationController::entryIndex(RunId id) const
{
    for (int index = 0; index < m_entries.size(); ++index) {
        if (m_entries[index].id == id)
            return index;
    }
    return -1;
}

int SimulationController::nameIndex(const QString &name) const
{
    const QString trimmed = name.trimmed();
    for (int index = 0; index < m_entries.size(); ++index) {
        if (m_entries[index].displayName.compare(trimmed, Qt::CaseInsensitive) == 0)
            return index;
    }
    return -1;
}

QVector<SimulationRun> SimulationController::runs() const
{
    QVector<SimulationRun> result;
    for (const RunCatalogEntry &entry : m_entries) {
        if (entry.loaded && entry.run)
            result.push_back(*entry.run);
    }
    return result;
}

RunPresentation SimulationController::runPresentation(RunId id) const
{
    if (id == 0)
        return m_interactiveSession ? RunPresentation {QColor(165, 80, 180), Qt::DashDotLine} : liveRunPresentation();
    const int index = entryIndex(id);
    return index >= 0 ? m_entries[index].presentation : RunPresentation {};
}

RunPresentation SimulationController::allocateRunPresentation() const
{
    QSet<quint64> usedPresentations;
    QSet<QRgb> usedColors;
    for (const RunCatalogEntry &entry : m_entries) {
        usedPresentations.insert(runPresentationKey(entry.presentation));
        usedColors.insert(entry.presentation.color.rgb());
    }
    usedPresentations.insert(runPresentationKey(liveRunPresentation()));
    usedColors.insert(liveRunPresentation().color.rgb());
    const QVector<QColor> &palette = runColorPalette();
    for (int index = 0; index < palette.size() * 2; ++index) {
        const RunPresentation candidate {palette[index % palette.size()],
            index < palette.size() ? Qt::SolidLine : Qt::DashLine};
        if (!usedPresentations.contains(runPresentationKey(candidate)))
            return candidate;
    }
    for (quint64 serial = 0;; ++serial) {
        const RunPresentation candidate = generatedRunPresentation(serial);
        if (!usedColors.contains(candidate.color.rgb())
            && !usedPresentations.contains(runPresentationKey(candidate)))
            return candidate;
    }
}

bool SimulationController::hasRunName(const QString &name) const
{
    return nameIndex(name) >= 0;
}

RunId SimulationController::takeSnapshot()
{
    std::shared_ptr<const SimulationRun> source;
    if (m_liveSimulationEnabled && m_liveRun && m_liveRun->status() == SimulationRunStatus::Completed) {
        source = m_liveRun;
    } else if (m_interactiveSession && m_interactiveRun && m_interactivePlan
        && interactiveCurrentTime() == m_interactivePlan->settings().finalTime()) {
        source = m_interactiveRun;
    } else {
        return 0;
    }
    QString name;
    QString path;
    do {
        name = QStringLiteral("Snapshot%1").arg(m_nextSnapshotNumber++);
        path = m_resultsDirectory.isEmpty() ? QString()
            : QDir(m_resultsDirectory).filePath(qds::io::RunFile::encodedFileName(name));
    } while (hasRunName(name) || (!path.isEmpty() && QFileInfo::exists(path)));

    const RunId id = m_nextRunId;
    QHash<QString, QVector<QString>> causes;
    for (const RunVariableInfo &variable : source->variables())
        causes.insert(variable.nameKey(), source->causes(variable.nameKey()));
    SimulationRun snapshot = source->withMetadata({id, name, source->modelDefinitionRevision(),
        source->variables(), causes});
    if (m_interactiveSession && source == m_interactiveRun)
        snapshot = snapshot.withInteractiveEditLog(m_interactiveSession->editLog());
    if (!path.isEmpty()) {
        if (!QDir().mkpath(m_resultsDirectory)) {
            emit errorOccurred(tr("Could not create the Run directory."));
            return 0;
        }
        QString error;
        if (!qds::io::RunFile::write(path, snapshot, &error)) {
            emit errorOccurred(error);
            return 0;
        }
    }
    ++m_nextRunId;
    RunCatalogEntry entry;
    entry.id = id;
    entry.presentation = allocateRunPresentation();
    entry.displayName = name;
    entry.filePath = path;
    entry.loaded = true;
    entry.run = std::make_shared<const SimulationRun>(snapshot);
    entry.revisionStatus = m_documentController
            && snapshot.modelDefinitionRevision() == m_documentController->definitionRevision()
        ? RunRevisionStatus::Current : RunRevisionStatus::Outdated;
    entry.contentHash = path.isEmpty() ? QByteArray() : fileHash(path);
    m_entries.prepend(std::move(entry));
    if (m_interactiveSession && source == m_interactiveRun) {
        m_interactiveSnapshotStep = m_interactiveSession->currentStepIndex();
        m_interactiveSnapshotLog = m_interactiveSession->editLog();
        m_interactiveSnapshotValues = interactiveCurrentValues();
        emit interactiveRunReady(m_interactiveRun);
    }
    emit namedRunsChanged();
    return id;
}

bool SimulationController::isOutdated(const SimulationRun &run) const
{
    return revisionStatus(run) != RunRevisionStatus::Current;
}

RunRevisionStatus SimulationController::revisionStatus(const SimulationRun &run) const
{
    const int index = entryIndex(run.id());
    if (index >= 0)
        return m_entries[index].revisionStatus;
    return m_documentController && run.modelDefinitionRevision() == m_documentController->definitionRevision()
        ? RunRevisionStatus::Current : RunRevisionStatus::Outdated;
}

void SimulationController::applyModelParametersError(const QString &message)
{
    emit errorOccurred(message);
}

std::optional<int> SimulationController::applyModelParametersFromRun(RunId id)
{
    if (!m_documentController || isBusy() || interactiveSimulationEnabled()) {
        applyModelParametersError(tr("Model Parameters can only be applied while no simulation or Interactive session is active."));
        return std::nullopt;
    }
    const int index = entryIndex(id);
    if (index < 0) {
        applyModelParametersError(tr("The selected Run is not available."));
        return std::nullopt;
    }
    const RunCatalogEntry &entry = m_entries[index];
    if (!entry.loaded || !entry.run || entry.revisionStatus != RunRevisionStatus::Current) {
        applyModelParametersError(tr("Model Parameters can only be applied from a loaded Current Run."));
        return std::nullopt;
    }

    const SimulationRun &run = *entry.run;
    QHash<QString, ScalarLiteralTargetKind> sourceKinds;
    for (const RunVariableInfo &variable : run.variables()) {
        if (variable.inputKind())
            sourceKinds.insert(variable.nameKey(), *variable.inputKind());
    }
    QVector<QPair<EntityId, double>> values;
    QVector<QPair<EntityId, QString>> choices;
    const Document &document = m_documentController->document();
    for (const ModelElement &element : document.model().elements()) {
        const EntityId elementId = element.id();
        if (!document.isModelParameter(elementId))
            continue;
        const auto kind = document.scalarLiteralTargetKind(elementId);
        if (kind) {
            const auto source = sourceKinds.constFind(element.nameKey());
            if (source == sourceKinds.constEnd() || source.value() != *kind)
                continue;
            const std::optional<double> value = run.literalValue(element.nameKey());
            if (!value || !std::isfinite(*value)) {
                applyModelParametersError(tr("The selected Run contains an invalid Literal value."));
                return std::nullopt;
            }
            values.push_back({elementId, *value});
            continue;
        }
        const auto *lookup = dynamic_cast<const Lookup *>(&element);
        if (!lookup)
            continue;
        const std::optional<SimulationRunLookupChoice> choice = run.lookupChoice(element.nameKey());
        if (!choice)
            continue;
        if (!lookup->alternatives().find(choice->choiceKey)) {
            applyModelParametersError(tr("The selected Run contains an unknown Lookup choice."));
            return std::nullopt;
        }
        choices.push_back({elementId, choice->choiceKey});
    }
    const std::optional<int> applied = m_documentController->applyModelParameterValues(values, choices);
    if (!applied) {
        applyModelParametersError(tr("The Model Parameters could not be applied."));
        return std::nullopt;
    }
    return applied;
}

bool SimulationController::loadEntry(RunCatalogEntry &entry, QString *errorMessage)
{
    if (entry.filePath.isEmpty()) {
        if (entry.run) {
            entry.loaded = true;
            return true;
        }
        if (errorMessage)
            *errorMessage = tr("The memory-only Run has no file to reload.");
        return false;
    }
    QString error;
    const auto loaded = qds::io::RunFile::read(entry.filePath, &error);
    if (!loaded) {
        entry.loadFailed = true;
        entry.diagnostic = error;
        if (errorMessage)
            *errorMessage = error;
        return false;
    }
    QHash<QString, QVector<QString>> causes;
    for (const RunVariableInfo &variable : loaded->variables())
        causes.insert(variable.nameKey(), loaded->causes(variable.nameKey()));
    const SimulationRun bound = loaded->withMetadata({entry.id, entry.displayName, loaded->modelDefinitionRevision(),
        loaded->variables(), causes});
    entry.run = std::make_shared<const SimulationRun>(bound);
    entry.loaded = true;
    entry.loadFailed = false;
    entry.revisionStatus = RunRevisionStatus::Unknown;
    entry.contentHash = fileHash(entry.filePath);
    entry.diagnostic.clear();
    return true;
}

bool SimulationController::setRunLoaded(RunId id, bool loaded, QString *errorMessage)
{
    const int index = entryIndex(id);
    if (index < 0)
        return false;
    RunCatalogEntry &entry = m_entries[index];
    if (loaded == entry.loaded && (!loaded || entry.run))
        return true;
    if (loaded) {
        QString error;
        if (!loadEntry(entry, &error)) {
            if (errorMessage)
                *errorMessage = error;
            emit errorOccurred(error);
            return false;
        }
    } else {
        if (entry.filePath.isEmpty()) {
            const QString error = tr("A memory-only Run cannot be unloaded. Save the document first.");
            if (errorMessage)
                *errorMessage = error;
            emit errorOccurred(error);
            return false;
        }
        entry.loaded = false;
        entry.run.reset();
        entry.revisionStatus = RunRevisionStatus::Unknown;
    }
    emit namedRunsChanged();
    return true;
}

bool SimulationController::isRunLoaded(RunId id) const
{
    const int index = entryIndex(id);
    return index >= 0 && m_entries[index].loaded;
}

bool SimulationController::reloadRun(RunId id, QString *errorMessage)
{
    const int index = entryIndex(id);
    if (index < 0)
        return false;
    QString error;
    if (!loadEntry(m_entries[index], &error)) {
        if (errorMessage)
            *errorMessage = error;
        emit errorOccurred(error);
        return false;
    }
    emit namedRunsChanged();
    return true;
}

bool SimulationController::renameRun(RunId id, const QString &name, QString *errorMessage)
{
    const int index = entryIndex(id);
    const QString trimmed = name.trimmed();
    const int duplicate = nameIndex(trimmed);
    if (index < 0 || trimmed.isEmpty() || (duplicate >= 0 && duplicate != index)) {
        if (errorMessage)
            *errorMessage = tr("The Run name is empty or already in use.");
        return false;
    }
    RunCatalogEntry &entry = m_entries[index];
    QString updatedPath = entry.filePath;
    if (!entry.filePath.isEmpty()) {
        updatedPath = QFileInfo(entry.filePath).absoluteDir().filePath(qds::io::RunFile::encodedFileName(trimmed));
        if (updatedPath.compare(entry.filePath, Qt::CaseInsensitive) != 0) {
            if (QFileInfo::exists(updatedPath)) {
                if (errorMessage)
                    *errorMessage = tr("The target Run file already exists.");
                return false;
            }
            if (QFileInfo::exists(entry.filePath) && !QFile::rename(entry.filePath, updatedPath)) {
                if (errorMessage)
                    *errorMessage = tr("Could not rename the Run file.");
                return false;
            }
        }
    }
    entry.displayName = trimmed;
    entry.filePath = updatedPath;
    if (entry.run) {
        QHash<QString, QVector<QString>> causes;
        for (const RunVariableInfo &variable : entry.run->variables())
            causes.insert(variable.nameKey(), entry.run->causes(variable.nameKey()));
        entry.run = std::make_shared<const SimulationRun>(entry.run->withMetadata({entry.id, trimmed,
            entry.run->modelDefinitionRevision(), entry.run->variables(), causes}));
    }
    emit namedRunsChanged();
    return true;
}

QVector<RunOperationResult> SimulationController::deleteRuns(const QVector<RunId> &ids)
{
    QVector<RunOperationResult> results;
    bool changed = false;
    for (RunId id : ids) {
        const int index = entryIndex(id);
        if (index < 0)
            continue;
        const RunCatalogEntry &entry = m_entries[index];
        RunOperationResult result;
        result.id = id;
        if (!entry.filePath.isEmpty() && QFileInfo::exists(entry.filePath) && !QFile::remove(entry.filePath)) {
            result.error = tr("Could not delete the Run file: %1").arg(entry.filePath);
        } else {
            result.success = true;
            m_entries.removeAt(index);
            changed = true;
        }
        results.push_back(result);
        if (!result.success)
            emit errorOccurred(result.error);
    }
    if (changed)
        emit namedRunsChanged();
    return results;
}

QString SimulationController::updateResultsDirectory(const QString &modelFileName, bool customDirectory,
    const QString &directory) const
{
    const QFileInfo model(modelFileName);
    const QString base = modelFileName.isEmpty() ? QString() : model.absolutePath();
    if (!customDirectory)
        return base.isEmpty() ? QString() : QDir(base).filePath(model.completeBaseName() + QStringLiteral(".runs"));
    const QString trimmed = directory.trimmed();
    if (trimmed.isEmpty())
        return {};
    const QFileInfo configured(trimmed);
    if (configured.isAbsolute())
        return QDir::cleanPath(configured.absoluteFilePath());
    return base.isEmpty() ? QString() : QDir::cleanPath(QDir(base).absoluteFilePath(trimmed));
}

void SimulationController::refreshRuns()
{
    if (m_resultsDirectory.isEmpty())
        return;
    QString error;
    const QVector<qds::io::RunFileDiscovery> discovered = qds::io::RunFile::scan(m_resultsDirectory, &error);
    if (!error.isEmpty())
        emit errorOccurred(error);
    QSet<QString> seen;
    for (const qds::io::RunFileDiscovery &file : discovered) {
        const QString path = QFileInfo(file.filePath).absoluteFilePath();
        seen.insert(path);
        int index = -1;
        for (int current = 0; current < m_entries.size(); ++current) {
            if (m_entries[current].filePath.compare(path, Qt::CaseInsensitive) == 0) {
                index = current;
                break;
            }
        }
        if (index < 0) {
            RunCatalogEntry entry;
            entry.id = m_nextRunId++;
            entry.presentation = allocateRunPresentation();
            entry.displayName = file.suggestedName;
            entry.filePath = path;
            entry.contentHash = file.contentHash;
            entry.diagnostic = file.diagnostic;
            entry.revisionStatus = RunRevisionStatus::Unknown;
            m_entries.push_back(std::move(entry));
            continue;
        }
        RunCatalogEntry &entry = m_entries[index];
        const bool changed = !entry.contentHash.isEmpty() && entry.contentHash != file.contentHash;
        if (changed) {
            entry.loadFailed = false;
            entry.diagnostic = tr("External change");
        } else if (!entry.loadFailed) {
            entry.diagnostic = file.diagnostic;
        }
        if (!entry.loaded || !changed)
            entry.contentHash = file.contentHash;
    }
    for (int index = m_entries.size() - 1; index >= 0; --index) {
        RunCatalogEntry &entry = m_entries[index];
        if (entry.filePath.isEmpty())
            continue;
        const bool currentDirectory = QFileInfo(entry.filePath).absolutePath().compare(
            QDir(m_resultsDirectory).absolutePath(), Qt::CaseInsensitive) == 0;
        if (!currentDirectory)
            continue;
        if (!QFileInfo::exists(entry.filePath)) {
            if (entry.loaded)
                entry.diagnostic = tr("Missing file");
            else
                m_entries.removeAt(index);
            continue;
        }
        if (seen.contains(entry.filePath))
            continue;
        if (entry.loaded)
            entry.diagnostic = tr("Missing file");
        else
            m_entries.removeAt(index);
    }
    emit namedRunsChanged();
}

void SimulationController::configureDocument(const QString &modelFileName, bool customDirectory,
    const QString &directory)
{
    m_modelFileName = modelFileName;
    m_customResultsDirectory = customDirectory;
    m_configuredResultsDirectory = directory;
    m_resultsDirectory = updateResultsDirectory(modelFileName, customDirectory, directory);
    refreshRuns();
}

void SimulationController::documentSaved(const QString &modelFileName)
{
    m_modelFileName = modelFileName;
    m_resultsDirectory = updateResultsDirectory(modelFileName, m_customResultsDirectory, m_configuredResultsDirectory);
    persistMemoryRuns();
    refreshRuns();
}

bool SimulationController::persistMemoryRuns()
{
    if (m_resultsDirectory.isEmpty())
        return true;
    bool success = true;
    for (RunCatalogEntry &entry : m_entries) {
        if (!entry.filePath.isEmpty() || !entry.run)
            continue;
        const QString path = QDir(m_resultsDirectory).filePath(qds::io::RunFile::encodedFileName(entry.displayName));
        if (QFileInfo::exists(path)) {
            entry.diagnostic = tr("A Run file with this name already exists.");
            success = false;
            emit errorOccurred(entry.diagnostic);
            continue;
        }
        if (!QDir().mkpath(m_resultsDirectory)) {
            entry.diagnostic = tr("Could not create the Run directory.");
            success = false;
            emit errorOccurred(entry.diagnostic);
            continue;
        }
        QString error;
        if (!qds::io::RunFile::write(path, *entry.run, &error)) {
            entry.diagnostic = error;
            success = false;
            emit errorOccurred(error);
            continue;
        }
        entry.filePath = path;
        entry.contentHash = fileHash(path);
        entry.diagnostic.clear();
    }
    return success;
}

bool SimulationController::setResultsDirectory(bool customDirectory, const QString &directory, QString *errorMessage)
{
    if (customDirectory && directory.trimmed().isEmpty()) {
        if (errorMessage)
            *errorMessage = tr("Select a custom Run directory.");
        return false;
    }
    m_customResultsDirectory = customDirectory;
    m_configuredResultsDirectory = directory.trimmed();
    m_resultsDirectory = updateResultsDirectory(m_modelFileName, customDirectory, directory);
    refreshRuns();
    return true;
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

bool SimulationController::reportAssertionIssues(const QVector<ModelIssue> &issues, const QString &runName)
{
    const bool found = std::any_of(issues.begin(), issues.end(), [](const ModelIssue &issue) {
        return issue.code.startsWith(QStringLiteral("assertion-"));
    });
    if (found)
        emit assertionIssuesDetected(issues, runName);
    return found;
}

void SimulationController::workerFinished(std::shared_ptr<const SimulationRun> run, quint64 generation)
{
    if (generation != m_generation || !m_activeRequest)
        return;
    if (m_taskKind == TaskKind::Live) {
        liveWorkerFinished(std::move(run), generation);
        return;
    }
    m_lastRun = std::move(run);
    m_lastRunName = m_activeRequest->runName;
    switch (m_lastRun->status()) {
    case SimulationRunStatus::Completed: {
        SimulationRun named = m_lastRun->withMetadata({m_nextRunId++, m_activeRequest->runName,
            m_activeRequest->modelDefinitionRevision, m_activeRequest->variables, m_activeRequest->causes});
        m_lastRun = std::make_shared<const SimulationRun>(named);
        m_lastRunId = 0;
        const int existing = nameIndex(m_activeRequest->runName);
        QString path;
        if (!m_resultsDirectory.isEmpty())
            path = QDir(m_resultsDirectory).filePath(qds::io::RunFile::encodedFileName(named.name()));
        bool persisted = true;
        if (!path.isEmpty()) {
            if (QFileInfo::exists(path)
                && (existing < 0 || m_entries[existing].filePath.compare(path, Qt::CaseInsensitive) != 0)) {
                persisted = false;
                emit errorOccurred(tr("A different Run file already uses this name."));
            } else if (!QDir().mkpath(m_resultsDirectory)) {
                persisted = false;
                emit errorOccurred(tr("Could not create the Run directory."));
            } else {
                QString error;
                if (!qds::io::RunFile::write(path, named, &error)) {
                    persisted = false;
                    emit errorOccurred(error);
                }
            }
        }
        if (!persisted) {
            setStatus(SimulationSessionStatus::Completed);
            break;
        }
        RunCatalogEntry entry;
        entry.id = named.id();
        entry.presentation = allocateRunPresentation();
        entry.displayName = named.name();
        entry.filePath = path;
        entry.loaded = true;
        entry.run = m_lastRun;
        entry.revisionStatus = m_documentController
                && named.modelDefinitionRevision() == m_documentController->definitionRevision()
            ? RunRevisionStatus::Current : RunRevisionStatus::Outdated;
        entry.contentHash = path.isEmpty() ? QByteArray() : fileHash(path);
        if (existing >= 0)
            m_entries.removeAt(existing);
        m_entries.prepend(std::move(entry));
        m_lastRunId = named.id();
        setStatus(SimulationSessionStatus::Completed);
        emit namedRunsChanged();
        break;
    }
    case SimulationRunStatus::Cancelled:
        m_lastRunId = 0;
        setStatus(SimulationSessionStatus::Cancelled);
        break;
    case SimulationRunStatus::Failed:
        m_lastRunId = 0;
        setStatus(SimulationSessionStatus::Failed);
        reportAssertionIssues(m_lastRun->issues(), m_activeRequest->runName);
        break;
    }
    emit runTerminated(m_lastRun);
}

void SimulationController::liveWorkerFinished(std::shared_ptr<const SimulationRun> run, quint64 generation)
{
    if (generation != m_generation || m_taskKind != TaskKind::Live || !m_activeRequest)
        return;
    switch (run->status()) {
    case SimulationRunStatus::Completed: {
        const SimulationRun live = run->withMetadata({0, QStringLiteral("Live"), m_activeRequest->modelDefinitionRevision,
            m_activeRequest->variables, m_activeRequest->causes});
        m_liveRun = std::make_shared<const SimulationRun>(live);
        setStatus(SimulationSessionStatus::Completed);
        emit liveRunReady(m_liveRun);
        break;
    }
    case SimulationRunStatus::Cancelled:
        setStatus(SimulationSessionStatus::Cancelled);
        break;
    case SimulationRunStatus::Failed:
        setStatus(SimulationSessionStatus::Failed);
        reportAssertionIssues(run->issues(), QStringLiteral("Live"));
        break;
    }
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
    m_taskKind = TaskKind::None;
    emit busyChanged(isBusy());
}

#include "SimulationController.moc"
