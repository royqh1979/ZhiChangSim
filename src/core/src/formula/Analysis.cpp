#include <core/formula/Analysis.h>

#include <core/formula/Function.h>
#include <core/Identifier.h>
#include <core/LoopAnalysis.h>

#include <QMap>

#include <algorithm>
#include <functional>
#include <utility>

namespace qds::core {
namespace {

struct MacroCall {
    MacroSignature signature;
    int argumentCount = 0;

    bool operator==(const MacroCall &other) const
    {
        return signature == other.signature && argumentCount == other.argumentCount;
    }
};

uint qHash(const MacroCall &call, uint seed = 0) noexcept
{
    return ::qHash(call.signature.nameKey, seed) ^ ::qHash(call.signature.parameterCount, seed)
        ^ ::qHash(call.signature.outputCount, seed) ^ ::qHash(call.argumentCount, seed);
}

struct MacroDependencies {
    QSet<EntityId> references;
    QSet<MacroCall> calls;
    QVector<QSet<EntityId>> defaultReferences;
    QVector<QSet<MacroCall>> defaultCalls;
};

struct ResolutionTarget {
    EntityId ownerId = 0;
    const Formula *formula = nullptr;
    QSet<QString> locals;
    QSet<EntityId> references;
    QSet<MacroCall> macroCalls;
};

bool isDimensionElement(const Document &document, const QString &nameKey)
{
    const int separator = nameKey.indexOf('.');
    if (separator < 0)
        return false;
    const Dimension *dimension = document.findDimensionByKey(nameKey.left(separator));
    return dimension && dimension->findElement(nameKey.mid(separator + 1));
}

} // namespace

class AnalysisBuilder
{
public:
    explicit AnalysisBuilder(const Document &document)
        : m_document(document)
    {
    }

    void addIssue(EntityId id, IssueSeverity severity, QString message, QString code, SourceSpan span,
        QString symbolName = {}, const Formula *formula = nullptr)
    {
        if (formula) {
            const auto mapped = formula->userSpan(span);
            span = mapped.value_or(SourceSpan {});
        }
        const auto *element = dynamic_cast<const ModelElement *>(m_document.find(id));
        m_issues.push_back({element ? element->nameKey() : QString(), severity, std::move(message),
            std::move(code), span, std::move(symbolName)});
    }

    void addStructuralUse(EntityId id)
    {
        m_structurallyUsed.insert(id);
    }

    void addReference(EntityId owner, EntityId dependency)
    {
        m_structurallyUsed.insert(dependency);
        auto &edges = m_dependencies.m_edges[dependency];
        if (std::find(edges.begin(), edges.end(), owner) == edges.end())
            edges.push_back(owner);
    }

    void addMacroCall(EntityId owner, const MacroCall &call)
    {
        m_macroCalls[owner].insert(call);
    }

    void setMacroDependencies(const MacroSignature &signature, MacroDependencies dependencies)
    {
        m_macroDependencies.insert(signature, std::move(dependencies));
    }

    void commit(EntityId owner, const ResolutionTarget &target);
    const DependencyGraph &dependencies() const { return m_dependencies; }
    const QSet<EntityId> &structurallyUsed() const { return m_structurallyUsed; }
    void resolveMacroDependencies();
    AnalysisReport finish();

private:
    void addDiagramConsistencyIssues();
    void collectMacroDependencies(const MacroCall &call, QSet<MacroCall> &visited, QSet<EntityId> &references) const;

