#include "DocumentController.h"
#include "SimulationController.h"
#include "SimulationIntegrationPage.h"
#include "SimulationInteractivePage.h"
#include "SimulationParametersPage.h"
#include "SimulationRandomPage.h"
#include "SimulationResultsPage.h"
#include "SimulationTimeBoundsPage.h"
#include "SimulationResultsWidget.h"
#include "SimulationTableModel.h"
#include "TimeSeriesChartWidget.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QTemporaryDir>
#include <QFont>
#include <QLabel>
#include <QLineSeries>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableView>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>

#include <algorithm>
#include <limits>
#include <utility>

using namespace qds::core;

namespace {

void createModel(DocumentController &document, double stop = 2.0)
{
    Document model;
    const EntityId stock = model.createVariable(kDefaultViewId, ElementKind::Stock, {});
    const EntityId cloud = model.createCloud(kDefaultViewId, {100.0, 0.0});
    model.createFlow(kDefaultViewId,cloud, stock);
    model.rename(stock, "Stock");
    model.setInitialEquation(stock, "0");
    model.setEquation(model.findByName("Flow1")->id(), "1");
    model.setSimulationSettings({0.0, stop, 1.0, 1.0});
    document.replaceDocument(std::move(model));
}

const RunVariableInfo &variable(const SimulationRun &run, const QString &nameKey)
{
    const auto found = std::find_if(run.variables().begin(), run.variables().end(), [&nameKey](const RunVariableInfo &info) {
        return info.nameKey() == nameKey;
    });
    return *found;
}

void waitCompleted(SimulationController &controller)
{
    QTRY_COMPARE(controller.status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!controller.isBusy());
}

class TestSimulationController : public QObject
{
    Q_OBJECT

private slots:
    void settingsDialog();
    void settingsTooltips();
    void randomSettingsPage();
    void settingsPageChangePrompt();
    void settingsUndoRedo();
    void parameterRangeUndoRedo();
    void definitionTypeUndoRedo();
    void namedRunsAndOverwrite();
    void namedRunWaitsForThreadCompletion();
    void modelParameterPlanReuse();
    void definitionAndRoleRevisionRules();
    void lookupDefinitionRevisionRules();
    void lookupAlternativesRevisionRules();
    void lookupParameterChoiceRevisionRules();
    void lookupParameterSettingsPage();
    void dataDefinitionRevisionRules();
    void revisionsAndReset();
    void compilationFailure();
    void stockDiagnosticSourceMapping();
    void externalData();
    void externalDataFailure();
    void externalDataAnalysisScopes();
    void cancellation();
    void sensitivityWorkerLifecycle();
    void missingValuePresentation();
    void resetDuringRun();
    void destructionDuringRun();
    void documentAndControllerDestruction();
};

void TestSimulationController::settingsDialog()
{
    DocumentController document;
    SettingsDialog dialog;
    auto *page = new SimulationTimeBoundsPage(&document);
    dialog.addPage(page);
    dialog.addPage(new SimulationIntegrationPage(&document));
    auto *timeStep = dialog.findChild<QDoubleSpinBox *>("timeStep");
    auto *save = dialog.findChild<QDoubleSpinBox *>("savePeriod");
    auto *start = dialog.findChild<QDoubleSpinBox *>("initialTime");
    auto *stop = dialog.findChild<QDoubleSpinBox *>("finalTime");
    auto *method = dialog.findChild<QComboBox *>("integrationMethod");
    auto *unit = dialog.findChild<QComboBox *>("timeUnit");
    auto *pages = dialog.findChild<QListWidget *>(QStringLiteral("settingsPageList"));
    QVERIFY(timeStep && save && start && stop && method && unit && pages);
    QCOMPARE(pages->count(), 2);
    QCOMPARE(pages->item(0)->text(), QStringLiteral("Time Bounds"));
    QCOMPARE(pages->item(1)->text(), QStringLiteral("Integration Method"));
    timeStep->setValue(0.5);
    QCOMPARE(save->value(), 0.5);
    start->setValue(2.0);
    stop->setValue(4.0);
    save->setValue(1.0);
    method->setCurrentIndex(1);
    unit->setCurrentText("Year");
    auto *everyStep = dialog.findChild<QCheckBox *>(QStringLiteral("savePerTimeStep"));
    QVERIFY(everyStep);
    everyStep->setChecked(true);
    QVERIFY(!save->isEnabled());
    QCOMPARE(save->value(), 0.5);
    timeStep->setValue(1.0);
    QCOMPARE(save->value(), 1.0);
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    const SimulationSettings expected {2.0, 4.0, 1.0, 1.0, IntegrationMethod::RungeKutta4, "Year", true};
    QCOMPARE(page->settings(), expected);
    QCOMPARE(document.document().simulationSettings(), expected);

    SettingsDialog invalidDialog;
    auto *invalidPage = new SimulationTimeBoundsPage(&document);
    invalidDialog.addPage(invalidPage);
    invalidDialog.addPage(new SimulationIntegrationPage(&document));
    auto *invalidSave = invalidDialog.findChild<QDoubleSpinBox *>("savePeriod");
    invalidDialog.findChild<QCheckBox *>(QStringLiteral("savePerTimeStep"))->setChecked(false);
    QVERIFY(invalidSave->isEnabled());
    invalidSave->setValue(0.75);
    invalidDialog.accept();
    QVERIFY(invalidDialog.result() != QDialog::Accepted);
    QCOMPARE(document.document().simulationSettings(), expected);
    auto *error = invalidDialog.findChild<QLabel *>("settingsError");
    QVERIFY(error && !error->isHidden());
    invalidSave->setValue(1.0);
    invalidDialog.accept();
    QCOMPARE(invalidDialog.result(), QDialog::Accepted);
    const SimulationSettings expectedAfterInvalid {2.0, 4.0, 1.0, 1.0, IntegrationMethod::RungeKutta4, "Year", false};
    QCOMPARE(document.document().simulationSettings(), expectedAfterInvalid);

    SettingsDialog cancelled;
    cancelled.addPage(new SimulationTimeBoundsPage(&document));
    cancelled.addPage(new SimulationIntegrationPage(&document));
    cancelled.findChild<QDoubleSpinBox *>("timeStep")->setValue(2.0);
    cancelled.reject();
    QCOMPARE(document.document().simulationSettings(), expectedAfterInvalid);
}

void TestSimulationController::settingsTooltips()
{
    DocumentController document;
    SimulationController simulation(&document);
    SettingsDialog dialog;
    dialog.addPage(new SimulationTimeBoundsPage(&document));
    dialog.addPage(new SimulationIntegrationPage(&document));
    dialog.addPage(new SimulationInteractivePage(&document));
    dialog.addPage(new SimulationParametersPage(&document));
    dialog.addPage(new SimulationRandomPage(&document));
    dialog.addPage(new SimulationResultsPage(&simulation));
    const QStringList controlNames {
        QStringLiteral("timeUnit"),
        QStringLiteral("initialTime"),
        QStringLiteral("finalTime"),
        QStringLiteral("timeStep"),
        QStringLiteral("savePerTimeStep"),
        QStringLiteral("savePeriod"),
        QStringLiteral("integrationMethod"),
        QStringLiteral("checkpointInterval"),
        QStringLiteral("modelParameterFilter"),
        QStringLiteral("modelParameterKindFilter"),
        QStringLiteral("modelParameterList"),
        QStringLiteral("fixedNoiseSeed"),
        QStringLiteral("noiseSeed"),
        QStringLiteral("modelCompanionDirectory"),
        QStringLiteral("customResultsDirectory"),
        QStringLiteral("resultsDirectoryEdit"),
        QStringLiteral("browseResultsDirectory")
    };
    for (const QString &name : controlNames) {
        const QWidget *control = dialog.findChild<QWidget *>(name);
        QVERIFY2(control, qPrintable(name));
        QVERIFY2(!control->toolTip().trimmed().isEmpty(), qPrintable(name));
    }
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("timeStep"))->toolTip().contains(
        QStringLiteral("0.25")));
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("checkpointInterval"))->toolTip().contains(
        QStringLiteral("1024")));
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("resultsDirectoryEdit"))->toolTip().contains(
        QStringLiteral("Relative paths")));
}

