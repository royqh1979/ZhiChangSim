#pragma once

#include <core/experiment/Experiment.h>

namespace qds::core {

struct DistributionStatistics {
    int count = 0;
    double mean = 0.0;
    double standardDeviation = 0.0;
    double standardError = 0.0;
    double minimum = 0.0;
    double p05 = 0.0;
    double p25 = 0.0;
    double p50 = 0.0;
    double p75 = 0.0;
    double p95 = 0.0;
    double maximum = 0.0;
};

struct DistributionTimePoint {
    double time = 0.0;
    int count = 0;
    double mean = 0.0;
    double p05 = 0.0;
    double p25 = 0.0;
    double p50 = 0.0;
    double p75 = 0.0;
    double p95 = 0.0;
};

struct TargetDistribution {
    QString nameKey;
    QString displayName;
    QString unit;
    DistributionStatistics finalStatistics;
    QVector<double> finalValues;
    QVector<DistributionTimePoint> timePoints;
};

struct DistributionResult {
    QVector<TargetDistribution> targets;
    QVector<ModelIssue> issues;
};

DistributionResult analyzeDistribution(const ExperimentResult &experiment, const QStringList &targets);

} // namespace qds::core
