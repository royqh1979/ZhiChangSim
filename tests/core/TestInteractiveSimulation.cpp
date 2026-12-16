#include <core/simulation/Simulation.h>

#include "../profile/CheckpointProfile.h"

#include <QtTest>

#include <limits>

using namespace qds::core;

namespace {

Document exponentialDocument(IntegrationMethod method)
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "stock");
    document.rename(flow, "growth");
    document.setInitialEquation(stock, "1");
    document.setEquation(flow, "stock");
    document.setSimulationSettings({0.0, 2.0, 0.25, 0.5, method});
    return document;
}

Document arrayDocument()
{
    Document document;
    document.defineDimension("N", 3);
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "stock");
    document.setDimensions(stock, {"N"});
    document.setDimensions(flow, {"N"});
    document.setInitialEquation(stock, "N");
    document.setEquation(flow, "stock * 0.25");
    document.setSimulationSettings({0.0, 2.0, 0.25, 0.25, IntegrationMethod::RungeKutta4});
    return document;
}

Document randomDocument()
{
    Document document;
    const EntityId uniform = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId normal = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(uniform, "uniform");
    document.rename(normal, "normal_output");
    document.setEquation(uniform, "RANDOM(0, 10)");
    document.setEquation(normal, "NORMAL(2, 1)");
    document.setSimulationSettings({0.0, 2.0, 0.25, 0.25, IntegrationMethod::RungeKutta4});
    return document;
}

Document statefulDocument(IntegrationMethod method)
{
    Document document;
    const auto add = [&document](const QString &name, const QString &equation) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, name);
        document.setEquation(id, equation);
    };
    add("input", "TIME + 1");
    add("delayed", "DELAY3(input, 1, 0)");
    add("previous", "PREVIOUS(input, 0)");
    add("integrated", "INTEG(input, 0)");
    add("sampled", "SAMPLE IF TRUE(input, TIME >= 1, 0)");
    document.setSimulationSettings({0.0, 2.0, 0.25, 0.25, method});
    return document;
}

Document additionalDocument(int scenario)
{
    Document document;
    const auto add = [&document](const QString &name, const QString &equation) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, name);
        document.setEquation(id, equation);
        return id;
    };
    switch (scenario) {
    case 4: {
        const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Data);
        document.rename(input, "data_input");
        document.setRawSeries(input, *DataSeries::create({0.0, 1.0, 2.0}, {10.0, 20.0, 40.0}));
        add("data_output", "data_input");
        break;
    }
    case 5: {
        const EntityId lookup = document.createLookup(kDefaultViewId);
        document.rename(lookup, "Rate Table");
        document.setLookup(lookup,
            LookupDefinition::create({0.0, 2.0}, {0.0, 2.0}, LookupKind::Continuous));
        add("lookup_output", "\"Rate Table\"(TIME)");
        MacroDefinitionData scale;
        scale.displayName = "Scale";
        scale.parameters = {{"x", {}}, {"factor", "2"}};
        scale.equations = {{"Scale", "x * factor"}};
        document.defineMacro(scale);
        add("macro_output", "Scale(TIME)");
        break;
    }
    case 6:
        add("npv", "NPV(1, 0.1, 0, TIME + 1)");
        add("forecast", "FORECAST(TIME + 1, 1, 0)");
        add("trend", "TREND(TIME + 1, 1, 0.1)");
        break;
    case 7:
        add("x", "SIMULTANEOUS(x / 2 + 1, 0)");
        break;
    case 8:
        add("x", "FIND_ZERO(1,z,1,0,1,0,1e-9,100,0)");
        add("z", "x-target");
        add("target", "3");
        break;
    case 9: {
        const EntityId profile = document.createLookup(kDefaultViewId);
        document.rename(profile, "profile");
        document.setLookup(profile, LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous));
        add("q", "QUEUE_FIFO(0, 25, profile, 100, 4)");
        add("average", "QUEUE_AGE_AVERAGE(q, 0)");
        break;
    }
    case 10: {
        const EntityId profile = document.createLookup(kDefaultViewId);
        document.rename(profile, "profile");
        document.setLookup(profile, LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous));
        add("input", "10");
        add("q", "DELAY_CONVEYOR(input, 1, 0, profile, 100, 4)");
        break;
    }
    case 11:
        add("q", "DELAY_BATCH(0, 10, 2, 5, 0, 25)");
        add("received", "INTEG(q, 0)");
        break;
    case 12: {
        document.defineDimension("A", 4);
        const EntityId population = document.createVariable(kDefaultViewId, ElementKind::Stock);
        document.rename(population, "population");
        document.setDimensions(population, {"A"});
        document.setInitialEquation(population, "1, 2, 3, 4");
        add("removed", "SHIFT_IF_TRUE(population, 1, 4, 0, 9)");
        break;
    }
    case 13:
        add("stream", "1");
        add("dtime", "60");
        add("fisc", "12");
        add("initial_stream", "0");
        add("depr", "DEPRECIATE_STRAIGHTLINE(stream,dtime,fisc,initial_stream)");
        break;
    case 14:
        add("stream", "IF TIME < 1 THEN 120 ELSE 0");
        add("fiscal", "1");
        add("initial_amount", "-100");
        add("initial_time", "0");
        add("irr", "INTERNAL_RATE_OF_RETURN(stream,fiscal,initial_amount,initial_time)");
        break;
    default:
        break;
    }
    document.setSimulationSettings({0.0, 2.0, 0.25, 0.25});
    return document;
}

