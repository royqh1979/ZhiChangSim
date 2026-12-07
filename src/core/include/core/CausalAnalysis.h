#pragma once

#include <core/Document.h>

#include <QVector>

namespace qds::core {

enum class CausalDirection {
    Causes,
    Uses
};

struct CausalNode {
    EntityId id = 0;
    bool cycle = false;
    QVector<CausalNode> children;
};

CausalNode causalTree(const Document &document, EntityId root, CausalDirection direction, int maxDepth = -1);
QVector<EntityId> causalChain(const Document &document, EntityId source, EntityId target);
QVector<QVector<EntityId>> causalChains(const Document &document, EntityId source, EntityId target);

} // namespace qds::core
