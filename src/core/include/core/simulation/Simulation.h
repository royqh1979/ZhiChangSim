#pragma once

#include <core/SimulationSettings.h>
#include <core/Data.h>
#include <core/Lookup.h>
#include <core/Macro.h>
#include <core/Validation.h>
#include <core/Value.h>
#include <core/formula/Formula.h>

#include <QHash>
#include <QSet>
#include <QVector>

#include <functional>
#include <memory>
#include <optional>

namespace qds::core {

class Document;
struct PlanData;
struct SimulationIssue;
struct SimulationCompileResult;

using RunId = quint64;
using SimulationLiteralValues = QHash<QString, double>;

class RunVariableInfo
{
public:
    RunVariableInfo(QString displayName, QString nameKey, QString unit, ElementKind kind,
        std::optional<ScalarLiteralTargetKind> inputKind = std::nullopt);

    const QString &displayName() const { return m_displayName; }
    const QString &nameKey() const { return m_nameKey; }
    const QString &unit() const { return m_unit; }
    ElementKind kind() const { return m_kind; }
    std::optional<ScalarLiteralTargetKind> inputKind() const { return m_inputKind; }

private:
    QString m_displayName;
    QString m_nameKey;
    QString m_unit;
    ElementKind m_kind;
    std::optional<ScalarLiteralTargetKind> m_inputKind;
};

struct SimulationRunMetadata {
    RunId id = 0;
    QString name;
    quint64 modelDefinitionRevision = 0;
    QVector<RunVariableInfo> variables;
    QHash<QString, QVector<QString>> causes;
};

class ArrayLayout
{
public:
    const QVector<QString> &dimensions() const { return m_dimensions; }
    const QVector<std::size_t> &shape() const { return m_shape; }
    std::size_t count() const { return m_count; }
    std::size_t flatIndex(std::size_t logicalFlat) const { return logicalFlat; }
    std::optional<std::size_t> flatIndex(const QVector<std::size_t> &indices) const;

private:
    friend SimulationCompileResult compileSimulation(const Document &document, quint64 modelPlanRevision,
        const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled);
    friend SimulationCompileResult compileSimulationInternal(const Document &document, quint64 modelPlanRevision,
        const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled, bool includeDisabledAssertions);
    ArrayLayout(QVector<QString> dimensions, QVector<std::size_t> shape);

    QVector<QString> m_dimensions;
    QVector<std::size_t> m_shape;
    QVector<std::size_t> m_strides;
    std::size_t m_count;
};

enum class SimulationTaskKind {
    EvaluateVariable,
    SampleDelayInput,
    EvaluateAndSampleDelay,
    SampleConveyorInput,
    SolveSimultaneous,
    SolveFindZero
};

struct SimulationTask {
    SimulationTaskKind kind = SimulationTaskKind::EvaluateVariable;
    StateSlot variable = 0;
    std::size_t delay = 0;
    std::size_t group = 0;
};

class SimulationPlan
{
public:
    SimulationPlan(SimulationPlan &&) noexcept;
    SimulationPlan &operator=(SimulationPlan &&) noexcept;
    SimulationPlan(const SimulationPlan &) = delete;
    SimulationPlan &operator=(const SimulationPlan &) = delete;
    ~SimulationPlan();

    const SimulationSettings &settings() const;
    QVector<QString> outputNameKeys() const;
    QVector<RunVariableInfo> outputVariables() const;
    SimulationLiteralValues defaultLiteralValues() const;
    quint64 modelPlanRevision() const;
    bool isLiteralVariable(const QString &nameKey) const;
    bool isScalarLiteralVariable(const QString &nameKey) const;
    std::optional<ScalarLiteralTargetKind> scalarLiteralTargetKind(const QString &nameKey) const;
    const std::optional<quint32> &noiseSeed() const;
    bool requiresSplitScheduling() const;
    bool hasAssertions() const;
    const QVector<SimulationTask> &evaluationTasks() const;
    QVector<QString> references(const QString &nameKey) const;
    QVector<QString> directCauses(const QString &nameKey) const;

private:
    friend SimulationCompileResult compileSimulation(const Document &document, quint64 modelPlanRevision,
        const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled);
    friend SimulationCompileResult compileSimulationInternal(const Document &document, quint64 modelPlanRevision,
        const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled, bool includeDisabledAssertions);
    friend class SimulationBinder;
    friend class SimulationScheduler;
    friend class SimulationRunner;
    friend class SimulationExecution;
    friend PlanData &planData(SimulationPlan &plan);
    friend const PlanData &planData(const SimulationPlan &plan);
    SimulationPlan();

