#include <core/sensitivity/Sensitivity.h>
#include <io/MdlFile.h>

#include <QtTest>

#include <cmath>
#include <numeric>
#include <optional>

using namespace qds::core;

namespace {

class TestSensitivity : public QObject
{
    Q_OBJECT

private slots:
    void perturbationAndRanking();
    void dataSnapshotSharedAcrossPerturbations();
    void negativeAndZeroLiterals();
    void emptyCancellationAndFailures();
    void rejectsArrayAndMissingTargets();
    void targetFailureIsolation();
    void commonRandomBatchSeed();
    void analyticDynamicMetrics();
    void teacupReferenceMetrics();
    void vensimReferenceMetrics();
    void externalStockAndFlowParameters();
    void lookupChoiceScenarios();
};

struct Fixture {
    Document document;
    EntityId stock = 0;
    EntityId flow = 0;
    EntityId output = 0;
    EntityId rate = 0;
    EntityId unused = 0;
    EntityId zero = 0;
    SimulationCompileResult compiled;
    SimulationLiteralValues values;
    SensitivityRanges ranges;
};

Fixture createFixture()
{
    Fixture fixture;
    fixture.stock = fixture.document.createVariable(kDefaultViewId, ElementKind::Stock);
    fixture.document.rename(fixture.stock, "Stock");
    fixture.document.setInitialEquation(fixture.stock, "10");
    const EntityId cloud = fixture.document.createCloud(kDefaultViewId);
    fixture.flow = fixture.document.createFlow(kDefaultViewId, cloud, fixture.stock);
    fixture.output = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
    fixture.document.rename(fixture.output, "Output");
    fixture.rate = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
    fixture.document.rename(fixture.rate, "Rate");
    fixture.unused = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
    fixture.document.rename(fixture.unused, "Unused");
    fixture.zero = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
    fixture.document.rename(fixture.zero, "Zero");
    fixture.document.setEquation(fixture.flow, "Rate");
    fixture.document.setEquation(fixture.output, "Stock * Rate + Zero * 0");
    fixture.document.setEquation(fixture.rate, "2");
    fixture.document.setEquation(fixture.unused, "3");
    fixture.document.setEquation(fixture.zero, "0");
    fixture.document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    fixture.values = {{QStringLiteral("stock"), 10.0}, {QStringLiteral("rate"), 2.0},
        {QStringLiteral("unused"), 3.0}, {QStringLiteral("zero"), 0.0}};
    fixture.ranges.insert(QStringLiteral("rate"), SimulationRange {0.0, 2.1, 0.1});
    fixture.compiled = compileSimulation(fixture.document);
    return fixture;
}

double deviation(const SimulationRun &run, const SimulationRun &base, const QString &target)
{
    const QVector<double> values = run.series(target);
    const QVector<double> reference = base.series(target);
    double total = 0.0;
    for (int index = 0; index < values.size(); ++index)
        total += std::abs(values[index] - reference[index]);
    return total / values.size();
}

const SensitivityBar &barFor(const SensitivityResult &result, const QString &nameKey)
{
    const auto found = std::find_if(result.bars().begin(), result.bars().end(), [&nameKey](const SensitivityBar &bar) {
        return bar.nameKey == nameKey;
    });
    return *found;
}

void compareMetric(const SensitivityBar &bar, SensitivityMetric metric, double lower, double upper)
{
    const auto check = [metric](double actual, double expected, bool lowerInput) {
        const double tolerance = expected == 0.0 ? 1.0e-9 : qMax(1.0e-12, std::abs(expected) * 1.0e-4);
        QVERIFY2(std::abs(actual - expected) <= tolerance,
            qPrintable(QStringLiteral("metric=%1 lower=%2 actual=%3 expected=%4 tolerance=%5")
                .arg(static_cast<int>(metric)).arg(lowerInput).arg(actual, 0, 'g', 17)
                .arg(expected, 0, 'g', 17).arg(tolerance, 0, 'g', 17)));
    };
    check(bar.lowerValue(metric), lower, true);
    check(bar.upperValue(metric), upper, false);
}

QVector<double> metricReference(const QVector<double> &values, const QVector<double> &base)
{
    const double baseMean = std::accumulate(base.begin(), base.end(), 0.0) / base.size();
    const double valueMean = std::accumulate(values.begin(), values.end(), 0.0) / values.size();
    double baseVariance = 0.0;
    double valueVariance = 0.0;
    double absolute = 0.0;
    double squares = 0.0;
    for (int index = 0; index < values.size(); ++index) {
        baseVariance += (base[index] - baseMean) * (base[index] - baseMean);
        valueVariance += (values[index] - valueMean) * (values[index] - valueMean);
        absolute += std::abs(values[index] - base[index]);
        squares += (values[index] - base[index]) * (values[index] - base[index]);
    }
    return {absolute / values.size(), squares, valueVariance / values.size() - baseVariance / base.size(),
        (valueMean - baseMean) / std::abs(baseMean) * 100.0,
        (values.back() - base.back()) / std::abs(base.back()) * 100.0};
}

QVector<double> coolingSeries(double characteristicTime, int kind)
{
    QVector<double> result;
    for (int index = 0; index <= 240; ++index) {
        const double time = index * 0.125;
        const double temperature = 70.0 + 110.0 * std::exp(-time / characteristicTime);
        if (kind == 1)
            result.push_back(110.0 / characteristicTime * std::exp(-time / characteristicTime));
        else if (kind == 2)
            result.push_back(temperature * 2.0);
        else
            result.push_back(temperature);
    }
    return result;
}

} // namespace

