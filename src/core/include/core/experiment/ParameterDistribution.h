#pragma once

#include <core/Lookup.h>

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

struct FixedLookupChoice {
    QString choiceKey;

    bool operator==(const FixedLookupChoice &other) const { return choiceKey == other.choiceKey; }
    bool operator!=(const FixedLookupChoice &other) const { return !(*this == other); }
};

struct LookupChoiceWeight {
    QString choiceKey;
    double weight = 0.0;

    bool operator==(const LookupChoiceWeight &other) const { return choiceKey == other.choiceKey && weight == other.weight; }
    bool operator!=(const LookupChoiceWeight &other) const { return !(*this == other); }
};

using WeightedLookupChoices = QVector<LookupChoiceWeight>;
using LookupChoiceDistributionSource = std::variant<FixedLookupChoice, WeightedLookupChoices>;

struct LookupChoiceDistributionSpec {
    LookupChoiceDistributionSource source = FixedLookupChoice {};

    bool operator==(const LookupChoiceDistributionSpec &other) const { return source == other.source; }
    bool operator!=(const LookupChoiceDistributionSpec &other) const { return !(*this == other); }
};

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
    QHash<QString, LookupChoiceDistributionSpec> lookupParameters;

    bool operator==(const MonteCarloSettings &other) const
    {
        return sampleCount == other.sampleCount && parameters == other.parameters
            && lookupParameters == other.lookupParameters;
    }
    bool operator!=(const MonteCarloSettings &other) const { return !(*this == other); }
};

QString validateLookupChoiceDistributionSpec(const LookupChoiceDistributionSpec &spec, const LookupAlternatives &alternatives);
std::optional<QString> sampleLookupChoice(const LookupChoiceDistributionSpec &spec, const LookupAlternatives &alternatives,
    std::mt19937 &engine);
DistributionTableValues distributionTableValues(const Document &document);
QString validateDistributionSpec(const DistributionSpec &spec, const DistributionTableValues &lookupTables = {});
std::optional<double> sampleDistribution(const DistributionSpec &spec, std::mt19937 &engine,
    const DistributionTableValues &lookupTables = {});

} // namespace qds::core
