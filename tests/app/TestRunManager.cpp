#include "DocumentController.h"
#include "MainWindow.h"
#include "RunManagerDialog.h"
#include "SimulationController.h"
#include "SimulationResultsPage.h"
#include "SimulationResultsWidget.h"
#include <io/RunFile.h>

#include <QAbstractButton>
#include <QAction>
#include <QContextMenuEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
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

QListWidgetItem *runItemForId(QListWidget *list, RunId id)
{
    for (int row = 0; row < list->count(); ++row) {
        QListWidgetItem *item = list->item(row);
        if (item->data(Qt::UserRole).toULongLong() == id)
            return item;
    }
    return nullptr;
}

bool applyEnabledForRun(QListWidget *list, RunId id)
{
    QListWidgetItem *item = runItemForId(list, id);
    if (!item)
        return false;
    bool enabled = false;
    QTimer::singleShot(0, list, [list, &enabled]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        const auto *action = menu->findChild<QAction *>(QStringLiteral("applyModelParametersFromRunAction"));
        enabled = action && action->isEnabled();
        menu->close();
    });
    const QPoint position = list->visualItemRect(item).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, list->viewport()->mapToGlobal(position));
    QApplication::sendEvent(list->viewport(), &event);
    return enabled;
}

void triggerApplyForRun(QListWidget *list, RunId id)
{
    QListWidgetItem *item = runItemForId(list, id);
    QVERIFY(item);
    QTimer::singleShot(0, list, [list]() {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        auto *action = menu->findChild<QAction *>(QStringLiteral("applyModelParametersFromRunAction"));
        QVERIFY(action && action->isEnabled());
        action->trigger();
        menu->close();
    });
    const QPoint position = list->visualItemRect(item).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, list->viewport()->mapToGlobal(position));
    QApplication::sendEvent(list->viewport(), &event);
}

struct ParameterModelIds {
    EntityId rate = 0;
    EntityId stock = 0;
    EntityId flow = 0;
    EntityId fixed = 0;
    EntityId lookup = 0;
};

ParameterModelIds createParameterModel(DocumentController &document)
{
    ParameterModelIds ids;
    ids.rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(ids.rate, QStringLiteral("rate"));
    document.setEquation(ids.rate, QStringLiteral("2"));
    ids.stock = document.createVariable(ElementKind::Stock, QPointF(0.0, 150.0));
    document.renameElement(ids.stock, QStringLiteral("stock"));
    document.setInitialEquation(ids.stock, QStringLiteral("10"));
    const EntityId cloud = document.createCloud(QPointF(-150.0, 150.0));
    ids.flow = document.createFlow(cloud, ids.stock);
    document.renameElement(ids.flow, QStringLiteral("flow"));
    document.setEquation(ids.flow, QStringLiteral("1"));
    ids.fixed = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(ids.fixed, QStringLiteral("fixed"));
    document.setEquation(ids.fixed, QStringLiteral("7"));
    ids.lookup = document.createLookup(QPointF(200.0, 150.0));
    document.renameElement(ids.lookup, QStringLiteral("scale"));
    const auto base = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    const auto alternatives = base && high
        ? LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
              LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"))
        : std::nullopt;
    if (!alternatives || !document.setLookupAlternatives(ids.lookup, *alternatives))
        return {};
    for (const EntityId id : {ids.rate, ids.stock, ids.flow, ids.lookup})
        document.setModelParameter(id, true);
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    return ids;
}

}

