#include <core/experiment/Experiment.h>
#include <core/experiment/Distribution.h>
#include <core/MissingValue.h>

#include <QtTest>

#include <cmath>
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
    result.values = {{QStringLiteral("a"), 1.0}, {QStringLiteral("b"), 2.0}, {QStringLiteral("stock"), 10.0}};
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

DistributionSpec inlineDistribution(DistributionKind kind, const QVector<double> &x, const QVector<double> &y)
{
    DistributionSpec result;
    result.kind = kind;
    result.parameters = {1.0, 0.0};
    result.table = DistributionTable {x, y};
    return result;
}

DistributionSpec lookupDistribution(DistributionKind kind, const QString &nameKey)
{
    DistributionSpec result;
    result.kind = kind;
    result.parameters = {1.0, 0.0};
    result.table = DistributionLookupReference {nameKey};
    return result;
}

LookupChoiceDistributionSpec fixedChoice(const QString &choiceKey)
{
    return {FixedLookupChoice {choiceKey}};
}

LookupChoiceDistributionSpec weightedChoices(const QVector<LookupChoiceWeight> &choices)
{
    return {choices};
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

ExperimentCase distributionCase(const QVector<double> &values, double finalTime = 2.0)
{
    SimulationRunData data;
    data.status = SimulationRunStatus::Completed;
    for (int index = 0; index < values.size(); ++index)
        data.times.push_back(values.size() == 1 ? finalTime : index * finalTime / (values.size() - 1));
    SimulationRunVariableData variable;
    variable.displayName = QStringLiteral("Stock");
    variable.nameKey = QStringLiteral("stock");
    variable.unit = QStringLiteral("Widget");
    variable.scalar = values;
    data.variables = {std::move(variable)};
    ExperimentCase result;
    result.status = SimulationRunStatus::Completed;
    result.run = std::make_shared<const SimulationRun>(*SimulationRun::fromData(std::move(data)));
    return result;
}

class TestExperiment : public QObject
{
    Q_OBJECT

private slots:
    void independentMatrixAndExecution();
    void runDataInitializationAcrossCases();
    void stockAndConstantFlowParameters();
    void cartesianMatrixOrder();
    void rangeEndpoints();
    void validationAndMatrixCancellation();
    void monteCarloGoldenSequence();
    void latinHypercubeGoldenSequence();
    void summariesAndResultIndependence();
    void caseFailureIsolationAndBaselineFailure();
    void zeroParameterMonteCarlo();
    void randomRunBatchSeed();
    void cancellationAndTargetValidation();
    void distributionStatistics();
    void distributionTimeUnionAndInvalidSeries();
    void parameterDistributions();
    void tableDistributions();
    void lookupChoiceDistributions();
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
    const ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 7);
    QCOMPARE(result.cases.size(), 6);
    QVERIFY(result.baseline);
    QCOMPARE(result.baseline->series("stock"), (QVector<double> {10.0, 13.0, 16.0}));
    QCOMPARE(result.cases[1].run->series("stock"), (QVector<double> {10.0, 15.0, 20.0}));
    QCOMPARE(result.cases[1].values.value("a"), 3.0);
}

void TestExperiment::runDataInitializationAcrossCases()
{
    Document document;
    const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(input, "input");
    const auto series = DataSeries::create({0.0, 1.0}, {2.0, 4.0});
    QVERIFY(series);
    QVERIFY(document.setRawSeries(input, *series));
    const EntityId factor = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(factor, "factor");
    document.setEquation(factor, "1");
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(output, "scaled");
    document.setEquation(output, "input * factor");
    const EntityId resultVariable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(resultVariable, "output");
    document.setEquation(resultVariable, "scaled");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan && compiled.dataSnapshot);
    QVERIFY(compiled.dataSnapshot->series(0) && compiled.dataSnapshot->series(1));
    QVERIFY(compiled.dataSnapshot->series(0)->isEmpty() || compiled.dataSnapshot->series(1)->isEmpty());
    QVERIFY(compiled.dataSnapshot->series(0)->size() == 2 || compiled.dataSnapshot->series(1)->size() == 2);

    ExperimentSpec spec;
    spec.targets = QStringList {QStringLiteral("output")};
    spec.parameters = {listParameter("factor", {1.0, 2.0})};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec,
        {{QStringLiteral("factor"), 1.0}});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 3);
    QVERIFY(result.baseline);
    QCOMPARE(result.baseline->series("output"), (QVector<double> {2.0, 4.0}));
    QCOMPARE(result.cases.size(), 2);
    QCOMPARE(result.cases[0].run->series("output"), (QVector<double> {2.0, 4.0}));
    QCOMPARE(result.cases[1].run->series("output"), (QVector<double> {4.0, 8.0}));
}