void TestSimulationController::randomSettingsPage()
{
    DocumentController document;
    SettingsDialog dialog;
    dialog.addPage(new SimulationTimeBoundsPage(&document));
    dialog.addPage(new SimulationIntegrationPage(&document));
    dialog.addPage(new SimulationRandomPage(&document));
    auto *fixed = dialog.findChild<QCheckBox *>(QStringLiteral("fixedNoiseSeed"));
    auto *seed = dialog.findChild<QSpinBox *>(QStringLiteral("noiseSeed"));
    auto *pages = dialog.findChild<QListWidget *>(QStringLiteral("settingsPageList"));
    QVERIFY(fixed && seed && pages);
    QCOMPARE(pages->count(), 3);
    QCOMPARE(pages->item(2)->text(), QStringLiteral("Random"));
    QVERIFY(!fixed->isChecked());
    QVERIFY(!seed->isEnabled());
    seed->setValue(123456);
    fixed->setChecked(true);
    QVERIFY(seed->isEnabled());
    dialog.accept();
    QCOMPARE(dialog.result(), QDialog::Accepted);
    QVERIFY(document.document().noiseSeed());
    QCOMPARE(*document.document().noiseSeed(), quint32(123456));
    document.undoStack().undo();
    QVERIFY(!document.document().noiseSeed());
    document.undoStack().redo();
    QVERIFY(document.document().noiseSeed());
    QCOMPARE(*document.document().noiseSeed(), quint32(123456));

    SettingsDialog reopened;
    reopened.addPage(new SimulationTimeBoundsPage(&document));
    reopened.addPage(new SimulationIntegrationPage(&document));
    reopened.addPage(new SimulationRandomPage(&document));
    fixed = reopened.findChild<QCheckBox *>(QStringLiteral("fixedNoiseSeed"));
    seed = reopened.findChild<QSpinBox *>(QStringLiteral("noiseSeed"));
    QVERIFY(fixed->isChecked() && seed->isEnabled());
    QCOMPARE(seed->value(), 123456);
    fixed->setChecked(false);
    QVERIFY(!seed->isEnabled());
    reopened.accept();
    QVERIFY(!document.document().noiseSeed());
    document.undoStack().undo();
    QVERIFY(document.document().noiseSeed());
    QCOMPARE(*document.document().noiseSeed(), quint32(123456));
    document.undoStack().redo();
    QVERIFY(!document.document().noiseSeed());

    SettingsDialog cancelled;
    cancelled.addPage(new SimulationTimeBoundsPage(&document));
    cancelled.addPage(new SimulationIntegrationPage(&document));
    cancelled.addPage(new SimulationRandomPage(&document));
    cancelled.findChild<QCheckBox *>(QStringLiteral("fixedNoiseSeed"))->setChecked(true);
    cancelled.reject();
    QVERIFY(!document.document().noiseSeed());
}

void TestSimulationController::settingsPageChangePrompt()
{
    DocumentController document;
    const SimulationSettings original = document.document().simulationSettings();
    SettingsDialog dialog;
    dialog.addPage(new SimulationTimeBoundsPage(&document));
    dialog.addPage(new SimulationIntegrationPage(&document));
    auto *pages = dialog.findChild<QListWidget *>(QStringLiteral("settingsPageList"));
    auto *timeStep = dialog.findChild<QDoubleSpinBox *>("timeStep");
    auto *save = dialog.findChild<QDoubleSpinBox *>("savePeriod");
    auto *method = dialog.findChild<QComboBox *>("integrationMethod");
    QVERIFY(pages && timeStep && save && method);
    timeStep->setValue(0.5);

    QTimer::singleShot(0, &dialog, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Cancel)->click();
    });
    pages->setCurrentRow(1);
    QCOMPARE(pages->currentRow(), 0);
    QCOMPARE(timeStep->value(), 0.5);
    QCOMPARE(document.document().simulationSettings(), original);

    QTimer::singleShot(0, &dialog, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Discard)->click();
    });
    pages->setCurrentRow(1);
    QCOMPARE(pages->currentRow(), 1);
    QCOMPARE(document.document().simulationSettings(), original);
    pages->setCurrentRow(0);
    QCOMPARE(timeStep->value(), original.timeStep());

    timeStep->setValue(0.5);
    save->setValue(0.75);
    QTimer::singleShot(0, &dialog, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Apply)->click();
    });
    pages->setCurrentRow(1);
    QCOMPARE(pages->currentRow(), 0);
    QVERIFY(!dialog.findChild<QLabel *>("settingsError")->isHidden());
    QCOMPARE(document.document().simulationSettings(), original);

    timeStep->setValue(0.5);
    save->setValue(1.0);
    QTimer::singleShot(0, &dialog, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Apply)->click();
    });
    pages->setCurrentRow(1);
    QCOMPARE(pages->currentRow(), 1);
    QCOMPARE(document.document().simulationSettings().timeStep(), 0.5);
    QCOMPARE(document.document().simulationSettings().savePeriod(), 1.0);

    method->setCurrentIndex(1);
    QTimer::singleShot(0, &dialog, []() {
        if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            prompt->button(QMessageBox::Apply)->click();
    });
    pages->setCurrentRow(0);
    QCOMPARE(pages->currentRow(), 0);
    QCOMPARE(document.document().simulationSettings().integrationMethod(), IntegrationMethod::RungeKutta4);
    QCOMPARE(document.document().simulationSettings().timeStep(), 0.5);
}

void TestSimulationController::settingsUndoRedo()
{
    DocumentController document;
    const SimulationSettings original = document.document().simulationSettings();
    const SimulationSettings custom {2.0, 4.0, 0.5, 1.0, IntegrationMethod::RungeKutta4, "Year"};
    QVERIFY(document.setSimulationSettings(custom));
    QCOMPARE(document.document().simulationSettings(), custom);
    QCOMPARE(document.definitionRevision(), quint64(1));
    QCOMPARE(document.planRevision(), quint64(1));
    document.undoStack().undo();
    QCOMPARE(document.document().simulationSettings(), original);
    QCOMPARE(document.definitionRevision(), quint64(2));
    QCOMPARE(document.planRevision(), quint64(2));
    document.undoStack().redo();
    QCOMPARE(document.document().simulationSettings(), custom);
    QCOMPARE(document.definitionRevision(), quint64(3));
    QCOMPARE(document.planRevision(), quint64(3));
    const int commands = document.undoStack().count();
    QVERIFY(!document.setSimulationSettings({0.0, 1.0, 0.0, 0.0}));
    QCOMPARE(document.document().simulationSettings(), custom);
    QCOMPARE(document.definitionRevision(), quint64(3));
    QCOMPARE(document.planRevision(), quint64(3));
    QCOMPARE(document.undoStack().count(), commands);
}

void TestSimulationController::parameterRangeUndoRedo()
{
    DocumentController document;
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF());
    document.setEquation(rate, "2");
    QVERIFY(document.setModelParameter(rate, true));
    const quint64 definitionRevision = document.definitionRevision();
    const quint64 planRevision = document.planRevision();
    const SimulationRange range {0.0, 10.0, 0.5};
    QVERIFY(document.setParameterRange(rate, range));
    const auto *model = static_cast<const ModelElement *>(document.document().find(rate));
    QVERIFY(model->parameterRange());
    QCOMPARE(*model->parameterRange(), range);
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    document.undoStack().undo();
    QVERIFY(model->parameterRange());
    QCOMPARE(*model->parameterRange(), (SimulationRange {0.0, 4.0, 0.02}));
    document.undoStack().redo();
    QVERIFY(model->parameterRange());
    QCOMPARE(*model->parameterRange(), range);
    QVERIFY(!document.setParameterRange(rate, SimulationRange {0.0, 10.0, 0.0}));
}

