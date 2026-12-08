#pragma once

#include <core/Document.h>

#include <QHash>
#include <QVector>

namespace qds::core {

enum class LoopPolarity {
    Positive,
    Negative,
    Unknown
};

struct LoopLink {
    EntityId source = 0;
    EntityId target = 0;
    LoopPolarity polarity = LoopPolarity::Unknown;
};

struct ModelLoop {
    QVector<EntityId> path;
    QVector<LoopLink> links;
    LoopPolarity polarity = LoopPolarity::Unknown;
};

struct LoopAnalysisResult {
    QVector<ModelLoop> loops;
    int enumeratedLoops = 0;
    bool truncated = false;
};

QHash<EntityId, LoopPolarity> inferCausalPolarities(const Document &document, EntityId dependent);
LoopAnalysisResult analyzeLoops(const Document &document, EntityId selected = 0, int resultLimit = 50);

} // namespace qds::core
