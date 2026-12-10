#include <core/experiment/Experiment.h>

#include <QtTest>

#include <limits>
#include <random>

using namespace qds::core;

namespace {

struct Fixture {
    Document document;
    SimulationCompileResult compiled;
    SimulationLiteralValues values;
};

Fixture makeFixture()
{
    Fixture result;
    const EntityId a = result.document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = result.document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = result.document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = result.document.createCloud(kDefaultViewId);
    const EntityId flow = result.document.createFlow(kDefaultViewId,cloud, stock);
    const EntityId output = result.document.createVariable(kDefaultViewId, ElementKind::Variable);
    result.document.rename(a, "A");
    result.document.rename(b, "B");
    result.document.rename(stock, "Stock");
    result.document.rename(output, "Output");
    result.document.setEquation(a, "1");
    result.document.setEquation(b, "2");
    result.document.setInitialEquation(stock, "10");
    result.document.setEquation(flow, "A + B");
    result.document.setEquation(output, "Stock * A");
    result.document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    result.values = {{QStringLiteral("a"), 1.0}, {QStringLiteral("b"), 2.0}};
    result.compiled = compileSimulation(result.document);
    return result;
}

ExperimentParameter listParameter(const QString &name, ParameterValues values)
{
    return {name, name.toUpper(), std::move(values)};
}

ExperimentParameter rangeParameter(const QString &name, double minimum, double maximum, double step = 1.0)
{
    return {name, name.toUpper(), SimulationRange {minimum, maximum, step}};
}

double unit(std::mt19937 &engine)
{
    return static_cast<double>(engine()) / 4294967296.0;
}

quint32 below(std::mt19937 &engine, quint32 bound)
{
    if (bound <= 1)
        return 0;
    const quint64 range = quint64(1) << 32;
    const quint64 limit = range - range % bound;
    quint32 value = 0;
    do {
        value = engine();
    } while (static_cast<quint64>(value) >= limit);
    return value % bound;
}

void shuffle(ParameterValues &values, std::mt19937 &engine)
{
    for (int index = values.size() - 1; index > 0; --index)
        std::swap(values[index], values[static_cast<int>(below(engine, index + 1))]);
}

class TestExperiment : public QObject
{
    Q_OBJECT

private slots:
    void independentMatrixAndExecution();
    void cartesianMatrixOrder();
    void rangeEndpoints();
    void validationAndMatrixCancellation();
    void monteCarloGoldenSequence();
    void latinHypercubeGoldenSequence();
    void summariesAndResultIndependence();
    void caseFailureIsolationAndBaselineFailure();
    void randomRunBatchSeed();
    void cancellationAndTargetValidation();
};

void TestExperiment::independentMatrixAndExecution()
{
    Fixture fixture = makeFixture();
    QVERIFY(fixture.compiled.plan);
    ExperimentSpec spec;
    spec.parameters = {listParameter("a", {1.0, 3.0, 3.0, 0.0}), rangeParameter("b", 0.0, 2.0)};
    const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, fixture.values);
    QVERIFY(matrix.issues.isEmpty());
    QCOMPARE(matrix.matrix.cases.size(), 6);
    const double a[] {1.0, 3.0, 0.0, 1.0, 1.0, 1.0};
    const double b[] {2.0, 2.0, 2.0, 0.0, 1.0, 2.0};
    for (int index = 0; index < matrix.matrix.cases.size(); ++index) {
        QCOMPARE(matrix.matrix.cases[index].value("a"), a[index]);
        QCOMPARE(matrix.matrix.cases[index].value("b"), b[index]);
    }
    spec.targets = QStringList {QStringLiteral("stock"), QStringLiteral("output")};
    const ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 7);
    QCOMPARE(result.cases.size(), 6);
    QVERIFY(result.baseline);
    QCOMPARE(result.baseline->series("stock"), (QVector<double> {10.0, 13.0, 16.0}));
    QCOMPARE(result.cases[1].run->series("stock"), (QVector<double> {10.0, 15.0, 20.0}));
    QCOMPARE(result.cases[1].values.value("a"), 3.0);
}

