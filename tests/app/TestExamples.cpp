#include "ChartItem.h"
#include "DiagramScene.h"
#include "DocumentController.h"
#include "LoopAnalysisDialog.h"
#include "MainWindow.h"
#include "ModelParameterChoice.h"
#include "ModelParameterSlider.h"
#include "MonteCarloDialog.h"
#include "SensitivityDialog.h"
#include "SimulationController.h"
#include "SliderGroupItem.h"
#include "SliderGroupWidget.h"

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>

using namespace qds::core;

namespace {

QString examplePath(const QString &fileName)
{
    return QDir(QStringLiteral(QDS_EXAMPLES_DIR)).filePath(fileName);
}

void verifyCanvasDefinitions(MainWindow &window, bool secondView)
{
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(controller && scene);
    int charts = 0;
    int sliders = 0;
    const auto projected = controller->document().view(controller->activeViewId()).projectedElements();
    for (const DocumentElement *element : projected) {
        QGraphicsItem *item = scene->item(element->id());
        if (element->kind() == ElementKind::Chart) {
            QVERIFY(dynamic_cast<ChartItem *>(item));
            ++charts;
        }
        if (element->kind() == ElementKind::SliderGroup) {
            QVERIFY(dynamic_cast<SliderGroupItem *>(item));
            ++sliders;
        }
    }
    QCOMPARE(charts, 1);
    QCOMPARE(sliders, 1);
    QCOMPARE(controller->document().views().size(), secondView ? 2 : 1);
}

class TestExamples : public QObject
{
    Q_OBJECT

private slots:
    void comprehensiveExamplesOpenInMainWindow();
    void sequentialOpenReplacesModelPanelEntries();
    void cldExampleOpensWithSketchLoops();
};

void TestExamples::comprehensiveExamplesOpenInMainWindow()
{
    MainWindow teacup;
    QVERIFY(teacup.openFile(examplePath(QStringLiteral("teacup.qds"))));
    teacup.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(teacup, false);

    MainWindow workforce;
    QVERIFY(workforce.openFile(examplePath(QStringLiteral("workforce-inventory.qds"))));
    workforce.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(workforce, true);
    auto *controller = workforce.findChild<DocumentController *>();
    QVERIFY(controller);
    const ViewDefinition &view = controller->document().view(kDefaultViewId);
    QStringList layerNames;
    for (const LayerData &layer : view.layers())
        layerNames.push_back(layer.name);
    QVERIFY(layerNames.contains(QStringLiteral("Controls")));

    auto *monteCarloAction = workforce.findChild<QAction *>(QStringLiteral("monteCarloAction"));
    QVERIFY(monteCarloAction);
    monteCarloAction->trigger();
    auto *monteCarlo = workforce.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(monteCarlo);
    auto *sampleCount = monteCarlo->findChild<QSpinBox *>(QStringLiteral("sampleCount"));
    QVERIFY(sampleCount);
    QCOMPARE(sampleCount->value(), 200);

    MainWindow lookup;
    QVERIFY(lookup.openFile(examplePath(QStringLiteral("lookup-demand.qds"))));
    lookup.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(lookup, false);
    int choiceControls = 0;
    int numericControls = 0;
    for (QGraphicsItem *graphics : lookup.findChild<DiagramScene *>()->items()) {
        auto *panel = qobject_cast<SliderGroupItem *>(graphics->toGraphicsObject());
        if (!panel)
            continue;
        choiceControls += panel->widget()->findChildren<ModelParameterChoice *>().size();
        numericControls += panel->widget()->findChildren<ModelParameterSlider *>().size();
    }
    QCOMPARE(choiceControls, 1);
    QCOMPARE(numericControls, 1);

    auto *lookupController = lookup.findChild<DocumentController *>();
    auto *lookupScene = lookup.findChild<DiagramScene *>();
    auto *lookupSimulation = lookup.findChild<SimulationController *>();
    QVERIFY(lookupController && lookupScene && lookupSimulation);
    const ModelElement *totalDemand = lookupController->document().findByName(QStringLiteral("Total Demand"));
    QVERIFY(totalDemand);
    lookupScene->clearSelection();
    lookupScene->item(totalDemand->id())->setSelected(true);
    QSignalSpy sensitivityFinished(lookupSimulation, &SimulationController::sensitivityTerminated);
    QTimer::singleShot(0, &lookup, []() {
        if (auto *dialog = qobject_cast<SensitivityTargetDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    lookup.findChild<QAction *>(QStringLiteral("sensitivityAction"))->trigger();
    QTRY_COMPARE(lookupSimulation->status(), SimulationSessionStatus::Completed);
    QTRY_VERIFY(!lookupSimulation->isBusy());
    QCOMPARE(sensitivityFinished.count(), 1);
    const auto sensitivity = sensitivityFinished.front().front().value<std::shared_ptr<const SensitivityResult>>();
    QVERIFY(sensitivity);
    QCOMPARE(sensitivity->status, SimulationRunStatus::Completed);
    QCOMPARE(sensitivity->targets.size(), 1);
    QCOMPARE(sensitivity->targets.front().choiceBars.size(), 1);
    QCOMPARE(sensitivity->targets.front().choiceBars.front().baseChoiceKey, QStringLiteral("base"));
    QCOMPARE(sensitivity->targets.front().choiceBars.front().scenarios.size(), 1);
    QCOMPARE(sensitivity->targets.front().choiceBars.front().scenarios.front().choiceKey, QStringLiteral("high"));

    auto *lookupMonteCarloAction = lookup.findChild<QAction *>(QStringLiteral("monteCarloAction"));
    QVERIFY(lookupMonteCarloAction);
    lookupMonteCarloAction->trigger();
    auto *lookupMonteCarlo = lookup.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(lookupMonteCarlo);
    QCOMPARE(lookupMonteCarlo->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->value(), 200);
    QCOMPARE(lookupMonteCarlo->findChild<QTableWidget *>(QStringLiteral("lookupParametersTable"))->rowCount(), 1);
    auto *lookupStart = lookupMonteCarlo->findChild<QPushButton *>(QStringLiteral("monteCarloStart"));
    QVERIFY(lookupStart);
    lookupStart->click();
    QCOMPARE(lookupMonteCarlo->findChild<QTabWidget *>(QStringLiteral("monteCarloPages"))->currentIndex(), 1);
    QVERIFY(lookupMonteCarlo->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount() > 0);

    MainWindow distributions;
    QVERIFY(distributions.openFile(examplePath(QStringLiteral("demand-distributions.qds"))));
    distributions.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(distributions, false);
    auto *distributionAction = distributions.findChild<QAction *>(QStringLiteral("monteCarloAction"));
    QVERIFY(distributionAction);
    distributionAction->trigger();
    auto *distributionMonteCarlo = distributions.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(distributionMonteCarlo);
    QCOMPARE(distributionMonteCarlo->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->value(), 200);
    QCOMPARE(distributionMonteCarlo->findChild<QTableWidget *>(QStringLiteral("parametersTable"))->rowCount(), 3);
    auto *distributionStart = distributionMonteCarlo->findChild<QPushButton *>(QStringLiteral("monteCarloStart"));
    QVERIFY(distributionStart);
    distributionStart->click();
    QCOMPARE(distributionMonteCarlo->findChild<QTabWidget *>(QStringLiteral("monteCarloPages"))->currentIndex(), 1);
    QVERIFY(distributionMonteCarlo->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount() > 0);

    MainWindow external;
    QVERIFY(external.openFile(examplePath(QStringLiteral("external-sales.qds"))));
    external.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(external, false);
}

void TestExamples::sequentialOpenReplacesModelPanelEntries()
{
    MainWindow window;
    QVERIFY(window.openFile(examplePath(QStringLiteral("workforce-inventory.qds"))));
    window.show();
    QApplication::processEvents();
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
    QVERIFY(tree);

    const auto category = [tree](const QString &name) -> QTreeWidgetItem * {
        for (int index = 0; index < tree->topLevelItemCount(); ++index) {
            QTreeWidgetItem *item = tree->topLevelItem(index);
            if (item->text(0).startsWith(name + QStringLiteral(" (")))
                return item;
        }
        return nullptr;
    };
    QVERIFY(category(QStringLiteral("Stocks")));
    QCOMPARE(category(QStringLiteral("Stocks"))->childCount(), 2);

    QVERIFY(window.openFile(examplePath(QStringLiteral("assertion-checking.qds"))));
    QApplication::processEvents();
    QTreeWidgetItem *stocks = category(QStringLiteral("Stocks"));
    QTreeWidgetItem *variables = category(QStringLiteral("Variables"));
    QVERIFY(stocks && variables);
    QCOMPARE(stocks->text(0), QStringLiteral("Stocks (1)"));
    QCOMPARE(stocks->childCount(), 1);
    QCOMPARE(stocks->child(0)->text(0), QStringLiteral("Inventory"));
    QCOMPARE(variables->text(0), QStringLiteral("Variables (1)"));
    QCOMPARE(variables->childCount(), 1);
    QCOMPARE(variables->child(0)->text(0), QStringLiteral("Demand"));
    for (int categoryIndex = 0; categoryIndex < tree->topLevelItemCount(); ++categoryIndex) {
        QTreeWidgetItem *group = tree->topLevelItem(categoryIndex);
        for (int itemIndex = 0; itemIndex < group->childCount(); ++itemIndex) {
            QVERIFY(group->child(itemIndex)->text(0) != QStringLiteral("Workforce"));
            QVERIFY(group->child(itemIndex)->text(0) != QStringLiteral("productivity"));
        }
    }
}

void TestExamples::cldExampleOpensWithSketchLoops()
{
    MainWindow window;
    QVERIFY(window.openFile(examplePath(QStringLiteral("cld-subscription-service.qds"))));
    window.show();
    QApplication::processEvents();
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("loopAnalysisAction"));
    QVERIFY(controller && scene && action);

    int variables = 0;
    int connectors = 0;
    int markers = 0;
    for (const DocumentElement *element : controller->document().view(kDefaultViewId).projectedElements()) {
        QVERIFY(scene->item(element->id()));
        variables += element->kind() == ElementKind::Variable ? 1 : 0;
        connectors += element->kind() == ElementKind::Connector ? 1 : 0;
        markers += element->kind() == ElementKind::LoopIdentifier ? 1 : 0;
    }
    QCOMPARE(variables, 6);
    QCOMPARE(connectors, 7);
    QCOMPARE(markers, 2);

    action->trigger();
    auto *dialog = window.findChild<LoopAnalysisDialog *>();
    QVERIFY(dialog);
    auto *source = dialog->findChild<QComboBox *>(QStringLiteral("loopSource"));
    auto *list = dialog->findChild<QTreeWidget *>(QStringLiteral("loopList"));
    QVERIFY(source && list);
    QCOMPARE(source->currentData().toInt(), static_cast<int>(LoopAnalysisSource::Sketch));
    QCOMPARE(list->topLevelItemCount(), 2);
    QTreeWidgetItem *balancing = nullptr;
    bool reinforcingFound = false;
    for (int index = 0; index < list->topLevelItemCount(); ++index) {
        QTreeWidgetItem *item = list->topLevelItem(index);
        if (item->text(0) == QStringLiteral("Balancing"))
            balancing = item;
        reinforcingFound = reinforcingFound || item->text(0) == QStringLiteral("Reinforcing");
    }
    QVERIFY(reinforcingFound);
    QVERIFY(balancing);
    emit list->itemDoubleClicked(balancing, 0);
    QVERIFY(scene->linkHighlightCount() > 0);
    const LoopAnalysisResult analysis = analyzeLoops(
        controller->document(), 0, 50, LoopAnalysisSource::Sketch, kDefaultViewId);
    bool selectedLoop = false;
    for (const ModelLoop &loop : analysis.loops) {
        if (loop.polarity != LoopPolarity::Negative)
            continue;
        QString message;
        selectedLoop = scene->selectLoop(loop, &message);
        QVERIFY2(selectedLoop, qPrintable(message));
        break;
    }
    QVERIFY(selectedLoop);
    const QVector<EntityId> selected = scene->selectedElementIds();
    for (const QString &name : {QStringLiteral("Active Customers"), QStringLiteral("Customer Referrals"),
             QStringLiteral("New Customers"), QStringLiteral("Service Load"), QStringLiteral("Response Time"),
             QStringLiteral("Customer Satisfaction")}) {
        QVERIFY2(selected.contains(controller->document().findByName(name)->id()),
            qPrintable(QStringLiteral("%1; selected=%2").arg(name).arg(selected.size())));
    }
}

} // namespace

QObject *createTestExamples()
{
    return new TestExamples;
}

#include "TestExamples.moc"
