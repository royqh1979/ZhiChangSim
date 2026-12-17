#pragma once

#include "MacroExpansion.h"
#include "SimulationIssue.h"
#include "formula/Binding.h"
#include "formula/ExecutionPlans.h"
#include <core/simulation/Simulation.h>

#include <unordered_map>

namespace qds::core {

struct FlowRatePlan {
    StateSlot flow = 0;
    bool subtract = false;
    bool compatible = true;
    QVector<std::size_t> valueMapping;
};

struct StockFlows {
    EntityId stock = 0;
    StateSlot stockSlot = 0;
    QVector<FlowRatePlan> flows;
};

struct SimultaneousGroupPlan {
    static constexpr double absoluteTolerance = 1e-10;
    static constexpr double relativeTolerance = 1e-9;
    static constexpr int maximumIterations = 1000;

    QVector<SimulationTask> initializationTasks;
    QVector<SimulationTask> evaluationTasks;
    QVector<StateSlot> drivers;
    QVector<StateSlot> observed;
    EntityId owner = 0;
};

struct FindZeroGroupPlan {
    QVector<SimulationTask> initializationTasks;
    QVector<SimulationTask> evaluationTasks;
    QVector<StateSlot> members;
    StateSlot ownerSlot = 0;
    StateSlot residualSlot = 0;
    EntityId owner = 0;
};

struct BoundaryAssertionPlan {
    EntityId source = 0;
    StateSlot state = 0;
    QString displayName;
    double minimum = 0.0;
    double maximum = 0.0;
};

struct ConditionalAssertionPlan {
    QString displayName;
    QString nameKey;
    Formula preconditionSource;
    CompiledFormula precondition;
    std::vector<Formula> consequenceSources;
    std::vector<CompiledFormula> consequences;
};

struct AssertionPlan {
    QVector<BoundaryAssertionPlan> boundaries;
    std::vector<ConditionalAssertionPlan> conditionals;

    bool empty() const { return boundaries.isEmpty() && conditionals.empty(); }
};

struct LookupLayout {
    EntityId owner = 0;
    QString nameKey;
};

struct PlanData {
    ExpandedModel m_model;
    SimulationSettings m_settings;
    quint64 m_modelPlanRevision = 0;
    std::optional<quint32> m_noiseSeed;
    QVector<StateSlot> m_initializationOrder;
    QVector<SimulationTask> m_initializationTasks;
    QVector<StateSlot> m_evaluationOrder;
    QVector<SimulationTask> m_evaluationTasks;
    QVector<EntityId> m_outputOrder;
    QVector<EntityId> m_outputOnly;
    QSet<EntityId> m_assignmentTargets;
    QSet<EntityId> m_literalVariables;
    QHash<EntityId, ScalarLiteralTargetKind> m_scalarLiteralTargets;
    QHash<EntityId, StateSlot> m_stateSlots;
    bool m_requiresSplitScheduling = false;
    QHash<EntityId, QSet<EntityId>> m_references;
    QHash<EntityId, QSet<EntityId>> m_sourceReferences;
    QVector<StockFlows> m_stockFlows;
    QHash<EntityId, ArrayLayout> m_arrayLayouts;
    QVector<LookupLayout> m_lookupLayouts;
    QHash<EntityId, std::size_t> m_lookupIndices;
    QVector<DataLayout> m_dataLayouts;
    bool m_hasDerivedData = false;
    QVector<DelayPlan> m_delays;
    std::size_t m_delaySlots = 0;
    QVector<CachedValuePlan> m_cachedValues;
    std::size_t m_cachedValueSlots = 0;
    QVector<IntegratedStatePlan> m_integratedStates;
    QVector<DepreciationPlan> m_depreciations;
    QVector<IrrPlan> m_irrs;
    std::size_t m_integratedStateSlots = 0;
    QVector<ArrayShiftPlan> m_arrayShifts;
    std::size_t m_arrayShiftSlots = 0;
    QVector<ConveyorStatePlan> m_conveyors;
    std::size_t m_conveyorSlots = 0;
    QVector<QueueStatePlan> m_queues;
    std::size_t m_queueSlots = 0;
    QVector<SimultaneousGroupPlan> m_simultaneousGroups;
    QVector<FindZeroGroupPlan> m_findZeroGroups;
    AssertionPlan m_assertions;
    std::unordered_map<EntityId, CompiledElementFormula> m_formulas;
};

inline PlanData &planData(SimulationPlan &plan)
{
    return *plan.m_data;
}

inline const PlanData &planData(const SimulationPlan &plan)
{
    return *plan.m_data;
}

} // namespace qds::core
