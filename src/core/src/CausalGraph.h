#pragma once

#include <core/formula/Analysis.h>

#include <QHash>
#include <QVector>

namespace qds::core {

using CausalAdjacency = QHash<EntityId, QVector<EntityId>>;

enum class CausalLinkPolarity {
    Inferred,
    Positive,
    Negative,
    Unknown
};

struct CausalGraphLink {
    EntityId source = 0;
    EntityId target = 0;
    CausalLinkPolarity polarity = CausalLinkPolarity::Inferred;
};

struct CausalGraph {
    CausalAdjacency upstream;
    CausalAdjacency downstream;
    QVector<CausalGraphLink> links;
};

CausalGraph buildCausalGraph(const Document &document, const AnalysisReport &analysis);
CausalGraph buildSketchCausalGraph(const Document &document, ViewId viewId);

} // namespace qds::core
