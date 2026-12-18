#include "../DataCompiler.h"
#include <core/simulation/Simulation.h>

#include "../ExpandedFormulaOptimizer.h"
#include "DependencyAnalysis.h"
#include "SimulationPlans.h"
#include "FindZeroSolver.h"
#include "../formula/Depreciation.h"
#include "../formula/Irr.h"

#include "../../../tests/profile/DelayTimer.h"
#include "../../../tests/profile/AdvanceTimer.h"
#include "../../../tests/profile/SimultaneousProfile.h"
#include "../../../tests/profile/FindZeroProfile.h"
#include "../../../tests/profile/DepreciationProfile.h"
#include "../../../tests/profile/IrrProfile.h"
#include "../../../tests/profile/CheckpointProfile.h"
#include "../../../tests/profile/AssertionProfile.h"

#include <core/formula/Analysis.h>
#include <core/formula/Function.h>

#include <QCoreApplication>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#ifdef QDS_PROFILE_SIMULATION_TIMING
#include <array>
#include <x86intrin.h>
#endif

namespace qds::core {

#ifdef QDS_PROFILE_SIMULATION_TIMING
std::array<quint64, static_cast<std::size_t>(SimulationProfilePhase::Count)> simulationTimes {};

void resetSimulationProfileTimes()
{
    simulationTimes.fill(0);
}

QVector<quint64> simulationProfileTimes()
{
    return QVector<quint64>(simulationTimes.begin(), simulationTimes.end());
}

class SimulationProfileTimer
{
public:
    explicit SimulationProfileTimer(SimulationProfilePhase phase)
        : m_phase(phase)
        , m_start(__rdtsc())
    {
    }

    ~SimulationProfileTimer()
    {
        simulationTimes[static_cast<std::size_t>(m_phase)] += __rdtsc() - m_start;
    }

private:
    SimulationProfilePhase m_phase;
    quint64 m_start;
};
#endif

namespace {

void addIssue(SimulationCompileResult &result, const QString &elementNameKey, const QString &message,
    const QString &code, SourceSpan span = {})
{
    result.issues.push_back({elementNameKey, IssueSeverity::Error, message, code, span});
}

void appendFormulaIssues(SimulationCompileResult &result, const QString &owner, const Formula &formula)
{
    for (const FormulaIssue &issue : formula.issues())
        addIssue(result, owner, issue.message, "parse", issue.span);
}

SimulationIssue userModelIssue(const ExpandedModel &model, SimulationIssue issue, const Formula *formula = nullptr)
{
    if (issue.span != SourceSpan {}) {
        if (!formula) {
            const ExpandedVariable *element = model.find(issue.entityId);
            if (element)
                formula = element->kind() == ElementKind::Stock ? &element->initialFormula() : &element->formula();
        }
        issue.span = formula ? formula->userSpan(issue.span).value_or(SourceSpan {}) : SourceSpan {};
    }
    return issue;
}

QString elementName(const ExpandedModel &model, EntityId id)
{
    const ExpandedVariable *element = model.find(id);
    return element ? element->nameKey() : QString();
}

ModelIssue publicModelIssue(const ExpandedModel &model, const SimulationIssue &issue)
{
    const ExpandedVariable *element = model.find(issue.entityId);
    return {element ? element->nameKey() : QString(), issue.severity, issue.message, issue.code, issue.span,
        issue.symbolName};
}

bool genericDelayFunction(FunctionId id)
{
    return id == FunctionId::DelayN || id == FunctionId::SmoothN;
}

bool genericDelayName(const QString &nameKey)
{
    const FunctionSignature *signature = findFunctionSignature(nameKey);
    return signature && genericDelayFunction(signature->id);
}

bool hasCallNamed(const FormulaNode *node, const QString &nameKey)
{
    if (!node)
        return false;
    switch (node->kind()) {
    case FormulaNodeKind::Call: {
        const auto *call = static_cast<const CallNode *>(node);
        if (call->nameKey() == nameKey)
            return true;
        for (std::size_t index = 0; index < call->argumentCount(); ++index) {
            if (hasCallNamed(call->argument(index), nameKey))
                return true;
        }
        return false;
    }
    case FormulaNodeKind::Unary:
        return hasCallNamed(static_cast<const UnaryNode *>(node)->operand(), nameKey);
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        return hasCallNamed(binary->left(), nameKey) || hasCallNamed(binary->right(), nameKey);
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        return hasCallNamed(conditional->condition(), nameKey)
            || hasCallNamed(conditional->thenExpression(), nameKey)
            || hasCallNamed(conditional->elseExpression(), nameKey);
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        if (hasCallNamed(subscript->target(), nameKey))
            return true;
        for (std::size_t index = 0; index < subscript->indexCount(); ++index) {
            if (hasCallNamed(subscript->index(index), nameKey))
                return true;
        }
        return false;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        return hasCallNamed(range->begin(), nameKey) || hasCallNamed(range->end(), nameKey);
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (std::size_t index = 0; index < literal->valueCount(); ++index) {
            if (hasCallNamed(literal->value(index), nameKey))
                return true;
        }
        return false;
    }
    case FormulaNodeKind::Number:
    case FormulaNodeKind::StringLiteral:
    case FormulaNodeKind::Reference:
    case FormulaNodeKind::Wildcard:
    case FormulaNodeKind::DimensionPosition:
        return false;
    }
    return false;
}

void collectOutputProducers(const ExpandedModel &model, const FormulaNode *node, EntityId owner,
    QHash<EntityId, EntityId> &producers, SimulationCompileResult &result)
{
    if (!node)
        return;
    if (node->kind() == FormulaNodeKind::Call) {
        const auto *call = static_cast<const CallNode *>(node);
        for (std::size_t index = 0; index < call->outputCount(); ++index) {
            const FormulaNode *output = call->output(index);
            if (output->kind() != FormulaNodeKind::Reference)
                continue;
            const auto *reference = static_cast<const ReferenceNode *>(output);
            const ExpandedVariable *target = model.findByName(reference->nameKey());
            if (!target)
                continue;
            const auto existing = producers.constFind(target->id());
            if (existing != producers.constEnd() && existing.value() != owner) {
                addIssue(result, target->nameKey(), "Output variable has multiple producers",
                    "duplicate-output-producer", reference->span());
                continue;
            }
            producers.insert(target->id(), owner);
        }
        for (std::size_t index = 0; index < call->argumentCount(); ++index)
            collectOutputProducers(model, call->argument(index), owner, producers, result);
        return;
    }
    switch (node->kind()) {
    case FormulaNodeKind::Unary:
        collectOutputProducers(model, static_cast<const UnaryNode *>(node)->operand(), owner, producers, result);
        return;
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        collectOutputProducers(model, binary->left(), owner, producers, result);
        collectOutputProducers(model, binary->right(), owner, producers, result);
        return;
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        collectOutputProducers(model, conditional->condition(), owner, producers, result);
        collectOutputProducers(model, conditional->thenExpression(), owner, producers, result);
        collectOutputProducers(model, conditional->elseExpression(), owner, producers, result);
        return;
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        collectOutputProducers(model, subscript->target(), owner, producers, result);
        for (std::size_t index = 0; index < subscript->indexCount(); ++index)
            collectOutputProducers(model, subscript->index(index), owner, producers, result);
        return;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        collectOutputProducers(model, range->begin(), owner, producers, result);
        collectOutputProducers(model, range->end(), owner, producers, result);
        return;
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (std::size_t index = 0; index < literal->valueCount(); ++index)
            collectOutputProducers(model, literal->value(index), owner, producers, result);
        return;
    }
    default:
        return;
    }
}

bool hasNestedOutputTarget(const FormulaNode *node, const QString &nameKey)
{
    if (!node)
        return false;
    if (node->kind() == FormulaNodeKind::Call) {
        const auto *call = static_cast<const CallNode *>(node);
        for (std::size_t index = 0; index < call->outputCount(); ++index) {
            const FormulaNode *output = call->output(index);
            if (output->kind() == FormulaNodeKind::Reference
                && static_cast<const ReferenceNode *>(output)->nameKey() == nameKey)
                return true;
        }
        for (std::size_t index = 0; index < call->argumentCount(); ++index) {
            if (hasNestedOutputTarget(call->argument(index), nameKey))
                return true;
        }
        return false;
    }
    switch (node->kind()) {
    case FormulaNodeKind::Unary:
        return hasNestedOutputTarget(static_cast<const UnaryNode *>(node)->operand(), nameKey);
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        return hasNestedOutputTarget(binary->left(), nameKey) || hasNestedOutputTarget(binary->right(), nameKey);
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        return hasNestedOutputTarget(conditional->condition(), nameKey)
            || hasNestedOutputTarget(conditional->thenExpression(), nameKey)
            || hasNestedOutputTarget(conditional->elseExpression(), nameKey);
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        if (hasNestedOutputTarget(subscript->target(), nameKey))
            return true;
        for (std::size_t index = 0; index < subscript->indexCount(); ++index) {
            if (hasNestedOutputTarget(subscript->index(index), nameKey))
                return true;
        }
        return false;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        return hasNestedOutputTarget(range->begin(), nameKey) || hasNestedOutputTarget(range->end(), nameKey);
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (std::size_t index = 0; index < literal->valueCount(); ++index) {
            if (hasNestedOutputTarget(literal->value(index), nameKey))
                return true;
        }
        return false;
    }
    default:
        return false;
    }
}

bool hasGenericDelay(const FormulaNode *node)
{
    return hasCallNamed(node, QStringLiteral("delayn")) || hasCallNamed(node, QStringLiteral("smthn"));
}

bool supportedCall(const CallNode &call)
{
    const FunctionSignature *signature = findFunctionSignature(call.nameKey());
    return !signature || signature->simulationSupported;
}

template <typename Visitor>
void visitFormula(const FormulaNode *node, Visitor visitor)
{
    if (!node)
        return;
    visitor(node);
    switch (node->kind()) {
    case FormulaNodeKind::Unary:
        visitFormula(static_cast<const UnaryNode *>(node)->operand(), visitor);
        return;
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        visitFormula(binary->left(), visitor);
        visitFormula(binary->right(), visitor);
        return;
    }
    case FormulaNodeKind::Call: {
        const auto *call = static_cast<const CallNode *>(node);
        for (std::size_t index = 0; index < call->argumentCount(); ++index)
            visitFormula(call->argument(index), visitor);
        for (std::size_t index = 0; index < call->outputCount(); ++index)
            visitFormula(call->output(index), visitor);
        return;
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        visitFormula(conditional->condition(), visitor);
        visitFormula(conditional->thenExpression(), visitor);
        visitFormula(conditional->elseExpression(), visitor);
        return;
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        visitFormula(subscript->target(), visitor);
        for (std::size_t index = 0; index < subscript->indexCount(); ++index)
            visitFormula(subscript->index(index), visitor);
        return;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        visitFormula(range->begin(), visitor);
        visitFormula(range->end(), visitor);
        return;
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (std::size_t index = 0; index < literal->valueCount(); ++index)
            visitFormula(literal->value(index), visitor);
        return;
    }
    case FormulaNodeKind::Number:
    case FormulaNodeKind::StringLiteral:
    case FormulaNodeKind::Reference:
    case FormulaNodeKind::Wildcard:
    case FormulaNodeKind::DimensionPosition:
        return;
    }
}

bool randomFunction(FunctionId id)
{
    return id == FunctionId::Exprnd || id == FunctionId::Lognormal || id == FunctionId::Normal
        || id == FunctionId::Poisson || id == FunctionId::Random;
}

bool assertionRandomFunction(FunctionId id)
{
    switch (id) {
    case FunctionId::Exprnd:
    case FunctionId::Lognormal:
    case FunctionId::Normal:
    case FunctionId::Poisson:
    case FunctionId::Random:
    case FunctionId::Random01:
    case FunctionId::RandomExponential:
    case FunctionId::RandomGamma:
    case FunctionId::RandomUniform:
    case FunctionId::RandomWeibull:
    case FunctionId::RandomBinomial:
    case FunctionId::RandomNegativeBinomial:
    case FunctionId::RandomNormal:
    case FunctionId::RandomPoisson:
    case FunctionId::RandomBeta:
    case FunctionId::RandomTriangular:
    case FunctionId::RandomLookup:
    case FunctionId::RandomFrequency:
    case FunctionId::RandomEcdf:
    case FunctionId::RandomPiecewisePdf:
        return true;
    default:
        return false;
    }
}

bool validAssertionContent(const FormulaNode *root, const QString &owner, SimulationCompileResult &result)
{
    bool valid = true;
    visitFormula(root, [&](const FormulaNode *current) {
        if (current->kind() == FormulaNodeKind::Reference
            && static_cast<const ReferenceNode *>(current)->nameKey() == QStringLiteral("self")) {
            addIssue(result, owner, QCoreApplication::translate("Simulation", "Assertions cannot use stateful or random expressions"), "impure-assertion",
                current->span());
            valid = false;
            return;
        }
        if (current->kind() != FormulaNodeKind::Call)
            return;
        const CallNode &call = static_cast<const CallNode &>(*current);
        const FunctionSignature *signature = findFunctionSignature(call.nameKey());
        if (call.outputCount() == 0 && (!signature || (signature->stateKind == FunctionStateKind::None
                && !assertionRandomFunction(signature->id) && !isExternalDataFunction(signature->id)))) {
            return;
        }
        addIssue(result, owner, QCoreApplication::translate("Simulation", "Assertions cannot use stateful, random, external or output expressions"),
            "impure-assertion", current->span());
        valid = false;
    });
    return valid;
}

bool validSimultaneousContent(const FormulaNode *root, const QString &owner, SimulationCompileResult &result)
{
    bool valid = true;
    visitFormula(root, [&](const FormulaNode *current) {
        if (current->kind() != FormulaNodeKind::Call)
            return;
        const CallNode &call = static_cast<const CallNode &>(*current);
        const FunctionSignature *signature = findFunctionSignature(call.nameKey());
        if (signature && signature->id == FunctionId::Simultaneous && current != root) {
            addIssue(result, owner, "Nested SIMULTANEOUS calls are not supported", "nested-simultaneous", current->span());
            valid = false;
            return;
        }
        if (!signature || (signature->id != FunctionId::Simultaneous && signature->stateKind == FunctionStateKind::None
                && !randomFunction(signature->id) && !isExternalDataFunction(signature->id)
                && call.outputCount() == 0))
            return;
        if (signature && signature->id == FunctionId::Simultaneous && current == root)
            return;
        addIssue(result, owner, "Random, stateful, external or output calls cannot be iterated by SIMULTANEOUS",
            "unsafe-simultaneous-content", current->span());
        valid = false;
    });
    return valid;
}

bool validFindZeroContent(const FormulaNode *root, const QString &owner, SimulationCompileResult &result)
{
    bool valid = true;
    visitFormula(root, [&](const FormulaNode *current) {
        if (current->kind() != FormulaNodeKind::Call)
            return;
        const CallNode &call = static_cast<const CallNode &>(*current);
        const FunctionSignature *signature = findFunctionSignature(call.nameKey());
        if (signature && signature->id == FunctionId::FindZero && current != root) {
            addIssue(result, owner, "Nested FIND ZERO calls are not supported", "nested-find-zero", current->span());
            valid = false;
            return;
        }
        if (!signature || (signature->id != FunctionId::FindZero && signature->stateKind == FunctionStateKind::None
                && !randomFunction(signature->id) && !isExternalDataFunction(signature->id)
                && call.outputCount() == 0))
            return;
        if (signature && signature->id == FunctionId::FindZero && current == root)
            return;
        addIssue(result, owner, "Random, stateful, external or output calls cannot be iterated by FIND ZERO",
            "unsafe-find-zero-content", current->span());
        valid = false;
    });
    return valid;
}

QSet<QString> formulaDependencies(const FormulaNode *node)
{
    QSet<QString> result;
    visitFormula(node, [&result](const FormulaNode *current) {
        if (current->kind() == FormulaNodeKind::Reference)
            result.insert(static_cast<const ReferenceNode *>(current)->nameKey());
    });
    return result;
}

bool checkConditionalDependencies(const FormulaNode *node, const QString &owner, SimulationCompileResult &result)
{
    bool valid = true;
    visitFormula(node, [&](const FormulaNode *current) {
        if (current->kind() != FormulaNodeKind::Conditional)
            return;
        const auto *conditional = static_cast<const ConditionalNode *>(current);
        if (formulaDependencies(conditional->thenExpression()) != formulaDependencies(conditional->elseExpression())) {
            addIssue(result, owner, "IF branches with different dependencies are not supported",
                "unsupported-conditional-dependencies", conditional->span());
            valid = false;
        }
    });
    return valid;
}