void TestExperiment::stockAndConstantFlowParameters()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "stock");
    document.rename(flow, "supply");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "2");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    ExperimentSpec spec;
    spec.mode = ExperimentMode::Cartesian;
    spec.parameters = {listParameter("stock", {10.0, 20.0}), listParameter("supply", {2.0, 3.0})};
    spec.targets = QStringList {QStringLiteral("stock")};
    const SimulationLiteralValues base {{QStringLiteral("stock"), 10.0}, {QStringLiteral("supply"), 2.0}};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, base);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 5);
    QCOMPARE(result.cases.size(), 4);
    const QVector<QVector<double>> expected {{10.0, 12.0, 14.0}, {10.0, 13.0, 16.0},
        {20.0, 22.0, 24.0}, {20.0, 23.0, 26.0}};
    for (int index = 0; index < expected.size(); ++index)
        QCOMPARE(result.cases[index].run->series("stock"), expected[index]);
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
    ExperimentSpec zeroParameters;
    zeroParameters.mode = ExperimentMode::MonteCarlo;
    zeroParameters.sampleCount = 4;
    zeroParameters.designSeed = 42;
    const ExperimentMatrixResult zeroMatrix = buildExperimentMatrix(zeroParameters, base);
    QVERIFY(zeroMatrix.issues.isEmpty());
    QCOMPARE(zeroMatrix.matrix.cases.size(), 4);
    for (const SimulationLiteralValues &values : zeroMatrix.matrix.cases)
        QCOMPARE(values, base);
    zeroParameters.mode = ExperimentMode::LatinHypercube;
    QVERIFY(!buildExperimentMatrix(zeroParameters, base).issues.isEmpty());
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
        result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values);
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
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {{QStringLiteral("a"), 1.0}});
    QCOMPARE(result.status, SimulationRunStatus::Failed);
    QCOMPARE(result.runCount, 4);
    QCOMPARE(result.cases.size(), 3);
    QCOMPARE(result.cases[0].status, SimulationRunStatus::Completed);
    QCOMPARE(result.cases[1].status, SimulationRunStatus::Failed);
    QCOMPARE(result.cases[2].status, SimulationRunStatus::Completed);
    QVERIFY(!result.cases[1].issues.isEmpty());
    QVERIFY(result.cases[1].summaries.isEmpty());
    QVERIFY(!result.cases[2].summaries.isEmpty());

    const ExperimentResult baseline = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {{QStringLiteral("a"), 0.0}});
    QCOMPARE(baseline.status, SimulationRunStatus::Failed);
    QCOMPARE(baseline.runCount, 1);
    QVERIFY(baseline.cases.isEmpty());

    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 4;
    spec.designSeed = 42;
    spec.parameters = {{"a", "A", DistributionSpec {DistributionKind::Fixed, {0.0}}}};
    const ExperimentResult monteCarlo = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {{QStringLiteral("a"), 1.0}});
    QCOMPARE(monteCarlo.status, SimulationRunStatus::Failed);
    QCOMPARE(monteCarlo.runCount, 4);
    QCOMPARE(monteCarlo.cases.size(), 4);
    QVERIFY(!monteCarlo.baseline);
    for (const ExperimentCase &item : monteCarlo.cases)
        QCOMPARE(item.status, SimulationRunStatus::Failed);
    const DistributionResult distribution = analyzeDistribution(monteCarlo, spec.targets);
    QVERIFY(distribution.targets.isEmpty());
    QVERIFY(!distribution.issues.isEmpty());
}