void TestSensitivity::perturbationAndRanking()
{
    Fixture fixture = createFixture();
    QVERIFY(fixture.compiled.plan);
    const SimulationRun base = SimulationRunner(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, fixture.values).run();
    const SensitivityResult result = evaluateSensitivity(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, {QStringLiteral("output")},
        fixture.values, fixture.ranges);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 7);
    QCOMPARE(result.bars().size(), 3);
    QCOMPARE(result.bars().front().nameKey, QStringLiteral("rate"));
    QCOMPARE(result.bars().back().nameKey, QStringLiteral("zero"));

    const SensitivityBar &rate = barFor(result, QStringLiteral("rate"));
    QCOMPARE(rate.lowerInput, 1.8);
    QCOMPARE(rate.upperInput, 2.1);
    SimulationLiteralValues lowerValues = fixture.values;
    lowerValues[QStringLiteral("rate")] = rate.lowerInput;
    SimulationLiteralValues upperValues = fixture.values;
    upperValues[QStringLiteral("rate")] = rate.upperInput;
    const SimulationRun lower = SimulationRunner(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, lowerValues).run();
    const SimulationRun upper = SimulationRunner(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, upperValues).run();
    QCOMPARE(rate.lowerValue(SensitivityMetric::MeanAbsoluteDifference), deviation(lower, base, "output"));
    QCOMPARE(rate.upperValue(SensitivityMetric::MeanAbsoluteDifference), deviation(upper, base, "output"));
    QCOMPARE(rate.score, (rate.lowerValue(SensitivityMetric::MeanAbsoluteDifference) + rate.upperValue(SensitivityMetric::MeanAbsoluteDifference)) / 2.0);
    QVERIFY(rate.score > 0.0);
    QCOMPARE(barFor(result, QStringLiteral("unused")).score, 0.0);
    QCOMPARE(barFor(result, QStringLiteral("zero")).score, 0.0);

    const SensitivityResult multiple = evaluateSensitivity(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues,
        {QStringLiteral("output"), QStringLiteral("stock"), QStringLiteral("flow1"), QStringLiteral("output")}, fixture.values, fixture.ranges);
    QCOMPARE(multiple.status, SimulationRunStatus::Completed);
    QCOMPARE(multiple.runCount, 7);
    QCOMPARE(multiple.targets.size(), 3);
    for (const SensitivityTargetResult &target : multiple.targets)
        QCOMPARE(target.status, SimulationRunStatus::Completed);
}