bool checkStatefulPlacement(const Formula &formula, const QString &owner, SimulationCompileResult &result)
{
    const FormulaNode *root = formula.root();
    if (!root)
        return true;
    const auto *call = root->kind() == FormulaNodeKind::Call ? static_cast<const CallNode *>(root) : nullptr;
    if (hasCallNamed(root, QStringLiteral("simultaneous")) && (!call || call->nameKey() != "simultaneous")) {
        addIssue(result, owner, "SIMULTANEOUS must be the whole equation", "invalid-simultaneous-placement", root->span());
        return false;
    }
    if (hasCallNamed(root, QStringLiteral("find_zero")) && (!call || call->nameKey() != "find_zero")) {
        addIssue(result, owner, "FIND ZERO must be the whole equation", "invalid-find-zero-placement", root->span());
        return false;
    }
    if ((hasCallNamed(root, QStringLiteral("depreciate_by_schedule"))
            || hasCallNamed(root, QStringLiteral("depreciate_straightline")))
        && (!call || (call->nameKey() != "depreciate_by_schedule"
            && call->nameKey() != "depreciate_straightline"))) {
        addIssue(result, owner, "DEPRECIATE must be the whole equation", "invalid-depreciation-placement", root->span());
        return false;
    }
    if (hasCallNamed(root, QStringLiteral("internal_rate_of_return"))
        && (!call || call->nameKey() != "internal_rate_of_return")) {
        addIssue(result, owner, "INTERNAL RATE OF RETURN must be the whole equation", "invalid-irr-placement", root->span());
        return false;
    }
    if (hasGenericDelay(root)) {
        if (!call || !genericDelayName(call->nameKey())) {
            addIssue(result, owner, "DELAY N and SMOOTH N must be the whole equation",
                "invalid-delayn-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("sample_if_true"))) {
        if (!call || call->nameKey() != "sample_if_true") {
            addIssue(result, owner, "SAMPLE IF TRUE must be the whole equation",
                "invalid-sample-if-true-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("active_initial"))) {
        if (!call || call->nameKey() != "active_initial") {
            addIssue(result, owner, "ACTIVE INITIAL must be the whole equation",
                "invalid-active-initial-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("delay_fixed"))) {
        if (!call || call->nameKey() != "delay_fixed") {
            addIssue(result, owner, "DELAY FIXED must be the whole equation",
                "invalid-delay-fixed-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("delay_conveyor"))) {
        if (!call || call->nameKey() != "delay_conveyor") {
            addIssue(result, owner, "DELAY CONVEYOR must be the whole equation", "invalid-conveyor-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("queue_fifo"))) {
        if (!call || call->nameKey() != "queue_fifo") {
            addIssue(result, owner, "QUEUE FIFO must be the whole equation", "invalid-queue-fifo-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("delay_batch"))) {
        if (!call || call->nameKey() != "delay_batch") {
            addIssue(result, owner, "DELAY BATCH must be the whole equation", "invalid-delay-batch-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("shift_if_true"))) {
        if (!call || call->nameKey() != "shift_if_true") {
            addIssue(result, owner, "SHIFT IF TRUE must be the whole equation", "invalid-array-shift-placement", root->span());
            return false;
        }
    }
    if (hasCallNamed(root, QStringLiteral("integ")) || hasCallNamed(root, QStringLiteral("integr"))) {
        const FunctionSignature *signature = call ? findFunctionSignature(call->nameKey()) : nullptr;
        if (!signature || signature->id != FunctionId::Integ) {
            addIssue(result, owner, "INTEG must be the whole equation", "invalid-integ-placement", root->span());
            return false;
        }
    }
    return checkConditionalDependencies(root, owner, result);
}

void scanSupportedCalls(const FormulaNode *node, const QString &owner, SimulationCompileResult &result)
{
    if (!node)
        return;
    switch (node->kind()) {
    case FormulaNodeKind::Reference: {
        const auto *reference = static_cast<const ReferenceNode *>(node);
        const FunctionSignature *signature = findFunctionSignature(reference->nameKey());
        if (signature && signature->id == FunctionId::Self) {
            addIssue(result, owner, "SELF is not supported by the simulator", "unsupported-simulation-function",
                reference->span());
        }
        return;
    }
    case FormulaNodeKind::Call: {
        const auto *call = static_cast<const CallNode *>(node);
        const FunctionSignature *callSignature = findFunctionSignature(call->nameKey());
        if (callSignature && call->outputCount() != callSignature->outputCount) {
            addIssue(result, owner, "Invalid output count for function: " + call->nameKey(),
                "invalid-output-count", call->span());
        } else if (!supportedCall(*call)) {
            addIssue(result, owner, "Function is not supported by the simulator: " + call->nameKey(),
                "unsupported-simulation-function", call->span());
        }
        for (std::size_t index = 0; index < call->argumentCount(); ++index)
            scanSupportedCalls(call->argument(index), owner, result);
        return;
    }
    case FormulaNodeKind::Unary:
        scanSupportedCalls(static_cast<const UnaryNode *>(node)->operand(), owner, result);
        return;
    case FormulaNodeKind::Binary: {
        const auto *binary = static_cast<const BinaryNode *>(node);
        scanSupportedCalls(binary->left(), owner, result);
        scanSupportedCalls(binary->right(), owner, result);
        return;
    }
    case FormulaNodeKind::Conditional: {
        const auto *conditional = static_cast<const ConditionalNode *>(node);
        scanSupportedCalls(conditional->condition(), owner, result);
        scanSupportedCalls(conditional->thenExpression(), owner, result);
        scanSupportedCalls(conditional->elseExpression(), owner, result);
        return;
    }
    case FormulaNodeKind::Subscript: {
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        scanSupportedCalls(subscript->target(), owner, result);
        for (std::size_t index = 0; index < subscript->indexCount(); ++index)
            scanSupportedCalls(subscript->index(index), owner, result);
        return;
    }
    case FormulaNodeKind::Range: {
        const auto *range = static_cast<const RangeNode *>(node);
        scanSupportedCalls(range->begin(), owner, result);
        scanSupportedCalls(range->end(), owner, result);
        return;
    }
    case FormulaNodeKind::ArrayLiteral: {
        const auto *literal = static_cast<const ArrayLiteralNode *>(node);
        for (std::size_t index = 0; index < literal->valueCount(); ++index)
            scanSupportedCalls(literal->value(index), owner, result);
        return;
    }
    case FormulaNodeKind::Number:
    case FormulaNodeKind::StringLiteral:
    case FormulaNodeKind::Wildcard:
    case FormulaNodeKind::DimensionPosition:
        return;
    }
}


QVector<EntityId> sortedIds(const QSet<EntityId> &ids)
{
    QVector<EntityId> result(ids.begin(), ids.end());
    std::sort(result.begin(), result.end());
    return result;
}

QVector<EntityId> dependencies(const SimulationDependencyMap &analysis, EntityId id)
{
    return sortedIds(analysis.value(id));
}

QVector<EntityId> strongDependencies(EntityId id, const ExpandedModel &model, const QSet<EntityId> &integratedStates,
    const SimulationDependencyMap &analysis, bool initialization)
{
    QVector<EntityId> result;
    for (const EntityId dependency : dependencies(analysis, id)) {
        const ExpandedVariable *element = model.find(dependency);
        if (!element || element->kind() == ElementKind::Lookup)
            continue;
        if (!initialization && (element->kind() == ElementKind::Stock || integratedStates.contains(dependency)))
            continue;
        result.push_back(dependency);
    }
    return result;
}

void strongConnect(EntityId id, const ExpandedModel &model, const QSet<EntityId> &integratedStates,
    const SimulationDependencyMap &analysis, bool initialization, int &nextIndex,
    QHash<EntityId, int> &indices, QHash<EntityId, int> &lowLinks, QVector<EntityId> &stack, QSet<EntityId> &onStack,
    QVector<QVector<EntityId>> &components)
{
    indices.insert(id, nextIndex);
    lowLinks.insert(id, nextIndex++);
    stack.push_back(id);
    onStack.insert(id);
    for (const EntityId dependency : strongDependencies(id, model, integratedStates, analysis, initialization)) {
        if (!indices.contains(dependency)) {
            strongConnect(dependency, model, integratedStates, analysis, initialization, nextIndex, indices, lowLinks,
                stack, onStack, components);
            lowLinks[id] = std::min(lowLinks.value(id), lowLinks.value(dependency));
        } else if (onStack.contains(dependency)) {
            lowLinks[id] = std::min(lowLinks.value(id), indices.value(dependency));
        }
    }
    if (lowLinks.value(id) != indices.value(id))
        return;
    QVector<EntityId> component;
    EntityId member = 0;
    do {
        member = stack.takeLast();
        onStack.remove(member);
        component.push_back(member);
    } while (member != id);
    std::sort(component.begin(), component.end());
    components.push_back(std::move(component));
}

void visitTopologicalOrder(EntityId id, const ExpandedModel &model, const QSet<EntityId> &integratedStates,
    const SimulationDependencyMap &analysis, bool initialization, SimulationCompileResult &result,
    QHash<EntityId, int> &state, QVector<EntityId> &order, const QHash<EntityId, int> &groupByVariable)
{
    if (state.value(id) == 2 || state.value(id) == 1)
        return;
    state[id] = 1;
    for (EntityId dependency : dependencies(analysis, id)) {
        const ExpandedVariable *element = model.find(dependency);
        if (element && element->kind() == ElementKind::Lookup) {
            state[dependency] = 2;
            continue;
        }
        const bool currentState = element && (element->kind() == ElementKind::Stock
            || integratedStates.contains(dependency));
        if (!initialization && currentState)
            continue;
        if (state.value(dependency) == 1 && groupByVariable.value(id, -1) == groupByVariable.value(dependency, -2)
            && groupByVariable.value(id, -1) >= 0)
            continue;
        if (state.value(dependency) == 1) {
            addIssue(result, elementName(model, id), initialization ? "Simultaneous initial equations" : "Simultaneous equations",
                initialization ? "simultaneous-initial-equations" : "simultaneous-equations");
            continue;
        }
        visitTopologicalOrder(dependency, model, integratedStates, analysis, initialization, result, state, order,
            groupByVariable);
    }
    state[id] = 2;
    order.push_back(id);
}

QVector<EntityId> topologicalOrder(const QVector<EntityId> &roots, const ExpandedModel &model,
    const QSet<EntityId> &integratedStates, const SimulationDependencyMap &analysis, bool initialization,
    SimulationCompileResult &result, const QHash<EntityId, int> &groupByVariable)
{
    QVector<EntityId> order;
    QHash<EntityId, int> state;
    for (EntityId id : roots)
        visitTopologicalOrder(id, model, integratedStates, analysis, initialization, result, state, order,
            groupByVariable);
    return order;
}

void removeScalarLiteralDependencies(SimulationDependencyAnalysis &analysis,
    const QHash<EntityId, ScalarLiteralTargetKind> &literals)
{
    const QVector<SimulationDependencyMap *> maps {&analysis.initialization, &analysis.evaluation, &analysis.rate,
        &analysis.commit, &analysis.scheduling, &analysis.exogenous};
    QSet<EntityId> literalIds;
    for (auto it = literals.constBegin(); it != literals.constEnd(); ++it)
        literalIds.insert(it.key());
    for (SimulationDependencyMap *map : maps) {
        for (const EntityId id : literalIds)
            map->remove(id);
        for (auto it = map->begin(); it != map->end(); ++it)
            it.value().subtract(literalIds);
    }
    for (QVector<DelaySamplingAnalysis> *sampling : {&analysis.delaySampling, &analysis.delayInitialization}) {
        for (DelaySamplingAnalysis &entry : *sampling) {
            entry.dependencies.subtract(literalIds);
            entry.initializationDependencies.subtract(literalIds);
        }
    }
}

struct EvaluationTaskNode {
    EntityId owner = 0;
    int sampling = -1;
};

void visitEvaluationTask(int index, const QVector<EvaluationTaskNode> &nodes,
    const QVector<DelaySamplingAnalysis> &sampling, const SimulationDependencyAnalysis &analysis,
    bool initialization, const ExpandedModel &model, const QSet<EntityId> &integratedStates,
    const QHash<EntityId, int> &evaluateNodes, QHash<int, int> &state,
    SimulationCompileResult &result, QVector<EvaluationTaskNode> &ordered,
    const QHash<EntityId, int> &groupByVariable)
{
    if (state.value(index) == 2 || state.value(index) == 1)
        return;
    state[index] = 1;
    const EvaluationTaskNode &node = nodes[index];
    QSet<EntityId> dependencies;
    if (node.sampling < 0)
        dependencies = initialization ? analysis.initialization.value(node.owner) : analysis.evaluation.value(node.owner);
    else if (initialization)
        dependencies = sampling[node.sampling].initializationDependencies;
    else
        dependencies = sampling[node.sampling].dependencies;
    for (EntityId dependency : sortedIds(dependencies)) {
        const ExpandedVariable *element = model.find(dependency);
        if (element && element->kind() == ElementKind::Lookup)
            continue;
        const bool currentState = !initialization && element
            && (element->kind() == ElementKind::Stock || integratedStates.contains(dependency));
        if (currentState)
            continue;
        const auto dependencyNode = evaluateNodes.constFind(dependency);
        if (dependencyNode == evaluateNodes.constEnd())
            continue;
        if (state.value(dependencyNode.value()) == 1
            && groupByVariable.value(node.owner, -1) == groupByVariable.value(dependency, -2)
            && groupByVariable.value(node.owner, -1) >= 0)
            continue;
        if (state.value(dependencyNode.value()) == 1) {
            addIssue(result, elementName(model, node.owner), initialization ? "Simultaneous initial equations" : "Simultaneous equations",
                initialization ? "simultaneous-initial-equations" : "simultaneous-equations");
            continue;
        }
        visitEvaluationTask(dependencyNode.value(), nodes, sampling, analysis, initialization, model,
            integratedStates, evaluateNodes, state, result, ordered, groupByVariable);
    }
    state[index] = 2;
    ordered.push_back(node);
}

QVector<SimulationTask> advancedEvaluationOrder(const QVector<EntityId> &roots, const ExpandedModel &model,
    const QSet<EntityId> &integratedStates, const SimulationDependencyAnalysis &analysis,
    const QHash<EntityId, StateSlot> &stateSlots, SimulationCompileResult &result, bool initialization,
    const QHash<EntityId, int> &groupByVariable)
{
    const QVector<DelaySamplingAnalysis> &sampling = initialization ? analysis.delayInitialization : analysis.delaySampling;
    QVector<EvaluationTaskNode> nodes;
    nodes.reserve(roots.size() + sampling.size());
    QHash<EntityId, int> evaluateNodes;
    for (EntityId id : roots) {
        evaluateNodes.insert(id, nodes.size());
        nodes.push_back({id, -1});
    }
    for (int index = 0; index < sampling.size(); ++index)
        nodes.push_back({sampling[index].owner, index});

    QVector<EvaluationTaskNode> ordered;
    QHash<int, int> state;
    for (int index = 0; index < nodes.size(); ++index)
        visitEvaluationTask(index, nodes, sampling, analysis, initialization, model,
            integratedStates, evaluateNodes, state, result, ordered, groupByVariable);

    QVector<SimulationTask> tasks;
    tasks.reserve(ordered.size());
    for (const EvaluationTaskNode &node : ordered) {
        if (node.sampling < 0)
            tasks.push_back({SimulationTaskKind::EvaluateVariable, stateSlots.value(node.owner), 0});
        else {
            const SimulationTaskKind kind = sampling[node.sampling].call->stateKind() == FunctionStateKind::ConveyorState
                ? SimulationTaskKind::SampleConveyorInput : SimulationTaskKind::SampleDelayInput;
            tasks.push_back({kind, 0, sampling[node.sampling].state});
        }
    }
    return tasks;
}

QVector<SimulationTask> coalesceAdjacentDelayTasks(const QVector<SimulationTask> &tasks,
    const SimulationDependencyAnalysis &analysis, const QVector<EntityId> &outputOrder)
{
    QHash<EntityId, int> delayCounts;
    QHash<std::size_t, EntityId> delayOwners;
    for (const DelaySamplingAnalysis &delay : analysis.delaySampling) {
        ++delayCounts[delay.owner];
        delayOwners.insert(delay.state, delay.owner);
    }
    QVector<SimulationTask> result;
    result.reserve(tasks.size());
    for (int index = 0; index < tasks.size(); ++index) {
        const SimulationTask &task = tasks[index];
        if (task.kind == SimulationTaskKind::EvaluateVariable && index + 1 < tasks.size()) {
            const SimulationTask &next = tasks[index + 1];
            const EntityId owner = outputOrder[task.variable];
            if (next.kind == SimulationTaskKind::SampleDelayInput && delayCounts.value(owner) == 1
                && delayOwners.value(next.delay) == owner) {
                result.push_back({SimulationTaskKind::EvaluateAndSampleDelay, task.variable, next.delay});
                ++index;
                continue;
            }
        }
        result.push_back(task);
    }
    return result;
}

std::size_t elementCount(const QVector<std::size_t> &shape)
{
    std::size_t count = 1;
    for (const std::size_t size : shape) {
        if (size == 0 || count > std::numeric_limits<std::size_t>::max() / size)
            return 0;
        count *= size;
    }
    return count;
}

void advanceIndices(QVector<std::size_t> &indices, const QVector<std::size_t> &shape)
{
    for (std::size_t position = indices.size(); position-- > 0;) {
        ++indices[position];
        if (indices[position] < shape[position])
            return;
        indices[position] = 0;
    }
}

std::optional<std::size_t> flatIndex(const ArrayValue &array, const QVector<QString> &dimensions,
    const QVector<std::size_t> &indices)
{
    if (array.dimensions().size() > dimensions.size() || array.shape().size() != array.dimensions().size()
        || indices.size() != dimensions.size() || elementCount(array.shape()) != array.values().size())
        return std::nullopt;
    const QVector<std::size_t> steps = ArrayStorage::strides(array.shape());
    std::size_t flat = 0;
    for (std::size_t position = 0; position < array.dimensions().size(); ++position) {
        const auto found = std::find(dimensions.begin(), dimensions.end(), array.dimensions()[position]);
        if (found == dimensions.end())
            return std::nullopt;
        const std::size_t targetPosition = static_cast<std::size_t>(found - dimensions.begin());
        if (indices[targetPosition] >= array.shape()[position])
            return std::nullopt;
        flat += indices[targetPosition] * steps[position];
    }
    return flat;
}

bool finiteValue(const Value &value)
{
    if (const auto *scalar = std::get_if<double>(&value))
        return std::isfinite(*scalar);
    const ArrayValue &array = std::get<ArrayValue>(value);
    return std::all_of(array.values().begin(), array.values().end(), [](double item) { return std::isfinite(item); });
}

std::optional<double> evaluatedScalar(const EvaluationResult &evaluated, const QVector<QString> &dimensions,
    const QVector<std::size_t> &indices, EntityId owner, SimulationIssue &issue)
{
    if (!evaluated.value) {
        issue = {owner, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan};
        return std::nullopt;
    }
    if (const auto *scalar = std::get_if<double>(&*evaluated.value))
        return *scalar;
    const ArrayValue &array = std::get<ArrayValue>(*evaluated.value);
    const auto flat = flatIndex(array, dimensions, indices);
    if (!flat) {
        issue = {owner, IssueSeverity::Error, "Array value has incompatible dimensions", "incompatible-array-value", {}};
        return std::nullopt;
    }
    return array.values()[*flat];
}

Value integratedValue(const Value &stock, const Value &rate, double factor)
{
    if (const auto *scalar = std::get_if<double>(&stock))
        return *scalar + factor * std::get<double>(rate);
    const ArrayValue &current = std::get<ArrayValue>(stock);
    const ArrayValue &change = std::get<ArrayValue>(rate);
    ArrayValue result {current.dimensions(), current.shape(), current.values()};
    for (std::size_t index = 0; index < result.values().size(); ++index)
        result.values()[index] += factor * change.values()[index];
    return result;
}

Value weightedRate(const Value &stock, const Value &k1, const Value &k2, const Value &k3, const Value &k4, double timeStep)
{
    if (std::get_if<double>(&stock))
        return timeStep * (std::get<double>(k1) + 2.0 * std::get<double>(k2)
            + 2.0 * std::get<double>(k3) + std::get<double>(k4)) / 6.0;
    const ArrayValue &first = std::get<ArrayValue>(k1);
    ArrayValue result {first.dimensions(), first.shape(), first.values()};
    const ArrayValue &second = std::get<ArrayValue>(k2);
    const ArrayValue &third = std::get<ArrayValue>(k3);
    const ArrayValue &fourth = std::get<ArrayValue>(k4);
    for (std::size_t index = 0; index < result.values().size(); ++index) {
        result.values()[index] = timeStep * (result.values()[index] + 2.0 * second.values()[index]
            + 2.0 * third.values()[index] + fourth.values()[index]) / 6.0;
    }
    return result;
}

struct VariableState {
    ValueArena *arena = nullptr;
    StateSlot base = 0;

    Value &value(StateSlot slot) { return arena->value(base + slot); }
    const Value &value(StateSlot slot) const { return arena->value(base + slot); }
#ifdef QT_DEBUG
    QVector<bool> initialized;
#endif
};

struct NetRateResult {
    QVector<Value> values;
    std::optional<SimulationIssue> issue;
};

struct DelayState {
    QVector<double> levels;
    QVector<double> inputs;
    QVector<double> times;
    QVector<double> currentTimes;
    QVector<double> outputs;
    QVector<int> orders;
    QVector<int> pointers;
    QVector<bool> initialized;
    QVector<bool> touched;
    QVector<bool> outputValid;
};

struct CachedValueState {
    QVector<double> values;
    QVector<bool> initialized;
};

struct IntegratedStateState {
    QVector<double> values;
    QVector<double> inputs;
    QVector<double> averageTimes;
    QVector<double> discountFactors;
    QVector<bool> initialized;
};

struct QueueRunState {
    QVector<QVector<double>> contents;
    QVector<double> totals;
    QVector<DelayBatchState> batches;
    QVector<bool> initialized;
};

struct ConveyorRunState {
    QVector<double> levels;
    QVector<double> inputs;
    QVector<double> times;
    QVector<double> leaks;
    QVector<int> orders;
    QVector<bool> initialized;
    QVector<bool> touched;
};

struct IntegratedRateResult {
    QVector<double> values;
    std::optional<SimulationIssue> issue;
};

struct DelayRateResult {
    QVector<double> values;
    std::optional<SimulationIssue> issue;
};

struct ConveyorRateResult {
    QVector<double> values;
    std::optional<SimulationIssue> issue;
};

enum class DelayRateStage {
    ActualStep,
    Intermediate
};

bool hasDifferentialState(DelayKind kind)
{
    return kind == DelayKind::Material || kind == DelayKind::Information;
}

bool hasDelayRates(const QVector<DelayPlan> &plans, DelayRateStage stage)
{
    return std::any_of(plans.begin(), plans.end(), [stage](const DelayPlan &plan) {
        return hasDifferentialState(plan.kind) && (stage == DelayRateStage::ActualStep || !plan.discrete);
    });
}

void delayRates(const QVector<DelayPlan> &plans, DelayState &state, DelayRateStage stage, DelayRateResult &result)
{
    QDS_DELAY_PROFILE(qds_delay_profile::Phase::Rates);
    result.values.clear();
    result.issue.reset();
    if (!hasDelayRates(plans, stage))
        return;
    result.values.resize(state.levels.size());
    for (const DelayPlan &plan : plans) {
        if (!hasDifferentialState(plan.kind) || (plan.discrete && stage == DelayRateStage::Intermediate))
            continue;
        for (std::size_t element = 0; element < plan.count; ++element) {
            const int order = state.orders[plan.base + element];
            if (order <= 0)
                continue;
            const std::size_t slot = plan.base + (order - 1) * plan.count + element;
            if (!state.touched[slot])
                continue;
            const double currentTime = state.currentTimes[slot];
            if (!std::isfinite(currentTime) || currentTime <= 0.0) {
                result.issue = SimulationIssue {0, IssueSeverity::Error, "Delay time must be positive", "invalid-delay-time", {}};
                return;
            }
            if (plan.kind == DelayKind::Material && plan.discrete && stage == DelayRateStage::ActualStep) {
                for (int level = order - 1; level > 0; --level) {
                    const std::size_t target = plan.base + level * plan.count + element;
                    const std::size_t source = plan.base + (level - 1) * plan.count + element;
                    state.times[target] = state.times[source];
                }
                state.times[plan.base + element] = currentTime;
            }
            double inflow = state.inputs[slot];
            for (int level = 0; level < order; ++level) {
                const std::size_t index = plan.base + level * plan.count + element;
                const double time = plan.kind == DelayKind::Material && plan.discrete ? state.times[index] : currentTime;
                double outflow = plan.kind == DelayKind::Material ? state.levels[index] / time : state.levels[index];
                if (plan.pipeline)
                    outflow *= order;
                result.values[index] = plan.pipeline ? inflow - outflow
                    : (inflow - outflow) * order / (plan.kind == DelayKind::Material ? 1.0 : time);
                inflow = outflow;
            }
        }
    }
}

void advanceContinuousDelayStages(const QVector<DelayPlan> &plans, DelayState &state,
    const QVector<double> &rates, double factor)
{
    for (const DelayPlan &plan : plans) {
        if (!hasDifferentialState(plan.kind) || plan.discrete)
            continue;
        for (std::size_t element = 0; element < plan.count; ++element) {
            const int order = state.orders[plan.base + element];
            for (int level = 0; level < order; ++level) {
                const std::size_t slot = plan.base + level * plan.count + element;
                state.levels[slot] += rates[slot] * factor;
            }
        }
    }
}

void conveyorRates(const QVector<ConveyorStatePlan> &plans, const ConveyorRunState &state, ConveyorRateResult &result)
{
    result.values.clear();
    result.issue.reset();
    result.values.fill(0.0, state.levels.size());
    for (const ConveyorStatePlan &plan : plans) {
        for (std::size_t flat = 0; flat < plan.count; ++flat) {
            const int order = state.orders[plan.base + flat];
            if (order <= 0)
                continue;
            const std::size_t last = plan.base + flat * ConveyorStatePlan::maximumOrder + order - 1;
            if (!state.touched[last])
                continue;
            const double time = state.times[last];
            const double leak = state.leaks[last];
            if (!std::isfinite(time) || time <= 0.0 || !std::isfinite(leak) || leak < 0.0) {
                result.issue = SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid conveyor time or leakage",
                    "invalid-conveyor-time", {}};
                return;
            }
            double inflow = state.inputs[last];
            for (int level = 0; level < order; ++level) {
                const std::size_t slot = plan.base + flat * ConveyorStatePlan::maximumOrder + level;
                const double outflow = state.levels[slot] / time;
                result.values[slot] = inflow - outflow - leak * state.levels[slot];
                inflow = outflow;
            }
        }
    }
}

void advanceConveyors(const QVector<ConveyorStatePlan> &plans, ConveyorRunState &state,
    const QVector<double> &rates, double factor)
{
    for (const ConveyorStatePlan &plan : plans) {
        for (std::size_t flat = 0; flat < plan.count; ++flat) {
            const int order = state.orders[plan.base + flat];
            for (int level = 0; level < order; ++level) {
                const std::size_t slot = plan.base + flat * ConveyorStatePlan::maximumOrder + level;
                state.levels[slot] += rates[slot] * factor;
            }
        }
    }
}

void advanceDelayOutputs(const QVector<DelayPlan> &plans, DelayState &state)
{
    for (const DelayPlan &plan : plans) {
        if (!plan.discrete)
            continue;
        if (plan.kind == DelayKind::Fixed) {
            for (std::size_t element = 0; element < plan.count; ++element) {
                const std::size_t orderSlot = plan.base + element;
                const int order = state.orders[orderSlot];
                if (order <= 0)
                    continue;
                const std::size_t slot = plan.base + (order - 1) * plan.count + element;
                if (!state.touched[slot])
                    continue;
                const int pointer = state.pointers[orderSlot];
                state.levels[plan.base + pointer * plan.count + element] = state.inputs[slot];
                const int next = (pointer + 1) % order;
                state.outputs[slot] = state.levels[plan.base + next * plan.count + element];
                state.outputValid[slot] = true;
                state.pointers[orderSlot] = next;
            }
            continue;
        }
        for (std::size_t element = 0; element < plan.count; ++element) {
            const int order = state.orders[plan.base + element];
            if (order <= 0)
                continue;
            const std::size_t slot = plan.base + (order - 1) * plan.count + element;
            if (!state.touched[slot])
                continue;
            const double level = state.levels[slot];
            state.outputs[slot] = plan.kind == DelayKind::Material
                ? level / state.times[plan.base + element] : level;
            state.outputValid[slot] = true;
        }
    }
}

std::optional<SimulationIssue> accumulateFlowRate(const StockFlows &binding, const FlowRatePlan &alignment,
    const VariableState &state, QVector<Value> &rates)
{
    const Value &flow = state.value(alignment.flow);
    Value &rate = rates[binding.stockSlot];
    const double sign = alignment.subtract ? -1.0 : 1.0;
    if (!alignment.compatible) {
        return SimulationIssue {binding.stock, IssueSeverity::Error,
            std::get_if<double>(&rate) ? "Array flow is incompatible with scalar stock"
                : "Flow dimensions are incompatible with stock", "incompatible-stock-flow", {}};
    }
    if (auto *scalar = std::get_if<double>(&rate)) {
        const auto *flowScalar = std::get_if<double>(&flow);
        if (!flowScalar)
            return SimulationIssue {binding.stock, IssueSeverity::Error,
                "Array flow is incompatible with scalar stock", "incompatible-stock-flow", {}};
        *scalar += sign * *flowScalar;
        return std::nullopt;
    }
    ArrayValue &rateArray = std::get<ArrayValue>(rate);
    if (const auto *flowScalar = std::get_if<double>(&flow)) {
        for (double &item : rateArray.values())
            item += sign * *flowScalar;
        return std::nullopt;
    }
    const ArrayValue &flowArray = std::get<ArrayValue>(flow);
    if (alignment.valueMapping.size() != rateArray.values().size()
        || rateArray.values().size() != flowArray.values().size())
        return SimulationIssue {binding.stock, IssueSeverity::Error,
            "Flow dimensions are incompatible with stock", "incompatible-stock-flow", {}};
    for (int flat = 0; flat < rateArray.values().size(); ++flat)
        rateArray.values()[flat] += sign * flowArray.values()[alignment.valueMapping[flat]];
    return std::nullopt;
}

NetRateResult netRates(const QVector<StockFlows> &bindings, const VariableState &state)
{
    NetRateResult result;
    if (bindings.empty())
        return result;
    result.values.resize(state.arena->globalCount());
    for (const StockFlows &binding : bindings) {
        const Value &stock = state.value(binding.stockSlot);
        if (const auto *stockArray = std::get_if<ArrayValue>(&stock))
            result.values[binding.stockSlot] = ArrayValue {stockArray->dimensions(), stockArray->shape(),
                QVector<double>(stockArray->values().size(), 0.0)};
        else
            result.values[binding.stockSlot] = 0.0;
        for (const FlowRatePlan &flow : binding.flows) {
            if (const auto issue = accumulateFlowRate(binding, flow, state, result.values)) {
                result.issue = *issue;
                return result;
            }
        }
    }
    return result;
}

QVector<StateSlot> boundStateSlots(const QVector<EntityId> &order, const QHash<EntityId, StateSlot> &stateSlots)
{
    QVector<StateSlot> bound;
    bound.reserve(order.size());
    for (const EntityId id : order)
        bound.push_back(stateSlots.value(id));
    return bound;
}

void appendFlowRatePlan(StockFlows &binding, EntityId flow, bool subtract,
    const QHash<EntityId, StateSlot> &stateSlots, const QHash<EntityId, ArrayLayout> &arrayLayouts)
{
    FlowRatePlan rate;
    rate.flow = stateSlots.value(flow);
    rate.subtract = subtract;
    const auto stockLayout = arrayLayouts.constFind(binding.stock);
    const auto flowLayout = arrayLayouts.constFind(flow);
    const bool stockArray = stockLayout != arrayLayouts.constEnd();
    const bool flowArray = flowLayout != arrayLayouts.constEnd();
    if (stockArray && flowArray) {
        rate.compatible = ArrayStorage::compatibleDimensions(stockLayout->dimensions(), stockLayout->shape(),
            flowLayout->dimensions(), flowLayout->shape());
        if (rate.compatible)
            rate.valueMapping = ArrayStorage::reorderMapping(flowLayout->dimensions(), flowLayout->shape(),
                stockLayout->dimensions(), stockLayout->shape());
    } else if (!stockArray && flowArray) {
        rate.compatible = false;
    }
    binding.flows.push_back(std::move(rate));
}

struct SimultaneousRunState {
    QVector<double> previousTime;
    QVector<double> previousPass;
    quint64 iterations = 0;
};

struct FindZeroRunState {
    std::optional<Value> previousSolution;
    std::optional<Value> previousTime;
    FindZeroWork work;
};

using SimulationStepInputs = QHash<StateSlot, double>;

struct SimulationFormulaEnvironment {
    const ExpandedModel &model;
    const std::unordered_map<EntityId, CompiledElementFormula> &formulas;
    const QVector<EntityId> &outputOrder;
    const QHash<EntityId, ArrayLayout> &arrayLayouts;
    const QSet<EntityId> &assignmentTargets;
    EvaluationContext &evaluation;
};

struct SimulationExecutionContext {
    const ExpandedModel &document;
    EvaluationContext &evaluation;
    VariableState *target;
    DelayState *delays;
    const QVector<SimultaneousGroupPlan> *simultaneousGroups = nullptr;
    QVector<SimultaneousRunState> *simultaneous = nullptr;
    const QVector<FindZeroGroupPlan> *findZeroGroups = nullptr;
    QVector<FindZeroRunState> *findZero = nullptr;
    QVector<ModelIssue> *issues = nullptr;
};

void selectSimulationState(SimulationExecutionContext &resolved, VariableState &target, DelayState &delays,
    IntegratedStateState &integrated, QueueRunState &queues, ConveyorRunState &conveyors)
{
    EvaluationContext &context = resolved.evaluation;
    resolved.target = &target;
    resolved.delays = &delays;
    context.stateBase = target.base;
    context.integratedStateValues = &integrated.values;
    context.integratedStateInputs = &integrated.inputs;
    context.integratedStateAverageTimes = &integrated.averageTimes;
    context.integratedStateDiscountFactors = &integrated.discountFactors;
    context.integratedStateInitialized = &integrated.initialized;
    context.delayLevels = &delays.levels;
    context.delayInputs = &delays.inputs;
    context.delayTimes = &delays.times;
    context.delayCurrentTimes = &delays.currentTimes;
    context.delayOutputs = &delays.outputs;
    context.delayOrders = &delays.orders;
    context.delayInitialized = &delays.initialized;
    context.delayTouched = &delays.touched;
    context.delayOutputValid = &delays.outputValid;
    context.conveyorLevels = &conveyors.levels;
    context.conveyorInputs = &conveyors.inputs;
    context.conveyorTimes = &conveyors.times;
    context.conveyorLeaks = &conveyors.leaks;
    context.conveyorOrders = &conveyors.orders;
    context.conveyorInitialized = &conveyors.initialized;
    context.conveyorTouched = &conveyors.touched;
    context.queueContents = &queues.contents;
    context.queueTotals = &queues.totals;
    context.delayBatchStates = &queues.batches;
    context.queueInitialized = &queues.initialized;
}

void copyVariableState(const VariableState &source, VariableState &target)
{
    target.arena->copyGlobals(source.base, target.base);
#ifdef QT_DEBUG
    target.initialized = source.initialized;
#endif
}

std::optional<SimulationIssue> evaluateVariable(const SimulationFormulaEnvironment &runtime,
    StateSlot stateSlot, VariableState &target)
{
    const EntityId id = runtime.outputOrder[stateSlot];
    const ExpandedVariable *element = runtime.model.find(id);
    if (!element)
        return SimulationIssue {id, IssueSeverity::Error, "Simulation variable no longer exists", "missing-simulation-variable", {}};
    const auto compiled = runtime.formulas.find(id);
    if (compiled == runtime.formulas.end())
        return SimulationIssue {id, IssueSeverity::Error, "Simulation formula is not compiled", "missing-simulation-formula", {}};
    const FormulaNode *formula = compiled->second.formula.root();
    EvaluationContext &context = runtime.evaluation;
    const LookupDefinition *inlineLookup = compiled->second.inlineLookup && context.lookupValues
        ? context.lookupValues->lookup(*compiled->second.inlineLookup) : nullptr;
    if (compiled->second.inlineLookup && !inlineLookup)
        return SimulationIssue {id, IssueSeverity::Error, "Invalid inline Lookup definition", "invalid-lookup-definition", {}};
    context.scope = {};
    const auto layout = runtime.arrayLayouts.constFind(id);
    if (layout != runtime.arrayLayouts.constEnd())
        context.scope = {layout->dimensions(), {}, element->nameKey()};
    if (layout != runtime.arrayLayouts.constEnd() && !compiled->second.elements.empty()) {
        ArrayValue output {layout->dimensions(), layout->shape(), QVector<double>(layout->count())};
        for (const CompiledArrayElementFormula &entry : compiled->second.elements) {
            const auto flat = layout->flatIndex(entry.indices);
            if (!flat)
                return SimulationIssue {id, IssueSeverity::Error, "Array element index is invalid", "invalid-array-element-index", {}};
            context.scope = {layout->dimensions(), entry.indices, element->nameKey(), *flat};
            const EvaluationResult evaluated = evaluateFormula(entry.formula.root(), context);
            SimulationIssue issue;
            const auto value = evaluatedScalar(evaluated, layout->dimensions(), entry.indices, id, issue);
            if (!value) {
                const Formula *source = nullptr;
                for (const ArrayElementFormula &candidate : element->elementEquations()) {
                    if (candidate.indices() == entry.indices) {
                        source = &candidate.formula();
                        break;
                    }
                }
                if (!source) {
                    issue.span = {};
                    return issue;
                }
                return userModelIssue(runtime.model, issue, source);
            }
            output.values()[*flat] = *value;
        }
        if (inlineLookup) {
            for (double &value : output.values())
                value = inlineLookup->evaluate(value);
        }
        target.value(stateSlot) = std::move(output);
    } else {
        const EvaluationResult evaluated = evaluateFormula(formula, context);
        if (!evaluated.value)
            return userModelIssue(runtime.model,
                SimulationIssue {id, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan});
        if (!runtime.assignmentTargets.contains(id)) {
            target.value(stateSlot) = std::move(*evaluated.value);
        } else if (layout == runtime.arrayLayouts.constEnd()) {
            const auto *scalar = std::get_if<double>(&*evaluated.value);
            if (!scalar)
                return SimulationIssue {id, IssueSeverity::Error, "Simulation formula did not produce a scalar", "non-scalar-simulation-value", {}};
            double value = *scalar;
            if (inlineLookup)
                value = inlineLookup->evaluate(value);
            target.value(stateSlot) = value;
        } else if (const auto *scalar = std::get_if<double>(&*evaluated.value)) {
            ArrayValue output {layout->dimensions(), layout->shape(), QVector<double>(layout->count(), *scalar)};
            if (inlineLookup) {
                for (double &value : output.values())
                    value = inlineLookup->evaluate(value);
            }
            target.value(stateSlot) = std::move(output);
        } else {
            const ArrayValue &input = std::get<ArrayValue>(*evaluated.value);
            if (!ArrayStorage::broadcastableDimensions(input.dimensions(), input.shape(),
                    layout->dimensions(), layout->shape()))
                return SimulationIssue {id, IssueSeverity::Error, "Array value has incompatible dimensions",
                    "incompatible-array-value", {}};
            if (ArrayStorage::sameLayout(input.dimensions(), input.shape(), layout->dimensions(), layout->shape()))
                target.value(stateSlot) = input;
            else
                target.value(stateSlot) = ArrayValue {layout->dimensions(), layout->shape(),
                    ArrayStorage::reorderedValues(input.values(), input.dimensions(), input.shape(),
                        layout->dimensions(), layout->shape())};
            if (inlineLookup) {
                for (double &value : std::get<ArrayValue>(target.value(stateSlot)).values())
                    value = inlineLookup->evaluate(value);
            }
        }
    }
    if (!finiteValue(target.value(stateSlot)) && !context.simultaneousIteration && !context.findZeroIteration)
        return SimulationIssue {id, IssueSeverity::Error, "Simulation formula produced a non-finite value", "non-finite-simulation-value", {}};
#ifdef QT_DEBUG
    target.initialized[stateSlot] = true;
#endif
    return std::nullopt;
}

std::optional<SimulationIssue> evaluateVariableWithStepInputs(const SimulationFormulaEnvironment &runtime,
    StateSlot stateSlot, VariableState &target, const SimulationStepInputs *stepInputs)
{
    if (stepInputs && stepInputs->contains(stateSlot))
        return std::nullopt;
    return evaluateVariable(runtime, stateSlot, target);
}

class SimultaneousContextGuard
{
public:
    SimultaneousContextGuard(EvaluationContext &context, std::size_t group)
        : m_context(context)
        , m_iteration(context.simultaneousIteration)
        , m_group(context.simultaneousGroup)
    {
        context.simultaneousIteration = true;
        context.simultaneousGroup = static_cast<int>(group);
    }

    ~SimultaneousContextGuard()
    {
        m_context.simultaneousIteration = m_iteration;
        m_context.simultaneousGroup = m_group;
    }

private:
    EvaluationContext &m_context;
    bool m_iteration;
    int m_group;
};

std::optional<SimulationIssue> solveSimultaneousGroup(const SimulationFormulaEnvironment &runtime,
    SimulationExecutionContext &resolved, std::size_t groupIndex, VariableState &target, double time,
    bool restorePreviousTime, const SimulationStepInputs *stepInputs = nullptr)
{
    if (!resolved.simultaneousGroups || !resolved.simultaneous || groupIndex >= resolved.simultaneousGroups->size()
        || groupIndex >= static_cast<std::size_t>(resolved.simultaneous->size()))
        return SimulationIssue {0, IssueSeverity::Error, "Invalid SIMULTANEOUS group binding", "simulation-evaluation", {}};
    const SimultaneousGroupPlan &plan = resolved.simultaneousGroups->at(groupIndex);
    SimultaneousRunState &state = (*resolved.simultaneous)[groupIndex];
    EvaluationContext &context = runtime.evaluation;
    const QVector<SimulationTask> &tasks = context.initialization ? plan.initializationTasks : plan.evaluationTasks;
    if (tasks.isEmpty() || plan.observed.isEmpty())
        return SimulationIssue {plan.owner, IssueSeverity::Error, "SIMULTANEOUS group has no tasks", "simulation-evaluation", {}};

    if (context.initialization) {
        for (const StateSlot slot : plan.drivers) {
            const EntityId id = runtime.outputOrder[slot];
            const auto compiled = runtime.formulas.find(id);
            const FormulaNode *root = compiled == runtime.formulas.end() ? nullptr : compiled->second.formula.root();
            const auto *call = root && root->kind() == FormulaNodeKind::Call
                && static_cast<const CallNode *>(root)->targetKind() == CallTargetKind::Builtin
                && static_cast<const BoundCallNode *>(root)->stateKind() == FunctionStateKind::Simultaneous
                ? static_cast<const SimultaneousNode *>(root) : nullptr;
            if (!call || call->group() != groupIndex)
                return SimulationIssue {id, IssueSeverity::Error, "Invalid SIMULTANEOUS driver binding",
                    "simulation-evaluation", {}};
            const EvaluationResult initial = evaluateFormula(call->argument(1), context);
            const auto *scalar = initial.value ? std::get_if<double>(&*initial.value) : nullptr;
            if (!scalar)
                return userModelIssue(runtime.model,
                    SimulationIssue {id, IssueSeverity::Error, initial.error, "simulation-evaluation", initial.errorSpan});
            if (!std::isfinite(*scalar) || isMissingValue(*scalar))
                return userModelIssue(runtime.model, SimulationIssue {id, IssueSeverity::Error,
                    "SIMULTANEOUS initial value is not finite", "invalid-simultaneous-initial", call->argument(1)->span()});
            target.value(slot) = *scalar;
#ifdef QT_DEBUG
            target.initialized[slot] = true;
#endif
        }
    } else if (restorePreviousTime && !state.previousTime.isEmpty()) {
        if (state.previousTime.size() != plan.observed.size())
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid SIMULTANEOUS previous-time state",
                "simulation-evaluation", {}};
        for (int index = 0; index < plan.observed.size(); ++index) {
            target.value(plan.observed[index]) = state.previousTime[index];
#ifdef QT_DEBUG
            target.initialized[plan.observed[index]] = true;
#endif
        }
        ++qds_simultaneous_profile::previousTimeRestores;
    }
    state.previousPass.resize(plan.observed.size());
    bool converged = false;
    bool invalidValue = false;
    int completedIterations = 0;
    for (int iteration = 0; iteration < SimultaneousGroupPlan::maximumIterations; ++iteration) {
        if (context.cancelled && *context.cancelled && (*context.cancelled)())
            return SimulationIssue {plan.owner, IssueSeverity::Warning, "Simulation cancelled", "simulation-cancelled", {}};
        for (int index = 0; index < plan.observed.size(); ++index) {
            const auto *value = std::get_if<double>(&target.value(plan.observed[index]));
            if (!value)
                return SimulationIssue {plan.owner, IssueSeverity::Error, "SIMULTANEOUS group produced an array",
                    "unsupported-simultaneous-array", {}};
            state.previousPass[index] = *value;
        }
        {
            SimultaneousContextGuard guard(context, groupIndex);
            for (const SimulationTask &task : tasks) {
                if (task.kind != SimulationTaskKind::EvaluateVariable)
                    return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid SIMULTANEOUS group task",
                        "simulation-evaluation", {}};
                ++qds_simultaneous_profile::evaluations;
                if (const auto issue = evaluateVariableWithStepInputs(runtime, task.variable, target, stepInputs))
                    return issue;
            }
        }
        ++completedIterations;
        converged = true;
        for (int index = 0; index < plan.observed.size(); ++index) {
            const double current = std::get<double>(target.value(plan.observed[index]));
            if (!std::isfinite(current) || isMissingValue(current)) {
                invalidValue = true;
                converged = false;
                break;
            }
            const double previous = state.previousPass[index];
            const double tolerance = SimultaneousGroupPlan::absoluteTolerance
                + SimultaneousGroupPlan::relativeTolerance * std::max(std::abs(current), std::abs(previous));
            if (std::abs(current - previous) > tolerance)
                converged = false;
        }
        if (converged || invalidValue)
            break;
    }
    state.iterations += completedIterations;
    qds_simultaneous_profile::iterations += completedIterations;
    if (!converged) {
        const QString message = QStringLiteral("SIMULTANEOUS did not converge at time %1 after %2 iterations")
            .arg(time).arg(completedIterations);
        if (resolved.issues)
            resolved.issues->push_back(publicModelIssue(runtime.model,
                {plan.owner, IssueSeverity::Warning, message, "simultaneous-not-converged", {}}));
    }
    return std::nullopt;
}

class FindZeroIterationGuard
{
public:
    explicit FindZeroIterationGuard(EvaluationContext &context)
        : m_context(context)
        , m_previous(context.findZeroIteration)
    {
        context.findZeroIteration = true;
    }

    ~FindZeroIterationGuard() { m_context.findZeroIteration = m_previous; }

private:
    EvaluationContext &m_context;
    bool m_previous;
};

struct FindZeroResidualContext {
    const SimulationFormulaEnvironment *runtime = nullptr;
    VariableState *target = nullptr;
    const FindZeroGroupPlan *plan = nullptr;
    const QVector<SimulationTask> *tasks = nullptr;
    const ArrayLayout *layout = nullptr;
    const SimulationStepInputs *stepInputs = nullptr;
};

std::optional<SimulationIssue> evaluateFindZeroResidual(void *opaque, const QVector<double> &x, QVector<double> &residual)
{
    FindZeroResidualContext &context = *static_cast<FindZeroResidualContext *>(opaque);
    const FindZeroGroupPlan &plan = *context.plan;
    EvaluationContext &evaluation = context.runtime->evaluation;
    if (evaluation.cancelled && *evaluation.cancelled && (*evaluation.cancelled)())
        return SimulationIssue {plan.owner, IssueSeverity::Warning, "Simulation cancelled", "simulation-cancelled", {}};
    if (!context.layout) {
        if (x.size() != 1)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid scalar FIND ZERO candidate",
                "invalid-find-zero-arguments", {}};
        context.target->value(plan.ownerSlot) = x[0];
    } else {
        if (x.size() != static_cast<int>(context.layout->count()))
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid FIND ZERO candidate size",
                "invalid-find-zero-arguments", {}};
        Value &ownerValue = context.target->value(plan.ownerSlot);
        ArrayValue *array = std::get_if<ArrayValue>(&ownerValue);
        if (!array || !ArrayStorage::sameLayout(array->dimensions(), array->shape(),
                context.layout->dimensions(), context.layout->shape())) {
            ownerValue = ArrayValue {context.layout->dimensions(), context.layout->shape(), QVector<double>(x.size())};
            array = &std::get<ArrayValue>(ownerValue);
        }
        QVector<double> &targetValues = array->values();
        for (int index = 0; index < x.size(); ++index)
            targetValues[index] = x[index];
    }
#ifdef QT_DEBUG
    context.target->initialized[plan.ownerSlot] = true;
#endif
    for (const SimulationTask &task : *context.tasks) {
        if (task.kind != SimulationTaskKind::EvaluateVariable)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid FIND ZERO residual task",
                "simulation-evaluation", {}};
        if (const auto issue = evaluateVariableWithStepInputs(*context.runtime, task.variable, *context.target, context.stepInputs))
            return issue;
    }
    const Value &residualValue = context.target->value(plan.residualSlot);
    if (!context.layout) {
        const auto *scalar = std::get_if<double>(&residualValue);
        if (!scalar)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "FIND ZERO residual dimensions do not match its owner",
                "invalid-find-zero-arguments", {}};
        residual = {*scalar};
        return std::nullopt;
    }
    const auto *array = std::get_if<ArrayValue>(&residualValue);
    if (!array || !ArrayStorage::sameLayout(array->dimensions(), array->shape(),
            context.layout->dimensions(), context.layout->shape())
        || array->values().size() != x.size()) {
        return SimulationIssue {plan.owner, IssueSeverity::Error, "FIND ZERO residual dimensions do not match its owner",
            "invalid-find-zero-arguments", {}};
    }
    residual = array->values();
    return std::nullopt;
}

bool findZeroVector(const Value &value, const ArrayLayout *layout, QVector<double> &result)
{
    if (!layout) {
        const auto *scalar = std::get_if<double>(&value);
        if (!scalar)
            return false;
        result = {*scalar};
        return true;
    }
    const auto *array = std::get_if<ArrayValue>(&value);
    if (!array || !ArrayStorage::sameLayout(array->dimensions(), array->shape(),
            layout->dimensions(), layout->shape())
        || array->values().size() != static_cast<int>(layout->count()))
        return false;
    result = array->values();
    return true;
}

std::optional<SimulationIssue> evaluateFindZeroVector(const FormulaNode *node, EvaluationContext &context,
    const ArrayLayout *layout, QVector<double> &result)
{
    const EvaluationResult evaluated = evaluateFormula(node, context);
    if (!evaluated.value)
        return SimulationIssue {0, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan};
    if (!findZeroVector(*evaluated.value, layout, result))
        return SimulationIssue {0, IssueSeverity::Error, "FIND ZERO scale and initial arguments must match the owner layout",
            "invalid-find-zero-arguments", node->span()};
    return std::nullopt;
}

std::optional<SimulationIssue> evaluateFindZeroScalar(const FormulaNode *node, EvaluationContext &context, double &result)
{
    const EvaluationResult evaluated = evaluateFormula(node, context);
    const auto *scalar = evaluated.value ? std::get_if<double>(&*evaluated.value) : nullptr;
    if (!scalar)
        return SimulationIssue {0, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan};
    if (!std::isfinite(*scalar) || isMissingValue(*scalar))
        return SimulationIssue {0, IssueSeverity::Error, "FIND ZERO control arguments must be finite scalars",
            "invalid-find-zero-arguments", node->span()};
    result = *scalar;
    return std::nullopt;
}

bool finiteFindZeroValues(const QVector<double> &values, bool nonzero)
{
    for (const double value : values) {
        if (!std::isfinite(value) || isMissingValue(value) || (nonzero && value == 0.0))
            return false;
    }
    return true;
}

std::optional<SimulationIssue> solveFindZeroGroup(const SimulationFormulaEnvironment &runtime,
    SimulationExecutionContext &resolved, std::size_t groupIndex, VariableState &target, bool restorePreviousTime,
    const SimulationStepInputs *stepInputs = nullptr)
{
    if (!resolved.findZeroGroups || !resolved.findZero || groupIndex >= resolved.findZeroGroups->size()
        || groupIndex >= static_cast<std::size_t>(resolved.findZero->size()))
        return SimulationIssue {0, IssueSeverity::Error, "Invalid FIND ZERO group binding", "simulation-evaluation", {}};
    const FindZeroGroupPlan &plan = resolved.findZeroGroups->at(groupIndex);
    FindZeroRunState &state = (*resolved.findZero)[groupIndex];
    const auto compiled = runtime.formulas.find(plan.owner);
    const FormulaNode *root = compiled == runtime.formulas.end() ? nullptr : compiled->second.formula.root();
    const auto *call = root && root->kind() == FormulaNodeKind::Call
        && static_cast<const CallNode *>(root)->targetKind() == CallTargetKind::Builtin
        && static_cast<const BoundCallNode *>(root)->stateKind() == FunctionStateKind::FindZero
        ? static_cast<const FindZeroNode *>(root) : nullptr;
    if (!call || call->group() != groupIndex || call->residual() != runtime.outputOrder[plan.residualSlot])
        return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid FIND ZERO owner binding", "simulation-evaluation", {}};
    const auto layoutPosition = runtime.arrayLayouts.constFind(plan.owner);
    const ArrayLayout *layout = layoutPosition == runtime.arrayLayouts.constEnd() ? nullptr : &layoutPosition.value();
    const QVector<SimulationTask> &tasks = runtime.evaluation.initialization
        ? plan.initializationTasks : plan.evaluationTasks;
    if (tasks.isEmpty())
        return SimulationIssue {plan.owner, IssueSeverity::Error, "FIND ZERO group has no residual tasks", "simulation-evaluation", {}};

    EvaluationContext &context = runtime.evaluation;
    context.scope = {};
    QVector<double> xs;
    QVector<double> zs;
    QVector<double> xi;
    if (const auto issue = evaluateFindZeroVector(call->argument(0), context, layout, xs))
        return userModelIssue(runtime.model, *issue);
    if (const auto issue = evaluateFindZeroVector(call->argument(2), context, layout, zs))
        return userModelIssue(runtime.model, *issue);
    if (const auto issue = evaluateFindZeroVector(call->argument(3), context, layout, xi))
        return userModelIssue(runtime.model, *issue);
    if (!finiteFindZeroValues(xs, true) || !finiteFindZeroValues(zs, true) || !finiteFindZeroValues(xi, false))
        return userModelIssue(runtime.model, SimulationIssue {plan.owner, IssueSeverity::Error,
            "FIND ZERO scales must be finite and nonzero; initial values must be finite",
            "invalid-find-zero-arguments", call->span()});
    double controls[5] = {};
    for (int position = 4; position <= 8; ++position) {
        if (const auto issue = evaluateFindZeroScalar(call->argument(position), context, controls[position - 4]))
            return userModelIssue(runtime.model, *issue);
    }
    const int lastSize = layout ? static_cast<int>(layout->shape().back()) : 1;
    const double integerLimit = static_cast<double>(std::numeric_limits<int>::max());
    if (controls[0] < 1.0 || controls[0] > lastSize || std::floor(controls[0]) != controls[0]
        || std::abs(controls[1]) >= controls[0] || std::floor(controls[1]) != controls[1]
        || controls[2] <= 0.0 || controls[3] < 1.0 || controls[3] > integerLimit
        || std::floor(controls[3]) != controls[3]) {
        return userModelIssue(runtime.model, SimulationIssue {plan.owner, IssueSeverity::Error,
            "Invalid FIND ZERO n, skip, tolerance or iteration limit", "invalid-find-zero-arguments", call->span()});
    }
    FindZeroOptions options;
    options.n = static_cast<int>(controls[0]);
    options.skip = static_cast<int>(controls[1]);
    options.tolerance = controls[2];
    options.maximumIterations = static_cast<int>(controls[3]);
    const bool resetInitial = controls[4] != 0.0;

    QVector<double> x = xi;
    if (!context.initialization && !resetInitial) {
        const std::optional<Value> &previous = restorePreviousTime ? state.previousTime : state.previousSolution;
        if (previous) {
            QVector<double> previousValues;
            if (findZeroVector(*previous, layout, previousValues))
                x = previousValues;
            if (restorePreviousTime)
                ++qds_find_zero_profile::previousTimeRestores;
        }
    }
    FindZeroResidualContext residualContext {&runtime, &target, &plan, &tasks, layout, stepInputs};
    ++qds_find_zero_profile::solves;
    FindZeroNumericResult numeric;
    {
        FindZeroIterationGuard guard(context);
        numeric = solveFindZeroNumeric(&residualContext, evaluateFindZeroResidual, x, xs, zs, xi,
            lastSize, options, state.work);
    }
    if (numeric.evaluationIssue)
        return numeric.evaluationIssue;
    if (!numeric.code.isEmpty()) {
        ++qds_find_zero_profile::failures;
        return userModelIssue(runtime.model,
            SimulationIssue {plan.owner, IssueSeverity::Error, numeric.message, numeric.code, call->span()});
    }
    if (!restorePreviousTime)
        state.previousSolution = target.value(plan.ownerSlot);
    return std::nullopt;
}

std::optional<SimulationIssue> sampleDataValues(const EvaluationContext &context, VariableState &target)
{
    if (!context.dataLayouts)
        return std::nullopt;
    for (std::size_t index = 0; index < context.dataLayouts->size(); ++index) {
        const DataLayout &plan = context.dataLayouts->at(index);
        auto value = context.readData ? context.readData(index, context.time) : std::nullopt;
        if (!value)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Cannot read Data variable: " + QString::number(index),
                "simulation-data-read", {}};
        target.value(plan.ownerSlot) = std::move(*value);
#ifdef QT_DEBUG
        target.initialized[plan.ownerSlot] = true;
#endif
    }
    return std::nullopt;
}

std::optional<SimulationIssue> evaluateScheduled(const SimulationFormulaEnvironment &runtime,
    SimulationExecutionContext &resolved, QVector<DelayPlan> &delayPlans,
    QVector<ConveyorStatePlan> &conveyorPlans, const QVector<SimulationTask> &tasks,
    double time, double timeStep, VariableState &target, DelayState &delays, IntegratedStateState &integrated,
    QueueRunState &queues, ConveyorRunState &conveyors, double &evaluationTime, bool restorePreviousTime = false,
    const SimulationStepInputs *stepInputs = nullptr)
{
    QDS_DELAY_PROFILE(qds_delay_profile::Phase::Scheduled);
    EvaluationContext &context = runtime.evaluation;
    evaluationTime = time;
    context.time = time;
    context.timeStep = timeStep;
    context.depreciationSampling = !restorePreviousTime;
    context.irrSampling = !restorePreviousTime;
    selectSimulationState(resolved, target, delays, integrated, queues, conveyors);
    if (const auto issue = sampleDataValues(context, target))
        return issue;
    delays.touched.fill(false);
    conveyors.touched.fill(false);
    for (ConveyorStatePlan &plan : conveyorPlans)
        plan.timeArgumentValid = false;
    for (DelayPlan &plan : delayPlans)
        plan.timeArgumentValid = false;
    for (const SimulationTask &task : tasks) {
        if (task.kind == SimulationTaskKind::EvaluateVariable) {
            context.combinedDelayState = -1;
            if (stepInputs && stepInputs->contains(task.variable))
                continue;
            if (const auto issue = evaluateVariable(runtime, task.variable, target))
                return issue;
            continue;
        }
        if (task.kind == SimulationTaskKind::EvaluateAndSampleDelay) {
            context.combinedDelayState = static_cast<int>(task.delay);
            if (stepInputs && stepInputs->contains(task.variable))
                continue;
            if (const auto issue = evaluateVariable(runtime, task.variable, target))
                return issue;
            continue;
        }
        if (task.kind == SimulationTaskKind::SolveSimultaneous) {
            context.combinedDelayState = -1;
            if (const auto issue = solveSimultaneousGroup(runtime, resolved, task.group, target, time, restorePreviousTime, stepInputs))
                return issue;
            continue;
        }
        if (task.kind == SimulationTaskKind::SolveFindZero) {
            context.combinedDelayState = -1;
            if (task.group < resolved.findZeroGroups->size() && stepInputs
                && stepInputs->contains((*resolved.findZeroGroups)[task.group].ownerSlot))
                continue;
            if (const auto issue = solveFindZeroGroup(runtime, resolved, task.group, target, restorePreviousTime, stepInputs))
                return issue;
            continue;
        }
        if (task.kind == SimulationTaskKind::SampleConveyorInput) {
            if (task.delay >= conveyorPlans.size())
                return SimulationIssue {0, IssueSeverity::Error, "Invalid conveyor sampling task", "simulation-evaluation", {}};
            ConveyorStatePlan &plan = conveyorPlans[task.delay];
            if (stepInputs && stepInputs->contains(plan.ownerSlot))
                continue;
            const EntityId id = plan.owner;
            const ExpandedVariable *element = runtime.model.find(id);
            if (!element || !plan.call)
                return SimulationIssue {id, IssueSeverity::Error, "Conveyor sampling task is not bound", "simulation-evaluation", {}};
            context.scope = {};
            const auto layout = runtime.arrayLayouts.constFind(id);
            if (layout != runtime.arrayLayouts.constEnd())
                context.scope = {layout->dimensions(), {}, element->nameKey()};
            context.combinedDelayState = -1;
            context.delaySampling = true;
            const EvaluationResult evaluated = evaluateFormula(plan.call, context);
            context.delaySampling = false;
            if (!evaluated.value)
                return userModelIssue(runtime.model,
                SimulationIssue {id, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan});
            if (!finiteValue(*evaluated.value))
                return SimulationIssue {id, IssueSeverity::Error, "Conveyor sampling produced a non-finite value",
                    "non-finite-simulation-value", {}};
            continue;
        }
        if (task.delay >= delayPlans.size())
            return SimulationIssue {0, IssueSeverity::Error, "Invalid delay sampling task", "simulation-evaluation", {}};
        DelayPlan &plan = delayPlans[task.delay];
        if (stepInputs && stepInputs->contains(plan.ownerSlot))
            continue;
        const EntityId id = plan.owner;
        const ExpandedVariable *element = runtime.model.find(id);
        if (!element || !plan.call)
            return SimulationIssue {id, IssueSeverity::Error, "Delay sampling task is not bound", "simulation-evaluation", {}};
        context.scope = {};
        const auto layout = runtime.arrayLayouts.constFind(id);
        if (layout != runtime.arrayLayouts.constEnd())
            context.scope = {layout->dimensions(), {}, element->nameKey()};
        context.combinedDelayState = -1;
        context.delaySampling = true;
        const EvaluationResult evaluated = evaluateFormula(plan.call, context);
        context.delaySampling = false;
        if (!evaluated.value)
            return userModelIssue(runtime.model,
                SimulationIssue {id, IssueSeverity::Error, evaluated.error, "simulation-evaluation", evaluated.errorSpan});
        if (!finiteValue(*evaluated.value))
            return SimulationIssue {id, IssueSeverity::Error, "Delay sampling produced a non-finite value",
                "non-finite-simulation-value", {}};
    }
    return std::nullopt;
}

template <typename Action>
std::optional<SimulationIssue> forEachCachedValueInFormula(const CompiledFormula &formula, const Formula &source,
    CachedValueKind kind, const ExpandedVariable *element, const Action &action)
{
    const auto &calls = kind == CachedValueKind::Previous ? formula.previousCalls() : formula.initialCalls();
    for (const CachedValueNode *call : calls) {
        if (const auto issue = action(call, element, source))
            return *issue;
    }
    return std::nullopt;
}

template <typename Action>
std::optional<SimulationIssue> forEachCachedValueCall(const SimulationFormulaEnvironment &runtime,
    const QVector<StateSlot> &order, CachedValueKind kind, const Action &action)
{
    EvaluationContext &context = runtime.evaluation;
    for (const StateSlot stateSlot : order) {
        const EntityId id = runtime.outputOrder[stateSlot];
        const auto compiled = runtime.formulas.find(id);
        if (compiled == runtime.formulas.end())
            continue;
        const auto *element = runtime.model.find(id);
        if (!element)
            continue;
        const auto &calls = kind == CachedValueKind::Previous
            ? compiled->second.formula.previousCalls() : compiled->second.formula.initialCalls();
        if (calls.isEmpty() && std::all_of(compiled->second.elements.begin(), compiled->second.elements.end(),
                [](const CompiledArrayElementFormula &entry) { return entry.formula.previousCalls().isEmpty()
                    && entry.formula.initialCalls().isEmpty(); }))
            continue;
        context.scope = {};
        const Formula &source = element->kind() == ElementKind::Stock ? element->initialFormula() : element->formula();
        if (const auto issue = forEachCachedValueInFormula(compiled->second.formula, source, kind, element, action))
            return *issue;
        const auto layout = runtime.arrayLayouts.constFind(id);
        for (std::size_t index = 0; index < compiled->second.elements.size(); ++index) {
            const CompiledArrayElementFormula &entry = compiled->second.elements[index];
            if (layout == runtime.arrayLayouts.constEnd())
                return SimulationIssue {id, IssueSeverity::Error, "Array shape is invalid or too large",
                    "invalid-simulation-array-shape", {}};
            const auto flat = layout->flatIndex(entry.indices);
            if (!flat)
                return SimulationIssue {id, IssueSeverity::Error, "Array element index is invalid",
                    "invalid-array-element-index", {}};
            context.scope = {layout->dimensions(), entry.indices, element->nameKey(), *flat};
            if (const auto issue = forEachCachedValueInFormula(entry.formula,
                    element->elementEquations()[index].formula(), kind, element, action))
                return *issue;
        }
    }
    return std::nullopt;
}

std::optional<SimulationIssue> initializeRemainingInitialCalls(const SimulationFormulaEnvironment &runtime,
    const QVector<StateSlot> &order)
{
    return forEachCachedValueCall(runtime, order, CachedValueKind::Initial,
        [&runtime](const CachedValueNode *call, const ExpandedVariable *element,
            const Formula &source) -> std::optional<SimulationIssue> {
            const EvaluationResult initialized = evaluateFormula(call, runtime.evaluation);
            if (!initialized.value) {
                return userModelIssue(runtime.model, SimulationIssue {element->id(), IssueSeverity::Error,
                    initialized.error, "simulation-evaluation", initialized.errorSpan}, &source);
            }
            return std::nullopt;
        });
}

std::optional<SimulationIssue> advancePreviousValues(const SimulationFormulaEnvironment &runtime,
    const QVector<StateSlot> &order)
{
    return forEachCachedValueCall(runtime, order, CachedValueKind::Previous,
        [&runtime](const CachedValueNode *call, const ExpandedVariable *element,
            const Formula &source) -> std::optional<SimulationIssue> {
            EvaluationContext &context = runtime.evaluation;
            const EvaluationResult input = evaluateFormula(call->argument(0), context);
            if (!input.value)
                return userModelIssue(runtime.model, SimulationIssue {element->id(), IssueSeverity::Error,
                    input.error, "simulation-evaluation", input.errorSpan}, &source);
            CachedValuePlan &plan = (*context.cachedValuePlans)[call->state()];
            if (!ensureCachedValueShape(plan, *input.value, *context.cachedValuePlans,
                    *context.cachedValues, *context.cachedValueInitialized))
                return SimulationIssue {element->id(), IssueSeverity::Error, "PREVIOUS array shape is invalid or changed",
                    "simulation-evaluation", {}};
            for (std::size_t flat = 0; flat < plan.count; ++flat) {
                SimulationIssue issue;
                const auto value = evaluatedScalar(input, plan.dimensions, ArrayStorage::coordinates(flat, plan.shape),
                    element->id(), issue);
                if (!value)
                    return userModelIssue(runtime.model, issue, &source);
                const std::size_t slot = plan.base + flat;
                (*context.cachedValues)[slot] = *value;
                (*context.cachedValueInitialized)[slot] = true;
            }
            return std::nullopt;
        });
}

std::optional<SimulationIssue> advanceIrrs(const SimulationFormulaEnvironment &runtime,
    const QVector<IrrPlan> &plans, QVector<IrrState> &states, double time, double timeStep)
{
    for (int index = 0; index < plans.size(); ++index) {
        const IrrPlan &plan = plans[index];
        if (index >= states.size() || states[index].elements.size() != static_cast<int>(plan.count))
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid INTERNAL RATE OF RETURN run state",
                "simulation-evaluation", {}};
        for (IrrElementState &element : states[index].elements) {
            const QString error = advanceIrrElement(element, time, timeStep);
            if (!error.isEmpty())
                return userModelIssue(runtime.model,
                    SimulationIssue {plan.owner, IssueSeverity::Error, error, "simulation-evaluation", plan.call->span()});
        }
    }
    return std::nullopt;
}

std::optional<SimulationIssue> advanceDepreciations(const SimulationFormulaEnvironment &runtime,
    const QVector<DepreciationPlan> &plans, QVector<DepreciationState> &states, double time, double timeStep)
{
    for (int index = 0; index < plans.size(); ++index) {
        const DepreciationPlan &plan = plans[index];
        if (index >= states.size() || states[index].elements.size() != static_cast<int>(plan.count))
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid DEPRECIATE run state",
                "simulation-evaluation", {}};
        for (DepreciationElementState &element : states[index].elements) {
            const QString error = advanceDepreciationElement(element, time, timeStep);
            if (!error.isEmpty())
                return userModelIssue(runtime.model,
                    SimulationIssue {plan.owner, IssueSeverity::Error, error, "simulation-evaluation", plan.call->span()});
        }
    }
    return std::nullopt;
}

std::optional<SimulationIssue> advanceNetPresentValues(const SimulationFormulaEnvironment &runtime,
    const QVector<IntegratedStatePlan> &integratedStatePlans, IntegratedStateState &state, double actualDt)
{
    EvaluationContext &context = runtime.evaluation;
    for (const IntegratedStatePlan &plan : integratedStatePlans) {
        if (plan.call->integratedStateKind() != IntegratedStateKind::Npv
            && plan.call->integratedStateKind() != IntegratedStateKind::Npve)
            continue;
        context.scope = {plan.dimensions, {}, runtime.model.find(plan.owner)->nameKey()};
        const EvaluationResult rate = evaluateFormula(plan.call->argument(1), context);
        if (!rate.value)
            return userModelIssue(runtime.model,
                SimulationIssue {plan.owner, IssueSeverity::Error, rate.error, "simulation-evaluation", rate.errorSpan});
        for (std::size_t flat = 0; flat < plan.count; ++flat) {
            const QVector<std::size_t> indices = ArrayStorage::coordinates(flat, plan.shape);
            context.scope = {plan.dimensions, indices, runtime.model.find(plan.owner)->nameKey(), flat};
            SimulationIssue issue;
            const auto discount = evaluatedScalar(rate, plan.dimensions, indices, plan.owner, issue);
            if (!discount)
                return userModelIssue(runtime.model, issue);
            const std::size_t slot = plan.base + flat;
            const double stream = state.inputs[slot];
            const double factor = state.discountFactors[slot];
            if (!std::isfinite(stream) || !std::isfinite(*discount) || !std::isfinite(factor)
                || isMissingValue(stream) || isMissingValue(*discount) || isMissingValue(factor)
                || 1.0 + *discount * actualDt == 0.0)
                return userModelIssue(runtime.model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "Invalid NPV stream or discount rate", "simulation-evaluation", plan.call->span()});
            state.values[slot] += stream * factor * actualDt;
            state.discountFactors[slot] = factor / (1.0 + *discount * actualDt);
            if (!std::isfinite(state.values[slot]) || !std::isfinite(state.discountFactors[slot])
                || isMissingValue(state.values[slot]) || isMissingValue(state.discountFactors[slot]))
                return userModelIssue(runtime.model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "NPV produced a non-finite state", "non-finite-simulation-value", plan.call->span()});
        }
    }
    return std::nullopt;
}

std::optional<SimulationIssue> advanceQueues(const SimulationFormulaEnvironment &runtime,
    QVector<QueueStatePlan> &queuePlans, QueueRunState &queues, double actualDt)
{
    EvaluationContext &context = runtime.evaluation;
    for (const QueueStatePlan &plan : queuePlans) {
        if (!plan.call)
            continue;
        if (plan.call->queueStateKind() == QueueStateKind::DelayBatch) {
            const EvaluationResult input = evaluateFormula(plan.call->argument(0), context);
            if (!input.value)
                return userModelIssue(runtime.model,
                    SimulationIssue {plan.owner, IssueSeverity::Error, input.error, "simulation-evaluation", input.errorSpan});
            const auto layout = runtime.arrayLayouts.constFind(plan.owner);
            for (std::size_t flat = 0; flat < plan.count; ++flat) {
                SimulationIssue issue;
                const auto indices = layout == runtime.arrayLayouts.constEnd()
                    ? QVector<std::size_t> {} : ArrayStorage::coordinates(flat, layout->shape());
                const auto dimensions = layout == runtime.arrayLayouts.constEnd()
                    ? QVector<QString> {} : layout->dimensions();
                const auto literalValue = evaluatedScalar(input, dimensions, indices, plan.owner, issue);
                if (!literalValue)
                    return userModelIssue(runtime.model, issue);
                if (!queues.initialized.at(plan.base + flat) || !std::isfinite(*literalValue) || isMissingValue(*literalValue))
                    return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid DELAY BATCH input",
                        "simulation-evaluation", {}};
                DelayBatchState &state = queues.batches[plan.base + flat];
                state.backlog += *literalValue * actualDt;
                if (!std::isfinite(state.backlog))
                    return SimulationIssue {plan.owner, IssueSeverity::Error, "DELAY BATCH produced a non-finite backlog",
                        "non-finite-simulation-value", {}};
            }
            continue;
        }
        if (plan.call->queueStateKind() != QueueStateKind::Fifo)
            continue;
        const EvaluationResult inflow = evaluateFormula(plan.call->argument(0), context);
        if (!inflow.value)
            return userModelIssue(runtime.model,
                SimulationIssue {plan.owner, IssueSeverity::Error, inflow.error, "simulation-evaluation", inflow.errorSpan});
        const EvaluationResult outflow = evaluateFormula(plan.call->argument(1), context);
        if (!outflow.value)
            return userModelIssue(runtime.model,
                SimulationIssue {plan.owner, IssueSeverity::Error, outflow.error, "simulation-evaluation", outflow.errorSpan});
        const auto layout = runtime.arrayLayouts.constFind(plan.owner);
        for (std::size_t flat = 0; flat < plan.count; ++flat) {
            SimulationIssue issue;
            const auto indices = layout == runtime.arrayLayouts.constEnd()
                ? QVector<std::size_t> {} : ArrayStorage::coordinates(flat, layout->shape());
            const auto input = evaluatedScalar(inflow, layout == runtime.arrayLayouts.constEnd()
                ? QVector<QString> {} : layout->dimensions(), indices, plan.owner, issue);
            if (!input)
                return userModelIssue(runtime.model, issue);
            const auto output = evaluatedScalar(outflow, layout == runtime.arrayLayouts.constEnd()
                ? QVector<QString> {} : layout->dimensions(), indices, plan.owner, issue);
            if (!output)
                return userModelIssue(runtime.model, issue);
            if (!input || !output || !std::isfinite(*input) || !std::isfinite(*output)
                || isMissingValue(*input) || isMissingValue(*output) || !queues.initialized.at(plan.base + flat))
                return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid queue flow parameters",
                    "simulation-evaluation", {}};
            const double inputRate = std::max(0.0, *input) + std::max(0.0, -*output);
            const double outputRate = std::max(0.0, *output) + std::max(0.0, -*input);
            queues.totals[plan.base + flat] += (inputRate - outputRate) * actualDt;
            QVector<double> &contents = queues.contents[plan.base + flat];
            double remaining = outputRate;
            for (int index = 0; index < contents.size() && remaining > 0.0; ++index) {
                const double amount = std::min(contents[index], remaining);
                contents[index] -= amount;
                remaining -= amount;
            }
            for (int index = 0; index + 1 < contents.size(); ++index)
                contents[index] = contents[index + 1];
            if (!contents.isEmpty())
                contents.back() = inputRate;
        }
    }
    return std::nullopt;
}