Document makeScenario(int scenario, IntegrationMethod method)
{
    switch (scenario) {
    case 0:
        return exponentialDocument(method);
    case 1:
        return arrayDocument();
    case 2:
        return randomDocument();
    case 3:
        return statefulDocument(method);
    default: {
        Document document = additionalDocument(scenario);
        document.setSimulationSettings({0.0, 2.0, 0.25, 0.25, method});
        return document;
    }
    }
}

SimulationLiteralValues sourceLiteralValues(const SimulationPlan &plan, const DataSnapshot &dataSnapshot,
    const SimulationDataOptions &dataOptions, const SimulationLookupValues &lookupValues)
{
    const SimulationRun source = SimulationRunner(plan, dataSnapshot, dataOptions, lookupValues).run();
    SimulationLiteralValues values;
    for (const RunVariableInfo &variable : plan.outputVariables()) {
        if (!variable.inputKind())
            continue;
        const std::optional<double> value = source.literalValue(variable.nameKey());
        if (value)
            values.insert(variable.nameKey(), *value);
    }
    return values;
}

void addScenarioRows()
{
    for (const IntegrationMethod method : {IntegrationMethod::Euler, IntegrationMethod::RungeKutta4}) {
        const QString suffix = method == IntegrationMethod::Euler ? QStringLiteral("-euler") : QStringLiteral("-rk4");
        QTest::addRow("exponential%s", qPrintable(suffix)) << 0 << static_cast<int>(method);
        QTest::addRow("stateful%s", qPrintable(suffix)) << 3 << static_cast<int>(method);
    }
    QTest::addRow("array-rk4") << 1 << static_cast<int>(IntegrationMethod::RungeKutta4);
    QTest::addRow("random-rk4") << 2 << static_cast<int>(IntegrationMethod::RungeKutta4);
    const QVector<QPair<int, const char *>> additional {
        {4, "data"}, {5, "lookup-macro"}, {6, "financial-integrated"}, {7, "simultaneous"},
        {8, "find-zero"}, {9, "queue"}, {10, "conveyor"}, {11, "delay-batch"}, {12, "array-shift"},
        {13, "depreciation"}, {14, "irr"}
    };
    for (const auto &scenario : additional) {
        for (const IntegrationMethod method : {IntegrationMethod::Euler, IntegrationMethod::RungeKutta4}) {
            const QString suffix = method == IntegrationMethod::Euler ? QStringLiteral("-euler") : QStringLiteral("-rk4");
            QTest::addRow("%s%s", scenario.second, qPrintable(suffix)) << scenario.first << static_cast<int>(method);
        }
    }
}

void expectSameIssues(const QVector<ModelIssue> &actual, const QVector<ModelIssue> &expected)
{
    QCOMPARE(actual.size(), expected.size());
    for (int index = 0; index < actual.size(); ++index) {
        QCOMPARE(actual[index].elementNameKey, expected[index].elementNameKey);
        QCOMPARE(actual[index].severity, expected[index].severity);
        QCOMPARE(actual[index].message, expected[index].message);
        QCOMPARE(actual[index].code, expected[index].code);
        QCOMPARE(actual[index].span, expected[index].span);
    }
}

