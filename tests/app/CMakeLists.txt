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
qds_add_suite_test(editor-commands test-app TestEditor)
qds_add_suite_test(editor-simulation-controller test-app TestSimulationController)
qds_add_suite_test(editor-assertions test-app TestAssertionUI)
qds_add_suite_test(editor-live-simulation test-app TestLiveSimulation)
qds_add_suite_test(editor-interactive-simulation test-app TestInteractiveSimulationUi)
qds_add_suite_test(editor-run-catalog test-app TestRunCatalog)
qds_add_suite_test(editor-run-manager test-app TestRunManager)
qds_add_suite_test(editor-sensitivity-dialog test-app TestSensitivityDialog)
qds_add_suite_test(editor-experiment-controller test-app TestExperimentController)
qds_add_suite_test(editor-layers test-app TestLayers)
qds_add_suite_test(editor-views test-app TestViews)
qds_add_suite_test(editor-projection-addition test-app TestProjectionAddition)
qds_add_suite_test(editor-model-panel-integration test-app TestModelPanelIntegration)
qds_add_suite_test(editor-canvas-charts test-app TestCanvasCharts)
qds_add_suite_test(editor-slider-groups test-app TestSliderGroups)
qds_add_suite_test(editor-monte-carlo test-app TestMonteCarloDialog)
qds_add_suite_test(icons-resources test-app TestIcons)
qds_add_suite_test(editor-examples test-app TestExamples)