void TestExperiment::zeroParameterMonteCarlo()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(stock, "Stock");
    document.rename(flow, "Supply");
    document.rename(output, "Output");
    document.setEquation(a, "2");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "3");
    document.setEquation(output, "RANDOM UNIFORM(0, 10, 0) * A");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    QVERIFY(document.setNoiseSeed(999));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);

    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 4;
    spec.designSeed = 789;
    spec.runSeed = 123456;
    spec.targets = QStringList {QStringLiteral("output"), QStringLiteral("stock")};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 4);
    QCOMPARE(result.cases.size(), 4);
    QCOMPARE(result.runSeed, quint32(123456));
    QVERIFY(!result.baseline);
    const quint32 expectedSeeds[] {545331265, 2211535594, 4152021490, 3857419313};
    QSet<double> finalValues;
    for (int index = 0; index < result.cases.size(); ++index) {
        const ExperimentCase &item = result.cases[index];
        QCOMPARE(item.caseIndex, index);
        QCOMPARE(item.caseRunSeed, expectedSeeds[index]);
        QCOMPARE(item.values, compiled.plan->defaultLiteralValues());
        QCOMPARE(item.run->series("stock"), (QVector<double> {10.0, 13.0}));
        const SimulationRun expected = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, item.values, item.caseRunSeed).run();
        QCOMPARE(item.run->series("output"), expected.series("output"));
        finalValues.insert(item.summaries.value("output").finalValue);
    }
    QCOMPARE(finalValues.size(), 4);
    const DistributionResult distribution = analyzeDistribution(result, {QStringLiteral("output")});
    QVERIFY(distribution.issues.isEmpty());
    QCOMPARE(distribution.targets.front().finalStatistics.count, 4);
    QVERIFY(distribution.targets.front().finalStatistics.standardDeviation > 0.0);

    const ExperimentResult repeated = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {});
    QCOMPARE(repeated.runSeed, result.runSeed);
    for (int index = 0; index < result.cases.size(); ++index) {
        QCOMPARE(repeated.cases[index].caseRunSeed, result.cases[index].caseRunSeed);
        QCOMPARE(repeated.cases[index].run->series("output"), result.cases[index].run->series("output"));
    }
    QCOMPARE(document.noiseSeed(), std::optional<quint32>(999));

    document.setEquation(output, "A * Stock");
    const SimulationCompileResult deterministic = compileSimulation(document);
    QVERIFY(deterministic.plan);
    spec.runSeed.reset();
    const ExperimentResult fixed = evaluateExperiment(*deterministic.plan, *deterministic.dataSnapshot, *deterministic.dataOptions, *deterministic.lookupValues, spec, {});
    QCOMPARE(fixed.status, SimulationRunStatus::Completed);
    QCOMPARE(fixed.cases.size(), 4);
    const DistributionResult same = analyzeDistribution(fixed, {QStringLiteral("output")});
    QVERIFY(same.issues.isEmpty());
    QCOMPARE(same.targets.front().finalStatistics.standardDeviation, 0.0);
    for (const ExperimentCase &item : fixed.cases)
        QCOMPARE(item.run->series("output"), (QVector<double> {20.0, 26.0}));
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
    QVERIFY(document.setNoiseSeed(999));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 4;
    spec.designSeed = 789;
    spec.runSeed = 123456;
    spec.parameters = {rangeParameter("a", 0.0, 2.0)};
    spec.targets = QStringList {QStringLiteral("output")};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {{QStringLiteral("a"), 2.0}});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 4);
    QCOMPARE(result.runSeed, quint32(123456));
    QVERIFY(!result.baseline);
    const quint32 expectedSeeds[] {545331265, 2211535594, 4152021490, 3857419313};
    for (const ExperimentCase &item : result.cases) {
        QCOMPARE(item.caseRunSeed, expectedSeeds[item.caseIndex]);
        const SimulationRun expected = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, item.values, item.caseRunSeed).run();
        QCOMPARE(item.run->series("output"), expected.series("output"));
    }
    QCOMPARE(document.noiseSeed(), std::optional<quint32>(999));

    spec.runSeed.reset();
    const ExperimentResult automatic = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, {{QStringLiteral("a"), 2.0}});
    QCOMPARE(automatic.status, SimulationRunStatus::Completed);
    QSet<double> automaticValues;
    for (const ExperimentCase &item : automatic.cases)
        automaticValues.insert(item.summaries.value("output").finalValue);
    QVERIFY(automaticValues.size() > 1);
}

