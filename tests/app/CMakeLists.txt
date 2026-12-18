add_executable(test-app
    TestAppMain.cpp
    TestEditor.cpp
    TestSimulationController.cpp
    TestAssertionUI.cpp
    TestLiveSimulation.cpp
    TestInteractiveSimulation.cpp
    TestRunCatalog.cpp
    TestRunManager.cpp
    TestSensitivityDialog.cpp
    TestExperimentController.cpp
    TestLayers.cpp
    TestViews.cpp
    TestProjectionAddition.cpp
    TestModelPanelIntegration.cpp
    TestCanvasCharts.cpp
    TestSliderGroups.cpp
    TestMonteCarloDialog.cpp
    TestIcons.cpp
    TestExamples.cpp
    ../../src/app/resources/icons.qrc
)
target_link_libraries(test-app PRIVATE QDS::Editor Qt5::Test Qt5::Svg)
target_compile_definitions(test-app PRIVATE
    QDS_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
    QDS_SIR_XMILE_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/SIR/SIR.xmile"
    QDS_MOVE_UNDO_QDS_PATH="${CMAKE_SOURCE_DIR}/tests/data/move-undo.qds"
    QDS_ZH_CN_TS_PATH="${CMAKE_SOURCE_DIR}/translations/ZhiChangSim_zh_CN.ts"
    QDS_TEACUP_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/teacup/teacup.mdl"
    QDS_WFINV_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/wfinv.mdl"
)
qds_configure_test_target(test-app)

function(qds_add_app_suite_test name suite)
    qds_add_suite_test(${name} test-app ${suite})
    set_tests_properties(${name} PROPERTIES RESOURCE_LOCK qds_windows_gui)
endfunction()

qds_add_app_suite_test(editor-commands TestEditor)
qds_add_app_suite_test(editor-simulation-controller TestSimulationController)
qds_add_app_suite_test(editor-assertions TestAssertionUI)
qds_add_app_suite_test(editor-live-simulation TestLiveSimulation)
qds_add_app_suite_test(editor-interactive-simulation TestInteractiveSimulationUi)
qds_add_app_suite_test(editor-run-catalog TestRunCatalog)
qds_add_app_suite_test(editor-run-manager TestRunManager)
qds_add_app_suite_test(editor-sensitivity-dialog TestSensitivityDialog)
qds_add_app_suite_test(editor-experiment-controller TestExperimentController)
qds_add_app_suite_test(editor-layers TestLayers)
qds_add_app_suite_test(editor-views TestViews)
qds_add_app_suite_test(editor-projection-addition TestProjectionAddition)
qds_add_app_suite_test(editor-model-panel-integration TestModelPanelIntegration)
qds_add_app_suite_test(editor-canvas-charts TestCanvasCharts)
qds_add_app_suite_test(editor-slider-groups TestSliderGroups)
qds_add_app_suite_test(editor-monte-carlo TestMonteCarloDialog)
qds_add_app_suite_test(icons-resources TestIcons)
qds_add_app_suite_test(editor-examples TestExamples)
