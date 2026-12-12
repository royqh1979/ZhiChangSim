#pragma once

#include <core/experiment/Distribution.h>

#include <QString>

namespace qds::io {

bool exportMonteCarloCsv(const QString &fileName, const qds::core::ExperimentSpec &spec,
    const qds::core::ExperimentResult &result, const qds::core::DistributionResult &distribution,
    QString *errorMessage = nullptr);

} // namespace qds::io