void TestSensitivity::dataSnapshotSharedAcrossPerturbations()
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
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "output");
    document.setEquation(output, "input * factor");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan && compiled.dataSnapshot);

    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues,
        {QStringLiteral("output")}, {{QStringLiteral("factor"), 1.0}}, {});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 3);
    QCOMPARE(result.bars().size(), 1);
    compareMetric(result.bars().front(), SensitivityMetric::MeanAbsoluteDifference, 0.3, 0.3);
    compareMetric(result.bars().front(), SensitivityMetric::FinalValue, -10.0, 10.0);
}

void TestSensitivity::negativeAndZeroLiterals()
{
    Document document;
    const EntityId negative = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(negative, "Negative");
    document.setEquation(negative, "-2");
    document.setSimulationSettings({0.0, 0.0, 1.0, 1.0});
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("negative")}, {{QStringLiteral("negative"), -2.0}}, {});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.bars().size(), 1);
    QCOMPARE(result.bars().front().lowerInput, -1.8);
    QCOMPARE(result.bars().front().upperInput, -2.2);
    QCOMPARE(result.bars().front().lowerValue(SensitivityMetric::MeanAbsoluteDifference), 0.2);
    QCOMPARE(result.bars().front().upperValue(SensitivityMetric::MeanAbsoluteDifference), 0.2);
    QCOMPARE(result.bars().front().score, 0.2);

    document.setEquation(negative, "0");
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "Output");
    document.setEquation(output, "Negative + 1");
    compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult zero = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("output")}, {{QStringLiteral("negative"), 0.0}}, {});
    QCOMPARE(zero.bars().front().lowerInput, -0.1);
    QCOMPARE(zero.bars().front().upperInput, 0.1);
    QCOMPARE(zero.bars().front().score, 0.1);
}

void TestSensitivity::emptyCancellationAndFailures()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.setInitialEquation(stock, "1");
    document.setSimulationSettings({0.0, 0.0, 1.0, 1.0});
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult empty = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("stock1")}, {}, {});
    QCOMPARE(empty.status, SimulationRunStatus::Completed);
    QCOMPARE(empty.runCount, 1);
    QVERIFY(empty.bars().isEmpty());

    const SensitivityResult cancelled = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("stock1")}, {}, {}, []() { return true; });
    QCOMPARE(cancelled.status, SimulationRunStatus::Cancelled);
    QCOMPARE(cancelled.runCount, 0);
    QVERIFY(cancelled.bars().isEmpty());

    Fixture fixture = createFixture();
    const SensitivityResult missing = evaluateSensitivity(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, {QStringLiteral("output")},
        {{QStringLiteral("stock"), 10.0}}, fixture.ranges);
    QCOMPARE(missing.status, SimulationRunStatus::Failed);
    QVERIFY(missing.bars().isEmpty());
    QVERIFY(!missing.issues.isEmpty());
}

void TestSensitivity::rejectsArrayAndMissingTargets()
{
    Document document;
    document.defineDimension("N", 2);
    const EntityId array = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setDimensions(array, {"N"});
    document.setEquation(array, "1");
    document.setSimulationSettings({0.0, 0.0, 1.0, 1.0});
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult arrayResult = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("variable1")}, {}, {});
    QCOMPARE(arrayResult.status, SimulationRunStatus::Failed);
    QVERIFY(arrayResult.bars().isEmpty());
    QCOMPARE(arrayResult.issues.front().code, QStringLiteral("unsupported-sensitivity-target"));

    const EntityId missing = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(missing, "INITIAL(:NA:)");
    compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult missingResult = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("variable2")}, {}, {});
    QCOMPARE(missingResult.status, SimulationRunStatus::Failed);
    QCOMPARE(missingResult.issues.front().code, QStringLiteral("non-finite-sensitivity-value"));
    QVERIFY(missingResult.bars().isEmpty());
}

