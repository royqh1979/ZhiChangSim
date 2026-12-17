#include <core/experiment/Experiment.h>

#include <core/MissingValue.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <random>
#include <QRandomGenerator>
#include <QSet>

#ifdef QDS_PROFILE_EXPERIMENT_TIMING
#include <QElapsedTimer>
#include <array>
#endif

namespace qds::core {

#ifdef QDS_PROFILE_EXPERIMENT_TIMING
std::array<quint64, static_cast<std::size_t>(ExperimentProfilePhase::Count)> experimentTimes {};

void resetExperimentProfileTimes()
{
    experimentTimes.fill(0);
}

QVector<quint64> experimentProfileTimes()
{
    return QVector<quint64>(experimentTimes.begin(), experimentTimes.end());
}

class ExperimentProfileTimer
{
public:
    explicit ExperimentProfileTimer(ExperimentProfilePhase phase)
        : m_phase(phase)
    {
        m_timer.start();
    }

    ~ExperimentProfileTimer()
    {
        experimentTimes[static_cast<std::size_t>(m_phase)] += m_timer.nsecsElapsed();
    }

private:
    ExperimentProfilePhase m_phase;
    QElapsedTimer m_timer;
};
#endif

namespace {

ModelIssue experimentIssue(const QString &nameKey, const QString &message, const QString &code)
{
    return {nameKey, IssueSeverity::Error, message, code, {}};
}

bool isCancelled(const SimulationRunner::Cancellation &cancelled)
{
    return cancelled && cancelled();
}

quint32 clockSeed()
{
    return static_cast<quint32>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
}

bool samplingMode(ExperimentMode mode)
{
    return mode == ExperimentMode::MonteCarlo || mode == ExperimentMode::LatinHypercube;
}

double uniformUnit(std::mt19937 &engine)
{
    return static_cast<double>(engine()) / 4294967296.0;
}

quint32 uniformBelow(std::mt19937 &engine, quint32 bound)
{
    if (bound <= 1)
        return 0;
    const quint64 range = quint64(1) << 32;
    const quint64 limit = range - range % bound;
    quint32 value = 0;
    do {
        value = engine();
    } while (static_cast<quint64>(value) >= limit);
    return value % bound;
}

void shuffleValues(ParameterValues &values, std::mt19937 &engine)
{
    for (int index = values.size() - 1; index > 0; --index) {
        const int other = static_cast<int>(uniformBelow(engine, static_cast<quint32>(index + 1)));
        std::swap(values[index], values[other]);
    }
}

bool rangeValues(const SimulationRange &range, ParameterValues &values, QVector<ModelIssue> &issues,
    const QString &nameKey, const SimulationRunner::Cancellation &cancelled)
{
    if (!range.isValid() || isMissingValue(range.minimum) || isMissingValue(range.maximum)) {
        issues.push_back(experimentIssue(nameKey, "Experiment range is invalid", "invalid-experiment-range"));
        return false;
    }
    if (range.minimum == range.maximum) {
        values.push_back(range.minimum);
        return true;
    }
    values.push_back(range.minimum);
    const double tolerance = std::numeric_limits<double>::epsilon()
        * std::max({1.0, std::abs(range.minimum), std::abs(range.maximum)}) * 16.0;
    qint64 index = 1;
    while (true) {
        if (isCancelled(cancelled))
            return false;
        const double candidate = range.minimum + static_cast<double>(index) * range.step;
        if (!std::isfinite(candidate) || candidate >= range.maximum - tolerance) {
            values.push_back(range.maximum);
            return true;
        }
        values.push_back(candidate);
        if (index == std::numeric_limits<qint64>::max() || values.size() == std::numeric_limits<int>::max()) {
            issues.push_back(experimentIssue(nameKey, "Experiment range has too many values", "experiment-size-overflow"));
            return false;
        }
        ++index;
    }
}

bool customValues(const ParameterValues &input, ParameterValues &values, QVector<ModelIssue> &issues,
    const QString &nameKey)
{
    if (input.isEmpty()) {
        issues.push_back(experimentIssue(nameKey, "Experiment value list is empty", "invalid-experiment-values"));
        return false;
    }
    for (const double value : input) {
        if (!std::isfinite(value) || isMissingValue(value)) {
            issues.push_back(experimentIssue(nameKey, "Experiment values must be finite numbers", "invalid-experiment-value"));
            return false;
        }
        if (!values.contains(value))
            values.push_back(value);
    }
    return true;
}

bool parameterValues(const ExperimentParameter &parameter, ParameterValues &values, QVector<ModelIssue> &issues,
    const SimulationRunner::Cancellation &cancelled)
{
    if (const auto *range = std::get_if<SimulationRange>(&parameter.source))
        return rangeValues(*range, values, issues, parameter.nameKey, cancelled);
    if (const auto *list = std::get_if<ParameterValues>(&parameter.source))
        return customValues(*list, values, issues, parameter.nameKey);
    issues.push_back(experimentIssue(parameter.nameKey, "Distribution parameters require a sampling experiment",
        "invalid-experiment-values"));
    return false;
}

const ExperimentLookupParameter *findLookupParameter(const ExperimentSpec &spec, const QString &nameKey)
{
    for (const ExperimentLookupParameter &parameter : spec.lookupParameters) {
        if (parameter.nameKey == nameKey)
            return &parameter;
    }
    return nullptr;
}

QString validateExperimentDistribution(const DistributionSpec &distribution, const ExperimentSpec &spec)
{
    const auto *reference = distribution.table ? std::get_if<DistributionLookupReference>(&*distribution.table) : nullptr;
    const ExperimentLookupParameter *lookupParameter = reference ? findLookupParameter(spec, reference->nameKey) : nullptr;
    if (!lookupParameter)
        return validateDistributionSpec(distribution, spec.distributionTables);
    const auto alternatives = spec.lookupAlternatives.constFind(reference->nameKey);
    if (alternatives == spec.lookupAlternatives.constEnd())
        return QStringLiteral("Lookup distribution reference is unavailable");
    QStringList choiceKeys;
    if (const auto *fixed = std::get_if<FixedLookupChoice>(&lookupParameter->source.source)) {
        choiceKeys.push_back(fixed->choiceKey);
    } else {
        for (const LookupChoiceWeight &choice : std::get<WeightedLookupChoices>(lookupParameter->source.source)) {
            if (choice.weight > 0.0)
                choiceKeys.push_back(choice.choiceKey);
        }
    }
    for (const QString &choiceKey : choiceKeys) {
        const LookupAlternative *choice = alternatives->find(choiceKey);
        if (!choice)
            return QStringLiteral("Lookup distribution choice is unavailable");
        DistributionTableValues tables = spec.distributionTables;
        tables.insert(reference->nameKey, DistributionTable {choice->definition().x(), choice->definition().y()});
        const QString error = validateDistributionSpec(distribution, tables);
        if (!error.isEmpty())
            return error;
    }
    return QString();
}

bool validateCommon(const ExperimentSpec &spec, const SimulationLiteralValues &baseValues,
    QVector<ModelIssue> &issues)
{
    if (spec.parameters.isEmpty() && spec.mode != ExperimentMode::MonteCarlo)
        issues.push_back(experimentIssue(QString(), "No experiment parameters are selected", "missing-experiment-parameter"));
    if (samplingMode(spec.mode)) {
        if (spec.sampleCount <= 0)
            issues.push_back(experimentIssue(QString(), "Sampling requires a positive sample count", "invalid-sample-count"));
    } else if (spec.sampleCount != 0) {
        issues.push_back(experimentIssue(QString(), "Deterministic experiments do not use a sample count", "invalid-sample-count"));
    }
    QSet<QString> unique;
    if (spec.mode != ExperimentMode::MonteCarlo && !spec.lookupParameters.isEmpty())
        issues.push_back(experimentIssue(QString(), "Lookup choices require Monte Carlo mode", "invalid-experiment-distribution"));
    for (const ExperimentLookupParameter &parameter : spec.lookupParameters) {
        const auto alternatives = spec.lookupAlternatives.constFind(parameter.nameKey);
        if (parameter.nameKey.isEmpty() || alternatives == spec.lookupAlternatives.constEnd()) {
            issues.push_back(experimentIssue(parameter.nameKey, "Lookup experiment parameter is unavailable",
                "invalid-experiment-parameter"));
            continue;
        }
        if (unique.contains(parameter.nameKey))
            issues.push_back(experimentIssue(parameter.nameKey, "Experiment parameter is defined more than once",
                "duplicate-experiment-parameter"));
        unique.insert(parameter.nameKey);
        const QString error = validateLookupChoiceDistributionSpec(parameter.source, alternatives.value());
        if (!error.isEmpty())
            issues.push_back(experimentIssue(parameter.nameKey, error, "invalid-experiment-distribution"));
    }
    for (const ExperimentParameter &parameter : spec.parameters) {
        if (parameter.nameKey.isEmpty())
            issues.push_back(experimentIssue(QString(), "Experiment parameter name is empty", "missing-experiment-parameter"));
        else if (unique.contains(parameter.nameKey))
            issues.push_back(experimentIssue(parameter.nameKey, "Experiment parameter is defined more than once",
                "duplicate-experiment-parameter"));
        unique.insert(parameter.nameKey);
        const auto value = baseValues.constFind(parameter.nameKey);
        if (value == baseValues.constEnd() || !std::isfinite(value.value()) || isMissingValue(value.value()))
            issues.push_back(experimentIssue(parameter.nameKey, "Experiment parameter has no valid base value",
                "invalid-scalar-literal"));
        if (samplingMode(spec.mode)) {
            if (const auto *distribution = std::get_if<DistributionSpec>(&parameter.source)) {
                const QString error = validateExperimentDistribution(*distribution, spec);
                if (!error.isEmpty())
                    issues.push_back(experimentIssue(parameter.nameKey, error, "invalid-experiment-distribution"));
                continue;
            }
            const auto *range = std::get_if<SimulationRange>(&parameter.source);
            if (!range || !std::isfinite(range->minimum) || !std::isfinite(range->maximum)
                || isMissingValue(range->minimum) || isMissingValue(range->maximum)
                || range->minimum > range->maximum)
                issues.push_back(experimentIssue(parameter.nameKey, "Sampling requires a finite ordered range",
                    "invalid-experiment-range"));
        }
    }
    return issues.isEmpty();
}

bool appendCartesianCases(const QVector<ExperimentParameter> &parameters, const QVector<ParameterValues> &sequences,
    int index, SimulationLiteralValues &current, QVector<ExperimentCaseInput> &cases,
    const SimulationRunner::Cancellation &cancelled);

bool deterministicMatrix(const ExperimentSpec &spec, const SimulationLiteralValues &baseValues,
    ExperimentMatrixResult &result, const SimulationRunner::Cancellation &cancelled)
{
    QVector<ParameterValues> sequences;
    for (const ExperimentParameter &parameter : spec.parameters) {
        ParameterValues values;
        if (!parameterValues(parameter, values, result.issues, cancelled))
            return false;
        if (values.isEmpty()) {
            result.issues.push_back(experimentIssue(parameter.nameKey, "Experiment parameter has no values",
                "invalid-experiment-values"));
            return false;
        }
        sequences.push_back(std::move(values));
    }
    if (spec.mode == ExperimentMode::Independent) {
        for (int index = 0; index < spec.parameters.size(); ++index) {
            for (const double value : sequences[index]) {
                if (isCancelled(cancelled))
                    return false;
                SimulationLiteralValues values = baseValues;
                values[spec.parameters[index].nameKey] = value;
                result.matrix.cases.push_back(std::move(values));
            }
        }
        return true;
    }
    qint64 count = 1;
    for (const ParameterValues &values : sequences) {
        if (count > std::numeric_limits<int>::max() / values.size()) {
            result.issues.push_back(experimentIssue(QString(), "Cartesian experiment is too large",
                "experiment-size-overflow"));
            return false;
        }
        count *= values.size();
    }
    result.matrix.cases.reserve(static_cast<int>(count));
    SimulationLiteralValues current = baseValues;
    return appendCartesianCases(spec.parameters, sequences, 0, current, result.matrix.cases, cancelled);
}

bool appendCartesianCases(const QVector<ExperimentParameter> &parameters, const QVector<ParameterValues> &sequences,
    int index, SimulationLiteralValues &current, QVector<ExperimentCaseInput> &cases,
    const SimulationRunner::Cancellation &cancelled)
{
    if (isCancelled(cancelled))
        return false;
    if (index == parameters.size()) {
        cases.push_back(current);
        return true;
    }
    const QString &nameKey = parameters[index].nameKey;
    for (const double value : sequences[index]) {
        current[nameKey] = value;
        if (!appendCartesianCases(parameters, sequences, index + 1, current, cases, cancelled))
            return false;
    }
    return true;
}

ExperimentMatrixResult samplingMatrix(const ExperimentSpec &spec, const SimulationLiteralValues &baseValues,
    const SimulationRunner::Cancellation &cancelled)
{
    ExperimentMatrixResult result;
    result.matrix.designSeed = spec.designSeed.value_or(clockSeed());
    std::mt19937 engine(*result.matrix.designSeed);
    result.matrix.cases.fill(baseValues, spec.sampleCount);
    if (spec.mode == ExperimentMode::MonteCarlo) {
        for (int index = 0; index < spec.sampleCount; ++index) {
            if (isCancelled(cancelled)) {
                result.cancelled = true;
                result.matrix.cases.clear();
                return result;
            }
            DistributionTableValues caseTables = spec.distributionTables;
            for (const ExperimentLookupParameter &parameter : spec.lookupParameters) {
                const LookupAlternatives &alternatives = spec.lookupAlternatives.constFind(parameter.nameKey).value();
                const std::optional<QString> choiceKey = sampleLookupChoice(parameter.source, alternatives, engine);
                if (!choiceKey) {
                    result.issues.push_back(experimentIssue(parameter.nameKey, "Cannot sample Lookup choice",
                        "invalid-experiment-distribution"));
                    result.matrix.cases.clear();
                    return result;
                }
                const LookupAlternative *choice = alternatives.find(*choiceKey);
                result.matrix.cases[index].lookupChoices.push_back({parameter.displayName, parameter.nameKey,
                    choice->choiceKey(), choice->displayName()});
                caseTables.insert(parameter.nameKey, DistributionTable {choice->definition().x(), choice->definition().y()});
            }
            for (const ExperimentParameter &parameter : spec.parameters) {
                if (const auto *distribution = std::get_if<DistributionSpec>(&parameter.source)) {
                    const std::optional<double> value = sampleDistribution(*distribution, engine, caseTables);
                    if (!value) {
                        result.issues.push_back(experimentIssue(parameter.nameKey, "Cannot sample parameter distribution",
                            "invalid-experiment-distribution"));
                        result.matrix.cases.clear();
                        return result;
                    }
                    result.matrix.cases[index][parameter.nameKey] = *value;
                    continue;
                }
                const auto &range = std::get<SimulationRange>(parameter.source);
                result.matrix.cases[index][parameter.nameKey] = range.minimum
                    + uniformUnit(engine) * (range.maximum - range.minimum);
            }
        }
    }
    if (spec.mode == ExperimentMode::LatinHypercube) {
        for (const ExperimentParameter &parameter : spec.parameters) {
            if (isCancelled(cancelled)) {
                result.cancelled = true;
                result.matrix.cases.clear();
                return result;
            }
            if (std::holds_alternative<DistributionSpec>(parameter.source)) {
                result.issues.push_back(experimentIssue(parameter.nameKey, "Custom distributions require Monte Carlo mode",
                    "invalid-experiment-distribution"));
                result.matrix.cases.clear();
                return result;
            }
            const auto &range = std::get<SimulationRange>(parameter.source);
            ParameterValues values;
            values.reserve(spec.sampleCount);
            for (int index = 0; index < spec.sampleCount; ++index) {
                values.push_back(range.minimum + (index + uniformUnit(engine)) / spec.sampleCount
                    * (range.maximum - range.minimum));
            }
            shuffleValues(values, engine);
            for (int index = 0; index < spec.sampleCount; ++index)
                result.matrix.cases[index][parameter.nameKey] = values[index];
        }
    }
    return result;
}

const RunVariableInfo *findVariable(const QVector<RunVariableInfo> &variables, const QString &nameKey)
{
    const auto found = std::find_if(variables.begin(), variables.end(), [&nameKey](const RunVariableInfo &variable) {
        return variable.nameKey() == nameKey;
    });
    return found == variables.end() ? nullptr : &*found;
}

QStringList validateTargets(const SimulationPlan &plan, const QStringList &requested, QVector<ModelIssue> &issues)
{
    QStringList targets;
    QSet<QString> unique;
    const QVector<RunVariableInfo> variables = plan.outputVariables();
    for (const QString &nameKey : requested) {
        if (unique.contains(nameKey))
            continue;
        unique.insert(nameKey);
        const RunVariableInfo *element = findVariable(variables, nameKey);
        if (!element || (element->kind() != ElementKind::Stock && element->kind() != ElementKind::Variable
                && element->kind() != ElementKind::Flow))
            issues.push_back(experimentIssue(nameKey, "Experiment target must be a scalar Stock, Variable or Flow",
                "unsupported-experiment-target"));
        else
            targets.push_back(nameKey);
    }
    if (targets.isEmpty() && requested.isEmpty())
        issues.push_back(experimentIssue(QString(), "No experiment targets are selected", "missing-experiment-target"));
    return targets;
}

SimulationRun runExperiment(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
    const SimulationLiteralValues &values, quint32 seed, ExperimentProfilePhase phase,
    const SimulationRunner::Cancellation &cancelled)
{
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
    ExperimentProfileTimer timer(phase);
#else
    Q_UNUSED(phase);
#endif
    return SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues, values, seed).run(cancelled);
}

bool targetSummaries(const SimulationRun &run, const QStringList &targets,
    const QHash<QString, TargetSummary> *baseline, QHash<QString, TargetSummary> &summaries,
    ModelIssue &issue)
{
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
    ExperimentProfileTimer profileTimer(ExperimentProfilePhase::Summary);
#endif
    for (const QString &nameKey : targets) {
        const QVector<double> values = run.series(nameKey);
        if (values.isEmpty()) {
            issue = experimentIssue(nameKey, "Experiment target has no scalar series", "invalid-experiment-target");
            return false;
        }
        double total = 0.0;
        double minimum = values.front();
        double maximum = values.front();
        for (const double value : values) {
            if (!std::isfinite(value) || isMissingValue(value)) {
                issue = experimentIssue(nameKey, "Experiment target contains NA or a non-finite value",
                    "invalid-experiment-target-value");
                return false;
            }
            total += value;
            minimum = std::min(minimum, value);
            maximum = std::max(maximum, value);
        }
        TargetSummary summary;
        summary.finalValue = values.back();
        summary.averageValue = total / values.size();
        summary.minimum = minimum;
        summary.maximum = maximum;
        if (baseline) {
            summary.finalDifference = summary.finalValue - baseline->value(nameKey).finalValue;
            summary.averageDifference = summary.averageValue - baseline->value(nameKey).averageValue;
        }
        if (!std::isfinite(summary.averageValue) || !std::isfinite(summary.finalDifference)
            || !std::isfinite(summary.averageDifference)) {
            issue = experimentIssue(nameKey, "Experiment summary is not finite", "invalid-experiment-summary");
            return false;
        }
        summaries.insert(nameKey, summary);
    }
    return true;
}

} // namespace

