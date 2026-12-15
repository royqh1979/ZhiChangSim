#include <core/simulation/Simulation.h>

#include <QtTest>

#include <limits>

using namespace qds::core;

class TestRunData : public QObject
{
    Q_OBJECT

private slots:
    void restoreCompleteValue();
    void rejectInvalidData();
};

void TestRunData::restoreCompleteValue()
{
    SimulationRunData data;
    data.id = 42;
    data.name = QStringLiteral("Baseline");
    data.modelDefinitionRevision = 7;
    data.status = SimulationRunStatus::Completed;
    data.settings = {0.0, 2.0, 1.0, 1.0, IntegrationMethod::RungeKutta4, QStringLiteral("Month"), true};
    data.times = {0.0, 1.0, 2.0};
    data.endTime = 2.0;
    data.causes = {{QStringLiteral("stock"), {QStringLiteral("rate")}}};
    data.literalValues = {{QStringLiteral("rate"), 0.25}};
    data.issues = {{QStringLiteral("stock"), IssueSeverity::Warning, QStringLiteral("Warning"),
        QStringLiteral("test-warning"), {}, QStringLiteral("Stock")}};
    SimulationRunVariableData scalar;
    scalar.displayName = QStringLiteral("Stock");
    scalar.nameKey = QStringLiteral("stock");
    scalar.unit = QStringLiteral("people");
    scalar.kind = ElementKind::Stock;
    scalar.scalar = {1.0, 2.0, 4.0};
    SimulationRunVariableData array;
    array.displayName = QStringLiteral("Rates");
    array.nameKey = QStringLiteral("rates");
    array.array = true;
    array.arrayValues = {
        ArrayValue({QStringLiteral("N")}, {2}, {1.0, 2.0}),
        ArrayValue({QStringLiteral("N")}, {2}, {3.0, 4.0}),
        ArrayValue({QStringLiteral("N")}, {2}, {5.0, 6.0})};
    data.variables = {scalar, array};

    const auto restored = SimulationRun::fromData(data);
    QVERIFY(restored);
    QCOMPARE(restored->id(), RunId(42));
    QCOMPARE(restored->name(), QStringLiteral("Baseline"));
    QCOMPARE(restored->modelDefinitionRevision(), quint64(7));
    QCOMPARE(restored->status(), SimulationRunStatus::Completed);
    QCOMPARE(restored->settings(), data.settings);
    QCOMPARE(restored->times(), data.times);
    QCOMPARE(restored->series(QStringLiteral("stock")), (QVector<double> {1.0, 2.0, 4.0}));
    QCOMPARE(restored->arraySeries(QStringLiteral("rates")), array.arrayValues);
    QVERIFY(!restored->isArraySeries(QStringLiteral("stock")));
    QVERIFY(restored->isArraySeries(QStringLiteral("rates")));
    QCOMPARE(restored->causes(QStringLiteral("stock")), (QVector<QString> {QStringLiteral("rate")}));
    QCOMPARE(restored->literalValue(QStringLiteral("rate")), std::optional<double>(0.25));
    QCOMPARE(restored->issues().size(), 1);
    QCOMPARE(restored->issues().front().code, QStringLiteral("test-warning"));
    QCOMPARE(restored->endTime(), std::optional<double>(2.0));

    data.variables[0].scalar[0] = 99.0;
    QCOMPARE(restored->series(QStringLiteral("stock")).front(), 1.0);
    const SimulationRun renamed = restored->withMetadata({43, QStringLiteral("Renamed"), 8,
        restored->variables(), {{QStringLiteral("stock"), {QStringLiteral("other")}}}});
    QCOMPARE(renamed.id(), RunId(43));
    QCOMPARE(renamed.name(), QStringLiteral("Renamed"));
    QCOMPARE(restored->id(), RunId(42));
    QCOMPARE(restored->name(), QStringLiteral("Baseline"));

    SimulationRunData empty;
    empty.settings = {0.0, 0.0, 1.0, 1.0};
    empty.status = SimulationRunStatus::Completed;
    array.arrayValues.clear();
    empty.variables = {array};
    const auto emptyRun = SimulationRun::fromData(empty);
    QVERIFY(emptyRun);
    QVERIFY(emptyRun->isArraySeries(QStringLiteral("rates")));
    QVERIFY(emptyRun->arraySeries(QStringLiteral("rates")).isEmpty());
}

void TestRunData::rejectInvalidData()
{
    SimulationRunData valid;
    valid.settings = {0.0, 1.0, 1.0, 1.0};
    valid.status = SimulationRunStatus::Completed;
    valid.times = {0.0, 1.0};
    SimulationRunVariableData variable;
    variable.nameKey = QStringLiteral("value");
    variable.scalar = {1.0, 2.0};
    valid.variables = {variable};
    QVERIFY(SimulationRun::fromData(valid));

    SimulationRunData invalid = valid;
    invalid.variables.push_back(variable);
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.variables[0].nameKey.clear();
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.variables[0].scalar.pop_back();
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.variables[0].array = true;
    invalid.variables[0].arrayValues = {
        ArrayValue({QStringLiteral("N")}, {2}, {1.0, 2.0}),
        ArrayValue({QStringLiteral("N")}, {1}, {3.0})};
    invalid.variables[0].scalar.clear();
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.variables[0].arrayValues = {ArrayValue({QStringLiteral("N")}, {2}, {1.0, 2.0})};
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.times[1] = std::numeric_limits<double>::quiet_NaN();
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.endTime = std::numeric_limits<double>::infinity();
    QVERIFY(!SimulationRun::fromData(invalid));
    invalid = valid;
    invalid.settings = {0.0, 1.0, 0.0, 1.0};
    QVERIFY(!SimulationRun::fromData(invalid));
}

QObject *createTestRunData()
{
    return new TestRunData;
}

#include "TestRunData.moc"
