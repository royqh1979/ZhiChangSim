#include <core/sensitivity/Sensitivity.h>

#include <core/MissingValue.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <QSet>

namespace qds::core {
namespace {

constexpr int metricCount = static_cast<int>(SensitivityMetric::Count);

bool validSeriesValue(double value)
{
    return std::isfinite(value) && !isMissingValue(value);
}

struct SeriesStatistics {
    double variance = 0.0;
    double averageValue = 0.0;
    double finalValue = 0.0;
};

std::optional<SeriesStatistics> seriesStatistics(const SimulationRun &run, const QString &targetKey,
    const QVector<double> &baseTimes, int baseSize, QString &error)
{
    if (run.times() != baseTimes) {
        error = QStringLiteral("Sensitivity run has a different time axis");
        return std::nullopt;
    }
    const QVector<double> values = run.series(targetKey);
    if (values.size() != baseSize || values.isEmpty()) {
        error = QStringLiteral("Sensitivity target is not a nonempty scalar series");
        return std::nullopt;
    }
    double total = 0.0;
    for (const double value : values) {
        if (!validSeriesValue(value)) {
            error = QStringLiteral("Sensitivity target contains NA or a non-finite value");
            return std::nullopt;
        }
        total += value;
    }
    const double mean = total / values.size();
    double variance = 0.0;
    for (const double value : values)
        variance += (value - mean) * (value - mean);
    variance /= values.size();

    if (!std::isfinite(variance) || !std::isfinite(mean)) {
        error = QStringLiteral("Sensitivity statistics are not finite");
        return std::nullopt;
    }
    return SeriesStatistics {variance, mean, values.back()};
}

std::optional<QVector<double>> metricValues(const SimulationRun &run, const QString &targetKey,
    const QVector<double> &baseTimes, const QVector<double> &baseValues, const SeriesStatistics &base,
    QString &error, QString &errorCode)
{
    const auto current = seriesStatistics(run, targetKey, baseTimes, baseValues.size(), error);
    if (!current) {
        errorCode = QStringLiteral("non-finite-sensitivity-value");
        return std::nullopt;
    }
    const QVector<double> values = run.series(targetKey);
    QVector<double> metrics(metricCount, 0.0);
    double absolute = 0.0;
    double squares = 0.0;
    for (int index = 0; index < baseValues.size(); ++index) {
        const double difference = values[index] - baseValues[index];
        absolute += std::abs(difference);
        squares += difference * difference;
    }
    metrics[static_cast<int>(SensitivityMetric::MeanAbsoluteDifference)] = absolute / baseValues.size();
    metrics[static_cast<int>(SensitivityMetric::SumSquaresError)] = squares;
    metrics[static_cast<int>(SensitivityMetric::VarianceDifference)] = current->variance - base.variance;
    if (base.averageValue == 0.0 || base.finalValue == 0.0) {
        error = QStringLiteral("Payoff percentage is undefined for a zero base value");
        errorCode = QStringLiteral("undefined-sensitivity-percentage");
        return std::nullopt;
    }
    metrics[static_cast<int>(SensitivityMetric::AverageValue)] =
        (current->averageValue - base.averageValue) / std::abs(base.averageValue) * 100.0;
    metrics[static_cast<int>(SensitivityMetric::FinalValue)] =
        (current->finalValue - base.finalValue) / std::abs(base.finalValue) * 100.0;
    for (const double value : metrics) {
        if (!std::isfinite(value)) {
            error = QStringLiteral("Sensitivity metric is not finite");
            errorCode = QStringLiteral("non-finite-sensitivity-value");
            return std::nullopt;
        }
    }
    return metrics;
}

double directionScore(double lower, double upper)
{
    return (std::abs(lower) + std::abs(upper)) / 2.0;
}

SensitivityBar makeBar(const RunVariableInfo &literal, double baseInput, double lowerInput, double upperInput,
    const QVector<double> &lowerValues, const QVector<double> &upperValues)
{
    SensitivityBar bar;
    bar.displayName = literal.displayName();
    bar.nameKey = literal.nameKey();
    bar.unit = literal.unit();
    bar.baseInput = baseInput;
    bar.lowerInput = lowerInput;
    bar.upperInput = upperInput;
    bar.lowerValues = lowerValues;
    bar.upperValues = upperValues;
    bar.score = directionScore(lowerValues[0], upperValues[0]);
    return bar;
}

bool barBefore(const SensitivityBar &left, const SensitivityBar &right)
{
    if (left.score != right.score)
        return left.score > right.score;
    const int folded = QString::compare(left.displayName, right.displayName, Qt::CaseInsensitive);
    if (folded != 0)
        return folded < 0;
    const int exact = QString::compare(left.displayName, right.displayName, Qt::CaseSensitive);
    return exact != 0 ? exact < 0 : left.nameKey < right.nameKey;
}

const RunVariableInfo *findVariable(const QVector<RunVariableInfo> &variables, const QString &nameKey)
{
    const auto found = std::find_if(variables.begin(), variables.end(), [&nameKey](const RunVariableInfo &variable) {
        return variable.nameKey() == nameKey;
    });
    return found == variables.end() ? nullptr : &*found;
}

struct TargetWork {
    SensitivityTargetResult result;
    QVector<double> reference;
    SeriesStatistics base;
    bool active = true;
};

class TargetPublisher {
public:
    TargetPublisher(SensitivityResult &result, const QVector<TargetWork> &work)
        : m_result(result)
        , m_work(work)
    {
    }
    ~TargetPublisher()
    {
        m_result.targets.clear();
        if (m_result.status == SimulationRunStatus::Cancelled)
            return;
        for (const TargetWork &work : m_work)
            m_result.targets.push_back(work.result);
    }

private:
    SensitivityResult &m_result;
    const QVector<TargetWork> &m_work;
};

void failTarget(TargetWork &work, const QString &message, const QString &code)
{
    work.active = false;
    work.result.status = SimulationRunStatus::Failed;
    work.result.bars.clear();
    work.result.choiceBars.clear();
    work.result.issues.push_back({work.result.targetNameKey, IssueSeverity::Error, message, code, {}});
}

void collectIssues(SensitivityResult &result, const QVector<TargetWork> &workItems)
{
    result.issues.clear();
    for (const TargetWork &work : workItems)
        result.issues.append(work.result.issues);
}

void failAllTargets(SensitivityResult &result, QVector<TargetWork> &workItems, const QVector<ModelIssue> &issues)
{
    for (TargetWork &work : workItems) {
        work.active = false;
        work.result.status = SimulationRunStatus::Failed;
        work.result.bars.clear();
    work.result.choiceBars.clear();
        work.result.issues.append(issues);
    }
    result.status = SimulationRunStatus::Failed;
    collectIssues(result, workItems);
}

bool anyActiveTarget(const QVector<TargetWork> &workItems)
{
    return std::any_of(workItems.begin(), workItems.end(), [](const TargetWork &work) { return work.active; });
}

} // namespace

double SensitivityBar::scoreFor(SensitivityMetric metric) const
{
    return directionScore(lowerValue(metric), upperValue(metric));
}

double SensitivityChoiceBar::scoreFor(SensitivityMetric metric) const
{
    double score = 0.0;
    for (const SensitivityChoiceScenario &scenario : scenarios)
        score = std::max(score, std::abs(scenario.value(metric)));
    return score;
}

SensitivityResult evaluateSensitivity(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues, const QStringList &targets,
    SimulationLiteralValues baseValues, const SensitivityRanges &ranges,
    const SimulationRunner::Cancellation &cancelled, std::optional<QSet<QString>> modelParameters,
    const SensitivityLookupParameters &lookupParameters)
{
    SensitivityResult result;
    if (baseValues.isEmpty())
        baseValues = plan.defaultLiteralValues();
    QVector<TargetWork> workItems;
    const TargetPublisher publisher(result, workItems);
    const QVector<RunVariableInfo> variables = plan.outputVariables();
    QSet<QString> unique;
    for (const QString &nameKey : targets) {
        if (unique.contains(nameKey))
            continue;
        unique.insert(nameKey);
        TargetWork work;
        work.result.targetNameKey = nameKey;
        const RunVariableInfo *element = findVariable(variables, nameKey);
        if (element)
            work.result.targetName = element->displayName();
        if (!element || (element->kind() != ElementKind::Stock
                && element->kind() != ElementKind::Variable && element->kind() != ElementKind::Flow))
            failTarget(work, "Sensitivity target must be a Stock, Variable or Flow",
                "unsupported-sensitivity-target");
        workItems.push_back(std::move(work));
    }
    if (workItems.isEmpty()) {
        result.issues.push_back({QString(), IssueSeverity::Error, "No sensitivity targets are selected",
            "missing-sensitivity-target", {}});
        return result;
    }
    if (cancelled && cancelled()) {
        result.status = SimulationRunStatus::Cancelled;
        return result;
    }
    const quint32 batchSeed = plan.noiseSeed().value_or(
        static_cast<quint32>(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    const SimulationRun baseRun = SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues, baseValues, batchSeed).run(cancelled);
    ++result.runCount;
    if (baseRun.status() == SimulationRunStatus::Cancelled) {
        result.status = SimulationRunStatus::Cancelled;
        return result;
    }
    if (baseRun.status() != SimulationRunStatus::Completed) {
        failAllTargets(result, workItems, baseRun.issues());
        return result;
    }

    for (TargetWork &work : workItems) {
        if (!work.active)
            continue;
        if (!baseRun.arraySeries(work.result.targetNameKey).isEmpty()) {
            failTarget(work, "Array sensitivity targets are not supported", "unsupported-sensitivity-target");
            continue;
        }
        work.reference = baseRun.series(work.result.targetNameKey);
        if (work.reference.isEmpty()) {
            failTarget(work, "Sensitivity target is not a nonempty scalar series", "unsupported-sensitivity-target");
            continue;
        }
        QString error;
        const auto base = seriesStatistics(baseRun, work.result.targetNameKey, baseRun.times(), work.reference.size(), error);
        if (base)
            work.base = *base;
        else
            failTarget(work, error, "non-finite-sensitivity-value");
    }
    if (!anyActiveTarget(workItems)) {
        result.status = SimulationRunStatus::Failed;
        collectIssues(result, workItems);
        return result;
    }

    for (const QString &nameKey : plan.outputNameKeys()) {
        const bool selected = modelParameters
            ? modelParameters->contains(nameKey) : plan.isScalarLiteralVariable(nameKey);
        if (!selected)
            continue;
        const RunVariableInfo *literal = findVariable(variables, nameKey);
        const auto value = baseValues.constFind(nameKey);
        if (!literal || value == baseValues.constEnd() || !std::isfinite(value.value())) {
            failAllTargets(result, workItems, {{nameKey, IssueSeverity::Error, "Scalar literal value is missing or not finite",
                "invalid-scalar-literal", {}}});
            return result;
        }
        const double current = value.value();
        double lower = current == 0.0 ? -0.1 : current * 0.9;
        double upper = current == 0.0 ? 0.1 : current * 1.1;
        const auto range = ranges.constFind(nameKey);
        if (range != ranges.constEnd()) {
            lower = std::clamp(lower, range->minimum, range->maximum);
            upper = std::clamp(upper, range->minimum, range->maximum);
        }
        if (!std::isfinite(lower) || !std::isfinite(upper)) {
            failAllTargets(result, workItems, {{nameKey, IssueSeverity::Error, "Sensitivity perturbation is not finite",
                "invalid-sensitivity-range", {}}});
            return result;
        }

        SimulationLiteralValues lowerValues = baseValues;
        lowerValues[nameKey] = lower;
        const SimulationRun lowerRun = SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues, lowerValues, batchSeed).run(cancelled);
        ++result.runCount;
        if (lowerRun.status() == SimulationRunStatus::Cancelled) {
            result.status = SimulationRunStatus::Cancelled;
            return result;
        }
        if (lowerRun.status() != SimulationRunStatus::Completed) {
            failAllTargets(result, workItems, lowerRun.issues());
            return result;
        }

        SimulationLiteralValues upperValues = baseValues;
        upperValues[nameKey] = upper;
        const SimulationRun upperRun = SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues, upperValues, batchSeed).run(cancelled);
        ++result.runCount;
        if (upperRun.status() == SimulationRunStatus::Cancelled) {
            result.status = SimulationRunStatus::Cancelled;
            return result;
        }
        if (upperRun.status() != SimulationRunStatus::Completed) {
            failAllTargets(result, workItems, upperRun.issues());
            return result;
        }

        for (TargetWork &work : workItems) {
            if (!work.active)
                continue;
            QString error;
            QString errorCode;
            const auto lowerMetrics = metricValues(lowerRun, work.result.targetNameKey, baseRun.times(),
                work.reference, work.base, error, errorCode);
            if (!lowerMetrics) {
                failTarget(work, error, errorCode);
                continue;
            }
            const auto upperMetrics = metricValues(upperRun, work.result.targetNameKey, baseRun.times(),
                work.reference, work.base, error, errorCode);
            if (!upperMetrics) {
                failTarget(work, error, errorCode);
                continue;
            }
            work.result.bars.push_back(makeBar(*literal, current, lower, upper, *lowerMetrics, *upperMetrics));
        }
    }
    LookupAlternativesValues lookupDefinitions;
    for (const SensitivityLookupParameter &parameter : lookupParameters)
        lookupDefinitions.insert(parameter.nameKey, parameter.alternatives);
    for (const SensitivityLookupParameter &parameter : lookupParameters) {
        const LookupAlternative *baseChoice = parameter.alternatives.defaultAlternative();
        if (parameter.nameKey.isEmpty() || !baseChoice) {
            failAllTargets(result, workItems, {{parameter.nameKey, IssueSeverity::Error,
                "Lookup sensitivity base choice is invalid", "invalid-sensitivity-lookup", {}}});
            return result;
        }
        for (TargetWork &work : workItems) {
            if (!work.active)
                continue;
            SensitivityChoiceBar bar;
            bar.displayName = parameter.displayName;
            bar.nameKey = parameter.nameKey;
            bar.baseChoiceKey = baseChoice->choiceKey();
            bar.baseChoiceDisplayName = baseChoice->displayName();
            work.result.choiceBars.push_back(std::move(bar));
        }
        for (const LookupAlternative &choice : parameter.alternatives.choices()) {
            if (choice.choiceKey() == baseChoice->choiceKey())
                continue;
            const auto scenarioLookupValues = lookupValues.withChoices(
                {{parameter.nameKey, choice.choiceKey()}}, lookupDefinitions);
            if (!scenarioLookupValues) {
                failAllTargets(result, workItems, {{parameter.nameKey, IssueSeverity::Error,
                    "Lookup sensitivity scenario cannot be resolved", "invalid-sensitivity-lookup", {}}});
                return result;
            }
            const SimulationRun scenarioRun = SimulationRunner(plan, dataSnapshot, dataOptions, *scenarioLookupValues,
                baseValues, batchSeed).run(cancelled);
            ++result.runCount;
            if (scenarioRun.status() == SimulationRunStatus::Cancelled) {
                result.status = SimulationRunStatus::Cancelled;
                return result;
            }
            if (scenarioRun.status() != SimulationRunStatus::Completed) {
                failAllTargets(result, workItems, scenarioRun.issues());
                return result;
            }
            for (TargetWork &work : workItems) {
                if (!work.active)
                    continue;
                QString error;
                QString errorCode;
                const auto metrics = metricValues(scenarioRun, work.result.targetNameKey, baseRun.times(),
                    work.reference, work.base, error, errorCode);
                if (!metrics) {
                    failTarget(work, error, errorCode);
                    continue;
                }
                work.result.choiceBars.back().scenarios.push_back({choice.choiceKey(), choice.displayName(), *metrics});
            }
        }
    }
    result.status = SimulationRunStatus::Failed;
    for (TargetWork &work : workItems) {
        if (!work.active)
            continue;
        std::sort(work.result.bars.begin(), work.result.bars.end(), barBefore);
        work.result.status = SimulationRunStatus::Completed;
        result.status = SimulationRunStatus::Completed;
    }
    collectIssues(result, workItems);
    return result;
}

} // namespace qds::core
