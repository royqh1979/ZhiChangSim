#pragma once

#include "Binding.h"
#include "ExecutionPlans.h"

namespace qds::core {

EvaluationResult evaluateDepreciation(const DepreciationNode &node, const EvaluationContext &context);
QString advanceDepreciationElement(DepreciationElementState &state, double time, double timeStep);
double depreciationAssetRate(const DepreciationElementState &state);

} // namespace qds::core
