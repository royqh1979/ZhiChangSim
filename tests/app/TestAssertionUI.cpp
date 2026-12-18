#include "DefinitionEditorDialogs.h"
#include "DocumentController.h"
#include "EquationEditor.h"
#include "MainWindow.h"
#include "ModelPanel.h"
#include "NumericSpinBox.h"
#include "SimulationController.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTimer>

#include <QtTest>

#include <limits>

using namespace qds::core;

namespace {

void createStockFlow(DocumentController &controller, double initial = 1.0)
{
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = controller.createCloud(QPointF(300.0, 0.0));
    const EntityId flow = controller.createFlow(cloud, stock);
    controller.renameElement(stock, "Stock");
    controller.renameElement(flow, "Flow");
    controller.setInitialEquation(stock, QString::number(initial));
    controller.setEquation(flow, "0");
    controller.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
}

QTreeWidgetItem *assertionCategory(QTreeWidget *tree)
{
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        QTreeWidgetItem *item = tree->topLevelItem(index);
        if (item->text(0).startsWith(QStringLiteral("Assertions")))
            return item;
    }
    return nullptr;
}

} // namespace

class TestAssertionUI : public QObject
{
    Q_OBJECT

private slots:
    void assertionCheckingStateAndPlanReuse();
    void busyLiveInteractiveAndResetStates();
    void boundaryEditorAndUndoRedo();
    void boundaryDefinitionRevisionAndPlanRebuild();
    void assertionEditorAndControllerCommands();
    void modelPanelAssertionInteraction();
    void runtimeDiagnosticsAndStaticCheckIsolation();
};

void TestAssertionUI::assertionCheckingStateAndPlanReuse()
{
    MainWindow window;
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("assertionCheckingAction"));
    auto *runName = window.findChild<QComboBox *>(QStringLiteral("runNameCombo"));
    QVERIFY(controller && simulation && action && runName);
    createStockFlow(*controller, -1.0);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    QVERIFY(!simulation->assertionCheckingEnabled());
    QCOMPARE(action->toolTip(), QStringLiteral("When enabled, stop simulation on assertion violations"));
    const quint64 definitionRevision = controller->definitionRevision();
    const quint64 planRevision = controller->planRevision();

    action->setChecked(true);
    QVERIFY(simulation->assertionCheckingEnabled());
    QCOMPARE(controller->definitionRevision(), definitionRevision);
    QCOMPARE(controller->planRevision(), planRevision);
    runName->setCurrentText(QStringLiteral("Checked 1"));
    QVERIFY(simulation->start(runName->currentText()));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Failed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(simulation->lastRun());
    QVERIFY(!simulation->lastRun()->issues().isEmpty());
    QCOMPARE(simulation->compilationCount(), quint64(1));

    runName->setCurrentText(QStringLiteral("Checked 2"));
    QVERIFY(simulation->start(runName->currentText()));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(1));
    action->setChecked(false);
    runName->setCurrentText(QStringLiteral("Unchecked"));
    QVERIFY(simulation->start(runName->currentText()));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(2));

    action->setChecked(true);
    runName->setCurrentText(QStringLiteral("Checked 3"));
    QVERIFY(simulation->start(runName->currentText()));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(3));
    runName->setCurrentText(QStringLiteral("Checked 4"));
    QVERIFY(simulation->start(runName->currentText()));
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(simulation->compilationCount(), quint64(3));
    QCOMPARE(controller->definitionRevision(), definitionRevision);
    QCOMPARE(controller->planRevision(), planRevision);
}

void TestAssertionUI::busyLiveInteractiveAndResetStates()
{
    DocumentController document;
    createStockFlow(document);
    SimulationController simulation(&document);
    QVERIFY(simulation.setAssertionCheckingEnabled(true));
    QVERIFY(simulation.setLiveSimulationEnabled(true));
    QTRY_VERIFY(!simulation.isBusy());
    QVERIFY(!simulation.setAssertionCheckingEnabled(false));
    QVERIFY(simulation.assertionCheckingEnabled());
    QVERIFY(simulation.setLiveSimulationEnabled(false));
    QVERIFY(simulation.setInteractiveSimulationEnabled(true));
    QVERIFY(!simulation.setAssertionCheckingEnabled(false));
    QVERIFY(simulation.setInteractiveSimulationEnabled(false));
    QVERIFY(simulation.setAssertionCheckingEnabled(false));
    QVERIFY(simulation.setAssertionCheckingEnabled(true));
    simulation.reset();
    QVERIFY(!simulation.assertionCheckingEnabled());
}

