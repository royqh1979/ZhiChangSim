#pragma once

#include <QStringList>
#include <QVector>

namespace qds::examples {

enum class ExampleKind { Quantitative, Qualitative };

struct ExampleInfo {
    QString fileName;
    ExampleKind kind;
};

inline const QVector<ExampleInfo> &catalog()
{
    static const QVector<ExampleInfo> entries = {
        {QStringLiteral("assertion-checking.qds"), ExampleKind::Quantitative},
        {QStringLiteral("teacup.qds"), ExampleKind::Quantitative},
        {QStringLiteral("workforce-inventory.qds"), ExampleKind::Quantitative},
        {QStringLiteral("lookup-demand.qds"), ExampleKind::Quantitative},
        {QStringLiteral("demand-distributions.qds"), ExampleKind::Quantitative},
        {QStringLiteral("external-sales.qds"), ExampleKind::Quantitative},
        {QStringLiteral("supply-chain.qds"), ExampleKind::Quantitative},
        {QStringLiteral("market-allocation.qds"), ExampleKind::Quantitative},
        {QStringLiteral("financial-investment.qds"), ExampleKind::Quantitative},
        {QStringLiteral("asset-depreciation.qds"), ExampleKind::Quantitative},
        {QStringLiteral("macro-reporting.qds"), ExampleKind::Quantitative},
        {QStringLiteral("array-operations.qds"), ExampleKind::Quantitative},
        {QStringLiteral("matrix-analysis.qds"), ExampleKind::Quantitative},
        {QStringLiteral("market-equilibrium.qds"), ExampleKind::Quantitative},
        {QStringLiteral("cld-subscription-service.qds"), ExampleKind::Qualitative},
    };
    return entries;
}

inline const QStringList &fileNames()
{
    static const QStringList names = []() {
        QStringList result;
        for (const ExampleInfo &entry : catalog())
            result.push_back(entry.fileName);
        return result;
    }();
    return names;
}

} // namespace qds::examples