void expectSameRun(const SimulationRun &actual, const SimulationRun &expected)
{
    QCOMPARE(actual.status(), expected.status());
    QCOMPARE(actual.settings(), expected.settings());
    QCOMPARE(actual.times(), expected.times());
    QCOMPARE(actual.endTime(), expected.endTime());
    expectSameIssues(actual.issues(), expected.issues());
    QCOMPARE(actual.variables().size(), expected.variables().size());
    for (int index = 0; index < actual.variables().size(); ++index) {
        const RunVariableInfo &variable = actual.variables().at(index);
        const RunVariableInfo &expectedVariable = expected.variables().at(index);
        QCOMPARE(variable.displayName(), expectedVariable.displayName());
        QCOMPARE(variable.nameKey(), expectedVariable.nameKey());
        QCOMPARE(variable.unit(), expectedVariable.unit());
        QCOMPARE(variable.kind(), expectedVariable.kind());
        QCOMPARE(variable.inputKind(), expectedVariable.inputKind());
        QCOMPARE(actual.isArraySeries(variable.nameKey()), expected.isArraySeries(variable.nameKey()));
        if (variable.inputKind())
            QCOMPARE(actual.literalValue(variable.nameKey()), expected.literalValue(variable.nameKey()));
        if (actual.isArraySeries(variable.nameKey())) {
            const QVector<ArrayValue> actualValues = actual.arraySeries(variable.nameKey());
            const QVector<ArrayValue> expectedValues = expected.arraySeries(variable.nameKey());
            QCOMPARE(actualValues.size(), expectedValues.size());
            for (int sample = 0; sample < actualValues.size(); ++sample) {
                QCOMPARE(actualValues[sample].dimensions(), expectedValues[sample].dimensions());
                QCOMPARE(actualValues[sample].shape(), expectedValues[sample].shape());
                QCOMPARE(actualValues[sample].values(), expectedValues[sample].values());
            }
        } else {
            QCOMPARE(actual.series(variable.nameKey()), expected.series(variable.nameKey()));
        }
    }
}

class TestInteractiveSimulation : public QObject
{
    Q_OBJECT

private slots:
    void steppingMatchesDirectRun_data();
    void steppingMatchesDirectRun();
    void logReplayMatchesOriginalPath_data();
    void logReplayMatchesOriginalPath();
    void checkpointReplayMatchesFullReplay_data();
    void checkpointReplayMatchesFullReplay();
    void checkpointInputsBranchesAndEviction();
    void checkpointDisabledAndReset();
    void manualInputAndBranchReplay();
    void manualInputDefinesCurrentStep();
    void coalescesCurrentStepEdits();
    void holdKeepsCurrentValues();
    void holdValidationAndReset();
    void holdReplayMatchesFullReplay();
    void boundariesFailureAndCancellation();
    void resultValueSemantics();
    void invalidInputAndReset();
};

void TestInteractiveSimulation::steppingMatchesDirectRun_data()
{
    QTest::addColumn<int>("scenario");
    QTest::addColumn<int>("method");
    addScenarioRows();
}

void TestInteractiveSimulation::steppingMatchesDirectRun()
{
    QFETCH(int, scenario);
    QFETCH(int, method);
    Document document = makeScenario(scenario, static_cast<IntegrationMethod>(method));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY2(compiled.plan, "Scenario must compile");
    constexpr quint32 seed = 748392;
    const SimulationLiteralValues literals = sourceLiteralValues(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues);
    const SimulationRun direct = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed).run();

    InteractiveSimulationSession multi(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed);
    multi.initialize();
    expectSameRun(multi.advance(8), direct);

    InteractiveSimulationSession single(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed);
    single.initialize();
    for (int step = 0; step < 8; ++step)
        single.advance(1);
    expectSameRun(single.currentResult(), direct);

    InteractiveSimulationSession grouped(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed);
    grouped.initialize();
    for (const quint64 steps : {quint64(1), quint64(3), quint64(2), quint64(2)})
        grouped.advance(steps);
    expectSameRun(grouped.currentResult(), direct);
}

void TestInteractiveSimulation::logReplayMatchesOriginalPath_data()
{
    steppingMatchesDirectRun_data();
}

void TestInteractiveSimulation::logReplayMatchesOriginalPath()
{
    QFETCH(int, scenario);
    QFETCH(int, method);
    Document document = makeScenario(scenario, static_cast<IntegrationMethod>(method));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY2(compiled.plan, "Scenario must compile");
    constexpr quint32 seed = 748392;

    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, sourceLiteralValues(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues), seed);
    session.initialize();
    session.advance(4);
    const SimulationRun middle = session.currentResult();
    const SimulationRun final = session.advance(4);
    expectSameRun(session.rewind(4), middle);
    expectSameRun(session.advance(4), final);
}

void TestInteractiveSimulation::checkpointReplayMatchesFullReplay_data()
{
    steppingMatchesDirectRun_data();
}

void TestInteractiveSimulation::checkpointReplayMatchesFullReplay()
{
    QFETCH(int, scenario);
    QFETCH(int, method);
    Document document = makeScenario(scenario, static_cast<IntegrationMethod>(method));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY2(compiled.plan, "Scenario must compile");
    qds_checkpoint_profile::reset();
    constexpr quint32 seed = 748392;
    const SimulationLiteralValues literals = sourceLiteralValues(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues);
    InteractiveSimulationSession cached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed, InteractiveSimulationSettings(4));
    InteractiveSimulationSession uncached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, seed, InteractiveSimulationSettings(0));
    cached.initialize();
    uncached.initialize();
    expectSameRun(cached.advance(4), uncached.advance(4));
    const SimulationRun middle = uncached.currentResult();
    expectSameRun(cached.advance(4), uncached.advance(4));

    const quint64 captures = qds_checkpoint_profile::captures;
    qds_checkpoint_profile::reset();
    const SimulationRun expected = uncached.rewind(4);
    const SimulationRun actual = cached.rewind(4);
    expectSameRun(actual, expected);
    expectSameRun(actual, middle);
    QCOMPARE(captures, quint64(2));
    QCOMPARE(qds_checkpoint_profile::cachedRestores, quint64(1));
    QCOMPARE(qds_checkpoint_profile::fullReplays, quint64(1));
    QCOMPARE(qds_checkpoint_profile::replayedSteps, quint64(4));
    expectSameRun(cached.advance(4), uncached.advance(4));
}

