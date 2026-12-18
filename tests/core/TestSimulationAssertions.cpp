#include <core/simulation/Simulation.h>

#include <QtTest>

#include <cmath>
#include <limits>

using namespace qds::core;

namespace {

Document inventoryDocument(double initial, const QString &flowEquation, double stop = 3.0,
    double timeStep = 1.0, double savePeriod = 1.0)
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "Stock");
    document.rename(flow, "Flow");
    document.setInitialEquation(stock, QString::number(initial));
    document.setEquation(flow, flowEquation);
    document.setSimulationSettings({0.0, stop, timeStep, savePeriod});
    return document;
}

SimulationCompileResult compileAssertions(const Document &document, bool enabled = true)
{
    return compileSimulation(document, 0, nullptr, enabled);
}

SimulationRun runAssertions(const Document &document, bool enabled = true)
{
    SimulationCompileResult compiled = compileAssertions(document, enabled);
    if (!compiled.plan) {
        QStringList messages;
        for (const ModelIssue &issue : compiled.issues)
            messages.push_back(issue.code + ':' + issue.message);
        qFatal("Unexpected assertion compilation failure: %s", qPrintable(messages.join(',')));
    }
    return SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
}

bool hasIssue(const QVector<ModelIssue> &issues, const QString &code)
{
    for (const ModelIssue &issue : issues) {
        if (issue.code == code)
            return true;
    }
    return false;
}

} // namespace

class TestSimulationAssertions : public QObject
{
    Q_OBJECT

private slots:
    void boundaryViolationsAndFailurePrefix();
    void inclusiveBoundsAndDisabledChecks();
    void conditionalShortCircuitAndSamePointDiagnostics();
    void assertionEvaluationErrorsAndPurity();
    void checkPointTimingAndIntegrationMethods();
    void emptyPlansAndRepeatedRuns();
};

void TestSimulationAssertions::boundaryViolationsAndFailurePrefix()
{
    Document initialFailure = inventoryDocument(-1.0, "0");
    const SimulationRun initial = runAssertions(initialFailure);
    QCOMPARE(initial.status(), SimulationRunStatus::Failed);
    QVERIFY(initial.times().isEmpty());
    QVERIFY(initial.endTime());
    QCOMPARE(*initial.endTime(), 0.0);
    QCOMPARE(initial.issues().size(), 1);
    QCOMPARE(initial.issues().front().code, QStringLiteral("assertion-violation"));
    QCOMPARE(initial.issues().front().elementNameKey, QStringLiteral("stock"));
    QCOMPARE(initial.issues().front().message,
        QStringLiteral("Assertion failed at time 0 (step 0): value -1 is below minimum 0"));

    Document unsavedStep = inventoryDocument(1.0, "-0.6", 4.0, 1.0, 2.0);
    const auto *flow = static_cast<const ModelElement *>(unsavedStep.findByName("Flow"));
    BoundaryCheck flowBoundary = *flow->boundaryCheck();
    flowBoundary.enabled = false;
    QVERIFY(unsavedStep.setBoundaryCheck(flow->id(), flowBoundary));
    const SimulationRun run = runAssertions(unsavedStep);
    QCOMPARE(run.status(), SimulationRunStatus::Failed);
    QCOMPARE(run.times(), QVector<double>({0.0}));
    QCOMPARE(run.series("stock"), QVector<double>({1.0}));
    QVERIFY(run.endTime());
    QCOMPARE(*run.endTime(), 2.0);
    QCOMPARE(run.issues().size(), 1);
    QVERIFY(run.issues().front().message.contains(QStringLiteral("time 2")));
    QVERIFY(run.issues().front().message.contains(QStringLiteral("step 2")));
}

void TestSimulationAssertions::inclusiveBoundsAndDisabledChecks()
{
    Document document = inventoryDocument(-1.0, "0", 0.0);
    const ModelElement *stock = document.findByName("Stock");
    QVERIFY(document.setBoundaryCheck(stock->id(), {true, -1.0, 1.0}));
    QCOMPARE(runAssertions(document).status(), SimulationRunStatus::Completed);
    QVERIFY(document.setInitialEquation(stock->id(), "1"));
    QCOMPARE(runAssertions(document).status(), SimulationRunStatus::Completed);

    QVERIFY(document.setInitialEquation(stock->id(), "-2"));
    BoundaryCheck boundary = *stock->boundaryCheck();
    boundary.enabled = false;
    QVERIFY(document.setBoundaryCheck(stock->id(), boundary));
    QCOMPARE(runAssertions(document).status(), SimulationRunStatus::Completed);
    boundary.enabled = true;
    QVERIFY(document.setBoundaryCheck(stock->id(), boundary));
    QCOMPARE(runAssertions(document, false).status(), SimulationRunStatus::Completed);

    Document flowDocument = inventoryDocument(1.0, "-1", 0.0);
    const SimulationRun flowFailure = runAssertions(flowDocument);
    QCOMPARE(flowFailure.status(), SimulationRunStatus::Failed);
    QVERIFY(hasIssue(flowFailure.issues(), QStringLiteral("assertion-violation")));
}

