#include <core/simulation/EditEffects.h>

namespace qds::core {

SimulationEditEffects simulationEditEffects(const ElementChangeRecord &record)
{
    if (record.kind >= ElementKind::Connector)
        return {};
    if (record.before.has_value() != record.after.has_value())
        return {true, true, true};
    if (!record.before)
        return {};
    const ElementSnapshot &before = *record.before;
    const ElementSnapshot &after = *record.after;
    if (before.kind != after.kind || before.displayName != after.displayName
        || before.dimensions != after.dimensions || before.elementEquations != after.elementEquations
        || before.unit != after.unit || before.flowEndpoints != after.flowEndpoints
        || before.boundaryCheck != after.boundaryCheck)
        return {true, true, true};

    SimulationEditEffects effects;
    if (before.kind == ElementKind::Data
        && (before.dataInterpolation != after.dataInterpolation || before.rawSeries != after.rawSeries)) {
        effects.definitionChanged = true;
        effects.evaluationRequired = true;
    }
    if (before.lookup != after.lookup) {
        effects.definitionChanged = true;
        effects.planChanged = before.lookup.has_value() != after.lookup.has_value();
        effects.evaluationRequired = true;
    }
    if (before.lookupAlternatives != after.lookupAlternatives) {
        const bool parameterChoiceOnly = before.kind == ElementKind::Lookup
            && before.modelParameter && after.modelParameter
            && before.lookupAlternatives && after.lookupAlternatives
            && before.lookupAlternatives->choices() == after.lookupAlternatives->choices()
            && before.lookupAlternatives->defaultChoiceKey() != after.lookupAlternatives->defaultChoiceKey();
        effects.definitionChanged = effects.definitionChanged || !parameterChoiceOnly;
        effects.evaluationRequired = true;
    }
    if (before.modelParameter != after.modelParameter)
        effects.definitionChanged = true;
    const bool equationChanged = before.equation != after.equation;
    const bool initialChanged = before.initialEquation != after.initialEquation;
    if (!equationChanged && !initialChanged)
        return effects;

    const auto beforeInput = scalarLiteralTargetKind(before);
    const auto afterInput = scalarLiteralTargetKind(after);
    if (!beforeInput || !afterInput || *beforeInput != *afterInput)
        return {true, true, true};

    const auto beforeValue = scalarLiteralTargetValue(before);
    const auto afterValue = scalarLiteralTargetValue(after);
    if (!beforeValue || !afterValue)
        return {true, true, true};
    if (*beforeValue == *afterValue)
        return effects;

    effects.evaluationRequired = true;
    if (!before.modelParameter || !after.modelParameter)
        effects.definitionChanged = true;
    return effects;
}

} // namespace qds::core