    bool isLiteralVariable(EntityId id) const;
    bool isScalarLiteralVariable(EntityId id) const;
    std::optional<ScalarLiteralTargetKind> scalarLiteralTargetKind(EntityId id) const;
    QVector<EntityId> references(EntityId dependent) const;

    std::unique_ptr<PlanData> m_data;
};

struct SimulationCompileResult {
    std::optional<SimulationPlan> plan;
    std::shared_ptr<const DataSnapshot> dataSnapshot;
    std::shared_ptr<const SimulationDataOptions> dataOptions;
    std::shared_ptr<const SimulationLookupValues> lookupValues;
    QVector<ModelIssue> issues;
    bool cancelled = false;
};

struct SimulationDataPreparationContext {
    const QHash<QString, DataSeries> *externalSeries = nullptr;
};

struct SimulationDataPreparationResult {
    std::shared_ptr<const DataSnapshot> dataSnapshot;
    QVector<ModelIssue> issues;
};

SimulationDataPreparationResult prepareSimulationDataSnapshot(const SimulationPlan &plan, const Document &document,
    const SimulationDataPreparationContext &context);
SimulationCompileResult compileSimulation(const Document &document, quint64 modelPlanRevision = 0,
    const QHash<QString, DataSeries> *externalSeries = nullptr, bool assertionsEnabled = false);
QVector<ModelIssue> validateSimulationAssertions(const Document &document);

enum class SimulationRunStatus {
    Completed,
    Cancelled,
    Failed
};

struct InteractiveEditEntry;

struct SimulationRunVariableData {
    QString displayName;
    QString nameKey;
    QString unit;
    ElementKind kind = ElementKind::Variable;
    std::optional<ScalarLiteralTargetKind> inputKind;
    bool array = false;
    QVector<double> scalar;
    QVector<ArrayValue> arrayValues;
};

struct SimulationRunLookupChoice {
    QString lookupDisplayName;
    QString lookupNameKey;
    QString choiceKey;
    QString choiceDisplayName;

    bool operator==(const SimulationRunLookupChoice &other) const
    {
        return lookupDisplayName == other.lookupDisplayName && lookupNameKey == other.lookupNameKey
            && choiceKey == other.choiceKey && choiceDisplayName == other.choiceDisplayName;
    }
};

struct SimulationRunData {
    RunId id = 0;
    QString name;
    quint64 modelDefinitionRevision = 0;
    SimulationRunStatus status = SimulationRunStatus::Failed;
    SimulationSettings settings;
    QVector<double> times;
    QVector<SimulationRunVariableData> variables;
    QHash<QString, QVector<QString>> causes;
    QVector<ModelIssue> issues;
    std::optional<double> endTime;
    QHash<QString, double> literalValues;
    QVector<SimulationRunLookupChoice> lookupChoices;
    QVector<InteractiveEditEntry> interactiveEditLog;
};

class SimulationRun
{
public:
    RunId id() const { return m_id; }
    const QString &name() const { return m_name; }
    quint64 modelDefinitionRevision() const { return m_modelDefinitionRevision; }
    const QVector<RunVariableInfo> &variables() const { return m_variables; }
    QVector<QString> causes(const QString &nameKey) const;
    static std::optional<SimulationRun> fromData(SimulationRunData data);
    SimulationRun withMetadata(SimulationRunMetadata metadata) const;
    SimulationRun withLookupChoices(QVector<SimulationRunLookupChoice> choices) const;
    SimulationRun withInteractiveEditLog(QVector<InteractiveEditEntry> entries) const;

    SimulationRunStatus status() const { return m_status; }
    const SimulationSettings &settings() const { return m_settings; }
    const QVector<double> &times() const { return m_times; }
    const QVector<ModelIssue> &issues() const { return m_issues; }
    std::optional<double> endTime() const { return m_endTime; }
    QVector<double> series(const QString &nameKey) const;
    QVector<ArrayValue> arraySeries(const QString &nameKey) const;
    bool isArraySeries(const QString &nameKey) const;
    std::optional<double> literalValue(const QString &nameKey) const;
    const QVector<SimulationRunLookupChoice> &lookupChoices() const { return m_lookupChoices; }
    std::optional<SimulationRunLookupChoice> lookupChoice(const QString &nameKey) const;
    const QVector<InteractiveEditEntry> &interactiveEditLog() const { return m_interactiveEditLog; }

private:
    friend class SimulationRunner;
    friend class SimulationExecution;
    friend struct SimulationCheckpoint;
    friend class InteractiveSimulationSession;
    SimulationRun() = default;