void TestExperiment::cancellationAndTargetValidation()
{
    Fixture fixture = makeFixture();
    ExperimentSpec spec;
    spec.parameters = {listParameter("a", {1.0})};
    ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Failed);
    QCOMPARE(result.runCount, 0);
    QVERIFY(!result.issues.isEmpty());

    spec.targets = QStringList {QStringLiteral("stock"), QStringLiteral("stock")};
    result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 2);
    QCOMPARE(result.cases.front().summaries.size(), 1);

    spec.targets = QStringList {QStringLiteral("missing")};
    result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values);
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
    result = evaluateExperiment(*longCompiled.plan, *longCompiled.dataSnapshot, *longCompiled.dataOptions, *longCompiled.lookupValues, spec, {{QStringLiteral("a"), 1.0}, {QStringLiteral("stock"), 0.0}},
        [&checks]() { return ++checks > 100; });
    QCOMPARE(result.status, SimulationRunStatus::Cancelled);
    QVERIFY(result.cases.isEmpty());
}

void TestExperiment::distributionStatistics()
{
    ExperimentResult experiment;
    experiment.cases = {distributionCase({1.0, 2.0, 4.0}), distributionCase({2.0, 3.0, 5.0}),
        distributionCase({3.0, 4.0, 6.0}), distributionCase({4.0, 5.0, 7.0})};
    const DistributionResult result = analyzeDistribution(experiment, {QStringLiteral("stock")});
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.targets.size(), 1);
    const TargetDistribution &target = result.targets.front();
    QCOMPARE(target.displayName, QStringLiteral("Stock"));
    QCOMPARE(target.unit, QStringLiteral("Widget"));
    QCOMPARE(target.finalValues, (QVector<double> {4.0, 5.0, 6.0, 7.0}));
    QCOMPARE(target.finalStatistics.count, 4);
    QCOMPARE(target.finalStatistics.mean, 5.5);
    QCOMPARE(target.finalStatistics.standardDeviation, std::sqrt(5.0 / 3.0));
    QCOMPARE(target.finalStatistics.standardError, std::sqrt(5.0 / 3.0) / 2.0);
    QCOMPARE(target.finalStatistics.minimum, 4.0);
    QCOMPARE(target.finalStatistics.p05, 4.15);
    QCOMPARE(target.finalStatistics.p25, 4.75);
    QCOMPARE(target.finalStatistics.p50, 5.5);
    QCOMPARE(target.finalStatistics.p75, 6.25);
    QCOMPARE(target.finalStatistics.p95, 6.85);
    QCOMPARE(target.finalStatistics.maximum, 7.0);
    QCOMPARE(target.timePoints.size(), 3);
    for (int index = 0; index < 3; ++index) {
        QCOMPARE(target.timePoints[index].time, static_cast<double>(index));
        QCOMPARE(target.timePoints[index].count, 4);
        QCOMPARE(target.timePoints[index].mean, 2.5 + index * (index + 1) / 2.0);
        QCOMPARE(target.timePoints[index].p50, 2.5 + index * (index + 1) / 2.0);
    }

    ExperimentResult single;
    single.cases = {distributionCase({7.0})};
    const DistributionResult singleResult = analyzeDistribution(single, {QStringLiteral("stock")});
    QVERIFY(singleResult.issues.isEmpty());
    const DistributionStatistics &stats = singleResult.targets.front().finalStatistics;
    QCOMPARE(stats.count, 1);
    QCOMPARE(stats.mean, 7.0);
    QCOMPARE(stats.standardDeviation, 0.0);
    QCOMPARE(stats.standardError, 0.0);
    QCOMPARE(stats.p05, 7.0);
    QCOMPARE(stats.p50, 7.0);
    QCOMPARE(stats.p95, 7.0);
}

