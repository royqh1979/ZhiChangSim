#pragma once

#include <QHash>
#include <QVector>

#include <optional>
#include <random>
#include <variant>

namespace qds::core {

class Document;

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
    FrequencyTable,
    Ecdf,
    PiecewisePdf
};

struct DistributionTable {
    QVector<double> x;
    QVector<double> y;

    bool operator==(const DistributionTable &other) const { return x == other.x && y == other.y; }
    bool operator!=(const DistributionTable &other) const { return !(*this == other); }
};

struct DistributionLookupReference {
    QString nameKey;

    bool operator==(const DistributionLookupReference &other) const { return nameKey == other.nameKey; }
    bool operator!=(const DistributionLookupReference &other) const { return !(*this == other); }
};

using DistributionTableSource = std::variant<DistributionTable, DistributionLookupReference>;
using DistributionTableValues = QHash<QString, DistributionTable>;

struct DistributionSpec {
    DistributionKind kind = DistributionKind::Fixed;
    QVector<double> parameters;
    std::optional<DistributionTableSource> table;
    std::optional<double> truncateMinimum;
    std::optional<double> truncateMaximum;

    bool operator==(const DistributionSpec &other) const
    {
        return kind == other.kind && parameters == other.parameters && table == other.table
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

DistributionTableValues distributionTableValues(const Document &document);
QString validateDistributionSpec(const DistributionSpec &spec, const DistributionTableValues &lookupTables = {});
std::optional<double> sampleDistribution(const DistributionSpec &spec, std::mt19937 &engine,
    const DistributionTableValues &lookupTables = {});

} // namespace qds::core
