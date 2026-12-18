add_executable(profile-core
    CoreProfile.cpp
)
target_link_libraries(profile-core PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-core)

add_executable(profile-examples
    ExampleProfile.cpp
)
target_include_directories(profile-examples PRIVATE "${CMAKE_SOURCE_DIR}/examples")
target_link_libraries(profile-examples PRIVATE QDS::IO Qt5::Core)
target_compile_definitions(profile-examples PRIVATE QDS_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples")
add_dependencies(all-profile-targets profile-examples)

add_executable(profile-formula
    FormulaProfile.cpp
)
target_include_directories(profile-formula PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-formula PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-formula)

add_executable(profile-simulation
    SimulationProfile.cpp
)
target_include_directories(profile-simulation PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-simulation PRIVATE QDS::IO Qt5::Core)
add_dependencies(all-profile-targets profile-simulation)

add_executable(profile-assertions
    AssertionProfile.cpp
)
target_link_libraries(profile-assertions PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-assertions)

add_executable(profile-assertions-ui
    AssertionUiProfile.cpp
    ../../src/app/resources/icons.qrc
)
target_link_libraries(profile-assertions-ui PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-assertions-ui)

add_executable(profile-bidirectional-flow
    BidirectionalFlowProfile.cpp
)
target_link_libraries(profile-bidirectional-flow PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-bidirectional-flow)

add_executable(profile-interactive-simulation
    InteractiveSimulationProfile.cpp
)
target_link_libraries(profile-interactive-simulation PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-interactive-simulation)

add_executable(profile-interactive-canvas
    InteractiveCanvasProfile.cpp
)
target_link_libraries(profile-interactive-canvas PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-interactive-canvas)

add_executable(profile-execution-state
    ExecutionStateProfile.cpp
)
target_link_libraries(profile-execution-state PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-execution-state)

add_executable(profile-sensitivity
    SensitivityProfile.cpp
)
target_link_libraries(profile-sensitivity PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-sensitivity)

add_executable(profile-experiment
    ExperimentProfile.cpp
)
target_link_libraries(profile-experiment PRIVATE QDS::Core Qt5::Core)
if(QDS_PROFILE_EXPERIMENT_TIMING)
    target_compile_definitions(profile-experiment PRIVATE QDS_PROFILE_EXPERIMENT_TIMING)
endif()
add_dependencies(all-profile-targets profile-experiment)

add_executable(profile-monte-carlo-model
    MonteCarloModelProfile.cpp
)
target_link_libraries(profile-monte-carlo-model PRIVATE QDS::IO Qt5::Core)
target_compile_definitions(profile-monte-carlo-model PRIVATE
    QDS_WFINV_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/wfinv.mdl"
)
add_dependencies(all-profile-targets profile-monte-carlo-model)

add_executable(profile-monte-carlo-settings
    MonteCarloSettingsProfile.cpp
)
target_link_libraries(profile-monte-carlo-settings PRIVATE QDS::IO Qt5::Core)
add_dependencies(all-profile-targets profile-monte-carlo-settings)

add_executable(profile-dependency-analysis
    DependencyAnalysisProfile.cpp
)
target_include_directories(profile-dependency-analysis PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-dependency-analysis PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-dependency-analysis)

add_executable(profile-queue-state
    QueueStateProfile.cpp
)
target_link_libraries(profile-queue-state PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-queue-state)

add_executable(profile-conveyor
    ConveyorProfile.cpp
)
target_link_libraries(profile-conveyor PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-conveyor)

add_executable(profile-delay-batch
    DelayBatchProfile.cpp
)
target_link_libraries(profile-delay-batch PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-delay-batch)

add_executable(profile-array-shift
    ArrayShiftProfile.cpp
)
target_link_libraries(profile-array-shift PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-array-shift)

add_executable(profile-simultaneous
    SimultaneousProfile.cpp
)
target_link_libraries(profile-simultaneous PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-simultaneous)

add_executable(profile-find-zero
    FindZeroProfile.cpp
)
target_link_libraries(profile-find-zero PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-find-zero)

add_executable(profile-depreciation
    DepreciationProfile.cpp
)
target_link_libraries(profile-depreciation PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-depreciation)

add_executable(profile-irr
    IrrProfile.cpp
)
target_link_libraries(profile-irr PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-irr)

add_executable(profile-output-parameters
    OutputParameterProfile.cpp
)
target_link_libraries(profile-output-parameters PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-output-parameters)

add_executable(profile-lookup-state
    LookupStateProfile.cpp
)
target_include_directories(profile-lookup-state PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-lookup-state PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-lookup-state)

add_executable(profile-delay
    DelayProfile.cpp
)
target_link_libraries(profile-delay PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-delay)

add_executable(profile-array
    ArrayProfile.cpp
)
target_include_directories(profile-array PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-array PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-array)

add_executable(profile-array-operations
    ArrayOperationProfile.cpp
)
target_link_libraries(profile-array-operations PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-array-operations)

add_executable(profile-data
    DataProfile.cpp
)
target_include_directories(profile-data PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-data PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-data)

add_executable(profile-dat
    DatProfile.cpp
)
target_link_libraries(profile-dat PRIVATE QDS::IO Qt5::Core)
add_dependencies(all-profile-targets profile-dat)

add_executable(profile-external-data
    ExternalDataProfile.cpp
)
target_link_libraries(profile-external-data PRIVATE QDS::IO Qt5::Core)
add_dependencies(all-profile-targets profile-external-data)

add_executable(profile-builtins
    BuiltinFunctionProfile.cpp
)
target_include_directories(profile-builtins PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-builtins PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-builtins)

add_executable(profile-safe-division
    SafeDivisionProfile.cpp
)
target_link_libraries(profile-safe-division PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-safe-division)

add_executable(profile-integrated-state
    IntegratedStateProfile.cpp
)
target_link_libraries(profile-integrated-state PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-integrated-state)

add_executable(random-samples
    RandomSamples.cpp
)
target_link_libraries(random-samples PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets random-samples)

add_executable(profile-mdl
    MdlProfile.cpp
)
target_link_libraries(profile-mdl PRIVATE QDS::IO Qt5::Core)
target_compile_definitions(profile-mdl PRIVATE
    QDS_ABS_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/tests/abs/test_abs.mdl"
    QDS_TEACUP_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/teacup/teacup.mdl"
    QDS_WFINV_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/wfinv.mdl"
    QDS_GAME_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/tests/game/test_game.mdl"
)
add_dependencies(all-profile-targets profile-mdl)

add_executable(profile-editor
    EditorProfile.cpp
)
target_link_libraries(profile-editor PRIVATE QDS::Editor Qt5::Widgets)
target_compile_definitions(profile-editor PRIVATE QDS_SIR_XMILE_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/SIR/SIR.xmile")
target_compile_definitions(profile-editor PRIVATE QDS_MOVE_UNDO_QDS_PATH="${CMAKE_SOURCE_DIR}/tests/data/move-undo.qds")
add_dependencies(all-profile-targets profile-editor)

add_executable(profile-document-editor
    DocumentEditorProfile.cpp
)
target_link_libraries(profile-document-editor PRIVATE QDS::Document Qt5::Core)
add_dependencies(all-profile-targets profile-document-editor)

add_executable(profile-ai-schemas
    AiSchemaProfile.cpp
)
target_link_libraries(profile-ai-schemas PRIVATE QDS::AI Qt5::Core)
add_dependencies(all-profile-targets profile-ai-schemas)

add_executable(profile-ai-help
    AiHelpProfile.cpp
)
target_link_libraries(profile-ai-help PRIVATE QDS::AI Qt5::Core)
add_dependencies(all-profile-targets profile-ai-help)

add_executable(profile-ai-editing
    AiEditingProfile.cpp
)
target_link_libraries(profile-ai-editing PRIVATE QDS::AI Qt5::Core)
target_compile_definitions(profile-ai-editing PRIVATE QDS_AI_EXECUTABLE="$<TARGET_FILE:zhichangsim-ai>")
add_dependencies(profile-ai-editing zhichangsim-ai)
add_dependencies(all-profile-targets profile-ai-editing)

add_executable(profile-ai-simulation
    AiSimulationProfile.cpp
)
target_link_libraries(profile-ai-simulation PRIVATE QDS::AI QDS::Analysis Qt5::Core)
add_dependencies(all-profile-targets profile-ai-simulation)

add_executable(profile-ai-monte-carlo
    AiMonteCarloProfile.cpp
)
target_link_libraries(profile-ai-monte-carlo PRIVATE QDS::AI Qt5::Core)
add_dependencies(all-profile-targets profile-ai-monte-carlo)

add_executable(profile-ai-sensitivity
    AiSensitivityProfile.cpp
)
target_link_libraries(profile-ai-sensitivity PRIVATE QDS::AI Qt5::Core)
add_dependencies(all-profile-targets profile-ai-sensitivity)

add_executable(profile-diagram-render
    DiagramRenderProfile.cpp
)
target_link_libraries(profile-diagram-render PRIVATE QDS::DiagramRender QDS::IO Qt5::Gui)
target_compile_definitions(profile-diagram-render PRIVATE QDS_RENDER_EXAMPLE_PATH="${CMAKE_SOURCE_DIR}/examples/workforce-inventory.qds")
add_dependencies(all-profile-targets profile-diagram-render)

add_executable(profile-slider-groups
    SliderGroupProfile.cpp
)
target_link_libraries(profile-slider-groups PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-slider-groups)

add_executable(profile-run-catalog
    RunCatalogProfile.cpp
)
target_link_libraries(profile-run-catalog PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-run-catalog)

add_executable(profile-canvas-charts
    CanvasChartProfile.cpp
)
target_link_libraries(profile-canvas-charts PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-canvas-charts)

add_executable(profile-live-simulation
    LiveSimulationProfile.cpp
)
target_link_libraries(profile-live-simulation PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-live-simulation)

add_executable(profile-unit-analysis
    UnitAnalysisProfile.cpp
)
target_link_libraries(profile-unit-analysis PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-unit-analysis)

add_executable(profile-loop-analysis
    LoopAnalysisProfile.cpp
)
target_include_directories(profile-loop-analysis PRIVATE ${CMAKE_SOURCE_DIR}/src/core/src)
target_link_libraries(profile-loop-analysis PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-loop-analysis)

add_executable(profile-layers
    LayerProfile.cpp
)
target_link_libraries(profile-layers PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-layers)

add_executable(profile-loop-interaction
    LoopInteractionProfile.cpp
)
target_link_libraries(profile-loop-interaction PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-loop-interaction)

add_executable(profile-views
    ViewProfile.cpp
)
target_link_libraries(profile-views PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-views)

add_executable(profile-model-panel-integration
    ModelPanelIntegrationProfile.cpp
)
target_link_libraries(profile-model-panel-integration PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-model-panel-integration)

add_executable(profile-recovery-layout
    RecoveryLayoutProfile.cpp
)
target_link_libraries(profile-recovery-layout PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-recovery-layout)

add_executable(profile-causal-graph
    CausalGraphProfile.cpp
)
target_link_libraries(profile-causal-graph PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-causal-graph)

add_executable(profile-causal-analysis
    CausalAnalysisProfile.cpp
)
target_link_libraries(profile-causal-analysis PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-causal-analysis)

add_executable(profile-consistency
    ConsistencyProfile.cpp
)
target_link_libraries(profile-consistency PRIVATE QDS::Core Qt5::Core)
add_dependencies(all-profile-targets profile-consistency)

add_executable(profile-route-context-menu
    RouteContextMenuProfile.cpp
)
target_link_libraries(profile-route-context-menu PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-route-context-menu)

add_executable(profile-connector-annotations
    ConnectorAnnotationProfile.cpp
)
target_link_libraries(profile-connector-annotations PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-connector-annotations)

add_executable(profile-loop-identifiers
    LoopIdentifierProfile.cpp
)
target_link_libraries(profile-loop-identifiers PRIVATE QDS::Editor Qt5::Widgets)
add_dependencies(all-profile-targets profile-loop-identifiers)

add_executable(profile-icons
    IconProfile.cpp
    ../../src/app/resources/icons.qrc
)
target_link_libraries(profile-icons PRIVATE Qt5::Widgets Qt5::Svg)
add_dependencies(all-profile-targets profile-icons)