void TestSimulationAssertions::conditionalShortCircuitAndSamePointDiagnostics()
{
    Document skipped = inventoryDocument(1.0, "0", 1.0);
    ConditionalAssertionData assertion;
    assertion.displayName = "Skipped invalid consequence";
    assertion.precondition = "0";
    assertion.consequences = {QStringLiteral("SQRT(-1)")};
    QVERIFY(skipped.defineAssertion(assertion));
    QCOMPARE(runAssertions(skipped).status(), SimulationRunStatus::Completed);

    Document document = inventoryDocument(1.0, "-2", 1.0);
    for (const QString &name : {QStringLiteral("Stock"), QStringLiteral("Flow")}) {
        const ModelElement *element = document.findByName(name);
        BoundaryCheck boundary = *element->boundaryCheck();
        boundary.enabled = false;
        QVERIFY(document.setBoundaryCheck(element->id(), boundary));
    }
    assertion.displayName = "Consistent inventory";
    assertion.precondition.clear();
    assertion.consequences = {QStringLiteral("TIME < 0.5 OR Stock > 0"), QStringLiteral("TIME < 0.5")};
    QVERIFY(document.defineAssertion(assertion));
    ConditionalAssertionData nonzero;
    nonzero.displayName = "Nonzero truth";
    nonzero.precondition = "-1";
    nonzero.consequences = {QStringLiteral("2")};
    QVERIFY(document.defineAssertion(nonzero));

    const SimulationRun run = runAssertions(document);
    QCOMPARE(run.status(), SimulationRunStatus::Failed);
    QCOMPARE(run.times(), QVector<double>({0.0}));
    QVERIFY(run.endTime());
    QCOMPARE(*run.endTime(), 1.0);
    QCOMPARE(run.issues().size(), 2);
    QCOMPARE(run.issues()[0].elementNameKey, QStringLiteral("consistent_inventory"));
    QCOMPARE(run.issues()[1].elementNameKey, QStringLiteral("consistent_inventory"));
    QCOMPARE(run.issues()[0].message,
        QStringLiteral("Assertion failed at time 1 (step 1): TIME < 0.5 OR Stock > 0"));
    QCOMPARE(run.issues()[1].message,
        QStringLiteral("Assertion failed at time 1 (step 1): TIME < 0.5"));
    QCOMPARE(run.issues()[0].symbolName, QStringLiteral("Consistent inventory"));
    QCOMPARE(run.issues()[1].symbolName, QStringLiteral("Consistent inventory"));
    QVERIFY(!hasIssue(run.issues(), QStringLiteral("assertion-evaluation")));
}

void TestSimulationAssertions::assertionEvaluationErrorsAndPurity()
{
    Document evaluation = inventoryDocument(1.0, "0", 1.0);
    ConditionalAssertionData assertion;
    assertion.displayName = "Invalid result";
    assertion.precondition = "TIME >= 1";
    assertion.consequences = {QStringLiteral(":NA:")};
    QVERIFY(evaluation.defineAssertion(assertion));
    const SimulationRun invalid = runAssertions(evaluation);
    QCOMPARE(invalid.status(), SimulationRunStatus::Failed);
    QCOMPARE(invalid.times(), QVector<double>({0.0}));
    QVERIFY(hasIssue(invalid.issues(), QStringLiteral("assertion-evaluation")));
    QVERIFY(!hasIssue(invalid.issues(), QStringLiteral("assertion-violation")));

    Document pure = inventoryDocument(1.0, "0", 0.0);
    MacroDefinitionData macro;
    macro.displayName = "Nonnegative";
    macro.parameters = {{"x", {}}};
    macro.equations = {{QStringLiteral("Nonnegative"), QStringLiteral("x >= 0")}};
    QVERIFY(pure.defineMacro(macro));
    assertion.displayName = "Pure macro";
    assertion.precondition.clear();
    assertion.consequences = {QStringLiteral("Nonnegative(Stock)")};
    QVERIFY(pure.defineAssertion(assertion));
    QCOMPARE(runAssertions(pure).status(), SimulationRunStatus::Completed);

    MacroDefinitionData randomMacro;
    randomMacro.displayName = "Bad Random";
    randomMacro.equations = {{QStringLiteral("Bad Random"), QStringLiteral("RANDOM(0, 1)")}};
    QVERIFY(pure.defineMacro(randomMacro));
    assertion.displayName = "Random through macro";
    assertion.consequences = {QStringLiteral("Bad Random()")};
    QVERIFY(pure.defineAssertion(assertion));
    SimulationCompileResult compiled = compileAssertions(pure);
    QVERIFY(!compiled.plan);
    QVERIFY(hasIssue(compiled.issues, QStringLiteral("impure-assertion")));
    QVERIFY(compileAssertions(pure, false).plan);

    const ModelElement *stock = pure.findByName("Stock");
    const EntityId stockId = stock->id();
    ConditionalAssertionData disabled;
    disabled.displayName = "Disabled random";
    disabled.enabled = false;
    disabled.consequences = {QStringLiteral("RANDOM(0, 1)")};
    QVERIFY(pure.defineAssertion(disabled));
    QVERIFY(!compileAssertions(pure).plan);
    QVERIFY(pure.removeAssertion(QStringLiteral("random_through_macro")));
    QVERIFY(compileAssertions(pure).plan);
    QVERIFY(pure.remove(stockId).contains(stockId));
    compiled = compileAssertions(pure);
    QVERIFY(!compiled.plan);
    QVERIFY(hasIssue(compiled.issues, QStringLiteral("undefined-variable")));
}