void TestSensitivity::targetFailureIsolation()
{
    Document document;
    const EntityId literal = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId good = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId bad = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(literal, "Rate");
    document.rename(good, "Good");
    document.rename(bad, "Bad");
    document.setEquation(literal, "2");
    document.setEquation(good, "Rate");
    document.setEquation(bad, "INITIAL(:NA:)");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("bad"), QStringLiteral("good")}, {{QStringLiteral("rate"), 2.0}}, {});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 3);
    QCOMPARE(result.targets.size(), 2);
    QCOMPARE(result.targets[0].targetNameKey, QStringLiteral("bad"));
    QCOMPARE(result.targets[0].status, SimulationRunStatus::Failed);
    QCOMPARE(result.targets[0].issues.front().code, QStringLiteral("non-finite-sensitivity-value"));
    QVERIFY(result.targets[0].bars.isEmpty());
    QCOMPARE(result.targets[1].targetNameKey, QStringLiteral("good"));
    QCOMPARE(result.targets[1].status, SimulationRunStatus::Completed);
    QCOMPARE(result.targets[1].bars.size(), 1);
    QCOMPARE(result.issues.size(), 1);
}

void TestSensitivity::commonRandomBatchSeed()
{
    Document document;
    const EntityId literal = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(literal, "Rate");
    document.rename(output, "Output");
    document.setEquation(literal, "2");
    document.setEquation(output, "RANDOM UNIFORM(0, 10, 0) * Rate");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    QVERIFY(document.setNoiseSeed(123456));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationLiteralValues values {{QStringLiteral("rate"), 2.0}};
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("output")}, values, {});
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 3);
    const SimulationRun base = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, values, 123456).run();
    SimulationLiteralValues lowerValues = values;
    lowerValues[QStringLiteral("rate")] = 1.8;
    SimulationLiteralValues upperValues = values;
    upperValues[QStringLiteral("rate")] = 2.2;
    const SimulationRun lower = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, lowerValues, 123456).run();
    const SimulationRun upper = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, upperValues, 123456).run();
    const QVector<double> lowerExpected = metricReference(lower.series("output"), base.series("output"));
    const QVector<double> upperExpected = metricReference(upper.series("output"), base.series("output"));
    for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric)
        compareMetric(result.bars().front(), static_cast<SensitivityMetric>(metric), lowerExpected[metric], upperExpected[metric]);
    QCOMPARE(document.noiseSeed(), std::optional<quint32>(123456));
}

void TestSensitivity::analyticDynamicMetrics()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY(qds::io::MdlFile::importFile(QStringLiteral(QDS_TEACUP_MDL_PATH), document, &error, &warnings));
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "Output");
    document.setEquation(output, "Teacup Temperature * 2");
    document.setSimulationSettings({0.0, 30.0, 0.125, 0.125, IntegrationMethod::RungeKutta4});
    const ModelElement *characteristic = document.findByName("Characteristic Time");
    const EntityId stock = document.findByName("Teacup Temperature")->id();
    const EntityId flow = document.findByName("Heat Loss to Room")->id();
    const SimulationLiteralValues values {{characteristic->nameKey(), 10.0},
        {document.findByName("Room Temperature")->nameKey(), 70.0},
        {document.findByName("Teacup Temperature")->nameKey(), 180.0}};
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);

    for (const auto &entry : QVector<std::pair<EntityId, int>> {{stock, 0}, {flow, 1}, {output, 2}}) {
        const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {static_cast<const ModelElement *>(document.find(entry.first))->nameKey()}, values, {});
        QVERIFY2(result.status == SimulationRunStatus::Completed,
            qPrintable(result.issues.isEmpty() ? QStringLiteral("No issue") : result.issues.front().message));
        const SensitivityBar &bar = barFor(result, characteristic->nameKey());
        const QVector<double> base = coolingSeries(10.0, entry.second);
        const QVector<double> lower = coolingSeries(9.0, entry.second);
        const QVector<double> upper = coolingSeries(11.0, entry.second);
        QVERIFY(std::abs(base.front() - base.back()) > 1.0);
        const QVector<double> lowerExpected = metricReference(lower, base);
        const QVector<double> upperExpected = metricReference(upper, base);
        for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric)
            compareMetric(bar, static_cast<SensitivityMetric>(metric), lowerExpected[metric], upperExpected[metric]);
    }
}

