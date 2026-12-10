#include "DocumentController.h"
#include "MainWindow.h"
#include "RunManagerDialog.h"
#include "SimulationController.h"
#include "SimulationResultsPage.h"
#include <io/RunFile.h>

#include <QAbstractButton>
#include <QAction>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QRadioButton>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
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
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    controller.replaceDocument(std::move(document));
}

void runAndWait(SimulationController &simulation, const QString &name)
{
    QVERIFY(simulation.start(name));
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
}

QTreeWidgetItem *rowForName(QTreeWidget *table, const QString &name)
{
    for (int index = 0; index < table->topLevelItemCount(); ++index) {
        if (table->topLevelItem(index)->text(0) == name)
            return table->topLevelItem(index);
    }
    return nullptr;
}

}

class TestRunManager : public QObject
{
    Q_OBJECT

private slots:
    void loadDialogAndManagerActions();
    void damagedLoadKeepsOtherRunsAvailable();
    void resultsPage();
    void savedDocumentPersistsAndReopensRuns();
    void savingDocumentPersistsMemoryRuns();
    void customResultsDirectoryRoundTrip();
};

void TestRunManager::loadDialogAndManagerActions()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    const SimulationRun &baseline = *simulation.runEntries().front().run;
    const QString secondPath = QDir(simulation.resultsDirectory()).filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Second")));
    QString error;
    QVERIFY(qds::io::RunFile::write(secondPath, baseline, &error));
    simulation.refreshRuns();
    QCOMPARE(simulation.runEntries().size(), 2);

    LoadRunsDialog load(&simulation);
    auto *loadTable = load.findChild<QTreeWidget *>(QStringLiteral("loadRunsTable"));
    auto *filter = load.findChild<QLineEdit *>(QStringLiteral("loadRunFilter"));
    QVERIFY(loadTable && filter);
    QCOMPARE(loadTable->topLevelItemCount(), 1);
    QCOMPARE(loadTable->topLevelItem(0)->text(0), QStringLiteral("Second"));
    filter->setText(QStringLiteral("missing"));
    QVERIFY(loadTable->topLevelItem(0)->isHidden());
    filter->clear();
    loadTable->topLevelItem(0)->setCheckState(0, Qt::Checked);
    QCOMPARE(load.selectedRunIds().size(), 1);
    load.accept();

    RunManagerDialog manager(&simulation);
    auto *table = manager.findChild<QTreeWidget *>(QStringLiteral("runManagerTable"));
    QVERIFY(table);
    QCOMPARE(table->topLevelItemCount(), 2);
    for (int index = 0; index < table->topLevelItemCount(); ++index)
        QVERIFY(!(table->topLevelItem(index)->flags() & Qt::ItemIsUserCheckable));
    QVERIFY(manager.findChildren<QToolButton *>().size() >= 8);
    QTimer::singleShot(0, &manager, [this]() {
        auto *dialog = qobject_cast<LoadRunsDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        auto *runs = dialog->findChild<QTreeWidget *>(QStringLiteral("loadRunsTable"));
        runs->topLevelItem(0)->setCheckState(0, Qt::Checked);
        dialog->findChild<QAction *>(QStringLiteral("confirmLoadRunsAction"))->trigger();
    });
    manager.findChild<QAction *>(QStringLiteral("loadRunsAction"))->trigger();
    QCOMPARE(simulation.runs().size(), 2);

    table->clearSelection();
    rowForName(table, QStringLiteral("Baseline"))->setSelected(true);
    rowForName(table, QStringLiteral("Second"))->setSelected(true);
    manager.findChild<QAction *>(QStringLiteral("unloadRunsAction"))->trigger();
    QVERIFY(simulation.runs().isEmpty());
    QCOMPARE(simulation.runEntries().size(), 2);

    table->clearSelection();
    rowForName(table, QStringLiteral("Second"))->setSelected(true);
    QTimer::singleShot(0, &manager, [this]() {
        auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->findChild<QLineEdit *>()->setText(QStringLiteral("Renamed"));
        dialog->accept();
    });
    manager.findChild<QAction *>(QStringLiteral("renameRunAction"))->trigger();
    QVERIFY(rowForName(table, QStringLiteral("Renamed")));

    table->clearSelection();
    rowForName(table, QStringLiteral("Baseline"))->setSelected(true);
    rowForName(table, QStringLiteral("Renamed"))->setSelected(true);
    QTimer::singleShot(0, &manager, [this]() {
        auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    manager.findChild<QAction *>(QStringLiteral("deleteRunsAction"))->trigger();
    QVERIFY(simulation.runEntries().isEmpty());
}

void TestRunManager::damagedLoadKeepsOtherRunsAvailable()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    QString error;
    const QString secondPath = QDir(simulation.resultsDirectory()).filePath(
        qds::io::RunFile::encodedFileName(QStringLiteral("Second")));
    QVERIFY(qds::io::RunFile::write(secondPath, *simulation.runEntries().front().run, &error));
    const QString brokenPath = QDir(simulation.resultsDirectory()).filePath(
        qds::io::RunFile::encodedFileName(QStringLiteral("Broken")));
    QFile broken(brokenPath);
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("not a zip");
    broken.close();
    simulation.refreshRuns();
    RunId brokenId = 0;
    RunId secondId = 0;
    for (const RunCatalogEntry &entry : simulation.runEntries()) {
        if (entry.displayName == QStringLiteral("Broken"))
            brokenId = entry.id;
        if (entry.displayName == QStringLiteral("Second"))
            secondId = entry.id;
    }
    QVERIFY(brokenId && secondId);
    QVERIFY(!simulation.setRunLoaded(brokenId, true, &error));

    LoadRunsDialog dialog(&simulation);
    auto *table = dialog.findChild<QTreeWidget *>(QStringLiteral("loadRunsTable"));
    QVERIFY(table);
    QTreeWidgetItem *brokenItem = rowForName(table, QStringLiteral("Broken"));
    QTreeWidgetItem *secondItem = rowForName(table, QStringLiteral("Second"));
    QVERIFY(brokenItem && secondItem);
    QVERIFY(!(brokenItem->flags() & Qt::ItemIsEnabled));
    QVERIFY(!brokenItem->text(2).isEmpty());
    secondItem->setCheckState(0, Qt::Checked);
    QCOMPARE(dialog.selectedRunIds(), QVector<RunId> {secondId});
    QVERIFY(simulation.setRunLoaded(secondId, true, &error));
    QCOMPARE(simulation.runs().size(), 2);
}

