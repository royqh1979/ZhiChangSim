#include "TestSuiteRunner.h"

#include <QApplication>

QObject *createTestEditor();
QObject *createTestSimulationController();
QObject *createTestLiveSimulation();
QObject *createTestInteractiveSimulationUi();
QObject *createTestRunCatalog();
QObject *createTestRunManager();
QObject *createTestSensitivityDialog();
QObject *createTestExperimentController();
QObject *createTestLayers();
QObject *createTestViews();
QObject *createTestCanvasCharts();
QObject *createTestSliderGroups();
QObject *createTestMonteCarloDialog();
QObject *createTestIcons();

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    qds::testing::TestSuiteRunner runner(argc, argv);
    runner.run(createTestEditor);
    runner.run(createTestSimulationController);
    runner.run(createTestLiveSimulation);
    runner.run(createTestInteractiveSimulationUi);
    runner.run(createTestRunCatalog);
    runner.run(createTestRunManager);
    runner.run(createTestSensitivityDialog);
    runner.run(createTestExperimentController);
    runner.run(createTestLayers);
    runner.run(createTestViews);
    runner.run(createTestCanvasCharts);
    runner.run(createTestSliderGroups);
    runner.run(createTestMonteCarloDialog);
    runner.run(createTestIcons);
    return runner.finish();
}
