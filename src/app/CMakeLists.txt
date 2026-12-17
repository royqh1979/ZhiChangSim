configure_file(AppVersion.h.in AppVersion.h @ONLY)
if(WIN32)
    set(QDS_WINDOWS_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/ZhiChangSim.ico")
    configure_file(resources/windows_version.rc.in ZhiChangSim.rc @ONLY)
endif()

add_library(qds-editor STATIC
    AboutDialog.cpp
    AboutDialog.h
    AppVersion.h.in
    AppSettings.cpp
    AppSettings.h
    AppearanceSettingsPage.cpp
    AppearanceSettingsPage.h
    DiagramItems.cpp
    DiagramItems.h
    DiagramPalette.h
    DiagramScene.cpp
    DiagramScene.h
    SceneLayer.h
    LayerPanel.cpp
    LayerPanel.h
    DiagramView.cpp
    DiagramView.h
    CausesStripWidget.cpp
    CausesStripWidget.h
    CanvasChartWidget.cpp
    CanvasChartWidget.h
    CanvasWidgetItem.cpp
    CanvasWidgetItem.h
    ChartItem.cpp
    ChartItem.h
    ChartSettingsDialog.cpp
    ChartSettingsDialog.h
    RunFlowLayout.cpp
    RunFlowLayout.h
    RunInputTooltip.cpp
    RunInputTooltip.h
    CausalAnalysisDialog.cpp
    CausalAnalysisDialog.h
    CausalChainDialog.cpp
    CausalChainDialog.h
    CausalGraphView.cpp
    CausalGraphView.h
    LoopAnalysisDialog.cpp
    LoopAnalysisDialog.h
    LookupChoicePresentation.cpp
    LookupChoicePresentation.h
    LookupChoiceDistributionEditor.cpp
    LookupChoiceDistributionEditor.h
    DefinitionEditorDialogs.cpp
    DefinitionEditorDialogs.h
    DocumentController.cpp
    DocumentController.h
    ProjectionAdditionPlan.cpp
    ProjectionAdditionPlan.h
    EditingSettingsPage.cpp
    EditingSettingsPage.h
    ElementPropertyDialogs.cpp
    ElementPropertyDialogs.h
    ModelPanel.cpp
    ModelPanel.h
    MonteCarloDialog.cpp
    MonteCarloDialog.h
    MonteCarloPlotWidget.cpp
    MonteCarloPlotWidget.h
    NumericSpinBox.h
    EquationEditor.cpp
    EquationEditor.h
    ParameterDistributionEditor.cpp
    ParameterDistributionEditor.h
    MainWindow.cpp
    MainWindow.h
    RunsCompareModel.cpp
    RunsCompareModel.h
    RecentFiles.cpp
    RecentFiles.h
    Routing.cpp
    Routing.h
    ModelParameterChoice.cpp
    ModelParameterChoice.h
    ModelParameterControl.h
    ModelParameterSlider.cpp
    ModelParameterSlider.h
    SeriesTable.cpp
    SeriesTable.h
    SensitivityDialog.cpp
    SensitivityDialog.h
    SessionSettingsPage.cpp
    SessionSettingsPage.h
    SettingsDialog.cpp
    SettingsDialog.h
    SimulationController.cpp
    SimulationController.h
    SimulationResultsWidget.cpp
    SimulationResultsWidget.h
    SimulationIntegrationPage.cpp
    SimulationIntegrationPage.h
    SimulationInteractivePage.cpp
    SimulationInteractivePage.h
    SimulationParametersPage.cpp
    SimulationParametersPage.h
    SimulationRandomPage.cpp
    SimulationRandomPage.h
    SimulationResultsPage.cpp
    SimulationResultsPage.h
    RunManagerDialog.cpp
    RunManagerDialog.h
    SimulationTimeBoundsPage.cpp
    SimulationTimeBoundsPage.h
    SimulationTableModel.cpp
    SimulationTableModel.h
    SliderGroupItem.cpp
    SliderGroupItem.h
    SliderGroupSettingsDialog.cpp
    SliderGroupSettingsDialog.h
    SliderGroupWidget.cpp
    SliderGroupWidget.h
    Translation.cpp
    Translation.h
    TimeSeriesChartWidget.cpp
    TimeSeriesChartWidget.h
    VariableComboBox.cpp
    VariableComboBox.h
    resources/icons.qrc
)
add_library(QDS::Editor ALIAS qds-editor)

qt5_add_translation(QDS_QM_FILES ${CMAKE_SOURCE_DIR}/translations/ZhiChangSim_zh_CN.ts)
add_custom_target(update-translations
    COMMAND Qt5::lupdate -locations absolute ${CMAKE_SOURCE_DIR}/src/app ${CMAKE_SOURCE_DIR}/src/core
            ${CMAKE_SOURCE_DIR}/src/io/src/RunFile.cpp ${CMAKE_SOURCE_DIR}/src/io/src/ZipContainer.cpp
            ${CMAKE_SOURCE_DIR}/src/io/include/io/RunFile.h
            -ts ${CMAKE_SOURCE_DIR}/translations/ZhiChangSim_zh_CN.ts
    COMMENT "Update ZhiChangSim_zh_CN.ts from source strings"
    VERBATIM)
set(QDS_I18N_QRC ${CMAKE_CURRENT_BINARY_DIR}/i18n.qrc)
file(WRITE ${QDS_I18N_QRC} "<RCC><qresource prefix=\"/i18n\"><file alias=\"ZhiChangSim_zh_CN.qm\">${CMAKE_CURRENT_BINARY_DIR}/ZhiChangSim_zh_CN.qm</file></qresource></RCC>")
qt5_add_resources(QDS_I18N_RCC ${QDS_I18N_QRC})
set_property(SOURCE ${QDS_I18N_RCC} PROPERTY OBJECT_DEPENDS ${QDS_QM_FILES})
target_sources(qds-editor PRIVATE ${QDS_I18N_RCC})

target_include_directories(qds-editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(qds-editor
    PUBLIC
        QDS::Core
        QDS::IO
        Qt5::Widgets
        Qt5::Svg
        Qt5::Charts
)

add_executable(zhichangsim WIN32 MACOSX_BUNDLE main.cpp)
if(WIN32)
    target_sources(zhichangsim PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ZhiChangSim.rc")
elseif(APPLE)
    target_sources(zhichangsim PRIVATE resources/ZhiChangSim.icns)
    set_source_files_properties(resources/ZhiChangSim.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
set_target_properties(zhichangsim PROPERTIES
    OUTPUT_NAME "ZhiChangSim"
    MACOSX_BUNDLE_ICON_FILE "ZhiChangSim.icns"
)
target_link_libraries(zhichangsim PRIVATE QDS::Editor)