void TestAssertionUI::boundaryEditorAndUndoRedo()
{
    DocumentController controller;
    createStockFlow(controller);
    const EntityId stock = controller.document().findByName("Stock")->id();
    ModelElementEditorDialog dialog(&controller, stock);
    auto *tabs = dialog.findChild<QTabWidget *>(QStringLiteral("formulaTabs"));
    auto *enabled = dialog.findChild<QCheckBox *>(QStringLiteral("boundaryCheckEnabled"));
    auto *minimumEnabled = dialog.findChild<QCheckBox *>(QStringLiteral("boundaryMinimumEnabled"));
    auto *maximumEnabled = dialog.findChild<QCheckBox *>(QStringLiteral("boundaryMaximumEnabled"));
    auto *minimum = dialog.findChild<NumericSpinBox *>(QStringLiteral("boundaryMinimum"));
    auto *maximum = dialog.findChild<NumericSpinBox *>(QStringLiteral("boundaryMaximum"));
    QVERIFY(tabs && enabled && minimumEnabled && maximumEnabled && minimum && maximum);
    QCOMPARE(tabs->count(), 3);
    QVERIFY(tabs->isTabEnabled(1));
    enabled->setChecked(true);
    minimumEnabled->setChecked(true);
    maximumEnabled->setChecked(true);
    minimum->setValue(-5.0);
    maximum->setValue(20.0);
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    QCOMPARE(*controller.document().findByName("Stock")->boundaryCheck(), (BoundaryCheck {true, -5.0, 20.0}));
    controller.undoStack().undo();
    QCOMPARE(*controller.document().findByName("Stock")->boundaryCheck(),
        (BoundaryCheck {true, 0.0, std::numeric_limits<double>::infinity()}));
    controller.undoStack().redo();
    QCOMPARE(*controller.document().findByName("Stock")->boundaryCheck(), (BoundaryCheck {true, -5.0, 20.0}));

    const EntityId variable = controller.createVariable(ElementKind::Variable, QPointF());
    controller.setEquation(variable, "2");
    ModelElementEditorDialog literalDialog(&controller, variable);
    tabs = literalDialog.findChild<QTabWidget *>(QStringLiteral("formulaTabs"));
    QVERIFY(!tabs->isTabEnabled(1));
    literalDialog.findChild<EquationEditor *>(QStringLiteral("equationEdit"))->setText(QStringLiteral("TIME"));
    QApplication::processEvents();
    QVERIFY(tabs->isTabEnabled(1));
    literalDialog.accept();
    QVERIFY(controller.document().find(variable)->kind() == ElementKind::Variable);
    QVERIFY(static_cast<const ModelElement *>(controller.document().find(variable))->boundaryCheck());

    ModelElementEditorDialog readOnly(&controller, stock);
    readOnly.setReadOnly(true);
    QVERIFY(!readOnly.findChild<QCheckBox *>(QStringLiteral("boundaryCheckEnabled"))->isEnabled());
    QVERIFY(!readOnly.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
}

void TestAssertionUI::boundaryDefinitionRevisionAndPlanRebuild()
{
    DocumentController controller;
    createStockFlow(controller);
    SimulationController simulation(&controller);
    QVERIFY(simulation.setAssertionCheckingEnabled(true));
    QVERIFY(simulation.start(QStringLiteral("Baseline")));
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.compilationCount(), quint64(1));
    const SimulationRun baseline = simulation.runs().front();

    const EntityId stock = controller.document().findByName("Stock")->id();
    quint64 definitionRevision = controller.definitionRevision();
    quint64 planRevision = controller.planRevision();
    QVector<ChangeNotification> notifications;
    connect(&controller, &DocumentController::documentChanged, &controller,
        [&notifications](const ChangeNotification &notification) { notifications.push_back(notification); });
    ElementSnapshot restricted = *controller.document().capture(stock);
    restricted.boundaryCheck = BoundaryCheck {true, 2.0, 3.0};
    QVERIFY(controller.applyDefinition(restricted));
    QCOMPARE(controller.definitionRevision(), ++definitionRevision);
    QCOMPARE(controller.planRevision(), ++planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(baseline));

    QVERIFY(simulation.start(QStringLiteral("Restricted")));
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Failed);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.compilationCount(), quint64(2));
    QVERIFY(!simulation.lastRun()->issues().isEmpty());

    controller.undoStack().undo();
    QCOMPARE(controller.definitionRevision(), ++definitionRevision);
    QCOMPARE(controller.planRevision(), ++planRevision);
    QVERIFY(simulation.start(QStringLiteral("Undone")));
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.compilationCount(), quint64(3));

    controller.undoStack().redo();
    QCOMPARE(controller.definitionRevision(), ++definitionRevision);
    QCOMPARE(controller.planRevision(), ++planRevision);
    QVERIFY(simulation.start(QStringLiteral("Redone")));
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Failed);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.compilationCount(), quint64(4));
    QVERIFY(!simulation.lastRun()->issues().isEmpty());
}