void TestInteractiveSimulation::checkpointInputsBranchesAndEviction()
{
    Document document = exponentialDocument(IntegrationMethod::RungeKutta4);
    document.setSimulationSettings({0.0, 8.0, 0.25, 0.5, IntegrationMethod::RungeKutta4});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession cached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234,
        InteractiveSimulationSettings(4));
    InteractiveSimulationSession uncached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234,
        InteractiveSimulationSettings(0));
    const QVector<InteractiveSimulationSession *> sessions {&cached, &uncached};
    for (InteractiveSimulationSession *session : sessions) {
        session->initialize();
        session->advance(4);
        QVERIFY(session->setCurrentValue(QStringLiteral("stock"), 10.0) == std::nullopt);
        QVERIFY(session->setCurrentValue(QStringLiteral("stock"), 12.0) == std::nullopt);
        session->advance(4);
        QVERIFY(session->setCurrentValue(QStringLiteral("stock"), 20.0) == std::nullopt);
        session->advance(4);
    }
    expectSameRun(cached.currentResult(), uncached.currentResult());
    expectSameRun(cached.rewind(4), uncached.rewind(4));
    QCOMPARE(cached.editLog().size(), 2);
    for (InteractiveSimulationSession *session : sessions) {
        QVERIFY(session->setCurrentValue(QStringLiteral("stock"), 30.0) == std::nullopt);
        session->advance(4);
    }
    expectSameRun(cached.currentResult(), uncached.currentResult());
    expectSameRun(cached.rewind(12), uncached.rewind(12));
    QVERIFY(cached.editLog().isEmpty());

    InteractiveSimulationSession evicting(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(2));
    InteractiveSimulationSession baseline(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(0));
    evicting.initialize();
    baseline.initialize();
    expectSameRun(evicting.advance(20), baseline.advance(20));
    qds_checkpoint_profile::reset();
    expectSameRun(evicting.rewind(18), baseline.rewind(18));
    QCOMPARE(qds_checkpoint_profile::cachedRestores, quint64(0));
    QCOMPARE(qds_checkpoint_profile::fullReplays, quint64(2));
    InteractiveSimulationSession evictingAgain(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(2));
    evictingAgain.initialize();
    evictingAgain.advance(20);
    QCOMPARE(qds_checkpoint_profile::captures, quint64(10));
    QCOMPARE(qds_checkpoint_profile::evictions, quint64(6));
}

void TestInteractiveSimulation::checkpointDisabledAndReset()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    qds_checkpoint_profile::reset();
    InteractiveSimulationSession disabled(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(0));
    disabled.initialize();
    disabled.advance(8);
    QCOMPARE(qds_checkpoint_profile::captures, quint64(0));
    disabled.rewind(4);
    QCOMPARE(qds_checkpoint_profile::fullReplays, quint64(1));

    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(2));
    session.initialize();
    session.advance(6);
    QVERIFY(qds_checkpoint_profile::captures > 0);
    session.reset();
    QCOMPARE(session.currentStepIndex(), quint64(0));
    session.initialize();
    session.advance(2);
    session.rewind(2);
    QCOMPARE(session.currentStepIndex(), quint64(0));
}

void TestInteractiveSimulation::manualInputAndBranchReplay()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234);
    session.initialize();
    session.advance(2);
    QVERIFY(session.setCurrentValue(QStringLiteral("stock"), 10.0) == std::nullopt);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(10.0));
    session.advance(2);
    QVERIFY(session.setCurrentValue(QStringLiteral("stock"), 20.0) == std::nullopt);
    const SimulationRun middle = session.currentResult();
    session.advance(2);
    QCOMPARE(session.editLog().size(), 2);

    expectSameRun(session.rewind(2), middle);
    QCOMPARE(session.currentStepIndex(), quint64(4));
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(20.0));
    QCOMPARE(session.editLog().size(), 2);
    QVERIFY(session.setCurrentValue(QStringLiteral("stock"), 30.0) == std::nullopt);
    session.advance(1);
    const SimulationRun branchMiddle = session.currentResult();
    const std::optional<double> branchStock = session.currentValue(QStringLiteral("stock"));
    session.advance(1);
    expectSameRun(session.rewind(1), branchMiddle);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), branchStock);
    QCOMPARE(session.editLog().size(), 2);
}

