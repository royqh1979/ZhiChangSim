#include <io/ExperimentExport.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

class TestExperimentExport : public QObject
{
    Q_OBJECT

private slots:
    void monteCarloCsvFiles();
    void validationAndOpenFailure();
};

void TestExperimentExport::monteCarloCsvFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = 2;
    spec.parameters = {{QStringLiteral("rate,\"x\""), QStringLiteral("Rate"), DistributionSpec {DistributionKind::Fixed, {2.5}}}};
    spec.lookupParameters = {{QStringLiteral("scale"), QStringLiteral("Scale"), LookupChoiceDistributionSpec {FixedLookupChoice {QStringLiteral("low")}}}};
    spec.targets = QStringList {QStringLiteral("stock")};
    ExperimentResult result;
    ExperimentCase completed;
    completed.caseIndex = 0;
    completed.caseRunSeed = 111;
    completed.status = SimulationRunStatus::Completed;
    completed.values.insert(QStringLiteral("rate,\"x\""), 2.5);
    completed.lookupChoices = {{QStringLiteral("Scale"), QStringLiteral("scale"), QStringLiteral("low"), QStringLiteral("Low")}};
    completed.summaries.insert(QStringLiteral("stock"), TargetSummary {4.0});
    ExperimentCase failed;
    failed.caseIndex = 1;
    failed.caseRunSeed = 222;
    failed.status = SimulationRunStatus::Failed;
    failed.values.insert(QStringLiteral("rate,\"x\""), 3.0);
    failed.lookupChoices = {{QStringLiteral("Scale"), QStringLiteral("scale"), QStringLiteral("high"), QStringLiteral("High")}};
    result.cases = {completed, failed};

    DistributionResult distribution;
    TargetDistribution target;
    target.nameKey = QStringLiteral("stock");
    target.displayName = QStringLiteral("Stock\n\u5e93\u5b58");
    target.unit = QStringLiteral("widget,\"batch\"");
    target.finalStatistics = {2, 4.5, 0.5, 0.25, 4.0, 4.1, 4.25, 4.5, 4.75, 4.9, 5.0};
    target.timePoints = {{0.0, 2, 2.0, 1.0, 1.5, 2.0, 2.5, 3.0},
        {1.0, 2, 4.5, 4.1, 4.25, 4.5, 4.75, 4.9}};
    distribution.targets = {target};
    const QString base = directory.filePath(QStringLiteral("monte-carlo.csv"));
    QString error;
    QVERIFY2(qds::io::exportMonteCarloCsv(base, spec, result, distribution, &error), qPrintable(error));

    const QString cases = readText(directory.filePath(QStringLiteral("monte-carlo-cases.csv")));
    QCOMPARE(cases, QStringLiteral("case_index,status,case_run_seed,\"parameter:rate,\"\"x\"\"\",lookup:scale,lookup-name:scale,target:stock\r\n"
        "0,completed,111,2.5,low,Low,4\r\n1,failed,222,3,high,High,\r\n"));
    const QString summary = readText(directory.filePath(QStringLiteral("monte-carlo-summary.csv")));
    QVERIFY(summary.contains(QStringLiteral("stock,\"Stock\n\u5e93\u5b58\",\"widget,\"\"batch\"\"\",2,4.5,0.5,0.25")));
    QVERIFY2(summary.endsWith(QStringLiteral("4,4.0999999999999996,4.25,4.5,4.75,4.9000000000000004,5\r\n")),
        qPrintable(summary));
    const QString bands = readText(directory.filePath(QStringLiteral("monte-carlo-time-bands.csv")));
    QCOMPARE(bands, QStringLiteral("target,time,count,mean,p05,p25,p50,p75,p95\r\n"
        "stock,0,2,2,1,1.5,2,2.5,3\r\n"
        "stock,1,2,4.5,4.0999999999999996,4.25,4.5,4.75,4.9000000000000004\r\n"));

    distribution.targets[0].finalStatistics.mean = 99.0;
    QVERIFY(qds::io::exportMonteCarloCsv(base, spec, result, distribution, &error));
    QVERIFY(readText(directory.filePath(QStringLiteral("monte-carlo-summary.csv"))).contains(QStringLiteral(",99,")));
}

void TestExperimentExport::validationAndOpenFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ExperimentSpec spec;
    ExperimentResult result;
    DistributionResult distribution;
    QString error;
    QVERIFY(!qds::io::exportMonteCarloCsv(directory.filePath(QStringLiteral("empty.csv")),
        spec, result, distribution, &error));
    QVERIFY(error.contains(QStringLiteral("No Monte Carlo cases")));

    ExperimentCase item;
    item.status = SimulationRunStatus::Failed;
    result.cases = {item};
    const QString missing = directory.filePath(QStringLiteral("missing/result.csv"));
    QVERIFY(!qds::io::exportMonteCarloCsv(missing, spec, result, distribution, &error));
    QVERIFY(error.contains(QStringLiteral("result-cases.csv")));
    QVERIFY(!QFile::exists(missing));
}

} // namespace

QObject *createTestExperimentExport()
{
    return new TestExperimentExport;
}

#include "TestExperimentExport.moc"
