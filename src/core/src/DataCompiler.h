#pragma once

#include <core/Document.h>
#include <core/Validation.h>

namespace qds::core {

struct DataCompilationResult {
    QHash<EntityId, DataSeries> series;
    QVector<ModelIssue> issues;
    int preparedDerivedCount = 0;
    int reusedDerivedCount = 0;
};

struct DataCompilationInput {
    QHash<EntityId, DataInterpolationMode> interpolationModes;
    QHash<EntityId, DataSeries> previousSeries;
    QHash<EntityId, DataInterpolationMode> previousInterpolationModes;
    bool reuseUnchangedDerived = false;
};

DataCompilationResult compileDataSeries(const Document &document,
    const QHash<QString, DataSeries> *externalSeries = nullptr,
    const DataCompilationInput *input = nullptr);

} // namespace qds::core