void TestRunManager::resultsPage()
{
    DocumentController document;
    createModel(document);
    SimulationController simulation(&document);
    SimulationResultsPage page(&simulation);
    auto *custom = page.findChild<QRadioButton *>(QStringLiteral("customResultsDirectory"));
    auto *path = page.findChild<QLineEdit *>(QStringLiteral("resultsDirectoryEdit"));
    QVERIFY(custom && path);
    page.load();
    QVERIFY(!custom->isChecked());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    custom->setChecked(true);
    path->setText(directory.filePath(QStringLiteral("runs")));
    QVERIFY(page.apply());
    QCOMPARE(simulation.resultsDirectory(), directory.filePath(QStringLiteral("runs")));
    custom->setChecked(true);
    path->clear();
    QTimer::singleShot(0, &page, []() {
        if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    QVERIFY(!page.apply());
}

void TestRunManager::savedDocumentPersistsAndReopensRuns()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString modelPath = directory.filePath(QStringLiteral("model.qds"));

    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    QVERIFY(document && simulation);
    QVERIFY(window.findChild<QAction *>(QStringLiteral("manageRunsAction")));
    createModel(*document);
    QVERIFY(window.saveFile(modelPath));
    runAndWait(*simulation, QStringLiteral("Baseline"));
    QCOMPARE(simulation->runEntries().size(), 1);
    QVERIFY(simulation->runEntries().front().loaded);
    QVERIFY(QFileInfo::exists(simulation->runEntries().front().filePath));
    QCOMPARE(simulation->resultsDirectory(), directory.filePath(QStringLiteral("model.runs")));

    MainWindow reopened;
    QVERIFY(reopened.openFile(modelPath));
    auto *restored = reopened.findChild<SimulationController *>();
    QVERIFY(restored);
    QCOMPARE(restored->runEntries().size(), 1);
    const RunCatalogEntry entry = restored->runEntries().front();
    QCOMPARE(entry.displayName, QStringLiteral("Baseline"));
    QVERIFY(!entry.loaded);
    QVERIFY(!entry.run);
    QCOMPARE(entry.revisionStatus, RunRevisionStatus::Unknown);
    QVERIFY(restored->runs().isEmpty());
    QString error;
    QVERIFY(restored->setRunLoaded(entry.id, true, &error));
    QCOMPARE(restored->runs().size(), 1);
    QCOMPARE(restored->runs().front().series(QStringLiteral("stock")), (QVector<double> {0.0, 1.0}));
}

void TestRunManager::savingDocumentPersistsMemoryRuns()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    MainWindow window;
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    QVERIFY(document && simulation);
    createModel(*document);
    runAndWait(*simulation, QStringLiteral("Before Save"));
    QCOMPARE(simulation->runEntries().size(), 1);
    QVERIFY(simulation->runEntries().front().filePath.isEmpty());

    const QString modelPath = directory.filePath(QStringLiteral("saved.qds"));
    QVERIFY(window.saveFile(modelPath));
    QCOMPARE(simulation->runEntries().size(), 1);
    const RunCatalogEntry &entry = simulation->runEntries().front();
    QVERIFY(!entry.filePath.isEmpty());
    QVERIFY(QFileInfo::exists(entry.filePath));
    QCOMPARE(entry.filePath, QDir(directory.filePath(QStringLiteral("saved.runs")))
        .filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Before Save"))));
}

void TestRunManager::customResultsDirectoryRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString modelPath = directory.filePath(QStringLiteral("custom.qds"));
    const QString runPath = directory.filePath(QStringLiteral("chosen-runs"));
    MainWindow window;
    auto *simulation = window.findChild<SimulationController *>();
    QVERIFY(simulation);
    QString error;
    QVERIFY(simulation->setResultsDirectory(true, runPath, &error));
    QVERIFY(window.saveFile(modelPath));

    MainWindow reopened;
    QVERIFY(reopened.openFile(modelPath));
    auto *restored = reopened.findChild<SimulationController *>();
    QVERIFY(restored);
    QVERIFY(restored->usesCustomResultsDirectory());
    QCOMPARE(restored->configuredResultsDirectory(), runPath);
    QCOMPARE(restored->resultsDirectory(), runPath);
}

QObject *createTestRunManager()
{
    return new TestRunManager;
}

#include "TestRunManager.moc"
