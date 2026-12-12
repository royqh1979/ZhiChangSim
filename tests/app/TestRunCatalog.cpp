#include "DocumentController.h"
#include "SimulationController.h"
#include <io/RunFile.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

void createModel(DocumentController &controller)
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "Stock");
    document.setInitialEquation(stock, "0");
    document.setEquation(flow, "1");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    controller.replaceDocument(std::move(document));
}

void runAndWait(SimulationController &simulation, const QString &name, bool overwrite = false)
{
    QVERIFY(simulation.start(name, overwrite));
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
}

}

class TestRunCatalog : public QObject
{
    Q_OBJECT

private slots:
    void memoryRunAndPersistence();
    void overwriteRenameAndDelete();
    void overwriteFailurePreservesOld();
    void refreshAndReloadFailure();
    void presentationLifecycle();
    void directorySwitchAndReset();
    void editDuringRunMarksOutdated();
};

void TestRunCatalog::memoryRunAndPersistence()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    runAndWait(simulation, QStringLiteral("Baseline"));
    QCOMPARE(simulation.runEntries().size(), 1);
    const RunId id = simulation.lastRunId();
    QVERIFY(id != 0);
    const RunPresentation initialPresentation = simulation.runPresentation(id);
    QVERIFY(initialPresentation.color.isValid());
    QVERIFY(simulation.runEntries().front().filePath.isEmpty());
    QString error;
    QVERIFY(!simulation.setRunLoaded(id, false, &error));
    QVERIFY(!error.isEmpty());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString modelPath = directory.filePath(QStringLiteral("model.qds"));
    simulation.configureDocument(modelPath, false, {});
    simulation.documentSaved(modelPath);
    QVERIFY(!simulation.runEntries().front().filePath.isEmpty());
    QVERIFY(QFileInfo::exists(simulation.runEntries().front().filePath));
    QVERIFY(simulation.setRunLoaded(id, false, &error));
    QVERIFY(!simulation.isRunLoaded(id));
    QVERIFY(simulation.runs().isEmpty());
    QVERIFY(simulation.setRunLoaded(id, true, &error));
    QVERIFY(simulation.isRunLoaded(id));
    QCOMPARE(simulation.runEntries().front().id, id);
    QCOMPARE(simulation.runEntries().front().revisionStatus, RunRevisionStatus::Unknown);
    QCOMPARE(simulation.runPresentation(id).color, initialPresentation.color);
    QCOMPARE(simulation.runPresentation(id).lineStyle, initialPresentation.lineStyle);
    QCOMPARE(simulation.runs().front().series(QStringLiteral("stock")), (QVector<double> {0.0, 1.0, 2.0}));

    SimulationController discovered(&document);
    discovered.configureDocument(modelPath, false, {});
    QCOMPARE(discovered.runEntries().size(), 1);
    const RunId discoveredId = discovered.runEntries().front().id;
    QVERIFY(discovered.runPresentation(discoveredId).color.isValid());
    const RunPresentation discoveredPresentation = discovered.runPresentation(discoveredId);
    discovered.refreshRuns();
    QCOMPARE(discovered.runPresentation(discoveredId).color, discoveredPresentation.color);
    QCOMPARE(discovered.runPresentation(discoveredId).lineStyle, discoveredPresentation.lineStyle);
}

void TestRunCatalog::overwriteRenameAndDelete()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString modelPath = directory.filePath(QStringLiteral("model.qds"));
    simulation.configureDocument(modelPath, false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    const RunId first = simulation.lastRunId();
    runAndWait(simulation, QStringLiteral("baseline"), true);
    const RunId second = simulation.lastRunId();
    QVERIFY(second != first);
    QCOMPARE(simulation.runEntries().size(), 1);
    const QString oldPath = simulation.runEntries().front().filePath;
    QVERIFY(QFileInfo::exists(oldPath));

    QString error;
    QVERIFY(simulation.renameRun(second, QStringLiteral("Renamed"), &error));
    QCOMPARE(simulation.runEntries().front().displayName, QStringLiteral("Renamed"));
    QCOMPARE(simulation.runEntries().front().run->name(), QStringLiteral("Renamed"));
    QCOMPARE(simulation.runEntries().front().id, second);
    QVERIFY(!QFileInfo::exists(oldPath));
    QVERIFY(QFileInfo::exists(simulation.runEntries().front().filePath));
    QVERIFY(!simulation.renameRun(second, QStringLiteral(""), &error));

    const auto results = simulation.deleteRuns({second});
    QCOMPARE(results.size(), 1);
    QVERIFY(results.front().success);
    QVERIFY(simulation.runEntries().isEmpty());
}

void TestRunCatalog::overwriteFailurePreservesOld()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    const RunId original = simulation.lastRunId();
    const QString path = simulation.runEntries().front().filePath;
    QVERIFY(QFile::remove(path));
    QVERIFY(QDir().mkpath(path));
    runAndWait(simulation, QStringLiteral("Baseline"), true);
    QCOMPARE(simulation.lastRunId(), RunId(0));
    QCOMPARE(simulation.runEntries().size(), 1);
    QCOMPARE(simulation.runEntries().front().id, original);
    QVERIFY(QDir(path).removeRecursively());
}