void TestInteractiveSimulation::manualInputDefinesCurrentStep()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);

    InteractiveSimulationSession stockSession(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {});
    stockSession.initialize();
    QVERIFY(stockSession.setCurrentValue(QStringLiteral("stock"), 10.0) == std::nullopt);
    QCOMPARE(stockSession.currentValue(QStringLiteral("stock")), std::optional<double>(10.0));
    QCOMPARE(stockSession.currentValue(QStringLiteral("growth")), std::optional<double>(1.0));
    QCOMPARE(stockSession.currentResult().series("stock"), (QVector<double> {10.0}));
    QCOMPARE(stockSession.currentResult().series("growth"), (QVector<double> {1.0}));
    stockSession.advance(1);
    QCOMPARE(stockSession.currentValue(QStringLiteral("stock")), std::optional<double>(12.5));
    QCOMPARE(stockSession.currentValue(QStringLiteral("growth")), std::optional<double>(12.5));
    QCOMPARE(stockSession.currentResult().series("growth"), (QVector<double> {10.0}));

    InteractiveSimulationSession flowSession(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {});
    flowSession.initialize();
    QVERIFY(flowSession.setCurrentValue(QStringLiteral("growth"), 20.0) == std::nullopt);
    flowSession.advance(1);
    QCOMPARE(flowSession.currentValue(QStringLiteral("stock")), std::optional<double>(6.0));
    QCOMPARE(flowSession.currentValue(QStringLiteral("growth")), std::optional<double>(6.0));

    Document literalDocument;
    const EntityId input = literalDocument.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId twice = literalDocument.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = literalDocument.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = literalDocument.createCloud(kDefaultViewId);
    const EntityId flow = literalDocument.createFlow(kDefaultViewId, cloud, stock);
    literalDocument.rename(input, "input");
    literalDocument.rename(twice, "twice");
    literalDocument.rename(stock, "stock");
    literalDocument.setEquation(input, "1");
    literalDocument.setEquation(twice, "input * 2");
    literalDocument.setInitialEquation(stock, "0");
    literalDocument.setEquation(flow, "twice");
    literalDocument.setSimulationSettings({0.0, 1.0, 0.25, 0.25});
    const SimulationCompileResult literalCompiled = compileSimulation(literalDocument);
    QVERIFY(literalCompiled.plan);
    InteractiveSimulationSession literalSession(*literalCompiled.plan, *literalCompiled.dataSnapshot, *literalCompiled.dataOptions, *literalCompiled.lookupValues, {{QStringLiteral("input"), 1.0}, {QStringLiteral("stock"), 0.0}});
    literalSession.initialize();
    QVERIFY(literalSession.setCurrentValue(QStringLiteral("input"), 3.0) == std::nullopt);
    QCOMPARE(literalSession.currentValue(QStringLiteral("twice")), std::optional<double>(2.0));
    literalSession.advance(1);
    QCOMPARE(literalSession.currentValue(QStringLiteral("stock")), std::optional<double>(1.5));
    QCOMPARE(literalSession.currentValue(QStringLiteral("input")), std::optional<double>(1.0));
    QCOMPARE(literalSession.currentValue(QStringLiteral("twice")), std::optional<double>(2.0));
}

void TestInteractiveSimulation::coalescesCurrentStepEdits()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234);
    session.initialize();

    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 3.0));
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 2.0));
    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 4.0));
    QCOMPARE(session.editLog().size(), 2);
    QCOMPARE(session.editLog().at(0).nameKey, QStringLiteral("stock"));
    QCOMPARE(session.editLog().at(0).previousValue, 1.0);
    QCOMPARE(session.editLog().at(0).newValue, 4.0);
    QCOMPARE(session.editLog().at(1).nameKey, QStringLiteral("growth"));

    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 1.0));
    QCOMPARE(session.editLog().size(), 1);
    QCOMPARE(session.editLog().front().nameKey, QStringLiteral("growth"));
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 1.0));
    QVERIFY(session.editLog().isEmpty());
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 1.0));
    QVERIFY(session.editLog().isEmpty());

    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 3.0));
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 2.0));
    const SimulationRun middle = session.currentResult();
    const SimulationRun original = session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(3.5));
    QCOMPARE(session.editLog().size(), 2);
    expectSameRun(session.rewind(1), middle);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(3.0));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(2.0));
    QCOMPARE(session.editLog().size(), 2);
    expectSameRun(session.advance(1), original);

    QVERIFY(session.rewind(1).status() == SimulationRunStatus::Completed);
    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 1.0));
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 1.0));
    QVERIFY(session.editLog().isEmpty());
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(1.25));
}

