#pragma once

#include <core/Document.h>
#include <core/Validation.h>

#include <QSet>

namespace qds::core {

struct DataElement {
    EntityId id = 0;
    ElementKind kind = ElementKind::Variable;
    QString displayName;
    QString nameKey;
    QVector<QString> dimensions;
    const Formula *formula = nullptr;
    const std::vector<ArrayElementFormula> *elementEquations = nullptr;
    const DataSeries *rawSeries = nullptr;
    const DataSeries *externalSeries = nullptr;
    const LookupDefinition *lookup = nullptr;
    DataInterpolationMode interpolationMode = DataInterpolationMode::Interpolate;
    bool literalVariable = false;
    std::optional<double> literalOverride;
};

struct DataModel {
    QVector<DataElement> elements;
    QVector<Dimension> dimensions;
    SimulationSettings settings;
    QHash<EntityId, int> elementIndices;
    QHash<QString, int> nameIndices;
    QHash<QString, int> dimensionIndices;

    void reindex()
    {
        elementIndices.clear();
        nameIndices.clear();
        dimensionIndices.clear();
        for (int index = 0; index < elements.size(); ++index) {
            elementIndices.insert(elements[index].id, index);
            nameIndices.insert(elements[index].nameKey, index);
        }
        for (int index = 0; index < dimensions.size(); ++index)
            dimensionIndices.insert(dimensions[index].nameKey, index);
    }

    const DataElement *find(EntityId id) const
    {
        const int index = elementIndices.value(id, -1);
        return index >= 0 ? &elements[index] : nullptr;
    }

    const DataElement *findByNameKey(const QString &nameKey) const
    {
        const int index = nameIndices.value(nameKey, -1);
        return index >= 0 ? &elements[index] : nullptr;
    }

    const Dimension *findDimensionByKey(const QString &nameKey) const
    {
        const int index = dimensionIndices.value(nameKey, -1);
        return index >= 0 ? &dimensions[index] : nullptr;
    }
};

struct DataCompilationResult {
    QHash<EntityId, DataSeries> series;
    QSet<EntityId> derivedData;
    QVector<ModelIssue> issues;
    int preparedDerivedCount = 0;
};

enum class DataCompilationMode {
    Definitions,
    Evaluate
};

DataCompilationResult compileDataSeries(const DataModel &model,
    DataCompilationMode mode = DataCompilationMode::Evaluate);
DataCompilationResult compileDataSeries(const Document &document,
    const QHash<QString, DataSeries> *externalSeries = nullptr,
    DataCompilationMode mode = DataCompilationMode::Evaluate);

} // namespace qds::core