void integratedRates(const SimulationFormulaEnvironment &runtime,
    const QVector<IntegratedStatePlan> &integratedStatePlans, IntegratedRateResult &result)
{
    result.values.clear();
    result.issue.reset();
    EvaluationContext &context = runtime.evaluation;
    const std::size_t count = integratedStatePlans.isEmpty() ? 0
        : integratedStatePlans.back().base + integratedStatePlans.back().count;
    result.values.fill(0.0, count);
    QVector<std::size_t> indices;
    for (const IntegratedStatePlan &plan : integratedStatePlans) {
        const auto *element = runtime.model.find(plan.owner);
        if (!element) {
            result.issue = SimulationIssue {plan.owner, IssueSeverity::Error,
                "Integrated state variable no longer exists", "missing-simulation-variable", {}};
            return;
        }
        const auto layout = runtime.arrayLayouts.constFind(plan.owner);
        if (indices.size() != plan.dimensions.size())
            indices.fill(0, plan.dimensions.size());
        for (std::size_t logicalFlat = 0; logicalFlat < plan.count; ++logicalFlat) {
            const std::size_t flat = layout == runtime.arrayLayouts.constEnd()
                ? logicalFlat : layout->flatIndex(logicalFlat);
            const std::size_t slot = plan.base + flat;
            if (plan.call->integratedStateKind() == IntegratedStateKind::Npv
                || plan.call->integratedStateKind() == IntegratedStateKind::Npve)
                continue;
            context.scope = {plan.dimensions, indices, element->nameKey(), flat};
            double rate = 0.0;
            if (plan.call->integratedStateKind() == IntegratedStateKind::Integral) {
                const EvaluationResult evaluated = evaluateFormula(plan.call->argument(0), context);
                SimulationIssue issue;
                const auto value = evaluatedScalar(evaluated, plan.dimensions, indices, plan.owner, issue);
                if (!value) {
                    result.issue = userModelIssue(runtime.model, issue);
                    return;
                }
                rate = *value;
                if (!std::isfinite(rate) || isMissingValue(rate)) {
                    result.issue = userModelIssue(runtime.model, SimulationIssue {plan.owner, IssueSeverity::Error,
                        "Invalid integrated state rate", "simulation-evaluation", plan.call->span()});
                    return;
                }
            } else {
                rate = (context.integratedStateInputs->at(slot) - context.integratedStateValues->at(slot))
                    / context.integratedStateAverageTimes->at(slot);
            }
            result.values[slot] = rate;
            advanceIndices(indices, plan.shape);
        }
    }
}

template <typename RateFor>
void advanceIntegrated(const QVector<IntegratedStatePlan> &integratedStatePlans,
    IntegratedStateState &state, VariableState &targets, double factor, const RateFor &rateFor)
{
    for (const IntegratedStatePlan &plan : integratedStatePlans) {
        if (plan.call->integratedStateKind() == IntegratedStateKind::Npv
            || plan.call->integratedStateKind() == IntegratedStateKind::Npve)
            continue;
        ArrayValue arrayOutput;
        if (plan.call->integratedStateKind() == IntegratedStateKind::Integral && plan.count > 1)
            arrayOutput = std::get<ArrayValue>(targets.value(plan.ownerSlot));
        for (std::size_t element = 0; element < plan.count; ++element) {
            const std::size_t slot = plan.base + element;
            const Value rate = rateFor(slot, state.values[slot]);
            state.values[slot] = std::get<double>(integratedValue(state.values[slot], rate, factor));
            if (plan.call->integratedStateKind() == IntegratedStateKind::Integral) {
                if (plan.count == 1)
                    targets.value(plan.ownerSlot) = state.values[slot];
                else
                    arrayOutput.values()[element] = state.values[slot];
            }
        }
        if (plan.call->integratedStateKind() == IntegratedStateKind::Integral && plan.count > 1)
            targets.value(plan.ownerSlot) = std::move(arrayOutput);
    }
}