void TestExperiment::distributionTimeUnionAndInvalidSeries()
{
    ExperimentResult experiment;
    experiment.cases = {distributionCase({1.0, 2.0, 3.0}), distributionCase({5.0, 6.0}, 1.0)};
    DistributionResult result = analyzeDistribution(experiment, {QStringLiteral("stock")});
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.targets.size(), 1);
    const TargetDistribution &target = result.targets.front();
    QCOMPARE(target.finalStatistics.count, 2);
    QCOMPARE(target.finalStatistics.mean, 4.5);
    QCOMPARE(target.timePoints.size(), 3);
    QCOMPARE(target.timePoints[0].count, 2);
    QCOMPARE(target.timePoints[1].count, 2);
    QCOMPARE(target.timePoints[2].count, 1);
    QCOMPARE(target.timePoints[2].mean, 3.0);

    experiment.cases.push_back(distributionCase({7.0, missingValue()}));
    result = analyzeDistribution(experiment, {QStringLiteral("stock")});
    QVERIFY(result.targets.isEmpty());
    QCOMPARE(result.issues.size(), 1);
    QCOMPARE(result.issues.front().code, QStringLiteral("invalid-distribution-series"));

    result = analyzeDistribution(experiment, {QStringLiteral("missing")});
    QVERIFY(result.targets.isEmpty());
    QCOMPARE(result.issues.size(), 1);
    QCOMPARE(result.issues.front().code, QStringLiteral("missing-distribution-target"));
}

void TestExperiment::parameterDistributions()
{
    const QVector<DistributionSpec> valid {
        {DistributionKind::Fixed, {2.0}},
        {DistributionKind::Uniform, {0.0, 2.0}},
        {DistributionKind::Normal, {1.0, 0.0}},
        {DistributionKind::Lognormal, {2.0, 0.0}},
        {DistributionKind::Exponential, {2.0, 0.0}},
        {DistributionKind::Gamma, {2.0, 1.0, 0.0}},
        {DistributionKind::Weibull, {2.0, 1.0, 0.0}},
        {DistributionKind::Beta, {2.0, 3.0, 1.0, 0.0}},
        {DistributionKind::Triangular, {0.0, 1.0, 2.0}},
        {DistributionKind::Pareto, {1.0, 2.0}},
        {DistributionKind::BoundedPowerLaw, {1.0, 10.0, 1.0}},
        {DistributionKind::Binomial, {0.5, 4.0, 1.0, 0.0}},
        {DistributionKind::NegativeBinomial, {0.5, 2.0, 1.0}},
        {DistributionKind::Poisson, {2.0, 1.0, 0.0}},
        inlineDistribution(DistributionKind::PiecewisePdf, {0.0, 1.0, 2.0}, {0.0, 1.0, 0.0})
    };
    std::mt19937 engine(42);
    for (const DistributionSpec &spec : valid) {
        QVERIFY2(validateDistributionSpec(spec).isEmpty(), qPrintable(validateDistributionSpec(spec)));
        const std::optional<double> sample = sampleDistribution(spec, engine);
        QVERIFY2(sample && std::isfinite(*sample), qPrintable(QString::number(static_cast<int>(spec.kind))));
    }
    const DistributionSpec normal {DistributionKind::Normal, {1.0, 0.0}};
    QCOMPARE(sampleDistribution(normal, engine).value_or(0.0), 1.0);
    const DistributionSpec pareto {DistributionKind::Pareto, {1.0, 2.0}};
    QVERIFY(sampleDistribution(pareto, engine).value_or(0.0) >= 1.0);
    const DistributionSpec power {DistributionKind::BoundedPowerLaw, {1.0, 10.0, 1.0}};
    const double powerValue = sampleDistribution(power, engine).value_or(0.0);
    QVERIFY(powerValue >= 1.0 && powerValue <= 10.0);

    ExperimentSpec experiment;
    experiment.mode = ExperimentMode::MonteCarlo;
    experiment.sampleCount = 8;
    experiment.designSeed = 42;
    experiment.parameters = {{"normal", "Normal", normal}, {"pareto", "Pareto", pareto}};
    const ExperimentMatrixResult matrix = buildExperimentMatrix(experiment, {{"normal", 0.0}, {"pareto", 0.0}});
    QVERIFY(matrix.issues.isEmpty());
    QCOMPARE(matrix.matrix.cases.size(), 8);
    for (const auto &values : matrix.matrix.cases) {
        QCOMPARE(values.value("normal"), 1.0);
        QVERIFY(values.value("pareto") >= 1.0);
    }

    const DistributionSpec invalid {DistributionKind::Normal, {0.0, -1.0}};
    QVERIFY(!validateDistributionSpec(invalid).isEmpty());
    experiment.parameters = {{"normal", "Normal", invalid}};
    const ExperimentMatrixResult rejected = buildExperimentMatrix(experiment, {{"normal", 0.0}});
    QVERIFY(!rejected.issues.isEmpty());
    experiment.mode = ExperimentMode::LatinHypercube;
    experiment.parameters = {{"normal", "Normal", normal}};
    const ExperimentMatrixResult lhs = buildExperimentMatrix(experiment, {{"normal", 0.0}});
    QVERIFY(!lhs.issues.isEmpty());
}

