#include "TestSuiteRunner.h"

#include <QApplication>
#include <QIcon>

QObject *createTestEditor();
QObject *createTestSimulationController();
QObject *createTestAssertionUI();
QObject *createTestLiveSimulation();
QObject *createTestInteractiveSimulationUi();
QObject *createTestRunCatalog();
QObject *createTestRunManager();
QObject *createTestSensitivityDialog();
QObject *createTestExperimentController();
QObject *createTestLayers();
QObject *createTestViews();
QObject *createTestProjectionAddition();
QObject *createTestModelPanelIntegration();
QObject *createTestCanvasCharts();
QObject *createTestSliderGroups();
QObject *createTestMonteCarloDialog();
QObject *createTestIcons();
QObject *createTestExamples();

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    Q_INIT_RESOURCE(icons);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/application.svg")));
    qds::testing::TestSuiteRunner runner(argc, argv);
    runner.run(createTestEditor);
    runner.run(createTestSimulationController);
    runner.run(createTestAssertionUI);
    runner.run(createTestLiveSimulation);
    runner.run(createTestInteractiveSimulationUi);
    runner.run(createTestRunCatalog);
    runner.run(createTestRunManager);
    runner.run(createTestSensitivityDialog);
    runner.run(createTestExperimentController);
    runner.run(createTestLayers);
    runner.run(createTestViews);
    runner.run(createTestProjectionAddition);
    runner.run(createTestModelPanelIntegration);
    runner.run(createTestCanvasCharts);
    runner.run(createTestSliderGroups);
    runner.run(createTestMonteCarloDialog);
    runner.run(createTestIcons);
    runner.run(createTestExamples);
    return runner.finish();
}