void TestSimulationAssertions::checkPointTimingAndIntegrationMethods()
{
    Document shortStep = inventoryDocument(1.0, "-0.75", 1.5, 1.0, 1.0);
    const ModelElement *flow = shortStep.findByName("Flow");
    BoundaryCheck flowBoundary = *flow->boundaryCheck();
    flowBoundary.enabled = false;
    QVERIFY(shortStep.setBoundaryCheck(flow->id(), flowBoundary));
    const SimulationRun shortRun = runAssertions(shortStep);
    QCOMPARE(shortRun.status(), SimulationRunStatus::Failed);
    QCOMPARE(shortRun.times(), QVector<double>({0.0, 1.0}));
    QVERIFY(shortRun.endTime());
    QCOMPARE(*shortRun.endTime(), 1.5);

    Document stages = inventoryDocument(1.0, "IF TIME < 0.75 THEN -2 ELSE 6", 1.0, 1.0, 1.0);
    flow = stages.findByName("Flow");
    flowBoundary = *flow->boundaryCheck();
    flowBoundary.enabled = false;
    QVERIFY(stages.setBoundaryCheck(flow->id(), flowBoundary));
    const SimulationRun euler = runAssertions(stages);
    QCOMPARE(euler.status(), SimulationRunStatus::Failed);
    QCOMPARE(euler.times(), QVector<double>({0.0}));

    QVERIFY(stages.setSimulationSettings({0.0, 1.0, 1.0, 1.0, IntegrationMethod::RungeKutta4}));
    const SimulationRun rk4 = runAssertions(stages);
    QCOMPARE(rk4.status(), SimulationRunStatus::Completed);
    QCOMPARE(rk4.times(), QVector<double>({0.0, 1.0}));
    QVERIFY(std::abs(rk4.series("stock").back() - 1.0 / 3.0) < 1e-12);
}

void TestSimulationAssertions::emptyPlansAndRepeatedRuns()
{
    Document document = inventoryDocument(1.0, "1", 2.0);
    for (const QString &name : {QStringLiteral("Stock"), QStringLiteral("Flow")}) {
        const ModelElement *element = document.findByName(name);
        BoundaryCheck boundary = *element->boundaryCheck();
        boundary.enabled = false;
        QVERIFY(document.setBoundaryCheck(element->id(), boundary));
    }
    SimulationCompileResult disabled = compileAssertions(document, false);
    QVERIFY(disabled.plan);
    QVERIFY(!disabled.plan->hasAssertions());
    const SimulationRun ordinary = SimulationRunner(*disabled.plan, *disabled.dataSnapshot, *disabled.dataOptions, *disabled.lookupValues).run();

    SimulationCompileResult empty = compileAssertions(document);
    QVERIFY(empty.plan);
    QVERIFY(!empty.plan->hasAssertions());
    const SimulationRun checked = SimulationRunner(*empty.plan, *empty.dataSnapshot, *empty.dataOptions, *empty.lookupValues).run();
    QCOMPARE(checked.status(), SimulationRunStatus::Completed);
    QCOMPARE(checked.times(), ordinary.times());
    QCOMPARE(checked.series("stock"), ordinary.series("stock"));

    ConditionalAssertionData assertion;
    assertion.displayName = "Positive";
    assertion.consequences = {QStringLiteral("Stock > 0")};
    QVERIFY(document.defineAssertion(assertion));
    SimulationCompileResult active = compileAssertions(document);
    QVERIFY(active.plan);
    QVERIFY(active.plan->hasAssertions());
    const SimulationRun first = SimulationRunner(*active.plan, *active.dataSnapshot, *active.dataOptions, *active.lookupValues).run();
    const SimulationRun second = SimulationRunner(*active.plan, *active.dataSnapshot, *active.dataOptions, *active.lookupValues).run();
    QCOMPARE(first.status(), SimulationRunStatus::Completed);
    QCOMPARE(second.status(), SimulationRunStatus::Completed);
    QCOMPARE(first.series("stock"), second.series("stock"));
    QCOMPARE(ordinary.series("stock"), first.series("stock"));
}

QObject *createTestSimulationAssertions()
{
    return new TestSimulationAssertions;
}

#include "TestSimulationAssertions.moc"