void TestExperiment::tableDistributions()
{
    DistributionSpec frequency = inlineDistribution(DistributionKind::FrequencyTable,
        {-1.0, 2.0, 5.0}, {1.0, 0.0, 3.0});
    frequency.parameters = {2.0, 1.0};
    std::mt19937 engine(7);
    std::mt19937 expectedEngine(7);
    for (int index = 0; index < 32; ++index) {
        const double expected = unit(expectedEngine) <= 0.25 ? -1.0 : 11.0;
        QCOMPARE(sampleDistribution(frequency, engine).value_or(0.0), expected);
    }

    DistributionSpec ecdf = inlineDistribution(DistributionKind::Ecdf,
        {1.0, 2.0, 4.0}, {0.2, 0.5, 1.0});
    engine.seed(11);
    expectedEngine.seed(11);
    for (int index = 0; index < 32; ++index) {
        const double value = unit(expectedEngine);
        const double expected = value <= 0.2 ? 1.0 : value <= 0.5 ? 2.0 : 4.0;
        QCOMPARE(sampleDistribution(ecdf, engine).value_or(0.0), expected);
    }

    const DistributionSpec pdf = inlineDistribution(DistributionKind::PiecewisePdf, {0.0, 1.0}, {1.0, 1.0});
    engine.seed(19);
    std::uniform_real_distribution<double> uniform(0.0, 1.0);
    const double expectedPdf = uniform(engine);
    engine.seed(19);
    const double actualPdf = sampleDistribution(pdf, engine).value_or(-1.0);
    QVERIFY(std::abs(actualPdf - expectedPdf) < 1e-12);

    const DistributionTableValues tables {{QStringLiteral("curve"), DistributionTable {{1.0, 2.0, 4.0}, {0.2, 0.5, 1.0}}}};
    const DistributionSpec reference = lookupDistribution(DistributionKind::Ecdf, QStringLiteral("curve"));
    engine.seed(23);
    expectedEngine.seed(23);
    for (int index = 0; index < 16; ++index)
        QCOMPARE(sampleDistribution(reference, engine, tables), sampleDistribution(ecdf, expectedEngine));
    QVERIFY(!validateDistributionSpec(reference).isEmpty());
    QVERIFY(validateDistributionSpec(reference, tables).isEmpty());
    QVERIFY(!sampleDistribution(reference, engine).has_value());

    QVector<DistributionSpec> invalid {
        inlineDistribution(DistributionKind::FrequencyTable, {1.0}, {0.0}),
        inlineDistribution(DistributionKind::FrequencyTable, {1.0}, {-1.0}),
        inlineDistribution(DistributionKind::FrequencyTable, {1.0, 1.0}, {0.5, 0.5}),
        inlineDistribution(DistributionKind::Ecdf, {1.0, 2.0}, {0.5, 0.9}),
        inlineDistribution(DistributionKind::Ecdf, {1.0, 2.0}, {0.5, 0.5}),
        inlineDistribution(DistributionKind::PiecewisePdf, {0.0, 1.0}, {0.0, 0.0}),
        inlineDistribution(DistributionKind::PiecewisePdf, {0.0, 1.0}, {-1.0, 1.0}),
        lookupDistribution(DistributionKind::FrequencyTable, QStringLiteral("missing"))
    };
    DistributionSpec missingTable;
    missingTable.kind = DistributionKind::FrequencyTable;
    missingTable.parameters = {1.0, 0.0};
    invalid.push_back(missingTable);
    for (const DistributionSpec &spec : invalid)
        QVERIFY(!validateDistributionSpec(spec, tables).isEmpty());

    ExperimentSpec experiment;
    experiment.mode = ExperimentMode::MonteCarlo;
    experiment.sampleCount = 64;
    experiment.designSeed = 42;
    experiment.distributionTables = tables;
    experiment.parameters = {{"frequency", "Frequency", frequency}, {"ecdf", "ECDF", reference}};
    const ExperimentMatrixResult matrix = buildExperimentMatrix(experiment, {{"frequency", 0.0}, {"ecdf", 0.0}});
    QVERIFY(matrix.issues.isEmpty());
    QCOMPARE(matrix.matrix.cases.size(), 64);
    for (const SimulationLiteralValues &values : matrix.matrix.cases) {
        QVERIFY(values.value("frequency") == -1.0 || values.value("frequency") == 11.0);
        QVERIFY(values.value("ecdf") == 1.0 || values.value("ecdf") == 2.0 || values.value("ecdf") == 4.0);
    }
    const ExperimentMatrixResult repeated = buildExperimentMatrix(experiment, {{"frequency", 0.0}, {"ecdf", 0.0}});
    QCOMPARE(matrix.matrix.cases, repeated.matrix.cases);
}

