#pragma once

#include <core/simulation/Simulation.h>

#include <QHash>
#include <QSet>
#include <QStringList>
#include <QVector>

namespace qds::core {

using SensitivityRanges = QHash<QString, SimulationRange>;

struct SensitivityLookupParameter {
    QString nameKey;
    QString displayName;
    LookupAlternatives alternatives;
};

using SensitivityLookupParameters = QVector<SensitivityLookupParameter>;

enum class SensitivityMetric {
    MeanAbsoluteDifference,
    SumSquaresError,
    VarianceDifference,
    AverageValue,
    FinalValue,
    Count
};

struct SensitivityBar {
    QString displayName;
    QString nameKey;
    QString unit;
    double baseInput = 0.0;
    double lowerInput = 0.0;
    double upperInput = 0.0;
    QVector<double> lowerValues;
    QVector<double> upperValues;
    double score = 0.0;

    double lowerValue(SensitivityMetric metric) const { return lowerValues[static_cast<int>(metric)]; }
    double upperValue(SensitivityMetric metric) const { return upperValues[static_cast<int>(metric)]; }
    double scoreFor(SensitivityMetric metric) const;
};

struct SensitivityChoiceScenario {
    QString choiceKey;
    QString displayName;
    QVector<double> values;

    double value(SensitivityMetric metric) const { return values[static_cast<int>(metric)]; }
};

struct SensitivityChoiceBar {
    QString displayName;
    QString nameKey;
    QString baseChoiceKey;
    QString baseChoiceDisplayName;
    QVector<SensitivityChoiceScenario> scenarios;

    double scoreFor(SensitivityMetric metric) const;
};

struct SensitivityTargetResult {
    QString targetName;
    QString targetNameKey;
    SimulationRunStatus status = SimulationRunStatus::Failed;
    QVector<SensitivityBar> bars;
    QVector<SensitivityChoiceBar> choiceBars;
    QVector<ModelIssue> issues;
};

struct SensitivityResult {
    SimulationRunStatus status = SimulationRunStatus::Failed;
    QVector<SensitivityTargetResult> targets;
    QVector<ModelIssue> issues;
    int runCount = 0;

    const QVector<SensitivityBar> &bars() const
    {
        static const QVector<SensitivityBar> empty;
        return targets.isEmpty() ? empty : targets.front().bars;
    }
};

SensitivityResult evaluateSensitivity(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues, const QStringList &targets,
    SimulationLiteralValues baseValues, const SensitivityRanges &ranges,
    const SimulationRunner::Cancellation &cancelled = {},
    std::optional<QSet<QString>> modelParameters = std::nullopt,
    const SensitivityLookupParameters &lookupParameters = {});

} // namespace qds::core