void TestSensitivity::teacupReferenceMetrics()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY(qds::io::MdlFile::importFile(QStringLiteral(QDS_TEACUP_MDL_PATH), document, &error, &warnings));
    document.setSimulationSettings({0.0, 30.0, 0.125, 0.125, IntegrationMethod::Euler});
    const ModelElement *room = document.findByName("Room Temperature");
    const EntityId stock = document.findByName("Teacup Temperature")->id();
    const SimulationLiteralValues values {{document.findByName("Characteristic Time")->nameKey(), 10.0},
        {room->nameKey(), 70.0}, {document.findByName("Teacup Temperature")->nameKey(), 180.0}};
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("teacup_temperature")}, values, {});
    QVERIFY(result.status == SimulationRunStatus::Completed);
    const SensitivityBar &bar = barFor(result, room->nameKey());
    const double expected[5][2] {
        {4.78845, 4.78845}, {6314.97, 6314.97}, {106.169, -99.621},
        {-4.57119, 4.57119}, {-8.83331, 8.83331}
    };
    for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric)
        compareMetric(bar, static_cast<SensitivityMetric>(metric), expected[metric][0], expected[metric][1]);

    const ModelElement *characteristic = document.findByName("Characteristic Time");
    const SensitivityResult characteristicResult = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("teacup_temperature")}, values, {});
    QVERIFY(characteristicResult.status == SimulationRunStatus::Completed);
    const SensitivityBar &characteristicBar = barFor(characteristicResult, characteristic->nameKey());
    const double characteristicExpected[5][2] {
        {3.01923, 2.85639}, {2443.22, 2148.42}, {2.47115, -10.17},
        {-2.88224, 2.72678}, {-2.04379, 2.26638}
    };
    for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric)
        compareMetric(characteristicBar, static_cast<SensitivityMetric>(metric),
            characteristicExpected[metric][0], characteristicExpected[metric][1]);
}

void TestSensitivity::vensimReferenceMetrics()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(qds::io::MdlFile::importFile(QStringLiteral(QDS_WFINV_MDL_PATH), document, &error, &warnings),
        qPrintable(error));
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    SimulationLiteralValues values;
    for (const ModelElement &element : document.model().elements()) {
        const auto value = document.scalarLiteralTargetValue(element.id());
        if (!value)
            continue;
        values.insert(element.nameKey(), *value);
    }
    struct ReferenceCase {
        const char *target;
        const char *literal;
        QVector<double> expected[5];
    };
    const QVector<ReferenceCase> cases {
        {"Inventory", "time to adjust workforce",
            {{11.1832, 11.0941}, {16557.6, 16370.6}, {-702.374, 776.743},
                {6.07258, -6.02419}, {10.0, -10.0}}},
        {"Workforce", "productivity",
            {{15.4015, 12.6013}, {24469.1, 16380.2}, {96.1634, -71.15},
                {11.1111, -9.09091}, {11.1111, -9.09091}}},
        {"Workforce", "time to adjust workforce",
            {{0.148515, 0.148515}, {25.0242, 21.9845}, {-0.18414, 0.176191},
                {0.107143, -0.107143}, {0.0, 0.0}}},
        {"Production", "time to adjust workforce",
            {{0.148515, 0.148515}, {25.0242, 21.9845}, {-0.18414, 0.176191},
                {0.107143, -0.107143}, {2.66454e-13, -9.27036e-12}}}
    };
    for (const ReferenceCase &entry : cases) {
        const ModelElement *target = document.findByName(QString::fromLatin1(entry.target));
        const ModelElement *literal = document.findByName(QString::fromLatin1(entry.literal));
        QVERIFY(target && literal);
        const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {target->nameKey()}, values, {});
        QVERIFY2(result.status == SimulationRunStatus::Completed,
            qPrintable(result.issues.isEmpty() ? QStringLiteral("No issue") : result.issues.front().message));
        const SensitivityBar &bar = barFor(result, literal->nameKey());
        for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric)
            compareMetric(bar, static_cast<SensitivityMetric>(metric), entry.expected[metric][0],
                entry.expected[metric][1]);
    }
}