void TestInteractiveSimulation::holdKeepsCurrentValues()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234);
    session.initialize();

    QVERIFY(!session.holdCurrentValue(QStringLiteral("stock")));
    QVERIFY(session.isCurrentValueHeld(QStringLiteral("stock")));
    QVERIFY(!session.holdCurrentValue(QStringLiteral("stock")));
    QCOMPARE(session.editLog().size(), 1);
    QVERIFY(!session.editLog().front().previousHeld);
    QVERIFY(session.editLog().front().newHeld);
    session.advance(4);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(1.0));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(1.0));

    QVERIFY(!session.setCurrentValue(QStringLiteral("stock"), 10.0));
    QCOMPARE(session.editLog().size(), 2);
    QVERIFY(session.editLog().back().previousHeld);
    QVERIFY(session.editLog().back().newHeld);
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(10.0));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(10.0));
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("stock")));
    QVERIFY(!session.isCurrentValueHeld(QStringLiteral("stock")));
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("stock")));
    QCOMPARE(session.editLog().size(), 3);
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(12.5));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(12.5));

    QVERIFY(!session.holdCurrentValue(QStringLiteral("growth")));
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(15.625));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(12.5));
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("growth")));
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(19.53125));
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(19.53125));

    QVERIFY(!session.holdCurrentValue(QStringLiteral("stock")));
    const SimulationRun final = session.currentResult();
    expectSameRun(session.advance(1), final);
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("stock")));
}

void TestInteractiveSimulation::holdValidationAndReset()
{
    Document document = statefulDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234);
    session.initialize();
    QVERIFY(session.holdCurrentValue(QStringLiteral("missing")).has_value());
    QVERIFY(!session.holdCurrentValue(QStringLiteral("input")));
    session.advance(4);
    QCOMPARE(session.currentValue(QStringLiteral("input")), std::optional<double>(1.0));
    QVERIFY(!session.setCurrentValue(QStringLiteral("input"), 5.0));
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("input")), std::optional<double>(5.0));
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("input")));
    const int logCount = session.editLog().size();
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("input")));
    QCOMPARE(session.editLog().size(), logCount);
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("input")), std::optional<double>(2.5));
    QVERIFY(!session.holdCurrentValue(QStringLiteral("input")));
    QCOMPARE(session.advance(1, [] { return true; }).status(), SimulationRunStatus::Cancelled);
    QVERIFY(session.isCurrentValueHeld(QStringLiteral("input")));
    session.reset();
    QVERIFY(!session.isCurrentValueHeld(QStringLiteral("input")));
    session.initialize();
    QVERIFY(!session.holdCurrentValue(QStringLiteral("input")));
    QVERIFY(!session.unholdCurrentValue(QStringLiteral("input")));
    QVERIFY(session.editLog().isEmpty());

    Document array = arrayDocument();
    const SimulationCompileResult arrayCompiled = compileSimulation(array);
    QVERIFY(arrayCompiled.plan);
    InteractiveSimulationSession arraySession(*arrayCompiled.plan, *arrayCompiled.dataSnapshot, *arrayCompiled.dataOptions, *arrayCompiled.lookupValues, {});
    arraySession.initialize();
    QVERIFY(arraySession.holdCurrentValue(QStringLiteral("stock")).has_value());
    QVERIFY(arraySession.unholdCurrentValue(QStringLiteral("stock")).has_value());
    QVERIFY(!arraySession.isCurrentValueHeld(QStringLiteral("stock")));
}

