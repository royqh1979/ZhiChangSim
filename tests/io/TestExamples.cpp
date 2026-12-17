#include <core/simulation/Simulation.h>
#include <io/DocumentFile.h>
#include <io/ExternalData.h>

#include "ExampleCatalog.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <optional>

using namespace qds::core;

namespace {

QString examplePath(const QString &fileName)
{
    return QDir(QStringLiteral(QDS_EXAMPLES_DIR)).filePath(fileName);
}

bool openExample(const QString &fileName, Document &document)
{
    QString error;
    qds::io::Workspace workspace;
    if (qds::io::DocumentFile::open(examplePath(fileName), document, workspace, &error))
        return true;
    qWarning() << fileName << error;
    return false;
}

std::optional<SimulationRun> runExample(const QString &fileName, Document &document)
{
    const SimulationCompileResult compiled = qds::io::compileSimulationWithExternalData(document,
        {QStringLiteral(QDS_EXAMPLES_DIR), {}});
    if (!compiled.plan) {
        for (const ModelIssue &issue : compiled.issues)
            qWarning() << fileName << issue.code << issue.message;
        return std::nullopt;
    }
    SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    if (run.status() != SimulationRunStatus::Completed) {
        for (const ModelIssue &issue : run.issues())
            qWarning() << fileName << issue.code << issue.message;
        return std::nullopt;
    }
    return run;
}

double checksum(const SimulationRun &run)
{
    double result = 0.0;
    for (const RunVariableInfo &variable : run.variables()) {
        if (run.isArraySeries(variable.nameKey())) {
            const QVector<ArrayValue> series = run.arraySeries(variable.nameKey());
            for (const ArrayValue &value : series)
                for (const double item : value.values())
                    result += item;
        } else {
            for (const double item : run.series(variable.nameKey()))
                result += item;
        }
    }
    return result;
}

int elementCount(const Document &document, ElementKind kind)
{
    int count = 0;
    for (const DocumentElement &element : document.elements())
        count += element.kind() == kind ? 1 : 0;
    return count;
}

void verifySeries(const QVector<double> &actual, const QVector<double> &expected)
{
    QCOMPARE(actual.size(), expected.size());
    for (int index = 0; index < actual.size(); ++index)
        QVERIFY2(std::abs(actual[index] - expected[index]) < 1e-8,
            qPrintable(QStringLiteral("[%1]: %2 != %3").arg(index).arg(actual[index]).arg(expected[index])));
}

void verifySeries(const SimulationRun &run, const QString &name, const QVector<double> &expected)
{
    verifySeries(run.series(name), expected);
}

class TestExamples : public QObject
{
    Q_OBJECT

private slots:
    void allExamplesOpenRunAndRoundTrip();
    void parameterAndWorkspaceExamples();
    void lookupAndExternalDataExamples();
    void businessFunctionExamples();
};

void TestExamples::allExamplesOpenRunAndRoundTrip()
{
    QStringList expected = qds::examples::fileNames();
    expected.sort(Qt::CaseSensitive);
    const QStringList actual = QDir(QStringLiteral(QDS_EXAMPLES_DIR))
        .entryList({QStringLiteral("*.qds")}, QDir::Files, QDir::Name);
    QCOMPARE(actual, expected);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    for (const QString &fileName : qds::examples::fileNames()) {
        Document document;
        QVERIFY2(openExample(fileName, document), qPrintable(fileName));
        QVERIFY(document.simulationSettings().isValid());
        const std::optional<SimulationRun> run = runExample(fileName, document);
        QVERIFY2(run.has_value(), qPrintable(fileName));
        QVERIFY(!run->times().isEmpty());

        const QString copyPath = directory.filePath(fileName);
        QString error;
        QVERIFY2(qds::io::DocumentFile::save(copyPath, document, {}, &error), qPrintable(error));
        Document restored;
        qds::io::Workspace restoredWorkspace;
        QVERIFY2(qds::io::DocumentFile::open(copyPath, restored, restoredWorkspace, &error),
            qPrintable(error));
        const std::optional<SimulationRun> restoredRun = runExample(fileName, restored);
        QVERIFY2(restoredRun.has_value(), qPrintable(fileName));
        QCOMPARE(restoredRun->times(), run->times());
        QCOMPARE(checksum(*restoredRun), checksum(*run));
    }
}

void TestExamples::parameterAndWorkspaceExamples()
{
    Document teacup;
    QVERIFY(openExample(QStringLiteral("teacup.qds"), teacup));
    for (const QString &name : {QStringLiteral("Teacup Temperature"), QStringLiteral("Characteristic Time"),
             QStringLiteral("Room Temperature"), QStringLiteral("Heating Rate")})
        QVERIFY(teacup.isModelParameter(teacup.findByName(name)->id()));
    QCOMPARE(elementCount(teacup, ElementKind::Chart), 1);
    QCOMPARE(elementCount(teacup, ElementKind::SliderGroup), 1);
    const std::optional<SimulationRun> cooling = runExample(QStringLiteral("teacup.qds"), teacup);
    QVERIFY(cooling);
    QVERIFY(cooling->series(QStringLiteral("teacup_temperature")).last() < 180.0);
    QVERIFY(teacup.setSimulationSettings({0.0, 30.0, 0.125, 0.125, IntegrationMethod::RungeKutta4,
        QStringLiteral("Minute"), true}));
    QVERIFY(runExample(QStringLiteral("teacup.qds"), teacup));

    Document workforce;
    QVERIFY(openExample(QStringLiteral("workforce-inventory.qds"), workforce));
    QCOMPARE(workforce.views().size(), 2);
    QCOMPARE(workforce.views()[1]->name(), QStringLiteral("Analysis"));
    QCOMPARE(elementCount(workforce, ElementKind::Chart), 2);
    QCOMPARE(elementCount(workforce, ElementKind::SliderGroup), 2);
    QCOMPARE(workforce.monteCarloSettings().sampleCount, 200);
    QCOMPARE(workforce.monteCarloSettings().parameters.size(), 2);
    QCOMPARE(workforce.monteCarloSettings().parameters[QStringLiteral("productivity")].kind,
        DistributionKind::Uniform);
    QCOMPARE(workforce.monteCarloSettings().parameters[QStringLiteral("inventory_coverage")].kind,
        DistributionKind::Normal);
    const std::optional<SimulationRun> workforceRun = runExample(QStringLiteral("workforce-inventory.qds"), workforce);
    QVERIFY(workforceRun);
    verifySeries(*workforceRun, QStringLiteral("sales"),
        QVector<double>(20, 100.0) + QVector<double>(81, 150.0));
}

void TestExamples::lookupAndExternalDataExamples()
{
    Document lookup;
    QVERIFY(openExample(QStringLiteral("lookup-demand.qds"), lookup));
    const ModelElement *table = lookup.findByName(QStringLiteral("Demand Curve"));
    QVERIFY(table && table->lookup());
    QCOMPARE(table->lookup()->kind(), LookupKind::Continuous);
    const auto *alternatives = dynamic_cast<const Lookup *>(table);
    QVERIFY(alternatives);
    QVERIFY(alternatives->isModelParameter());
    QCOMPARE(alternatives->alternatives().choices().size(), 2);
    QCOMPARE(alternatives->alternatives().defaultChoiceKey(), QStringLiteral("base"));
    QCOMPARE(alternatives->alternatives().choices()[0].displayName(), QStringLiteral("Base"));
    QCOMPARE(alternatives->alternatives().choices()[1].displayName(), QStringLiteral("High"));
    QCOMPARE(alternatives->alternatives().choices()[1].definition().kind(), LookupKind::Extrapolate);
    QCOMPARE(lookup.noiseSeed(), std::optional<quint32>(12345));
    QCOMPARE(elementCount(lookup, ElementKind::SliderGroup), 1);
    const ModelElement *scale = lookup.findByName(QStringLiteral("Demand Scale"));
    QVERIFY(scale && lookup.isModelParameter(scale->id()));
    bool panelContainsLookup = false;
    bool panelContainsScale = false;
    for (const DocumentElement *element : lookup.view(kDefaultViewId).projectedElements()) {
        if (element->kind() != ElementKind::SliderGroup)
            continue;
        const auto &bindings = static_cast<const SliderGroupDefinition *>(element)->data().parameterIds;
        panelContainsLookup = panelContainsLookup || bindings.contains(table->id());
        panelContainsScale = panelContainsScale || bindings.contains(scale->id());
    }
    QVERIFY(panelContainsLookup && panelContainsScale);
    const std::optional<SimulationRun> demand = runExample(QStringLiteral("lookup-demand.qds"), lookup);
    QVERIFY(demand);
    QCOMPARE(demand->series(QStringLiteral("curve_demand"))[0], 0.0);
    QCOMPARE(demand->series(QStringLiteral("curve_demand"))[5], 30.0);
    QCOMPARE(demand->series(QStringLiteral("curve_demand")).last(), 100.0);
    QCOMPARE(demand->series(QStringLiteral("policy_step")).last(), 20.0);
    QVERIFY(lookup.setModelParameterChoice(table->id(), QStringLiteral("high")));
    const std::optional<SimulationRun> highDemand = runExample(QStringLiteral("lookup-demand.qds"), lookup);
    QVERIFY(highDemand);
    QCOMPARE(highDemand->series(QStringLiteral("curve_demand"))[5], 50.0);
    QCOMPARE(highDemand->series(QStringLiteral("curve_demand")).last(), 120.0);

    Document external;
    QVERIFY(openExample(QStringLiteral("external-sales.qds"), external));
    const ModelElement *data = external.findByName(QStringLiteral("Historical Sales"));
    QVERIFY(data && data->kind() == ElementKind::Data);
    QCOMPARE(dynamic_cast<const DataVariable *>(data)->interpolationMode(), DataInterpolationMode::Raw);
    const std::optional<SimulationRun> sales = runExample(QStringLiteral("external-sales.qds"), external);
    QVERIFY(sales);
    const QVector<double> observed = sales->series(QStringLiteral("observed_sales"));
    QCOMPARE(observed.size(), 5);
    QCOMPARE(observed[0], 100.0);
    QCOMPARE(observed[1], 120.0);
    QCOMPARE(observed[2], missingValue());
    QCOMPARE(observed[3], 150.0);
    QCOMPARE(observed[4], 170.0);
}

void TestExamples::businessFunctionExamples()
{
    Document supply;
    QVERIFY(openExample(QStringLiteral("supply-chain.qds"), supply));
    const std::optional<SimulationRun> supplyRun = runExample(QStringLiteral("supply-chain.qds"), supply);
    QVERIFY(supplyRun);
    QCOMPARE(supplyRun->series(QStringLiteral("inventory"))[0], 200.0);
    QCOMPARE(supplyRun->series(QStringLiteral("production"))[0], 100.0);
    QVERIFY(std::abs(supplyRun->series(QStringLiteral("production")).last() - 150.0) < 0.3);
    QCOMPARE(supplyRun->series(QStringLiteral("order_rate")).last(), 150.0);

    Document allocation;
    QVERIFY(openExample(QStringLiteral("market-allocation.qds"), allocation));
    const std::optional<SimulationRun> allocationRun = runExample(QStringLiteral("market-allocation.qds"), allocation);
    QVERIFY(allocationRun);
    const QVector<ArrayValue> allocated = allocationRun->arraySeries(QStringLiteral("shipments"));
    const QVector<ArrayValue> direct = allocationRun->arraySeries(QStringLiteral("direct_allocation"));
    QCOMPARE(allocated.size(), direct.size());
    for (int index = 0; index < allocated.size(); ++index) {
        QCOMPARE(allocated[index].values().size(), direct[index].values().size());
        for (int element = 0; element < allocated[index].values().size(); ++element)
            QVERIFY(std::abs(allocated[index].values()[element] - direct[index].values()[element]) < 1e-9);
    }
    QCOMPARE(allocationRun->series(QStringLiteral("total_shipments")).last(), 9.0);

    Document financial;
    QVERIFY(openExample(QStringLiteral("financial-investment.qds"), financial));
    const std::optional<SimulationRun> financialRun = runExample(QStringLiteral("financial-investment.qds"), financial);
    QVERIFY(financialRun);
    QVERIFY(!financialRun->series(QStringLiteral("net_present_value")).isEmpty());
    QVERIFY(!financialRun->series(QStringLiteral("equivalent_npv")).isEmpty());
    QVERIFY(std::abs(financialRun->series(QStringLiteral("investment_return")).first() - 0.2) < 1e-8);

    Document depreciation;
    QVERIFY(openExample(QStringLiteral("asset-depreciation.qds"), depreciation));
    const std::optional<SimulationRun> depreciationRun = runExample(QStringLiteral("asset-depreciation.qds"), depreciation);
    QVERIFY(depreciationRun);
    verifySeries(*depreciationRun, QStringLiteral("depreciation"), {0.4, 0.55});

    Document macro;
    QVERIFY(openExample(QStringLiteral("macro-reporting.qds"), macro));
    const std::optional<SimulationRun> macroRun = runExample(QStringLiteral("macro-reporting.qds"), macro);
    QVERIFY(macroRun);
    verifySeries(*macroRun, QStringLiteral("totaloutput"), {60.0});
    verifySeries(*macroRun, QStringLiteral("lowestline"), {10.0});
    verifySeries(*macroRun, QStringLiteral("highestline"), {30.0});

    Document arrays;
    QVERIFY(openExample(QStringLiteral("array-operations.qds"), arrays));
    const std::optional<SimulationRun> arrayRun = runExample(QStringLiteral("array-operations.qds"), arrays);
    QVERIFY(arrayRun);
    QCOMPARE(arrayRun->arraySeries(QStringLiteral("ascending_revenue")).front().values(),
        (QVector<double> {2500.0, 3000.0, 5000.0, 6000.0, 8000.0}));
    QCOMPARE(arrayRun->arraySeries(QStringLiteral("descending_revenue")).front().values(),
        (QVector<double> {8000.0, 6000.0, 5000.0, 3000.0, 2500.0}));

    Document matrix;
    QVERIFY(openExample(QStringLiteral("matrix-analysis.qds"), matrix));
    const std::optional<SimulationRun> matrixRun = runExample(QStringLiteral("matrix-analysis.qds"), matrix);
    QVERIFY(matrixRun);
    verifySeries(matrixRun->arraySeries(QStringLiteral("inverse_a")).front().values(),
        QVector<double> {0.6, -0.7, -0.2, 0.4});

    Document equilibrium;
    QVERIFY(openExample(QStringLiteral("market-equilibrium.qds"), equilibrium));
    const std::optional<SimulationRun> equilibriumRun = runExample(QStringLiteral("market-equilibrium.qds"), equilibrium);
    QVERIFY(equilibriumRun);
    verifySeries(*equilibriumRun, QStringLiteral("sales_capacity"), {3.0});
    verifySeries(*equilibriumRun, QStringLiteral("market_price"), {2.0});
}

} // namespace

QObject *createTestExamples()
{
    return new TestExamples;
}

#include "TestExamples.moc"