    const Document &m_document;
    DependencyGraph m_dependencies;
    QSet<EntityId> m_structurallyUsed;
    QVector<ModelIssue> m_issues;
    QHash<EntityId, QSet<MacroCall>> m_macroCalls;
    QMap<MacroSignature, MacroDependencies> m_macroDependencies;
};

namespace {

void resolveNode(const Document &document, AnalysisBuilder &result, ResolutionTarget &target, const FormulaNode *node)
{
    if (!node)
        return;
    switch (node->kind()) {
    case FormulaNodeKind::Reference: {
        const auto *reference = static_cast<const ReferenceNode *>(node);
        if (target.locals.contains(reference->nameKey()))
            return;
        if (const FunctionSignature *signature = findFunctionSignature(reference->nameKey());
            signature && signature->minArguments == 0 && signature->maxArguments == 0)
            return;
        if (document.findDimensionByKey(reference->nameKey()) || isDimensionElement(document, reference->nameKey()))
            return;
        if (const ModelElement *model = document.model().findByNameKey(reference->nameKey())) {
            target.references.insert(model->id());
        } else {
            result.addIssue(target.ownerId, IssueSeverity::Error, "Undefined variable: " + reference->nameKey(),
                "undefined-variable", reference->span(), {}, target.formula);
        }
        return;
    }
    case FormulaNodeKind::Unary:
        resolveNode(document, result, target, static_cast<const UnaryNode *>(node)->operand());
        return;
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        resolveNode(document, result, target, binary->left());
        resolveNode(document, result, target, binary->right());
        return;
    }
    case FormulaNodeKind::Call: {
        const auto *call = static_cast<const CallNode *>(node);
        const FunctionSignature *signature = findFunctionSignature(call->nameKey());
        if (signature) {
            if (call->argumentCount() < signature->minArguments || call->argumentCount() > signature->maxArguments) {
                result.addIssue(target.ownerId, IssueSeverity::Error,
                    "Invalid argument count for function: " + call->nameKey(), "invalid-arity", call->span(),
                    call->nameKey(), target.formula);
            }
            if (call->outputCount() != signature->outputCount) {
                result.addIssue(target.ownerId, IssueSeverity::Error,
                    "Invalid output count for function: " + call->nameKey(), "invalid-output-count", call->span(),
                    call->nameKey(), target.formula);
            }
        } else if (const MacroDefinition *macro = document.findMacroByNameKey(call->nameKey(), call->argumentCount(), 1 + int(call->outputCount()))) {
            target.macroCalls.insert({macro->signature(), int(call->argumentCount())});
        } else if (const ModelElement *model = document.model().findByNameKey(call->nameKey())) {
            target.references.insert(model->id());
        } else {
            result.addIssue(target.ownerId, IssueSeverity::Error, "Unknown function: " + call->nameKey(),
                "unknown-function", call->span(), call->nameKey(), target.formula);
        }
        for (int position = 0; position < call->argumentCount(); ++position) {
            if (signature && isExternalDataFunction(signature->id)
                && call->argument(position)->kind() == FormulaNodeKind::StringLiteral)
                continue;
            resolveNode(document, result, target, call->argument(position));
        }
        for (std::size_t position = 0; position < call->outputCount(); ++position) {
            const FormulaNode *output = call->output(position);
            if (output->kind() != FormulaNodeKind::Reference) {
                result.addIssue(target.ownerId, IssueSeverity::Error, "Output argument must be an assignable reference",
                    "invalid-output-target", output->span(), {}, target.formula);
                continue;
            }
            const auto *reference = static_cast<const ReferenceNode *>(output);
            if (!target.locals.contains(reference->nameKey()) && !document.findByNameKey(reference->nameKey())) {
                result.addIssue(target.ownerId, IssueSeverity::Error,
                    "Unknown output argument: " + reference->nameKey(), "invalid-output-target", reference->span(),
                    {}, target.formula);
            }
        }
        return;
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        resolveNode(document, result, target, conditional->condition());
        resolveNode(document, result, target, conditional->thenExpression());
        resolveNode(document, result, target, conditional->elseExpression());
        return;
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        resolveNode(document, result, target, subscript->target());
        const auto *reference = subscript->target()->kind() == FormulaNodeKind::Reference
            ? static_cast<const ReferenceNode *>(subscript->target()) : nullptr;
        const ModelElement *targetElement = reference ? document.model().findByNameKey(reference->nameKey()) : nullptr;
        for (int position = 0; position < subscript->indexCount(); ++position) {
            const FormulaNode *index = subscript->index(position);
            const auto *name = index->kind() == FormulaNodeKind::Reference
                ? static_cast<const ReferenceNode *>(index) : nullptr;
            if (name && targetElement && position < targetElement->dimensions().size()
                && !target.locals.contains(name->nameKey())) {
                const Dimension *dimension = document.findDimensionByKey(targetElement->dimensions()[position]);
                if (dimension && (name->nameKey() == dimension->nameKey || dimension->findElement(name->nameKey())))
                    continue;
            }
            resolveNode(document, result, target, index);
        }
        return;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        resolveNode(document, result, target, range->begin());
        resolveNode(document, result, target, range->end());
        return;
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (int position = 0; position < literal->valueCount(); ++position)
            resolveNode(document, result, target, literal->value(position));
        return;
    }
    case FormulaNodeKind::StringLiteral:
        result.addIssue(target.ownerId, IssueSeverity::Error, "String literal is only valid in external Data arguments",
            "invalid-string-literal", node->span(), {}, target.formula);
        return;
    case FormulaNodeKind::Number:
    case FormulaNodeKind::Wildcard:
    case FormulaNodeKind::DimensionPosition:
        return;
    }
}

ResolutionTarget resolveFormula(const Document &document, AnalysisBuilder &result, EntityId ownerId,
    const Formula &formula, const QSet<QString> &locals = {})
{
    for (const FormulaIssue &issue : formula.issues())
        result.addIssue(ownerId, IssueSeverity::Error, issue.message, "parse", issue.span);
    ResolutionTarget target;
    target.ownerId = ownerId;
    target.formula = &formula;
    target.locals = locals;
    resolveNode(document, result, target, formula.root());
    return target;
}

void commitTarget(AnalysisBuilder &result, EntityId owner, const ResolutionTarget &target)
{
    for (EntityId reference : target.references)
        result.addReference(owner, reference);
    for (const MacroCall &call : target.macroCalls)
        result.addMacroCall(owner, call);
}

void visitDependencyCycle(EntityId id, const Document &document, AnalysisBuilder &result,
    QHash<EntityId, int> &state, QSet<EntityId> &reported)
{
    const auto *model = dynamic_cast<const ModelElement *>(document.find(id));
    if (model && !model->dimensions().isEmpty()) {
        state[id] = 2;
        return;
    }
    state[id] = 1;
    const auto &edges = result.dependencies().edges();
    const auto found = edges.constFind(id);
    if (found != edges.constEnd()) {
        for (EntityId next : found.value()) {
            if (state[next] == 1) {
                if (!reported.contains(next)) {
                    reported.insert(next);
                    result.addIssue(next, IssueSeverity::Error, "Algebraic dependency cycle", "algebraic-cycle", {});
                }
            } else if (state[next] == 0) {
                visitDependencyCycle(next, document, result, state, reported);
            }
        }
    }
    state[id] = 2;
}

bool hasFormula(const ModelElement &element)
{
    const QString equation = element.kind() == ElementKind::Stock
        ? static_cast<const Stock &>(element).initialEquation() : element.equation();
    if (!equation.trimmed().isEmpty())
        return true;
    const auto &entries = element.elementEquations();
    return std::any_of(entries.begin(), entries.end(), [](const ArrayElementFormula &entry) {
        return !entry.equation().trimmed().isEmpty();
    });
}

int severityRank(IssueSeverity severity)
{
    if (severity == IssueSeverity::Error)
        return 0;
    if (severity == IssueSeverity::Warning)
        return 1;
    return 2;
}

void reportCycles(const Document &document, AnalysisBuilder &result)
{
    QHash<EntityId, int> state;
    QSet<EntityId> reported;
    for (const ModelElement &element : document.model().elements()) {
        if (state[element.id()] == 0)
            visitDependencyCycle(element.id(), document, result, state, reported);
    }
}

} // namespace

