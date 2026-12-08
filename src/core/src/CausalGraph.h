#pragma once

#include <core/formula/Analysis.h>

#include <QHash>
#include <QVector>

namespace qds::core {

using CausalAdjacency = QHash<EntityId, QVector<EntityId>>;

struct CausalGraphLink {
    EntityId source = 0;
    EntityId target = 0;
    int stockFlowPolarity = 0;
};

struct CausalGraph {
    CausalAdjacency upstream;
    CausalAdjacency downstream;
    QVector<CausalGraphLink> links;
};

CausalGraph buildCausalGraph(const Document &document, const AnalysisReport &analysis);

} // namespace qds::core
