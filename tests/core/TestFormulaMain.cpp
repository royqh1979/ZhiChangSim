#include "TestSuiteRunner.h"

#include <QCoreApplication>

QObject *createTestFormula();
QObject *createTestAnalysis();
QObject *createTestCausalAnalysis();
QObject *createTestLoopAnalysis();
QObject *createTestUnitAnalysis();
QObject *createTestEvaluation();
QObject *createTestArrayEvaluation();
QObject *createTestMacros();
QObject *createTestMacroExpansion();
QObject *createTestDependencyAnalysis();

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    qds::testing::TestSuiteRunner runner(argc, argv);
    runner.run(createTestFormula);
    runner.run(createTestAnalysis);
    runner.run(createTestCausalAnalysis);
    runner.run(createTestLoopAnalysis);
    runner.run(createTestUnitAnalysis);
    runner.run(createTestEvaluation);
    runner.run(createTestArrayEvaluation);
    runner.run(createTestMacros);
    runner.run(createTestMacroExpansion);
    runner.run(createTestDependencyAnalysis);
    return runner.finish();
}