void TestInteractiveSimulation::holdReplayMatchesFullReplay()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession cached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(1));
    InteractiveSimulationSession uncached(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, 1234, InteractiveSimulationSettings(0));
    cached.initialize();
    uncached.initialize();
    expectSameRun(cached.advance(2), uncached.advance(2));
    QVERIFY(!cached.holdCurrentValue(QStringLiteral("stock")));
    QVERIFY(!uncached.holdCurrentValue(QStringLiteral("stock")));
    const SimulationRun held = uncached.currentResult();
    expectSameRun(cached.advance(2), uncached.advance(2));
    QVERIFY(!cached.setCurrentValue(QStringLiteral("stock"), 10.0));
    QVERIFY(!uncached.setCurrentValue(QStringLiteral("stock"), 10.0));
    expectSameRun(cached.advance(2), uncached.advance(2));
    QVERIFY(!cached.unholdCurrentValue(QStringLiteral("stock")));
    QVERIFY(!uncached.unholdCurrentValue(QStringLiteral("stock")));
    expectSameRun(cached.advance(2), uncached.advance(2));
    expectSameRun(cached.rewind(6), uncached.rewind(6));
    expectSameRun(cached.currentResult(), held);
    QVERIFY(cached.isCurrentValueHeld(QStringLiteral("stock")));
    QVERIFY(uncached.isCurrentValueHeld(QStringLiteral("stock")));
    expectSameRun(cached.advance(6), uncached.advance(6));
    expectSameRun(cached.rewind(8), uncached.rewind(8));
    QVERIFY(!cached.isCurrentValueHeld(QStringLiteral("stock")));
    QVERIFY(cached.editLog().isEmpty());

    Document random = randomDocument();
    const SimulationCompileResult randomCompiled = compileSimulation(random);
    QVERIFY(randomCompiled.plan);
    InteractiveSimulationSession randomCached(*randomCompiled.plan, *randomCompiled.dataSnapshot, *randomCompiled.dataOptions, *randomCompiled.lookupValues, {}, 9876, InteractiveSimulationSettings(1));
    InteractiveSimulationSession randomUncached(*randomCompiled.plan, *randomCompiled.dataSnapshot, *randomCompiled.dataOptions, *randomCompiled.lookupValues, {}, 9876, InteractiveSimulationSettings(0));
    randomCached.initialize();
    randomUncached.initialize();
    expectSameRun(randomCached.advance(2), randomUncached.advance(2));
    QVERIFY(!randomCached.holdCurrentValue(QStringLiteral("uniform")));
    QVERIFY(!randomUncached.holdCurrentValue(QStringLiteral("uniform")));
    expectSameRun(randomCached.advance(2), randomUncached.advance(2));
    QVERIFY(!randomCached.unholdCurrentValue(QStringLiteral("uniform")));
    QVERIFY(!randomUncached.unholdCurrentValue(QStringLiteral("uniform")));
    expectSameRun(randomCached.advance(2), randomUncached.advance(2));
    expectSameRun(randomCached.rewind(4), randomUncached.rewind(4));
    QVERIFY(randomCached.isCurrentValueHeld(QStringLiteral("uniform")));
    expectSameRun(randomCached.advance(4), randomUncached.advance(4));
}

void TestInteractiveSimulation::boundariesFailureAndCancellation()
{
    Document zero = exponentialDocument(IntegrationMethod::Euler);
    zero.setSimulationSettings({0.0, 0.0, 0.25, 0.25});
    const SimulationCompileResult zeroCompiled = compileSimulation(zero);
    QVERIFY(zeroCompiled.plan);
    const SimulationRun zeroDirect = SimulationRunner(*zeroCompiled.plan, *zeroCompiled.dataSnapshot, *zeroCompiled.dataOptions, *zeroCompiled.lookupValues).run();
    InteractiveSimulationSession zeroSession(*zeroCompiled.plan, *zeroCompiled.dataSnapshot, *zeroCompiled.dataOptions, *zeroCompiled.lookupValues, {}, {});
    zeroSession.initialize();
    expectSameRun(zeroSession.advance(8), zeroDirect);

    Document shortStep = exponentialDocument(IntegrationMethod::RungeKutta4);
    shortStep.setSimulationSettings({0.0, 2.25, 0.25, 0.5, IntegrationMethod::RungeKutta4});
    const SimulationCompileResult shortCompiled = compileSimulation(shortStep);
    QVERIFY(shortCompiled.plan);
    const SimulationRun shortDirect = SimulationRunner(*shortCompiled.plan, *shortCompiled.dataSnapshot, *shortCompiled.dataOptions, *shortCompiled.lookupValues).run();
    InteractiveSimulationSession shortSession(*shortCompiled.plan, *shortCompiled.dataSnapshot, *shortCompiled.dataOptions, *shortCompiled.lookupValues, {}, {});
    shortSession.initialize();
    expectSameRun(shortSession.advance(100), shortDirect);
    QCOMPARE(shortSession.currentStepIndex(), quint64(9));

    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun direct = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    InteractiveSimulationSession cancelled(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {}, std::nullopt, InteractiveSimulationSettings(1));
    cancelled.initialize();
    const SimulationRun cancelledResult = cancelled.advance(2, [] { return true; });
    QCOMPARE(cancelledResult.status(), SimulationRunStatus::Cancelled);
    QCOMPARE(cancelled.currentStepIndex(), quint64(0));
    QCOMPARE(cancelled.currentTime(), 0.0);
    QCOMPARE(cancelled.currentResult().status(), SimulationRunStatus::Completed);
    expectSameRun(cancelled.advance(8), direct);

    Document failure;
    const EntityId stock = failure.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = failure.createCloud(kDefaultViewId);
    const EntityId flow = failure.createFlow(kDefaultViewId, cloud, stock);
    failure.rename(stock, "stock");
    failure.setInitialEquation(stock, "1");
    failure.setEquation(flow, "1 / (TIME - 0.5)");
    failure.setSimulationSettings({0.0, 1.0, 1.0, 1.0, IntegrationMethod::RungeKutta4});
    const SimulationCompileResult failureCompiled = compileSimulation(failure);
    QVERIFY(failureCompiled.plan);
    const SimulationRun failedDirect = SimulationRunner(*failureCompiled.plan, *failureCompiled.dataSnapshot, *failureCompiled.dataOptions, *failureCompiled.lookupValues).run();
    InteractiveSimulationSession failed(*failureCompiled.plan, *failureCompiled.dataSnapshot, *failureCompiled.dataOptions, *failureCompiled.lookupValues, {}, std::nullopt, InteractiveSimulationSettings(1));
    failed.initialize();
    expectSameRun(failed.advance(1), failedDirect);
    QCOMPARE(failed.currentStepIndex(), quint64(0));
    QCOMPARE(failed.currentTime(), 0.0);
    QCOMPARE(failed.currentResult().status(), SimulationRunStatus::Completed);

    Document postIntegrationFailure;
    const EntityId postStock = postIntegrationFailure.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId postCloud = postIntegrationFailure.createCloud(kDefaultViewId);
    const EntityId postFlow = postIntegrationFailure.createFlow(kDefaultViewId, postCloud, postStock);
    postIntegrationFailure.rename(postStock, "stock");
    postIntegrationFailure.setInitialEquation(postStock, "1");
    postIntegrationFailure.setEquation(postFlow, "1 / (TIME - 1)");
    postIntegrationFailure.setSimulationSettings({0.0, 2.0, 1.0, 1.0, IntegrationMethod::Euler});
    const SimulationCompileResult postCompiled = compileSimulation(postIntegrationFailure);
    QVERIFY(postCompiled.plan);
    const SimulationRun postDirect = SimulationRunner(*postCompiled.plan, *postCompiled.dataSnapshot, *postCompiled.dataOptions, *postCompiled.lookupValues).run();
    InteractiveSimulationSession postSession(*postCompiled.plan, *postCompiled.dataSnapshot, *postCompiled.dataOptions, *postCompiled.lookupValues, {}, std::nullopt, InteractiveSimulationSettings(1));
    postSession.initialize();
    qds_checkpoint_profile::reset();
    expectSameRun(postSession.advance(1), postDirect);
    QCOMPARE(postSession.currentStepIndex(), quint64(0));
    QCOMPARE(qds_checkpoint_profile::captures, quint64(0));
}