class TestRunManager : public QObject
{
    Q_OBJECT

private slots:
    void loadDialogAndManagerActions();
    void applyModelParametersFromRun();
    void applyModelParametersRunGates();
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

void TestRunManager::applyModelParametersFromRun()
{
    DocumentController document;
    const ParameterModelIds ids = createParameterModel(document);
    SimulationController simulation(&document);
    runAndWait(simulation, QStringLiteral("Baseline"));
    const RunId baselineId = simulation.lastRunId();
    const SimulationRun baseline = simulation.runs().front();
    QCOMPARE(baseline.lookupChoices().size(), 1);
    QCOMPARE(baseline.lookupChoice(QStringLiteral("scale"))->choiceKey, QStringLiteral("base"));
    SimulationResultsWidget results(&simulation, &document);
    auto *runs = results.findChild<QListWidget *>(QStringLiteral("datasetsList"));
    auto *status = results.findChild<QLabel *>(QStringLiteral("runStatusLabel"));
    QVERIFY(runs && status);
    QVERIFY(applyEnabledForRun(runs, baselineId));

    QVERIFY(document.setModelParameterValue(ids.rate, 5.0));
    QVERIFY(document.setModelParameterValue(ids.stock, 30.0));
    QVERIFY(document.setModelParameterValue(ids.flow, 4.0));
    QVERIFY(document.setModelParameterChoice(ids.lookup, QStringLiteral("high")));
    const quint64 definitionRevision = document.definitionRevision();
    const int beforeApply = document.undoStack().count();
    QVector<ChangeNotification> notifications;
    connect(&document, &DocumentController::documentChanged, &document,
        [&notifications](const ChangeNotification &notification) { notifications.push_back(notification); });
    triggerApplyForRun(runs, baselineId);

    QCOMPARE(document.document().scalarLiteralTargetValue(ids.rate), std::optional<double>(2.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.stock), std::optional<double>(10.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.flow), std::optional<double>(1.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.fixed), std::optional<double>(7.0));
    QCOMPARE(static_cast<const Lookup *>(document.document().find(ids.lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));
    QVERIFY(document.document().isModelParameter(ids.rate));
    QVERIFY(document.document().isModelParameter(ids.stock));
    QVERIFY(document.document().isModelParameter(ids.flow));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.undoStack().count(), beforeApply + 1);
    QCOMPARE(notifications.count(), 1);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(status->text().contains(QStringLiteral("4")));
    QCOMPARE(simulation.runEntries().size(), 1);
    QCOMPARE(simulation.runEntries().front().revisionStatus, RunRevisionStatus::Current);
    QCOMPARE(baseline.literalValue(QStringLiteral("rate")), std::optional<double>(2.0));
    QCOMPARE(baseline.literalValue(QStringLiteral("stock")), std::optional<double>(10.0));
    QCOMPARE(baseline.literalValue(QStringLiteral("flow")), std::optional<double>(1.0));
    QCOMPARE(baseline.lookupChoice(QStringLiteral("scale"))->choiceKey, QStringLiteral("base"));

    document.undoStack().undo();
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.rate), std::optional<double>(5.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.stock), std::optional<double>(30.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.flow), std::optional<double>(4.0));
    QCOMPARE(static_cast<const Lookup *>(document.document().find(ids.lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));
    document.undoStack().redo();
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.rate), std::optional<double>(2.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.stock), std::optional<double>(10.0));
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.flow), std::optional<double>(1.0));
    QCOMPARE(static_cast<const Lookup *>(document.document().find(ids.lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));
    QCOMPARE(document.definitionRevision(), definitionRevision);

    const int beforeNoOp = document.undoStack().count();
    const int beforeNoOpNotifications = notifications.count();
    triggerApplyForRun(runs, baselineId);
    QCOMPARE(document.undoStack().count(), beforeNoOp);
    QCOMPARE(notifications.count(), beforeNoOpNotifications);
    QCOMPARE(status->text(), QStringLiteral("No Model Parameter values changed."));
    QVERIFY(simulation.isRunLoaded(baselineId));

    const auto invalid = document.applyModelParameterValues({{ids.rate, 9.0}},
        {{ids.lookup, QStringLiteral("missing")}});
    QVERIFY(!invalid);
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.rate), std::optional<double>(2.0));
    QCOMPARE(static_cast<const Lookup *>(document.document().find(ids.lookup))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));
    QCOMPARE(document.undoStack().count(), beforeNoOp);
    QCOMPARE(notifications.count(), beforeNoOpNotifications);
}

void TestRunManager::applyModelParametersRunGates()
{
    DocumentController document;
    const ParameterModelIds ids = createParameterModel(document);
    SimulationController simulation(&document);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    simulation.configureDocument(directory.filePath(QStringLiteral("model.qds")), false, {});
    runAndWait(simulation, QStringLiteral("Baseline"));
    const RunId baselineId = simulation.lastRunId();
    runAndWait(simulation, QStringLiteral("Second"));
    SimulationResultsWidget results(&simulation, &document);
    auto *runs = results.findChild<QListWidget *>(QStringLiteral("datasetsList"));
    QVERIFY(runs);
    QVERIFY(applyEnabledForRun(runs, baselineId));

    document.setEquation(ids.fixed, QStringLiteral("8"));
    QVERIFY(!applyEnabledForRun(runs, baselineId));
    QVERIFY(!simulation.applyModelParametersFromRun(baselineId).has_value());
    QCOMPARE(document.document().scalarLiteralTargetValue(ids.rate), std::optional<double>(2.0));

    runAndWait(simulation, QStringLiteral("Current"));
    const RunId currentId = simulation.lastRunId();
    QVERIFY(applyEnabledForRun(runs, currentId));
    QVERIFY(document.setModelParameter(ids.rate, false));
    QVERIFY(!applyEnabledForRun(runs, currentId));
    QVERIFY(!simulation.applyModelParametersFromRun(currentId).has_value());

    runAndWait(simulation, QStringLiteral("Reloadable"));
    const RunId reloadableId = simulation.lastRunId();
    QVERIFY(applyEnabledForRun(runs, reloadableId));
    QString error;
    QVERIFY(simulation.setRunLoaded(reloadableId, false, &error));
    QVERIFY(!applyEnabledForRun(runs, reloadableId));
    QVERIFY(simulation.setRunLoaded(reloadableId, true, &error));
    QCOMPARE(simulation.runEntries().front().revisionStatus, RunRevisionStatus::Unknown);
    QVERIFY(!applyEnabledForRun(runs, reloadableId));
    QVERIFY(!simulation.applyModelParametersFromRun(reloadableId).has_value());

    runAndWait(simulation, QStringLiteral("Busy source"));
    const RunId busySourceId = simulation.lastRunId();
    QVERIFY(applyEnabledForRun(runs, busySourceId));
    ExperimentSpec experiment;
    experiment.mode = ExperimentMode::MonteCarlo;
    experiment.targets = QStringList {QStringLiteral("stock")};
    experiment.sampleCount = 100000;
    QVERIFY(simulation.startExperiment(experiment));
    QVERIFY(simulation.isBusy());
    QTRY_VERIFY(!applyEnabledForRun(runs, busySourceId));
    QVERIFY(!simulation.applyModelParametersFromRun(busySourceId).has_value());
    simulation.cancel();
    QTRY_VERIFY(!simulation.isBusy());
    QTRY_VERIFY(applyEnabledForRun(runs, busySourceId));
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