void TestAssertionUI::assertionEditorAndControllerCommands()
{
    DocumentController controller;
    createStockFlow(controller);
    AssertionEditorDialog dialog(&controller, QString());
    auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("assertionName"));
    auto *precondition = dialog.findChild<EquationEditor *>(QStringLiteral("assertionPrecondition"));
    auto *consequences = dialog.findChild<QListWidget *>(QStringLiteral("assertionConsequences"));
    auto *consequence = dialog.findChild<EquationEditor *>(QStringLiteral("assertionConsequenceEdit"));
    auto *add = dialog.findChild<QPushButton *>(QStringLiteral("addConsequenceButton"));
    QVERIFY(name && precondition && consequences && consequence && add);
    bool consequentsLabelFound = false;
    for (QLabel *label : dialog.findChildren<QLabel *>())
        consequentsLabelFound = consequentsLabelFound || label->text() == QStringLiteral("Consequents");
    QVERIFY(consequentsLabelFound);
    QCOMPARE(precondition->toolTip(),
        QStringLiteral("Optional scalar condition. Leave empty to check all consequents at every integration point."));
    QCOMPARE(consequences->toolTip(),
        QStringLiteral("All consequents must evaluate to nonzero when the precondition holds."));
    QCOMPARE(consequence->toolTip(),
        QStringLiteral("Scalar expression that must be nonzero when the precondition holds."));
    QCOMPARE(add->toolTip(), QStringLiteral("Add a consequent."));
    name->setText(QStringLiteral("Stock contract"));
    precondition->setText(QStringLiteral("TIME >= 0"));
    consequences->setCurrentRow(0);
    consequence->setText(QStringLiteral("Stock >= 0"));
    add->click();
    consequences->setCurrentRow(1);
    consequence->setText(QStringLiteral("Stock < 100"));
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    QCOMPARE(controller.document().assertions().size(), std::size_t(1));
    const ConditionalAssertion *stored = controller.document().findAssertion("stock_contract");
    QVERIFY(stored);
    QCOMPARE(stored->consequences().size(), 2);
    controller.undoStack().undo();
    QVERIFY(controller.document().assertions().empty());
    controller.undoStack().redo();
    QCOMPARE(controller.document().assertions().size(), std::size_t(1));

    AssertionEditorDialog edit(&controller, QStringLiteral("stock_contract"));
    edit.findChild<QLineEdit *>(QStringLiteral("assertionName"))->setText(QStringLiteral("Renamed contract"));
    edit.findChild<QCheckBox *>(QStringLiteral("assertionEnabled"))->setChecked(false);
    edit.accept();
    QVERIFY(!controller.document().findAssertion("stock_contract"));
    QVERIFY(!controller.document().findAssertion("renamed_contract")->enabled());
    controller.undoStack().undo();
    QVERIFY(controller.document().findAssertion("stock_contract")->enabled());
    controller.undoStack().redo();
    QVERIFY(controller.removeAssertion(QStringLiteral("renamed_contract")));
    QVERIFY(controller.document().assertions().empty());
    controller.undoStack().undo();
    QVERIFY(controller.document().findAssertion("renamed_contract"));
}

