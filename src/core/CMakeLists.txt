find_package(Qt5 5.12 REQUIRED COMPONENTS Core)

add_library(qds-core STATIC
    include/core/ArrayStorage.h
    include/core/ChangeSet.h
    include/core/CausalAnalysis.h
    include/core/Data.h
    include/core/Diagram.h
    include/core/Dimension.h
    include/core/Document.h
    include/core/Element.h
    include/core/ElementRange.h
    include/core/experiment/Experiment.h
    include/core/experiment/Distribution.h
    include/core/experiment/ParameterDistribution.h
    include/core/formula/Allocation.h
    include/core/formula/Analysis.h
    include/core/formula/Evaluation.h
    include/core/formula/Formula.h
    include/core/formula/FormulaConversion.h
    include/core/formula/Function.h
    include/core/Identifier.h
    include/core/Lookup.h
    include/core/LoopAnalysis.h
    include/core/Macro.h
    include/core/MissingValue.h
    include/core/Model.h
    include/core/SimulationAssertions.h
    include/core/SimulationSettings.h
    include/core/sensitivity/Sensitivity.h
    include/core/simulation/EditEffects.h
    include/core/simulation/Simulation.h
    include/core/Validation.h
    include/core/UnitAnalysis.h
    include/core/UnitCatalog.h
    include/core/Value.h
    src/CausalAnalysis.cpp
    src/CausalGraph.h
    src/Data.cpp
    src/DataCompiler.cpp
    src/DataCompiler.h
    src/Diagram.cpp
    src/Dimension.cpp
    src/Document.cpp
    src/experiment/Experiment.cpp
    src/experiment/Distribution.cpp
    src/experiment/ParameterDistribution.cpp
    src/ExpandedFormulaOptimizer.cpp
    src/ExpandedFormulaOptimizer.h
    src/formula/Allocation.cpp
    src/formula/Analysis.cpp
    src/formula/Binding.h
    src/formula/ExecutionPlans.h
    src/formula/Depreciation.cpp
    src/formula/Depreciation.h
    src/formula/Evaluation.cpp
    src/formula/Formula.cpp
    src/formula/FormulaConversion.cpp
    src/formula/Function.cpp
    src/formula/Irr.cpp
    src/formula/Irr.h
    src/Identifier.cpp
    src/Lookup.cpp
    src/LoopAnalysis.cpp
    src/Macro.cpp
    src/MacroExpansion.cpp
    src/MacroExpansion.h
    src/Model.cpp
    src/SimulationAssertions.cpp
    src/SimulationSettings.cpp
    src/sensitivity/Sensitivity.cpp
    src/simulation/DependencyAnalysis.cpp
    src/simulation/DependencyAnalysis.h
    src/simulation/EditEffects.cpp
    src/simulation/FindZeroSolver.cpp
    src/simulation/FindZeroSolver.h
    src/simulation/Simulation.cpp
    src/simulation/SimulationIssue.h
    src/simulation/SimulationPlans.h
    src/Validation.cpp
    src/UnitAnalysis.cpp
    src/UnitCatalog.cpp
)
add_library(QDS::Core ALIAS qds-core)

target_compile_features(qds-core PUBLIC cxx_std_17)

target_include_directories(qds-core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(qds-core
    PUBLIC Qt5::Core
    PRIVATE Eigen3::Eigen
)

if(QDS_PROFILE_EXPERIMENT_TIMING)
    target_compile_definitions(qds-core PRIVATE QDS_PROFILE_EXPERIMENT_TIMING)
endif()
