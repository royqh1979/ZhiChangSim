#include <core/CausalAnalysis.h>

#include "CausalGraph.h"

#include <QQueue>
#include <QSet>

#include <algorithm>

namespace qds::core {

CausalGraph buildCausalGraph(const Document &document, const AnalysisReport &analysis)
{
    CausalGraph graph;
    QSet<EntityId> stocks;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Stock)
            stocks.insert(element.id());
    }
    for (auto edge = analysis.dependencies().edges().constBegin(); edge != analysis.dependencies().edges().constEnd(); ++edge) {
        for (EntityId dependent : edge.value()) {
            if (stocks.contains(dependent))
                continue;
            graph.links.push_back({edge.key(), dependent, 0});
            graph.upstream[dependent].push_back(edge.key());
            graph.downstream[edge.key()].push_back(dependent);
        }
    }
    for (const ModelElement &candidate : document.model().elements()) {
        if (candidate.kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(candidate);
        for (EntityId stock : {flow.endpoints().from, flow.endpoints().to}) {
            if (!stocks.contains(stock))
                continue;
            const int polarity = stock == flow.endpoints().from ? -1 : 1;
            graph.links.push_back({flow.id(), stock, polarity});
            if (!graph.upstream[stock].contains(flow.id()))
                graph.upstream[stock].push_back(flow.id());
            if (!graph.downstream[flow.id()].contains(stock))
                graph.downstream[flow.id()].push_back(stock);
        }
    }
    for (CausalAdjacency *adjacency : {&graph.upstream, &graph.downstream}) {
        for (auto entry = adjacency->begin(); entry != adjacency->end(); ++entry) {
            std::sort(entry.value().begin(), entry.value().end(), [&document](EntityId left, EntityId right) {
                const auto *leftElement = static_cast<const ModelElement *>(document.find(left));
                const auto *rightElement = static_cast<const ModelElement *>(document.find(right));
                return leftElement->displayName() != rightElement->displayName()
                    ? leftElement->displayName() < rightElement->displayName() : left < right;
            });
        }
    }
    std::sort(graph.links.begin(), graph.links.end(), [&document](const CausalGraphLink &left, const CausalGraphLink &right) {
        const auto *leftSource = static_cast<const ModelElement *>(document.find(left.source));
        const auto *rightSource = static_cast<const ModelElement *>(document.find(right.source));
        if (leftSource->displayName() != rightSource->displayName())
            return leftSource->displayName() < rightSource->displayName();
        const auto *leftTarget = static_cast<const ModelElement *>(document.find(left.target));
        const auto *rightTarget = static_cast<const ModelElement *>(document.find(right.target));
        if (leftTarget->displayName() != rightTarget->displayName())
            return leftTarget->displayName() < rightTarget->displayName();
        if (left.source != right.source)
            return left.source < right.source;
        if (left.target != right.target)
            return left.target < right.target;
        return left.stockFlowPolarity < right.stockFlowPolarity;
    });
    return graph;
}

namespace {

CausalNode buildTree(const CausalAdjacency &adjacency, EntityId id, QSet<EntityId> &ancestors, int depth, int maxDepth)
{
    CausalNode node;
    node.id = id;
    if (maxDepth >= 0 && depth >= maxDepth)
        return node;
    ancestors.insert(id);
    for (EntityId childId : adjacency.value(id)) {
        CausalNode child;
        child.id = childId;
        if (ancestors.contains(childId)) {
            child.cycle = true;
        } else {
            child = buildTree(adjacency, childId, ancestors, depth + 1, maxDepth);
        }
        node.children.push_back(std::move(child));
    }
    ancestors.remove(id);
    return node;
}

void enumerateChains(const CausalAdjacency &adjacency, EntityId current, EntityId target,
    QVector<EntityId> &path, QVector<QVector<EntityId>> &chains)
{
    if (path.size() > 32)
        return;
    if (current == target) {
        chains.push_back(path);
        return;
    }
    for (EntityId next : adjacency.value(current)) {
        if (path.contains(next))
            continue;
        path.push_back(next);
        enumerateChains(adjacency, next, target, path, chains);
        path.pop_back();
    }
}

bool chainLessThan(const Document &document, const QVector<EntityId> &left, const QVector<EntityId> &right)
{
    if (left.size() != right.size())
        return left.size() < right.size();
    const int count = qMin(left.size(), right.size());
    for (int index = 0; index < count; ++index) {
        if (left[index] == right[index])
            continue;
        const auto *leftElement = static_cast<const ModelElement *>(document.find(left[index]));
        const auto *rightElement = static_cast<const ModelElement *>(document.find(right[index]));
        return leftElement->displayName() != rightElement->displayName()
            ? leftElement->displayName() < rightElement->displayName() : left[index] < right[index];
    }
    return false;
}

} // namespace

CausalNode causalTree(const Document &document, EntityId root, CausalDirection direction, int maxDepth)
{
    if (!dynamic_cast<const ModelElement *>(document.find(root)))
        return {};
    const AnalysisReport analysis = analyzeDocument(document);
    const CausalGraph graph = buildCausalGraph(document, analysis);
    QSet<EntityId> ancestors;
    return buildTree(direction == CausalDirection::Causes ? graph.upstream : graph.downstream, root, ancestors, 0, maxDepth);
}

QVector<EntityId> causalChain(const Document &document, EntityId source, EntityId target)
{
    if (!dynamic_cast<const ModelElement *>(document.find(source))
        || !dynamic_cast<const ModelElement *>(document.find(target)))
        return {};
    if (source == target)
        return {source};
    const AnalysisReport analysis = analyzeDocument(document);
    const CausalGraph graph = buildCausalGraph(document, analysis);

    QQueue<EntityId> pending;
    QSet<EntityId> visited;
    QHash<EntityId, EntityId> predecessor;
    pending.enqueue(source);
    visited.insert(source);
    while (!pending.isEmpty()) {
        const EntityId current = pending.dequeue();
        for (EntityId next : graph.downstream.value(current)) {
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

QVector<QVector<EntityId>> causalChains(const Document &document, EntityId source, EntityId target)
{
    if (!dynamic_cast<const ModelElement *>(document.find(source))
        || !dynamic_cast<const ModelElement *>(document.find(target)))
        return {};
    if (source == target)
        return {{source}};
    const AnalysisReport analysis = analyzeDocument(document);
    const CausalGraph graph = buildCausalGraph(document, analysis);
    QVector<QVector<EntityId>> chains;
    QVector<EntityId> path {source};
    enumerateChains(graph.downstream, source, target, path, chains);
    std::sort(chains.begin(), chains.end(), [&document](const QVector<EntityId> &left, const QVector<EntityId> &right) {
        return chainLessThan(document, left, right);
    });
    return chains;
}

} // namespace qds::core