ExperimentMatrixResult buildExperimentMatrix(const ExperimentSpec &spec,
    const SimulationLiteralValues &baseValues, const SimulationRunner::Cancellation &cancelled)
{
    ExperimentMatrixResult result;
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
    ExperimentProfileTimer profileTimer(ExperimentProfilePhase::Matrix);
#endif
    if (isCancelled(cancelled)) {
        result.cancelled = true;
        return result;
    }
    if (!validateCommon(spec, baseValues, result.issues))
        return result;
    if (samplingMode(spec.mode))
        return samplingMatrix(spec, baseValues, cancelled);
    if (!deterministicMatrix(spec, baseValues, result, cancelled)) {
        if (result.issues.isEmpty())
            result.cancelled = true;
        result.matrix.cases.clear();
    }
    return result;
}

ExperimentResult evaluateExperiment(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues, const ExperimentSpec &spec,
    SimulationLiteralValues baseValues, const SimulationRunner::Cancellation &cancelled,
    const ExperimentProgressCallback &progress)
{
    ExperimentResult result;
    if (baseValues.isEmpty())
        baseValues = plan.defaultLiteralValues();
    const QStringList targets = validateTargets(plan, spec.targets, result.issues);
    for (const ExperimentParameter &parameter : spec.parameters) {
        if (!plan.scalarLiteralTargetKind(parameter.nameKey))
            result.issues.push_back(experimentIssue(parameter.nameKey, "Experiment parameter must be a scalar Literal",
                "invalid-experiment-parameter"));
    }
    if (!result.issues.isEmpty())
        return result;
    if (isCancelled(cancelled)) {
        result.status = SimulationRunStatus::Cancelled;
        return result;
    }
    ExperimentMatrixResult matrix = buildExperimentMatrix(spec, baseValues, cancelled);
    result.designSeed = matrix.matrix.designSeed;
    if (matrix.cancelled) {
        result.status = SimulationRunStatus::Cancelled;
        return result;
    }
    if (!matrix.issues.isEmpty()) {
        result.issues.append(matrix.issues);
        return result;
    }

    result.runSeed = spec.mode == ExperimentMode::MonteCarlo
        ? spec.runSeed.value_or(QRandomGenerator::system()->generate())
        : plan.noiseSeed().value_or(clockSeed());
    std::mt19937 caseSeedEngine(result.runSeed);
    QHash<QString, TargetSummary> baselineSummaries;
    ModelIssue summaryIssue;
    if (spec.mode == ExperimentMode::Independent || spec.mode == ExperimentMode::Cartesian) {
        auto baseline = std::make_shared<const SimulationRun>(runExperiment(plan, dataSnapshot, dataOptions, lookupValues, baseValues, result.runSeed,
            ExperimentProfilePhase::Baseline, cancelled));
        result.baseline = baseline;
        ++result.runCount;
        if (progress)
            progress(result.runCount);
        if (baseline->status() == SimulationRunStatus::Cancelled) {
            result.status = SimulationRunStatus::Cancelled;
            return result;
        }
        if (baseline->status() != SimulationRunStatus::Completed) {
            result.issues.append(baseline->issues());
            return result;
        }
        if (!targetSummaries(*baseline, targets, nullptr, baselineSummaries, summaryIssue)) {
            result.issues.push_back(summaryIssue);
            return result;
        }
    }

    bool failed = false;
    for (int index = 0; index < matrix.matrix.cases.size(); ++index) {
        if (isCancelled(cancelled)) {
            result.status = SimulationRunStatus::Cancelled;
            result.cases.clear();
            return result;
        }
        ExperimentCase item;
        item.caseIndex = index;
        item.caseRunSeed = spec.mode == ExperimentMode::MonteCarlo
            ? (spec.runSeed ? caseSeedEngine() : QRandomGenerator::system()->generate()) : result.runSeed;
        const ExperimentCaseInput &input = matrix.matrix.cases[index];
        item.values = input.literalValues;
        item.lookupChoices = input.lookupChoices;
        QHash<QString, QString> choiceKeys;
        for (const SimulationRunLookupChoice &choice : item.lookupChoices)
            choiceKeys.insert(choice.lookupNameKey, choice.choiceKey);
        const auto selectedLookupValues = lookupValues.withChoices(choiceKeys, spec.lookupAlternatives);
        if (!selectedLookupValues) {
            result.issues.push_back(experimentIssue(QString(), "Cannot resolve experiment Lookup choices",
                "invalid-experiment-distribution"));
            return result;
        }
        SimulationRun caseRun = runExperiment(plan, dataSnapshot, dataOptions, *selectedLookupValues, item.values,
            item.caseRunSeed, ExperimentProfilePhase::Cases, cancelled);
        item.run = std::make_shared<const SimulationRun>(caseRun.withLookupChoices(item.lookupChoices));
        ++result.runCount;
        if (progress)
            progress(result.runCount);
        if (item.run->status() == SimulationRunStatus::Cancelled) {
            result.status = SimulationRunStatus::Cancelled;
            result.cases.clear();
            return result;
        }
        item.status = item.run->status();
        item.issues = item.run->issues();
        if (item.status == SimulationRunStatus::Completed
            && !targetSummaries(*item.run, targets,
                spec.mode == ExperimentMode::Independent || spec.mode == ExperimentMode::Cartesian
                    ? &baselineSummaries : nullptr,
                item.summaries, summaryIssue)) {
            item.status = SimulationRunStatus::Failed;
            item.summaries.clear();
            item.issues.push_back(summaryIssue);
        }
        if (item.status != SimulationRunStatus::Completed)
            failed = true;
        result.issues.append(item.issues);
        result.cases.push_back(std::move(item));
    }
    result.status = failed ? SimulationRunStatus::Failed : SimulationRunStatus::Completed;
    return result;
}

} // namespace qds::core