std::optional<SimulationIssue> advanceArrayShifts(const QVector<ArrayShiftPlan> &plans,
    const QVector<IntegratedStatePlan> &integratedPlans, const ExpandedModel &model,
    EvaluationContext &context, VariableState &targetValues, IntegratedStateState &targetIntegrated,
    QVector<double> &outputs)
{
    for (const ArrayShiftPlan &plan : plans) {
        if (!plan.call)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Array shift is not bound", "simulation-evaluation", {}};
        const ExpandedVariable *owner = model.find(plan.owner);
        if (!owner)
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Array shift owner no longer exists",
                "missing-simulation-variable", {}};
        auto *target = std::get_if<ArrayValue>(&targetValues.value(plan.targetSlot));
        if (!target || !ArrayStorage::sameLayout(target->dimensions(), target->shape(),
                plan.targetDimensions, plan.targetShape))
            return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid SHIFT IF TRUE target layout",
                "invalid-array-shift-target", {}};
        const IntegratedStatePlan *integrated = nullptr;
        if (plan.targetIntegrated) {
            for (const IntegratedStatePlan &candidate : integratedPlans) {
                if (candidate.owner == plan.target && candidate.call
                    && candidate.call->integratedStateKind() == IntegratedStateKind::Integral) {
                    integrated = &candidate;
                    break;
                }
            }
            if (!integrated || integrated->count != target->values().size())
                return SimulationIssue {plan.owner, IssueSeverity::Error, "Invalid INTEG shift target state",
                    "invalid-array-shift-target", {}};
        }
        context.scope = {plan.dimensions, {}, owner->nameKey()};
        ArraySelectionResult selection = resolveArraySelection(plan.call->argument(0), *target, context);
        if (!selection.error.isEmpty())
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, selection.error,
                "simulation-evaluation", selection.errorSpan});
        if (!selection.valid)
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                "Invalid SHIFT IF TRUE target selection", "invalid-array-shift-target", plan.call->argument(0)->span()});
        QVector<QString> selectedDimensions;
        QVector<std::size_t> selectedShape;
        const std::size_t lastDimension = plan.targetShape.size() - 1;
        for (std::size_t position = 0; position < lastDimension; ++position) {
            const ArraySelectionItem &item = selection.selections[position];
            if (!item.preserve)
                continue;
            selectedDimensions.push_back(plan.targetDimensions[position]);
            selectedShape.push_back(item.end - item.begin + 1);
        }
        if (!ArrayStorage::compatibleDimensions(selectedDimensions, selectedShape, plan.dimensions, plan.shape))
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                "SHIFT IF TRUE output dimensions do not match the target",
                "invalid-array-shift-target", plan.call->argument(0)->span()});

        EvaluationResult condition = evaluateFormula(plan.call->argument(1), context);
        if (!condition.value)
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, condition.error,
                "simulation-evaluation", condition.errorSpan});
        EvaluationResult size = evaluateFormula(plan.call->argument(2), context);
        if (!size.value)
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, size.error,
                "simulation-evaluation", size.errorSpan});
        EvaluationResult accum = evaluateFormula(plan.call->argument(3), context);
        if (!accum.value)
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, accum.error,
                "simulation-evaluation", accum.errorSpan});
        EvaluationResult inval = evaluateFormula(plan.call->argument(4), context);
        if (!inval.value)
            return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, inval.error,
                "simulation-evaluation", inval.errorSpan});

        const QVector<std::size_t> targetStrides = ArrayStorage::strides(plan.targetShape);
        QVector<double> *editable = nullptr;
        for (std::size_t flat = 0; flat < plan.count; ++flat) {
            const QVector<std::size_t> indices = ArrayStorage::coordinates(flat, plan.shape);
            context.scope = {plan.dimensions, indices, owner->nameKey(), flat};
            SimulationIssue issue;
            const auto conditionValue = evaluatedScalar(condition, plan.dimensions, indices, plan.owner, issue);
            if (!conditionValue)
                return userModelIssue(model, issue);
            const auto sizeValue = evaluatedScalar(size, plan.dimensions, indices, plan.owner, issue);
            if (!sizeValue)
                return userModelIssue(model, issue);
            const auto accumValue = evaluatedScalar(accum, plan.dimensions, indices, plan.owner, issue);
            if (!accumValue)
                return userModelIssue(model, issue);
            const auto invalValue = evaluatedScalar(inval, plan.dimensions, indices, plan.owner, issue);
            if (!invalValue)
                return userModelIssue(model, issue);
            if (!std::isfinite(*conditionValue) || !std::isfinite(*sizeValue) || !std::isfinite(*accumValue)
                || !std::isfinite(*invalValue) || isMissingValue(*conditionValue) || isMissingValue(*sizeValue)
                || isMissingValue(*accumValue) || isMissingValue(*invalValue))
                return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "Invalid SHIFT IF TRUE runtime parameters", "simulation-evaluation", plan.call->span()});
            outputs[plan.base + flat] = 0.0;
            if (*conditionValue == 0.0)
                continue;
            if (*sizeValue < 1.0 || std::floor(*sizeValue) != *sizeValue)
                return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "SHIFT IF TRUE size must be a positive integer",
                    "invalid-array-shift-size", plan.call->argument(2)->span()});
            selection = resolveArraySelection(plan.call->argument(0), *target, context);
            if (!selection.error.isEmpty())
                return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error, selection.error,
                    "simulation-evaluation", selection.errorSpan});
            if (!selection.valid)
                return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "Invalid SHIFT IF TRUE target selection", "invalid-array-shift-target",
                    plan.call->argument(0)->span()});
            std::size_t start = 0;
            for (std::size_t position = 0; position < lastDimension; ++position) {
                ArraySelectionItem item = selection.selections[position];
                if (item.preserve) {
                    const int ownerPosition = plan.dimensions.indexOf(plan.targetDimensions[position]);
                    if (ownerPosition < 0)
                        return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                            "Invalid SHIFT IF TRUE outer dimension", "invalid-array-shift-target",
                            plan.call->argument(0)->span()});
                    const std::size_t coordinate = indices[ownerPosition];
                    if (coordinate < item.begin || coordinate > item.end)
                        return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                            "SHIFT IF TRUE target is out of range", "invalid-array-shift-target",
                            plan.call->argument(0)->span()});
                    item.begin = coordinate;
                }
                start += item.begin * targetStrides[position];
            }
            const std::size_t first = selection.selections[lastDimension].begin;
            const std::size_t count = static_cast<std::size_t>(*sizeValue);
            if (first > plan.targetShape[lastDimension] || count > plan.targetShape[lastDimension] - first)
                return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                    "SHIFT IF TRUE size exceeds the rightmost dimension",
                    "invalid-array-shift-size", plan.call->argument(2)->span()});
            start += first;
            const std::size_t end = start + count;
            const QVector<double> &currentTargetValues = std::as_const(*target).values();
            for (std::size_t index = start; index < end; ++index) {
                if (isMissingValue(currentTargetValues[index]))
                    return userModelIssue(model, SimulationIssue {plan.owner, IssueSeverity::Error,
                        "SHIFT IF TRUE target contains NA", "simulation-evaluation", plan.call->argument(0)->span()});
            }
            if (!editable)
                editable = &target->values();
            const double removed = (*editable)[end - 1];
            const bool accumulate = *accumValue != 0.0;
            for (std::size_t index = end; index-- > start + 1;) {
                if (accumulate && index == end - 1)
                    (*editable)[index] += (*editable)[index - 1];
                else
                    (*editable)[index] = (*editable)[index - 1];
            }
            (*editable)[start] = *invalValue;
            if (integrated) {
                for (std::size_t index = start; index < end; ++index)
                    targetIntegrated.values[integrated->base + index] = (*editable)[index];
            }
            if (!accumulate)
                outputs[plan.base + flat] = removed;
        }
    }
    context.scope = {};
    return std::nullopt;
}

} // namespace

class SimulationBinder
{
public:
    SimulationBinder(ExpandedModel &model, SimulationPlan &plan)
        : m_model(model)
        , m_plan(plan)
    {
        for (int index = 0; index < planData(m_plan).m_dataLayouts.size(); ++index)
            m_dataIndices.insert(planData(m_plan).m_dataLayouts[index].owner, static_cast<std::size_t>(index));
        for (const ExpandedVariable &element : m_model.variables()) {
            const Formula &definition = element.kind() == ElementKind::Stock ? element.initialFormula() : element.formula();
            if (hasCallNamed(definition.root(), QStringLiteral("queue_fifo")))
                m_queueOwners.insert(element.id(), m_queueOwners.size());
        }
    }

    const QSet<EntityId> &integralOwners() const { return m_integralOwners; }
    const QSet<EntityId> &simultaneousOwners() const { return m_simultaneousOwners; }
    const QSet<EntityId> &findZeroOwners() const { return m_findZeroOwners; }
    const FindZeroNode *findZeroNode(EntityId owner) const { return m_findZeroNodes.value(owner, nullptr); }
    void setFindZeroGroup(EntityId owner, std::size_t group)
    {
        if (FindZeroNode *node = m_findZeroNodes.value(owner, nullptr))
            node->setGroup(group);
    }
    void setSimultaneousGroup(EntityId owner, std::size_t group)
    {
        if (SimultaneousNode *node = m_simultaneousNodes.value(owner, nullptr))
            node->setGroup(group);
    }
    bool requiresSplitScheduling() const { return m_requiresSplitScheduling; }

    bool compile(SimulationCompileResult &result)
    {
        m_result = &result;
        m_owner = 0;
        m_assertionOwner.clear();
        for (const ExpandedVariable &element : m_model.variables()) {
            if (element.kind() == ElementKind::Lookup || element.kind() == ElementKind::Data
                || m_plan.scalarLiteralTargetKind(element.id()))
                continue;
            m_owner = element.id();
            m_arrayCount = 1;
            m_dimensions.clear();
            m_shape.clear();
            const auto targetLayout = planData(m_plan).m_arrayLayouts.constFind(element.id());
            if (targetLayout != planData(m_plan).m_arrayLayouts.constEnd()) {
                m_arrayCount = targetLayout->count();
                m_dimensions = targetLayout->dimensions();
                m_shape = targetLayout->shape();
            }
            CompiledElementFormula compiled;
            const auto inlineLookup = planData(m_plan).m_lookupIndices.constFind(element.id());
            if (inlineLookup != planData(m_plan).m_lookupIndices.constEnd())
                compiled.inlineLookup = inlineLookup.value();
            const Formula &definition = element.kind() == ElementKind::Stock ? element.initialFormula() : element.formula();
            if (!checkStatefulPlacement(definition, element.nameKey(), result))
                return false;
            compiled.formula = compileFormula(definition);
            if (!checkFormula(definition, compiled.formula, element.nameKey(), result))
                return false;
            for (const ArrayElementFormula &entry : element.elementEquations()) {
                if (!checkStatefulPlacement(entry.formula(), element.nameKey(), result))
                    return false;
                CompiledArrayElementFormula compiledEntry;
                compiledEntry.indices = entry.indices();
                m_inElementEquation = true;
                compiledEntry.formula = compileFormula(entry.formula());
                m_inElementEquation = false;
                if (!checkFormula(entry.formula(), compiledEntry.formula, element.nameKey(), result))
                    return false;
                    compiled.elements.push_back(std::move(compiledEntry));
            }
            planData(m_plan).m_formulas.emplace(element.id(), std::move(compiled));
        }
        planData(m_plan).m_delaySlots = m_delaySlots;
        planData(m_plan).m_cachedValueSlots = m_cachedValueSlots;
        planData(m_plan).m_integratedStateSlots = m_integratedStateSlots;
        planData(m_plan).m_arrayShiftSlots = m_arrayShiftSlots;
        planData(m_plan).m_conveyorSlots = m_conveyorSlots;
        planData(m_plan).m_queueSlots = m_queueSlots;
        return true;
    }

    CompiledFormula compileAssertion(const Formula &formula, const QString &owner, SimulationCompileResult &result)
    {
        m_result = &result;
        m_owner = 0;
        m_assertionOwner = owner;
        m_arrayCount = 1;
        m_dimensions.clear();
        m_shape.clear();
        m_inElementEquation = false;
        CompiledFormula compiled = compileFormula(formula);
        if (formula.root() && !compiled.root())
            addIssue(result, owner, QCoreApplication::translate("Simulation", "Failed to bind assertion formula"), "simulation-binding", formula.root()->span());
        return compiled;
    }

private:
    std::unique_ptr<CachedValueNode> cachedValue(QString nameKey, CachedValueKind kind,
        std::vector<std::unique_ptr<FormulaNode>> arguments, SourceSpan span)
    {
        const std::size_t index = planData(m_plan).m_cachedValues.size();
        const std::size_t base = m_cachedValueSlots;
        if (m_arrayCount > std::numeric_limits<std::size_t>::max() - base) {
            addIssue(*m_result, QString(), "Cached value state size overflows storage",
                "simulation-state-overflow", span);
            return nullptr;
        }
        m_cachedValueSlots += m_arrayCount;
        planData(m_plan).m_cachedValues.push_back({m_arrayCount, base, m_dimensions, m_shape});
        return std::make_unique<CachedValueNode>(std::move(nameKey), kind, index, std::move(arguments), span);
    }

    std::unique_ptr<IntegratedStateNode> integratedState(QString nameKey, IntegratedStateKind kind,
        std::vector<std::unique_ptr<FormulaNode>> arguments, SourceSpan span)
    {
        const std::size_t index = planData(m_plan).m_integratedStates.size();
        const std::size_t base = m_integratedStateSlots;
        if (m_arrayCount > std::numeric_limits<std::size_t>::max() - base) {
            addIssue(*m_result, ownerName(), "Integrated state size overflows storage", "simulation-state-overflow", span);
            return nullptr;
        }
        m_integratedStateSlots += m_arrayCount;
        planData(m_plan).m_integratedStates.push_back({m_owner, nullptr, planData(m_plan).m_stateSlots.value(m_owner),
            m_arrayCount, base, m_dimensions, m_shape});
        auto compiled = std::make_unique<IntegratedStateNode>(std::move(nameKey), kind, index,
            std::move(arguments), span);
        planData(m_plan).m_integratedStates.back().call = compiled.get();
        if (kind == IntegratedStateKind::Integral)
            m_integralOwners.insert(m_owner);
        return compiled;
    }

    std::unique_ptr<ArrayShiftNode> arrayShift(QString nameKey,
        std::vector<std::unique_ptr<FormulaNode>> arguments, SourceSpan span)
    {
        if (arguments.size() != 5 || m_inElementEquation) {
            addIssue(*m_result, ownerName(), "SHIFT IF TRUE requires an apply-to-all equation",
                "invalid-array-shift-placement", span);
            return nullptr;
        }
        const FormulaNode *selection = arguments[0].get();
        const FormulaNode *root = selection;
        if (root && root->kind() == FormulaNodeKind::Subscript)
            root = static_cast<const SubscriptNode *>(root)->target();
        const auto *reference = root && root->kind() == FormulaNodeKind::Reference
            ? static_cast<const BoundReferenceNode *>(root) : nullptr;
        const EntityId target = reference && reference->targetKind() == ReferenceTargetKind::ModelVariable
            ? reference->entityId() : EntityId {0};
        const ExpandedVariable *definition = target ? m_model.findByName(reference->nameKey()) : nullptr;
        const auto targetLayout = planData(m_plan).m_arrayLayouts.constFind(target);
        const bool integrated = definition && definition->kind() != ElementKind::Stock
            && (hasCallNamed(definition->formula().root(), QStringLiteral("integ"))
                || hasCallNamed(definition->formula().root(), QStringLiteral("integr")));
        if (!definition || (definition->kind() != ElementKind::Stock && !integrated)
            || targetLayout == planData(m_plan).m_arrayLayouts.constEnd() || targetLayout->shape().isEmpty()) {
            addIssue(*m_result, ownerName(), "SHIFT IF TRUE requires a Stock or INTEG array target",
                "invalid-array-shift-target", span);
            return nullptr;
        }
        if (m_arrayShiftTargets.contains(target)) {
            addIssue(*m_result, ownerName(), "Multiple SHIFT IF TRUE calls write the same target",
                "duplicate-array-shift-target", span);
            return nullptr;
        }
        if (m_arrayCount > std::numeric_limits<std::size_t>::max() - m_arrayShiftSlots) {
            addIssue(*m_result, ownerName(), "Array shift state size overflows storage", "simulation-state-overflow", span);
            return nullptr;
        }
        m_arrayShiftTargets.insert(target);
        const std::size_t index = planData(m_plan).m_arrayShifts.size();
        const std::size_t base = m_arrayShiftSlots;
        m_arrayShiftSlots += m_arrayCount;
        planData(m_plan).m_arrayShifts.push_back({m_owner, target, nullptr, planData(m_plan).m_stateSlots.value(m_owner),
            planData(m_plan).m_stateSlots.value(target), integrated, m_arrayCount, base, m_dimensions, m_shape,
            targetLayout->dimensions(), targetLayout->shape()});
        auto compiled = std::make_unique<ArrayShiftNode>(std::move(nameKey), index, target,
            planData(m_plan).m_stateSlots.value(target), std::move(arguments), span);
        planData(m_plan).m_arrayShifts.back().call = compiled.get();
        return compiled;
    }

    std::unique_ptr<ConveyorStateNode> conveyorState(QString nameKey,
        std::vector<std::unique_ptr<FormulaNode>> arguments, SourceSpan span)
    {
        if (arguments.size() != 6)
            return nullptr;
        const FormulaNode *profileNode = arguments[3].get();
        const auto *reference = profileNode && profileNode->kind() == FormulaNodeKind::Reference
            ? static_cast<const ReferenceNode *>(profileNode) : nullptr;
        const ExpandedVariable *profile = reference ? m_model.findByName(reference->nameKey()) : nullptr;
        if (!profile || profile->kind() != ElementKind::Lookup || !profile->hasLookup()) {
            addIssue(*m_result, ownerName(), "DELAY CONVEYOR requires a Lookup initial profile", "invalid-conveyor-profile", span);
            return nullptr;
        }
        const std::size_t profileLookup = planData(m_plan).m_lookupIndices.value(profile->id());
        if (m_arrayCount > std::numeric_limits<std::size_t>::max() / ConveyorStatePlan::maximumOrder) {
            addIssue(*m_result, ownerName(), "Conveyor state size overflows storage", "simulation-state-overflow", span);
            return nullptr;
        }
        const std::size_t index = planData(m_plan).m_conveyors.size();
        const std::size_t base = m_conveyorSlots;
        m_conveyorSlots += m_arrayCount * ConveyorStatePlan::maximumOrder;
        planData(m_plan).m_conveyors.push_back({m_owner, nullptr, planData(m_plan).m_stateSlots.value(m_owner), profileLookup,
            m_arrayCount, base, m_dimensions, m_shape});
        auto compiled = std::make_unique<ConveyorStateNode>(std::move(nameKey), index, std::move(arguments), span);
        planData(m_plan).m_conveyors.back().call = compiled.get();
        return compiled;
    }

    std::unique_ptr<QueueStateNode> queueState(QString nameKey, QueueStateKind kind,
        std::vector<std::unique_ptr<FormulaNode>> arguments, SourceSpan span)
    {
        if (kind != QueueStateKind::Fifo && kind != QueueStateKind::DelayBatch) {
            const FormulaNode *queue = !arguments.empty() ? arguments[0].get() : nullptr;
            const EntityId queueId = queue && queue->kind() == FormulaNodeKind::Reference
                ? static_cast<const BoundReferenceNode *>(queue)->entityId() : EntityId {0};
            const auto found = m_queueOwners.constFind(queueId);
            if (found == m_queueOwners.constEnd()) {
                addIssue(*m_result, ownerName(), "Queue query requires a QUEUE FIFO variable", "invalid-queue-variable", span);
                return nullptr;
            }
            return std::make_unique<QueueStateNode>(std::move(nameKey), kind, found.value(), std::move(arguments), span);
        }
        const std::size_t expectedArguments = kind == QueueStateKind::DelayBatch ? 6 : 5;
        if (arguments.size() != expectedArguments)
            return nullptr;
        std::optional<std::size_t> profileLookup;
        if (kind == QueueStateKind::Fifo) {
            const FormulaNode *profileNode = arguments[2].get();
            const auto *reference = profileNode && profileNode->kind() == FormulaNodeKind::Reference
                ? static_cast<const ReferenceNode *>(profileNode) : nullptr;
            const ExpandedVariable *definition = reference ? m_model.findByName(reference->nameKey()) : nullptr;
            if (!definition || definition->kind() != ElementKind::Lookup || !definition->hasLookup()) {
                addIssue(*m_result, ownerName(), "QUEUE FIFO requires a Lookup age profile", "invalid-queue-profile", span);
                return nullptr;
            }
            profileLookup = planData(m_plan).m_lookupIndices.value(definition->id());
        }
        if (m_arrayCount > std::numeric_limits<std::size_t>::max() - m_queueSlots) {
            addIssue(*m_result, ownerName(), "Queue state size overflows storage", "simulation-state-overflow", span);
            return nullptr;
        }
        const std::size_t index = planData(m_plan).m_queues.size();
        const std::size_t base = m_queueSlots;
        m_queueSlots += m_arrayCount;
        planData(m_plan).m_queues.push_back({m_owner, nullptr, planData(m_plan).m_stateSlots.value(m_owner), profileLookup,
            m_arrayCount, base, m_dimensions, m_shape});
        auto compiled = std::make_unique<QueueStateNode>(std::move(nameKey), kind, index, std::move(arguments), span);
        planData(m_plan).m_queues.back().call = compiled.get();
        return compiled;
    }

    CompiledFormula compileFormula(const Formula &formula)
    {
        m_initialCalls.clear();
        m_previousCalls.clear();
        CompiledFormula compiled(compileNode(formula.root()));
        compiled.m_initialCalls = std::move(m_initialCalls);
        compiled.m_previousCalls = std::move(m_previousCalls);
        m_initialCalls.clear();
        m_previousCalls.clear();
        return compiled;
    }

    bool checkFormula(const Formula &source, const CompiledFormula &compiled, const QString &owner,
        SimulationCompileResult &result)
    {
        if (!source.root() || compiled.root())
            return true;
        addIssue(result, owner, "Failed to bind simulation formula", "simulation-binding", source.root()->span());
        return false;
    }

    std::unique_ptr<FormulaNode> reference(const ReferenceNode &node)
    {
        if (const FunctionSignature *signature = findFunctionSignature(node.nameKey());
            signature && signature->minArguments == 0 && signature->maxArguments == 0) {
            switch (signature->id) {
            case FunctionId::Time:
                return bound(node, ReferenceTargetKind::Time);
            case FunctionId::TimeStep:
                return bound(node, ReferenceTargetKind::TimeStep);
            case FunctionId::InitialTime:
                return bound(node, ReferenceTargetKind::InitialTime);
            case FunctionId::FinalTime:
                return bound(node, ReferenceTargetKind::FinalTime);
            case FunctionId::Pi:
                return bound(node, ReferenceTargetKind::Pi);
            case FunctionId::Infinity:
                return bound(node, ReferenceTargetKind::Infinity);
            default:
                return nullptr;
            }
        }
        const int separator = node.nameKey().indexOf('.');
        if (separator >= 0) {
            const Dimension *dimension = m_model.findDimension(node.nameKey().left(separator));
            const DimensionElement *element = dimension
                ? dimension->findElement(node.nameKey().mid(separator + 1)) : nullptr;
            if (dimension && element) {
                return std::make_unique<BoundReferenceNode>(ReferenceTargetKind::DimensionElement, node.nameKey(), 0,
                    static_cast<std::size_t>(element - dimension->elements.data() + 1), node.span());
            }
        }
        if (m_model.findDimension(node.nameKey()))
            return bound(node, ReferenceTargetKind::Dimension);
        if (const ExpandedVariable *model = m_model.findByName(node.nameKey())) {
            if (model->kind() == ElementKind::Data)
                return bound(node, ReferenceTargetKind::DataVariable, model->id(), m_dataIndices.value(model->id()));
            return bound(node, ReferenceTargetKind::ModelVariable, model->id());
        }
        addIssue(*m_result, ownerName(), "Undefined variable: " + node.nameKey(), "undefined-variable", node.span());
        return nullptr;
    }

    std::unique_ptr<FormulaNode> bound(const ReferenceNode &node, ReferenceTargetKind kind, EntityId variable = 0,
        std::size_t element = 0)
    {
        const StateSlot state = kind == ReferenceTargetKind::ModelVariable
            ? planData(m_plan).m_stateSlots.value(variable) : StateSlot {0};
        return std::make_unique<BoundReferenceNode>(kind, node.nameKey(), state, element, node.span(), variable);
    }

    bool compileOutputTargets(const CallNode &node, QVector<BoundOutputTarget> &targets)
    {
        QSet<QString> unique;
        for (std::size_t position = 0; position < node.outputCount(); ++position) {
            const FormulaNode *output = node.output(position);
            if (output->kind() != FormulaNodeKind::Reference) {
                addIssue(*m_result, ownerName(), "Output argument must be an assignable reference",
                    "invalid-output-target", output->span());
                return false;
            }
            const auto *reference = static_cast<const ReferenceNode *>(output);
            BoundOutputTarget target;
            QString key;
            if (const ExpandedVariable *model = m_model.findByName(reference->nameKey())) {
                target.state = planData(m_plan).m_stateSlots.value(model->id());
                key = QStringLiteral("model:%1").arg(target.state);
            } else {
                addIssue(*m_result, ownerName(), "Unknown output argument: " + reference->nameKey(),
                    "invalid-output-target", reference->span());
                return false;
            }
            if (unique.contains(key)) {
                addIssue(*m_result, ownerName(), "Output argument is used more than once",
                    "duplicate-output-target", reference->span());
                return false;
            }
            unique.insert(key);
            targets.push_back(target);
        }
        return true;
    }

    std::unique_ptr<FormulaNode> simultaneous(const CallNode &node,
        std::vector<std::unique_ptr<FormulaNode>> arguments)
    {
        const ExpandedVariable *owner = static_cast<const ExpandedModel &>(m_model).find(m_owner);
        if (m_arrayCount != 1 || m_inElementEquation || (owner && owner->kind() == ElementKind::Stock)) {
            addIssue(*m_result, ownerName(), "SIMULTANEOUS currently requires scalar non-Stock variables",
                "unsupported-simultaneous-array", node.span());
            return nullptr;
        }
        auto compiled = std::make_unique<SimultaneousNode>(node.nameKey(), std::move(arguments), node.span());
        m_simultaneousOwners.insert(m_owner);
        m_simultaneousNodes.insert(m_owner, compiled.get());
        return compiled;
    }

    std::unique_ptr<FormulaNode> findZero(const CallNode &node,
        std::vector<std::unique_ptr<FormulaNode>> arguments)
    {
        const ExpandedVariable *owner = static_cast<const ExpandedModel &>(m_model).find(m_owner);
        if (m_inElementEquation || (owner && owner->kind() == ElementKind::Stock)) {
            addIssue(*m_result, ownerName(), "FIND ZERO requires a whole non-Stock variable equation",
                "invalid-find-zero-placement", node.span());
            return nullptr;
        }
        const FormulaNode *source = node.argument(1);
        const ReferenceNode *reference = source && source->kind() == FormulaNodeKind::Reference
            ? static_cast<const ReferenceNode *>(source) : nullptr;
        const BoundReferenceNode *boundResidual = reference && arguments[1]->kind() == FormulaNodeKind::Reference
            && static_cast<const ReferenceNode *>(arguments[1].get())->targetKind() == ReferenceTargetKind::ModelVariable
            ? static_cast<const BoundReferenceNode *>(arguments[1].get()) : nullptr;
        const ExpandedVariable *residual = boundResidual
            ? static_cast<const ExpandedModel &>(m_model).find(boundResidual->entityId()) : nullptr;
        if (!residual || residual->kind() == ElementKind::Lookup || residual->kind() == ElementKind::Data
            || residual->kind() == ElementKind::Stock) {
            addIssue(*m_result, ownerName(), "FIND ZERO residual must be an ordinary variable reference",
                "invalid-find-zero-residual", source ? source->span() : node.span());
            return nullptr;
        }
        auto compiled = std::make_unique<FindZeroNode>(node.nameKey(), residual->id(), std::move(arguments), node.span());
        m_findZeroOwners.insert(m_owner);
        m_findZeroNodes.insert(m_owner, compiled.get());
        return compiled;
    }

    std::optional<StateSlot> depreciationArraySlot(const FormulaNode *node)
    {
        if (!node || node->kind() != FormulaNodeKind::Subscript)
            return std::nullopt;
        const auto *subscript = static_cast<const SubscriptNode *>(node);
        if (subscript->indexCount() != 1)
            return std::nullopt;
        const FormulaNode *index = subscript->index(0);
        bool first = index->kind() == FormulaNodeKind::Number
            && static_cast<const NumberNode *>(index)->value() == 1.0;
        if (index->kind() == FormulaNodeKind::DimensionPosition)
            first = static_cast<const DimensionPositionNode *>(index)->position() == 1;
        if (index->kind() == FormulaNodeKind::Reference) {
            const QString name = static_cast<const ReferenceNode *>(index)->nameKey();
            const int separator = name.indexOf('.');
            const Dimension *dimension = separator > 0 ? m_model.findDimension(name.left(separator)) : nullptr;
            const DimensionElement *element = dimension ? dimension->findElement(name.mid(separator + 1)) : nullptr;
            first = dimension && element && element == &dimension->elements.front();
        }
        if (!first)
            return std::nullopt;
        const FormulaNode *target = subscript->target();
        if (!target || target->kind() != FormulaNodeKind::Reference)
            return std::nullopt;
        const auto *reference = static_cast<const ReferenceNode *>(target);
        const ExpandedVariable *model = m_model.findByName(reference->nameKey());
        return model ? std::optional<StateSlot>(planData(m_plan).m_stateSlots.value(model->id())) : std::nullopt;
    }

    std::unique_ptr<FormulaNode> depreciation(const CallNode &node, DepreciationKind kind,
        std::vector<std::unique_ptr<FormulaNode>> arguments)
    {
        const ExpandedVariable *owner = static_cast<const ExpandedModel &>(m_model).find(m_owner);
        if (m_inElementEquation || (owner && owner->kind() == ElementKind::Stock)) {
            addIssue(*m_result, ownerName(), "DEPRECIATE requires a whole non-Stock variable equation",
                "invalid-depreciation-placement", node.span());
            return nullptr;
        }
        std::optional<StateSlot> scheduleSlot;
        std::optional<StateSlot> initialSlot;
        if (kind == DepreciationKind::BySchedule) {
            scheduleSlot = depreciationArraySlot(node.argument(1));
            initialSlot = depreciationArraySlot(node.argument(2));
            const FormulaNode *initial = node.argument(2);
            if (!scheduleSlot || (!initialSlot && initial->kind() != FormulaNodeKind::Reference)) {
                addIssue(*m_result, ownerName(), "DEPRECIATE BY SCHEDULE requires schedule and initial variable references",
                    "invalid-depreciation-schedule", node.span());
                return nullptr;
            }
            if (!initialSlot) {
                const auto *reference = static_cast<const ReferenceNode *>(initial);
                if (!m_model.findByName(reference->nameKey())) {
                    addIssue(*m_result, ownerName(), "DEPRECIATE initial variable is undefined",
                        "invalid-depreciation-schedule", initial->span());
                    return nullptr;
                }
            }
        }
        const std::size_t state = planData(m_plan).m_depreciations.size();
        auto compiled = std::make_unique<DepreciationNode>(node.nameKey(), kind, state, scheduleSlot, initialSlot,
            std::move(arguments), node.span());
        DepreciationPlan plan;
        plan.owner = m_owner;
        plan.call = compiled.get();
        plan.ownerSlot = planData(m_plan).m_stateSlots.value(m_owner);
        plan.count = m_arrayCount;
        plan.dimensions = m_dimensions;
        plan.shape = m_shape;
        planData(m_plan).m_depreciations.push_back(std::move(plan));
        return compiled;
    }

    std::unique_ptr<FormulaNode> irr(const CallNode &node,
        std::vector<std::unique_ptr<FormulaNode>> arguments)
    {
        const ExpandedVariable *owner = static_cast<const ExpandedModel &>(m_model).find(m_owner);
        if (m_inElementEquation || (owner && owner->kind() == ElementKind::Stock)) {
            addIssue(*m_result, ownerName(), "INTERNAL RATE OF RETURN requires a whole non-Stock variable equation",
                "invalid-irr-placement", node.span());
            return nullptr;
        }
        const std::size_t state = planData(m_plan).m_irrs.size();
        auto compiled = std::make_unique<IrrNode>(node.nameKey(), state, std::move(arguments), node.span());
        IrrPlan plan;
        plan.owner = m_owner;
        plan.call = compiled.get();
        plan.ownerSlot = planData(m_plan).m_stateSlots.value(m_owner);
        plan.count = m_arrayCount;
        plan.dimensions = m_dimensions;
        plan.shape = m_shape;
        planData(m_plan).m_irrs.push_back(std::move(plan));
        return compiled;
    }

    std::unique_ptr<FormulaNode> dataQuery(const CallNode &node, const FunctionSignature &signature)
    {
        if (node.outputCount() != 0) {
            addIssue(*m_result, ownerName(), "Invalid output count for function: " + node.nameKey(),
                "invalid-output-count", node.span());
            return nullptr;
        }
        const FormulaNode *source = node.argument(0);
        const auto *reference = source && source->kind() == FormulaNodeKind::Reference
            ? static_cast<const ReferenceNode *>(source) : nullptr;
        if (!reference) {
            addIssue(*m_result, ownerName(), "GET DATA requires a variable as its first argument",
                "invalid-data-query-input", source ? source->span() : node.span());
            return nullptr;
        }
        const ExpandedVariable *input = m_model.findByName(reference->nameKey());
        if (!input) {
            addIssue(*m_result, ownerName(), "Undefined variable: " + reference->nameKey(),
                "undefined-variable", reference->span());
            return nullptr;
        }
        EntityId data = 0;
        std::optional<std::size_t> dataIndex;
        QVector<QString> dataDimensions;
        QVector<std::size_t> dataShape;
        if (input->kind() == ElementKind::Data) {
            const auto layout = planData(m_plan).m_arrayLayouts.constFind(input->id());
            if (layout != planData(m_plan).m_arrayLayouts.constEnd()) {
                if (signature.id != FunctionId::GetDataAtTime && signature.id != FunctionId::GetDataBetweenTimes) {
                    addIssue(*m_result, ownerName(), "This GET DATA operation currently requires scalar Data",
                        "unsupported-data-query-array", reference->span());
                    return nullptr;
                }
                dataDimensions = layout->dimensions();
                dataShape = layout->shape();
            }
            const auto found = m_dataIndices.constFind(input->id());
            if (found == m_dataIndices.constEnd()) {
                addIssue(*m_result, ownerName(), "Data query is not bound to a Data plan",
                    "simulation-binding", reference->span());
                return nullptr;
            }
            data = input->id();
            dataIndex = found.value();
        }
        std::vector<std::unique_ptr<FormulaNode>> arguments;
        arguments.reserve(node.argumentCount() - 1);
        for (std::size_t position = 1; position < node.argumentCount(); ++position) {
            auto argument = compileNode(node.argument(position));
            if (!argument)
                return nullptr;
            arguments.push_back(std::move(argument));
        }
        return std::make_unique<DataQueryNode>(node.nameKey(), signature.id, dataIndex, data, std::move(dataDimensions),
            std::move(dataShape), std::move(arguments), node.span());
    }