void TestSimulationController::definitionTypeUndoRedo()
{
    DocumentController document;
    const EntityId id = document.createVariable(ElementKind::Variable, QPointF(23.0, 37.0));
    document.renameElement(id, "Definition");
    document.setEquation(id, "2 + 3");
    const int initialCommands = document.undoStack().count();
    const quint64 definitionRevision = document.definitionRevision();
    const quint64 planRevision = document.planRevision();

    ElementSnapshot data = *document.document().capture(id);
    data.kind = ElementKind::Data;
    data.boundaryCheck.reset();
    data.dataInterpolation = DataInterpolationMode::HoldBackward;
    QVERIFY(document.applyDefinition(data));
    QCOMPARE(document.undoStack().count(), initialCommands + 1);
    QVERIFY(document.definitionRevision() > definitionRevision);
    QVERIFY(document.planRevision() > planRevision);
    QVERIFY(dynamic_cast<const DataVariable *>(document.document().find(id)));
    document.undoStack().undo();
    QVERIFY(dynamic_cast<const Variable *>(document.document().find(id)));
    QCOMPARE(static_cast<const ModelElement *>(document.document().find(id))->equation(), QStringLiteral("2 + 3"));
    document.undoStack().redo();
    QVERIFY(dynamic_cast<const DataVariable *>(document.document().find(id)));
    QCOMPARE(*document.document().capture(id), data);

    const int beforeNoOp = document.undoStack().count();
    const quint64 noOpRevision = document.definitionRevision();
    QVERIFY(document.applyDefinition(data));
    QCOMPARE(document.undoStack().count(), beforeNoOp);
    QCOMPARE(document.definitionRevision(), noOpRevision);

    ElementSnapshot raw = data;
    raw.equation.clear();
    raw.rawSeries = *DataSeries::create({0.0, 1.0}, {2.0, 3.0});
    QVERIFY(document.applyDefinition(raw));
    ElementSnapshot lookup = raw;
    lookup.kind = ElementKind::Lookup;
    lookup.dataInterpolation = DataInterpolationMode::Interpolate;
    lookup.rawSeries = {};
    const auto lookupDefinition = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    QVERIFY(lookupDefinition);
    lookup.lookup.reset();
    lookup.lookupAlternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("default"), QStringLiteral("Default"), *lookupDefinition)},
        QStringLiteral("default"));
    QVERIFY(document.applyDefinition(lookup));
    QVERIFY(dynamic_cast<const Lookup *>(document.document().find(id)));
    document.undoStack().undo();
    QCOMPARE(*document.document().capture(id), raw);
    document.undoStack().redo();
    QCOMPARE(*document.document().capture(id), lookup);
}

void TestSimulationController::namedRunsAndOverwrite()
{
    DocumentController document;
    createModel(document);
    SimulationController controller(&document);
    QSignalSpy terminated(&controller, &SimulationController::runTerminated);

    QVERIFY(controller.start("equilib"));
    waitCompleted(controller);
    QCOMPARE(terminated.count(), 1);
    QCOMPARE(controller.runs().size(), 1);
    QCOMPARE(controller.lastRunName(), QStringLiteral("equilib"));
    QCOMPARE(controller.lastRun()->status(), SimulationRunStatus::Completed);
    const SimulationRun equilibrium = controller.runs().front();
    QVERIFY(!equilibrium.series("stock").isEmpty());
    QCOMPARE(equilibrium.series("stock"), (QVector<double> {0.0, 1.0, 2.0}));
    QVERIFY(controller.isRunLoaded(equilibrium.id()));

    QVERIFY(controller.start("growth"));
    waitCompleted(controller);
    QCOMPARE(controller.runs().size(), 2);
    QCOMPARE(controller.runs().front().name(), QStringLiteral("growth"));
    QVERIFY(controller.isRunLoaded(controller.runs().front().id()));
    QVERIFY(controller.isRunLoaded(equilibrium.id()));

    QSignalSpy errors(&controller, &SimulationController::errorOccurred);
    QVERIFY(!controller.start("equilib"));
    QCOMPARE(errors.count(), 1);
    QCOMPARE(controller.runs().size(), 2);

    const RunId oldId = equilibrium.id();
    QVERIFY(controller.start("equilib", true));
    waitCompleted(controller);
    QCOMPARE(controller.runs().size(), 2);
    const QVector<SimulationRun> runs = controller.runs();
    const auto replaced = std::find_if(runs.begin(), runs.end(), [](const SimulationRun &run) {
        return run.name() == "equilib";
    });
    QVERIFY(replaced != runs.end());
    QVERIFY(replaced->id() != oldId);
    QVERIFY(replaced->id() > oldId);
    QVERIFY(controller.isRunLoaded(replaced->id()));
    QVERIFY(!equilibrium.series("stock").isEmpty());
    QCOMPARE(equilibrium.series("stock"), (QVector<double> {0.0, 1.0, 2.0}));
}

void TestSimulationController::namedRunWaitsForThreadCompletion()
{
    DocumentController document;
    createModel(document);
    SimulationController controller(&document);
    int completedRuns = 0;
    bool busyAtTermination = false;
    connect(&controller, &SimulationController::runTerminated, &controller,
        [&completedRuns, &busyAtTermination, &controller](const std::shared_ptr<const SimulationRun> &run) {
            if (run->status() != SimulationRunStatus::Completed)
                return;
            ++completedRuns;
            busyAtTermination = controller.isBusy();
        });

    QVERIFY(controller.start("first"));
    QTRY_COMPARE(completedRuns, 1);
    QVERIFY(busyAtTermination);
    QTRY_VERIFY(!controller.isBusy());
    QVERIFY(controller.start("second"));
    QTRY_COMPARE(completedRuns, 2);
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.runs().size(), 2);
}

void TestSimulationController::modelParameterPlanReuse()
{
    Document model;
    const EntityId initial = model.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId rate = model.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = model.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = model.createCloud(kDefaultViewId);
    const EntityId flow = model.createFlow(kDefaultViewId,cloud, stock);
    model.rename(initial, "start_value");
    model.rename(rate, "rate");
    model.rename(stock, "stock");
    model.setEquation(initial, "2");
    model.setModelParameter(initial, true);
    model.setEquation(rate, "3");
    model.setModelParameter(rate, true);
    model.setInitialEquation(stock, "start_value");
    model.setEquation(flow, "rate");
    model.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    DocumentController document;
    document.replaceDocument(std::move(model));
    const quint64 originalPlanRevision = document.planRevision();
    const quint64 originalModelDefinitionRevision = document.definitionRevision();
    SimulationController controller(&document);

    QVERIFY(controller.start("first"));
    waitCompleted(controller);
    QCOMPARE(controller.compilationCount(), quint64(1));
    const SimulationRun original = controller.runs().front();
    QCOMPARE(original.series("stock"), (QVector<double> {2.0, 5.0, 8.0}));
    QVERIFY(controller.start("repeat"));
    waitCompleted(controller);
    QCOMPARE(controller.compilationCount(), quint64(1));

    QVERIFY(document.setModelParameterValue(initial, 3.0));
    QVERIFY(document.setModelParameterValue(rate, 4.0));
    QCOMPARE(document.planRevision(), originalPlanRevision);
    QCOMPARE(document.definitionRevision(), originalModelDefinitionRevision);
    QVERIFY(!controller.isOutdated(original));
    QVERIFY(!document.setModelParameterValue(stock, 10.0));
    QVERIFY(!document.setModelParameterValue(rate, std::numeric_limits<double>::infinity()));
    QVERIFY(controller.start("changed"));
    waitCompleted(controller);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(1));
    const SimulationRun changed = controller.runs().front();
    QCOMPARE(changed.series("stock"), (QVector<double> {3.0, 7.0, 11.0}));
    QCOMPARE(changed.literalValue("rate").value_or(0.0), 4.0);
    QCOMPARE(original.series("stock"), (QVector<double> {2.0, 5.0, 8.0}));
    QCOMPARE(original.literalValue("rate").value_or(0.0), 3.0);
    document.undoStack().undo();
    QCOMPARE(document.planRevision(), originalPlanRevision);
    QCOMPARE(document.document().findByName("rate")->equation(), QStringLiteral("3"));
    document.undoStack().redo();
    QCOMPARE(document.planRevision(), originalPlanRevision);
    QCOMPARE(document.document().findByName("rate")->equation(), QStringLiteral("4"));

    document.setEquation(flow, "rate * 2");
    QCOMPARE(document.planRevision(), originalPlanRevision + 1);
    QVERIFY(controller.start("structural"));
    waitCompleted(controller);
    QCOMPARE(controller.compilationCount(), quint64(2));
    QCOMPARE(controller.lastRun()->series("stock"), (QVector<double> {3.0, 11.0, 19.0}));
    document.undoStack().undo();
    QCOMPARE(document.planRevision(), originalPlanRevision + 2);
    QVERIFY(controller.start("undone"));
    waitCompleted(controller);
    QCOMPARE(controller.compilationCount(), quint64(3));
    QCOMPARE(controller.lastRun()->series("stock"), changed.series("stock"));
}

