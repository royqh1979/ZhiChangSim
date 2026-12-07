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
    QSet<EntityId> stocks;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Stock)
            stocks.insert(element.id());
    }
    for (auto edge = analysis.dependencies().edges().constBegin(); edge != analysis.dependencies().edges().constEnd(); ++edge) {
        for (EntityId dependent : edge.value()) {
            if (stocks.contains(dependent))
                continue;
            upstream[dependent].push_back(edge.key());
            downstream[edge.key()].push_back(dependent);
        }
    }
    for (const ModelElement &candidate : document.model().elements()) {
        if (candidate.kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(candidate);
        for (EntityId stock : {flow.endpoints().from, flow.endpoints().to}) {
            if (!stocks.contains(stock))
                continue;
            if (!upstream[stock].contains(flow.id()))
                upstream[stock].push_back(flow.id());
            if (!downstream[flow.id()].contains(stock))
                downstream[flow.id()].push_back(stock);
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

CausalNode buildTree(const Adjacency &adjacency, EntityId id, QSet<EntityId> &ancestors, int depth, int maxDepth)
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

void enumerateChains(const Adjacency &adjacency, EntityId current, EntityId target,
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
    Adjacency upstream;
    Adjacency downstream;
    buildAdjacency(document, analysis, upstream, downstream);
    QSet<EntityId> ancestors;
    return buildTree(direction == CausalDirection::Causes ? upstream : downstream, root, ancestors, 0, maxDepth);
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

QVector<QVector<EntityId>> causalChains(const Document &document, EntityId source, EntityId target)
{
    if (!dynamic_cast<const ModelElement *>(document.find(source))
        || !dynamic_cast<const ModelElement *>(document.find(target)))
        return {};
    if (source == target)
        return {{source}};
    const AnalysisReport analysis = analyzeDocument(document);
    Adjacency upstream;
    Adjacency downstream;
    buildAdjacency(document, analysis, upstream, downstream);
    QVector<QVector<EntityId>> chains;
    QVector<EntityId> path {source};
    enumerateChains(downstream, source, target, path, chains);
    std::sort(chains.begin(), chains.end(), [&document](const QVector<EntityId> &left, const QVector<EntityId> &right) {
        return chainLessThan(document, left, right);
    });
    return chains;
}

} // namespace qds::core
