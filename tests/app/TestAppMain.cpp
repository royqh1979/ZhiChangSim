#include "TestSuiteRunner.h"

#include <QApplication>

QObject *createTestEditor();
QObject *createTestSimulationController();
QObject *createTestSensitivityDialog();
QObject *createTestIcons();

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    qds::testing::TestSuiteRunner runner(argc, argv);
    runner.run(createTestEditor);
    runner.run(createTestSimulationController);
    runner.run(createTestSensitivityDialog);
    runner.run(createTestIcons);
    return runner.finish();
}