    std::unique_ptr<FormulaNode> call(const CallNode &node)
    {
        const FunctionSignature *signature = findFunctionSignature(node.nameKey());
        if (signature && (node.argumentCount() < signature->minArguments
                || node.argumentCount() > signature->maxArguments)) {
            addIssue(*m_result, ownerName(), "Invalid argument count for function: " + node.nameKey(),
                "invalid-arity", node.span());
            return nullptr;
        }
        if (signature && isDataQueryFunction(signature->id))
            return dataQuery(node, *signature);
        if (signature && signature->dependency.requiresSplitScheduling)
            m_requiresSplitScheduling = true;
        std::vector<std::unique_ptr<FormulaNode>> arguments;
        arguments.reserve(node.argumentCount());
        for (std::size_t position = 0; position < node.argumentCount(); ++position) {
            auto argument = compileNode(node.argument(position));
            if (!argument)
                return nullptr;
            arguments.push_back(std::move(argument));
        }
        QVector<BoundOutputTarget> outputTargets;
        if (!compileOutputTargets(node, outputTargets))
            return nullptr;
        if (signature && node.outputCount() != signature->outputCount) {
            addIssue(*m_result, ownerName(), "Invalid output count for function: " + node.nameKey(),
                "invalid-output-count", node.span());
            return nullptr;
        }
        if (signature && signature->stateKind != FunctionStateKind::None) {
            const FunctionId id = signature->id;
            if (signature->stateKind == FunctionStateKind::Irr)
                return irr(node, std::move(arguments));
            if (signature->stateKind == FunctionStateKind::Depreciation) {
                return depreciation(node, id == FunctionId::DepreciateBySchedule
                    ? DepreciationKind::BySchedule : DepreciationKind::Straightline, std::move(arguments));
            }
            if (signature->stateKind == FunctionStateKind::FindZero)
                return findZero(node, std::move(arguments));
            if (signature->stateKind == FunctionStateKind::Simultaneous)
                return simultaneous(node, std::move(arguments));
            const bool initial = id == FunctionId::Initial || id == FunctionId::Reinitial;
            const bool sample = id == FunctionId::SampleIfTrue;
            const bool previous = id == FunctionId::Previous;
            if (signature->stateKind == FunctionStateKind::CachedValue) {
                const auto *previousReference = previous && !arguments.empty()
                    && arguments[0]->kind() == FormulaNodeKind::Reference
                    ? static_cast<const ReferenceNode *>(arguments[0].get()) : nullptr;
                if (previous && (!previousReference
                        || previousReference->targetKind() != ReferenceTargetKind::ModelVariable)) {
                    addIssue(*m_result, QString(), "PREVIOUS requires a variable as its first argument",
                        "invalid-previous-variable", node.span());
                    return nullptr;
                }
                const CachedValueKind kind = id == FunctionId::Reinitial ? CachedValueKind::Reinitial
                    : sample ? CachedValueKind::SampleIfTrue
                    : initial ? CachedValueKind::Initial : CachedValueKind::Previous;
                auto compiled = cachedValue(node.nameKey(), kind, std::move(arguments), node.span());
                if (initial && compiled)
                    m_initialCalls.push_back(compiled.get());
                if (previous && compiled)
                    m_previousCalls.push_back(compiled.get());
                return compiled;
            }
            if (signature->stateKind == FunctionStateKind::ArrayShift) {
                if (id == FunctionId::ShiftIfTrue)
                    return arrayShift(node.nameKey(), std::move(arguments), node.span());
                return nullptr;
            }
            if (signature->stateKind == FunctionStateKind::IntegratedState) {
                switch (id) {
                case FunctionId::Integ:
                    return integratedState(node.nameKey(), IntegratedStateKind::Integral, std::move(arguments),
                        node.span());
                case FunctionId::Forecast:
                    return integratedState(node.nameKey(), IntegratedStateKind::Forecast, std::move(arguments),
                        node.span());
                case FunctionId::Trend:
                    return integratedState(node.nameKey(), IntegratedStateKind::Trend, std::move(arguments),
                        node.span());
                case FunctionId::Npv:
                    return integratedState(node.nameKey(), IntegratedStateKind::Npv, std::move(arguments),
                        node.span());
                case FunctionId::Npve:
                    return integratedState(node.nameKey(), IntegratedStateKind::Npve, std::move(arguments),
                        node.span());
                default:
                    return nullptr;
                }
            }
            if (signature->stateKind == FunctionStateKind::ConveyorState) {
                if (id == FunctionId::DelayConveyor)
                    return conveyorState(node.nameKey(), std::move(arguments), node.span());
                return nullptr;
            }
            if (signature->stateKind == FunctionStateKind::QueueState) {
                switch (id) {
                case FunctionId::QueueFifo:
                    return queueState(node.nameKey(), QueueStateKind::Fifo, std::move(arguments), node.span());
                case FunctionId::DelayBatch:
                    return queueState(node.nameKey(), QueueStateKind::DelayBatch, std::move(arguments), node.span());
                case FunctionId::QueueAgeAverage:
                    return queueState(node.nameKey(), QueueStateKind::AgeAverage, std::move(arguments), node.span());
                case FunctionId::QueueAgeOldest:
                    return queueState(node.nameKey(), QueueStateKind::AgeOldest, std::move(arguments), node.span());
                case FunctionId::QueueAgeInRange:
                    return queueState(node.nameKey(), QueueStateKind::AgeInRange, std::move(arguments), node.span());
                default:
                    return nullptr;
                }
            }
            const bool generic = genericDelayFunction(id);
            int order = 1;
            DelayKind kind = DelayKind::Information;
            switch (id) {
            case FunctionId::Delay:
                kind = DelayKind::Fixed;
                break;
            case FunctionId::Delay1:
            case FunctionId::DelayN:
                kind = DelayKind::Material;
                break;
            case FunctionId::Delay3:
            case FunctionId::DelayP:
                kind = DelayKind::Material;
                order = 3;
                break;
            case FunctionId::Smooth3:
                order = 3;
                break;
            case FunctionId::Smooth:
            case FunctionId::SmoothN:
                break;
            default:
                return nullptr;
            }
            const std::size_t index = planData(m_plan).m_delays.size();
            const std::size_t base = m_delaySlots;
            const std::size_t capacity = generic || kind == DelayKind::Fixed
                ? std::size_t(DelayPlan::maximumOrder) : std::size_t(order);
            if (m_arrayCount > std::numeric_limits<std::size_t>::max() / capacity) {
                addIssue(*m_result, QString(), "Delay state size overflows storage", "simulation-state-overflow", node.span());
                return nullptr;
            }
            const std::size_t slotCount = capacity * m_arrayCount;
            if (slotCount > std::numeric_limits<std::size_t>::max() - m_delaySlots) {
                addIssue(*m_result, QString(), "Delay state size overflows storage", "simulation-state-overflow", node.span());
                return nullptr;
            }
            m_delaySlots += slotCount;
            planData(m_plan).m_delays.push_back({kind, m_arrayCount, base, order, generic, generic || kind == DelayKind::Fixed,
                false, m_dimensions, m_shape});
            planData(m_plan).m_delays.back().owner = m_owner;
            planData(m_plan).m_delays.back().ownerSlot = planData(m_plan).m_stateSlots.value(m_owner);
            if (id == FunctionId::DelayP)
                planData(m_plan).m_delays.back().pipeline = true;
            auto compiled = std::make_unique<DelayNode>(node.nameKey(), index, std::move(arguments), node.span(),
                std::move(outputTargets));
            planData(m_plan).m_delays.back().call = compiled.get();
            return compiled;
        }
        if (signature && (signature->id == FunctionId::LookupExtrapolate || signature->id == FunctionId::LookupForward
                || signature->id == FunctionId::LookupBackward || signature->id == FunctionId::LookupArea
                || signature->id == FunctionId::LookupInvert || signature->id == FunctionId::LookupSlope
                || signature->id == FunctionId::RandomLookup
                || ((signature->id == FunctionId::RandomFrequency || signature->id == FunctionId::RandomEcdf
                        || signature->id == FunctionId::RandomPiecewisePdf) && node.argumentCount() == 6))) {
            const FormulaNode *source = node.argument(0);
            const ReferenceNode *reference = source && source->kind() == FormulaNodeKind::Reference
                ? static_cast<const ReferenceNode *>(source) : nullptr;
            const ExpandedVariable *model = reference ? m_model.findByName(reference->nameKey()) : nullptr;
            if (!model || model->kind() != ElementKind::Lookup || !model->hasLookup()) {
                addIssue(*m_result, ownerName(), "Lookup operation requires a Lookup reference", "invalid-lookup-operand",
                    source ? source->span() : node.span());
                return nullptr;
            }
            return std::make_unique<LookupCallNode>(node.nameKey(), planData(m_plan).m_lookupIndices.value(model->id()),
                std::move(arguments), node.span(), signature->id);
        }
        if (signature)
            return std::make_unique<BuiltinCallNode>(node.nameKey(), *signature, std::move(arguments), node.span());
        if (const ExpandedVariable *model = m_model.findByName(node.nameKey());
            model && model->kind() == ElementKind::Lookup && model->hasLookup() && node.argumentCount() == 1) {
            return std::make_unique<LookupCallNode>(node.nameKey(), planData(m_plan).m_lookupIndices.value(model->id()),
                std::move(arguments), node.span());
        }
        addIssue(*m_result, ownerName(), "Unknown function: " + node.nameKey(), "unknown-function", node.span());
        return nullptr;
    }

    std::unique_ptr<FormulaNode> compileNode(const FormulaNode *node)
    {
        if (!node)
            return nullptr;
        switch (node->kind()) {
        case FormulaNodeKind::Number: {
            const auto *number = static_cast<const NumberNode *>(node);
            return std::make_unique<NumberNode>(number->value(), node->span());
        }
        case FormulaNodeKind::StringLiteral:
            addIssue(*m_result, ownerName(), "String literal is only valid in external Data arguments",
                "invalid-string-literal", node->span());
            return nullptr;
        case FormulaNodeKind::Reference:
            return reference(*static_cast<const ReferenceNode *>(node));
        case FormulaNodeKind::Unary: {
            const auto *unary = static_cast<const UnaryNode *>(node);
            return std::make_unique<UnaryNode>(unary->op(), compileNode(unary->operand()), node->span());
        }
        case FormulaNodeKind::Binary: {
            const auto *binary = static_cast<const BinaryNode *>(node);
            return std::make_unique<BinaryNode>(binary->op(), compileNode(binary->left()), compileNode(binary->right()),
                node->span());
        }
        case FormulaNodeKind::Call:
            return call(*static_cast<const CallNode *>(node));
        case FormulaNodeKind::Conditional: {
            const auto *conditional = static_cast<const ConditionalNode *>(node);
            return std::make_unique<ConditionalNode>(compileNode(conditional->condition()),
                compileNode(conditional->thenExpression()), compileNode(conditional->elseExpression()), node->span());
        }
        case FormulaNodeKind::Subscript: {
            const auto *subscript = static_cast<const SubscriptNode *>(node);
            std::vector<std::unique_ptr<FormulaNode>> indices;
            indices.reserve(subscript->indexCount());
            for (std::size_t position = 0; position < subscript->indexCount(); ++position)
                indices.push_back(compileNode(subscript->index(position)));
            QVector<bool> reductions;
            for (std::size_t position = 0; position < subscript->indexCount(); ++position)
                reductions.push_back(subscript->isReduction(position));
            return std::make_unique<SubscriptNode>(compileNode(subscript->target()), std::move(indices), node->span(),
                std::move(reductions));
        }
        case FormulaNodeKind::Wildcard:
            return std::make_unique<WildcardNode>(node->span());
        case FormulaNodeKind::Range: {
            const auto *range = static_cast<const RangeNode *>(node);
            return std::make_unique<RangeNode>(compileNode(range->begin()), compileNode(range->end()), node->span());
        }
        case FormulaNodeKind::DimensionPosition: {
            const auto *position = static_cast<const DimensionPositionNode *>(node);
            return std::make_unique<DimensionPositionNode>(position->position(), node->span());
        }
        case FormulaNodeKind::ArrayLiteral: {
            const auto *literal = static_cast<const ArrayLiteralNode *>(node);
            std::vector<std::unique_ptr<FormulaNode>> values;
            values.reserve(literal->valueCount());
            for (std::size_t position = 0; position < literal->valueCount(); ++position)
                values.push_back(compileNode(literal->value(position)));
            return std::make_unique<ArrayLiteralNode>(std::move(values), node->span());
        }
        }
        return nullptr;
    }

    QString nameFor(EntityId id) const
    {
        const ExpandedVariable *element = std::as_const(m_model).find(id);
        return element ? element->nameKey() : QString();
    }

    QString ownerName() const
    {
        return m_assertionOwner.isEmpty() ? nameFor(m_owner) : m_assertionOwner;
    }

    ExpandedModel &m_model;
    SimulationPlan &m_plan;
    SimulationCompileResult *m_result = nullptr;
    EntityId m_owner = 0;
    QString m_assertionOwner;
    QSet<EntityId> m_integralOwners;
    QSet<EntityId> m_simultaneousOwners;
    QHash<EntityId, SimultaneousNode *> m_simultaneousNodes;
    QSet<EntityId> m_findZeroOwners;
    QHash<EntityId, FindZeroNode *> m_findZeroNodes;
    QSet<EntityId> m_arrayShiftTargets;
    QHash<EntityId, std::size_t> m_queueOwners;
    bool m_requiresSplitScheduling = false;
    bool m_inElementEquation = false;
    QVector<QString> m_dimensions;
    QVector<std::size_t> m_shape;
    std::size_t m_arrayCount = 1;
    std::size_t m_delaySlots = 0;
    std::size_t m_cachedValueSlots = 0;
    std::size_t m_integratedStateSlots = 0;
    std::size_t m_arrayShiftSlots = 0;
    std::size_t m_conveyorSlots = 0;
    std::size_t m_queueSlots = 0;
    QHash<EntityId, std::size_t> m_dataIndices;
    QVector<const CachedValueNode *> m_initialCalls;
    QVector<const CachedValueNode *> m_previousCalls;
};

class SimulationScheduler
{
public:
    explicit SimulationScheduler(SimulationPlan &plan)
        : m_plan(plan)
    {
    }

    QHash<EntityId, int> createSolverGroups(const ExpandedModel &model,
        const QSet<EntityId> &integratedStates, const SimulationDependencyAnalysis &analysis, bool initialization,
        SimulationBinder &binder, SimulationCompileResult &result)
    {
        QHash<EntityId, int> groupByVariable;
        const QSet<EntityId> &drivers = binder.simultaneousOwners();
        const QSet<EntityId> &findZeroDrivers = binder.findZeroOwners();
        if (drivers.isEmpty() && findZeroDrivers.isEmpty())
            return groupByVariable;
        m_model = &model;
        m_integratedStates = &integratedStates;
        m_analysis = &analysis;
        m_result = &result;
        QVector<EntityId> variables;
        for (const ExpandedVariable &element : model.variables()) {
            if (element.kind() != ElementKind::Lookup && element.kind() != ElementKind::Data)
                variables.push_back(element.id());
        }
        std::sort(variables.begin(), variables.end());
        int nextIndex = 0;
        QHash<EntityId, int> indices;
        QHash<EntityId, int> lowLinks;
        QVector<EntityId> stack;
        QSet<EntityId> onStack;
        QVector<QVector<EntityId>> components;
        for (const EntityId id : variables) {
            if (!indices.contains(id))
                strongConnect(id, model, integratedStates,
                    initialization ? analysis.initialization : analysis.scheduling, initialization, nextIndex, indices,
                    lowLinks, stack, onStack, components);
        }
        for (const QVector<EntityId> &members : components) {
            QVector<EntityId> groupDrivers;
            QVector<EntityId> groupFindZero;
            for (const EntityId id : members) {
                if (drivers.contains(id))
                    groupDrivers.push_back(id);
                if (findZeroDrivers.contains(id))
                    groupFindZero.push_back(id);
            }
            if (!groupFindZero.isEmpty()) {
                if (groupFindZero.size() != 1 || !groupDrivers.isEmpty()) {
                    addIssue(result, elementName(model, groupFindZero.front()),
                        "FIND ZERO requires one owner and cannot be nested with SIMULTANEOUS", "nested-find-zero", {});
                    continue;
                }
                const EntityId owner = groupFindZero.front();
                const FindZeroNode *call = binder.findZeroNode(owner);
                if (!call || !members.contains(call->residual())) {
                    addIssue(result, elementName(model, owner), "FIND ZERO residual must form an algebraic cycle with its owner",
                        "invalid-find-zero-residual", call ? call->span() : SourceSpan {});
                    continue;
                }
                const ExpandedVariable *ownerElement = model.find(owner);
                const FormulaNode *root = ownerElement ? ownerElement->formula().root() : nullptr;
                const CallNode *sourceCall = root && root->kind() == FormulaNodeKind::Call
                    ? static_cast<const CallNode *>(root) : nullptr;
                bool externalArguments = true;
                if (sourceCall) {
                    for (std::size_t position = 0; position < sourceCall->argumentCount(); ++position) {
                        if (position == 1)
                            continue;
                        for (const QString &name : formulaDependencies(sourceCall->argument(position))) {
                            const ExpandedVariable *dependency = model.findByName(name);
                            if (dependency && members.contains(dependency->id())) {
                                addIssue(result, elementName(model, owner), "FIND ZERO scale, initial and control arguments must be outside its residual cycle",
                                    "unsafe-find-zero-content", sourceCall->argument(position)->span());
                                externalArguments = false;
                            }
                        }
                    }
                }
                if (!externalArguments)
                    continue;
                const int group = planData(m_plan).m_findZeroGroups.size();
                FindZeroGroupPlan groupPlan;
                groupPlan.owner = owner;
                groupPlan.ownerSlot = planData(m_plan).m_stateSlots.value(owner);
                groupPlan.residualSlot = planData(m_plan).m_stateSlots.value(call->residual());
                for (const EntityId id : members) {
                    const ExpandedVariable *element = model.find(id);
                    if (element && !element->elementEquations().empty()) {
                        addIssue(result, elementName(model, id), "FIND ZERO does not support explicit element equations in its residual cycle",
                            "unsupported-find-zero-elements", {});
                    }
                    if (element && !validFindZeroContent(element->formula().root(), element->nameKey(), result))
                        continue;
                    groupPlan.members.push_back(planData(m_plan).m_stateSlots.value(id));
                    groupByVariable.insert(id, findZeroGroupFlag + group);
                }
                binder.setFindZeroGroup(owner, group);
                planData(m_plan).m_findZeroGroups.push_back(std::move(groupPlan));
                continue;
            }
            if (groupDrivers.isEmpty())
                continue;
            const int group = planData(m_plan).m_simultaneousGroups.size();
            SimultaneousGroupPlan groupPlan;
            groupPlan.owner = groupDrivers.front();
            for (const EntityId id : members) {
                if (planData(m_plan).m_arrayLayouts.contains(id)) {
                    addIssue(result, elementName(model, id), "SIMULTANEOUS currently requires scalar task groups",
                        "unsupported-simultaneous-array", {});
                }
                const ExpandedVariable *element = model.find(id);
                if (element && !validSimultaneousContent(element->formula().root(), element->nameKey(), result))
                    continue;
                groupPlan.observed.push_back(planData(m_plan).m_stateSlots.value(id));
                groupByVariable.insert(id, group);
            }
            for (const EntityId id : groupDrivers) {
                groupPlan.drivers.push_back(planData(m_plan).m_stateSlots.value(id));
                binder.setSimultaneousGroup(id, group);
            }
            planData(m_plan).m_simultaneousGroups.push_back(std::move(groupPlan));
        }
        return groupByVariable;
    }

    QVector<SimulationTask> insertSolverTasks(const QVector<SimulationTask> &ordered,
        const QHash<EntityId, int> &groupByVariable, bool initialization)
    {
        QVector<SimulationTask> result;
        QVector<bool> emitted(planData(m_plan).m_simultaneousGroups.size(), false);
        QVector<bool> emittedFindZero(planData(m_plan).m_findZeroGroups.size(), false);
        for (const SimulationTask &task : ordered) {
            int group = -1;
            if (task.kind == SimulationTaskKind::EvaluateVariable && task.variable < planData(m_plan).m_outputOrder.size())
                group = groupByVariable.value(planData(m_plan).m_outputOrder[task.variable], -1);
            if (group < 0) {
                result.push_back(task);
                continue;
            }
            if (group >= findZeroGroupFlag) {
                const int findZero = group - findZeroGroupFlag;
                FindZeroGroupPlan &groupPlan = planData(m_plan).m_findZeroGroups[findZero];
                QVector<SimulationTask> &groupTasks = initialization
                    ? groupPlan.initializationTasks : groupPlan.evaluationTasks;
                groupTasks.push_back(task);
                if (!emittedFindZero[findZero]) {
                    emittedFindZero[findZero] = true;
                    result.push_back({SimulationTaskKind::SolveFindZero, 0, 0, static_cast<std::size_t>(findZero)});
                }
                continue;
            }
            SimultaneousGroupPlan &groupPlan = planData(m_plan).m_simultaneousGroups[group];
            QVector<SimulationTask> &groupTasks = initialization
                ? groupPlan.initializationTasks : groupPlan.evaluationTasks;
            groupTasks.push_back(task);
            if (!emitted[group]) {
                emitted[group] = true;
                result.push_back({SimulationTaskKind::SolveSimultaneous, 0, 0, static_cast<std::size_t>(group)});
            }
        }
        for (int group = 0; group < emitted.size(); ++group) {
            if (emitted[group]) {
                SimultaneousGroupPlan &plan = planData(m_plan).m_simultaneousGroups[group];
                QSet<EntityId> drivers;
                for (const StateSlot slot : plan.drivers)
                    drivers.insert(planData(m_plan).m_outputOrder[slot]);
                orderSolverMembers(plan.observed, drivers, false, initialization
                    ? plan.initializationTasks : plan.evaluationTasks, initialization);
            }
        }
        for (int group = 0; group < emittedFindZero.size(); ++group) {
            if (emittedFindZero[group]) {
                FindZeroGroupPlan &plan = planData(m_plan).m_findZeroGroups[group];
                orderSolverMembers(plan.members, {plan.owner}, true, initialization
                    ? plan.initializationTasks : plan.evaluationTasks, initialization);
            }
        }
        return result;
    }

private:
    static constexpr int findZeroGroupFlag = 1 << 30;

    void orderSolverMembers(const QVector<StateSlot> &members, const QSet<EntityId> &drivers,
        bool skipDrivers, QVector<SimulationTask> &tasks, bool initialization)
    {
        if (!m_model || !m_integratedStates || !m_analysis || !m_result)
            return;
        const SimulationDependencyMap &source = initialization ? m_analysis->initialization : m_analysis->scheduling;
        SimulationDependencyMap filtered;
        for (const StateSlot slot : members) {
            const EntityId id = planData(m_plan).m_outputOrder[slot];
            for (const EntityId dependency : dependencies(source, id)) {
                const auto dependencySlot = planData(m_plan).m_stateSlots.constFind(dependency);
                if (dependencySlot != planData(m_plan).m_stateSlots.constEnd() && members.contains(*dependencySlot)
                    && !drivers.contains(dependency))
                    filtered[id].insert(dependency);
            }
        }
        const QHash<EntityId, int> noGroups;
        QVector<EntityId> memberIds;
        for (const StateSlot slot : members)
            memberIds.push_back(planData(m_plan).m_outputOrder[slot]);
        const QVector<EntityId> orderedMembers = topologicalOrder(memberIds, *m_model, *m_integratedStates,
            filtered, initialization, *m_result, noGroups);
        tasks.clear();
        for (const EntityId id : orderedMembers) {
            if (skipDrivers && drivers.contains(id))
                continue;
            tasks.push_back({SimulationTaskKind::EvaluateVariable, planData(m_plan).m_stateSlots.value(id), 0});
        }
    }

    SimulationPlan &m_plan;
    const ExpandedModel *m_model = nullptr;
    const QSet<EntityId> *m_integratedStates = nullptr;
    const SimulationDependencyAnalysis *m_analysis = nullptr;
    SimulationCompileResult *m_result = nullptr;
};

ArrayLayout::ArrayLayout(QVector<QString> dimensions, QVector<std::size_t> shape)
    : m_dimensions(std::move(dimensions))
    , m_shape(std::move(shape))
    , m_strides(ArrayStorage::strides(m_shape))
    , m_count(elementCount(m_shape))
{
}

std::optional<std::size_t> ArrayLayout::flatIndex(const QVector<std::size_t> &indices) const
{
    if (indices.size() != m_shape.size())
        return std::nullopt;
    std::size_t flat = 0;
    for (std::size_t position = 0; position < indices.size(); ++position) {
        if (indices[position] >= m_shape[position])
            return std::nullopt;
        flat += indices[position] * m_strides[position];
    }
    return flat;
}

SimulationPlan::SimulationPlan()
    : m_data(std::make_unique<PlanData>())
{
}

SimulationPlan::SimulationPlan(SimulationPlan &&) noexcept = default;
SimulationPlan &SimulationPlan::operator=(SimulationPlan &&) noexcept = default;
SimulationPlan::~SimulationPlan() = default;

const SimulationSettings &SimulationPlan::settings() const
{
    return planData(*this).m_settings;
}

QVector<QString> SimulationPlan::outputNameKeys() const
{
    QVector<QString> names;
    const PlanData &data = planData(*this);
    for (const EntityId id : data.m_outputOrder) {
        if (const ExpandedVariable *element = data.m_model.find(id))
            names.push_back(element->nameKey());
    }
    return names;
}

QVector<RunVariableInfo> SimulationPlan::outputVariables() const
{
    QVector<RunVariableInfo> variables;
    const PlanData &data = planData(*this);
    for (const EntityId id : data.m_outputOrder) {
        const ExpandedVariable *element = data.m_model.find(id);
        if (element)
            variables.push_back(RunVariableInfo(element->displayName(), element->nameKey(), element->unit(),
                element->kind(), scalarLiteralTargetKind(id)));
    }
    return variables;
}

quint64 SimulationPlan::modelPlanRevision() const
{
    return planData(*this).m_modelPlanRevision;
}

bool SimulationPlan::isLiteralVariable(EntityId id) const
{
    return planData(*this).m_literalVariables.contains(id);
}

bool SimulationPlan::isLiteralVariable(const QString &nameKey) const
{
    const ExpandedVariable *element = planData(*this).m_model.findByName(nameKey);
    return element && isLiteralVariable(element->id());
}

bool SimulationPlan::isScalarLiteralVariable(EntityId id) const
{
    return scalarLiteralTargetKind(id) == ScalarLiteralTargetKind::LiteralVariable;
}

std::optional<ScalarLiteralTargetKind> SimulationPlan::scalarLiteralTargetKind(EntityId id) const
{
    const auto found = planData(*this).m_scalarLiteralTargets.constFind(id);
    return found == planData(*this).m_scalarLiteralTargets.constEnd()
        ? std::nullopt : std::optional<ScalarLiteralTargetKind>(found.value());
}

bool SimulationPlan::isScalarLiteralVariable(const QString &nameKey) const
{
    return scalarLiteralTargetKind(nameKey) == ScalarLiteralTargetKind::LiteralVariable;
}

std::optional<ScalarLiteralTargetKind> SimulationPlan::scalarLiteralTargetKind(const QString &nameKey) const
{
    const ExpandedVariable *element = planData(*this).m_model.findByName(nameKey);
    return element ? scalarLiteralTargetKind(element->id()) : std::nullopt;
}

const std::optional<quint32> &SimulationPlan::noiseSeed() const
{
    return planData(*this).m_noiseSeed;
}

bool SimulationPlan::requiresSplitScheduling() const
{
    return planData(*this).m_requiresSplitScheduling;
}

bool SimulationPlan::hasAssertions() const
{
    return !planData(*this).m_assertions.empty();
}

const QVector<SimulationTask> &SimulationPlan::evaluationTasks() const
{
    return planData(*this).m_evaluationTasks;
}

QVector<QString> SimulationPlan::references(const QString &nameKey) const
{
    const PlanData &data = planData(*this);
    const ExpandedVariable *dependent = data.m_model.findByName(nameKey);
    QVector<QString> result;
    if (!dependent)
        return result;
    for (const EntityId id : references(dependent->id())) {
        if (const ExpandedVariable *reference = data.m_model.find(id))
            result.push_back(reference->nameKey());
    }
    return result;
}

QVector<QString> SimulationPlan::directCauses(const QString &nameKey) const
{
    const PlanData &data = planData(*this);
    const ExpandedVariable *element = data.m_model.findByName(nameKey);
    QSet<QString> unique;
    if (!element)
        return {};
    if (element->kind() == ElementKind::Stock) {
        for (const ExpandedVariable &candidate : data.m_model.variables()) {
            if (candidate.kind() != ElementKind::Flow)
                continue;
            const FlowEndpoints endpoints = candidate.flowEndpoints();
            if (endpoints.from == element->id() || endpoints.to == element->id())
                unique.insert(candidate.nameKey());
        }
    } else {
        const QVector<QString> referencesByName = references(nameKey);
        unique = QSet<QString>(referencesByName.begin(), referencesByName.end());
    }
    unique.remove(nameKey);
    QVector<QString> result(unique.begin(), unique.end());
    std::sort(result.begin(), result.end());
    return result;
}

QVector<EntityId> SimulationPlan::references(EntityId dependent) const
{
    const PlanData &data = planData(*this);
    const auto source = data.m_sourceReferences.constFind(dependent);
    return sortedIds(source != data.m_sourceReferences.constEnd() ? source.value() : data.m_references.value(dependent));
}

