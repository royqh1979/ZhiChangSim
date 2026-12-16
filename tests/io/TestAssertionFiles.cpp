#include <io/DocumentFile.h>

#include <core/simulation/Simulation.h>

#include <QtTest>

#include <limits>

using namespace qds::core;

class TestAssertionFiles : public QObject
{
    Q_OBJECT

private slots:
    void assertionRoundTripAndLegacyDefaults();
    void assertionExample();
};

void TestAssertionFiles::assertionRoundTripAndLegacyDefaults()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId constant = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(stock, "Inventory");
    document.rename(flow, "Supply");
    document.rename(variable, "Net change");
    document.rename(constant, "Fixed input");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "2");
    document.setEquation(variable, "Supply");
    document.setEquation(constant, "3");
    const double infinity = std::numeric_limits<double>::infinity();
    QVERIFY(document.setBoundaryCheck(stock, {true, -infinity, infinity}));
    QVERIFY(document.setBoundaryCheck(flow, {false, -5.0, 20.0}));
    QVERIFY(document.setBoundaryCheck(variable, {true, -100.0, 100.0}));

    ConditionalAssertionData assertion;
    assertion.displayName = "Inventory contract";
    assertion.precondition = "TIME >= 1";
    assertion.consequences = {QStringLiteral("Inventory >= 0"), QStringLiteral("Supply <= 20")};
    QVERIFY(document.defineAssertion(assertion));
    ConditionalAssertionData unconditional;
    unconditional.displayName = "Fixed input contract";
    unconditional.enabled = false;
    unconditional.consequences = {QStringLiteral("Fixed input = 3")};
    QVERIFY(document.defineAssertion(unconditional));

    qds::io::Workspace workspace;
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    QVERIFY(xml.contains("<assertions>"));
    QVERIFY(xml.contains("name=\"Inventory contract\""));
    QVERIFY(xml.contains("enabled=\"false\""));
    QVERIFY(xml.contains("minimum=\"-inf\""));
    QVERIFY(xml.contains("maximum=\"inf\""));
    QCOMPARE(xml.count("<consequence>"), 3);
    QVERIFY(!xml.contains("assertions-enabled"));

    Document loaded;
    qds::io::Workspace loadedWorkspace;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, loadedWorkspace, &error), qPrintable(error));
    QCOMPARE(loaded.assertions().size(), std::size_t(2));
    const ConditionalAssertion *loadedAssertion = loaded.findAssertion("inventory_contract");
    QVERIFY(loadedAssertion);
    QCOMPARE(loadedAssertion->displayName(), QStringLiteral("Inventory contract"));
    QCOMPARE(loadedAssertion->precondition().source(), QStringLiteral("TIME >= 1"));
    QCOMPARE(loadedAssertion->consequences().size(), 2);
    QCOMPARE(loadedAssertion->consequences()[1].source(), QStringLiteral("Supply <= 20"));
    QVERIFY(!loaded.findAssertion("fixed_input_contract")->enabled());
    QCOMPARE(*loaded.findByName("Inventory")->boundaryCheck(),
        (BoundaryCheck {true, -infinity, infinity}));
    QCOMPARE(*loaded.findByName("Supply")->boundaryCheck(), (BoundaryCheck {false, -5.0, 20.0}));
    QCOMPARE(*loaded.findByName("Net change")->boundaryCheck(), (BoundaryCheck {true, -100.0, 100.0}));
    QVERIFY(!loaded.findByName("Fixed input")->boundaryCheck());

    QString legacy = QString::fromUtf8(xml);
    legacy.remove(QRegularExpression(QStringLiteral("\\s*<boundary[^>]*/>")));
    Document defaults;
    QVERIFY2(qds::io::DocumentFile::fromXml(legacy.toUtf8(), defaults, loadedWorkspace, &error), qPrintable(error));
    QCOMPARE(*defaults.findByName("Inventory")->boundaryCheck(), (BoundaryCheck {true, 0.0, infinity}));
    QCOMPARE(*defaults.findByName("Supply")->boundaryCheck(), (BoundaryCheck {true, 0.0, infinity}));
    QVERIFY(defaults.findByName("Net change")->boundaryCheck());
    QVERIFY(!defaults.findByName("Net change")->boundaryCheck()->enabled);
    QVERIFY(!defaults.findByName("Fixed input")->boundaryCheck());
}

void TestAssertionFiles::assertionExample()
{
    Document document;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::open(QStringLiteral(QDS_ASSERTION_EXAMPLE_PATH), document, workspace, &error),
        qPrintable(error));
    QVERIFY(document.findByName("Inventory"));
    QVERIFY(document.findByName("Demand"));
    QCOMPARE(document.assertions().size(), std::size_t(2));
    QVERIFY(document.findAssertion("nonnegative_inventory"));
    QVERIFY(document.findAssertion("service_stock_floor"));

    SimulationCompileResult compiled = compileSimulation(document, 0, nullptr, true);
    if (!compiled.plan) {
        QStringList messages;
        for (const ModelIssue &issue : compiled.issues)
            messages.push_back(issue.code + ':' + issue.message);
        QFAIL(qPrintable(messages.join(',')));
    }
    QCOMPARE(SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run().status(), SimulationRunStatus::Completed);

    const ModelElement *demand = document.findByName("Demand");
    QVERIFY(document.setEquation(demand->id(), "20"));
    compiled = compileSimulation(document, 0, nullptr, true);
    QVERIFY(compiled.plan);
    const SimulationRun violated = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(violated.status(), SimulationRunStatus::Failed);
    QVERIFY(!violated.issues().isEmpty());
    QCOMPARE(violated.issues().front().code, QStringLiteral("assertion-violation"));
}

QObject *createTestAssertionFiles()
{
    return new TestAssertionFiles;
}

#include "TestAssertionFiles.moc"
