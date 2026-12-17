#pragma once

#include <QStringList>

namespace qds::examples {

inline const QStringList &fileNames()
{
    static const QStringList names = {
        QStringLiteral("assertion-checking.qds"),
        QStringLiteral("teacup.qds"),
        QStringLiteral("workforce-inventory.qds"),
        QStringLiteral("lookup-demand.qds"),
        QStringLiteral("demand-distributions.qds"),
        QStringLiteral("external-sales.qds"),
        QStringLiteral("supply-chain.qds"),
        QStringLiteral("market-allocation.qds"),
        QStringLiteral("financial-investment.qds"),
        QStringLiteral("asset-depreciation.qds"),
        QStringLiteral("macro-reporting.qds"),
        QStringLiteral("array-operations.qds"),
        QStringLiteral("matrix-analysis.qds"),
        QStringLiteral("market-equilibrium.qds"),
    };
    return names;
}

} // namespace qds::examples
