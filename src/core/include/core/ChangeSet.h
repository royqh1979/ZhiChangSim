#pragma once

#include <core/Document.h>

#include <optional>
#include <QVector>

namespace qds::core {

struct ElementChangeRecord {
    EntityId id = 0;
    ElementKind kind = ElementKind::Stock;
    std::optional<ElementSnapshot> before;
    std::optional<ElementSnapshot> after;
};

struct ElementViewChangeRecord {
    ViewId viewId = 0;
    EntityId id = 0;
    std::optional<ElementViewSnapshot> before;
    std::optional<ElementViewSnapshot> after;
};

struct LayerChangeRecord {
    ViewId viewId = 0;
    LayerId id = 0;
    std::optional<LayerData> before;
    std::optional<LayerData> after;
    int beforeIndex = -1;
    int afterIndex = -1;
};

struct ViewChangeRecord {
    ViewId id = 0;
    std::optional<ViewSnapshot> before;
    std::optional<ViewSnapshot> after;
    int beforeIndex = -1;
    int afterIndex = -1;
};

struct DimensionChangeRecord {
    QString nameKey;
    std::optional<Dimension> before;
    std::optional<Dimension> after;
};

struct MacroChangeRecord {
    MacroSignature beforeSignature;
    MacroSignature afterSignature;
    std::optional<MacroDefinitionData> before;
    std::optional<MacroDefinitionData> after;
};

struct AssertionChangeRecord {
    QString beforeNameKey;
    QString afterNameKey;
    std::optional<ConditionalAssertionData> before;
    std::optional<ConditionalAssertionData> after;
    int beforeIndex = -1;
    int afterIndex = -1;
};

struct SimulationSettingsChangeRecord {
    SimulationSettings before;
    SimulationSettings after;
};

struct InteractiveSimulationSettingsChangeRecord {
    InteractiveSimulationSettings before;
    InteractiveSimulationSettings after;
};

struct MonteCarloSettingsChangeRecord {
    MonteCarloSettings before;
    MonteCarloSettings after;
};

struct ChangeSet {
    QVector<ElementChangeRecord> records;
    QVector<ElementViewChangeRecord> projectionRecords;
    QVector<LayerChangeRecord> layerRecords;
    QVector<ViewChangeRecord> viewRecords;
    QVector<DimensionChangeRecord> dimensionRecords;
    QVector<MacroChangeRecord> macroRecords;
    QVector<AssertionChangeRecord> assertionRecords;
    QVector<SimulationSettingsChangeRecord> simulationSettingsRecords;
    QVector<InteractiveSimulationSettingsChangeRecord> interactiveSettingsRecords;
    QVector<MonteCarloSettingsChangeRecord> monteCarloSettingsRecords;

    bool isEmpty() const
    {
        return records.isEmpty() && projectionRecords.isEmpty() && layerRecords.isEmpty() && viewRecords.isEmpty()
            && dimensionRecords.isEmpty() && macroRecords.isEmpty() && assertionRecords.isEmpty() && simulationSettingsRecords.isEmpty()
            && interactiveSettingsRecords.isEmpty() && monteCarloSettingsRecords.isEmpty();
    }
};

struct ChangeNotification {
    ViewId viewId = 0;
    QVector<EntityId> added;
    QVector<EntityId> updated;
    QVector<EntityId> diagramUpdated;
    QVector<EntityId> removed;
    bool layersChanged = false;
    bool viewsChanged = false;
    bool documentReset = false;
    bool modelDefinitionChanged = false;
    bool evaluationRequired = false;
};

} // namespace qds::core