SimulationCompileResult compileSimulationInternal(const Document &document, quint64 modelPlanRevision,
    const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled, bool includeDisabledAssertions)
{
    SimulationCompileResult result;
    const SimulationSettings &settings = document.simulationSettings();
    if (!settings.isValid())
        addIssue(result, QString(), "Simulation settings are invalid", "invalid-simulation-settings");
    for (const MacroDefinition &macro : document.macros()) {
        for (const MacroEquation &equation : macro.equations())
            appendFormulaIssues(result, QString(), equation.formula());
        for (const MacroParameter &parameter : macro.parameters())
            appendFormulaIssues(result, QString(), parameter.defaultFormula());
    }
    if (const ModelElement *noiseRng = document.findByNameKey("noise_rng"))
        addIssue(result, noiseRng->nameKey(), "NOISE RNG is not supported", "unsupported-noise-rng");
    std::optional<quint32> noiseSeed;
    if (const ModelElement *noise = document.findByNameKey("noise_seed")) {
        bool numeric = false;
        const double value = noise->equation().toDouble(&numeric);
        if (!isNumericLiteralFormula(noise->formula()) || !numeric || !std::isfinite(value) || value < 0.0
            || std::floor(value) != value || value > 2147483647.0) {
            addIssue(result, noise->nameKey(), "Must be a non-negative integer literal.", "invalid-noise-seed");
        } else {
            noiseSeed = static_cast<quint32>(value);
        }
    }

    DataCompilationResult data = compileDataSeries(document, externalSeries, DataCompilationMode::Definitions);
    if (!data.issues.isEmpty()) {
        result.issues.append(data.issues);
        return result;
    }
    MacroExpansionResult expanded = expandSimulationModel(document);
    if (!expanded.issues.isEmpty()) {
        result.issues.append(expanded.issues);
        return result;
    }
    optimizeExpandedModel(*expanded.model, document);
    SimulationPlan plan;
    planData(plan).m_hasDerivedData = !data.derivedData.isEmpty();
    planData(plan).m_model = std::move(*expanded.model);
    planData(plan).m_modelPlanRevision = modelPlanRevision;
    for (const ModelElement &element : document.model().elements()) {
        if (document.isLiteralVariable(element.id()))
            planData(plan).m_literalVariables.insert(element.id());
        if (const auto kind = document.scalarLiteralTargetKind(element.id()))
            planData(plan).m_scalarLiteralTargets.insert(element.id(), *kind);
    }
    ExpandedModel &model = planData(plan).m_model;
    for (const ExpandedVariable &element : model.variables()) {
        if (!element.hasLookup())
            continue;
        const auto *source = static_cast<const ModelElement *>(document.find(element.id()));
        if (!source || !source->lookup()) {
            addIssue(result, element.nameKey(), "Lookup has no definition.", "missing-lookup-definition");
            continue;
        }
        const std::size_t index = static_cast<std::size_t>(planData(plan).m_lookupLayouts.size());
        planData(plan).m_lookupLayouts.push_back({element.id(), element.nameKey()});
        planData(plan).m_lookupIndices.insert(element.id(), index);
    }
    const AnalysisReport sourceAnalysis = analyzeDocument(document);

    QVector<EntityId> initializationRoots;
    QVector<EntityId> stocks;
    QVector<EntityId> runtimeRoots;
    QVector<EntityId> outputs;
    QVector<EntityId> outputOnly;
    QHash<EntityId, EntityId> outputProducers;
    for (const ExpandedVariable &element : model.variables()) {
        if (element.kind() == ElementKind::Lookup)
            continue;
        const Formula &formula = element.kind() == ElementKind::Stock ? element.initialFormula() : element.formula();
        collectOutputProducers(model, formula.root(), element.id(), outputProducers, result);
        for (const ArrayElementFormula &entry : element.elementEquations())
            collectOutputProducers(model, entry.formula().root(), element.id(), outputProducers, result);
    }
    for (const ExpandedVariable &element : model.variables()) {
        const EntityId id = element.id();
        if (element.kind() == ElementKind::Lookup) {
            if (!element.hasLookup())
                addIssue(result, elementName(model, id), "Lookup has no definition.", "missing-lookup-definition");
            continue;
        }
        if (element.kind() == ElementKind::Data) {
            outputs.push_back(id);
            continue;
        }
        if (const auto input = plan.scalarLiteralTargetKind(id)) {
            outputs.push_back(id);
            if (*input == ScalarLiteralTargetKind::StockInitialValue)
                stocks.push_back(id);
            continue;
        }
        const Formula &definition = element.kind() == ElementKind::Stock ? element.initialFormula() : element.formula();
        if (!definition.root() && element.elementEquations().empty()) {
            if (outputProducers.contains(id)) {
                outputs.push_back(id);
                outputOnly.push_back(id);
            }
            else if (element.kind() == ElementKind::Stock)
                addIssue(result, elementName(model, id), "Stock has no initial value formula.",
                    "missing-stock-initial-formula");
            else
                addIssue(result, elementName(model, id), "Variable has no simulation equation.", "missing-simulation-equation");
            continue;
        }
        if (definition.root()) {
            appendFormulaIssues(result, element.nameKey(), definition);
            scanSupportedCalls(definition.root(), element.nameKey(), result);
        }
        for (const ArrayElementFormula &entry : element.elementEquations()) {
            appendFormulaIssues(result, element.nameKey(), entry.formula());
            scanSupportedCalls(entry.formula().root(), element.nameKey(), result);
        }
        if (!element.elementEquations().empty()) {
            std::size_t expected = 1;
            const auto *source = static_cast<const ModelElement *>(document.find(element.id()));
            if (source) {
                for (const QString &name : source->dimensions()) {
                    const Dimension *dimension = model.findDimension(name);
                    if (dimension)
                        expected *= dimension->elements.size();
                }
            }
            if (element.elementEquations().size() != expected) {
                addIssue(result, elementName(model, id), "Array element equations are incomplete", "incomplete-array-elements", {});
            }
        }
        outputs.push_back(id);
        if (element.kind() == ElementKind::Stock) {
            stocks.push_back(id);
        } else {
            initializationRoots.push_back(id);
            runtimeRoots.push_back(id);
        }
    }
    std::sort(stocks.begin(), stocks.end());
    std::sort(initializationRoots.begin(), initializationRoots.end());
    std::sort(runtimeRoots.begin(), runtimeRoots.end());
    std::sort(outputs.begin(), outputs.end());
    if (!result.issues.empty())
        return result;

    planData(plan).m_outputOrder = outputs;
    for (int index = 0; index < outputs.size(); ++index)
        planData(plan).m_stateSlots.insert(outputs[index], static_cast<StateSlot>(index));
    QVector<DataSeries> dataSeries;
    for (const ExpandedVariable &element : model.variables()) {
        if (element.kind() != ElementKind::Data)
            continue;
        const auto *source = static_cast<const ModelElement *>(document.find(element.id()));
        const QVector<QString> dimensions = source ? source->dimensions() : QVector<QString> {};
        QVector<std::size_t> shape;
        for (const QString &name : dimensions) {
            const Dimension *dimension = model.findDimension(name);
            shape.push_back(dimension ? dimension->elements.size() : 0);
        }
        planData(plan).m_dataLayouts.push_back({element.id(), planData(plan).m_stateSlots.value(element.id()),
            element.nameKey(), dimensions, std::move(shape)});
        dataSeries.push_back(data.series.value(element.id()));
    }
    for (const ModelElement &element : document.model().elements()) {
        planData(plan).m_assignmentTargets.insert(element.id());
        if (element.dimensions().isEmpty())
            continue;
        QVector<std::size_t> shape;
        for (const QString &name : element.dimensions()) {
            const Dimension *dimension = model.findDimension(name);
            if (!dimension) {
                addIssue(result, element.nameKey(), "Unknown array dimension: " + name, "invalid-simulation-array-shape");
                continue;
            }
            shape.push_back(dimension->elements.size());
        }
        const std::size_t count = elementCount(shape);
        if (count == 0) {
            addIssue(result, element.nameKey(), "Array shape is invalid or too large", "invalid-simulation-array-shape");
            continue;
        }
        planData(plan).m_arrayLayouts.insert(element.id(), ArrayLayout(element.dimensions(), std::move(shape)));
    }
    SimulationBinder binder(model, plan);
    if (!binder.compile(result))
        return result;
    if (assertionsEnabled) {
        for (const ModelElement &element : document.model().elements()) {
            if (!element.boundaryCheck() || !element.boundaryCheck()->enabled)
                continue;
            if (planData(plan).m_arrayLayouts.contains(element.id())) {
                addIssue(result, element.nameKey(), QCoreApplication::translate("Simulation", "Array Boundary Check is not available in this implementation stage"),
                    "unsupported-assertion-array");
                continue;
            }
            const BoundaryCheck &boundary = *element.boundaryCheck();
            planData(plan).m_assertions.boundaries.push_back({element.id(),
                planData(plan).m_stateSlots.value(element.id()), element.displayName(), boundary.minimum, boundary.maximum});
        }
        const bool hasActiveConditional = includeDisabledAssertions || std::any_of(document.assertions().begin(), document.assertions().end(),
            [](const ConditionalAssertion &assertion) { return assertion.enabled(); });
        if (hasActiveConditional) {
            AssertionExpansionResult expandedAssertions = expandSimulationAssertions(document, includeDisabledAssertions);
            result.issues.append(expandedAssertions.issues);
            if (!result.issues.empty())
                return result;
            for (std::size_t index = 0; index < document.assertions().size(); ++index) {
                const ConditionalAssertion &source = document.assertions()[index];
                if (!source.enabled() && !includeDisabledAssertions)
                    continue;
                ConditionalAssertionPlan compiledAssertion;
                compiledAssertion.displayName = source.displayName();
                compiledAssertion.nameKey = source.nameKey();
                if (source.precondition().root()) {
                    Formula &formula = expandedAssertions.assertions.preconditions[index];
                    appendFormulaIssues(result, source.nameKey(), source.precondition());
                    scanSupportedCalls(formula.root(), source.nameKey(), result);
                    validAssertionContent(formula.root(), source.nameKey(), result);
                    compiledAssertion.preconditionSource = std::move(formula);
                    compiledAssertion.precondition = binder.compileAssertion(compiledAssertion.preconditionSource,
                        source.nameKey(), result);
                }
                compiledAssertion.consequenceSources.reserve(source.consequences().size());
                compiledAssertion.consequences.reserve(source.consequences().size());
                for (std::size_t consequence = 0; consequence < source.consequences().size(); ++consequence) {
                    Formula &formula = expandedAssertions.assertions.consequences[index][consequence];
                    if (!formula.root()) {
                        addIssue(result, source.nameKey(), QCoreApplication::translate("Simulation", "Assertion consequent has no formula"),
                            "missing-assertion-formula");
                        continue;
                    }
                    appendFormulaIssues(result, source.nameKey(), source.consequences()[consequence]);
                    scanSupportedCalls(formula.root(), source.nameKey(), result);
                    validAssertionContent(formula.root(), source.nameKey(), result);
                    compiledAssertion.consequenceSources.push_back(std::move(formula));
                    compiledAssertion.consequences.push_back(binder.compileAssertion(
                        compiledAssertion.consequenceSources.back(), source.nameKey(), result));
                }
                planData(plan).m_assertions.conditionals.push_back(std::move(compiledAssertion));
            }
        }
        if (!result.issues.empty())
            return result;
    }
    planData(plan).m_requiresSplitScheduling = binder.requiresSplitScheduling();
    const SimulationBindingView bindingView {&planData(plan).m_formulas, &outputProducers};
    SimulationDependencyAnalysis dependencies = analyzeSimulationDependencies(bindingView);
    removeScalarLiteralDependencies(dependencies, planData(plan).m_scalarLiteralTargets);
    SimulationScheduler scheduler(plan);
    const QHash<EntityId, int> simultaneousGroups = scheduler.createSolverGroups(model, binder.integralOwners(),
        dependencies, false, binder, result);
    if (!result.issues.isEmpty())
        return result;
    planData(plan).m_settings = settings;
    planData(plan).m_noiseSeed = noiseSeed;
    planData(plan).m_outputOnly = outputOnly;
    planData(plan).m_references = dependencies.runtime;
    for (const ModelElement &element : document.model().elements()) {
        const QSet<EntityId> runtimeReferences = dependencies.runtime.value(element.id());
        const bool hasExpandedReference = std::any_of(runtimeReferences.begin(), runtimeReferences.end(),
            [&document](EntityId id) { return !document.find(id); });
        if (hasExpandedReference)
            planData(plan).m_sourceReferences.insert(element.id(), sourceAnalysis.references(element.id()));
    }
    planData(plan).m_initializationOrder = boundStateSlots(topologicalOrder(initializationRoots, model, binder.integralOwners(),
        dependencies.initialization, true, result, simultaneousGroups), planData(plan).m_stateSlots);
    const QVector<EntityId> stockInitialization = topologicalOrder(stocks, model, binder.integralOwners(),
        dependencies.initialization, true, result, simultaneousGroups);
    for (EntityId id : stockInitialization) {
        const StateSlot slot = planData(plan).m_stateSlots.value(id);
        if (plan.scalarLiteralTargetKind(id))
            continue;
        if (!planData(plan).m_initializationOrder.contains(slot))
            planData(plan).m_initializationOrder.push_back(slot);
    }
    if (planData(plan).m_requiresSplitScheduling && !dependencies.delayInitialization.isEmpty()) {
        QVector<EntityId> roots = initializationRoots;
        for (EntityId id : stockInitialization) {
            if (plan.scalarLiteralTargetKind(id))
                continue;
            if (!roots.contains(id))
                roots.push_back(id);
        }
        planData(plan).m_initializationTasks = scheduler.insertSolverTasks(advancedEvaluationOrder(roots, model,
            binder.integralOwners(), dependencies, planData(plan).m_stateSlots, result, true, simultaneousGroups),
            simultaneousGroups, true);
        planData(plan).m_initializationOrder.clear();
        for (const SimulationTask &task : planData(plan).m_initializationTasks) {
            if (task.kind == SimulationTaskKind::EvaluateVariable)
                planData(plan).m_initializationOrder.push_back(task.variable);
        }
    } else {
        QVector<SimulationTask> orderedTasks;
        for (StateSlot slot : planData(plan).m_initializationOrder)
            orderedTasks.push_back({SimulationTaskKind::EvaluateVariable, slot, 0});
        planData(plan).m_initializationTasks = scheduler.insertSolverTasks(orderedTasks, simultaneousGroups, true);
    }
    if (planData(plan).m_requiresSplitScheduling) {
        planData(plan).m_evaluationTasks = scheduler.insertSolverTasks(coalesceAdjacentDelayTasks(
            advancedEvaluationOrder(runtimeRoots, model, binder.integralOwners(), dependencies,
                planData(plan).m_stateSlots, result, false, simultaneousGroups),
            dependencies, planData(plan).m_outputOrder), simultaneousGroups, false);
        for (const SimulationTask &task : planData(plan).m_evaluationTasks) {
            if (task.kind == SimulationTaskKind::EvaluateVariable)
                planData(plan).m_evaluationOrder.push_back(task.variable);
        }
    } else {
        planData(plan).m_evaluationOrder = boundStateSlots(topologicalOrder(runtimeRoots, model, binder.integralOwners(),
            dependencies.scheduling, false, result, simultaneousGroups), planData(plan).m_stateSlots);
        QVector<SimulationTask> orderedTasks;
        for (StateSlot slot : planData(plan).m_evaluationOrder)
            orderedTasks.push_back({SimulationTaskKind::EvaluateVariable, slot, 0});
        planData(plan).m_evaluationTasks = scheduler.insertSolverTasks(orderedTasks, simultaneousGroups, false);
    }
    for (EntityId stock : stocks) {
        StockFlows binding;
        binding.stock = stock;
        binding.stockSlot = planData(plan).m_stateSlots.value(stock);
        QVector<EntityId> inflows;
        QVector<EntityId> outflows;
        for (const ExpandedVariable &element : model.variables()) {
            if (element.kind() != ElementKind::Flow)
                continue;
            const FlowEndpoints endpoints = element.flowEndpoints();
            if (endpoints.to == stock)
                inflows.push_back(element.id());
            if (endpoints.from == stock)
                outflows.push_back(element.id());
        }
        std::sort(inflows.begin(), inflows.end());
        std::sort(outflows.begin(), outflows.end());
        for (EntityId flow : inflows)
            appendFlowRatePlan(binding, flow, false, planData(plan).m_stateSlots, planData(plan).m_arrayLayouts);
        for (EntityId flow : outflows)
            appendFlowRatePlan(binding, flow, true, planData(plan).m_stateSlots, planData(plan).m_arrayLayouts);
        planData(plan).m_stockFlows.push_back(std::move(binding));
    }
    if (result.issues.empty()) {
        result.dataSnapshot = std::shared_ptr<const DataSnapshot>(new DataSnapshot(std::move(dataSeries)));
        result.plan = std::move(plan);
    }
    return result;
}

SimulationCompileResult compileSimulation(const Document &document, quint64 modelPlanRevision,
    const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled)
{
    SimulationCompileResult result = compileSimulationInternal(
        document, modelPlanRevision, externalSeries, assertionsEnabled, false);
    if (result.plan) {
        result.dataOptions = prepareSimulationDataOptions(*result.plan, document);
        result.lookupValues = prepareSimulationLookupValues(*result.plan, document);
        if (!result.dataOptions || !result.lookupValues) {
            const bool invalidData = !result.dataOptions;
            result.plan.reset();
            result.dataSnapshot.reset();
            result.dataOptions.reset();
            result.lookupValues.reset();
            addIssue(result, QString(),
                invalidData ? "Data options do not match the simulation plan" : "Lookup values do not match the simulation plan",
                invalidData ? "invalid-data-values" : "invalid-lookup-values");
        }
    }
    return result;
}

std::shared_ptr<const SimulationDataOptions> prepareSimulationDataOptions(
    const SimulationPlan &plan, const Document &document)
{
    QVector<DataInterpolationMode> modes;
    modes.reserve(planData(plan).m_dataLayouts.size());
    for (const DataLayout &layout : planData(plan).m_dataLayouts) {
        const ModelElement *element = document.findByNameKey(layout.nameKey);
        const auto *data = dynamic_cast<const DataVariable *>(element);
        if (!data)
            return {};
        modes.push_back(data->interpolationMode());
    }
    return std::shared_ptr<const SimulationDataOptions>(new SimulationDataOptions(std::move(modes)));
}

std::shared_ptr<const SimulationLookupValues> prepareSimulationLookupValues(
    const SimulationPlan &plan, const Document &document)
{
    QVector<LookupDefinition> values;
    QVector<QString> nameKeys;
    values.reserve(planData(plan).m_lookupLayouts.size());
    nameKeys.reserve(planData(plan).m_lookupLayouts.size());
    for (const LookupLayout &layout : planData(plan).m_lookupLayouts) {
        const ModelElement *element = document.findByNameKey(layout.nameKey);
        if (!element || !element->lookup())
            return {};
        values.push_back(*element->lookup());
        nameKeys.push_back(layout.nameKey);
    }
    return std::shared_ptr<const SimulationLookupValues>(new SimulationLookupValues(std::move(nameKeys), std::move(values)));
}

std::shared_ptr<const SimulationLookupValues> SimulationLookupValues::withChoices(
    const QHash<QString, QString> &choiceKeys, const QHash<QString, LookupAlternatives> &alternatives) const
{
    QVector<LookupDefinition> selected = m_values;
    for (auto it = choiceKeys.constBegin(); it != choiceKeys.constEnd(); ++it) {
        const auto definitions = alternatives.constFind(it.key());
        if (definitions == alternatives.constEnd())
            return {};
        const LookupAlternative *choice = definitions->find(it.value());
        if (!choice)
            return {};
        const int index = m_nameKeys.indexOf(it.key());
        if (index >= 0)
            selected[index] = choice->definition();
    }
    return std::shared_ptr<const SimulationLookupValues>(new SimulationLookupValues(m_nameKeys, std::move(selected)));
}

SimulationDataPreparationResult prepareSimulationDataSnapshot(const SimulationPlan &plan, const Document &document,
    const SimulationDataPreparationContext &context)
{
    SimulationDataPreparationResult result;
    const QVector<DataLayout> &layouts = planData(plan).m_dataLayouts;
    DataCompilationResult data = compileDataSeries(document, context.externalSeries,
        DataCompilationMode::Definitions);
    if (!data.issues.isEmpty()) {
        result.issues = std::move(data.issues);
        return result;
    }
    QVector<DataSeries> series;
    series.reserve(layouts.size());
    for (const DataLayout &layout : layouts) {
        const ModelElement *element = document.findByNameKey(layout.nameKey);
        if (!element || element->kind() != ElementKind::Data || !data.series.contains(element->id())) {
            result.issues.push_back({layout.nameKey, IssueSeverity::Error,
                "Data values do not match the simulation plan", "invalid-data-values", {}});
            return result;
        }
        series.push_back(data.series.value(element->id()));
    }
    result.dataSnapshot = std::shared_ptr<const DataSnapshot>(new DataSnapshot(std::move(series)));
    return result;
}

QVector<ModelIssue> validateSimulationAssertions(const Document &document)
{
    QVector<ModelIssue> issues;
    QSet<QString> assertionNames;
    QSet<QString> disabledNames;
    for (const ConditionalAssertion &assertion : document.assertions()) {
        assertionNames.insert(assertion.nameKey());
        if (!assertion.enabled())
            disabledNames.insert(assertion.nameKey());
        const IssueSeverity severity = assertion.enabled() ? IssueSeverity::Error : IssueSeverity::Warning;
        for (const FormulaIssue &issue : assertion.precondition().issues())
            issues.push_back({assertion.nameKey(), severity, issue.message, QStringLiteral("parse"), issue.span});
        for (const Formula &consequence : assertion.consequences()) {
            for (const FormulaIssue &issue : consequence.issues())
                issues.push_back({assertion.nameKey(), severity, issue.message, QStringLiteral("parse"), issue.span});
        }
    }
    SimulationCompileResult compiled = compileSimulationInternal(document, 0, nullptr, true, true);
    for (ModelIssue issue : compiled.issues) {
        if (!assertionNames.contains(issue.elementNameKey))
            continue;
        if (disabledNames.contains(issue.elementNameKey))
            issue.severity = IssueSeverity::Warning;
        const bool duplicate = std::any_of(issues.begin(), issues.end(), [&issue](const ModelIssue &existing) {
            return existing.elementNameKey == issue.elementNameKey && existing.message == issue.message
                && existing.code == issue.code && existing.span == issue.span;
        });
        if (!duplicate)
            issues.push_back(std::move(issue));
    }
    return issues;
}

SimulationRun SimulationRun::withLookupChoices(QVector<SimulationRunLookupChoice> choices) const
{
    SimulationRun copy = *this;
    copy.m_lookupChoices = std::move(choices);
    return copy;
}

SimulationRun SimulationRun::withInteractiveEditLog(QVector<InteractiveEditEntry> entries) const
{
    SimulationRun copy = *this;
    copy.m_interactiveEditLog = std::move(entries);
    return copy;
}

RunVariableInfo::RunVariableInfo(QString displayName, QString nameKey, QString unit, ElementKind kind,
    std::optional<ScalarLiteralTargetKind> inputKind)
    : m_displayName(std::move(displayName))
    , m_nameKey(std::move(nameKey))
    , m_unit(std::move(unit))
    , m_kind(kind)
    , m_inputKind(inputKind)
{
}

std::optional<SimulationRun> SimulationRun::fromData(SimulationRunData data)
{
    if (!data.settings.isValid() || (data.endTime && !std::isfinite(*data.endTime)))
        return std::nullopt;
    for (double time : data.times) {
        if (!std::isfinite(time))
            return std::nullopt;
    }
    QSet<QString> lookupChoiceNames;
    for (const SimulationRunLookupChoice &choice : data.lookupChoices) {
        if (choice.lookupDisplayName.isEmpty() || choice.lookupNameKey.isEmpty()
            || choice.choiceKey.isEmpty() || choice.choiceDisplayName.isEmpty()
            || lookupChoiceNames.contains(choice.lookupNameKey))
            return std::nullopt;
        lookupChoiceNames.insert(choice.lookupNameKey);
    }
    SimulationRun run;
    run.m_id = data.id;
    run.m_name = std::move(data.name);
    run.m_modelDefinitionRevision = data.modelDefinitionRevision;
    run.m_status = data.status;
    run.m_settings = data.settings;
    run.m_times = std::move(data.times);
    run.m_causes = std::move(data.causes);
    run.m_issues = std::move(data.issues);
    run.m_endTime = data.endTime;
    run.m_literalValues = std::move(data.literalValues);
    run.m_lookupChoices = std::move(data.lookupChoices);
    run.m_interactiveEditLog = std::move(data.interactiveEditLog);
    run.m_histories.resize(data.variables.size());
    for (int index = 0; index < data.variables.size(); ++index) {
        const SimulationRunVariableData &variable = data.variables[index];
        if (variable.nameKey.isEmpty() || run.m_stateSlots.contains(variable.nameKey))
            return std::nullopt;
        VariableHistory &history = run.m_histories[index];
        history.array = variable.array;
        if (variable.array) {
            if (!variable.scalar.isEmpty() || variable.arrayValues.size() != run.m_times.size())
                return std::nullopt;
            QVector<QString> dimensions;
            QVector<std::size_t> shape;
            for (const ArrayValue &value : variable.arrayValues) {
                if (value.dimensions().size() != value.shape().size())
                    return std::nullopt;
                std::size_t count = 1;
                for (std::size_t extent : value.shape())
                    count *= extent;
                if (count != static_cast<std::size_t>(value.values().size()))
                    return std::nullopt;
                if (!dimensions.isEmpty() || !shape.isEmpty()) {
                    if (value.dimensions() != dimensions || value.shape() != shape)
                        return std::nullopt;
                } else {
                    dimensions = value.dimensions();
                    shape = value.shape();
                }
            }
            history.arrayValues = variable.arrayValues;
        } else {
            if (!variable.arrayValues.isEmpty() || variable.scalar.size() != run.m_times.size())
                return std::nullopt;
            history.scalar = variable.scalar;
        }
        run.m_variables.push_back(RunVariableInfo(variable.displayName, variable.nameKey,
            variable.unit, variable.kind, variable.inputKind));
        run.m_stateSlots.insert(variable.nameKey, static_cast<StateSlot>(index));
    }
    for (int index = 0; index < run.m_interactiveEditLog.size(); ++index) {
        const InteractiveEditEntry &entry = run.m_interactiveEditLog[index];
        if (entry.nameKey.isEmpty() || !run.m_stateSlots.contains(entry.nameKey)
            || !std::isfinite(entry.previousValue) || !std::isfinite(entry.newValue)
            || (index > 0 && entry.stepIndex < run.m_interactiveEditLog[index - 1].stepIndex))
            return std::nullopt;
    }
    return run;
}

SimulationRun SimulationRun::withMetadata(SimulationRunMetadata metadata) const
{
    SimulationRun copy = *this;
    copy.m_id = metadata.id;
    copy.m_name = std::move(metadata.name);
    copy.m_modelDefinitionRevision = metadata.modelDefinitionRevision;
    copy.m_variables = std::move(metadata.variables);
    copy.m_causes = std::move(metadata.causes);
    return copy;
}

QVector<QString> SimulationRun::causes(const QString &nameKey) const
{
    return m_causes.value(nameKey);
}

QVector<double> SimulationRun::series(const QString &nameKey) const
{
    const auto slot = m_stateSlots.constFind(nameKey);
    return slot != m_stateSlots.constEnd() && *slot < static_cast<StateSlot>(m_histories.size())
        ? m_histories[*slot].scalar : QVector<double> {};
}

QVector<ArrayValue> SimulationRun::arraySeries(const QString &nameKey) const
{
    const auto slot = m_stateSlots.constFind(nameKey);
    if (slot == m_stateSlots.constEnd() || *slot >= static_cast<StateSlot>(m_histories.size()))
        return {};
    return m_histories[*slot].arrayValues;
}

bool SimulationRun::isArraySeries(const QString &nameKey) const
{
    const auto slot = m_stateSlots.constFind(nameKey);
    return slot != m_stateSlots.constEnd() && *slot < static_cast<StateSlot>(m_histories.size())
        && m_histories[*slot].array;
}

std::optional<double> SimulationRun::literalValue(const QString &nameKey) const
{
    const auto found = m_literalValues.constFind(nameKey);
    return found == m_literalValues.constEnd() ? std::nullopt : std::optional<double>(found.value());
}

std::optional<SimulationRunLookupChoice> SimulationRun::lookupChoice(const QString &nameKey) const
{
    for (const SimulationRunLookupChoice &choice : m_lookupChoices) {
        if (choice.lookupNameKey == nameKey)
            return choice;
    }
    return std::nullopt;
}

namespace {

SimulationLiteralValues sourceLiteralValues(const SimulationPlan &plan)
{
    SimulationLiteralValues values;
    const PlanData &data = planData(plan);
    for (auto it = data.m_scalarLiteralTargets.constBegin(); it != data.m_scalarLiteralTargets.constEnd(); ++it) {
        const ExpandedVariable *element = data.m_model.find(it.key());
        if (!element)
            continue;
        const std::optional<double> value = numericLiteralValue(
            it.value() == ScalarLiteralTargetKind::StockInitialValue ? element->initialFormula() : element->formula());
        if (value)
            values.insert(element->nameKey(), *value);
    }
    return values;
}

} // namespace

SimulationLiteralValues SimulationPlan::defaultLiteralValues() const
{
    return sourceLiteralValues(*this);
}

template <typename T>
quint64 checkpointVectorBytes(const QVector<T> &values)
{
    return static_cast<quint64>(values.size()) * sizeof(T);
}

quint64 checkpointArrayBytes(const ArrayValue &array)
{
    return checkpointVectorBytes(array.dimensions()) + checkpointVectorBytes(array.shape())
        + checkpointVectorBytes(array.values());
}

quint64 checkpointValueBytes(const Value &value)
{
    if (const auto *array = std::get_if<ArrayValue>(&value))
        return sizeof(ArrayValue) + checkpointArrayBytes(*array);
    return sizeof(double);
}

struct SimulationCheckpoint {
    quint64 stepIndex = 0;
    int appliedEntryCount = 0;
    double currentTime = 0.0;
    double nextSave = 0.0;
    bool firstPoint = true;
    SimulationRun run;
    QVector<Value> currentValues;
#ifdef QT_DEBUG
    QVector<bool> initialized;
#endif
    DelayState delayState;
    CachedValueState cachedValueState;
    IntegratedStateState integratedState;
    QVector<double> arrayShiftOutputs;
    ConveyorRunState conveyorState;
    QueueRunState queueState;
    QVector<DelayPlan> delayPlans;
    QVector<ConveyorStatePlan> conveyorPlans;
    QVector<QueueStatePlan> queuePlans;
    QVector<ArrayShiftPlan> arrayShiftPlans;
    QVector<CachedValuePlan> cachedValuePlans;
    QVector<IntegratedStatePlan> integratedStatePlans;
    QVector<DepreciationPlan> depreciationPlans;
    QVector<DepreciationState> depreciationState;
    QVector<IrrPlan> irrPlans;
    QVector<IrrState> irrState;
    QVector<SimultaneousRunState> simultaneousState;
    QVector<FindZeroRunState> findZeroState;
    RandomStreamState randomStreams;
    quint64 estimatedBytes = 0;
};

DataModel runDataModel(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
    const SimulationLiteralValues &literalValues)
{
    DataModel model;
    const PlanData &data = planData(plan);
    model.dimensions = data.m_model.dimensions();
    model.settings = plan.settings();
    QHash<EntityId, int> dataIndices;
    for (int index = 0; index < data.m_dataLayouts.size(); ++index)
        dataIndices.insert(data.m_dataLayouts[index].owner, index);
    for (const ExpandedVariable &element : data.m_model.variables()) {
        DataElement item;
        item.id = element.id();
        item.kind = element.kind();
        item.displayName = element.displayName();
        item.nameKey = element.nameKey();
        item.formula = &element.formula();
        item.elementEquations = &element.elementEquations();
        item.literalVariable = element.kind() == ElementKind::Variable
            && numericLiteralValue(element.formula()).has_value();
        const auto literal = literalValues.constFind(element.nameKey());
        if (item.literalVariable && literal != literalValues.constEnd())
            item.literalOverride = *literal;
        if (element.kind() == ElementKind::Lookup) {
            const auto index = data.m_lookupIndices.constFind(element.id());
            if (index != data.m_lookupIndices.constEnd())
                item.lookup = lookupValues.lookup(*index);
        }
        if (element.kind() == ElementKind::Data) {
            const int index = dataIndices.value(element.id(), -1);
            if (index >= 0) {
                item.dimensions = data.m_dataLayouts[index].dimensions;
                const DataSeries *series = dataSnapshot.series(static_cast<std::size_t>(index));
                item.rawSeries = series;
                item.externalSeries = series;
                if (const DataInterpolationMode *mode = dataOptions.interpolationMode(static_cast<std::size_t>(index)))
                    item.interpolationMode = *mode;
            }
        }
        model.elements.push_back(item);
    }
    model.reindex();
    return model;
}

class SimulationExecution
{
public:
    SimulationExecution(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
        const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
        SimulationLiteralValues literalValues, std::optional<quint32> randomSeedOverride)
        : m_plan(plan)
        , m_dataSnapshot(dataSnapshot)
        , m_dataOptions(dataOptions)
        , m_lookupValues(lookupValues)
        , m_literalValues(std::move(literalValues))
        , m_randomSeedOverride(randomSeedOverride)
        , values {&context.valueArena, 0}
        , resolved {planData(plan).m_model, context, &values, &delayState}
        , formulaEnvironment {planData(plan).m_model, planData(plan).m_formulas, planData(plan).m_outputOrder,
            planData(plan).m_arrayLayouts, planData(plan).m_assignmentTargets, context}
    {
    }

    SimulationRun execute(const SimulationRunner::Cancellation &cancelled);
    bool initialize(const SimulationRunner::Cancellation &cancelled, bool evaluate = true);
    bool advanceOneStep(const SimulationRunner::Cancellation &cancelled,
        const SimulationStepInputs *stepInputs = nullptr, SimulationCheckpoint *checkpoint = nullptr,
        const SimulationStepInputs *nextStepInputs = nullptr);
    SimulationCheckpoint captureCheckpoint() const;
    void restoreCheckpoint(const SimulationCheckpoint &checkpoint);
    bool evaluateCurrentPoint(const SimulationStepInputs *stepInputs = nullptr);
    bool checkCurrentAssertions();
    bool integrateCurrentStep(const SimulationStepInputs *stepInputs = nullptr);
    void restoreLiteralValues(const SimulationStepInputs *stepInputs);
    void resume();

    SimulationRun interactiveResult() const;
    std::optional<double> currentScalarValue(const QString &nameKey) const;
    bool setCurrentScalarValue(const QString &nameKey, double value);
    bool initialized() const { return m_status != ExecutionStatus::NotStarted; }
    bool running() const { return m_status == ExecutionStatus::Running; }
    double time() const { return currentTime; }
    quint64 steps() const { return stepIndex; }

    bool stopWithIssue(SimulationRunStatus status, EntityId id, QString message, QString code,
        SourceSpan span, double currentTime);
    bool failEvaluation(const SimulationIssue &issue);

private:
    enum class ExecutionStatus {
        NotStarted,
        Running,
        Completed,
        Cancelled,
        Failed
    };

    bool initializeData();

    const SimulationPlan &m_plan;
    DataSnapshot m_dataSnapshot;
    const SimulationDataOptions &m_dataOptions;
    const SimulationLookupValues &m_lookupValues;
    SimulationLiteralValues m_literalValues;
    std::optional<quint32> m_randomSeedOverride;
    SimulationRunner::Cancellation cancelled;
    SimulationRun run;
    EvaluationContext context;
    VariableState values;
    DelayState delayState;
    CachedValueState cachedValueState;
    IntegratedStateState integratedState;
    QVector<double> arrayShiftOutputs;
    ConveyorRunState conveyorState;
    QueueRunState queueState;
    QVector<DelayPlan> delayPlans;
    QVector<ConveyorStatePlan> conveyorPlans;
    QVector<QueueStatePlan> queuePlans;
    QVector<ArrayShiftPlan> arrayShiftPlans;
    QVector<CachedValuePlan> cachedValuePlans;
    QVector<IntegratedStatePlan> integratedStatePlans;
    QVector<DepreciationPlan> depreciationPlans;
    QVector<DepreciationState> depreciationState;
    QVector<IrrPlan> irrPlans;
    QVector<IrrState> irrState;
    QVector<SimultaneousRunState> simultaneousState;
    QVector<FindZeroRunState> findZeroState;
    SimulationExecutionContext resolved;
    SimulationFormulaEnvironment formulaEnvironment;
    DelayRateResult delayK1;
    ConveyorRateResult conveyorK1;
    IntegratedRateResult integratedK1;
    ExecutionStatus m_status = ExecutionStatus::NotStarted;
    double currentTime = 0.0;
    double evaluationTime = 0.0;
    double timeStep = 0.0;
    double remaining = 0.0;
    double nextSave = 0.0;
    double timeTolerance = 0.0;
    quint64 stepIndex = 0;
    bool firstPoint = true;
    bool hasIntegratedValues = false;
};

SimulationRunner::SimulationRunner(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues)
    : SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues, plan.defaultLiteralValues())
{
}

SimulationRunner::SimulationRunner(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
    SimulationLiteralValues literalValues, std::optional<quint32> randomSeedOverride)
    : m_plan(plan)
    , m_dataSnapshot(dataSnapshot)
    , m_dataOptions(dataOptions)
    , m_lookupValues(lookupValues)
    , m_literalValues(std::move(literalValues))
    , m_randomSeedOverride(randomSeedOverride)
{
}

bool SimulationExecution::stopWithIssue(SimulationRunStatus status, EntityId id, QString message,
    QString code, SourceSpan span, double currentTime)
{
    m_status = status == SimulationRunStatus::Cancelled ? ExecutionStatus::Cancelled : ExecutionStatus::Failed;
    run.m_status = status;
    run.m_endTime = currentTime;
    run.m_issues.push_back(publicModelIssue(planData(m_plan).m_model, userModelIssue(planData(m_plan).m_model,
        {id, status == SimulationRunStatus::Cancelled ? IssueSeverity::Warning : IssueSeverity::Error,
            std::move(message), std::move(code), span})));
    return false;
}

bool SimulationExecution::failEvaluation(const SimulationIssue &issue)
{
    const bool cancellation = issue.code == QStringLiteral("simulation-cancelled");
    m_status = cancellation ? ExecutionStatus::Cancelled : ExecutionStatus::Failed;
    run.m_status = cancellation ? SimulationRunStatus::Cancelled : SimulationRunStatus::Failed;
    run.m_endTime = evaluationTime;
    run.m_issues.push_back(publicModelIssue(planData(m_plan).m_model, issue));
    return false;
}