void TestSimulationController::definitionAndRoleRevisionRules()
{
    DocumentController document;
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(rate, QStringLiteral("rate"));
    document.setEquation(rate, QStringLiteral("2"));
    QVERIFY(document.setModelParameter(rate, true));
    const EntityId fixed = document.createVariable(ElementKind::Variable, QPointF(150.0, 0.0));
    document.renameElement(fixed, QStringLiteral("fixed"));
    document.setEquation(fixed, QStringLiteral("3"));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(300.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("rate * fixed"));
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));

    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Baseline")));
    waitCompleted(simulation);
    const SimulationRun baseline = simulation.runs().front();
    quint64 definitionRevision = document.definitionRevision();
    quint64 planRevision = document.planRevision();
    QVector<ChangeNotification> notifications;
    connect(&document, &DocumentController::documentChanged, &document,
        [&notifications](const ChangeNotification &notification) { notifications.push_back(notification); });

    QVERIFY(document.setModelParameterValue(rate, 4.0));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.isEmpty());
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(!simulation.isOutdated(baseline));

    QVERIFY(document.setModelParameterValue(rate, 4.0));
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);

    QVERIFY(document.setParameterRange(rate, SimulationRange {0.0, 10.0, 0.5}));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);

    QVERIFY(document.setModelParameter(rate, false));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(baseline));

    QVERIFY(document.setModelParameter(rate, true));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);

    document.setEquation(fixed, QStringLiteral("3.0"));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);

    document.setEquation(fixed, QStringLiteral("4"));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(baseline));

    QVERIFY(simulation.start(QStringLiteral("Fixed value")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {16.0, 16.0, 16.0}));
    const SimulationRun fixedValueRun = simulation.runs().front();

    ElementSnapshot combined = *document.document().capture(fixed);
    combined.modelParameter = true;
    combined.equation = QStringLiteral("5");
    combined.parameterRange = SimulationRange {0.0, 10.0, 0.5};
    QVERIFY(document.applyDefinition(combined));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(fixedValueRun));

    QVERIFY(simulation.start(QStringLiteral("Role and value")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {20.0, 20.0, 20.0}));
    const SimulationRun combinedRun = simulation.runs().front();

    QVERIFY(document.setModelParameterValue(fixed, 6.0));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(!simulation.isOutdated(combinedRun));

    document.setEquation(output, QStringLiteral("rate * fixed + 1"));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), ++planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(combinedRun));
    QVERIFY(simulation.start(QStringLiteral("Structural")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(2));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {25.0, 25.0, 25.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), ++planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
}

void TestSimulationController::lookupDefinitionRevisionRules()
{
    DocumentController document;
    const EntityId table = document.createLookup(QPointF());
    document.renameElement(table, QStringLiteral("Rate Table"));
    const auto initial = LookupDefinition::create({0.0, 2.0}, {0.0, 4.0}, LookupKind::Continuous);
    const auto changed = LookupDefinition::create({0.0, 2.0}, {0.0, 6.0}, LookupKind::Continuous);
    QVERIFY(initial && changed);
    QVERIFY(document.setLookup(table, initial));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("\"Rate Table\"(TIME)"));
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));

    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Baseline")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 2.0, 4.0}));
    const SimulationRun baseline = simulation.runs().front();
    quint64 definitionRevision = document.definitionRevision();
    quint64 planRevision = document.planRevision();
    QVector<ChangeNotification> notifications;
    connect(&document, &DocumentController::documentChanged, &document,
        [&notifications](const ChangeNotification &notification) { notifications.push_back(notification); });

    QVERIFY(document.setLookup(table, initial));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);
    QVERIFY(!simulation.isOutdated(baseline));

    QVERIFY(document.setLookup(table, changed));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(baseline));
    QVERIFY(simulation.start(QStringLiteral("Changed")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 3.0, 6.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.start(QStringLiteral("Undone")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), baseline.series(QStringLiteral("output")));

    document.undoStack().redo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Redone")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 3.0, 6.0}));

    const auto discrete = LookupDefinition::create({0.0, 1.0, 2.0}, {0.0, 3.0, 3.0}, LookupKind::Discrete);
    QVERIFY(discrete);
    QVERIFY(document.setLookup(table, *discrete));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Discrete")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 3.0, 3.0}));

    DocumentController inlineDocument;
    const EntityId inlined = inlineDocument.createVariable(ElementKind::Variable, QPointF());
    inlineDocument.renameElement(inlined, QStringLiteral("output"));
    inlineDocument.setEquation(inlined, QStringLiteral("TIME"));
    const auto inlineInitial = LookupDefinition::create({0.0, 2.0}, {0.0, 4.0}, LookupKind::Continuous);
    const auto inlineChanged = LookupDefinition::create({0.0, 2.0}, {0.0, 8.0}, LookupKind::Continuous);
    QVERIFY(inlineInitial && inlineChanged);
    quint64 inlineDefinitionRevision = inlineDocument.definitionRevision();
    quint64 inlinePlanRevision = inlineDocument.planRevision();
    QVERIFY(inlineDocument.setLookup(inlined, inlineInitial));
    QCOMPARE(inlineDocument.definitionRevision(), ++inlineDefinitionRevision);
    QCOMPARE(inlineDocument.planRevision(), ++inlinePlanRevision);
    QVERIFY(inlineDocument.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));
    ++inlineDefinitionRevision;
    ++inlinePlanRevision;
    SimulationController inlineSimulation(&inlineDocument);
    QVERIFY(inlineSimulation.start(QStringLiteral("Baseline")));
    waitCompleted(inlineSimulation);
    QCOMPARE(inlineSimulation.compilationCount(), quint64(1));
    const SimulationRun inlineBaseline = inlineSimulation.runs().front();
    QCOMPARE(inlineBaseline.series(QStringLiteral("output")), (QVector<double> {0.0, 2.0, 4.0}));

    QVERIFY(inlineDocument.setLookup(inlined, inlineChanged));
    QCOMPARE(inlineDocument.definitionRevision(), ++inlineDefinitionRevision);
    QCOMPARE(inlineDocument.planRevision(), inlinePlanRevision);
    QVERIFY(inlineSimulation.isOutdated(inlineBaseline));
    QVERIFY(inlineSimulation.start(QStringLiteral("Changed")));
    waitCompleted(inlineSimulation);
    QCOMPARE(inlineSimulation.compilationCount(), quint64(1));
    QCOMPARE(inlineSimulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 4.0, 8.0}));

    QVERIFY(inlineDocument.setLookup(inlined, std::nullopt));
    QCOMPARE(inlineDocument.definitionRevision(), ++inlineDefinitionRevision);
    QCOMPARE(inlineDocument.planRevision(), ++inlinePlanRevision);
    QVERIFY(inlineSimulation.start(QStringLiteral("Removed")));
    waitCompleted(inlineSimulation);
    QCOMPARE(inlineSimulation.compilationCount(), quint64(2));
    QCOMPARE(inlineSimulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 1.0, 2.0}));
}

