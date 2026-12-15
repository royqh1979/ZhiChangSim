#include "TestSuiteRunner.h"

#include <QCoreApplication>

QObject *createTestXmileFile();
QObject *createTestViewFiles();
QObject *createTestAssertionFiles();
QObject *createTestExamples();
QObject *createTestMdlFile();
QObject *createTestExternalData();
QObject *createTestExperimentExport();
QObject *createTestDatFile();
QObject *createTestArrayFiles();
QObject *createTestMacroFiles();
QObject *createTestSimulationResults();
QObject *createTestRunFile();
#ifdef QDS_ENABLE_XMILE_CORPUS_TESTS
QObject *createTestXmileCorpus();
#endif

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    qds::testing::TestSuiteRunner runner(argc, argv);
    runner.run(createTestXmileFile);
    runner.run(createTestViewFiles);
    runner.run(createTestAssertionFiles);
    runner.run(createTestExamples);
    runner.run(createTestMdlFile);
    runner.run(createTestExternalData);
    runner.run(createTestExperimentExport);
    runner.run(createTestDatFile);
    runner.run(createTestArrayFiles);
    runner.run(createTestMacroFiles);
    runner.run(createTestSimulationResults);
    runner.run(createTestRunFile);
#ifdef QDS_ENABLE_XMILE_CORPUS_TESTS
    runner.run(createTestXmileCorpus);
#endif
    return runner.finish();
}
