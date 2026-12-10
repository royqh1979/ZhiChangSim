#pragma once

#include <core/Document.h>

#include <optional>
#include <QVector>

namespace qds::core {

struct ChangeRecord {
    EntityId id = 0;
    ElementKind kind = ElementKind::Stock;
    std::optional<ElementData> before;
    std::optional<ElementData> after;
};

struct LayerChangeRecord {
    LayerId id = 0;
    std::optional<LayerData> before;
    std::optional<LayerData> after;
    int beforeIndex = -1;
    int afterIndex = -1;
};

struct ChangeSet {
    QVector<ChangeRecord> records;
    QVector<LayerChangeRecord> layerRecords;
};

struct ChangeNotification {
    QVector<EntityId> added;
    QVector<EntityId> updated;
    QVector<EntityId> diagramUpdated;
    QVector<EntityId> removed;
    bool layersChanged = false;
    bool documentReset = false;
};

} // namespace qds::core