void TestExperiment::cartesianMatrixOrder()
{
    const SimulationLiteralValues base {{QStringLiteral("a"), 1.0}, {QStringLiteral("b"), 2.0}};
    ExperimentSpec spec;
    spec.mode = ExperimentMode::Cartesian;
    spec.parameters = {listParameter("a", {0.0, 1.0}), rangeParameter("b", 0.0, 2.0)};
    const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, base);
    QVERIFY(matrix.issues.isEmpty());
    QCOMPARE(matrix.matrix.cases.size(), 6);
    for (int index = 0; index < 6; ++index) {
        QCOMPARE(matrix.matrix.cases[index].value("a"), index < 3 ? 0.0 : 1.0);
        QCOMPARE(matrix.matrix.cases[index].value("b"), static_cast<double>(index % 3));
    }
}

void TestExperiment::rangeEndpoints()
{
    const SimulationLiteralValues base {{QStringLiteral("a"), 0.0}};
    ExperimentSpec spec;
    spec.parameters = {rangeParameter("a", 0.0, 0.3, 0.2)};
    ExperimentMatrixResult result = buildExperimentMatrix(spec, base);
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.matrix.cases.size(), 3);
    QCOMPARE(result.matrix.cases[0].value("a"), 0.0);
    QCOMPARE(result.matrix.cases[1].value("a"), 0.2);
    QCOMPARE(result.matrix.cases[2].value("a"), 0.3);

    spec.parameters = {rangeParameter("a", 2.0, 2.0, 1.0)};
    result = buildExperimentMatrix(spec, base);
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.matrix.cases.size(), 1);
    QCOMPARE(result.matrix.cases.front().value("a"), 2.0);

    spec.parameters = {rangeParameter("a", 0.0, 1.0, 0.0)};
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {rangeParameter("a", 0.0, missingValue(), 1.0)};
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
}

void TestExperiment::validationAndMatrixCancellation()
{
    const SimulationLiteralValues base {{QStringLiteral("a"), 1.0}};
    ExperimentSpec spec;
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {listParameter("a", {1.0}), listParameter("a", {2.0})};
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {listParameter("a", {})};
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {listParameter("a", {std::numeric_limits<double>::infinity()})};
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {listParameter("a", {1.0})};
    spec.sampleCount = 1;
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 0;
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.sampleCount = 4;
    QVERIFY(!buildExperimentMatrix(spec, base).issues.isEmpty());
    spec.parameters = {rangeParameter("a", 0.0, 1.0)};
    const ExperimentMatrixResult immediate = buildExperimentMatrix(spec, base, []() { return true; });
    QVERIFY(immediate.cancelled);
    QVERIFY(immediate.matrix.cases.isEmpty());

    spec.mode = ExperimentMode::Independent;
    spec.sampleCount = 0;
    spec.parameters = {rangeParameter("a", 0.0, 1000.0, 0.001)};
    int checks = 0;
    const ExperimentMatrixResult stopped = buildExperimentMatrix(spec, base, [&checks]() { return ++checks > 10; });
    QVERIFY(stopped.cancelled);
    QVERIFY(stopped.matrix.cases.isEmpty());
}

