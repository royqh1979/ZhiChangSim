#include "DocumentController.h"
#include "SimulationController.h"

#include <QSignalSpy>
#include <QtTest>

using namespace qds::core;

namespace {

ExperimentSpec experimentSpec()
{
    ExperimentSpec spec;
    spec.parameters = {{"rate", "Rate", ParameterValues {1.0, 2.0}}};
    spec.targets = QStringList {QStringLiteral("stock")};
    return spec;
}

void createModel(DocumentController &document, double stop = 2.0)
{
    Document model;
    const EntityId stock = model.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = model.createCloud(kDefaultViewId);
    const EntityId flow = model.createFlow(kDefaultViewId,cloud, stock);
    const EntityId rate = model.createVariable(kDefaultViewId, ElementKind::Variable);
    model.rename(stock, "Stock");
    model.rename(rate, "Rate");
    model.setInitialEquation(stock, "0");
    model.setEquation(rate, "1");
    model.setModelParameter(rate, true);
    model.setEquation(flow, "Rate");
    model.setSimulationSettings({0.0, stop, 1.0, 1.0});
    document.replaceDocument(std::move(model));
}

void waitFinished(SimulationController &controller, SimulationSessionStatus status)
{
    QTRY_COMPARE(controller.status(), status);
    QTRY_VERIFY(!controller.isBusy());
}

class TestExperimentController : public QObject
{
    Q_OBJECT

private slots:
    void lifecycleAndPlanReuse();
    void synchronousMonteCarloAndLivePreemption();
    void cancellationResetAndDestruction();
};

void TestExperimentController::lifecycleAndPlanReuse()
{
    DocumentController document;
    createModel(document);
    SimulationController controller(&document);
    QSignalSpy finished(&controller, &SimulationController::experimentTerminated);
    QVERIFY(controller.startExperiment(experimentSpec()));
    waitFinished(controller, SimulationSessionStatus::Completed);
    QCOMPARE(finished.count(), 1);
    auto result = finished.front().front().value<std::shared_ptr<const ExperimentResult>>();
    QCOMPARE(result->runCount, 3);
    QCOMPARE(result->cases.size(), 2);
    QCOMPARE(result->cases[0].run->series("stock"), (QVector<double> {0.0, 1.0, 2.0}));
    QCOMPARE(result->cases[1].run->series("stock"), (QVector<double> {0.0, 2.0, 4.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.lastRun());

    QVERIFY(controller.start("ordinary"));
    waitFinished(controller, SimulationSessionStatus::Completed);
    QCOMPARE(controller.runs().size(), 1);
    QVERIFY(controller.startExperiment(experimentSpec()));
    waitFinished(controller, SimulationSessionStatus::Completed);
    QCOMPARE(finished.count(), 2);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.runs().size(), 1);
    QCOMPARE(controller.lastRunName(), QStringLiteral("ordinary"));

    const EntityId rate = document.document().findByName("Rate")->id();
    QVERIFY(document.setModelParameterValue(rate, 3.0));
    QVERIFY(controller.startExperiment(experimentSpec()));
    waitFinished(controller, SimulationSessionStatus::Completed);
    QCOMPARE(controller.compilationCount(), quint64(1));
    result = finished.last().front().value<std::shared_ptr<const ExperimentResult>>();
    QCOMPARE(result->baseline->series("stock"), (QVector<double> {0.0, 3.0, 6.0}));

    document.setEquation(document.document().findByName("Flow1")->id(), "Rate * 2");
    QVERIFY(controller.startExperiment(experimentSpec()));
    waitFinished(controller, SimulationSessionStatus::Completed);
    QCOMPARE(controller.compilationCount(), quint64(2));
}

void TestExperimentController::synchronousMonteCarloAndLivePreemption()
{
    DocumentController document;
    createModel(document);
    SimulationController controller(&document);
    QVERIFY(controller.setLiveSimulationEnabled(true));
    QVERIFY(controller.isBusy());
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 2;
    spec.parameters = {{"rate", "Rate", DistributionSpec {DistributionKind::Fixed, {2.0}}}};
    spec.targets = QStringList {QStringLiteral("stock")};
    QSignalSpy finished(&controller, &SimulationController::experimentTerminated);
    QSignalSpy progress(&controller, &SimulationController::experimentProgress);
    const std::shared_ptr<const ExperimentResult> result = controller.runExperimentSync(spec);
    QVERIFY(result);
    QCOMPARE(result->status, SimulationRunStatus::Completed);
    QCOMPARE(result->runCount, 2);
    QCOMPARE(result->cases.size(), 2);
    QVERIFY(!result->baseline);
    QCOMPARE(progress.count(), 2);
    QCOMPARE(finished.count(), 0);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.lastRun());
}

void TestExperimentController::cancellationResetAndDestruction()
{
    DocumentController document;
    createModel(document, 10000000.0);
    SimulationController controller(&document);
    QSignalSpy finished(&controller, &SimulationController::experimentTerminated);
    QSignalSpy errors(&controller, &SimulationController::errorOccurred);
    QVERIFY(controller.startExperiment(experimentSpec()));
    QVERIFY(!controller.startExperiment(experimentSpec()));
    QVERIFY(!controller.start("ordinary"));
    QCOMPARE(errors.count(), 2);
    controller.cancel();
    waitFinished(controller, SimulationSessionStatus::Cancelled);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.front().front().value<std::shared_ptr<const ExperimentResult>>()->status,
        SimulationRunStatus::Cancelled);

    QVERIFY(controller.startExperiment(experimentSpec()));
    controller.reset();
    QCOMPARE(controller.status(), SimulationSessionStatus::Idle);
    QVERIFY(!controller.isBusy());
    QCoreApplication::processEvents();
    QCOMPARE(finished.count(), 1);

    QVERIFY(controller.startExperiment(experimentSpec()));
    document.replaceDocument(Document());
    QCOMPARE(controller.status(), SimulationSessionStatus::Idle);
    QCoreApplication::processEvents();
    QCOMPARE(finished.count(), 1);

    auto *heapDocument = new DocumentController;
    createModel(*heapDocument, 10000000.0);
    auto *heapController = new SimulationController(heapDocument);
    QVERIFY(heapController->startExperiment(experimentSpec()));
    delete heapController;
    QCoreApplication::processEvents();
    delete heapDocument;
}

} // namespace

QObject *createTestExperimentController()
{
    return new TestExperimentController;
}
#include "TestExperimentController.moc"
