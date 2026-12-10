#include <core/UnitAnalysis.h>

#include <QtTest>

#include <algorithm>

using namespace qds::core;

namespace {

class TestUnitAnalysis : public QObject
{
    Q_OBJECT

private slots:
    void unitExpressionsAndArithmetic();
    void functionsAndArrays();
    void stockAndFlowRelations();
};

bool hasCode(const QVector<ModelIssue> &issues, const QString &code)
{
    return std::any_of(issues.begin(), issues.end(), [&code](const ModelIssue &issue) {
        return issue.code == code;
    });
}

void TestUnitAnalysis::unitExpressionsAndArithmetic()
{
    Document document;
    const EntityId base = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(base, "base");
    document.setUnit(base, "kg*m/s^2");
    document.setEquation(base, "1");
    const EntityId same = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(same, "same");
    document.setUnit(same, "kg * m / s^2");
    document.setEquation(same, "base");
    const EntityId derived = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(derived, "derived");
    document.setUnit(derived, "N");
    document.setEquation(derived, "base");
    const EntityId alias = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(alias, "alias");
    document.setUnit(alias, "Newton");
    document.setEquation(alias, "base");
    const EntityId power = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(power, "power");
    document.setUnit(power, "kg^2*m^2/s^4");
    document.setEquation(power, "base^2");
    const EntityId root = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(root, "root");
    document.setUnit(root, "kg*m/s^2");
    document.setEquation(root, "SQRT(base^2)");
    const EntityId invalid = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(invalid, "invalid");
    document.setUnit(invalid, "kg^^2");
    document.setEquation(invalid, "1");
    const EntityId mismatch = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(mismatch, "mismatch");
    document.setUnit(mismatch, "kg");
    document.setEquation(mismatch, "base + base");
    const QVector<ModelIssue> issues = validateUnits(document);
    QCOMPARE(issues.size(), 2);
    QVERIFY(hasCode(issues, "invalid-unit-expression"));
    QVERIFY(hasCode(issues, "unit-mismatch"));
}

void TestUnitAnalysis::functionsAndArrays()
{
    Document document;
    document.setSimulationSettings({0.0, 10.0, 1.0, 1.0, IntegrationMethod::Euler, "Month"});
    const EntityId time = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(time, "time_value");
    document.setUnit(time, "Month");
    document.setEquation(time, "TIME STEP");
    const EntityId delayed = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(delayed, "delayed");
    document.setUnit(delayed, "Month");
    document.setEquation(delayed, "DELAY(time_value,TIME STEP,0)");
    const EntityId badDelay = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(badDelay, "bad_delay");
    document.setUnit(badDelay, "Month");
    document.setEquation(badDelay, "DELAY(time_value,1,0)");
    const EntityId badSine = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(badSine, "bad_sine");
    document.setEquation(badSine, "SIN(time_value)");
    const EntityId branches = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(branches, "branches");
    document.setEquation(branches, "IF_THEN_ELSE(1,time_value,1)");
    const EntityId badTime = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(badTime, "bad_time");
    document.setUnit(badTime, "Second");
    document.setEquation(badTime, "TIME");
    QVERIFY(document.defineDimension("D", 2));
    const EntityId array = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(array, "array");
    document.setDimensions(array, {"D"});
    document.setUnit(array, "Month");
    document.setElementEquation(array, {0}, "time_value");
    document.setElementEquation(array, {1}, "1");
    const QVector<ModelIssue> issues = validateUnits(document);
    QVERIFY(hasCode(issues, "unit-mismatch"));
    for (const ModelIssue &issue : issues)
        QVERIFY(issue.code != QStringLiteral("invalid-unit-expression"));
}

void TestUnitAnalysis::stockAndFlowRelations()
{
    Document document;
    document.setSimulationSettings({0.0, 10.0, 1.0, 1.0, IntegrationMethod::Euler, "Month"});
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.rename(stock, "stock");
    document.setUnit(stock, "Widget");
    document.setInitialEquation(stock, "100");
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(flow, "inflow");
    document.setUnit(flow, "Widget/Month");
    document.setEquation(flow, "1");
    const EntityId otherStock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.rename(otherStock, "other_stock");
    document.setUnit(otherStock, "Person");
    document.setInitialEquation(otherStock, "1");
    const EntityId otherFlow = document.createFlow(kDefaultViewId, cloud, otherStock);
    document.rename(otherFlow, "other_inflow");
    document.setUnit(otherFlow, "Widget/Month");
    document.setEquation(otherFlow, "1");
    const QVector<ModelIssue> issues = validateUnits(document);
    QCOMPARE(issues.size(), 1);
    QCOMPARE(issues.front().code, QStringLiteral("unit-time-mismatch"));
}

} // namespace

QObject *createTestUnitAnalysis()
{
    return new TestUnitAnalysis;
}
#include "TestUnitAnalysis.moc"
