#pragma once

#include <core/Lookup.h>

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
};

QString validateDistributionSpec(const DistributionSpec &spec);
std::optional<double> sampleDistribution(const DistributionSpec &spec, std::mt19937 &engine);

} // namespace qds::core