void TestSimulationController::lookupAlternativesRevisionRules()
{
    DocumentController document;
    const EntityId table = document.createLookup(QPointF());
    document.renameElement(table, QStringLiteral("Rate Table"));
    const auto base = LookupDefinition::create({0.0, 2.0}, {0.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0, 2.0}, {4.0, 6.0, 6.0}, LookupKind::Discrete);
    QVERIFY(base && high);
    const QVector<LookupAlternative> choices {
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)
    };
    const auto baseAlternatives = LookupAlternatives::create(choices, QStringLiteral("base"));
    QVERIFY(baseAlternatives);
    QVERIFY(document.setLookupAlternatives(table, *baseAlternatives));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("\"Rate Table\"(TIME)"));
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));

    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Baseline")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 1.0, 2.0}));
    const SimulationRun baseline = simulation.runs().front();
    quint64 definitionRevision = document.definitionRevision();
    const quint64 planRevision = document.planRevision();

    QVERIFY(document.setLookupAlternatives(table, *baseAlternatives));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!simulation.isOutdated(baseline));

    const auto highAlternatives = LookupAlternatives::create(choices, QStringLiteral("high"));
    QVERIFY(highAlternatives);
    QVERIFY(document.setLookupAlternatives(table, *highAlternatives));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.isOutdated(baseline));
    QVERIFY(simulation.start(QStringLiteral("High")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {4.0, 6.0, 6.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Undone")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), baseline.series(QStringLiteral("output")));

    document.undoStack().redo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVector<LookupAlternative> renamedChoices = choices;
    renamedChoices[0] = LookupAlternative(QStringLiteral("base"), QStringLiteral("Baseline"), *base);
    const auto renamed = LookupAlternatives::create(renamedChoices, QStringLiteral("high"));
    QVERIFY(renamed);
    QVERIFY(document.setLookupAlternatives(table, *renamed));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Renamed")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {4.0, 6.0, 6.0}));
}

void TestSimulationController::lookupParameterChoiceRevisionRules()
{
    DocumentController document;
    const EntityId table = document.createLookup(QPointF());
    document.renameElement(table, QStringLiteral("Rate Table"));
    const auto base = LookupDefinition::create({0.0, 2.0}, {0.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 2.0}, {4.0, 8.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && document.setLookupAlternatives(table, *alternatives));
    QVERIFY(document.setModelParameter(table, true));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("\"Rate Table\"(TIME)"));
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 1.0, 1.0}));

    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Base")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {0.0, 1.0, 2.0}));
    const SimulationRun baseline = simulation.runs().front();
    const quint64 definitionRevision = document.definitionRevision();
    const quint64 planRevision = document.planRevision();
    const int commandCount = document.undoStack().count();

    QVERIFY(document.setModelParameterChoice(table, QStringLiteral("base")));
    QCOMPARE(document.undoStack().count(), commandCount);
    QVERIFY(document.setModelParameterChoice(table, QStringLiteral("high")));
    QCOMPARE(document.undoStack().count(), commandCount + 1);
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!simulation.isOutdated(baseline));
    QVERIFY(simulation.start(QStringLiteral("High")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), (QVector<double> {4.0, 6.0, 8.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));
    document.undoStack().redo();
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));

    QVERIFY(document.setModelParameter(table, false));
    QCOMPARE(document.definitionRevision(), definitionRevision + 1);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.isOutdated(*simulation.lastRun()));
}

void TestSimulationController::lookupParameterSettingsPage()
{
    DocumentController document;
    const EntityId table = document.createLookup(QPointF());
    document.renameElement(table, QStringLiteral("Rate Table"));
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {2.0, 4.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && document.setLookupAlternatives(table, *alternatives));
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF());
    document.setEquation(rate, QStringLiteral("2"));

    SettingsDialog dialog;
    auto *page = new SimulationParametersPage(&document);
    dialog.addPage(page);
    auto *tree = page->findChild<QTreeWidget *>(QStringLiteral("modelParameterList"));
    QVERIFY(tree);
    QTreeWidgetItem *lookupGroup = nullptr;
    QTreeWidgetItem *numericGroup = nullptr;
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        QTreeWidgetItem *group = tree->topLevelItem(index);
        if (group->text(0) == QStringLiteral("Lookup Tables"))
            lookupGroup = group;
        if (group->text(0) == QStringLiteral("Literal Variables"))
            numericGroup = group;
    }
    QVERIFY(lookupGroup && numericGroup);
    QCOMPARE(lookupGroup->childCount(), 1);
    QTreeWidgetItem *item = lookupGroup->child(0);
    QCOMPARE(item->text(1), QStringLiteral("Base"));
    QVERIFY(page->findChildren<QComboBox *>(QStringLiteral("modelParameterLookupChoice")).isEmpty());

    item->setCheckState(0, Qt::Checked);
    const auto combos = page->findChildren<QComboBox *>(QStringLiteral("modelParameterLookupChoice"));
    QCOMPARE(combos.size(), 1);
    QComboBox *choice = combos.front();
    QCOMPARE(choice->count(), 2);
    choice->setCurrentIndex(1);
    emit choice->activated(1);
    QVERIFY(!document.document().isModelParameter(table));
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("base"));

    QCOMPARE(item->checkState(0), Qt::Checked);
    QCOMPARE(static_cast<EntityId>(item->data(0, Qt::UserRole).toULongLong()), table);
    QCOMPARE(dialog.pageCount(), 1);
    QVERIFY(dialog.applyPages());
    QVERIFY(document.document().isModelParameter(table));
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));

    page->load();
    QCOMPARE(page->findChildren<QComboBox *>(QStringLiteral("modelParameterLookupChoice")).size(), 1);
    lookupGroup = tree->topLevelItem(tree->topLevelItemCount() - 1);
    numericGroup = tree->topLevelItem(0);
    item = lookupGroup->child(0);
    choice = page->findChildren<QComboBox *>(QStringLiteral("modelParameterLookupChoice")).front();
    choice->setCurrentIndex(0);
    emit choice->activated(0);
    item->setCheckState(0, Qt::Unchecked);
    QVERIFY(dialog.applyPages());
    QVERIFY(!document.document().isModelParameter(table));
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));

    auto *filter = page->findChild<QComboBox *>(QStringLiteral("modelParameterKindFilter"));
    filter->setCurrentIndex(filter->count() - 1);
    QVERIFY(!lookupGroup->isHidden());
    QVERIFY(numericGroup->isHidden());

    item->setCheckState(0, Qt::Checked);
    choice = page->findChildren<QComboBox *>(QStringLiteral("modelParameterLookupChoice")).front();
    choice->setCurrentIndex(0);
    emit choice->activated(0);
    dialog.reject();
    QVERIFY(!document.document().isModelParameter(table));
    QCOMPARE(dynamic_cast<const Lookup *>(document.document().find(table))->alternatives().defaultChoiceKey(),
        QStringLiteral("high"));
}