void TestExperiment::monteCarloGoldenSequence()
{
    const SimulationLiteralValues base {{QStringLiteral("a"), 0.5}, {QStringLiteral("b"), 0.0}};
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 8;
    spec.designSeed = 123;
    spec.parameters = {rangeParameter("a", 0.0, 1.0), rangeParameter("b", -2.0, 2.0)};
    const ExperimentMatrixResult result = buildExperimentMatrix(spec, base);
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.matrix.designSeed, std::optional<quint32>(123));
    std::mt19937 engine(123);
    for (int index = 0; index < 8; ++index) {
        QCOMPARE(result.matrix.cases[index].value("a"), unit(engine));
        QCOMPARE(result.matrix.cases[index].value("b"), -2.0 + 4.0 * unit(engine));
    }
    const ExperimentMatrixResult repeated = buildExperimentMatrix(spec, base);
    for (int index = 0; index < 8; ++index)
        QCOMPARE(result.matrix.cases[index], repeated.matrix.cases[index]);

    spec.sampleCount = 1;
    const ExperimentMatrixResult single = buildExperimentMatrix(spec, base);
    QVERIFY(single.issues.isEmpty());
    QCOMPARE(single.matrix.cases.size(), 1);
    QVERIFY(single.matrix.cases.front().value("a") >= 0.0 && single.matrix.cases.front().value("a") < 1.0);
}

void TestExperiment::latinHypercubeGoldenSequence()
{
    const SimulationLiteralValues base {{QStringLiteral("a"), 0.0}, {QStringLiteral("b"), 0.0}};
    ExperimentSpec spec;
    spec.mode = ExperimentMode::LatinHypercube;
    spec.sampleCount = 8;
    spec.designSeed = 456;
    spec.parameters = {rangeParameter("a", 0.0, 1.0), rangeParameter("b", -2.0, 2.0)};
    const ExperimentMatrixResult result = buildExperimentMatrix(spec, base);
    QVERIFY(result.issues.isEmpty());
    std::mt19937 engine(456);
    ParameterValues expectedA;
    ParameterValues expectedB;
    for (int index = 0; index < 8; ++index)
        expectedA.push_back((index + unit(engine)) / 8.0);
    shuffle(expectedA, engine);
    for (int index = 0; index < 8; ++index)
        expectedB.push_back(-2.0 + (index + unit(engine)) * 4.0 / 8.0);
    shuffle(expectedB, engine);
    for (int index = 0; index < 8; ++index) {
        QCOMPARE(result.matrix.cases[index].value("a"), expectedA[index]);
        QCOMPARE(result.matrix.cases[index].value("b"), expectedB[index]);
    }
    for (int stratum = 0; stratum < 8; ++stratum) {
        int count = 0;
        for (const auto &values : result.matrix.cases) {
            const int actual = std::min(7, static_cast<int>(values.value("a") * 8.0));
            if (actual == stratum)
                ++count;
        }
        QCOMPARE(count, 1);
    }
}

void TestExperiment::summariesAndResultIndependence()
{
    ExperimentResult result;
    {
        Fixture fixture = makeFixture();
        ExperimentSpec spec;
        spec.parameters = {listParameter("a", {1.0, 2.0})};
        spec.targets = QStringList {QStringLiteral("stock")};
        result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
    }
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 3);
    const TargetSummary changed = result.cases[1].summaries.value("stock");
    QCOMPARE(changed.finalValue, 18.0);
    QCOMPARE(changed.averageValue, 14.0);
    QCOMPARE(changed.minimum, 10.0);
    QCOMPARE(changed.maximum, 18.0);
    QCOMPARE(changed.finalDifference, 2.0);
    QCOMPARE(changed.averageDifference, 1.0);
    QCOMPARE(result.cases[1].run->series("stock"), (QVector<double> {10.0, 14.0, 18.0}));
    QVERIFY(result.cases[1].run != result.baseline);
}

