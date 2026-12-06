#pragma once

#include "Binding.h"
#include "ExecutionPlans.h"

namespace qds::core {

EvaluationResult evaluateIrr(const IrrNode &node, const EvaluationContext &context);
QString advanceIrrElement(IrrElementState &state, double time, double timeStep);

} // namespace qds::core