void TestRunCatalog::refreshAndReloadFailure()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    const RunId id = simulation.lastRunId();
    const QString path = simulation.runEntries().front().filePath;
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    file.seek(100);
    const char original = file.getChar(nullptr);
    file.seek(100);
    file.putChar(original ^ 0x7f);
    file.close();
    simulation.refreshRuns();
    QCOMPARE(simulation.runEntries().front().diagnostic, QStringLiteral("External change"));
    simulation.refreshRuns();
    QCOMPARE(simulation.runEntries().front().diagnostic, QStringLiteral("External change"));
    const auto oldRun = simulation.runEntries().front().run;
    QString error;
    QVERIFY(!simulation.reloadRun(id, &error));
    QVERIFY(simulation.runEntries().front().run == oldRun);
    QVERIFY(simulation.runEntries().front().loaded);

    QVERIFY(qds::io::RunFile::write(path, *oldRun, &error));
    simulation.refreshRuns();
    QVERIFY(simulation.reloadRun(id, &error));
    QCOMPARE(simulation.runEntries().front().id, id);
    QVERIFY(simulation.runEntries().front().diagnostic.isEmpty());
    QCOMPARE(simulation.runEntries().front().revisionStatus, RunRevisionStatus::Unknown);

    QVERIFY(QFile::remove(path));
    simulation.refreshRuns();
    QVERIFY(simulation.runEntries().front().loaded);
    QCOMPARE(simulation.runEntries().front().diagnostic, QStringLiteral("Missing file"));
    const auto removed = simulation.deleteRuns({id});
    QVERIFY(removed.front().success);
    QVERIFY(simulation.runEntries().isEmpty());
}

void TestRunCatalog::presentationLifecycle()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QSet<QString> presentations;
    QSet<QRgb> colors;
    const auto key = [](const RunPresentation &presentation) {
        return presentation.color.name(QColor::HexArgb) + QLatin1Char('/') + QString::number(presentation.lineStyle);
    };
    for (int index = 1; index <= 65; ++index) {
        runAndWait(simulation, QStringLiteral("Run%1").arg(index));
        const RunPresentation presentation = simulation.runPresentation(simulation.lastRunId());
        QVERIFY(presentation.color.isValid());
        QVERIFY(!presentations.contains(key(presentation)));
        presentations.insert(key(presentation));
        if (index <= 32) {
            QCOMPARE(presentation.lineStyle, Qt::SolidLine);
            QVERIFY(!colors.contains(presentation.color.rgb()));
            colors.insert(presentation.color.rgb());
        } else if (index <= 64) {
            QCOMPARE(presentation.lineStyle, Qt::DashLine);
            QCOMPARE(presentation.color, simulation.runPresentation(index - 32).color);
        } else {
            QVERIFY(!colors.contains(presentation.color.rgb()));
        }
    }
    QCOMPARE(colors.size(), 32);
    QCOMPARE(presentations.size(), 65);
    QVERIFY(!presentations.contains(key(simulation.runPresentation(0))));

    const RunPresentation original = simulation.runPresentation(1);
    QVERIFY(simulation.renameRun(1, QStringLiteral("First Renamed")));
    QCOMPARE(simulation.runPresentation(1).color, original.color);
    QCOMPARE(simulation.runPresentation(1).lineStyle, original.lineStyle);
    simulation.refreshRuns();
    QCOMPARE(simulation.runPresentation(1).color, original.color);
    runAndWait(simulation, QStringLiteral("First Renamed"), true);
    const RunId replacement = simulation.lastRunId();
    QVERIFY(replacement != 1);
    QVERIFY(!presentations.contains(key(simulation.runPresentation(replacement))));
}

void TestRunCatalog::directorySwitchAndReset()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString first = directory.filePath(QStringLiteral("first-runs"));
    const QString second = directory.filePath(QStringLiteral("second-runs"));
    QString error;
    QVERIFY(simulation.setResultsDirectory(true, first, &error));
    runAndWait(simulation, QStringLiteral("Old"));
    const QString oldPath = simulation.runEntries().front().filePath;
    QVERIFY(oldPath.startsWith(first));
    QVERIFY(simulation.setResultsDirectory(true, second, &error));
    QCOMPARE(simulation.runEntries().size(), 1);
    QCOMPARE(simulation.runEntries().front().filePath, oldPath);
    runAndWait(simulation, QStringLiteral("New"));
    QVERIFY(simulation.runEntries().front().filePath.startsWith(second));
    QCOMPARE(simulation.runEntries().size(), 2);
    QVERIFY(!simulation.setResultsDirectory(true, {}, &error));
    simulation.reset();
    QVERIFY(simulation.runEntries().isEmpty());
    QVERIFY(simulation.resultsDirectory().isEmpty());
}

void TestRunCatalog::editDuringRunMarksOutdated()
{
    DocumentController document;
    createModel(document);
    QVERIFY(document.setSimulationSettings({0.0, 100000.0, 1.0, 1.0}));
    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Changed While Running")));
    const EntityId flow = document.document().findByName(QStringLiteral("Flow1"))->id();
    document.setEquation(flow, QStringLiteral("2"));
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
    QCOMPARE(simulation.runEntries().size(), 1);
    QCOMPARE(simulation.runEntries().front().revisionStatus, RunRevisionStatus::Outdated);
    QVERIFY(simulation.isOutdated(simulation.runs().front()));
}

QObject *createTestRunCatalog()
{
    return new TestRunCatalog;
}

#include "TestRunCatalog.moc"