ModelIssue conditionalAssertionIssue(const ConditionalAssertionPlan &assertion, QString message, QString code,
    const Formula &source, SourceSpan span)
{
    return {assertion.nameKey, IssueSeverity::Error, std::move(message), std::move(code),
        source.userSpan(span).value_or(SourceSpan {}), assertion.displayName};
}

QString assertionFailureMessage(double currentTime, quint64 stepIndex, const QString &reason)
{
    return QCoreApplication::translate("Simulation", "Assertion failed at time %1 (step %2): %3")
        .arg(currentTime).arg(stepIndex).arg(reason);
}

std::optional<double> evaluateAssertionScalar(const CompiledFormula &formula, const Formula &source,
    EvaluationContext &context, const ConditionalAssertionPlan &assertion, ModelIssue &issue)
{
    const EvaluationResult evaluated = evaluateFormula(formula.root(), context);
    const auto *scalar = evaluated.value ? std::get_if<double>(&*evaluated.value) : nullptr;
    if (!scalar || !std::isfinite(*scalar) || isMissingValue(*scalar)) {
        const QString message = evaluated.value
            ? QCoreApplication::translate("Simulation", "Assertion formula must produce a finite scalar value")
            : evaluated.error;
        const SourceSpan span = evaluated.value ? formula.root()->span() : evaluated.errorSpan;
        issue = conditionalAssertionIssue(assertion, message, QStringLiteral("assertion-evaluation"), source, span);
        return std::nullopt;
    }
    return *scalar;
}

bool SimulationExecution::checkCurrentAssertions()
{
    const AssertionPlan &assertions = planData(m_plan).m_assertions;
    if (assertions.empty())
        return true;
    ++qds_assertion_profile::checks;
    bool failed = false;
    for (const BoundaryAssertionPlan &assertion : assertions.boundaries) {
        const auto *value = std::get_if<double>(&values.value(assertion.state));
        if (!value) {
            run.m_issues.push_back({planData(m_plan).m_model.find(assertion.source)->nameKey(), IssueSeverity::Error,
                QCoreApplication::translate("Simulation", "Boundary Check requires a scalar value at time %1 (step %2)")
                    .arg(currentTime).arg(stepIndex),
                QStringLiteral("assertion-evaluation"), {}});
            failed = true;
            continue;
        }
        ++qds_assertion_profile::boundaryComparisons;
        const bool below = *value < assertion.minimum;
        const bool above = *value > assertion.maximum;
        if (!below && !above)
            continue;
        const double bound = below ? assertion.minimum : assertion.maximum;
        const QString reason = below
            ? QCoreApplication::translate("Simulation", "value %1 is below minimum %2").arg(*value).arg(bound)
            : QCoreApplication::translate("Simulation", "value %1 is above maximum %2").arg(*value).arg(bound);
        run.m_issues.push_back({planData(m_plan).m_model.find(assertion.source)->nameKey(), IssueSeverity::Error,
            assertionFailureMessage(currentTime, stepIndex, reason),
            QStringLiteral("assertion-violation"), {}});
        failed = true;
    }
    for (const ConditionalAssertionPlan &assertion : assertions.conditionals) {
        context.scope = {};
        if (assertion.precondition.root()) {
            ++qds_assertion_profile::preconditionEvaluations;
            ModelIssue issue;
            const std::optional<double> precondition = evaluateAssertionScalar(assertion.precondition,
                assertion.preconditionSource, context, assertion, issue);
            if (!precondition) {
                run.m_issues.push_back(std::move(issue));
                failed = true;
                continue;
            }
            if (*precondition == 0.0)
                continue;
        }
        for (std::size_t index = 0; index < assertion.consequences.size(); ++index) {
            ++qds_assertion_profile::consequenceEvaluations;
            ModelIssue issue;
            const std::optional<double> consequence = evaluateAssertionScalar(assertion.consequences[index],
                assertion.consequenceSources[index], context, assertion, issue);
            if (!consequence) {
                run.m_issues.push_back(std::move(issue));
                failed = true;
                continue;
            }
            if (*consequence != 0.0)
                continue;
            run.m_issues.push_back(conditionalAssertionIssue(assertion,
                assertionFailureMessage(currentTime, stepIndex, assertion.consequenceSources[index].source()),
                QStringLiteral("assertion-violation"), assertion.consequenceSources[index],
                assertion.consequences[index].root()->span()));
            failed = true;
        }
    }
    if (!failed)
        return true;
    m_status = ExecutionStatus::Failed;
    run.m_status = SimulationRunStatus::Failed;
    run.m_endTime = currentTime;
    return false;
}

SimulationRun SimulationRunner::run(const Cancellation &cancelled)
{
    SimulationExecution execution(m_plan, m_dataSnapshot, m_dataOptions, m_lookupValues, m_literalValues,
        m_randomSeedOverride);
    return execution.execute(cancelled);
}

bool SimulationExecution::initializeData()
{
    if (!planData(m_plan).m_hasDerivedData)
        return true;

    const DataModel model = runDataModel(m_plan, m_dataSnapshot, m_dataOptions, m_lookupValues, m_literalValues);
    DataCompilationResult initialized = compileDataSeries(model);
    if (!initialized.issues.isEmpty()) {
        m_status = ExecutionStatus::Failed;
        run.m_status = SimulationRunStatus::Failed;
        run.m_endTime = m_plan.settings().initialTime();
        run.m_issues.append(initialized.issues);
        return false;
    }
    QVector<DataSeries> series;
    const QVector<DataLayout> &layouts = planData(m_plan).m_dataLayouts;
    series.reserve(layouts.size());
    for (const DataLayout &layout : layouts) {
        const auto found = initialized.series.constFind(layout.owner);
        if (found == initialized.series.constEnd()) {
            m_status = ExecutionStatus::Failed;
            run.m_status = SimulationRunStatus::Failed;
            run.m_endTime = m_plan.settings().initialTime();
            run.m_issues.push_back({layout.nameKey, IssueSeverity::Error,
                "Data initialization did not produce a series", "data-initialization", {}});
            return false;
        }
        series.push_back(*found);
    }
    m_dataSnapshot = DataSnapshot(std::move(series));
    return true;
}

SimulationRun SimulationExecution::execute(const SimulationRunner::Cancellation &cancelled)
{
#ifdef QDS_PROFILE_SIMULATION_TIMING
    SimulationProfileTimer runTimer(SimulationProfilePhase::Run);
#endif
    if (!initialize(cancelled))
        return run;
    while (m_status == ExecutionStatus::Running) {
        if (!integrateCurrentStep())
            break;
        if (!evaluateCurrentPoint())
            break;
    }
    return run;
}

bool SimulationExecution::initialize(const SimulationRunner::Cancellation &inputCancelled, bool evaluate)
{
    cancelled = inputCancelled;
    context.cancelled = &cancelled;
#ifdef QDS_PROFILE_SIMULATION_TIMING
    std::optional<SimulationProfileTimer> setupTimer;
    setupTimer.emplace(SimulationProfilePhase::Setup);
#endif
    m_status = ExecutionStatus::Running;
    run = SimulationRun {};
    run.m_settings = m_plan.settings();
    run.m_histories.resize(planData(m_plan).m_outputOrder.size());
    for (const EntityId id : planData(m_plan).m_outputOrder) {
        const ExpandedVariable *element = planData(m_plan).m_model.find(id);
        if (element) {
            run.m_stateSlots.insert(element->nameKey(), planData(m_plan).m_stateSlots.value(id));
            run.m_histories[planData(m_plan).m_stateSlots.value(id)].array = planData(m_plan).m_arrayLayouts.contains(id);
            run.m_variables.push_back(RunVariableInfo(element->displayName(), element->nameKey(),
                element->unit(), element->kind(), m_plan.scalarLiteralTargetKind(id)));
        }
    }

    if (!initializeData())
        return false;

    if (!context.valueArena.configureGlobals(planData(m_plan).m_outputOrder.size(), 3)) {
        m_status = ExecutionStatus::Failed;
        run.m_status = SimulationRunStatus::Failed;
        run.m_issues.push_back({QString(), IssueSeverity::Error, "Cannot allocate simulation value storage",
            "simulation-value-allocation", {}});
        return false;
    }
    values.base = context.valueArena.globalBase(0);
#ifdef QT_DEBUG
    values.initialized.fill(false, planData(m_plan).m_outputOrder.size());
#endif
    for (auto it = planData(m_plan).m_scalarLiteralTargets.constBegin();
         it != planData(m_plan).m_scalarLiteralTargets.constEnd(); ++it) {
        const EntityId id = it.key();
        const ExpandedVariable *element = planData(m_plan).m_model.find(id);
        const auto literal = element ? m_literalValues.constFind(element->nameKey()) : m_literalValues.constEnd();
        if (!element || literal == m_literalValues.constEnd() || !std::isfinite(literal.value())) {
            const Formula *source = element
                ? (it.value() == ScalarLiteralTargetKind::StockInitialValue ? &element->initialFormula() : &element->formula())
                : nullptr;
            const SourceSpan span = source && source->root() ? source->root()->span() : SourceSpan {};
            stopWithIssue(SimulationRunStatus::Failed, id,
                "Scalar literal value is missing or not finite", "invalid-scalar-literal", span, m_plan.settings().initialTime());
            return false;
        }
        const StateSlot slot = planData(m_plan).m_stateSlots.value(id);
        values.value(slot) = literal.value();
        run.m_literalValues.insert(element->nameKey(), literal.value());
#ifdef QT_DEBUG
        values.initialized[slot] = true;
#endif
    }
    cachedValueState.values.resize(planData(m_plan).m_cachedValueSlots);
    cachedValueState.initialized.fill(false, planData(m_plan).m_cachedValueSlots);
    integratedState.values.resize(planData(m_plan).m_integratedStateSlots);
    integratedState.inputs.resize(planData(m_plan).m_integratedStateSlots);
    integratedState.averageTimes.resize(planData(m_plan).m_integratedStateSlots);
    integratedState.discountFactors.resize(planData(m_plan).m_integratedStateSlots);
    integratedState.initialized.fill(false, planData(m_plan).m_integratedStateSlots);
    arrayShiftOutputs.fill(0.0, planData(m_plan).m_arrayShiftSlots);
    conveyorState.levels.resize(planData(m_plan).m_conveyorSlots);
    conveyorState.inputs.resize(planData(m_plan).m_conveyorSlots);
    conveyorState.times.resize(planData(m_plan).m_conveyorSlots);
    conveyorState.leaks.resize(planData(m_plan).m_conveyorSlots);
    conveyorState.orders.fill(0, planData(m_plan).m_conveyorSlots);
    conveyorState.initialized.fill(false, planData(m_plan).m_conveyorSlots);
    conveyorState.touched.fill(false, planData(m_plan).m_conveyorSlots);
    queueState.contents.resize(planData(m_plan).m_queueSlots);
    queueState.totals.resize(planData(m_plan).m_queueSlots);
    queueState.batches.resize(planData(m_plan).m_queueSlots);
    queueState.initialized.fill(false, planData(m_plan).m_queueSlots);
    delayState.levels.resize(planData(m_plan).m_delaySlots);
    delayState.inputs.resize(planData(m_plan).m_delaySlots);
    delayState.times.resize(planData(m_plan).m_delaySlots);
    delayState.currentTimes.resize(planData(m_plan).m_delaySlots);
    delayState.outputs.resize(planData(m_plan).m_delaySlots);
    delayState.initialized.fill(false, planData(m_plan).m_delaySlots);
    delayState.touched.fill(false, planData(m_plan).m_delaySlots);
    delayState.outputValid.fill(false, planData(m_plan).m_delaySlots);
    delayState.orders.fill(0, planData(m_plan).m_delaySlots);
    delayState.pointers.fill(0, planData(m_plan).m_delaySlots);
    delayPlans = planData(m_plan).m_delays;
    conveyorPlans = planData(m_plan).m_conveyors;
    queuePlans = planData(m_plan).m_queues;
    arrayShiftPlans = planData(m_plan).m_arrayShifts;
    cachedValuePlans = planData(m_plan).m_cachedValues;
    integratedStatePlans = planData(m_plan).m_integratedStates;
    depreciationPlans = planData(m_plan).m_depreciations;
    depreciationState.resize(planData(m_plan).m_depreciations.size());
    irrPlans = planData(m_plan).m_irrs;
    irrState.resize(planData(m_plan).m_irrs.size());
    simultaneousState.resize(planData(m_plan).m_simultaneousGroups.size());
    findZeroState.resize(planData(m_plan).m_findZeroGroups.size());
    if (m_plan.settings().integrationMethod() == IntegrationMethod::RungeKutta4) {
        for (int index = 0; index < planData(m_plan).m_simultaneousGroups.size(); ++index)
            simultaneousState[index].previousTime.resize(planData(m_plan).m_simultaneousGroups[index].observed.size());
    }
    for (const EntityId id : planData(m_plan).m_outputOnly) {
        const StateSlot slot = planData(m_plan).m_stateSlots.value(id);
        const auto layout = planData(m_plan).m_arrayLayouts.constFind(id);
        if (layout == planData(m_plan).m_arrayLayouts.constEnd()) {
            values.value(slot) = 0.0;
        } else {
            values.value(slot) = ArrayValue {layout->dimensions(), layout->shape(),
                QVector<double>(static_cast<int>(layout->count()), 0.0)};
        }
#ifdef QT_DEBUG
        values.initialized[slot] = true;
#endif
    }
    for (const DelayPlan &plan : delayPlans) {
        if (!plan.initializeOrder && plan.kind != DelayKind::Fixed) {
            for (std::size_t element = 0; element < plan.count; ++element)
                delayState.orders[plan.base + element] = plan.order;
        }
    }
    currentTime = m_plan.settings().initialTime();
    evaluationTime = currentTime;
    if (m_randomSeedOverride)
        context.randomStreams.setDefaultSeed(*m_randomSeedOverride);
    else if (planData(m_plan).m_noiseSeed)
        context.randomStreams.setDefaultSeed(*planData(m_plan).m_noiseSeed);
    context.initialTime = m_plan.settings().initialTime();
    context.finalTime = m_plan.settings().finalTime();
    context.inputTime = currentTime;
    context.inputDt = m_plan.settings().timeStep();
    resolved.simultaneousGroups = &planData(m_plan).m_simultaneousGroups;
    resolved.simultaneous = &simultaneousState;
    resolved.findZeroGroups = &planData(m_plan).m_findZeroGroups;
    resolved.findZero = &findZeroState;
    resolved.issues = &run.m_issues;
    context.delayPlans = &delayPlans;
    context.delayLevels = &resolved.delays->levels;
    context.delayInputs = &resolved.delays->inputs;
    context.delayTimes = &resolved.delays->times;
    context.delayCurrentTimes = &resolved.delays->currentTimes;
    context.delayOutputs = &resolved.delays->outputs;
    context.delayOrders = &resolved.delays->orders;
    context.delayPointers = &resolved.delays->pointers;
    context.delayInitialized = &resolved.delays->initialized;
    context.delayTouched = &resolved.delays->touched;
    context.delayOutputValid = &resolved.delays->outputValid;
    context.cachedValuePlans = &cachedValuePlans;
    context.cachedValues = &cachedValueState.values;
    context.cachedValueInitialized = &cachedValueState.initialized;
    context.integratedStatePlans = &integratedStatePlans;
    context.depreciationPlans = &depreciationPlans;
    context.depreciationStates = &depreciationState;
    context.irrPlans = &irrPlans;
    context.irrStates = &irrState;
    context.arrayShiftPlans = &arrayShiftPlans;
    context.arrayShiftOutputs = &arrayShiftOutputs;
    context.integratedStateValues = &integratedState.values;
    context.integratedStateInputs = &integratedState.inputs;
    context.integratedStateAverageTimes = &integratedState.averageTimes;
    context.integratedStateDiscountFactors = &integratedState.discountFactors;
    context.integratedStateInitialized = &integratedState.initialized;
    context.conveyorPlans = &conveyorPlans;
    context.conveyorLevels = &conveyorState.levels;
    context.conveyorInputs = &conveyorState.inputs;
    context.conveyorTimes = &conveyorState.times;
    context.conveyorLeaks = &conveyorState.leaks;
    context.conveyorOrders = &conveyorState.orders;
    context.conveyorInitialized = &conveyorState.initialized;
    context.conveyorTouched = &conveyorState.touched;
    context.queuePlans = &queuePlans;
    context.queueContents = &queueState.contents;
    context.queueTotals = &queueState.totals;
    context.delayBatchStates = &queueState.batches;
    context.queueInitialized = &queueState.initialized;
    context.readDimension = [this](const QString &name) {
        return resolved.document.findDimension(name);
    };
    context.dataLayouts = &planData(m_plan).m_dataLayouts;
    context.dataSnapshot = &m_dataSnapshot;
    context.lookupValues = &m_lookupValues;
    context.readData = [this](std::size_t index, double time) -> std::optional<Value> {
        if (index >= static_cast<std::size_t>(planData(m_plan).m_dataLayouts.size()))
            return std::nullopt;
        const DataSeries *series = m_dataSnapshot.series(index);
        const DataInterpolationMode *mode = m_dataOptions.interpolationMode(index);
        if (!series || !mode)
            return std::nullopt;
        return sampleData(*series, *mode, time);
    };
    context.cancelled = &cancelled;
    context.readState = [this](StateSlot slot) -> std::optional<Value> {
        if (slot >= resolved.target->arena->globalCount())
            return std::nullopt;
#ifdef QT_DEBUG
        Q_ASSERT(resolved.target->initialized[slot]);
#endif
        return resolved.target->value(slot);
    };
    context.writeStateSlot = [this](StateSlot slot) -> Value * {
        if (slot >= resolved.target->arena->globalCount())
            return nullptr;
#ifdef QT_DEBUG
        Q_ASSERT(resolved.target->initialized[slot]);
#endif
        return &resolved.target->value(slot);
    };
    if (cancelled && cancelled()) {
        stopWithIssue(SimulationRunStatus::Cancelled, 0, "Simulation cancelled", "simulation-cancelled", {}, currentTime);
        return false;
    }
#ifdef QDS_PROFILE_SIMULATION_TIMING
    setupTimer.reset();
    {
        SimulationProfileTimer initializationTimer(SimulationProfilePhase::Initialization);
#endif
    context.initialization = true;
    std::optional<SimulationIssue> initializationIssue = evaluateScheduled(formulaEnvironment, resolved, delayPlans, conveyorPlans,
        planData(m_plan).m_initializationTasks, currentTime, m_plan.settings().timeStep(), values, delayState, integratedState,
        queueState, conveyorState, evaluationTime);
    if (!initializationIssue)
        initializationIssue = initializeRemainingInitialCalls(formulaEnvironment, planData(m_plan).m_initializationOrder);
    context.initialization = false;
    if (initializationIssue) {
        failEvaluation(*initializationIssue);
        return false;
    }
#ifdef QDS_PROFILE_SIMULATION_TIMING
    }
#endif

    hasIntegratedValues = !planData(m_plan).m_stockFlows.empty()
        || std::any_of(integratedStatePlans.begin(), integratedStatePlans.end(),
            [](const IntegratedStatePlan &plan) {
                return plan.call->integratedStateKind() == IntegratedStateKind::Integral;
            });
    nextSave = m_plan.settings().initialTime() + m_plan.settings().savePeriod();
    firstPoint = true;
    stepIndex = 0;
    timeTolerance = std::numeric_limits<double>::epsilon()
        * std::max(1.0, std::abs(m_plan.settings().finalTime())) * 16.0;
    return !evaluate || evaluateCurrentPoint();
}

bool SimulationExecution::evaluateCurrentPoint(const SimulationStepInputs *stepInputs)
{
    if (cancelled && cancelled()) {
        stopWithIssue(SimulationRunStatus::Cancelled, 0, "Simulation cancelled", "simulation-cancelled", {}, currentTime);
        return false;
    }
    if (m_plan.settings().finalTime() - currentTime <= timeTolerance)
        currentTime = m_plan.settings().finalTime();
    remaining = m_plan.settings().finalTime() - currentTime;
    timeStep = remaining > 0.0 ? std::min(m_plan.settings().timeStep(), remaining) : m_plan.settings().timeStep();
    context.inputTime = currentTime;
    context.inputDt = timeStep;
    if (m_plan.settings().integrationMethod() == IntegrationMethod::RungeKutta4) {
        for (int group = 0; group < planData(m_plan).m_findZeroGroups.size(); ++group)
            findZeroState[group].previousTime = findZeroState[group].previousSolution;
        for (int group = 0; group < planData(m_plan).m_simultaneousGroups.size(); ++group) {
            const SimultaneousGroupPlan &groupPlan = planData(m_plan).m_simultaneousGroups[group];
            for (int index = 0; index < groupPlan.observed.size(); ++index) {
                const auto *value = std::get_if<double>(&values.value(groupPlan.observed[index]));
                if (!value) {
                    stopWithIssue(SimulationRunStatus::Failed, groupPlan.owner,
                        "SIMULTANEOUS group produced an array", "unsupported-simultaneous-array", {}, currentTime);
                    return false;
                }
                simultaneousState[group].previousTime[index] = *value;
            }
        }
    }
    context.discreteBoundary = stepIndex != 0;
    if (stepInputs) {
        for (auto it = stepInputs->constBegin(); it != stepInputs->constEnd(); ++it) {
            values.value(it.key()) = it.value();
#ifdef QT_DEBUG
            values.initialized[it.key()] = true;
#endif
        }
    }
    const std::optional<SimulationIssue> evaluationIssue = evaluateScheduled(formulaEnvironment, resolved,
        delayPlans, conveyorPlans, planData(m_plan).m_evaluationTasks, currentTime, timeStep, values, delayState,
        integratedState, queueState, conveyorState, evaluationTime, false, stepInputs);
    context.discreteBoundary = false;
    if (evaluationIssue) {
        failEvaluation(*evaluationIssue);
        return false;
    }
    if (!planData(m_plan).m_assertions.empty() && !checkCurrentAssertions())
        return false;
#ifdef QDS_PROFILE_SIMULATION_TIMING
    std::optional<SimulationProfileTimer> ratesTimer;
    ratesTimer.emplace(SimulationProfilePhase::Rates);
#endif
    delayRates(delayPlans, delayState, DelayRateStage::ActualStep, delayK1);
    if (delayK1.issue) {
        failEvaluation(*delayK1.issue);
        return false;
    }
    conveyorRates(conveyorPlans, conveyorState, conveyorK1);
    if (conveyorK1.issue) {
        failEvaluation(*conveyorK1.issue);
        return false;
    }
    integratedRates(formulaEnvironment, integratedStatePlans, integratedK1);
    if (integratedK1.issue) {
        failEvaluation(*integratedK1.issue);
        return false;
    }
#ifdef QDS_PROFILE_SIMULATION_TIMING
    ratesTimer.reset();
#endif

    const bool currentSample = !run.m_times.isEmpty() && run.m_times.back() == currentTime;
    if (firstPoint || currentSample || currentTime + timeTolerance >= nextSave || remaining <= 0.0) {
#ifdef QDS_PROFILE_SIMULATION_TIMING
        SimulationProfileTimer historyTimer(SimulationProfilePhase::History);
#endif
        const bool append = run.m_times.isEmpty() || run.m_times.back() != currentTime;
        if (append) {
            run.m_times.push_back(currentTime);
            for (int index = 0; index < planData(m_plan).m_outputOrder.size(); ++index) {
                const StateSlot slot = static_cast<StateSlot>(index);
                const Value &value = values.value(slot);
                if (const auto *scalar = std::get_if<double>(&value))
                    run.m_histories[slot].scalar.push_back(*scalar);
                else
                    run.m_histories[slot].arrayValues.push_back(std::get<ArrayValue>(value));
            }
        } else {
            for (int index = 0; index < planData(m_plan).m_outputOrder.size(); ++index) {
                const StateSlot slot = static_cast<StateSlot>(index);
                const Value &value = values.value(slot);
                SimulationRun::VariableHistory &history = run.m_histories[slot];
                if (const auto *scalar = std::get_if<double>(&value))
                    history.scalar.back() = *scalar;
                else
                    history.arrayValues.back() = std::get<ArrayValue>(value);
            }
        }
        firstPoint = false;
        while (nextSave <= currentTime + timeTolerance)
            nextSave += m_plan.settings().savePeriod();
    }
    if (remaining <= 0.0) {
        m_status = ExecutionStatus::Completed;
        run.m_status = SimulationRunStatus::Completed;
        run.m_endTime = currentTime;
    }
    return true;
}

bool SimulationExecution::integrateCurrentStep(const SimulationStepInputs *stepInputs)
{
#ifdef QDS_PROFILE_SIMULATION_TIMING
        {
            SimulationProfileTimer advanceTimer(SimulationProfilePhase::Advance);
#endif
        QDS_ADVANCE_PROFILE_TIMER();
        VariableState nextValues {values.arena, values.arena->globalBase(1)};
        if (hasIntegratedValues)
            copyVariableState(values, nextValues);
        else
            nextValues.base = values.base;
        DelayState nextDelays = delayState;
        IntegratedStateState nextIntegrated = integratedState;
        QueueRunState nextQueues = queueState;
        ConveyorRunState nextConveyors = conveyorState;
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Integrate);
        if (m_plan.settings().integrationMethod() == IntegrationMethod::Euler) {
            const NetRateResult rates = netRates(planData(m_plan).m_stockFlows, values);
            if (rates.issue)
                return failEvaluation(*rates.issue);
            for (const StockFlows &binding : planData(m_plan).m_stockFlows)
                nextValues.value(binding.stockSlot) = integratedValue(values.value(binding.stockSlot), rates.values[binding.stockSlot], timeStep);
            advanceConveyors(conveyorPlans, nextConveyors, conveyorK1.values, timeStep);
            advanceIntegrated(integratedStatePlans, nextIntegrated, nextValues, timeStep,
                [this](std::size_t slot, const Value &) { return integratedK1.values[slot]; });
            for (const DelayPlan &plan : delayPlans) {
                if (!hasDifferentialState(plan.kind))
                    continue;
                for (std::size_t element = 0; element < plan.count; ++element) {
                    const int order = delayState.orders[plan.base + element];
                    for (int level = 0; level < order; ++level) {
                        const std::size_t slot = plan.base + level * plan.count + element;
                        nextDelays.levels[slot] += delayK1.values[slot] * timeStep;
                    }
                }
            }
        } else {
            const NetRateResult k1 = netRates(planData(m_plan).m_stockFlows, values);
            if (k1.issue)
                return failEvaluation(*k1.issue);
            VariableState stage {values.arena, values.arena->globalBase(2)};
            copyVariableState(values, stage);
            DelayState stageDelays = delayState;
            IntegratedStateState stageIntegrated = integratedState;
            QueueRunState stageQueues = nextQueues;
            ConveyorRunState stageConveyors = nextConveyors;
            for (const StockFlows &binding : planData(m_plan).m_stockFlows)
                stage.value(binding.stockSlot) = integratedValue(values.value(binding.stockSlot), k1.values[binding.stockSlot], timeStep / 2.0);
            advanceIntegrated(integratedStatePlans, stageIntegrated, stage, timeStep / 2.0,
                [this](std::size_t slot, const Value &) { return integratedK1.values[slot]; });
            advanceContinuousDelayStages(delayPlans, stageDelays, delayK1.values, timeStep / 2.0);
                if (const auto issue = evaluateScheduled(formulaEnvironment, resolved, delayPlans, conveyorPlans,
                    planData(m_plan).m_evaluationTasks, currentTime + timeStep / 2.0, timeStep, stage, stageDelays,
                    stageIntegrated, stageQueues, stageConveyors, evaluationTime, true, stepInputs))
                return failEvaluation(*issue);
            DelayRateResult delayK2;
            delayRates(delayPlans, stageDelays, DelayRateStage::Intermediate, delayK2);
            if (delayK2.issue)
                return failEvaluation(*delayK2.issue);
            ConveyorRateResult conveyorRateK2;
            conveyorRates(conveyorPlans, stageConveyors, conveyorRateK2);
            if (conveyorRateK2.issue)
                return failEvaluation(*conveyorRateK2.issue);
            IntegratedRateResult integratedK2;
            integratedRates(formulaEnvironment, integratedStatePlans, integratedK2);
            if (integratedK2.issue)
                return failEvaluation(*integratedK2.issue);
            const NetRateResult k2 = netRates(planData(m_plan).m_stockFlows, stage);
            if (k2.issue)
                return failEvaluation(*k2.issue);

            copyVariableState(values, stage);
            stageDelays = delayState;
            stageIntegrated = integratedState;
            for (const StockFlows &binding : planData(m_plan).m_stockFlows)
                stage.value(binding.stockSlot) = integratedValue(values.value(binding.stockSlot), k2.values[binding.stockSlot], timeStep / 2.0);
            advanceIntegrated(integratedStatePlans, stageIntegrated, stage, timeStep / 2.0,
                [&integratedK2](std::size_t slot, const Value &) { return integratedK2.values[slot]; });
            advanceContinuousDelayStages(delayPlans, stageDelays, delayK2.values, timeStep / 2.0);
            advanceConveyors(conveyorPlans, stageConveyors, conveyorRateK2.values, timeStep / 2.0);
                if (const auto issue = evaluateScheduled(formulaEnvironment, resolved, delayPlans, conveyorPlans,
                    planData(m_plan).m_evaluationTasks, currentTime + timeStep / 2.0, timeStep, stage, stageDelays,
                    stageIntegrated, stageQueues, stageConveyors, evaluationTime, true, stepInputs))
                return failEvaluation(*issue);
            DelayRateResult delayK3;
            delayRates(delayPlans, stageDelays, DelayRateStage::Intermediate, delayK3);
            if (delayK3.issue)
                return failEvaluation(*delayK3.issue);
            ConveyorRateResult conveyorRateK3;
            conveyorRates(conveyorPlans, stageConveyors, conveyorRateK3);
            if (conveyorRateK3.issue)
                return failEvaluation(*conveyorRateK3.issue);
            IntegratedRateResult integratedK3;
            integratedRates(formulaEnvironment, integratedStatePlans, integratedK3);
            if (integratedK3.issue)
                return failEvaluation(*integratedK3.issue);
            const NetRateResult k3 = netRates(planData(m_plan).m_stockFlows, stage);
            if (k3.issue)
                return failEvaluation(*k3.issue);

            copyVariableState(values, stage);
            stageDelays = delayState;
            stageIntegrated = integratedState;
            for (const StockFlows &binding : planData(m_plan).m_stockFlows)
                stage.value(binding.stockSlot) = integratedValue(values.value(binding.stockSlot), k3.values[binding.stockSlot], timeStep);
            advanceIntegrated(integratedStatePlans, stageIntegrated, stage, timeStep,
                [&integratedK3](std::size_t slot, const Value &) { return integratedK3.values[slot]; });
            advanceContinuousDelayStages(delayPlans, stageDelays, delayK3.values, timeStep);
            advanceConveyors(conveyorPlans, stageConveyors, conveyorRateK3.values, timeStep);
                if (const auto issue = evaluateScheduled(formulaEnvironment, resolved, delayPlans, conveyorPlans,
                    planData(m_plan).m_evaluationTasks, currentTime + timeStep, timeStep, stage, stageDelays,
                    stageIntegrated, stageQueues, stageConveyors, evaluationTime, true, stepInputs))
                return failEvaluation(*issue);
            DelayRateResult delayK4;
            delayRates(delayPlans, stageDelays, DelayRateStage::Intermediate, delayK4);
            if (delayK4.issue)
                return failEvaluation(*delayK4.issue);
            ConveyorRateResult conveyorRateK4;
            conveyorRates(conveyorPlans, stageConveyors, conveyorRateK4);
            if (conveyorRateK4.issue)
                return failEvaluation(*conveyorRateK4.issue);
            IntegratedRateResult integratedK4;
            integratedRates(formulaEnvironment, integratedStatePlans, integratedK4);
            if (integratedK4.issue)
                return failEvaluation(*integratedK4.issue);
            const NetRateResult k4 = netRates(planData(m_plan).m_stockFlows, stage);
            if (k4.issue)
                return failEvaluation(*k4.issue);

            for (const StockFlows &binding : planData(m_plan).m_stockFlows) {
                const Value rate = weightedRate(values.value(binding.stockSlot), k1.values[binding.stockSlot],
                    k2.values[binding.stockSlot], k3.values[binding.stockSlot], k4.values[binding.stockSlot], timeStep);
                nextValues.value(binding.stockSlot) = integratedValue(values.value(binding.stockSlot), rate, 1.0);
            }
            advanceIntegrated(integratedStatePlans, nextIntegrated, nextValues, 1.0,
                [&](std::size_t slot, const Value &current) {
                    return weightedRate(current, integratedK1.values[slot], integratedK2.values[slot],
                        integratedK3.values[slot], integratedK4.values[slot], timeStep);
                });
            for (const DelayPlan &plan : delayPlans) {
                if (!hasDifferentialState(plan.kind))
                    continue;
                for (std::size_t element = 0; element < plan.count; ++element) {
                    const int order = delayState.orders[plan.base + element];
                    for (int stage = 0; stage < order; ++stage) {
                        const std::size_t slot = plan.base + stage * plan.count + element;
                        if (plan.discrete) {
                            nextDelays.levels[slot] += delayK1.values[slot] * timeStep;
                        } else {
                            nextDelays.levels[slot] += (delayK1.values[slot] + 2.0 * delayK2.values[slot]
                                + 2.0 * delayK3.values[slot] + delayK4.values[slot]) * timeStep / 6.0;
                        }
                    }
                }
            }
            for (const ConveyorStatePlan &plan : conveyorPlans) {
                for (std::size_t flat = 0; flat < plan.count; ++flat) {
                    const int order = conveyorState.orders[plan.base + flat];
                    for (int level = 0; level < order; ++level) {
                        const std::size_t slot = plan.base + flat * ConveyorStatePlan::maximumOrder + level;
                        nextConveyors.levels[slot] += (conveyorK1.values[slot] + 2.0 * conveyorRateK2.values[slot]
                            + 2.0 * conveyorRateK3.values[slot] + conveyorRateK4.values[slot]) * timeStep / 6.0;
                    }
                }
            }
        }
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Validate);
        for (const StockFlows &binding : planData(m_plan).m_stockFlows) {
            if (!finiteValue(nextValues.value(binding.stockSlot)))
                return stopWithIssue(SimulationRunStatus::Failed, binding.stock,
                    "Stock integration produced a non-finite value", "non-finite-simulation-value", {}, currentTime);
        }
        for (const double level : nextDelays.levels) {
            if (!std::isfinite(level))
                return stopWithIssue(SimulationRunStatus::Failed, 0,
                    "Delay integration produced a non-finite value", "non-finite-simulation-value", {}, currentTime);
        }
        for (const double value : nextIntegrated.values) {
            if (!std::isfinite(value))
                return stopWithIssue(SimulationRunStatus::Failed, 0,
                    "Integrated state produced a non-finite value", "non-finite-simulation-value", {}, currentTime);
        }
        for (const double level : nextConveyors.levels) {
            if (!std::isfinite(level))
                return stopWithIssue(SimulationRunStatus::Failed, 0,
                    "Conveyor integration produced a non-finite value", "non-finite-simulation-value", {}, currentTime);
        }
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Publish);
        advanceDelayOutputs(delayPlans, nextDelays);
        evaluationTime = currentTime;
        context.time = currentTime;
        context.timeStep = timeStep;
        selectSimulationState(resolved, values, delayState, integratedState, nextQueues, nextConveyors);
        if (const auto issue = advanceIrrs(formulaEnvironment, irrPlans, irrState, currentTime, timeStep))
            return failEvaluation(*issue);
        if (const auto issue = advanceDepreciations(formulaEnvironment, depreciationPlans, depreciationState,
                currentTime, timeStep))
            return failEvaluation(*issue);
        if (const auto issue = advanceNetPresentValues(formulaEnvironment, integratedStatePlans, nextIntegrated, timeStep))
            return failEvaluation(*issue);
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Previous);
        if (const auto issue = advancePreviousValues(formulaEnvironment, planData(m_plan).m_evaluationOrder))
            return failEvaluation(*issue);
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Queues);
        if (const auto issue = advanceQueues(formulaEnvironment, queuePlans, nextQueues, timeStep))
            return failEvaluation(*issue);
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::ArrayShift);
        if (!arrayShiftPlans.isEmpty()) {
            if (const auto issue = advanceArrayShifts(arrayShiftPlans, integratedStatePlans,
                    planData(m_plan).m_model, context, nextValues, nextIntegrated, arrayShiftOutputs))
                return failEvaluation(*issue);
        }
        QDS_ADVANCE_PROFILE_PHASE(qds_advance_profile::Phase::Commit);
        if (hasIntegratedValues) {
            std::swap(values.base, nextValues.base);
#ifdef QT_DEBUG
            values.initialized.swap(nextValues.initialized);
#endif
        }
        delayState = std::move(nextDelays);
        integratedState = std::move(nextIntegrated);
        queueState = std::move(nextQueues);
        conveyorState = std::move(nextConveyors);
        for (auto &plan : delayPlans)
            plan.shapeLocked = true;
        for (auto &plan : cachedValuePlans)
            plan.shapeLocked = true;
        for (auto &plan : integratedStatePlans)
            plan.shapeLocked = true;