void TestSimulationController::dataDefinitionRevisionRules()
{
    DocumentController document;
    const EntityId input = document.createVariable(ElementKind::Data, QPointF());
    document.renameElement(input, QStringLiteral("input"));
    const auto initial = DataSeries::create({0.0, 1.0, 2.0}, {10.0, 20.0, 40.0});
    const auto changed = DataSeries::create({0.0, 1.0, 2.0}, {20.0, 40.0, 80.0});
    QVERIFY(initial && changed);
    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *initial));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("input"));
    QVERIFY(document.setSimulationSettings({0.0, 2.0, 0.5, 0.5}));

    SimulationController simulation(&document);
    QVERIFY(simulation.start(QStringLiteral("Baseline")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")),
        (QVector<double> {10.0, 15.0, 20.0, 30.0, 40.0}));
    const SimulationRun baseline = simulation.runs().front();
    quint64 definitionRevision = document.definitionRevision();
    quint64 planRevision = document.planRevision();
    QVector<ChangeNotification> notifications;
    connect(&document, &DocumentController::documentChanged, &document,
        [&notifications](const ChangeNotification &notification) { notifications.push_back(notification); });

    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *initial));
    QCOMPARE(document.definitionRevision(), definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(!notifications.back().modelDefinitionChanged);
    QVERIFY(!notifications.back().evaluationRequired);
    QVERIFY(!simulation.isOutdated(baseline));

    QCOMPARE(simulation.dataPreparationCount(), quint64(1));
    QVERIFY(document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *changed));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(baseline));
    QVERIFY(simulation.start(QStringLiteral("Changed series")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(2));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")),
        (QVector<double> {20.0, 30.0, 40.0, 60.0, 80.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Undone series")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(3));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), baseline.series(QStringLiteral("output")));

    document.undoStack().redo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Redone series")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(4));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")),
        (QVector<double> {20.0, 30.0, 40.0, 60.0, 80.0}));
    const SimulationRun changedSeriesRun = simulation.runs().front();

    ElementSnapshot holdBackward = *document.document().capture(input);
    holdBackward.dataInterpolation = DataInterpolationMode::HoldBackward;
    QVERIFY(document.applyDefinition(holdBackward));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(notifications.back().modelDefinitionChanged);
    QVERIFY(notifications.back().evaluationRequired);
    QVERIFY(simulation.isOutdated(changedSeriesRun));
    QVERIFY(simulation.start(QStringLiteral("Changed interpolation")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(5));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")),
        (QVector<double> {20.0, 20.0, 40.0, 40.0, 80.0}));

    document.undoStack().undo();
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), planRevision);
    QVERIFY(simulation.start(QStringLiteral("Undone interpolation")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(6));
    QCOMPARE(simulation.lastRun()->series(QStringLiteral("output")), changedSeriesRun.series(QStringLiteral("output")));

    QVERIFY(simulation.start(QStringLiteral("Unchanged")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(simulation.dataPreparationCount(), quint64(6));

    QVERIFY(document.setDataDefinition(input, QStringLiteral("1"), DataInterpolationMode::Raw, {}));
    QCOMPARE(document.definitionRevision(), ++definitionRevision);
    QCOMPARE(document.planRevision(), ++planRevision);
    QVERIFY(simulation.start(QStringLiteral("Structural data change")));
    waitCompleted(simulation);
    QCOMPARE(simulation.compilationCount(), quint64(2));
    QCOMPARE(simulation.dataPreparationCount(), quint64(7));
}

void TestSimulationController::revisionsAndReset()
{
    DocumentController document;
    createModel(document);
    SimulationController controller(&document);
    controller.start("initial");
    waitCompleted(controller);
    const SimulationRun run = controller.runs().front();
    QVERIFY(!controller.isOutdated(run));

    const EntityId stock = document.document().findByName("Stock")->id();
    document.moveElements({{stock, QPointF(50.0, 50.0)}});
    document.setFontStyle(stock, QFont("Arial", 18));
    document.setComment(stock, "Documentation only");
    QVERIFY(!controller.isOutdated(run));

    document.setEquation(document.document().findByName("Flow1")->id(), "2");
    QVERIFY(controller.isOutdated(run));
    QCOMPARE(run.series("stock"), (QVector<double> {0.0, 1.0, 2.0}));
    document.undoStack().undo();
    QVERIFY(controller.isOutdated(run));

    document.setUnit(stock, "rabbit");
    QVERIFY(controller.isOutdated(run));
    QCOMPARE(variable(run, "stock").unit(), QString());

    document.replaceDocument(Document());
    QCOMPARE(controller.status(), SimulationSessionStatus::Idle);
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.lastRun());
}

void TestSimulationController::compilationFailure()
{
    DocumentController document;
    SimulationController controller(&document);
    QSignalSpy errors(&controller, &SimulationController::errorOccurred);
    QVERIFY(!controller.start("  "));
    QCOMPARE(errors.count(), 1);

    document.createVariable(ElementKind::Stock, QPointF());
    QSignalSpy failures(&controller, &SimulationController::compilationFailed);
    QVERIFY(!controller.start("invalid"));
    QCOMPARE(controller.status(), SimulationSessionStatus::Failed);
    QCOMPARE(failures.count(), 1);
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.isBusy());
}

void TestSimulationController::stockDiagnosticSourceMapping()
{
    Document model;
    const EntityId variable = model.createVariable(kDefaultViewId, ElementKind::Variable);
    model.rename(variable, "Variable1");
    model.setEquation(variable, "144");
    const EntityId stock = model.createVariable(kDefaultViewId, ElementKind::Stock);
    model.rename(stock, "Stock1");
    const EntityId cloud = model.createCloud(kDefaultViewId);
    const EntityId flow = model.createFlow(kDefaultViewId,cloud, stock);
    model.setEquation(flow, "Variable1*Stock1");
    DocumentController document;
    document.replaceDocument(std::move(model));
    SimulationController controller(&document);
    QSignalSpy failures(&controller, &SimulationController::compilationFailed);
    QVERIFY(!controller.start("invalid"));
    QCOMPARE(failures.count(), 1);
    const QVector<ModelIssue> issues = qvariant_cast<QVector<ModelIssue>>(failures.first().first());
    QCOMPARE(issues.size(), 1);
    QCOMPARE(issues.front().elementNameKey, QStringLiteral("stock1"));
    QCOMPARE(issues.front().code, QStringLiteral("missing-stock-initial-formula"));
    QCOMPARE(issues.front().message, QStringLiteral("Stock has no initial value formula."));
}

void TestSimulationController::externalData()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath("input.csv"));
    QByteArray content("Time,0,1\nData,3,5\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
    file.close();

    Document model;
    const EntityId input = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(input, "input");
    model.setEquation(input, "GET_DIRECT_DATA('input.csv', '', '1', 'B2')");
    const EntityId table = model.createLookup(kDefaultViewId);
    model.rename(table, "scale");
    const auto initial = LookupDefinition::create({0.0, 5.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto changed = LookupDefinition::create({0.0, 5.0}, {3.0, 3.0}, LookupKind::Continuous);
    QVERIFY(initial && changed);
    model.setLookup(table, *initial);
    const EntityId scaled = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(scaled, "scaled");
    model.setEquation(scaled, "scale(input)");
    const EntityId manual = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(manual, "manual");
    const auto initialManual = DataSeries::create({0.0, 1.0}, {1.0, 2.0});
    const auto changedManual = DataSeries::create({0.0, 1.0}, {10.0, 20.0});
    QVERIFY(initialManual && changedManual);
    model.setRawSeries(manual, *initialManual);
    const EntityId combined = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(combined, "combined");
    model.setEquation(combined, "input + manual");
    model.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    DocumentController document;
    document.replaceDocument(std::move(model));
    SimulationController controller(&document);
    QVERIFY(controller.start("external", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {3.0, 5.0}));
    QCOMPARE(controller.lastRun()->series("combined"), (QVector<double> {4.0, 7.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(1));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(1));
    QCOMPARE(controller.externalFileReadCount(), quint64(1));

    content = "Time,0,1\nData,100,200\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(document.setLookup(table, *changed));
    QVERIFY(controller.start("changed lookup", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {100.0, 200.0}));
    QCOMPARE(controller.lastRun()->series("combined"), (QVector<double> {101.0, 202.0}));
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(2));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(2));
    QCOMPARE(controller.externalFileReadCount(), quint64(2));
    const SimulationRun previous = *controller.lastRun();

    QVERIFY(controller.start("unchanged", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), previous.series("input"));
    QCOMPARE(controller.dataPreparationCount(), quint64(3));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(3));

    QVERIFY(document.setDataDefinition(manual, QString(), DataInterpolationMode::Interpolate, *changedManual));
    QVERIFY(controller.start("changed manual", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {100.0, 200.0}));
    QCOMPARE(controller.lastRun()->series("combined"), (QVector<double> {110.0, 220.0}));
    QCOMPARE(controller.dataPreparationCount(), quint64(4));
    QCOMPARE(previous.series("combined"), (QVector<double> {101.0, 202.0}));

    QVERIFY(document.setDataDefinition(input, QStringLiteral("GET_DIRECT_DATA('input.csv', ',', '1', 'B2')"),
        DataInterpolationMode::Interpolate, {}));
    QVERIFY(controller.start("structural source", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {100.0, 200.0}));
    QCOMPARE(controller.compilationCount(), quint64(2));
    QCOMPARE(controller.dataPreparationCount(), quint64(5));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(5));
    QCOMPARE(controller.externalFileReadCount(), quint64(5));

    DocumentController noExternalDocument;
    createModel(noExternalDocument);
    SimulationController noExternal(&noExternalDocument);
    QVERIFY(noExternal.start("baseline"));
    waitCompleted(noExternal);
    QCOMPARE(noExternal.dataPreparationCount(), quint64(1));
    QCOMPARE(noExternal.externalDataAnalysisCount(), quint64(1));
    QCOMPARE(noExternal.externalFileReadCount(), quint64(0));
    QVERIFY(noExternal.start("second"));
    waitCompleted(noExternal);
    QCOMPARE(noExternal.dataPreparationCount(), quint64(1));
    QCOMPARE(noExternal.externalDataAnalysisCount(), quint64(2));
    QCOMPARE(noExternal.externalFileReadCount(), quint64(0));
}

