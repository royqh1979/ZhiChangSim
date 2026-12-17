#include <core/experiment/ParameterDistribution.h>

#include <core/Document.h>

#include "../formula/RandomFunctions.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

using namespace qds::core;

namespace {

double uniformUnit(std::mt19937 &engine)
{
    return static_cast<double>(engine()) / 4294967296.0;
}

bool finiteParameters(const DistributionSpec &spec)
{
    for (const double value : spec.parameters) {
        if (!std::isfinite(value))
            return false;
    }
    if (spec.truncateMinimum && !std::isfinite(*spec.truncateMinimum))
        return false;
    if (spec.truncateMaximum && !std::isfinite(*spec.truncateMaximum))
        return false;
    return !spec.truncateMinimum || !spec.truncateMaximum || *spec.truncateMinimum <= *spec.truncateMaximum;
}

bool parameterCount(const DistributionSpec &spec, int count)
{
    return spec.parameters.size() == count && finiteParameters(spec);
}

bool tableDistribution(DistributionKind kind)
{
    return kind == DistributionKind::FrequencyTable || kind == DistributionKind::Ecdf
        || kind == DistributionKind::PiecewisePdf;
}

const DistributionTable *resolveTable(const DistributionSpec &spec, const DistributionTableValues &lookupTables)
{
    if (!spec.table)
        return nullptr;
    if (const auto *table = std::get_if<DistributionTable>(&*spec.table))
        return table;
    const auto &reference = std::get<DistributionLookupReference>(*spec.table);
    const auto found = lookupTables.constFind(reference.nameKey);
    return found == lookupTables.constEnd() ? nullptr : &found.value();
}

QString validateTable(DistributionKind kind, const DistributionTable &table)
{
    if (table.x.isEmpty() || table.x.size() != table.y.size())
        return QStringLiteral("Distribution table requires equally sized nonempty X and Y values");
    for (int index = 0; index < table.x.size(); ++index) {
        if (!std::isfinite(table.x[index]) || !std::isfinite(table.y[index])
            || (index > 0 && table.x[index] <= table.x[index - 1]))
            return QStringLiteral("Distribution table requires finite values and strictly increasing X");
    }
    if (kind == DistributionKind::FrequencyTable) {
        double total = 0.0;
        for (const double weight : table.y) {
            if (weight < 0.0)
                return QStringLiteral("Frequency table requires nonnegative weights");
            total += weight;
        }
        return std::isfinite(total) && total > 0.0 ? QString()
            : QStringLiteral("Frequency table requires a positive finite total weight");
    }
    if (kind == DistributionKind::Ecdf) {
        for (int index = 0; index < table.y.size(); ++index) {
            if (table.y[index] <= 0.0 || table.y[index] > 1.0
                || (index > 0 && table.y[index] <= table.y[index - 1]))
                return QStringLiteral("ECDF requires strictly increasing cumulative probabilities in (0, 1]");
        }
        return table.y.back() == 1.0 ? QString() : QStringLiteral("ECDF final cumulative probability must be 1");
    }
    const auto definition = LookupDefinition::create(table.x, table.y, LookupKind::Continuous);
    return definition && !random_functions::lookupCdf(*definition).isEmpty() ? QString()
        : QStringLiteral("Piecewise PDF requires a finite nonnegative density with positive area");
}

double sampleFrequency(const DistributionTable &table, std::mt19937 &engine)
{
    const double unit = uniformUnit(engine);
    double total = 0.0;
    for (const double weight : table.y)
        total += weight;
    double cumulative = 0.0;
    for (int index = 0; index < table.x.size(); ++index) {
        if (table.y[index] <= 0.0)
            continue;
        cumulative += table.y[index];
        if (unit <= cumulative / total)
            return table.x[index];
    }
    return table.x.back();
}

double sampleEcdf(const DistributionTable &table, std::mt19937 &engine)
{
    const double unit = uniformUnit(engine);
    const auto upper = std::lower_bound(table.y.begin(), table.y.end(), unit);
    return table.x[static_cast<int>(upper - table.y.begin())];
}

std::optional<double> transform(const DistributionSpec &spec, std::mt19937 &engine, double shift, double stretch,
    const std::function<double(std::mt19937 &)> &sample)
{
    const double minimum = spec.truncateMinimum.value_or(std::numeric_limits<double>::lowest());
    const double maximum = spec.truncateMaximum.value_or(std::numeric_limits<double>::max());
    return random_functions::transformed(minimum, maximum, shift, stretch, engine, sample);
}

double samplePareto(const DistributionSpec &spec, std::mt19937 &engine)
{
    const double scale = spec.parameters[0];
    const double shape = spec.parameters[1];
    for (int attempt = 0; attempt < 2000; ++attempt) {
        const double unit = uniformUnit(engine);
        if (unit <= 0.0)
            continue;
        const double value = scale / std::pow(unit, 1.0 / shape);
        if (std::isfinite(value))
            return value;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

std::optional<double> sampleBoundedPowerLaw(const DistributionSpec &spec, std::mt19937 &engine)
{
    const double minimum = spec.parameters[0];
    const double maximum = spec.parameters[1];
    const double alpha = spec.parameters[2];
    const double unit = uniformUnit(engine);
    if (alpha == 1.0)
        return minimum * std::pow(maximum / minimum, unit);
    const double exponent = 1.0 - alpha;
    const double lower = std::pow(minimum, exponent);
    const double upper = std::pow(maximum, exponent);
    return std::pow(lower + unit * (upper - lower), 1.0 / exponent);
}

} // namespace

namespace qds::core {

QString validateLookupChoiceDistributionSpec(const LookupChoiceDistributionSpec &spec, const LookupAlternatives &alternatives)
{
    if (const auto *fixed = std::get_if<FixedLookupChoice>(&spec.source))
        return alternatives.find(fixed->choiceKey) ? QString() : QStringLiteral("Fixed Lookup choice is unknown");
    const auto &choices = std::get<WeightedLookupChoices>(spec.source);
    if (choices.size() < 2)
        return QStringLiteral("Weighted Lookup choices require at least two alternatives");
    QSet<QString> unique;
    double total = 0.0;
    for (const LookupChoiceWeight &choice : choices) {
        if (!alternatives.find(choice.choiceKey) || unique.contains(choice.choiceKey)
            || !std::isfinite(choice.weight) || choice.weight < 0.0)
            return QStringLiteral("Weighted Lookup choices require unique known alternatives and nonnegative finite weights");
        unique.insert(choice.choiceKey);
        total += choice.weight;
    }
    return std::isfinite(total) && total > 0.0 ? QString()
        : QStringLiteral("Weighted Lookup choices require a positive finite total weight");
}

std::optional<QString> sampleLookupChoice(const LookupChoiceDistributionSpec &spec, const LookupAlternatives &alternatives,
    std::mt19937 &engine)
{
    if (!validateLookupChoiceDistributionSpec(spec, alternatives).isEmpty())
        return std::nullopt;
    if (const auto *fixed = std::get_if<FixedLookupChoice>(&spec.source))
        return fixed->choiceKey;
    const auto &choices = std::get<WeightedLookupChoices>(spec.source);
    double total = 0.0;
    for (const LookupChoiceWeight &choice : choices)
        total += choice.weight;
    const double unit = uniformUnit(engine) * total;
    double cumulative = 0.0;
    for (const LookupChoiceWeight &choice : choices) {
        if (choice.weight <= 0.0)
            continue;
        cumulative += choice.weight;
        if (unit <= cumulative)
            return choice.choiceKey;
    }
    return choices.back().choiceKey;
}

DistributionTableValues distributionTableValues(const Document &document)
{
    DistributionTableValues result;
    for (const ModelElement &element : document.model().elements()) {
        if (element.lookup())
            result.insert(element.nameKey(), DistributionTable {element.lookup()->x(), element.lookup()->y()});
    }
    return result;
}

QString validateDistributionSpec(const DistributionSpec &spec, const DistributionTableValues &lookupTables)
{
    if (!tableDistribution(spec.kind) && spec.table)
        return QStringLiteral("Only table distributions accept a table source");
    switch (spec.kind) {
    case DistributionKind::Fixed:
        return parameterCount(spec, 1) ? QString() : QStringLiteral("Fixed value must be finite");
    case DistributionKind::Uniform:
        if (!parameterCount(spec, 2) || spec.parameters[0] > spec.parameters[1])
            return QStringLiteral("Uniform distribution requires an ordered finite range");
        return QString();
    case DistributionKind::Normal:
        if (!parameterCount(spec, 2) || spec.parameters[1] < 0.0)
            return QStringLiteral("Normal distribution requires a nonnegative standard deviation");
        return QString();
    case DistributionKind::Lognormal:
        if (!parameterCount(spec, 2) || spec.parameters[0] <= 0.0 || spec.parameters[1] < 0.0)
            return QStringLiteral("Lognormal distribution requires a positive mean and nonnegative standard deviation");
        return QString();
    case DistributionKind::Exponential:
        if (!parameterCount(spec, 2) || spec.parameters[0] < 0.0)
            return QStringLiteral("Exponential distribution requires a nonnegative stretch");
        return QString();
    case DistributionKind::Gamma:
        if (!parameterCount(spec, 3) || spec.parameters[0] <= 0.0 || spec.parameters[1] < 0.0)
            return QStringLiteral("Gamma distribution requires a positive order and nonnegative stretch");
        return QString();
    case DistributionKind::Weibull:
        if (!parameterCount(spec, 3) || spec.parameters[0] <= 0.0 || spec.parameters[1] < 0.0)
            return QStringLiteral("Weibull distribution requires a positive shape and nonnegative stretch");
        return QString();
    case DistributionKind::Beta:
        if (!parameterCount(spec, 4) || spec.parameters[0] <= 0.0 || spec.parameters[1] <= 0.0
            || spec.parameters[2] < 0.0)
            return QStringLiteral("Beta distribution requires positive shapes and nonnegative stretch");
        return QString();
    case DistributionKind::Triangular:
        if (!parameterCount(spec, 3) || spec.parameters[0] >= spec.parameters[2]
            || spec.parameters[1] < spec.parameters[0] || spec.parameters[1] > spec.parameters[2])
            return QStringLiteral("Triangular distribution requires left <= mode <= right and left < right");
        return QString();
    case DistributionKind::Pareto:
        if (!parameterCount(spec, 2) || spec.parameters[0] <= 0.0 || spec.parameters[1] <= 0.0)
            return QStringLiteral("Pareto distribution requires positive scale and shape");
        return QString();
    case DistributionKind::BoundedPowerLaw:
        if (!parameterCount(spec, 3) || spec.parameters[0] <= 0.0 || spec.parameters[0] >= spec.parameters[1]
            || spec.parameters[2] <= 0.0)
            return QStringLiteral("Bounded power law requires positive ordered bounds and a positive exponent");
        return QString();
    case DistributionKind::Binomial:
        if (!parameterCount(spec, 4) || spec.parameters[0] < 0.0 || spec.parameters[0] > 1.0
            || spec.parameters[1] < 0.0 || spec.parameters[1] > std::numeric_limits<int>::max()
            || spec.parameters[2] < 0.0)
            return QStringLiteral("Binomial distribution requires a probability, nonnegative trials and nonnegative stretch");
        return QString();
    case DistributionKind::NegativeBinomial:
        if (!parameterCount(spec, 3) || spec.parameters[0] <= 0.0 || spec.parameters[0] > 1.0
            || spec.parameters[1] < 1.0 || spec.parameters[1] > std::numeric_limits<int>::max()
            || spec.parameters[2] < 0.0)
            return QStringLiteral("Negative binomial requires a positive probability, successes and nonnegative stretch");
        return QString();
    case DistributionKind::Poisson:
        if (!parameterCount(spec, 3) || spec.parameters[0] < 0.0 || spec.parameters[1] < 0.0)
            return QStringLiteral("Poisson distribution requires nonnegative mean and stretch");
        return QString();
    case DistributionKind::FrequencyTable:
    case DistributionKind::Ecdf:
    case DistributionKind::PiecewisePdf: {
        if (!parameterCount(spec, 2) || spec.parameters[0] < 0.0)
            return QStringLiteral("Table distribution requires a nonnegative stretch and shift");
        if (const auto *reference = spec.table ? std::get_if<DistributionLookupReference>(&*spec.table) : nullptr;
            reference && reference->nameKey.isEmpty())
            return QStringLiteral("Table distribution requires a Lookup reference");
        const DistributionTable *table = resolveTable(spec, lookupTables);
        return table ? validateTable(spec.kind, *table) : QStringLiteral("Table distribution requires a valid table source");
    }
    }
    return QStringLiteral("Unknown distribution");
}

std::optional<double> sampleDistribution(const DistributionSpec &spec, std::mt19937 &engine,
    const DistributionTableValues &lookupTables)
{
    if (!qds::core::validateDistributionSpec(spec, lookupTables).isEmpty())
        return std::nullopt;
    switch (spec.kind) {
    case DistributionKind::Fixed:
        return spec.parameters[0];
    case DistributionKind::Uniform:
        return std::uniform_real_distribution<double>(spec.parameters[0], spec.parameters[1])(engine);
    case DistributionKind::Normal:
        return transform(spec, engine, 0.0, 1.0, [&spec](std::mt19937 &engine) {
            return std::normal_distribution<double>(spec.parameters[0], spec.parameters[1])(engine);
        });
    case DistributionKind::Lognormal: {
        const double mean = spec.parameters[0];
        const double deviation = spec.parameters[1];
        if (deviation == 0.0)
            return mean;
        const double ratio = deviation / mean;
        const double sigmaSquared = std::log1p(ratio * ratio);
        const double mu = std::log(mean) - sigmaSquared / 2.0;
        return transform(spec, engine, 0.0, 1.0, [mu, sigmaSquared](std::mt19937 &engine) {
            return std::exp(std::normal_distribution<double>(mu, std::sqrt(sigmaSquared))(engine));
        });
    }
    case DistributionKind::Exponential:
        return transform(spec, engine, spec.parameters[1], spec.parameters[0], [](std::mt19937 &engine) {
            return std::exponential_distribution<double>(1.0)(engine);
        });
    case DistributionKind::Gamma: {
        const double order = std::max(1.0, spec.parameters[0]);
        return transform(spec, engine, spec.parameters[2], spec.parameters[1], [order](std::mt19937 &engine) {
            return std::gamma_distribution<double>(order, 1.0)(engine);
        });
    }
    case DistributionKind::Weibull: {
        const double shape = spec.parameters[0];
        const double scale = 1.0 / std::tgamma(1.0 + 1.0 / shape);
        return transform(spec, engine, spec.parameters[2], spec.parameters[1], [shape, scale](std::mt19937 &engine) {
            return std::weibull_distribution<double>(shape, scale)(engine);
        });
    }
    case DistributionKind::Beta: {
        const double alpha = spec.parameters[0];
        const double beta = spec.parameters[1];
        return transform(spec, engine, spec.parameters[3], spec.parameters[2], [alpha, beta](std::mt19937 &engine) {
            const double left = std::gamma_distribution<double>(alpha, 1.0)(engine);
            const double right = std::gamma_distribution<double>(beta, 1.0)(engine);
            return left + right > 0.0 ? left / (left + right) : std::numeric_limits<double>::quiet_NaN();
        });
    }
    case DistributionKind::Triangular: {
        const double start = spec.parameters[0];
        const double peak = spec.parameters[1];
        const double end = spec.parameters[2];
        const double split = (peak - start) / (end - start);
        return transform(spec, engine, 0.0, 1.0, [start, peak, end, split](std::mt19937 &engine) {
            const double unit = uniformUnit(engine);
            return unit < split ? start + std::sqrt(unit * (end - start) * (peak - start))
                : end - std::sqrt((1.0 - unit) * (end - start) * (end - peak));
        });
    }
    case DistributionKind::Pareto:
        return transform(spec, engine, 0.0, 1.0, [&spec](std::mt19937 &engine) { return samplePareto(spec, engine); });
    case DistributionKind::BoundedPowerLaw:
        return sampleBoundedPowerLaw(spec, engine);
    case DistributionKind::Binomial: {
        const double probability = spec.parameters[0];
        const int trials = static_cast<int>(std::round(spec.parameters[1]));
        return transform(spec, engine, spec.parameters[3], spec.parameters[2], [probability, trials](std::mt19937 &engine) {
            return static_cast<double>(std::binomial_distribution<int>(trials, probability)(engine));
        });
    }
    case DistributionKind::NegativeBinomial: {
        const double probability = spec.parameters[0];
        const int successes = static_cast<int>(std::round(spec.parameters[1]));
        return transform(spec, engine, 0.0, spec.parameters[2], [probability, successes](std::mt19937 &engine) {
            return static_cast<double>(std::negative_binomial_distribution<int>(successes, probability)(engine)) + successes;
        });
    }
    case DistributionKind::Poisson:
        return transform(spec, engine, spec.parameters[2], spec.parameters[1], [mean = spec.parameters[0]](std::mt19937 &engine) {
            return static_cast<double>(std::poisson_distribution<int>(mean)(engine));
        });
    case DistributionKind::FrequencyTable:
        return transform(spec, engine, spec.parameters[1], spec.parameters[0],
            [&spec, &lookupTables](std::mt19937 &engine) {
                return sampleFrequency(*resolveTable(spec, lookupTables), engine);
            });
    case DistributionKind::Ecdf:
        return transform(spec, engine, spec.parameters[1], spec.parameters[0],
            [&spec, &lookupTables](std::mt19937 &engine) {
                return sampleEcdf(*resolveTable(spec, lookupTables), engine);
            });
    case DistributionKind::PiecewisePdf: {
        const DistributionTable *table = resolveTable(spec, lookupTables);
        const auto definition = LookupDefinition::create(table->x, table->y, LookupKind::Continuous);
        const QVector<double> cumulative = random_functions::lookupCdf(*definition);
        return transform(spec, engine, spec.parameters[1], spec.parameters[0],
            [definition, cumulative](std::mt19937 &engine) {
                return random_functions::sampleLookupPdf(*definition, cumulative, engine);
            });
    }
    }
    return std::nullopt;
}

} // namespace qds::core
