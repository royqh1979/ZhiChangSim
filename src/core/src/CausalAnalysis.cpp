#include <core/CausalAnalysis.h>

#include "CausalGraph.h"

#include <QQueue>
#include <QSet>

#include <algorithm>

namespace qds::core {

namespace {

void appendCausalLink(CausalGraph &graph, EntityId source, EntityId target, CausalLinkPolarity polarity)
{
    graph.links.push_back({source, target, polarity});
    if (!graph.upstream[target].contains(source))
        graph.upstream[target].push_back(source);
    if (!graph.downstream[source].contains(target))
        graph.downstream[source].push_back(target);
}

void finalizeCausalGraph(const Document &document, CausalGraph &graph)
{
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
        return left.polarity < right.polarity;
    });
}

CausalLinkPolarity connectorPolarity(ConnectorPolarity polarity)
{
    if (polarity == ConnectorPolarity::Positive)
        return CausalLinkPolarity::Positive;
    if (polarity == ConnectorPolarity::Negative)
        return CausalLinkPolarity::Negative;
    return CausalLinkPolarity::Unknown;
}

} // namespace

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
            if (!stocks.contains(dependent))
                appendCausalLink(graph, edge.key(), dependent, CausalLinkPolarity::Inferred);
        }
    }
    for (const ModelElement &candidate : document.model().elements()) {
        if (candidate.kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(candidate);
        for (EntityId stock : {flow.endpoints().from, flow.endpoints().to}) {
            if (!stocks.contains(stock))
                continue;
            const CausalLinkPolarity polarity = stock == flow.endpoints().from
                ? CausalLinkPolarity::Negative : CausalLinkPolarity::Positive;
            appendCausalLink(graph, flow.id(), stock, polarity);
        }
    }
    finalizeCausalGraph(document, graph);
    return graph;
}

CausalGraph buildSketchCausalGraph(const Document &document, ViewId viewId)
{
    CausalGraph graph;
    for (const ViewElement *element : document.view(viewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(*element);
        const auto *source = dynamic_cast<const ModelElement *>(document.find(connector.from()));
        const auto *target = dynamic_cast<const ModelElement *>(document.find(connector.to()));
        if (source && target)
            appendCausalLink(graph, source->id(), target->id(), connectorPolarity(connector.polarity()));
    }
    finalizeCausalGraph(document, graph);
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