void TestSimulationController::externalDataFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("input.csv");
    QFile file(path);
    QByteArray content("Time,0,1\nData,3,5\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
    file.close();

    Document model;
    const EntityId input = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(input, "input");
    model.setEquation(input, "GET_DIRECT_DATA('input.csv', '', '1', 'B2')");
    model.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    DocumentController document;
    document.replaceDocument(std::move(model));
    SimulationController controller(&document);
    QVERIFY(controller.start("baseline", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {3.0, 5.0}));
    QSignalSpy failures(&controller, &SimulationController::compilationFailed);

    content = "Time,0,1\nData,3,bad\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(!controller.start("bad", false, directory.path()));
    QCOMPARE(failures.count(), 1);
    QCOMPARE(controller.compilationCount(), quint64(1));
    QCOMPARE(controller.dataPreparationCount(), quint64(1));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(2));
    QCOMPARE(controller.externalFileReadCount(), quint64(2));

    content = "Time,0,1\nData,30,50\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(controller.start("recovered", false, directory.path()));
    waitCompleted(controller);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {30.0, 50.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(3));
    QCOMPARE(controller.externalFileReadCount(), quint64(3));

    QVERIFY(QFile::remove(path));
    QVERIFY(!controller.start("missing", false, directory.path()));
    QCOMPARE(failures.count(), 2);
    QCOMPARE(controller.lastRun()->series("input"), (QVector<double> {30.0, 50.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(4));
    QCOMPARE(controller.externalFileReadCount(), quint64(4));
}

void TestSimulationController::externalDataAnalysisScopes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("input.csv");
    QFile file(path);
    QByteArray content("Time,0,1\nData,3,5\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
    file.close();

    Document model;
    const EntityId input = model.createVariable(kDefaultViewId, ElementKind::Data);
    model.rename(input, "input");
    const QString sourcePath = QDir::fromNativeSeparators(path);
    model.setEquation(input, QStringLiteral("GET_DIRECT_DATA('%1', '', '1', 'B2')").arg(sourcePath));
    const EntityId rate = model.createVariable(kDefaultViewId, ElementKind::Variable);
    model.rename(rate, "rate");
    model.setEquation(rate, "2");
    model.setModelParameter(rate, true);
    model.setParameterRange(rate, SimulationRange {0.0, 10.0, 1.0});
    const EntityId output = model.createVariable(kDefaultViewId, ElementKind::Variable);
    model.rename(output, "output");
    model.setEquation(output, "input * rate");
    model.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    DocumentController document;
    document.replaceDocument(std::move(model));
    SimulationController controller(&document);

    QVERIFY(controller.setLiveSimulationEnabled(true));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.liveRun()->series("output"), (QVector<double> {6.0, 10.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(1));
    QCOMPARE(controller.externalFileReadCount(), quint64(1));

    content = "Time,0,1\nData,100,200\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(document.setModelParameterValue(rate, 3.0));
    QTRY_VERIFY(!controller.isBusy());
    QTRY_VERIFY(controller.liveRun()->literalValue(QStringLiteral("rate")).value_or(0.0) == 3.0);
    QCOMPARE(controller.liveRun()->series("output"), (QVector<double> {9.0, 15.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(1));
    QCOMPARE(controller.externalFileReadCount(), quint64(1));

    QVERIFY(controller.setLiveSimulationEnabled(false));
    QVERIFY(controller.setLiveSimulationEnabled(true));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.liveRun()->series("output"), (QVector<double> {300.0, 600.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(2));
    QCOMPARE(controller.externalFileReadCount(), quint64(2));
    QVERIFY(controller.setLiveSimulationEnabled(false));

    content = "Time,0,1\nData,30,50\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(controller.setInteractiveSimulationEnabled(true));
    QCOMPARE(controller.interactiveRun()->series("output"), (QVector<double> {90.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(3));
    content = "Time,0,1\nData,300,500\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(controller.advanceInteractive(1));
    QCOMPARE(controller.interactiveRun()->series("output"), (QVector<double> {90.0, 150.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(3));
    QCOMPARE(controller.externalFileReadCount(), quint64(3));
    QVERIFY(controller.setInteractiveSimulationEnabled(false));
    QVERIFY(controller.setInteractiveSimulationEnabled(true));
    QCOMPARE(controller.interactiveRun()->series("output"), (QVector<double> {900.0}));
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(4));
    QCOMPARE(controller.externalFileReadCount(), quint64(4));
    QVERIFY(controller.setInteractiveSimulationEnabled(false));

    QVERIFY(controller.startSensitivity({output}, directory.path()));
    QTRY_VERIFY(!controller.isBusy());
    QCOMPARE(controller.status(), SimulationSessionStatus::Completed);
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(5));
    QCOMPARE(controller.externalFileReadCount(), quint64(5));

    ExperimentSpec spec;
    spec.mode = ExperimentMode::Independent;
    spec.parameters = {{QStringLiteral("rate"), QStringLiteral("rate"), ParameterValues {1.0, 2.0}}};
    spec.targets = QStringList {QStringLiteral("output")};
    const auto result = controller.runExperimentSync(spec, directory.path());
    QVERIFY(result);
    QCOMPARE(result->status, SimulationRunStatus::Completed);
    QCOMPARE(controller.externalDataAnalysisCount(), quint64(6));
    QCOMPARE(controller.externalFileReadCount(), quint64(6));

    SimulationController recovery(&document);
    QVERIFY(recovery.setLiveSimulationEnabled(true));
    QTRY_VERIFY(!recovery.isBusy());
    QCOMPARE(recovery.liveRun()->series("output"), (QVector<double> {900.0, 1500.0}));
    QVERIFY(recovery.setLiveSimulationEnabled(false));
    content = "Time,0,1\nData,3,bad\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(!recovery.setLiveSimulationEnabled(true));
    QVERIFY(recovery.liveSimulationEnabled());
    QCOMPARE(recovery.externalDataAnalysisCount(), quint64(2));
    content = "Time,0,1\nData,30,50\n";
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
    file.close();
    QVERIFY(recovery.requestLiveRun());
    QTRY_VERIFY(!recovery.isBusy());
    QCOMPARE(recovery.liveRun()->series("output"), (QVector<double> {90.0, 150.0}));
    QCOMPARE(recovery.externalDataAnalysisCount(), quint64(3));
    QCOMPARE(recovery.externalFileReadCount(), quint64(3));
    QVERIFY(recovery.setLiveSimulationEnabled(false));
}

void TestSimulationController::cancellation()
{
    DocumentController document;
    createModel(document, 100000.0);
    SimulationController controller(&document);
    QVERIFY(controller.start("long"));
    QVERIFY(!controller.start("second"));
    controller.cancel();
    QTRY_COMPARE(controller.status(), SimulationSessionStatus::Cancelled);
    QTRY_VERIFY(!controller.isBusy());
    QVERIFY(controller.lastRun());
    QCOMPARE(controller.lastRun()->status(), SimulationRunStatus::Cancelled);
    QVERIFY(controller.lastRun()->times().size() < 100001);
    QVERIFY(controller.runs().isEmpty());
}

void TestSimulationController::sensitivityWorkerLifecycle()
{
    DocumentController document;
    const EntityId stock = document.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = document.createCloud(QPointF(200.0, 0.0));
    const EntityId flow = document.createFlow(cloud, stock);
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF(0.0, 200.0));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 200.0));
    document.renameElement(stock, "Stock");
    document.renameElement(rate, "Rate");
    document.renameElement(output, "Output");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "Rate");
    document.setEquation(rate, "2");
    document.setModelParameter(rate, true);
    document.setEquation(output, "Stock * Rate");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    SimulationController simulation(&document);
    QSignalSpy finished(&simulation, &SimulationController::sensitivityTerminated);
    QVERIFY(simulation.startSensitivity({output, stock}));
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(finished.count(), 1);
    const auto result = finished.front().front().value<std::shared_ptr<const SensitivityResult>>();
    QCOMPARE(result->status, SimulationRunStatus::Completed);
    QCOMPARE(result->runCount, 3);
    QCOMPARE(result->targets.size(), 2);
    QCOMPARE(result->targets.front().bars.size(), 1);
    QCOMPARE(result->targets.back().bars.size(), 1);
    QVERIFY(simulation.runs().isEmpty());
    QCOMPARE(simulation.compilationCount(), quint64(1));

    QVERIFY(simulation.start("ordinary"));
    waitCompleted(simulation);
    QCOMPARE(simulation.runs().size(), 1);
    QVERIFY(simulation.startSensitivity({output}));
    QTRY_COMPARE(finished.count(), 2);
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(simulation.runs().size(), 1);
    QCOMPARE(simulation.lastRunName(), QStringLiteral("ordinary"));
    QCOMPARE(simulation.compilationCount(), quint64(1));

    document.setSimulationSettings({0.0, 10000000.0, 1.0, 1.0});
    QVERIFY(simulation.startSensitivity({output}));
    simulation.cancel();
    QTRY_COMPARE(simulation.status(), SimulationSessionStatus::Cancelled);
    QTRY_VERIFY(!simulation.isBusy());
    const auto cancelled = finished.last().front().value<std::shared_ptr<const SensitivityResult>>();
    QCOMPARE(cancelled->status, SimulationRunStatus::Cancelled);
    QVERIFY(cancelled->targets.isEmpty());

    QVERIFY(simulation.startSensitivity({output}));
    simulation.reset();
    QTRY_VERIFY(!simulation.isBusy());
    QCOMPARE(finished.count(), 3);
}

void TestSimulationController::missingValuePresentation()
{
    Document document;
    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(variable, "variable");
    document.setEquation(variable, "if_then_else(Time = 1, :NA:, Time)");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);

    SimulationTableModel table;
    table.setRuns({run}, QStringLiteral("variable"));
    QCOMPARE(table.data(table.index(1, 1)).toString(), QString(QChar(0x2014)));
    TimeSeriesChartWidget chart;
    chart.setRuns({run}, QStringLiteral("variable"));
    QCOMPARE(chart.chart()->series().size(), 1);
    const auto *series = qobject_cast<const QtCharts::QLineSeries *>(chart.chart()->series().front());
    QVERIFY(series);
    QCOMPARE(series->count(), 2);
    QCOMPARE(series->at(0).x(), 0.0);
    QCOMPARE(series->at(1).x(), 2.0);

    document.setEquation(variable, ":NA:");
    const SimulationCompileResult allMissingCompile = compileSimulation(document);
    QVERIFY(allMissingCompile.plan);
    const SimulationRun allMissing = SimulationRunner(*allMissingCompile.plan, *allMissingCompile.dataSnapshot, *allMissingCompile.dataOptions, *allMissingCompile.lookupValues).run();
    QCOMPARE(allMissing.status(), SimulationRunStatus::Completed);
    chart.setRuns({allMissing}, QStringLiteral("variable"));
    QCOMPARE(chart.chart()->series().size(), 0);
}

void TestSimulationController::resetDuringRun()
{
    DocumentController document;
    createModel(document, 100000.0);
    SimulationController controller(&document);
    QSignalSpy terminated(&controller, &SimulationController::runTerminated);
    QVERIFY(controller.start("long"));
    controller.reset();
    QCOMPARE(controller.status(), SimulationSessionStatus::Idle);
    QVERIFY(controller.runs().isEmpty());
    QVERIFY(!controller.lastRun());
    QCoreApplication::processEvents();
    QCOMPARE(terminated.count(), 0);
}

void TestSimulationController::destructionDuringRun()
{
    auto *document = new DocumentController;
    createModel(*document, 100000.0);
    auto *controller = new SimulationController(document);
    QVERIFY(controller->start("long"));
    delete controller;
    QCoreApplication::processEvents();
    delete document;
    QCoreApplication::processEvents();
}

void TestSimulationController::documentAndControllerDestruction()
{
    auto *document = new DocumentController;
    createModel(*document);
    auto *controller = new SimulationController(document);
    QVERIFY(controller->start("lifetime"));
    waitCompleted(*controller);
    const SimulationRun historical = controller->runs().front();
    auto *results = new SimulationResultsWidget(controller, document);
    SimulationTableModel independentTable;
    independentTable.setRuns(controller->runs(), QStringLiteral("stock"));
    QCOMPARE(independentTable.rowCount(), 3);

    QPointer<DocumentController> documentGuard = document;
    QPointer<SimulationController> controllerGuard = controller;
    QSignalSpy errors(controller, &SimulationController::errorOccurred);
    delete document;
    QVERIFY(documentGuard.isNull());
    QCOMPARE(controller->status(), SimulationSessionStatus::Idle);
    QVERIFY(controller->isOutdated(historical));
    QCOMPARE(results->findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"))->count(), 0);
    QCOMPARE(independentTable.rowCount(), 3);
    QCOMPARE(independentTable.data(independentTable.index(2, 1)).toString(), QStringLiteral("2"));
    QVERIFY(!controller->start("missing-document"));
    QCOMPARE(errors.count(), 1);

    QSignalSpy statusChanges(controller, &SimulationController::statusChanged);
    QSignalSpy namedRunsChanges(controller, &SimulationController::namedRunsChanged);
    delete controller;
    QVERIFY(controllerGuard.isNull());
    QCOMPARE(statusChanges.count(), 0);
    QCOMPARE(namedRunsChanges.count(), 0);
    QCOMPARE(results->findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"))->count(), 0);
    delete results;

    auto *remainingDocument = new DocumentController;
    auto *shortLivedController = new SimulationController(remainingDocument);
    auto *remainingResults = new SimulationResultsWidget(shortLivedController, remainingDocument);
    QSignalSpy shortStatusChanges(shortLivedController, &SimulationController::statusChanged);
    QSignalSpy shortNamedRunsChanges(shortLivedController, &SimulationController::namedRunsChanged);
    delete shortLivedController;
    QCOMPARE(shortStatusChanges.count(), 0);
    QCOMPARE(shortNamedRunsChanges.count(), 0);
    QCOMPARE(remainingResults->findChild<QComboBox *>(QStringLiteral("workbenchVariableCombo"))->count(), 0);
    delete remainingResults;
    delete remainingDocument;
}

} // namespace

QObject *createTestSimulationController()
{
    return new TestSimulationController;
}
#include "TestSimulationController.moc"