void TestExperiment::lookupChoiceDistributions()
{
    const auto low = LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 2.0}, {3.0, 3.0}, LookupKind::Continuous);
    QVERIFY(low && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("low"), QStringLiteral("Low"), *low),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("low"));
    QVERIFY(alternatives);

    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 32;
    spec.designSeed = 123;
    spec.parameters = {{"rate", "Rate", DistributionSpec {DistributionKind::Fixed, {1.0}}}};
    spec.lookupParameters = {{"scale", "Scale", weightedChoices({{QStringLiteral("low"), 1.0}, {QStringLiteral("high"), 1.0}})}};
    spec.lookupAlternatives.insert(QStringLiteral("scale"), *alternatives);
    const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, {{"rate", 1.0}});
    QVERIFY(matrix.issues.isEmpty());
    QCOMPARE(matrix.matrix.cases.size(), 32);
    std::mt19937 engine(123);
    for (int index = 0; index < 32; ++index) {
        const bool expectLow = unit(engine) < 0.5;
        const auto &input = matrix.matrix.cases[index];
        QCOMPARE(input.literalValues.value("rate"), 1.0);
        QCOMPARE(input.lookupChoices.size(), 1);
        QCOMPARE(input.lookupChoices.front().lookupNameKey, QStringLiteral("scale"));
        QCOMPARE(input.lookupChoices.front().lookupDisplayName, QStringLiteral("Scale"));
        const QString expectedChoice = expectLow ? QStringLiteral("low") : QStringLiteral("high");
        const QString expectedDisplay = expectLow ? QStringLiteral("Low") : QStringLiteral("High");
        QCOMPARE(input.lookupChoices.front().choiceKey, expectedChoice);
        QCOMPARE(input.lookupChoices.front().choiceDisplayName, expectedDisplay);
    }

    spec.lookupParameters = {{"scale", "Scale", fixedChoice(QStringLiteral("missing"))}};
    QVERIFY(!buildExperimentMatrix(spec, {{"rate", 1.0}}).issues.isEmpty());
    spec.lookupParameters = {{"scale", "Scale", weightedChoices({{QStringLiteral("low"), 0.0}, {QStringLiteral("high"), 0.0}})}};
    QVERIFY(!buildExperimentMatrix(spec, {{"rate", 1.0}}).issues.isEmpty());
    spec.lookupParameters = {{"scale", "Scale", weightedChoices({{QStringLiteral("low"), 1.0}})}};
    QVERIFY(!buildExperimentMatrix(spec, {{"rate", 1.0}}).issues.isEmpty());
    spec.lookupParameters = {{"scale", "Scale", weightedChoices({{QStringLiteral("low"), -1.0}, {QStringLiteral("high"), 2.0}})}};
    QVERIFY(!buildExperimentMatrix(spec, {{"rate", 1.0}}).issues.isEmpty());

    Document document;
    const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(input, "input");
    const auto series = DataSeries::create({0.0, 1.0}, {2.0, 4.0});
    QVERIFY(series && document.setRawSeries(input, *series));
    const EntityId scale = document.createLookup(kDefaultViewId);
    document.rename(scale, "Scale");
    QVERIFY(document.setLookupAlternatives(scale, *alternatives));
    QVERIFY(document.setModelParameter(scale, true));
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(rate, "rate");
    document.setEquation(rate, "1");
    const EntityId derived = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(derived, "scaled");
    document.setEquation(derived, "\"Scale\"(input) * input");
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "output");
    document.setEquation(output, "scaled + rate");
    const EntityId direct = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(direct, "direct");
    document.setEquation(direct, "\"Scale\"(TIME) * 10");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);

    spec.sampleCount = 24;
    spec.runSeed = 42;
    spec.targets = QStringList {QStringLiteral("output"), QStringLiteral("direct")};
    spec.parameters = {{"rate", "Rate", lookupDistribution(DistributionKind::PiecewisePdf, QStringLiteral("scale"))}};
    spec.distributionTables = distributionTableValues(document);
    spec.lookupParameters = {{"scale", "Scale", weightedChoices({{QStringLiteral("low"), 1.0}, {QStringLiteral("high"), 1.0}})}};
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions,
        *compiled.lookupValues, spec, {{"rate", 1.0}});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.cases.size(), 24);
    QSet<QString> observed;
    for (const ExperimentCase &item : result.cases) {
        QCOMPARE(item.status, SimulationRunStatus::Completed);
        QCOMPARE(item.lookupChoices.size(), 1);
        const QString choice = item.lookupChoices.front().choiceKey;
        observed.insert(choice);
        QCOMPARE(item.run->lookupChoices(), item.lookupChoices);
        const double factor = choice == QStringLiteral("low") ? 1.0 : 3.0;
        QCOMPARE(item.run->series("output"), (QVector<double> {2.0 * factor + item.values.value("rate"),
            4.0 * factor + item.values.value("rate")}));
        QCOMPARE(item.run->series("direct"), (QVector<double> {10.0 * factor, 10.0 * factor}));
        QVERIFY(item.values.value("rate") >= 0.0 && item.values.value("rate") <= (choice == QStringLiteral("low") ? 1.0 : 2.0));
    }
    QCOMPARE(observed, (QSet<QString> {QStringLiteral("low"), QStringLiteral("high")}));
}

} // namespace

QTEST_GUILESS_MAIN(TestExperiment)
#include "TestExperiment.moc"
