#pragma once

#include <core/simulation/Simulation.h>
#include <core/experiment/ParameterDistribution.h>

#include <QHash>
#include <QStringList>
#include <QVector>

#include <optional>
#include <variant>

namespace qds::core {

enum class ExperimentMode {
    Independent,
    Cartesian,
    MonteCarlo,
    LatinHypercube
};

using ParameterValues = QVector<double>;
using ParameterSource = std::variant<SimulationRange, ParameterValues, DistributionSpec>;

struct ExperimentParameter {
    QString nameKey;
    QString displayName;
    ParameterSource source;
};

struct ExperimentLookupParameter {
    QString nameKey;
    QString displayName;
    LookupChoiceDistributionSpec source;
};

using LookupAlternativesValues = QHash<QString, LookupAlternatives>;

struct ExperimentCaseInput {
    SimulationLiteralValues literalValues;
    QVector<SimulationRunLookupChoice> lookupChoices;

    ExperimentCaseInput() = default;
    ExperimentCaseInput(const SimulationLiteralValues &values) : literalValues(values) {}
    double value(const QString &nameKey) const { return literalValues.value(nameKey); }
    double &operator[](const QString &nameKey) { return literalValues[nameKey]; }
    bool isEmpty() const { return literalValues.isEmpty() && lookupChoices.isEmpty(); }
    operator const SimulationLiteralValues &() const { return literalValues; }
    bool operator==(const ExperimentCaseInput &other) const
    {
        return literalValues == other.literalValues && lookupChoices == other.lookupChoices;
    }
    bool operator!=(const ExperimentCaseInput &other) const { return !(*this == other); }
};

struct ExperimentSpec {
    ExperimentMode mode = ExperimentMode::Independent;
    QVector<ExperimentParameter> parameters;
    QVector<ExperimentLookupParameter> lookupParameters;
    LookupAlternativesValues lookupAlternatives;
    QStringList targets;
    int sampleCount = 0;
    std::optional<quint32> designSeed;
    std::optional<quint32> runSeed;
    DistributionTableValues distributionTables;
};

struct ExperimentMatrix {
    QVector<ExperimentCaseInput> cases;
    std::optional<quint32> designSeed;
};

struct ExperimentMatrixResult {
    ExperimentMatrix matrix;
    QVector<ModelIssue> issues;
    bool cancelled = false;
};

struct TargetSummary {
    double finalValue = 0.0;
    double averageValue = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    double finalDifference = 0.0;
    double averageDifference = 0.0;
};

struct ExperimentCase {
    int caseIndex = 0;
    quint32 caseRunSeed = 0;
    SimulationLiteralValues values;
    QVector<SimulationRunLookupChoice> lookupChoices;
    std::shared_ptr<const SimulationRun> run;
    SimulationRunStatus status = SimulationRunStatus::Failed;
    QVector<ModelIssue> issues;
    QHash<QString, TargetSummary> summaries;
};

struct ExperimentResult {
    SimulationRunStatus status = SimulationRunStatus::Failed;
    QVector<ModelIssue> issues;
    std::shared_ptr<const SimulationRun> baseline;
    QVector<ExperimentCase> cases;
    int runCount = 0;
    std::optional<quint32> designSeed;
    quint32 runSeed = 0;
};

ExperimentMatrixResult buildExperimentMatrix(const ExperimentSpec &spec,
    const SimulationLiteralValues &baseValues, const SimulationRunner::Cancellation &cancelled = {});

using ExperimentProgressCallback = std::function<void(int)>;

ExperimentResult evaluateExperiment(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues, const ExperimentSpec &spec,
    SimulationLiteralValues baseValues, const SimulationRunner::Cancellation &cancelled = {},
    const ExperimentProgressCallback &progress = {});

enum class ExperimentProfilePhase {
    Matrix,
    Baseline,
    Cases,
    Summary,
    Count
};

#ifdef QDS_PROFILE_EXPERIMENT_TIMING
void resetExperimentProfileTimes();
QVector<quint64> experimentProfileTimes();
#endif

} // namespace qds::core
