#pragma once

#include <core/Lookup.h>

#include <QHash>
#include <QVector>

#include <optional>
#include <random>

namespace qds::core {

enum class DistributionKind {
    Fixed,
    Uniform,
    Normal,
    Lognormal,
    Exponential,
    Gamma,
    Weibull,
    Beta,
    Triangular,
    Pareto,
    BoundedPowerLaw,
    Binomial,
    NegativeBinomial,
    Poisson,
    Lookup
};

struct DistributionSpec {
    DistributionKind kind = DistributionKind::Fixed;
    QVector<double> parameters;
    std::optional<LookupDefinition> lookup;
    std::optional<double> truncateMinimum;
    std::optional<double> truncateMaximum;

    bool operator==(const DistributionSpec &other) const
    {
        return kind == other.kind && parameters == other.parameters && lookup == other.lookup
            && truncateMinimum == other.truncateMinimum && truncateMaximum == other.truncateMaximum;
    }
    bool operator!=(const DistributionSpec &other) const { return !(*this == other); }
};

struct MonteCarloSettings {
    int sampleCount = 10000;
    QHash<QString, DistributionSpec> parameters;

    bool operator==(const MonteCarloSettings &other) const
    {
        return sampleCount == other.sampleCount && parameters == other.parameters;
    }
    bool operator!=(const MonteCarloSettings &other) const { return !(*this == other); }
};

QString validateDistributionSpec(const DistributionSpec &spec);
std::optional<double> sampleDistribution(const DistributionSpec &spec, std::mt19937 &engine);

} // namespace qds::core