void TestAssertionUI::modelPanelAssertionInteraction()
{
    DocumentController controller;
    createStockFlow(controller);
    ConditionalAssertionData data;
    data.displayName = "Panel contract";
    data.consequences = {QStringLiteral("Stock >= 0")};
    QVERIFY(controller.defineAssertion(data));
    ModelPanel panel(&controller);
    panel.resize(400, 500);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));
    panel.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&panel));
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 7);
    QTreeWidgetItem *category = assertionCategory(tree);
    QVERIFY(category);
    QCOMPARE(category->childCount(), 1);
    QCOMPARE(category->child(0)->text(0), QStringLiteral("Panel contract"));
    QSignalSpy assertionSpy(&panel, &ModelPanel::assertionActivated);
    int elementActivations = 0;
    connect(&panel, &ModelPanel::elementActivated, &panel, [&elementActivations](EntityId) { ++elementActivations; });
    tree->scrollToItem(category->child(0));
    QApplication::processEvents();
    const QPoint position = tree->visualItemRect(category->child(0)).center();
    QCOMPARE(tree->itemAt(position), category->child(0));
    emit tree->itemDoubleClicked(category->child(0), 0);
    QCOMPARE(assertionSpy.count(), 1);
    QCOMPARE(assertionSpy.takeFirst().at(0).toString(), QStringLiteral("panel_contract"));
    QCOMPARE(elementActivations, 0);
}

void TestAssertionUI::runtimeDiagnosticsAndStaticCheckIsolation()
{
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    auto *controller = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    auto *checking = window.findChild<QAction *>(QStringLiteral("assertionCheckingAction"));
    auto *issues = window.findChild<QListWidget *>(QStringLiteral("issueList"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("issuesDock"));
    auto *checkModel = window.findChild<QAction *>(QStringLiteral("checkModelAction"));
    QVERIFY(controller && simulation && checking && issues && dock && checkModel);
    createStockFlow(*controller, -1.0);
    ConditionalAssertionData data;
    data.displayName = "Runtime contract";
    data.consequences = {QStringLiteral("Stock >= 0")};
    QVERIFY(controller->defineAssertion(data));
    checking->setChecked(true);
    QVERIFY(simulation->start(QStringLiteral("Assertion Run")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Failed);
    QTRY_VERIFY(!simulation->isBusy());
    QTRY_VERIFY(dock->isVisible());
    QVERIFY(issues->count() >= 2);
    QVERIFY(issues->item(0)->text().contains(QStringLiteral("Assertion Run")));
    QVERIFY(issues->item(0)->text().contains(QStringLiteral("time 0")));
    QVERIFY(issues->item(0)->text().contains(QStringLiteral("step 0")));
    QCOMPARE(issues->item(1)->text(),
        QStringLiteral("Run Assertion Run: [Error] Runtime contract: Assertion failed at time 0 (step 0): Stock >= 0."));

    bool editorShown = false;
    QTimer::singleShot(0, &window, [&editorShown]() {
        auto *dialog = qobject_cast<AssertionEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        editorShown = true;
        dialog->reject();
    });
    emit issues->itemDoubleClicked(issues->item(1));
    QTRY_VERIFY(editorShown);

    checkModel->trigger();
    const QString staticText = issues->count() ? issues->item(0)->text() : QString();
    QVERIFY(!staticText.isEmpty());
    checking->setChecked(false);
    QVERIFY(simulation->start(QStringLiteral("After static check")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QVERIFY(issues->count() > 0);
    QCOMPARE(issues->item(0)->text(), staticText);

    checking->setChecked(true);
    QVERIFY(simulation->start(QStringLiteral("Second assertion failure")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Failed);
    QTRY_VERIFY(!simulation->isBusy());
    checking->setChecked(false);
    QVERIFY(simulation->start(QStringLiteral("Clear old assertions")));
    QTRY_COMPARE(simulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation->isBusy());
    QCOMPARE(issues->count(), 0);

    controller->replaceDocument(Document());
    QVERIFY(!checking->isChecked());
}

QObject *createTestAssertionUI()
{
    return new TestAssertionUI;
}

#include "TestAssertionUI.moc"
