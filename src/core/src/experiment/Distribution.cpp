#include <core/experiment/Distribution.h>

#include <core/MissingValue.h>

#include <QSet>

#include <algorithm>
#include <cmath>

namespace qds::core {
namespace {

ModelIssue distributionIssue(const QString &nameKey, const QString &message, const QString &code)
{
    return {nameKey, IssueSeverity::Error, message, code, {}};
}

double percentile(const QVector<double> &sorted, double probability)
{
    if (sorted.isEmpty())
        return 0.0;
    const double position = probability * (sorted.size() - 1);
    const int lower = static_cast<int>(std::floor(position));
    const int upper = static_cast<int>(std::ceil(position));
    const double fraction = position - lower;
    return sorted[lower] + (sorted[upper] - sorted[lower]) * fraction;
}

DistributionStatistics summarize(QVector<double> values)
{
    std::sort(values.begin(), values.end());
    DistributionStatistics result;
    result.count = values.size();
    for (const double value : values)
        result.mean += value;
    result.mean /= result.count;
    for (const double value : values)
        result.standardDeviation += (value - result.mean) * (value - result.mean);
    result.standardDeviation = result.count > 1
        ? std::sqrt(result.standardDeviation / (result.count - 1)) : 0.0;
    result.standardError = result.count > 0 ? result.standardDeviation / std::sqrt(static_cast<double>(result.count)) : 0.0;
    result.minimum = values.first();
    result.p05 = percentile(values, 0.05);
    result.p25 = percentile(values, 0.25);
    result.p50 = percentile(values, 0.50);
    result.p75 = percentile(values, 0.75);
    result.p95 = percentile(values, 0.95);
    result.maximum = values.last();
    return result;
}

bool distributionTimePoint(const QVector<const SimulationRun *> &runs, const QString &targetKey, double time,
    DistributionTimePoint &point)
{
    QVector<double> values;
    for (const SimulationRun *run : runs) {
        const QVector<double> &times = run->times();
        const QVector<double> series = run->series(targetKey);
        const auto index = std::lower_bound(times.begin(), times.end(), time);
        if (index == times.end() || *index != time)
            continue;
        const double value = series[static_cast<int>(index - times.begin())];
        if (isMissingValue(value) || !std::isfinite(value))
            return false;
        values.push_back(value);
    }
    if (values.isEmpty())
        return true;
    point.time = time;
    point.count = values.size();
    for (const double value : values)
        point.mean += value;
    point.mean /= point.count;
    std::sort(values.begin(), values.end());
    point.p05 = percentile(values, 0.05);
    point.p25 = percentile(values, 0.25);
    point.p50 = percentile(values, 0.50);
    point.p75 = percentile(values, 0.75);
    point.p95 = percentile(values, 0.95);
    return true;
}

} // namespace

DistributionResult analyzeDistribution(const ExperimentResult &experiment, const QStringList &targets)
{
    DistributionResult result;
    for (const QString &targetKey : targets) {
        QVector<const SimulationRun *> runs;
        const RunVariableInfo *metadata = nullptr;
        bool found = false;
        for (const ExperimentCase &item : experiment.cases) {
            if (item.status != SimulationRunStatus::Completed || !item.run)
                continue;
            const auto variable = std::find_if(item.run->variables().begin(), item.run->variables().end(),
                [&targetKey](const RunVariableInfo &candidate) { return candidate.nameKey() == targetKey; });
            if (variable == item.run->variables().end())
                continue;
            metadata = &(*variable);
            found = true;
            runs.push_back(item.run.get());
        }
        if (!found) {
            result.issues.push_back(distributionIssue(targetKey, "Distribution target is unavailable",
                QStringLiteral("missing-distribution-target")));
            continue;
        }

        TargetDistribution target;
        target.nameKey = targetKey;
        target.displayName = metadata->displayName();
        target.unit = metadata->unit();
        bool valid = true;
        for (const SimulationRun *run : runs) {
            const QVector<double> series = run->series(targetKey);
            if (series.isEmpty() || isMissingValue(series.back()) || !std::isfinite(series.back())) {
                valid = false;
                break;
            }
            target.finalValues.push_back(series.back());
        }
        if (!valid) {
            result.issues.push_back(distributionIssue(targetKey, "Distribution series contains invalid values",
                QStringLiteral("invalid-distribution-series")));
            continue;
        }
        target.finalStatistics = summarize(target.finalValues);

        QSet<double> times;
        for (const SimulationRun *run : runs) {
            for (const double time : run->times())
                times.insert(time);
        }
        QVector<double> orderedTimes(times.begin(), times.end());
        std::sort(orderedTimes.begin(), orderedTimes.end());
        for (const double time : orderedTimes) {
            DistributionTimePoint point;
            if (!distributionTimePoint(runs, targetKey, time, point)) {
                valid = false;
                break;
            }
            if (point.count > 0)
                target.timePoints.push_back(point);
        }
        if (!valid) {
            result.issues.push_back(distributionIssue(targetKey, "Distribution series contains invalid values",
                QStringLiteral("invalid-distribution-series")));
            continue;
        }
        result.targets.push_back(std::move(target));
    }
    return result;
}

} // namespace qds::core
