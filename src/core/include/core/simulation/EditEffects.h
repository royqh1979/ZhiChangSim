#pragma once

#include <core/ChangeSet.h>

namespace qds::core {

struct SimulationEditEffects {
    bool definitionChanged = false;
    bool planChanged = false;
    bool evaluationRequired = false;
};

SimulationEditEffects simulationEditEffects(const ElementChangeRecord &record);

} // namespace qds::core