void AnalysisBuilder::commit(EntityId owner, const ResolutionTarget &target)
{
    commitTarget(*this, owner, target);
}

void AnalysisBuilder::collectMacroDependencies(const MacroCall &call, QSet<MacroCall> &visited,
    QSet<EntityId> &references) const
{
    if (visited.contains(call))
        return;
    visited.insert(call);
    const auto found = m_macroDependencies.constFind(call.signature);
    if (found == m_macroDependencies.constEnd())
        return;
    const MacroDependencies &macro = found.value();
    references.unite(macro.references);
    for (const MacroCall &nested : macro.calls)
        collectMacroDependencies(nested, visited, references);
    for (int index = call.argumentCount; index < macro.defaultReferences.size(); ++index) {
        references.unite(macro.defaultReferences[index]);
        for (const MacroCall &nested : macro.defaultCalls[index])
            collectMacroDependencies(nested, visited, references);
    }
}

void AnalysisBuilder::resolveMacroDependencies()
{
    for (auto owner = m_macroCalls.constBegin(); owner != m_macroCalls.constEnd(); ++owner) {
        for (const MacroCall &call : owner.value()) {
            QSet<MacroCall> visited;
            QSet<EntityId> references;
            collectMacroDependencies(call, visited, references);
            for (EntityId reference : references)
                addReference(owner.key(), reference);
        }
    }
}