#ifdef QDS_PROFILE_SIMULATION_TIMING
        }
#endif
        const double previousTime = currentTime;
        ++stepIndex;
        currentTime = std::min(m_plan.settings().finalTime(),
            m_plan.settings().initialTime() + static_cast<double>(stepIndex) * m_plan.settings().timeStep());
        if (m_plan.settings().finalTime() - currentTime <= timeTolerance)
            currentTime = m_plan.settings().finalTime();
        if (timeStep <= 0.0 || currentTime == previousTime)
            return stopWithIssue(SimulationRunStatus::Failed, 0, "Simulation time did not advance", "simulation-time-stalled", {}, currentTime);
    return true;
}

void SimulationExecution::restoreLiteralValues(const SimulationStepInputs *stepInputs)
{
    if (!stepInputs)
        return;
    for (auto it = stepInputs->constBegin(); it != stepInputs->constEnd(); ++it) {
        const EntityId id = planData(m_plan).m_outputOrder[it.key()];
        const auto inputKind = m_plan.scalarLiteralTargetKind(id);
        if (!inputKind || *inputKind == ScalarLiteralTargetKind::StockInitialValue)
            continue;
        const ExpandedVariable *element = planData(m_plan).m_model.find(id);
        const auto literal = element ? m_literalValues.constFind(element->nameKey()) : m_literalValues.constEnd();
        if (literal != m_literalValues.constEnd())
            values.value(it.key()) = literal.value();
    }
}

SimulationCheckpoint SimulationExecution::captureCheckpoint() const
{
    SimulationCheckpoint checkpoint;
    checkpoint.stepIndex = stepIndex;
    checkpoint.currentTime = currentTime;
    checkpoint.nextSave = nextSave;
    checkpoint.firstPoint = firstPoint;
    checkpoint.run = run;
    checkpoint.currentValues.resize(planData(m_plan).m_outputOrder.size());
    for (int slot = 0; slot < checkpoint.currentValues.size(); ++slot)
        checkpoint.currentValues[slot] = values.value(static_cast<StateSlot>(slot));
#ifdef QT_DEBUG
    checkpoint.initialized = values.initialized;
#endif
    checkpoint.delayState = delayState;
    checkpoint.cachedValueState = cachedValueState;
    checkpoint.integratedState = integratedState;
    checkpoint.arrayShiftOutputs = arrayShiftOutputs;
    checkpoint.conveyorState = conveyorState;
    checkpoint.queueState = queueState;
    checkpoint.delayPlans = delayPlans;
    checkpoint.conveyorPlans = conveyorPlans;
    checkpoint.queuePlans = queuePlans;
    checkpoint.arrayShiftPlans = arrayShiftPlans;
    checkpoint.cachedValuePlans = cachedValuePlans;
    checkpoint.integratedStatePlans = integratedStatePlans;
    checkpoint.depreciationPlans = depreciationPlans;
    checkpoint.depreciationState = depreciationState;
    checkpoint.irrPlans = irrPlans;
    checkpoint.irrState = irrState;
    checkpoint.simultaneousState.resize(simultaneousState.size());
    for (int index = 0; index < simultaneousState.size(); ++index) {
        checkpoint.simultaneousState[index].previousTime = simultaneousState[index].previousTime;
        checkpoint.simultaneousState[index].iterations = simultaneousState[index].iterations;
    }
    checkpoint.findZeroState.resize(findZeroState.size());
    for (int index = 0; index < findZeroState.size(); ++index) {
        checkpoint.findZeroState[index].previousSolution = findZeroState[index].previousSolution;
        checkpoint.findZeroState[index].previousTime = findZeroState[index].previousTime;
    }
    checkpoint.randomStreams = context.randomStreams;

    quint64 bytes = sizeof(SimulationCheckpoint);
    bytes += checkpointVectorBytes(run.m_times);
    for (const SimulationRun::VariableHistory &history : run.m_histories) {
        bytes += checkpointVectorBytes(history.scalar);
        bytes += checkpointVectorBytes(history.arrayValues);
        for (const ArrayValue &array : history.arrayValues)
            bytes += checkpointArrayBytes(array);
    }
    bytes += checkpointVectorBytes(checkpoint.currentValues);
    for (const Value &value : checkpoint.currentValues)
        bytes += checkpointValueBytes(value);
    bytes += checkpointVectorBytes(checkpoint.delayState.levels) + checkpointVectorBytes(checkpoint.delayState.inputs)
        + checkpointVectorBytes(checkpoint.delayState.times) + checkpointVectorBytes(checkpoint.delayState.currentTimes)
        + checkpointVectorBytes(checkpoint.delayState.outputs) + checkpointVectorBytes(checkpoint.delayState.orders)
        + checkpointVectorBytes(checkpoint.delayState.pointers) + checkpointVectorBytes(checkpoint.delayState.initialized)
        + checkpointVectorBytes(checkpoint.delayState.touched) + checkpointVectorBytes(checkpoint.delayState.outputValid);
    bytes += checkpointVectorBytes(checkpoint.cachedValueState.values)
        + checkpointVectorBytes(checkpoint.cachedValueState.initialized);
    bytes += checkpointVectorBytes(checkpoint.integratedState.values) + checkpointVectorBytes(checkpoint.integratedState.inputs)
        + checkpointVectorBytes(checkpoint.integratedState.averageTimes)
        + checkpointVectorBytes(checkpoint.integratedState.discountFactors)
        + checkpointVectorBytes(checkpoint.integratedState.initialized);
    bytes += checkpointVectorBytes(checkpoint.arrayShiftOutputs);
    bytes += checkpointVectorBytes(checkpoint.conveyorState.levels) + checkpointVectorBytes(checkpoint.conveyorState.inputs)
        + checkpointVectorBytes(checkpoint.conveyorState.times) + checkpointVectorBytes(checkpoint.conveyorState.leaks)
        + checkpointVectorBytes(checkpoint.conveyorState.orders) + checkpointVectorBytes(checkpoint.conveyorState.initialized)
        + checkpointVectorBytes(checkpoint.conveyorState.touched);
    bytes += checkpointVectorBytes(checkpoint.queueState.contents) + checkpointVectorBytes(checkpoint.queueState.totals)
        + checkpointVectorBytes(checkpoint.queueState.batches) + checkpointVectorBytes(checkpoint.queueState.initialized);
    for (const QVector<double> &contents : checkpoint.queueState.contents)
        bytes += checkpointVectorBytes(contents);
    bytes += checkpointVectorBytes(checkpoint.delayPlans) + checkpointVectorBytes(checkpoint.conveyorPlans)
        + checkpointVectorBytes(checkpoint.queuePlans) + checkpointVectorBytes(checkpoint.arrayShiftPlans)
        + checkpointVectorBytes(checkpoint.cachedValuePlans) + checkpointVectorBytes(checkpoint.integratedStatePlans)
        + checkpointVectorBytes(checkpoint.depreciationPlans) + checkpointVectorBytes(checkpoint.irrPlans);
    bytes += checkpointVectorBytes(checkpoint.depreciationState) + checkpointVectorBytes(checkpoint.irrState);
    for (const DepreciationState &state : checkpoint.depreciationState) {
        for (const DepreciationElementState &element : state.elements) {
            bytes += checkpointVectorBytes(element.schedule) + checkpointVectorBytes(element.weights)
                + checkpointVectorBytes(element.assets);
        }
    }
    for (const IrrState &state : checkpoint.irrState) {
        for (const IrrElementState &element : state.elements)
            bytes += checkpointVectorBytes(element.fiscalCash);
    }
    bytes += checkpointVectorBytes(checkpoint.simultaneousState) + checkpointVectorBytes(checkpoint.findZeroState);
    for (const SimultaneousRunState &state : checkpoint.simultaneousState)
        bytes += checkpointVectorBytes(state.previousTime);
    for (const FindZeroRunState &state : checkpoint.findZeroState) {
        if (state.previousSolution)
            bytes += checkpointValueBytes(*state.previousSolution);
        if (state.previousTime)
            bytes += checkpointValueBytes(*state.previousTime);
    }
    bytes += static_cast<quint64>(checkpoint.randomStreams.streamCount()) * (sizeof(quint32) + sizeof(std::mt19937));
    checkpoint.estimatedBytes = bytes;
    return checkpoint;
}

void SimulationExecution::restoreCheckpoint(const SimulationCheckpoint &checkpoint)
{
    run = checkpoint.run;
    for (int slot = 0; slot < checkpoint.currentValues.size(); ++slot)
        values.value(static_cast<StateSlot>(slot)) = checkpoint.currentValues[slot];
#ifdef QT_DEBUG
    values.initialized = checkpoint.initialized;
#endif
    delayState = checkpoint.delayState;
    cachedValueState = checkpoint.cachedValueState;
    integratedState = checkpoint.integratedState;
    arrayShiftOutputs = checkpoint.arrayShiftOutputs;
    conveyorState = checkpoint.conveyorState;
    queueState = checkpoint.queueState;
    delayPlans = checkpoint.delayPlans;
    conveyorPlans = checkpoint.conveyorPlans;
    queuePlans = checkpoint.queuePlans;
    arrayShiftPlans = checkpoint.arrayShiftPlans;
    cachedValuePlans = checkpoint.cachedValuePlans;
    integratedStatePlans = checkpoint.integratedStatePlans;
    depreciationPlans = checkpoint.depreciationPlans;
    depreciationState = checkpoint.depreciationState;
    irrPlans = checkpoint.irrPlans;
    irrState = checkpoint.irrState;
    simultaneousState = checkpoint.simultaneousState;
    findZeroState = checkpoint.findZeroState;
    context.randomStreams = checkpoint.randomStreams;
    currentTime = checkpoint.currentTime;
    nextSave = checkpoint.nextSave;
    firstPoint = checkpoint.firstPoint;
    stepIndex = checkpoint.stepIndex;
    m_status = ExecutionStatus::Running;
    selectSimulationState(resolved, values, delayState, integratedState, queueState, conveyorState);
}

bool SimulationExecution::advanceOneStep(const SimulationRunner::Cancellation &inputCancelled,
    const SimulationStepInputs *stepInputs, SimulationCheckpoint *checkpoint,
    const SimulationStepInputs *nextStepInputs)
{
    cancelled = inputCancelled;
    context.cancelled = &cancelled;
    if (m_status == ExecutionStatus::Cancelled)
        resume();
    if (!running())
        return false;
    if (cancelled && cancelled())
        return stopWithIssue(SimulationRunStatus::Cancelled, 0, "Simulation cancelled", "simulation-cancelled", {}, currentTime);
    if (!integrateCurrentStep(stepInputs))
        return false;
    restoreLiteralValues(stepInputs);
    if (checkpoint)
        *checkpoint = captureCheckpoint();
    return evaluateCurrentPoint(nextStepInputs);
}

void SimulationExecution::resume()
{
    if (currentTime >= m_plan.settings().finalTime()) {
        m_status = ExecutionStatus::Completed;
        run.m_status = SimulationRunStatus::Completed;
    } else {
        m_status = ExecutionStatus::Running;
    }
}

SimulationRun SimulationExecution::interactiveResult() const
{
    SimulationRun projection = run;
    if (m_status == ExecutionStatus::Running) {
        projection.m_status = SimulationRunStatus::Completed;
        projection.m_endTime = currentTime;
    }
    return projection;
}

std::optional<double> SimulationExecution::currentScalarValue(const QString &nameKey) const
{
    if (!initialized())
        return std::nullopt;
    const ExpandedVariable *element = planData(m_plan).m_model.findByName(nameKey);
    if (!element || planData(m_plan).m_arrayLayouts.contains(element->id()))
        return std::nullopt;
    const StateSlot slot = planData(m_plan).m_stateSlots.value(element->id());
    const auto *scalar = std::get_if<double>(&values.value(slot));
    return scalar ? std::optional<double>(*scalar) : std::nullopt;
}

bool SimulationExecution::setCurrentScalarValue(const QString &nameKey, double value)
{
    if (!initialized())
        return false;
    const ExpandedVariable *element = planData(m_plan).m_model.findByName(nameKey);
    if (!element || planData(m_plan).m_arrayLayouts.contains(element->id()))
        return false;
    const StateSlot slot = planData(m_plan).m_stateSlots.value(element->id());
    const auto *scalar = std::get_if<double>(&values.value(slot));
    if (!scalar)
        return false;
    values.value(slot) = value;
#ifdef QT_DEBUG
    values.initialized[slot] = true;
#endif
    if (!run.m_times.isEmpty() && run.m_times.back() == currentTime) {
        SimulationRun::VariableHistory &history = run.m_histories[slot];
        if (!history.array && history.scalar.size() == run.m_times.size())
            history.scalar.back() = value;
    }
    if (m_status == ExecutionStatus::Cancelled)
        resume();
    return true;
}

class InteractiveSimulationSession::Impl
{
public:
    Impl(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
        const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues,
        SimulationLiteralValues literalValues, std::optional<quint32> randomSeedOverride,
        InteractiveSimulationSettings settings)
        : plan(plan)
        , dataSnapshot(dataSnapshot)
        , dataOptions(dataOptions)
        , lookupValues(lookupValues)
        , literalValues(std::move(literalValues))
        , checkpointInterval(settings.checkpointIntervalSteps())
    {
        if (this->literalValues.isEmpty())
            this->literalValues = plan.defaultLiteralValues();
        RandomStreamState streams;
        randomSeed = randomSeedOverride.value_or(plan.noiseSeed().value_or(streams.defaultSeed()));
    }

    std::unique_ptr<SimulationExecution> makeExecution() const
    {
        return std::make_unique<SimulationExecution>(plan, dataSnapshot, dataOptions, lookupValues, literalValues, randomSeed);
    }

    SimulationStepInputs inputsAtStep(const QVector<InteractiveEditEntry> &entries, quint64 step,
        const SimulationStepInputs &heldValues) const
    {
        SimulationStepInputs inputs = heldValues;
        int first = entries.size();
        while (first > 0 && entries[first - 1].stepIndex == step)
            --first;
        for (int index = first; index < entries.size(); ++index) {
            const InteractiveEditEntry &entry = entries[index];
            const ExpandedVariable *element = planData(plan).m_model.findByName(entry.nameKey);
            if (!element)
                continue;
            const StateSlot slot = planData(plan).m_stateSlots.value(element->id());
            if (entry.newHeld || !entry.previousHeld)
                inputs.insert(slot, entry.newValue);
            else
                inputs.remove(slot);
        }
        return inputs;
    }

    bool hasEntriesAtStep(const QVector<InteractiveEditEntry> &entries, quint64 step) const
    {
        return !entries.isEmpty() && entries.back().stepIndex == step;
    }

    bool applyEntriesAtStep(SimulationExecution &execution, const QVector<InteractiveEditEntry> &entries,
        quint64 step, int &position, SimulationStepInputs &heldValues, SimulationStepInputs &inputs) const
    {
        inputs = heldValues;
        if (position < entries.size() && entries[position].stepIndex < step)
            return false;
        while (position < entries.size() && entries[position].stepIndex == step) {
            const InteractiveEditEntry &entry = entries[position++];
            const ExpandedVariable *element = planData(plan).m_model.findByName(entry.nameKey);
            if (!element || !execution.setCurrentScalarValue(entry.nameKey, entry.newValue))
                return false;
            const StateSlot slot = planData(plan).m_stateSlots.value(element->id());
            if (entry.newHeld)
                heldValues.insert(slot, entry.newValue);
            else
                heldValues.remove(slot);
            if (entry.newHeld || !entry.previousHeld)
                inputs.insert(slot, entry.newValue);
            else
                inputs.remove(slot);
        }
        return true;
    }

    static bool compatibleCheckpoint(const SimulationCheckpoint &checkpoint, quint64 target,
        const QVector<InteractiveEditEntry> &entries)
    {
        if (checkpoint.stepIndex > target || checkpoint.appliedEntryCount < 0
            || checkpoint.appliedEntryCount > entries.size())
            return false;
        if (checkpoint.appliedEntryCount > 0
            && entries[checkpoint.appliedEntryCount - 1].stepIndex >= checkpoint.stepIndex)
            return false;
        return checkpoint.appliedEntryCount == entries.size()
            || entries[checkpoint.appliedEntryCount].stepIndex >= checkpoint.stepIndex;
    }

    std::unique_ptr<SimulationExecution> replay(quint64 target, const QVector<InteractiveEditEntry> &entries,
        const SimulationRunner::Cancellation &cancelled, bool consumeTargetEntries,
        SimulationStepInputs *restoredHeldValues = nullptr) const
    {
        const SimulationCheckpoint *selected = nullptr;
        for (int index = checkpoints.size() - 1; index >= 0; --index) {
            if (compatibleCheckpoint(checkpoints[index], target, entries)) {
                selected = &checkpoints[index];
                break;
            }
        }
        std::unique_ptr<SimulationExecution> candidate = makeExecution();
        if (!candidate->initialize(cancelled, false))
            return nullptr;
        quint64 startStep = 0;
        int entryPosition = 0;
        if (selected) {
            candidate->restoreCheckpoint(*selected);
            startStep = selected->stepIndex;
            entryPosition = selected->appliedEntryCount;
            ++qds_checkpoint_profile::cachedRestores;
        } else {
            ++qds_checkpoint_profile::fullReplays;
        }
        SimulationStepInputs heldValues;
        for (int index = 0; index < entryPosition; ++index) {
            const InteractiveEditEntry &entry = entries[index];
            const ExpandedVariable *element = planData(plan).m_model.findByName(entry.nameKey);
            if (!element)
                return nullptr;
            const StateSlot slot = planData(plan).m_stateSlots.value(element->id());
            if (entry.newHeld)
                heldValues.insert(slot, entry.newValue);
            else
                heldValues.remove(slot);
        }
        qds_checkpoint_profile::replayedSteps += target - startStep;
        for (quint64 step = startStep; step <= target; ++step) {
            const bool consume = step < target || consumeTargetEntries;
            SimulationStepInputs inputs = heldValues;
            if (consume && !applyEntriesAtStep(*candidate, entries, step, entryPosition, heldValues, inputs))
                return nullptr;
            const SimulationStepInputs *activeInputs = !inputs.isEmpty() ? &inputs : nullptr;
            if (!candidate->evaluateCurrentPoint(activeInputs))
                return nullptr;
            if (!consume && !applyEntriesAtStep(*candidate, entries, step, entryPosition, heldValues, inputs))
                return nullptr;
            if (step < target) {
                if (!candidate->integrateCurrentStep(activeInputs))
                    return nullptr;
                candidate->restoreLiteralValues(activeInputs);
            }
        }
        if (restoredHeldValues)
            *restoredHeldValues = std::move(heldValues);
        return candidate;
    }

    void storeCheckpoint(SimulationCheckpoint &checkpoint)
    {
        qds_checkpoint_profile::lastCheckpointBytes = checkpoint.estimatedBytes;
        if (checkpoint.estimatedBytes > maximumCheckpointBytes)
            return;
        while (!checkpoints.isEmpty()
            && (checkpoints.size() >= maximumCheckpoints || checkpointBytes + checkpoint.estimatedBytes > maximumCheckpointBytes)) {
            checkpointBytes -= checkpoints.first().estimatedBytes;
            checkpoints.removeFirst();
            ++qds_checkpoint_profile::evictions;
        }
        checkpoint.appliedEntryCount = entries.size();
        checkpointBytes += checkpoint.estimatedBytes;
        checkpoints.push_back(std::move(checkpoint));
        ++qds_checkpoint_profile::captures;
    }

    void discardFutureCheckpoints(quint64 target)
    {
        for (int index = checkpoints.size() - 1; index >= 0; --index) {
            if (checkpoints[index].stepIndex <= target
                && checkpoints[index].appliedEntryCount <= entries.size())
                continue;
            checkpointBytes -= checkpoints[index].estimatedBytes;
            checkpoints.remove(index);
        }
    }

    void clearCheckpoints()
    {
        checkpoints.clear();
        checkpointBytes = 0;
    }

    static constexpr int maximumCheckpoints = 4;
    static constexpr quint64 maximumCheckpointBytes = 64 * 1024 * 1024;

    const SimulationPlan &plan;
    const DataSnapshot &dataSnapshot;
    const SimulationDataOptions &dataOptions;
    const SimulationLookupValues &lookupValues;
    SimulationLiteralValues literalValues;
    quint32 randomSeed = 0;
    quint64 checkpointInterval = 1024;
    std::unique_ptr<SimulationExecution> execution;
    QVector<InteractiveEditEntry> entries;
    SimulationStepInputs heldValues;
    QVector<SimulationCheckpoint> checkpoints;
    quint64 checkpointBytes = 0;
    quint64 currentStepIndex = 0;
};

InteractiveSimulationSession::InteractiveSimulationSession(const SimulationPlan &plan,
    const DataSnapshot &dataSnapshot, const SimulationDataOptions &dataOptions,
    const SimulationLookupValues &lookupValues, SimulationLiteralValues literalValues,
    std::optional<quint32> randomSeedOverride, InteractiveSimulationSettings settings)
    : m_impl(std::make_unique<Impl>(plan, dataSnapshot, dataOptions, lookupValues, std::move(literalValues),
        randomSeedOverride, settings))
{
}

InteractiveSimulationSession::~InteractiveSimulationSession() = default;

SimulationRun InteractiveSimulationSession::initialize(const Cancellation &cancelled)
{
    m_impl->execution = m_impl->makeExecution();
    m_impl->entries.clear();
    m_impl->heldValues.clear();
    m_impl->clearCheckpoints();
    m_impl->currentStepIndex = 0;
    m_impl->execution->initialize(cancelled);
    return m_impl->execution->interactiveResult();
}

SimulationRun InteractiveSimulationSession::advance(quint64 stepCount, const Cancellation &cancelled)
{
    if (!m_impl->execution)
        return currentResult();
    SimulationStepInputs currentInputs = m_impl->inputsAtStep(m_impl->entries, m_impl->currentStepIndex,
        m_impl->heldValues);
    if (stepCount > 0 && m_impl->hasEntriesAtStep(m_impl->entries, m_impl->currentStepIndex)
        && m_impl->execution->running()) {
        std::unique_ptr<SimulationExecution> prepared = m_impl->replay(m_impl->currentStepIndex,
            m_impl->entries, cancelled, true);
        if (!prepared) {
            SimulationRun failure = currentResult();
            if (cancelled && cancelled()) {
                failure.m_status = SimulationRunStatus::Cancelled;
                failure.m_issues.push_back({QString(), IssueSeverity::Error, "Simulation cancelled",
                    "simulation-cancelled", {}});
            }
            return failure;
        }
        m_impl->execution = std::move(prepared);
    }
    for (quint64 completed = 0; completed < stepCount && m_impl->execution->running(); ++completed) {
        currentInputs = m_impl->inputsAtStep(m_impl->entries, m_impl->currentStepIndex, m_impl->heldValues);
        const SimulationStepInputs nextInputs = m_impl->inputsAtStep(m_impl->entries, m_impl->currentStepIndex + 1,
            m_impl->heldValues);
        const SimulationStepInputs *activeInputs = currentInputs.isEmpty() ? nullptr : &currentInputs;
        const SimulationStepInputs *nextActiveInputs = nextInputs.isEmpty() ? nullptr : &nextInputs;
        SimulationCheckpoint checkpoint;
        const quint64 nextStep = m_impl->currentStepIndex + 1;
        SimulationCheckpoint *pendingCheckpoint = m_impl->checkpointInterval > 0
            && nextStep % m_impl->checkpointInterval == 0 ? &checkpoint : nullptr;
        if (!m_impl->execution->advanceOneStep(cancelled, activeInputs, pendingCheckpoint, nextActiveInputs)) {
            const SimulationRun failure = m_impl->execution->interactiveResult();
            std::unique_ptr<SimulationExecution> valid = m_impl->replay(m_impl->currentStepIndex,
                m_impl->entries, {}, false);
            if (valid)
                m_impl->execution = std::move(valid);
            return failure;
        }
        m_impl->currentStepIndex = m_impl->execution->steps();
        if (pendingCheckpoint)
            m_impl->storeCheckpoint(checkpoint);
    }
    return m_impl->execution->interactiveResult();
}

SimulationRun InteractiveSimulationSession::rewind(quint64 stepCount, const Cancellation &cancelled)
{
    if (!m_impl->execution || stepCount > m_impl->currentStepIndex)
        return currentResult();
    if (stepCount == 0)
        return currentResult();
    const quint64 target = m_impl->currentStepIndex - stepCount;
    SimulationStepInputs heldValues;
    std::unique_ptr<SimulationExecution> restored = m_impl->replay(target, m_impl->entries, cancelled, false,
        &heldValues);
    if (!restored)
        return currentResult();
    QVector<InteractiveEditEntry> retained;
    for (const InteractiveEditEntry &entry : m_impl->entries) {
        if (entry.stepIndex <= target)
            retained.push_back(entry);
    }
    m_impl->execution = std::move(restored);
    m_impl->entries = std::move(retained);
    m_impl->heldValues = std::move(heldValues);
    m_impl->discardFutureCheckpoints(target);
    m_impl->currentStepIndex = target;
    return m_impl->execution->interactiveResult();
}

std::optional<ModelIssue> InteractiveSimulationSession::setCurrentValue(const QString &nameKey, double value)
{
    return setCurrentState(nameKey, value, isCurrentValueHeld(nameKey));
}

std::optional<ModelIssue> InteractiveSimulationSession::holdCurrentValue(const QString &nameKey)
{
    return setCurrentState(nameKey, currentValue(nameKey).value_or(0.0), true);
}

std::optional<ModelIssue> InteractiveSimulationSession::unholdCurrentValue(const QString &nameKey)
{
    return setCurrentState(nameKey, currentValue(nameKey).value_or(0.0), false);
}

bool InteractiveSimulationSession::isCurrentValueHeld(const QString &nameKey) const
{
    if (!currentValue(nameKey))
        return false;
    const ExpandedVariable *element = planData(m_impl->plan).m_model.findByName(nameKey);
    return element && m_impl->heldValues.contains(planData(m_impl->plan).m_stateSlots.value(element->id()));
}

std::optional<ModelIssue> InteractiveSimulationSession::setCurrentState(const QString &nameKey, double value, bool held)
{
    if (!m_impl->execution || !m_impl->execution->initialized()) {
        return ModelIssue {nameKey, IssueSeverity::Error, "Interactive simulation is not initialized",
            "simulation-not-initialized", {}};
    }
    if (!std::isfinite(value)) {
        return ModelIssue {nameKey, IssueSeverity::Error, "Interactive value must be finite",
            "invalid-interactive-value", {}};
    }
    const std::optional<double> previous = m_impl->execution->currentScalarValue(nameKey);
    if (!previous) {
        return ModelIssue {nameKey, IssueSeverity::Error, "Interactive value must be a scalar model variable",
            "invalid-interactive-value", {}};
    }
    const ExpandedVariable *element = planData(m_impl->plan).m_model.findByName(nameKey);
    const StateSlot slot = planData(m_impl->plan).m_stateSlots.value(element->id());
    int existing = -1;
    for (int index = m_impl->entries.size() - 1;
         index >= 0 && m_impl->entries[index].stepIndex == m_impl->currentStepIndex; --index) {
        if (m_impl->entries[index].nameKey == nameKey) {
            existing = index;
            break;
        }
    }
    const double originalValue = existing >= 0 ? m_impl->entries[existing].previousValue : *previous;
    const bool originalHeld = existing >= 0 ? m_impl->entries[existing].previousHeld : m_impl->heldValues.contains(slot);
    if (!m_impl->execution->setCurrentScalarValue(nameKey, value)) {
        return ModelIssue {nameKey, IssueSeverity::Error, "Cannot update interactive value",
            "invalid-interactive-value", {}};
    }
    if (held)
        m_impl->heldValues.insert(slot, value);
    else
        m_impl->heldValues.remove(slot);
    if (originalValue == value && originalHeld == held) {
        if (existing >= 0)
            m_impl->entries.remove(existing);
    } else if (existing >= 0) {
        m_impl->entries[existing].newValue = value;
        m_impl->entries[existing].newHeld = held;
    } else {
        m_impl->entries.push_back({m_impl->currentStepIndex, nameKey, originalValue, value, originalHeld, held});
    }
    return std::nullopt;
}

std::optional<double> InteractiveSimulationSession::currentValue(const QString &nameKey) const
{
    return m_impl->execution ? m_impl->execution->currentScalarValue(nameKey) : std::nullopt;
}

double InteractiveSimulationSession::currentTime() const
{
    return m_impl->execution ? m_impl->execution->time() : m_impl->plan.settings().initialTime();
}

quint64 InteractiveSimulationSession::currentStepIndex() const
{
    return m_impl->currentStepIndex;
}

quint64 InteractiveSimulationSession::randomSeed() const
{
    return m_impl->randomSeed;
}

bool InteractiveSimulationSession::isInitialized() const
{
    return m_impl->execution && m_impl->execution->initialized();
}

SimulationRun InteractiveSimulationSession::currentResult() const
{
    if (m_impl->execution)
        return m_impl->execution->interactiveResult();
    SimulationRun result;
    result.m_settings = m_impl->plan.settings();
    result.m_status = SimulationRunStatus::Failed;
    result.m_issues.push_back({QString(), IssueSeverity::Error, "Interactive simulation is not initialized",
        "simulation-not-initialized", {}});
    return result;
}

QVector<InteractiveEditEntry> InteractiveSimulationSession::editLog() const
{
    return m_impl->entries;
}

void InteractiveSimulationSession::reset()
{
    m_impl->execution.reset();
    m_impl->entries.clear();
    m_impl->heldValues.clear();
    m_impl->clearCheckpoints();
    m_impl->currentStepIndex = 0;
}

} // namespace qds::core