void TestSensitivity::externalStockAndFlowParameters()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "Stock");
    document.rename(flow, "Supply");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "2");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationLiteralValues values {{QStringLiteral("stock"), 10.0}, {QStringLiteral("supply"), 2.0}};
    const QSet<QString> parameters {QStringLiteral("stock"), QStringLiteral("supply")};
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, {QStringLiteral("stock")}, values, {}, {}, parameters);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 5);
    QCOMPARE(result.bars().size(), 2);
    QCOMPARE(barFor(result, QStringLiteral("stock")).lowerInput, 9.0);
    QCOMPARE(barFor(result, QStringLiteral("stock")).upperInput, 11.0);
    QCOMPARE(barFor(result, QStringLiteral("supply")).lowerInput, 1.8);
    QCOMPARE(barFor(result, QStringLiteral("supply")).upperInput, 2.2);
}

void TestSensitivity::lookupChoiceScenarios()
{
    Document document;
    const EntityId scale = document.createLookup(kDefaultViewId);
    document.rename(scale, "Scale");
    const auto base = LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    const auto extreme = LookupDefinition::create({0.0, 1.0}, {5.0, 5.0}, LookupKind::Continuous);
    QVERIFY(base && high && extreme);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high),
        LookupAlternative(QStringLiteral("extreme"), QStringLiteral("Extreme"), *extreme)}, QStringLiteral("base"));
    QVERIFY(alternatives && document.setLookupAlternatives(scale, *alternatives));
    QVERIFY(document.setModelParameter(scale, true));
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(rate, "Rate");
    document.setEquation(rate, "2");
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "Output");
    document.setEquation(output, "\"Scale\"(TIME) * Rate");
    const EntityId direct = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(direct, "Direct");
    document.setEquation(direct, "\"Scale\"(TIME) * 10");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    SensitivityLookupParameters lookups;
    lookups.push_back({QStringLiteral("scale"), QStringLiteral("Scale"), *alternatives});
    const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions,
        *compiled.lookupValues, {QStringLiteral("output"), QStringLiteral("direct")}, {{QStringLiteral("rate"), 2.0}},
        {}, {}, std::nullopt, lookups);
    QCOMPARE(result.status, SimulationRunStatus::Completed);
    QCOMPARE(result.runCount, 5);
    QCOMPARE(result.targets.size(), 2);
    for (const SensitivityTargetResult &target : result.targets) {
        QCOMPARE(target.bars.size(), 1);
        QCOMPARE(target.choiceBars.size(), 1);
        const SensitivityChoiceBar &bar = target.choiceBars.front();
        QCOMPARE(bar.nameKey, QStringLiteral("scale"));
        QCOMPARE(bar.baseChoiceKey, QStringLiteral("base"));
        QCOMPARE(bar.baseChoiceDisplayName, QStringLiteral("Base"));
        QCOMPARE(bar.scenarios.size(), 2);
        QCOMPARE(bar.scenarios[0].choiceKey, QStringLiteral("high"));
        QCOMPARE(bar.scenarios[1].choiceKey, QStringLiteral("extreme"));
        QCOMPARE(bar.scenarios[0].value(SensitivityMetric::FinalValue), 200.0);
        QCOMPARE(bar.scenarios[1].value(SensitivityMetric::FinalValue), 400.0);
        QCOMPARE(bar.scoreFor(SensitivityMetric::FinalValue), 400.0);
    }
    QCOMPARE(result.targets[0].choiceBars.front().scenarios[0].value(SensitivityMetric::MeanAbsoluteDifference), 4.0);
    QCOMPARE(result.targets[0].choiceBars.front().scenarios[1].value(SensitivityMetric::MeanAbsoluteDifference), 8.0);

    const auto single = LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base)},
        QStringLiteral("base"));
    QVERIFY(single);
    lookups.front().alternatives = *single;
    const SensitivityResult singleResult = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions,
        *compiled.lookupValues, {QStringLiteral("output")}, {{QStringLiteral("rate"), 2.0}}, {}, {}, std::nullopt, lookups);
    QCOMPARE(singleResult.status, SimulationRunStatus::Completed);
    QCOMPARE(singleResult.runCount, 3);
    QCOMPARE(singleResult.targets.front().choiceBars.size(), 1);
    QVERIFY(singleResult.targets.front().choiceBars.front().scenarios.isEmpty());
    QCOMPARE(singleResult.targets.front().choiceBars.front().scoreFor(SensitivityMetric::FinalValue), 0.0);
}

QTEST_GUILESS_MAIN(TestSensitivity)
#include "TestSensitivity.moc"