void AnalysisBuilder::addDiagramConsistencyIssues()
{
    QSet<QPair<EntityId, EntityId>> connectors;
    for (const ViewElement &element : m_document.diagram().elements()) {
        if (element.kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        const auto *source = dynamic_cast<const ModelElement *>(m_document.find(connector.from()));
        const auto *target = dynamic_cast<const ModelElement *>(m_document.find(connector.to()));
        if (!source || !target || !hasFormula(*target))
            continue;
        connectors.insert({source->id(), target->id()});
    }

    QHash<EntityId, QSet<EntityId>> references;
    for (auto edge = m_dependencies.m_edges.constBegin(); edge != m_dependencies.m_edges.constEnd(); ++edge) {
        for (EntityId dependent : edge.value())
            references[dependent].insert(edge.key());
    }
    QSet<QPair<EntityId, EntityId>> reportedWarnings;
    QSet<QPair<EntityId, EntityId>> reportedPolarityMismatches;
    QHash<EntityId, QHash<EntityId, LoopPolarity>> polarities;
    for (const ViewElement &element : m_document.diagram().elements()) {
        if (element.kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        const auto *source = dynamic_cast<const ModelElement *>(m_document.find(connector.from()));
        const auto *target = dynamic_cast<const ModelElement *>(m_document.find(connector.to()));
        if (!source || !target || !hasFormula(*target))
            continue;
        if (!references[target->id()].contains(source->id()) && !reportedWarnings.contains({source->id(), target->id()})) {
            reportedWarnings.insert({source->id(), target->id()});
            addIssue(target->id(), IssueSeverity::Warning,
                QStringLiteral("Connector from %1 to %2 is not referenced by the target equation")
                    .arg(source->displayName(), target->displayName()),
                QStringLiteral("connector-not-in-equation"), {});
        }
        if (connector.polarity() == ConnectorPolarity::None || reportedPolarityMismatches.contains({source->id(), target->id()}))
            continue;
        if (!polarities.contains(target->id()))
            polarities.insert(target->id(), inferCausalPolarities(m_document, target->id()));
        const LoopPolarity declared = connector.polarity() == ConnectorPolarity::Positive
            ? LoopPolarity::Positive : LoopPolarity::Negative;
        const LoopPolarity inferred = polarities.value(target->id()).value(source->id(), LoopPolarity::Unknown);
        if (inferred == LoopPolarity::Unknown || inferred == declared)
            continue;
        reportedPolarityMismatches.insert({source->id(), target->id()});
        const QString declaredName = declared == LoopPolarity::Positive ? QStringLiteral("positive") : QStringLiteral("negative");
        const QString inferredName = inferred == LoopPolarity::Positive ? QStringLiteral("positive") : QStringLiteral("negative");
        addIssue(target->id(), IssueSeverity::Warning,
            QStringLiteral("Connector from %1 to %2 declares %3 polarity but the equation infers %4 polarity")
                .arg(source->displayName(), target->displayName(), declaredName, inferredName),
            QStringLiteral("connector-polarity-mismatch"), {});
    }
    for (const ModelElement &target : m_document.model().elements()) {
        if (!hasFormula(target))
            continue;
        for (EntityId sourceId : references[target.id()]) {
            if (connectors.contains({sourceId, target.id()}))
                continue;
            const auto *source = dynamic_cast<const ModelElement *>(m_document.find(sourceId));
            if (!source)
                continue;
            addIssue(target.id(), IssueSeverity::Note,
                QStringLiteral("Equation reference from %1 to %2 has no connector")
                    .arg(source->displayName(), target.displayName()),
                QStringLiteral("equation-reference-not-connected"), {});
        }
    }
}

AnalysisReport AnalysisBuilder::finish()
{
    resolveMacroDependencies();
    addDiagramConsistencyIssues();
    std::sort(m_issues.begin(), m_issues.end(), [](const ModelIssue &left, const ModelIssue &right) {
        if (left.severity != right.severity)
            return severityRank(left.severity) < severityRank(right.severity);
        if (left.elementNameKey != right.elementNameKey)
            return left.elementNameKey < right.elementNameKey;
        if (left.code != right.code)
            return left.code < right.code;
        if (left.span.begin != right.span.begin)
            return left.span.begin < right.span.begin;
        if (left.span.end != right.span.end)
            return left.span.end < right.span.end;
        return left.message < right.message;
    });
    return AnalysisReport(std::move(m_dependencies), std::move(m_structurallyUsed), std::move(m_issues));
}

QSet<EntityId> AnalysisReport::references(EntityId dependent) const
{
    QSet<EntityId> result;
    const auto &edges = dependencies().edges();
    for (auto edge = edges.constBegin(); edge != edges.constEnd(); ++edge) {
        if (edge.value().contains(dependent))
            result.insert(edge.key());
    }
    return result;
}

AnalysisReport analyzeDocument(const Document &document)
{
    AnalysisBuilder result(document);
    for (const MacroDefinition &definition : document.macros()) {
        QSet<QString> locals;
        for (const MacroParameter &parameter : definition.parameters())
            locals.insert(parameter.nameKey());
        for (const MacroEquation &equation : definition.equations())
            locals.insert(equation.nameKey());
        MacroDependencies dependencies;
        for (const MacroEquation &equation : definition.equations()) {
            const ResolutionTarget body = resolveFormula(document, result, 0, equation.formula(), locals);
            dependencies.references.unite(body.references);
            dependencies.calls.unite(body.macroCalls);
        }
        if (!macroExecutionOrder(definition).acyclic) {
            result.addIssue(0, IssueSeverity::Error, "Macro contains an algebraic dependency cycle: " + definition.displayName(),
                "macro-algebraic-cycle", {});
        }
        for (int index = 0; index < definition.parameters().size(); ++index) {
            QSet<QString> defaultLocals;
            for (int previous = 0; previous < index; ++previous)
                defaultLocals.insert(definition.parameters()[previous].nameKey());
            const ResolutionTarget value = resolveFormula(document, result, 0,
                definition.parameters()[index].defaultFormula(), defaultLocals);
            dependencies.defaultReferences.push_back(value.references);
            dependencies.defaultCalls.push_back(value.macroCalls);
        }
        result.setMacroDependencies(definition.signature(), std::move(dependencies));
    }
    for (const ViewElement &element : document.diagram().elements()) {
        if (element.kind() == ElementKind::Connector) {
            const Connector &connector = static_cast<const Connector &>(element);
            result.addStructuralUse(connector.from());
            result.addStructuralUse(connector.to());
        }
    }
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Flow) {
            const Flow &flow = static_cast<const Flow &>(element);
            result.addStructuralUse(flow.endpoints().from);
            result.addStructuralUse(flow.endpoints().to);
            result.addStructuralUse(flow.id());
        }
        const Formula &formula = element.kind() == ElementKind::Stock
            ? static_cast<const Stock &>(element).initialFormula() : element.formula();
        result.commit(element.id(), resolveFormula(document, result, element.id(), formula));
        for (const ArrayElementFormula &entry : element.elementEquations())
            result.commit(element.id(), resolveFormula(document, result, element.id(), entry.formula()));
        if (!element.elementEquations().empty()) {
            std::size_t expected = 1;
            for (const QString &name : element.dimensions())
                expected *= document.findDimensionByKey(name)->elements.size();
            if (element.elementEquations().size() != expected) {
                result.addIssue(element.id(), IssueSeverity::Error, "Array element equations are incomplete",
                    "incomplete-array-elements", {});
            }
        }
    }
    for (const ModelElement &element : document.model().elements()) {
        if (!result.structurallyUsed().contains(element.id()))
            result.addIssue(element.id(), IssueSeverity::Warning, "Variable is not connected or referenced", "unused-variable", {});
    }
    reportCycles(document, result);
    return result.finish();
}

} // namespace qds::core
