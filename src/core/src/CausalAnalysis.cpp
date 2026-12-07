#include <core/CausalAnalysis.h>

#include <core/formula/Analysis.h>

#include <QQueue>
#include <QSet>

#include <algorithm>

namespace qds::core {
namespace {

using Adjacency = QHash<EntityId, QVector<EntityId>>;

void buildAdjacency(const Document &document, const AnalysisReport &analysis, Adjacency &upstream, Adjacency &downstream)
{
    for (auto edge = analysis.dependencies().edges().constBegin(); edge != analysis.dependencies().edges().constEnd(); ++edge) {
        for (EntityId dependent : edge.value()) {
            upstream[dependent].push_back(edge.key());
            downstream[edge.key()].push_back(dependent);
        }
    }
    for (Adjacency *adjacency : {&upstream, &downstream}) {
        for (auto entry = adjacency->begin(); entry != adjacency->end(); ++entry) {
            std::sort(entry.value().begin(), entry.value().end(), [&document](EntityId left, EntityId right) {
                const auto *leftElement = static_cast<const ModelElement *>(document.find(left));
                const auto *rightElement = static_cast<const ModelElement *>(document.find(right));
                return leftElement->displayName() != rightElement->displayName()
                    ? leftElement->displayName() < rightElement->displayName() : left < right;
            });
        }
    }
}

CausalNode buildTree(const Adjacency &adjacency, EntityId id, QSet<EntityId> &ancestors)
{
    CausalNode node;
    node.id = id;
    ancestors.insert(id);
    for (EntityId childId : adjacency.value(id)) {
        CausalNode child;
        child.id = childId;
        if (ancestors.contains(childId)) {
            child.cycle = true;
        } else {
            child = buildTree(adjacency, childId, ancestors);
        }
        node.children.push_back(std::move(child));
    }
    ancestors.remove(id);
    return node;
}

} // namespace

CausalNode causalTree(const Document &document, EntityId root, CausalDirection direction)
{
    if (!dynamic_cast<const ModelElement *>(document.find(root)))
        return {};
    const AnalysisReport analysis = analyzeDocument(document);
    Adjacency upstream;
    Adjacency downstream;
    buildAdjacency(document, analysis, upstream, downstream);
    QSet<EntityId> ancestors;
    return buildTree(direction == CausalDirection::Causes ? upstream : downstream, root, ancestors);
}

QVector<EntityId> causalChain(const Document &document, EntityId source, EntityId target)
{
    if (!dynamic_cast<const ModelElement *>(document.find(source))
        || !dynamic_cast<const ModelElement *>(document.find(target)))
        return {};
    if (source == target)
        return {source};
    const AnalysisReport analysis = analyzeDocument(document);
    Adjacency upstream;
    Adjacency downstream;
    buildAdjacency(document, analysis, upstream, downstream);

    QQueue<EntityId> pending;
    QSet<EntityId> visited;
    QHash<EntityId, EntityId> predecessor;
    pending.enqueue(source);
    visited.insert(source);
    while (!pending.isEmpty()) {
        const EntityId current = pending.dequeue();
        for (EntityId next : downstream.value(current)) {
            if (visited.contains(next))
                continue;
            predecessor.insert(next, current);
            if (next == target) {
                QVector<EntityId> path {target};
                EntityId step = current;
                while (step != source) {
                    path.prepend(step);
                    step = predecessor.value(step);
                }
                path.prepend(source);
                return path;
            }
            visited.insert(next);
            pending.enqueue(next);
        }
    }
    return {};
}

} // namespace qds::core