void TestInteractiveSimulation::resultValueSemantics()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {});
    session.initialize();
    const SimulationRun initial = session.currentResult();
    const QVector<double> initialTimes = initial.times();
    session.advance(2);
    QCOMPARE(initial.times(), initialTimes);
    QCOMPARE(initial.series("stock"), (QVector<double> {1.0}));
    QVERIFY(session.setCurrentValue(QStringLiteral("stock"), 10.0) == std::nullopt);
    QVector<InteractiveEditEntry> log = session.editLog();
    QCOMPARE(log.size(), 1);
    log[0].newValue = 99.0;
    QCOMPARE(session.editLog().at(0).newValue, 10.0);
    const SimulationRun changed = session.currentResult();
    session.reset();
    QCOMPARE(changed.series("stock"), (QVector<double> {1.0, 10.0}));
    QCOMPARE(initial.series("stock"), (QVector<double> {1.0}));
}

void TestInteractiveSimulation::invalidInputAndReset()
{
    Document document = exponentialDocument(IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {});
    QCOMPARE(session.initialize().status(), SimulationRunStatus::Completed);
    QVERIFY(session.isInitialized());
    QVERIFY(!session.setCurrentValue(QStringLiteral("growth"), 2.0).has_value());
    QCOMPARE(session.currentValue(QStringLiteral("growth")), std::optional<double>(2.0));
    QVERIFY(session.setCurrentValue(QStringLiteral("stock"), std::numeric_limits<double>::infinity()).has_value());
    QVERIFY(session.setCurrentValue(QStringLiteral("missing"), 1.0).has_value());
    QCOMPARE(session.currentStepIndex(), quint64(0));
    session.advance(2);
    session.rewind(3);
    QCOMPARE(session.currentStepIndex(), quint64(2));
    session.reset();
    QVERIFY(!session.isInitialized());
    QCOMPARE(session.advance(1).status(), SimulationRunStatus::Failed);

    Document array = arrayDocument();
    const SimulationCompileResult arrayCompiled = compileSimulation(array);
    QVERIFY(arrayCompiled.plan);
    InteractiveSimulationSession arraySession(*arrayCompiled.plan, *arrayCompiled.dataSnapshot, *arrayCompiled.dataOptions, *arrayCompiled.lookupValues, {});
    arraySession.initialize();
    QVERIFY(arraySession.setCurrentValue(QStringLiteral("stock"), 1.0).has_value());
    QVERIFY(arraySession.editLog().isEmpty());
}

} // namespace

QObject *createTestInteractiveSimulation()
{
    return new TestInteractiveSimulation;
}

#include "TestInteractiveSimulation.moc"