    RunId m_id = 0;
    QString m_name;
    quint64 m_modelDefinitionRevision = 0;
    QVector<RunVariableInfo> m_variables;
    QHash<QString, QVector<QString>> m_causes;
    SimulationRunStatus m_status = SimulationRunStatus::Failed;
    SimulationSettings m_settings;
    QVector<double> m_times;
    struct VariableHistory {
        bool array = false;
        QVector<double> scalar;
        QVector<ArrayValue> arrayValues;
    };

    QHash<QString, StateSlot> m_stateSlots;
    QVector<VariableHistory> m_histories;
    QVector<ModelIssue> m_issues;
    std::optional<double> m_endTime;
    QHash<QString, double> m_literalValues;
    QVector<SimulationRunLookupChoice> m_lookupChoices;
    QVector<InteractiveEditEntry> m_interactiveEditLog;
};

#ifdef QDS_PROFILE_SIMULATION_TIMING
enum class SimulationProfilePhase {
    Run,
    Setup,
    Initialization,
    Evaluation,
    Rates,
    History,
    Advance,
    Count
};

void resetSimulationProfileTimes();
QVector<quint64> simulationProfileTimes();
#endif

class SimulationRunner
{
public:
    using Cancellation = std::function<bool()>;

    SimulationRunner(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
        const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues);
    SimulationRunner(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
        const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
        SimulationLiteralValues literalValues, std::optional<quint32> randomSeedOverride = std::nullopt);
    SimulationRun run(const Cancellation &cancelled = {});

private:
    const SimulationPlan &m_plan;
    const DataSnapshot &m_dataSnapshot;
    const SimulationDataOptions &m_dataOptions;
    const SimulationLookupValues &m_lookupValues;
    SimulationLiteralValues m_literalValues;
    std::optional<quint32> m_randomSeedOverride;
};

struct InteractiveEditEntry {
    quint64 stepIndex = 0;
    QString nameKey;
    double previousValue = 0.0;
    double newValue = 0.0;
    bool previousHeld = false;
    bool newHeld = false;

    bool operator==(const InteractiveEditEntry &other) const
    {
        return stepIndex == other.stepIndex && nameKey == other.nameKey
            && previousValue == other.previousValue && newValue == other.newValue
            && previousHeld == other.previousHeld && newHeld == other.newHeld;
    }
};

class InteractiveSimulationSession
{
public:
    using Cancellation = SimulationRunner::Cancellation;

    InteractiveSimulationSession(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
        const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
        SimulationLiteralValues literalValues, std::optional<quint32> randomSeedOverride = std::nullopt,
        InteractiveSimulationSettings settings = {});
    ~InteractiveSimulationSession();
    InteractiveSimulationSession(const InteractiveSimulationSession &) = delete;
    InteractiveSimulationSession &operator=(const InteractiveSimulationSession &) = delete;

    SimulationRun initialize(const Cancellation &cancelled = {});
    SimulationRun advance(quint64 stepCount, const Cancellation &cancelled = {});
    SimulationRun rewind(quint64 stepCount, const Cancellation &cancelled = {});
    std::optional<ModelIssue> setCurrentValue(const QString &nameKey, double value);
    std::optional<ModelIssue> holdCurrentValue(const QString &nameKey);
    std::optional<ModelIssue> unholdCurrentValue(const QString &nameKey);
    bool isCurrentValueHeld(const QString &nameKey) const;
    std::optional<double> currentValue(const QString &nameKey) const;
    double currentTime() const;
    quint64 currentStepIndex() const;
    quint64 randomSeed() const;
    bool isInitialized() const;
    SimulationRun currentResult() const;
    QVector<InteractiveEditEntry> editLog() const;
    void reset();

private:
    std::optional<ModelIssue> setCurrentState(const QString &nameKey, double value, bool held);

    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace qds::core
