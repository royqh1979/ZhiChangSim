#include <core/LoopAnalysis.h>

#include "CausalGraph.h"

#include <core/formula/Function.h>

#include <QQueue>
#include <QSet>

#include <algorithm>

namespace qds::core {
namespace {

using PolarityMap = QHash<EntityId, LoopPolarity>;

LoopPolarity flipped(LoopPolarity polarity)
{
    if (polarity == LoopPolarity::Positive)
        return LoopPolarity::Negative;
    if (polarity == LoopPolarity::Negative)
        return LoopPolarity::Positive;
    return LoopPolarity::Unknown;
}

LoopPolarity merged(LoopPolarity left, LoopPolarity right)
{
    return left == right ? left : LoopPolarity::Unknown;
}

void mergeEntry(PolarityMap &target, EntityId source, LoopPolarity polarity)
{
    const auto found = target.constFind(source);
    target.insert(source, found == target.constEnd() ? polarity : merged(found.value(), polarity));
}

void mergeMap(PolarityMap &target, const PolarityMap &source, bool flip = false)
{
    for (auto entry = source.constBegin(); entry != source.constEnd(); ++entry)
        mergeEntry(target, entry.key(), flip ? flipped(entry.value()) : entry.value());
}

void mergeUnknown(PolarityMap &target, const PolarityMap &source)
{
    for (auto entry = source.constBegin(); entry != source.constEnd(); ++entry)
        target.insert(entry.key(), LoopPolarity::Unknown);
}

LoopPolarity scaled(LoopPolarity polarity, int factor)
{
    if (factor == 0 || polarity == LoopPolarity::Unknown)
        return LoopPolarity::Unknown;
    return factor < 0 ? flipped(polarity) : polarity;
}

int directNumericLiteralSign(const FormulaNode *node)
{
    if (!node)
        return 0;
    if (node->kind() == FormulaNodeKind::Number) {
        const double value = static_cast<const NumberNode *>(node)->value();
        return value > 0.0 ? 1 : value < 0.0 ? -1 : 0;
    }
    if (node->kind() == FormulaNodeKind::Unary) {
        const auto *unary = static_cast<const UnaryNode *>(node);
        const int operand = directNumericLiteralSign(unary->operand());
        return unary->op() == UnaryOperator::Negative ? -operand
            : unary->op() == UnaryOperator::Positive ? operand : 0;
    }
    return 0;
}

int numericLiteralSign(const Document &document, const FormulaNode *node)
{
    const int direct = directNumericLiteralSign(node);
    if (direct != 0 || !node || node->kind() != FormulaNodeKind::Reference)
        return direct;
    const auto *reference = static_cast<const ReferenceNode *>(node);
    const ModelElement *element = document.findByNameKey(reference->nameKey());
    if (!element || !document.isScalarLiteralVariable(element->id()))
        return 0;
    const std::optional<double> value = numericLiteralValue(element->formula());
    return value && *value > 0.0 ? 1 : value && *value < 0.0 ? -1 : 0;
}

bool numericLiteralOne(const FormulaNode *node)
{
    if (!node)
        return false;
    if (node->kind() == FormulaNodeKind::Number)
        return static_cast<const NumberNode *>(node)->value() == 1.0;
    if (node->kind() == FormulaNodeKind::Unary) {
        const auto *unary = static_cast<const UnaryNode *>(node);
        return unary->op() == UnaryOperator::Positive && numericLiteralOne(unary->operand());
    }
    return false;
}

PolarityMap inferProduct(const Document &document, const FormulaNode *leftNode, const FormulaNode *rightNode,
    PolarityMap left, PolarityMap right, bool division)
{
    PolarityMap result = left;
    const int rightLiteral = numericLiteralSign(document, rightNode);
    for (auto entry = result.begin(); entry != result.end(); ++entry) {
        entry.value() = right.contains(entry.key()) ? LoopPolarity::Unknown
            : scaled(entry.value(), rightLiteral);
    }
    const int leftLiteral = numericLiteralSign(document, leftNode);
    for (auto entry = right.constBegin(); entry != right.constEnd(); ++entry) {
        const LoopPolarity polarity = left.contains(entry.key()) ? LoopPolarity::Unknown
            : scaled(entry.value(), division ? -leftLiteral : leftLiteral);
        mergeEntry(result, entry.key(), polarity);
    }
    return result;
}

PolarityMap inferBinary(const Document &document, const BinaryNode *binary, PolarityMap left, PolarityMap right);
PolarityMap inferNode(const Document &document, const FormulaNode *node);

PolarityMap inferBinary(const Document &document, const BinaryNode *binary, PolarityMap left, PolarityMap right)
{
    switch (binary->op()) {
    case BinaryOperator::Add:
        mergeMap(left, right);
        return left;
    case BinaryOperator::Subtract:
        mergeMap(left, right, true);
        return left;
    case BinaryOperator::Multiply:
        return inferProduct(document, binary->left(), binary->right(), std::move(left), std::move(right), false);
    case BinaryOperator::Divide:
        return inferProduct(document, binary->left(), binary->right(), std::move(left), std::move(right), true);
    case BinaryOperator::Power: {
        if (right.isEmpty() && numericLiteralOne(binary->right()))
            return left;
        mergeUnknown(left, right);
        for (auto entry = left.begin(); entry != left.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return left;
    }
    default:
        mergeUnknown(left, right);
        for (auto entry = left.begin(); entry != left.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return left;
    }
}

PolarityMap inferCall(const Document &document, const CallNode *call)
{
    const FunctionSignature *signature = findFunctionSignature(call->nameKey());
    if (signature && signature->id == FunctionId::Power && call->argumentCount() == 2) {
        PolarityMap result = inferNode(document, call->argument(0));
        const PolarityMap exponent = inferNode(document, call->argument(1));
        if (exponent.isEmpty() && numericLiteralOne(call->argument(1)))
            return result;
        mergeUnknown(result, exponent);
        for (auto entry = result.begin(); entry != result.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return result;
    }
    bool allPositive = false;
    bool allNegative = false;
    bool firstPositive = false;
    if (signature) {
        switch (signature->id) {
        case FunctionId::Min:
        case FunctionId::Max:
        case FunctionId::Sum:
        case FunctionId::Mean:
        case FunctionId::Exp:
        case FunctionId::Ln:
        case FunctionId::Log10:
        case FunctionId::Sqrt:
        case FunctionId::Arctan:
        case FunctionId::Tanh:
            allPositive = true;
            break;
        case FunctionId::Arccos:
            allNegative = true;
            break;
        case FunctionId::Delay1:
        case FunctionId::Delay3:
        case FunctionId::DelayN:
        case FunctionId::DelayP:
        case FunctionId::Smooth:
        case FunctionId::Smooth3:
        case FunctionId::SmoothN:
            firstPositive = true;
            break;
        default:
            break;
        }
    }
    if (call->nameKey() == QStringLiteral("median"))
        allPositive = true;
    PolarityMap result;
    for (std::size_t position = 0; position < call->argumentCount(); ++position) {
        const PolarityMap argument = inferNode(document, call->argument(position));
        if (allPositive || (firstPositive && position == 0))
            mergeMap(result, argument);
        else if (allNegative)
            mergeMap(result, argument, true);
        else
            mergeUnknown(result, argument);
    }
    return result;
}

PolarityMap inferNode(const Document &document, const FormulaNode *node)
{
    if (!node)
        return {};
    switch (node->kind()) {
    case FormulaNodeKind::Reference: {
        const auto *reference = static_cast<const ReferenceNode *>(node);
        const ModelElement *element = document.findByNameKey(reference->nameKey());
        return element ? PolarityMap {{element->id(), LoopPolarity::Positive}} : PolarityMap {};
    }
    case FormulaNodeKind::Unary: {
        const auto *unary = static_cast<const UnaryNode *>(node);
        PolarityMap result = inferNode(document, unary->operand());
        if (unary->op() == UnaryOperator::Negative) {
            for (auto entry = result.begin(); entry != result.end(); ++entry)
                entry.value() = flipped(entry.value());
        } else if (unary->op() != UnaryOperator::Positive) {
            for (auto entry = result.begin(); entry != result.end(); ++entry)
                entry.value() = LoopPolarity::Unknown;
        }
        return result;
    }
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        return inferBinary(document, binary, inferNode(document, binary->left()), inferNode(document, binary->right()));
    }
    case FormulaNodeKind::Call:
        return inferCall(document, static_cast<const CallNode *>(node));
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        PolarityMap result = inferNode(document, conditional->condition());
        mergeUnknown(result, inferNode(document, conditional->thenExpression()));
        mergeUnknown(result, inferNode(document, conditional->elseExpression()));
        for (auto entry = result.begin(); entry != result.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return result;
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        PolarityMap result = inferNode(document, subscript->target());
        for (std::size_t position = 0; position < subscript->indexCount(); ++position)
            mergeUnknown(result, inferNode(document, subscript->index(position)));
        for (auto entry = result.begin(); entry != result.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return result;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        PolarityMap result = inferNode(document, range->begin());
        mergeUnknown(result, inferNode(document, range->end()));
        for (auto entry = result.begin(); entry != result.end(); ++entry)
            entry.value() = LoopPolarity::Unknown;
        return result;
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *array = static_cast<const ArrayLiteralNode *>(node);
        PolarityMap result;
        for (std::size_t position = 0; position < array->valueCount(); ++position)
            mergeUnknown(result, inferNode(document, array->value(position)));
        return result;
    }
    case FormulaNodeKind::Number:
    case FormulaNodeKind::Wildcard:
    case FormulaNodeKind::DimensionPosition:
    case FormulaNodeKind::StringLiteral:
        return {};
    }
    return {};
}

QSet<EntityId> reachableNodes(const CausalAdjacency &adjacency, EntityId start)
{
    QSet<EntityId> visited {start};
    QQueue<EntityId> pending;
    pending.enqueue(start);
    while (!pending.isEmpty()) {
        const EntityId current = pending.dequeue();
        for (EntityId next : adjacency.value(current)) {
            if (visited.contains(next))
                continue;
            visited.insert(next);
            pending.enqueue(next);
        }
    }
    return visited;
}

CausalGraph inducedGraph(const CausalGraph &graph, const QSet<EntityId> &nodes)
{
    CausalGraph result;
    for (const CausalGraphLink &link : graph.links) {
        if (!nodes.contains(link.source) || !nodes.contains(link.target))
            continue;
        result.links.push_back(link);
        result.upstream[link.target].push_back(link.source);
        result.downstream[link.source].push_back(link.target);
    }
    return result;
}

class JohnsonLoops
{
public:
    JohnsonLoops(const CausalGraph &graph, const QHash<EntityId, QHash<EntityId, LoopPolarity>> &polarities,
        EntityId selected, int resultLimit)
        : m_graph(graph)
        , m_polarities(polarities)
        , m_selected(selected)
        , m_resultLimit(resultLimit)
    {
        QSet<EntityId> nodes;
        for (auto entry = graph.downstream.constBegin(); entry != graph.downstream.constEnd(); ++entry) {
            nodes.insert(entry.key());
            for (EntityId target : entry.value())
                nodes.insert(target);
        }
        m_nodes = nodes.values().toVector();
        std::sort(m_nodes.begin(), m_nodes.end());
    }

    LoopAnalysisResult run()
    {
        m_remaining = QSet<EntityId>(m_nodes.constBegin(), m_nodes.constEnd());
        while (!m_stop) {
            const QVector<EntityId> component = nextComponent();
            if (component.isEmpty())
                break;
            m_component = QSet<EntityId>(component.constBegin(), component.constEnd());
            m_start = *std::min_element(component.constBegin(), component.constEnd());
            m_blocked.clear();
            m_blockedMap.clear();
            m_path.clear();
            circuit(m_start);
            m_remaining.remove(m_start);
        }
        return std::move(m_result);
    }

private:
    void strongConnect(EntityId node)
    {
        const int discovery = ++m_discoveryIndex;
        m_discovery.insert(node, discovery);
        m_lowLink.insert(node, discovery);
        m_tarjanStack.push_back(node);
        m_onStack.insert(node);
        for (EntityId next : m_graph.downstream.value(node)) {
            if (!m_remaining.contains(next))
                continue;
            if (!m_discovery.contains(next)) {
                strongConnect(next);
                m_lowLink[node] = qMin(m_lowLink.value(node), m_lowLink.value(next));
            } else if (m_onStack.contains(next)) {
                m_lowLink[node] = qMin(m_lowLink.value(node), m_discovery.value(next));
            }
        }
        if (m_lowLink.value(node) != m_discovery.value(node))
            return;
        QVector<EntityId> component;
        EntityId entry = 0;
        do {
            entry = m_tarjanStack.takeLast();
            m_onStack.remove(entry);
            component.push_back(entry);
        } while (entry != node);
        m_components.push_back(std::move(component));
    }

    QVector<EntityId> nextComponent()
    {
        m_discovery.clear();
        m_lowLink.clear();
        m_tarjanStack.clear();
        m_onStack.clear();
        m_components.clear();
        m_discoveryIndex = 0;
        for (EntityId node : m_nodes) {
            if (m_remaining.contains(node) && !m_discovery.contains(node))
                strongConnect(node);
        }
        QVector<EntityId> best;
        EntityId bestStart = 0;
        for (const QVector<EntityId> &component : m_components) {
            const EntityId start = *std::min_element(component.constBegin(), component.constEnd());
            const bool cyclic = component.size() > 1 || m_graph.downstream.value(start).contains(start);
            if (cyclic && (best.isEmpty() || start < bestStart)) {
                best = component;
                bestStart = start;
            }
        }
        return best;
    }

    bool circuit(EntityId current)
    {
        bool found = false;
        m_blocked.insert(current);
        m_path.push_back(current);
        const QVector<EntityId> neighbors = m_graph.downstream.value(current);
        for (EntityId next : neighbors) {
            if (!m_component.contains(next))
                continue;
            if (next == m_start) {
                found = true;
                recordLoop();
                if (m_stop)
                    break;
            } else if (!m_blocked.contains(next)) {
                if (circuit(next))
                    found = true;
                if (m_stop)
                    break;
            }
        }
        m_path.pop_back();
        m_blocked.remove(current);
        if (found) {
            unblock(current);
        } else {
            for (EntityId next : neighbors) {
                if (m_component.contains(next))
                    m_blockedMap[next].insert(current);
            }
        }
        return found;
    }

    void unblock(EntityId node)
    {
        QQueue<EntityId> pending;
        pending.enqueue(node);
        while (!pending.isEmpty()) {
            const EntityId current = pending.dequeue();
            const QSet<EntityId> blocked = m_blockedMap.take(current);
            for (EntityId entry : blocked) {
                if (!m_blocked.contains(entry))
                    continue;
                m_blocked.remove(entry);
                pending.enqueue(entry);
            }
        }
    }

    void recordLoop()
    {
        ++m_result.enumeratedLoops;
        if (m_selected != 0 && !m_path.contains(m_selected))
            return;
        ++m_matchingLoops;
        if (m_matchingLoops > m_resultLimit) {
            m_result.truncated = true;
            m_stop = true;
            return;
        }
        ModelLoop loop;
        loop.path = m_path;
        loop.polarity = LoopPolarity::Positive;
        for (int index = 0; index < m_path.size(); ++index) {
            const EntityId source = m_path[index];
            const EntityId target = m_path[(index + 1) % m_path.size()];
            const LoopPolarity polarity = m_polarities.value(source).value(target, LoopPolarity::Unknown);
            loop.links.push_back({source, target, polarity});
            if (polarity == LoopPolarity::Unknown)
                loop.polarity = LoopPolarity::Unknown;
            else if (loop.polarity != LoopPolarity::Unknown && polarity == LoopPolarity::Negative)
                loop.polarity = flipped(loop.polarity);
        }
        m_result.loops.push_back(std::move(loop));
    }

    const CausalGraph &m_graph;
    const QHash<EntityId, QHash<EntityId, LoopPolarity>> &m_polarities;
    EntityId m_selected;
    int m_resultLimit;
    QVector<EntityId> m_nodes;
    QSet<EntityId> m_remaining;
    QSet<EntityId> m_component;
    QHash<EntityId, int> m_discovery;
    QHash<EntityId, int> m_lowLink;
    QVector<EntityId> m_tarjanStack;
    QSet<EntityId> m_onStack;
    QVector<QVector<EntityId>> m_components;
    int m_discoveryIndex = 0;
    EntityId m_start = 0;
    QVector<EntityId> m_path;
    QSet<EntityId> m_blocked;
    QHash<EntityId, QSet<EntityId>> m_blockedMap;
    LoopAnalysisResult m_result;
    int m_matchingLoops = 0;
    bool m_stop = false;
};

} // namespace

QHash<EntityId, LoopPolarity> inferCausalPolarities(const Document &document, EntityId dependent)
{
    const auto *element = dynamic_cast<const ModelElement *>(document.find(dependent));
    if (!element || element->kind() == ElementKind::Stock)
        return {};
    PolarityMap result = inferNode(document, element->formula().root());
    const bool arrayTarget = !element->dimensions().isEmpty() || !element->elementEquations().empty();
    for (auto entry = result.begin(); entry != result.end(); ++entry) {
        const ModelElement *source = dynamic_cast<const ModelElement *>(document.find(entry.key()));
        if (arrayTarget || (source && !source->dimensions().isEmpty()))
            entry.value() = LoopPolarity::Unknown;
    }
    return result;
}

LoopAnalysisResult analyzeLoops(const Document &document, EntityId selected, int resultLimit,
    LoopAnalysisSource source, ViewId viewId)
{
    if (resultLimit <= 0 || (selected != 0 && !dynamic_cast<const ModelElement *>(document.find(selected)))
        || (source == LoopAnalysisSource::Sketch && viewId == 0))
        return {};
    CausalGraph graph = source == LoopAnalysisSource::Sketch
        ? buildSketchCausalGraph(document, viewId) : buildCausalGraph(document, analyzeDocument(document));
    if (selected != 0) {
        QSet<EntityId> relevant = reachableNodes(graph.downstream, selected);
        relevant.intersect(reachableNodes(graph.upstream, selected));
        graph = inducedGraph(graph, relevant);
    }
    QHash<EntityId, PolarityMap> dependentPolarities;
    QHash<EntityId, QHash<EntityId, LoopPolarity>> polarities;
    for (const CausalGraphLink &link : graph.links) {
        LoopPolarity polarity = LoopPolarity::Unknown;
        if (link.polarity == CausalLinkPolarity::Positive) {
            polarity = LoopPolarity::Positive;
        } else if (link.polarity == CausalLinkPolarity::Negative) {
            polarity = LoopPolarity::Negative;
        } else if (link.polarity == CausalLinkPolarity::Inferred) {
            if (!dependentPolarities.contains(link.target))
                dependentPolarities.insert(link.target, inferCausalPolarities(document, link.target));
            polarity = dependentPolarities.value(link.target).value(link.source, LoopPolarity::Unknown);
        }
        polarities[link.source].insert(link.target, polarity);
    }
    return JohnsonLoops(graph, polarities, selected, resultLimit).run();
}

} // namespace qds::core