void TestExperiment::caseFailureIsolationAndBaselineFailure()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(output, "Output");
    document.setEquation(a, "1");
    document.setEquation(output, "1 / A");
    document.setSimulationSettings({0.0, 0.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    ExperimentSpec spec;
    spec.parameters = {listParameter("a", {-1.0, 0.0, 1.0})};
    spec.targets = QStringList {QStringLiteral("output")};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, spec, {{QStringLiteral("a"), 1.0}});
    QCOMPARE(result.status, SimulationRunStatus::Failed);
    QCOMPARE(result.runCount, 4);
    QCOMPARE(result.cases.size(), 3);
    QCOMPARE(result.cases[0].status, SimulationRunStatus::Completed);
    QCOMPARE(result.cases[1].status, SimulationRunStatus::Failed);
    QCOMPARE(result.cases[2].status, SimulationRunStatus::Completed);
    QVERIFY(!result.cases[1].issues.isEmpty());
    QVERIFY(result.cases[1].summaries.isEmpty());
    QVERIFY(!result.cases[2].summaries.isEmpty());

    const ExperimentResult baseline = evaluateExperiment(*compiled.plan, spec, {{QStringLiteral("a"), 0.0}});
    QCOMPARE(baseline.status, SimulationRunStatus::Failed);
    QCOMPARE(baseline.runCount, 1);
    QVERIFY(baseline.cases.isEmpty());
}

void TestExperiment::randomRunBatchSeed()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(output, "Output");
    document.setEquation(a, "2");
    document.setEquation(output, "RANDOM UNIFORM(0, 10, 0) * A");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    QVERIFY(document.setNoiseSeed(123456));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 4;
    spec.designSeed = 789;
    spec.parameters = {rangeParameter("a", 0.0, 2.0)};
    spec.targets = QStringList {QStringLiteral("output")};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, spec, {{QStringLiteral("a"), 2.0}});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 5);
    QCOMPARE(result.runSeed, quint32(123456));
    const SimulationRun expectedBase = SimulationRunner(*compiled.plan, {{QStringLiteral("a"), 2.0}}, 123456).run();
    QCOMPARE(result.baseline->series("output"), expectedBase.series("output"));
    for (const ExperimentCase &item : result.cases) {
        const SimulationRun expected = SimulationRunner(*compiled.plan, item.values, 123456).run();
        QCOMPARE(item.run->series("output"), expected.series("output"));
    }
    QCOMPARE(document.noiseSeed(), std::optional<quint32>(123456));
}

void TestExperiment::cancellationAndTargetValidation()
{
    Fixture fixture = makeFixture();
    ExperimentSpec spec;
    spec.parameters = {listParameter("a", {1.0})};
    ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Failed);
    QCOMPARE(result.runCount, 0);
    QVERIFY(!result.issues.isEmpty());

    spec.targets = QStringList {QStringLiteral("stock"), QStringLiteral("stock")};
    result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 2);
    QCOMPARE(result.cases.front().summaries.size(), 1);

    spec.targets = QStringList {QStringLiteral("missing")};
    result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Failed);
    QVERIFY(!result.issues.isEmpty());

    Document longDocument;
    const EntityId stock = longDocument.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = longDocument.createCloud(kDefaultViewId);
    const EntityId flow = longDocument.createFlow(kDefaultViewId, cloud, stock);
    const EntityId a = longDocument.createVariable(kDefaultViewId, ElementKind::Variable);
    longDocument.rename(stock, "Stock");
    longDocument.rename(a, "A");
    longDocument.setInitialEquation(stock, "0");
    longDocument.setEquation(a, "1");
    longDocument.setEquation(flow, "A");
    longDocument.setSimulationSettings({0.0, 10000000.0, 1.0, 1.0});
    const SimulationCompileResult longCompiled = compileSimulation(longDocument);
    QVERIFY(longCompiled.plan);
    spec.targets = QStringList {QStringLiteral("stock")};
    int checks = 0;
    result = evaluateExperiment(*longCompiled.plan, spec, {{QStringLiteral("a"), 1.0}},
        [&checks]() { return ++checks > 100; });
    QCOMPARE(result.status, SimulationRunStatus::Cancelled);
    QVERIFY(result.cases.isEmpty());
}

} // namespace

QTEST_GUILESS_MAIN(TestExperiment)
#include "TestExperiment.moc"
